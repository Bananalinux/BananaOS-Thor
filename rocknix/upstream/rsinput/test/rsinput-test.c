// SPDX-License-Identifier: GPL-2.0-only
/*
 * rsinput's serdev receive path, fed on a PC. The driver file itself is built in
 * (#include RSINPUT_C, with kshim.h standing in for the kernel): rsinput_probe() sets up a
 * device, then byte streams go to the receive_buf callback the driver registered, cut the
 * ways a UART cuts them. Every status frame carries its number in the left stick's X, so
 * what reached input_sync() says which frames got through, in order.
 *
 * Exit status 0 when every case passes. RSINPUT_TEST_VERBOSE=1 prints the driver's log.
 */
#include <stdarg.h>

#include RSINPUT_C

/* ---- what the driver reports ---- */

#define MAX_IDS 8192
static int got[MAX_IDS];
static int ngot;
static int abs_x;
static int warn_checksum, warn_total, info_version;
static struct input_dev the_input;
static int verbose;

void kshim_log(const char *level, const char *fmt, ...) {
    char msg[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    if (strstr(msg, "Checksum mismatch"))
        warn_checksum++;
    if (!strcmp(level, "warn"))
        warn_total++;
    if (strstr(msg, "MCU Version"))
        info_version++;
    if (verbose)
        fprintf(stderr, "    [%s] %s", level, msg);
}

void mutex_init(struct mutex *m) { m->init = 1; m->held = 0; }
void mutex_lock(struct mutex *m) {
    if (!m->init || m->held) { fprintf(stderr, "FATAL: mutex %s\n", m->init ? "taken twice" : "not initialised"); exit(2); }
    m->held = 1;
}
void mutex_unlock(struct mutex *m) {
    if (!m->held) { fprintf(stderr, "FATAL: mutex released while free\n"); exit(2); }
    m->held = 0;
}

struct input_dev *devm_input_allocate_device(struct device *dev) { (void)dev; memset(&the_input, 0, sizeof(the_input)); return &the_input; }
int input_register_device(struct input_dev *in) { (void)in; return 0; }
void input_unregister_device(struct input_dev *in) { (void)in; }
static struct ff_device the_ff;
int input_ff_create(struct input_dev *in, unsigned int n) { (void)n; memset(&the_ff, 0, sizeof(the_ff)); in->ff = &the_ff; return 0; }
void input_set_capability(struct input_dev *in, unsigned int t, unsigned int c) { (void)in; (void)t; (void)c; }
void input_set_abs_params(struct input_dev *in, unsigned int a, int mn, int mx, int f, int fl) { (void)in; (void)a; (void)mn; (void)mx; (void)f; (void)fl; }
void input_report_key(struct input_dev *in, unsigned int c, int v) { (void)in; (void)c; (void)v; }
void input_report_abs(struct input_dev *in, unsigned int c, int v) { (void)in; if (c == ABS_X) abs_x = v; }
void input_sync(struct input_dev *in) { (void)in; if (ngot < MAX_IDS) got[ngot++] = -abs_x; }

/* The rumble bridge into qcom-hv-haptics the driver links against */
int qcom_spmi_haptics_global_upload(struct ff_effect *e) { (void)e; return 0; }
int qcom_spmi_haptics_global_playback(int id, int val) { (void)id; (void)val; return 0; }

/* ---- the device ---- */

static struct serdev_device sd;

static void dev_new(void) {
    struct rsinput_driver *old = sd.dev.drvdata;

    free(old);
    memset(&sd, 0, sizeof(sd));
    ngot = 0;
    warn_checksum = warn_total = info_version = 0;
    if (rsinput_probe(&sd) || !sd.ops || !sd.ops->receive_buf) {
        fprintf(stderr, "FATAL: probe failed\n");
        exit(2);
    }
}

static void feed(const uint8_t *p, size_t n) {
    size_t r = sd.ops->receive_buf(&sd, p, n);

    if (r != n) {
        fprintf(stderr, "FATAL: receive_buf took %zu of %zu bytes\n", r, n);
        exit(2);
    }
}

/* ---- frames as the MCU sends them ---- */

#define STATUS_LEN (MCU_PKT_SIZE_MIN + 14)

static uint8_t seq;

static size_t frame(uint8_t *out, uint8_t cmd, const uint8_t *payload, size_t plen) {
    size_t n = 0, i;
    uint8_t c = 0;

    out[n++] = 0xA5; out[n++] = 0xD3; out[n++] = 0x5A; out[n++] = 0x3D;
    out[n++] = seq++;
    out[n++] = cmd;
    out[n++] = plen & 0xff;
    out[n++] = plen >> 8;
    memcpy(out + n, payload, plen);
    n += plen;
    for (i = 4; i < n; i++)
        c ^= out[i];
    out[n++] = c;
    return n;
}

/* A status frame: no keys, triggers at rest, left stick X = -id (the driver turns it back) */
static size_t status(uint8_t *out, int id) {
    uint8_t p[14] = { 0 };

    p[2] = 0x10; p[3] = 0x06;   /* left trigger at rest (0x610) */
    p[4] = 0x10; p[5] = 0x06;   /* right trigger at rest */
    p[6] = id & 0xff; p[7] = (id >> 8) & 0xff;
    return frame(out, CMD_STATUS, p, sizeof(p));
}

static size_t version(uint8_t *out) {
    static const uint8_t p[] = { DATA_COMMOD_VERSION, 'V', '1', '.', '0' };

    return frame(out, CMD_COMMOD, p, sizeof(p));
}

/* ---- checks ---- */

static int failures;
static char why[512];

static int got_ids(const int *want, int n) {
    int i;

    if (ngot != n) {
        snprintf(why, sizeof(why), "%d of %d frames got through", ngot, n);
        return 0;
    }
    for (i = 0; i < n; i++)
        if (got[i] != want[i]) {
            snprintf(why, sizeof(why), "frame %d is %d, want %d", i, got[i], want[i]);
            return 0;
        }
    return 1;
}

static int got_seq(int n) {
    static int want[MAX_IDS];
    int i;

    for (i = 0; i < n; i++)
        want[i] = i + 1;
    return got_ids(want, n);
}

static void result(const char *name, int ok) {
    printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", name, ok ? "" : ": ", ok ? "" : why);
    if (!ok)
        failures++;
}

static uint8_t buf[1 << 16];
static size_t stream(int nframes) {
    size_t n = 0;
    int i;

    seq = 0;
    for (i = 1; i <= nframes; i++)
        n += status(buf + n, i);
    return n;
}

static void case_one_per_call(void) {
    int i, ok;
    uint8_t f[64];

    dev_new();
    seq = 0;
    for (i = 1; i <= 5; i++)
        feed(f, status(f, i));
    ok = got_seq(5);
    if (ok && warn_total) { snprintf(why, sizeof(why), "%d warnings on a clean stream", warn_total); ok = 0; }
    result("one frame per call", ok);
}

static void case_split_once(void) {
    size_t n = stream(3), k;
    int bad = 0, warns = 0;
    size_t first = 0;

    for (k = 1; k < n; k++) {
        dev_new();
        feed(buf, k);
        feed(buf + k, n - k);
        if (!got_seq(3)) { if (!bad++) first = k; }
        warns += warn_checksum;
    }
    if (bad)
        snprintf(why, sizeof(why), "frames lost at %d of %zu split points (first at byte %zu), %d checksum warnings",
                 bad, n - 1, first, warns);
    else if (warns)
        snprintf(why, sizeof(why), "%d checksum warnings on a clean stream", warns);
    result("3 frames split in two at every offset", !bad && !warns);
}

static void case_split_twice(void) {
    size_t n = stream(3), i, j;
    int bad = 0, total = 0;

    for (i = 1; i < n; i++)
        for (j = i + 1; j < n; j++) {
            dev_new();
            feed(buf, i);
            feed(buf + i, j - i);
            feed(buf + j, n - j);
            total++;
            if (!got_seq(3) || warn_checksum)
                bad++;
        }
    if (bad)
        snprintf(why, sizeof(why), "lost frames or warned on %d of %d ways to cut it in three", bad, total);
    result("3 frames split in three at every pair of offsets", !bad);
}

static void case_bytewise(void) {
    size_t n = stream(4), i;

    dev_new();
    for (i = 0; i < n; i++)
        feed(buf + i, 1);
    result("one byte per call", got_seq(4));
}

static void case_glued(void) {
    char lost[64] = "";
    int k;

    for (k = 2; k <= 5; k++) {
        size_t n = stream(k);

        dev_new();
        feed(buf, n);
        if (!got_seq(k))
            snprintf(lost + strlen(lost), sizeof(lost) - strlen(lost), " %d", k);
    }
    if (*lost)
        snprintf(why, sizeof(why), "frames lost when glued in groups of%s", lost);
    result("2, 3, 4 and 5 frames in one call", !*lost);
}

static void case_big_call(void) {
    size_t n = stream(300);

    dev_new();
    feed(buf, n);
    result("300 frames (6900 bytes) in one call", got_seq(300));
}

static void case_garbage(void) {
    static const uint8_t junk1[] = { 0x00, 0xff, 0x13, 0xA5, 0x37 };
    static const uint8_t junk2[] = { 0xA5, 0xD3, 0x5A };          /* a header cut short */
    static const uint8_t junk3[] = { 0xA5, 0xD3, 0x5A, 0x3D, 0x00, 0x02, 0xff, 0xff }; /* a length past the max */
    size_t n = 0;

    seq = 0;
    memcpy(buf + n, junk1, sizeof(junk1)); n += sizeof(junk1);
    n += status(buf + n, 1);
    memcpy(buf + n, junk2, sizeof(junk2)); n += sizeof(junk2);
    n += status(buf + n, 2);
    memcpy(buf + n, junk3, sizeof(junk3)); n += sizeof(junk3);
    n += status(buf + n, 3);
    dev_new();
    feed(buf, n);
    {
        int ok = got_seq(3);
        size_t k;
        int bad = 0;

        /* and cut at every offset */
        for (k = 1; ok && k < n; k++) {
            dev_new();
            feed(buf, k);
            feed(buf + k, n - k);
            if (!got_seq(3))
                bad++;
        }
        if (bad)
            snprintf(why, sizeof(why), "frames lost at %d of %zu split points", bad, n - 1);
        result("garbage, a cut-off header and a bad length between frames", ok && !bad);
    }
}

static void case_bad_checksum(void) {
    static const int want[] = { 1, 3 };
    size_t n = stream(3), k;
    int ok, bad = 0;

    buf[STATUS_LEN + STATUS_LEN - 1] ^= 0x55;   /* frame 2's checksum */
    dev_new();
    feed(buf, n);
    ok = got_ids(want, 2);
    for (k = 1; ok && k < n; k++) {
        dev_new();
        feed(buf, k);
        feed(buf + k, n - k);
        if (!got_ids(want, 2))
            bad++;
    }
    if (bad)
        snprintf(why, sizeof(why), "more than the bad frame lost at %d of %zu split points", bad, n - 1);
    result("a frame with a bad checksum: only that one lost", ok && !bad);
}

static void case_lost_byte(void) {
    static const int want[] = { 1, 3, 4 };
    size_t n = stream(4);

    /* the UART loses a byte in the middle of frame 2 */
    memmove(buf + STATUS_LEN + 10, buf + STATUS_LEN + 11, n - (STATUS_LEN + 11));
    n--;
    dev_new();
    feed(buf, n);
    result("a byte lost inside a frame: only that one lost", got_ids(want, 3));
}

static void case_long_bogus_length(void) {
    /* a header whose length is in range but wrong: the frames after it wait, then come through */
    static const uint8_t junk[] = { 0xA5, 0xD3, 0x5A, 0x3D, 0x00, 0x02, 200, 0x00 };
    size_t n = 0;
    int i;

    memcpy(buf, junk, sizeof(junk));
    n = sizeof(junk);
    seq = 0;
    for (i = 1; i <= 20; i++)
        n += status(buf + n, i);
    dev_new();
    for (i = 0; (size_t)i < n; i += 7)
        feed(buf + i, min((size_t)7, n - i));
    result("a wrong length in range: the frames after it held, not lost", got_seq(20));
}

static void case_bogus_length_then_quiet(void) {
    /* the same, but the pad goes quiet after 3 frames (an MCU that only sends on change) */
    static const uint8_t junk[] = { 0xA5, 0xD3, 0x5A, 0x3D, 0x00, 0x02, 200, 0x00 };
    size_t n;
    int i;

    memcpy(buf, junk, sizeof(junk));
    n = sizeof(junk);
    seq = 0;
    for (i = 1; i <= 3; i++)
        n += status(buf + n, i);
    dev_new();
    feed(buf, n);
    result("a wrong length in range, then the pad goes quiet", got_seq(3));
}

static void case_version_glued(void) {
    size_t n = 0;
    int ok;

    seq = 0;
    n += version(buf);
    n += status(buf + n, 1);
    dev_new();
    feed(buf, 6);
    feed(buf + 6, n - 6);
    ok = got_seq(1);
    if (ok && info_version != 1) { snprintf(why, sizeof(why), "version reply seen %d times", info_version); ok = 0; }
    result("the version reply and a status frame, split", ok);
}

static void case_resume(void) {
    struct rsinput_driver *drv;
    size_t n = stream(3);

    dev_new();
    feed(buf, 10);                      /* half a frame, then the handheld sleeps */
    drv = sd.dev.drvdata;
    if (rsinput_resume(&drv->serdev->dev)) { snprintf(why, sizeof(why), "resume failed"); result("resume mid-frame", 0); return; }
    feed(buf + STATUS_LEN, n - STATUS_LEN);   /* frames 2 and 3 after waking */
    {
        static const int want[] = { 2, 3 };
        result("half a frame, resume, then whole frames", got_ids(want, 2));
    }
}

static uint32_t rnd_state = 12345;
static uint32_t rnd(void) { rnd_state = rnd_state * 1103515245u + 12345u; return rnd_state >> 8; }

/*
 * Every good frame through, in order. A corrupted frame may come through as well: the
 * protocol's checksum is one XOR byte, so a frame cut at a corrupted length passes it one
 * time in 256 (the old driver has the same exposure); nothing else may.
 */
static int got_all_good(const int *want, int nwant, const char *corrupt) {
    int i, j = 0, lost = 0;

    for (i = 0; i < ngot; i++) {
        if (got[i] >= 1 && got[i] < MAX_IDS && corrupt[got[i]])
            continue;
        while (j < nwant && want[j] < got[i]) {
            lost++;
            j++;
        }
        if (j == nwant || want[j] != got[i]) {
            snprintf(why, sizeof(why), "frame %d came through out of place", got[i]);
            return 0;
        }
        j++;
    }
    lost += nwant - j;
    if (lost)
        snprintf(why, sizeof(why), "%d of %d good frames lost", lost, nwant);
    return !lost;
}

static void case_fuzz(void) {
    static int want[MAX_IDS];
    static char corrupt[MAX_IDS];
    int nwant, i, round, bad = 0;
    size_t n, off;

    for (round = 0; round < 20; round++) {
        n = 0; nwant = 0; seq = 0;
        memset(corrupt, 0, sizeof(corrupt));
        for (i = 1; i <= 2000; i++) {
            if (rnd() % 10 == 0) {          /* line noise between frames */
                int k = 1 + rnd() % 20;
                while (k--)
                    buf[n++] = rnd() & 0xff;
            }
            n += status(buf + n, i);
            if (rnd() % 20 == 0) {          /* a corrupted frame */
                size_t pos = n - 1 - rnd() % STATUS_LEN;
                buf[pos] ^= 1 + rnd() % 255;
                corrupt[i] = 1;
            } else {
                want[nwant++] = i;
            }
        }
        dev_new();
        for (off = 0; off < n; ) {
            size_t k = 1 + rnd() % 100;
            if (k > n - off)
                k = n - off;
            feed(buf + off, k);
            off += k;
        }
        if (!got_all_good(want, nwant, corrupt))
            bad++;
    }
    if (bad)
        snprintf(why + strlen(why), sizeof(why) - strlen(why), " (%d of 20 runs failed)", bad);
    result("fuzz: 20 x 2000 frames, random cuts, noise and corrupted frames", !bad);
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    verbose = getenv("RSINPUT_TEST_VERBOSE") != NULL;
    case_one_per_call();
    case_split_once();
    case_split_twice();
    case_bytewise();
    case_glued();
    case_big_call();
    case_garbage();
    case_bad_checksum();
    case_lost_byte();
    case_long_bogus_length();
    case_bogus_length_then_quiet();
    case_version_glued();
    case_resume();
    case_fuzz();
    printf("%d failed\n", failures);
    return failures ? 1 : 0;
}

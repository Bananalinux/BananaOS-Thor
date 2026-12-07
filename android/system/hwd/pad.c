/*
 * The device side of parity.h: input nodes found by name, the remap layer's grab of the built-in pad and its two
 * uinput devices ("Hypnos Pad", "Hypnos Pad Mouse"), and the transform (padmap.c) between them.
 *
 * The virtual pad keeps the built-in pad's bus, vendor, product and version (045e:028e v1234 on AYN's moorechip
 * driver), so Android picks the same key layout for it (hardware/ayn keylayout Vendor_045e_Product_028e_Version_1234.kl)
 * and games see the same controller. The remap layer only runs when PAD REMAP holds something other than the
 * identity: with nothing to change, the pad is never grabbed.
 *
 * Force feedback: where the real pad has it, the virtual pad offers the same effects and passes uploads, erases and
 * plays through (padff.h). AYN's built-in pad has none (moorechip-joystick.c registers no EV_FF): the Thor's rumble is
 * the system vibrator, which this layer doesn't touch.
 *
 * Not on a Thor yet: whether the grabbed original still shows in Android's input device list (it sends nothing
 * while grabbed).
 */
#include "parity.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define BITS_LONG (sizeof(long) * 8)
#define NLONGS(x) (((x) + BITS_LONG - 1) / BITS_LONG)
#define TEST_BIT(b, a) (((a)[(b) / BITS_LONG] >> ((b) % BITS_LONG)) & 1UL)

/* the first /dev/input/event* whose EVIOCGNAME is exactly name, or with prefer, the first of those whose
 * EVIOCGID has prefer's vendor, product and version (another device can carry the same name: a Bluetooth Xbox pad
 * is also "Xbox Wireless Controller"); a plain file named <name> under dev/input/by-name stands in for it in the
 * tests (no ioctls there) */
static int open_by_name(struct hwd *h, const char *name, const struct input_id *prefer, char *path, size_t n)
{
    char dir[HWD_PATH], p[HWD_PATH + 300], got[128], first[HWD_PATH + 300] = "";
    DIR *d;
    struct dirent *e;
    int fd = -1, fd_first = -1;
    if (!name || !*name)
        return -1;
    hwd_join(dir, sizeof dir, h->cfg.dev, "input");
    snprintf(p, sizeof p, "%s/by-name/%s", dir, name);
    if (access(p, F_OK) == 0 && (fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) >= 0) {
        snprintf(path, n, "%s", p);
        return fd;
    }
    if (!(d = opendir(dir)))
        return -1;
    while ((e = readdir(d)) && fd < 0) {
        int f;
        if (strncmp(e->d_name, "event", 5))
            continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if ((f = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0)
            continue;
        memset(got, 0, sizeof got);
        if (ioctl(f, EVIOCGNAME(sizeof got - 1), got) < 0 || strcmp(got, name)) {
            close(f);
            continue;
        }
        if (prefer) {
            struct input_id id;
            if (ioctl(f, EVIOCGID, &id) < 0 || id.vendor != prefer->vendor || id.product != prefer->product ||
                id.version != prefer->version) {
                if (fd_first < 0) {   /* the name alone: taken only if none has the ids */
                    fd_first = f;
                    snprintf(first, sizeof first, "%s", p);
                } else
                    close(f);
                continue;
            }
        }
        fd = f;
        snprintf(path, n, "%s", p);
    }
    closedir(d);
    if (fd >= 0) {
        if (fd_first >= 0)
            close(fd_first);
        return fd;
    }
    if (fd_first >= 0)
        snprintf(path, n, "%s", first);
    return fd_first;
}

int input_open_by_name(struct hwd *h, const char *name, char *path, size_t n)
{
    return open_by_name(h, name, NULL, path, n);
}

static void emit_cb(void *ctx, int dev, int type, int code, int value)
{
    struct parity *p = ctx;
    struct input_event ev;
    int fd = dev == PADMAP_MOUSE ? p->ui_mouse_fd : p->ui_pad_fd;
    if (fd < 0)
        return;
    memset(&ev, 0, sizeof ev);
    ev.type = (unsigned short)type;
    ev.code = (unsigned short)code;
    ev.value = value;
    if (write(fd, &ev, sizeof ev) < 0) {}   /* a full queue drops the event, as the kernel would */
}

/* the real pad's side of padff */
static int ff_upload(void *ctx, struct ff_effect *e)
{
    struct parity *p = ctx;
    return ioctl(p->pad_fd, EVIOCSFF, e) < 0 ? -errno : 0;
}

static int ff_erase(void *ctx, int id)
{
    struct parity *p = ctx;
    return ioctl(p->pad_fd, EVIOCRMFF, id) < 0 ? -errno : 0;
}

static void ff_event(void *ctx, int code, int value)
{
    struct parity *p = ctx;
    struct input_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = EV_FF;
    ev.code = (unsigned short)code;
    ev.value = value;
    if (write(p->pad_fd, &ev, sizeof ev) < 0) {}
}

static const struct padff_ops FF_OPS = {ff_upload, ff_erase, ff_event};

static int uinput_open(struct hwd *h)
{
    char path[HWD_PATH];
    hwd_join(path, sizeof path, h->cfg.dev, "uinput");
    return open(path, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
}

static int make_mouse(struct hwd *h)
{
    struct uinput_setup us;
    int fd = uinput_open(h);
    if (fd < 0)
        return -1;
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_REL);
    ioctl(fd, UI_SET_EVBIT, EV_SYN);
    ioctl(fd, UI_SET_KEYBIT, BTN_LEFT);
    ioctl(fd, UI_SET_KEYBIT, BTN_RIGHT);
    ioctl(fd, UI_SET_RELBIT, REL_X);
    ioctl(fd, UI_SET_RELBIT, REL_Y);
    memset(&us, 0, sizeof us);
    us.id.bustype = BUS_VIRTUAL;
    us.id.vendor = 0x1209;   /* pid.codes' test vendor: no layout file matches it */
    us.id.product = 0x0001;
    snprintf(us.name, sizeof us.name, "Hypnos Pad Mouse");
    if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int pad_remap_start(struct parity *p, struct hwd *h)
{
    unsigned long evbits[NLONGS(EV_CNT)], keybits[NLONGS(KEY_CNT)], absbits[NLONGS(ABS_CNT)], ffbits[NLONGS(FF_CNT)];
    int neffects = 0;
    struct input_id id;
    struct uinput_setup us;
    struct padmap_cfg c;
    int fd, ui;
    if (p->ui_pad_fd >= 0)
        return 0;
    padmap_cfg_defaults(&c);
    if (padmap_cfg_parse(&c, p->st.remap) || padmap_cfg_is_identity(&c))
        return -1;
    /* AYN's driver's ids (045e:028e v1234): a Bluetooth Xbox pad of the same name is not the one to grab */
    static const struct input_id builtin = {.vendor = 0x045e, .product = 0x028e, .version = 0x1234};
    if ((fd = open_by_name(h, p->cfg.pad_name, &builtin, p->pad_path, sizeof p->pad_path)) < 0)
        return -1;
    memset(evbits, 0, sizeof evbits);
    memset(keybits, 0, sizeof keybits);
    memset(absbits, 0, sizeof absbits);
    memset(&id, 0, sizeof id);
    if (ioctl(fd, EVIOCGBIT(0, sizeof evbits), evbits) < 0 || ioctl(fd, EVIOCGID, &id) < 0) {
        close(fd);       /* not an evdev node (the tests' stand-in): the layer can't run here */
        return -1;
    }
    ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keybits), keybits);
    ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absbits), absbits);
    memset(ffbits, 0, sizeof ffbits);
    if (TEST_BIT(EV_FF, evbits)) {
        /* force feedback: the effects go to the real pad, which needs it open for writing */
        int rw = open(p->pad_path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (rw >= 0 && ioctl(rw, EVIOCGBIT(EV_FF, sizeof ffbits), ffbits) >= 0 &&
            ioctl(rw, EVIOCGEFFECTS, &neffects) >= 0 && neffects > 0) {
            close(fd);
            fd = rw;
        } else {
            if (rw >= 0)
                close(rw);
            memset(ffbits, 0, sizeof ffbits);
            neffects = 0;
        }
    }
    if ((ui = uinput_open(h)) < 0) {
        close(fd);
        return -1;
    }
    padmap_init(&p->map, &c);
    ioctl(ui, UI_SET_EVBIT, EV_SYN);
    ioctl(ui, UI_SET_EVBIT, EV_KEY);
    for (int k = 0; k < KEY_CNT; k++)
        if (TEST_BIT(k, keybits))
            ioctl(ui, UI_SET_KEYBIT, k);
    for (int i = 0; i < c.nremap; i++)   /* a key the pad doesn't have, mapped to */
        if (c.remap_to[i] > 0 && c.remap_to[i] < KEY_CNT)
            ioctl(ui, UI_SET_KEYBIT, c.remap_to[i]);
    if (TEST_BIT(EV_ABS, evbits)) {
        ioctl(ui, UI_SET_EVBIT, EV_ABS);
        for (int a = 0; a < ABS_CNT; a++) {
            struct input_absinfo ai;
            struct uinput_abs_setup as;
            if (!TEST_BIT(a, absbits) || ioctl(fd, EVIOCGABS(a), &ai) < 0)
                continue;
            ioctl(ui, UI_SET_ABSBIT, a);
            memset(&as, 0, sizeof as);
            as.code = (unsigned short)a;
            as.absinfo = ai;
            ioctl(ui, UI_ABS_SETUP, &as);
            padmap_set_range(&p->map, a, ai.minimum, ai.maximum);
            p->map.raw[a] = p->map.out[a] = ai.value;
        }
    }
    if (neffects > 0) {
        ioctl(ui, UI_SET_EVBIT, EV_FF);
        for (int b = 0; b < FF_CNT; b++)
            if (TEST_BIT(b, ffbits))
                ioctl(ui, UI_SET_FFBIT, b);
    }
    memset(&us, 0, sizeof us);
    us.id = id;      /* the same ids: the same .kl and the same controller to a game */
    us.ff_effects_max = (unsigned)(neffects > PADFF_MAX ? PADFF_MAX : neffects);
    snprintf(us.name, sizeof us.name, "Hypnos Pad");
    if (ioctl(ui, UI_DEV_SETUP, &us) < 0 || ioctl(ui, UI_DEV_CREATE) < 0) {
        close(ui);
        close(fd);
        return -1;
    }
    if (ioctl(fd, EVIOCGRAB, 1) < 0) {   /* someone else has it: give up rather than send every press twice */
        ioctl(ui, UI_DEV_DESTROY);
        close(ui);
        close(fd);
        return -1;
    }
    p->pad_fd = fd;
    p->ui_pad_fd = ui;
    p->ff_on = neffects > 0;
    padff_init(&p->ff, &FF_OPS, p);
    p->ui_mouse_fd = c.mouse_enabled ? make_mouse(h) : -1;
    p->map.emit = emit_cb;
    p->map.ctx = p;
    return 0;
}

void pad_remap_stop(struct parity *p)
{
    if (p->ff_on && p->pad_fd >= 0)
        padff_clear(&p->ff);   /* nothing left playing on the real pad */
    p->ff_on = 0;
    if (p->pad_fd >= 0) {
        ioctl(p->pad_fd, EVIOCGRAB, 0);
        close(p->pad_fd);
    }
    if (p->ui_pad_fd >= 0) {
        ioctl(p->ui_pad_fd, UI_DEV_DESTROY);
        close(p->ui_pad_fd);
    }
    if (p->ui_mouse_fd >= 0) {
        ioctl(p->ui_mouse_fd, UI_DEV_DESTROY);
        close(p->ui_mouse_fd);
    }
    p->pad_fd = p->ui_pad_fd = p->ui_mouse_fd = -1;
    p->map.mouse = 0;
}

/* after the kernel dropped events (SYN_DROPPED): the pad's keys and axes as they are now, so that a release lost
 * in the gap does not leave a button held on the virtual pad (unverified on a Thor: needs a burst the daemon can't
 * keep up with) */
static void pad_resync(struct parity *p, long long now_ms)
{
    unsigned char keys[KEY_CNT / 8 + 1], have[ABS_CNT / 8 + 1];
    int abs[ABS_CNT];
    memset(keys, 0, sizeof keys);
    memset(have, 0, sizeof have);
    memset(abs, 0, sizeof abs);
    if (ioctl(p->pad_fd, EVIOCGKEY(sizeof keys), keys) < 0 || ioctl(p->pad_fd, EVIOCGBIT(EV_ABS, sizeof have), have) < 0)
        return;
    for (int a = 0; a < ABS_CNT; a++) {
        struct input_absinfo ai;
        if (!((have[a / 8] >> (a % 8)) & 1))
            continue;
        if (ioctl(p->pad_fd, EVIOCGABS(a), &ai) < 0)
            have[a / 8] &= (unsigned char)~(1 << (a % 8));
        else
            abs[a] = ai.value;
    }
    padmap_resync(&p->map, now_ms, keys, sizeof keys, abs, have, sizeof have);
}

void pad_remap_read(struct parity *p, long long now_ms)
{
    struct input_event ev[64];
    for (;;) {
        ssize_t r = read(p->pad_fd, ev, sizeof ev);
        if (r < 0 && errno == EINTR)
            continue;
        if (r < 0 && errno == EAGAIN)
            return;
        if (r <= 0) {    /* the pad went away (ENODEV): the layer waits for it to come back (parity_tick) */
            pad_remap_stop(p);
            return;
        }
        for (size_t i = 0; i < (size_t)r / sizeof ev[0]; i++)
            if (padmap_event(&p->map, now_ms, ev[i].type, ev[i].code, ev[i].value))
                pad_resync(p, now_ms);
    }
}

/* the virtual pad's side: a game's uploads and erases (answered through uinput's begin/end handshake) and plays */
void pad_remap_ui_read(struct parity *p)
{
    struct input_event ev[16];
    for (;;) {
        ssize_t r = read(p->ui_pad_fd, ev, sizeof ev);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return;
        for (size_t i = 0; i < (size_t)r / sizeof ev[0]; i++) {
            if (ev[i].type == EV_UINPUT && ev[i].code == UI_FF_UPLOAD) {
                struct uinput_ff_upload up;
                memset(&up, 0, sizeof up);
                up.request_id = (unsigned)ev[i].value;
                if (ioctl(p->ui_pad_fd, UI_BEGIN_FF_UPLOAD, &up) < 0)
                    continue;
                up.retval = padff_upload(&p->ff, &up.effect);
                ioctl(p->ui_pad_fd, UI_END_FF_UPLOAD, &up);
            } else if (ev[i].type == EV_UINPUT && ev[i].code == UI_FF_ERASE) {
                struct uinput_ff_erase er;
                memset(&er, 0, sizeof er);
                er.request_id = (unsigned)ev[i].value;
                if (ioctl(p->ui_pad_fd, UI_BEGIN_FF_ERASE, &er) < 0)
                    continue;
                er.retval = padff_erase(&p->ff, (int)er.effect_id);
                ioctl(p->ui_pad_fd, UI_END_FF_ERASE, &er);
            } else if (ev[i].type == EV_FF) {
                padff_event(&p->ff, ev[i].code, ev[i].value);
            }
        }
    }
}

int pad_remap_tick(struct parity *p, long long now_ms, int elapsed_ms)
{
    if (p->ui_pad_fd < 0)
        return 0;
    return padmap_tick(&p->map, now_ms, elapsed_ms);
}

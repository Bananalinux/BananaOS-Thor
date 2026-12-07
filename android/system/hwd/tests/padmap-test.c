/*
 * padmap's transform on a PC (no pad, no uinput): events in, the events it emits recorded and checked.
 * Built and run by tests/hwd-test.sh with ASan and UBSan.
 */
#include "../padmap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct rec { int dev, type, code, value; };
static struct rec R[256];
static int nr;

static void cb(void *ctx, int dev, int type, int code, int value)
{
    (void)ctx;
    if (nr < 256)
        R[nr++] = (struct rec){dev, type, code, value};
}

/* the last value emitted for (dev, type, code), or def */
static int last(int dev, int type, int code, int def)
{
    for (int i = nr - 1; i >= 0; i--)
        if (R[i].dev == dev && R[i].type == type && R[i].code == code)
            return R[i].value;
    return def;
}

static int count(int dev, int type, int code)
{
    int n = 0;
    for (int i = 0; i < nr; i++)
        n += R[i].dev == dev && R[i].type == type && R[i].code == code;
    return n;
}

static void setup(struct padmap *m, const char *spec)
{
    struct padmap_cfg c;
    padmap_cfg_defaults(&c);
    if (padmap_cfg_parse(&c, spec)) {
        fails++;
        printf("FAIL parse %s\n", spec);
    }
    padmap_init(m, &c);
    for (int a = ABS_X; a <= ABS_RZ; a++)
        padmap_set_range(m, a, -32767, 32767);
    padmap_set_range(m, ABS_Z, 0, 255);
    padmap_set_range(m, ABS_RZ, 0, 255);
    padmap_set_range(m, ABS_HAT0X, -1, 1);
    padmap_set_range(m, ABS_HAT0Y, -1, 1);
    m->emit = cb;
    m->ctx = NULL;
    nr = 0;
}

static void stick(struct padmap *m, int cx, int x, int cy, int y)
{
    padmap_event(m, 0, EV_ABS, cx, x);
    padmap_event(m, 0, EV_ABS, cy, y);
    padmap_event(m, 0, EV_SYN, SYN_REPORT, 0);
}

int main(void)
{
    struct padmap m;
    struct padmap_cfg c;
    char buf[512];

    /* identity: the defaults change nothing; any word makes it not identity */
    padmap_cfg_defaults(&c);
    CHECK(padmap_cfg_is_identity(&c), "defaults are identity");
    CHECK(padmap_cfg_parse(&c, "abxy=1") == 0 && !padmap_cfg_is_identity(&c), "abxy is not identity");
    CHECK(padmap_cfg_parse(&c, "frob=1") == -1, "unknown word refused");
    CHECK(padmap_cfg_parse(&c, "deadzone=90") == -1, "deadzone out of range refused");
    /* a value too long to read whole is refused, not read cut short: the axes or keys past the cut would be lost
     * (invert=...,ry as no ry), or a number cut into another one */
    {
        char spec[400];
        int o = snprintf(spec, sizeof spec, "invert=");
        for (int i = 0; i < 21; i++)   /* 63 bytes: all a 64-byte buffer kept */
            o += snprintf(spec + o, sizeof spec - o, "lx,");
        snprintf(spec + o, sizeof spec - o, "ry");
        padmap_cfg_defaults(&c);
        CHECK(padmap_cfg_parse(&c, spec) == -1 && !c.invert_lx, "invert too long refused");
        snprintf(spec, sizeof spec, "mouse_combo=%0*d", 256, 310);   /* 255 kept: ...031 */
        CHECK(padmap_cfg_parse(&c, spec) == -1 && c.ncombo == 2, "mouse_combo too long refused");
    }

    /* format, then parse what it wrote: the same configuration */
    padmap_cfg_defaults(&c);
    padmap_cfg_parse(&c, "deadzone=8 invert=ly,ry dpad=swap remap=158:304,309:0 home_guard=300 mouse=1");
    padmap_cfg_format(&c, buf, sizeof buf);
    {
        struct padmap_cfg d;
        padmap_cfg_defaults(&d);
        CHECK(padmap_cfg_parse(&d, buf) == 0 && d.deadzone_pct == 8 && d.invert_ly && d.invert_ry && !d.invert_lx &&
              d.dpad == PADMAP_DPAD_SWAP && d.nremap == 2 && d.remap_to[1] == 0 && d.home_guard_ms == 300 &&
              d.mouse_enabled, "format/parse round trip: %s", buf);
    }
    /* the longest configuration there is, formatted: it fits what hypnos-hwd keeps (parity_state.remap, 512) and its
     * 1024-byte spec limit, so a saved remap is never cut short */
    {
        char spec[1024], big[1024];
        int o = snprintf(spec, sizeof spec, "deadzone=50 outer=100 curve=300 invert=lx,ly,rx,ry dpad=from_stick abxy=1 "
                                            "home_guard=3000 mouse=1 mouse_speed=5000 mouse_combo=767,766,765,764 remap=");
        for (int i = 0; i < PADMAP_MAX_REMAP; i++)
            o += snprintf(spec + o, sizeof spec - o, "%s%d:%d", i ? "," : "", KEY_MAX - i, KEY_MAX - i);
        padmap_cfg_defaults(&c);
        CHECK(padmap_cfg_parse(&c, spec) == 0 && c.nremap == PADMAP_MAX_REMAP, "the longest configuration parses");
        padmap_cfg_format(&c, big, sizeof big);
        CHECK(strlen(big) < 512, "the longest configuration formats in under 512 bytes (%zu)", strlen(big));
    }

    /* a radial dead zone: inside it the stick is centred, outside it scaled from its edge */
    setup(&m, "deadzone=10");
    stick(&m, ABS_X, 2000, ABS_Y, 2000);
    CHECK(last(PADMAP_PAD, EV_ABS, ABS_X, 0) == 0 && last(PADMAP_PAD, EV_ABS, ABS_Y, 0) == 0, "inside the dead zone");
    stick(&m, ABS_X, 32767, ABS_Y, 0);
    CHECK(last(PADMAP_PAD, EV_ABS, ABS_X, 0) >= 32000, "full deflection stays full: %d", last(PADMAP_PAD, EV_ABS, ABS_X, 0));
    stick(&m, ABS_X, 16384, ABS_Y, 0);
    {
        int x = last(PADMAP_PAD, EV_ABS, ABS_X, 0);
        CHECK(x > 12000 && x < 16384, "half deflection scaled from the dead zone's edge: %d", x);
    }
    CHECK(count(PADMAP_PAD, EV_SYN, SYN_REPORT) == 3, "a report per frame");

    /* the outer radius: a diagonal short of the gate's corner reaches full scale */
    setup(&m, "outer=80");
    stick(&m, ABS_X, 20000, ABS_Y, 20000);   /* radius ~0.86 of full */
    CHECK(last(PADMAP_PAD, EV_ABS, ABS_X, 0) > 22000, "diagonal saturates: %d", last(PADMAP_PAD, EV_ABS, ABS_X, 0));

    /* inversion */
    setup(&m, "invert=ly");
    stick(&m, ABS_X, 10000, ABS_Y, 10000);
    CHECK(last(PADMAP_PAD, EV_ABS, ABS_X, 0) == 10000 && last(PADMAP_PAD, EV_ABS, ABS_Y, 0) == -10000, "ly inverted only");

    /* the triggers pass as they come */
    setup(&m, "abxy=1");
    padmap_event(&m, 0, EV_ABS, ABS_Z, 200);
    CHECK(last(PADMAP_PAD, EV_ABS, ABS_Z, -1) == 200, "trigger passed");

    /* A/B swapped, X/Y swapped */
    padmap_event(&m, 0, EV_KEY, BTN_A, 1);
    CHECK(last(PADMAP_PAD, EV_KEY, BTN_B, -1) == 1 && last(PADMAP_PAD, EV_KEY, BTN_A, -1) == -1, "A comes out as B");
    padmap_event(&m, 0, EV_KEY, BTN_X, 1);
    CHECK(last(PADMAP_PAD, EV_KEY, BTN_Y, -1) == 1, "X comes out as Y");

    /* remap: BACK to A, BTN_TL2 dropped; autorepeat dropped */
    setup(&m, "remap=158:304,312:0");
    padmap_event(&m, 0, EV_KEY, KEY_BACK, 1);
    padmap_event(&m, 0, EV_KEY, KEY_BACK, 2);
    CHECK(last(PADMAP_PAD, EV_KEY, BTN_A, -1) == 1 && count(PADMAP_PAD, EV_KEY, BTN_A) == 1, "BACK is A, no repeat");
    padmap_event(&m, 0, EV_KEY, BTN_TL2, 1);
    CHECK(count(PADMAP_PAD, EV_KEY, BTN_TL2) == 0, "dropped key not sent");

    /* the D-pad and the left stick swapped */
    setup(&m, "dpad=swap");
    padmap_event(&m, 0, EV_ABS, ABS_HAT0X, 1);
    padmap_event(&m, 0, EV_SYN, SYN_REPORT, 0);
    CHECK(last(PADMAP_PAD, EV_ABS, ABS_X, 0) > 30000, "D-pad right is the stick right: %d", last(PADMAP_PAD, EV_ABS, ABS_X, 0));
    stick(&m, ABS_X, 0, ABS_Y, -32767);
    padmap_event(&m, 0, EV_ABS, ABS_HAT0X, 0);
    padmap_event(&m, 0, EV_SYN, SYN_REPORT, 0);
    CHECK(last(PADMAP_PAD, EV_ABS, ABS_HAT0Y, 0) == -1, "stick up is D-pad up");

    /* Home only after a hold */
    setup(&m, "home_guard=300");
    padmap_event(&m, 1000, EV_KEY, KEY_HOME, 1);
    padmap_tick(&m, 1100, 100);
    padmap_event(&m, 1150, EV_KEY, KEY_HOME, 0);
    CHECK(count(PADMAP_PAD, EV_KEY, KEY_HOME) == 0, "a brush of Home sends nothing");
    padmap_event(&m, 2000, EV_KEY, KEY_HOME, 1);
    CHECK(padmap_tick(&m, 2100, 100) == 1, "wants ticks while held");
    padmap_tick(&m, 2310, 210);
    CHECK(last(PADMAP_PAD, EV_KEY, KEY_HOME, -1) == 1, "held Home goes through");
    padmap_event(&m, 2400, EV_KEY, KEY_HOME, 0);
    CHECK(last(PADMAP_PAD, EV_KEY, KEY_HOME, -1) == 0, "and is released");

    /* mouse mode: the combination toggles it, the right stick moves, R1 clicks */
    setup(&m, "mouse=1 mouse_combo=314,318 mouse_speed=1000");
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 1);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 1);
    CHECK(m.mouse == 1, "combo turns mouse mode on");
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 0);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 0);
    stick(&m, ABS_RX, 32767, ABS_RY, 0);
    nr = 0;
    padmap_tick(&m, 100, 100);
    CHECK(last(PADMAP_MOUSE, EV_REL, REL_X, 0) >= 90, "pointer moves right: %d", last(PADMAP_MOUSE, EV_REL, REL_X, 0));
    CHECK(count(PADMAP_PAD, EV_ABS, ABS_RX) == 0, "the right stick isn't the game's in mouse mode");
    nr = 0;
    padmap_tick(&m, 2100, 2000);
    CHECK(last(PADMAP_MOUSE, EV_REL, REL_X, 0) <= 100, "a late tick moves no further than 100 ms would: %d",
          last(PADMAP_MOUSE, EV_REL, REL_X, 0));
    padmap_event(&m, 0, EV_KEY, BTN_TR, 1);
    CHECK(last(PADMAP_MOUSE, EV_KEY, BTN_LEFT, -1) == 1 && count(PADMAP_PAD, EV_KEY, BTN_TR) == 0, "R1 is a left click");
    padmap_event(&m, 0, EV_KEY, BTN_TR, 0);
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 1);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 1);
    CHECK(m.mouse == 0, "combo turns it off");

    /* a resting pointer wants no ticks; a moving one does */
    setup(&m, "mouse=1 mouse_combo=314,318 deadzone=10");
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 1);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 1);
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 0);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 0);
    CHECK(m.mouse == 1 && padmap_tick(&m, 10, 10) == 0, "mouse mode at rest: no ticks wanted");
    stick(&m, ABS_RX, 32767, ABS_RY, 0);
    CHECK(padmap_tick(&m, 20, 0) == 1, "stick off centre: ticks wanted");
    stick(&m, ABS_RX, 1000, ABS_RY, 0);   /* back inside the dead zone */
    CHECK(padmap_tick(&m, 30, 10) == 0, "back at rest: no more ticks");

    /* R1 held across a switch into or out of mouse mode is let go where it was pressed: nothing stays down */
    setup(&m, "mouse=1 mouse_combo=314,318");
    padmap_event(&m, 0, EV_KEY, BTN_TR, 1);
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 1);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 1);
    CHECK(m.mouse == 1 && last(PADMAP_PAD, EV_KEY, BTN_TR, -1) == 0, "pad's R1 released on entering mouse mode");
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 0);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 0);
    padmap_event(&m, 0, EV_KEY, BTN_TR, 0);
    padmap_event(&m, 0, EV_KEY, BTN_TR, 1);
    CHECK(last(PADMAP_MOUSE, EV_KEY, BTN_LEFT, -1) == 1, "R1 clicks in mouse mode");
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 1);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 1);
    CHECK(m.mouse == 0 && last(PADMAP_MOUSE, EV_KEY, BTN_LEFT, -1) == 0, "mouse button released on leaving mouse mode");

    /* mouse mode is off unless enabled: the combination is then only keys */
    setup(&m, "abxy=1");
    padmap_event(&m, 0, EV_KEY, BTN_SELECT, 1);
    padmap_event(&m, 0, EV_KEY, BTN_THUMBR, 1);
    CHECK(m.mouse == 0, "no mouse mode unless asked for");

    /* events dropped by the kernel (SYN_DROPPED): the partial report is skipped, the caller is asked to resync at
     * the next SYN_REPORT, and the pad's state then releases what was released in the gap (abxy=1: A comes out as B) */
    setup(&m, "abxy=1");
    padmap_event(&m, 0, EV_KEY, BTN_A, 1);
    padmap_event(&m, 0, EV_KEY, BTN_X, 1);
    padmap_event(&m, 0, EV_SYN, SYN_REPORT, 0);
    CHECK(last(PADMAP_PAD, EV_KEY, BTN_B, -1) == 1, "A held (as B)");
    CHECK(padmap_event(&m, 0, EV_SYN, SYN_DROPPED, 0) == 0, "SYN_DROPPED: nothing to do yet");
    nr = 0;
    padmap_event(&m, 0, EV_KEY, BTN_X, 0);   /* part of the broken report: dropped */
    CHECK(nr == 0, "the partial report is not passed on");
    CHECK(padmap_event(&m, 0, EV_SYN, SYN_REPORT, 0) == 1, "resync asked for at the next report");
    {
        unsigned char keys[KEY_CNT / 8 + 1] = {0}, have[ABS_CNT / 8 + 1] = {0};
        int abs[ABS_CNT] = {0};
        keys[BTN_X / 8] |= (unsigned char)(1 << (BTN_X % 8));   /* X still held, A released in the gap */
        have[ABS_X / 8] |= (unsigned char)(1 << (ABS_X % 8));
        abs[ABS_X] = 32767;                                       /* and the stick moved */
        padmap_resync(&m, 0, keys, sizeof keys, abs, have, sizeof have);
        CHECK(last(PADMAP_PAD, EV_KEY, BTN_B, -1) == 0, "resync: A's lost release sent (as B)");
        CHECK(count(PADMAP_PAD, EV_KEY, BTN_Y) == 0, "resync: X, still held, not sent again");
        CHECK(last(PADMAP_PAD, EV_ABS, ABS_X, 0) >= 32000, "resync: the stick's new position sent");
        CHECK(R[nr - 1].type == EV_SYN && R[nr - 1].code == SYN_REPORT, "resync ends with a report");
    }
    CHECK(padmap_event(&m, 0, EV_SYN, SYN_REPORT, 0) == 0, "back to normal after the resync");

    printf("padmap-test: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}

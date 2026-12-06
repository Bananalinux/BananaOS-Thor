/*
 * padff on a PC: a stand-in real pad that hands out its own effect ids, and the virtual pad's uploads, updates,
 * plays, erases and gain going through to it. Built and run by tests/hwd-test.sh.
 */
#include "../padff.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* the stand-in real pad: 4 slots, ids handed out from 10 up so they never equal the virtual ones */
struct fake {
    int used[4];
    struct ff_effect slot[4];
    int fail_next;
    int erased, last_code, last_value, events;
};

static int f_upload(void *ctx, struct ff_effect *e)
{
    struct fake *f = ctx;
    if (f->fail_next) {
        f->fail_next = 0;
        return -ENOSPC;
    }
    if (e->id >= 0) {                     /* an update: the slot must be the pad's */
        if (e->id < 10 || e->id > 13 || !f->used[e->id - 10])
            return -EINVAL;
        f->slot[e->id - 10] = *e;
        return 0;
    }
    for (int i = 0; i < 4; i++)
        if (!f->used[i]) {
            f->used[i] = 1;
            e->id = (short)(10 + i);
            f->slot[i] = *e;
            return 0;
        }
    return -ENOSPC;
}

static int f_erase(void *ctx, int id)
{
    struct fake *f = ctx;
    if (id < 10 || id > 13 || !f->used[id - 10])
        return -EINVAL;
    f->used[id - 10] = 0;
    f->erased++;
    return 0;
}

static void f_event(void *ctx, int code, int value)
{
    struct fake *f = ctx;
    f->last_code = code;
    f->last_value = value;
    f->events++;
}

static struct ff_effect rumble(int id, int strong)
{
    struct ff_effect e;
    memset(&e, 0, sizeof e);
    e.type = FF_RUMBLE;
    e.id = (short)id;
    e.u.rumble.strong_magnitude = (unsigned short)strong;
    e.replay.length = 200;
    return e;
}

int main(void)
{
    struct fake fk;
    struct padff ff;
    struct padff_ops ops = {f_upload, f_erase, f_event};
    struct ff_effect e;
    memset(&fk, 0, sizeof fk);
    padff_init(&ff, &ops, &fk);

    /* an upload: the real pad's id is remembered for the virtual one */
    e = rumble(0, 0x8000);
    CHECK(padff_upload(&ff, &e) == 0, "upload");
    CHECK(ff.real[0] == 10 && fk.slot[0].u.rumble.strong_magnitude == 0x8000, "virtual 0 is real 10");
    e = rumble(1, 0x4000);
    CHECK(padff_upload(&ff, &e) == 0 && ff.real[1] == 11, "virtual 1 is real 11");

    /* an update of virtual 0 changes real 10 in place, no new slot */
    e = rumble(0, 0xffff);
    CHECK(padff_upload(&ff, &e) == 0 && ff.real[0] == 10 && fk.slot[0].u.rumble.strong_magnitude == 0xffff &&
          !fk.used[2], "update in place");

    /* play and stop go to the real id */
    padff_event(&ff, 1, 1);
    CHECK(fk.last_code == 11 && fk.last_value == 1, "play virtual 1 plays real 11");
    padff_event(&ff, 1, 0);
    CHECK(fk.last_code == 11 && fk.last_value == 0, "stop");
    /* an id never uploaded: nothing reaches the real pad */
    fk.events = 0;
    padff_event(&ff, 5, 1);
    CHECK(fk.events == 0, "unknown id dropped");
    padff_event(&ff, 999, 1);
    CHECK(fk.events == 0, "out of range dropped");
    /* gain and autocenter pass as they are */
    padff_event(&ff, FF_GAIN, 0xc000);
    CHECK(fk.last_code == FF_GAIN && fk.last_value == 0xc000, "gain passed");

    /* the real pad refuses: the error goes back to the game, nothing mapped */
    fk.fail_next = 1;
    e = rumble(2, 1);
    CHECK(padff_upload(&ff, &e) == -ENOSPC && ff.real[2] == -1, "refused upload");
    CHECK(padff_erase(&ff, 2) == 0, "erasing what never reached the pad is fine");
    e = rumble(PADFF_MAX, 1);
    CHECK(padff_upload(&ff, &e) == -EINVAL, "virtual id out of range");

    /* erase frees the real slot and the mapping */
    CHECK(padff_erase(&ff, 0) == 0 && ff.real[0] == -1 && !fk.used[0], "erase");
    fk.events = 0;
    padff_event(&ff, 0, 1);
    CHECK(fk.events == 0, "erased id no longer plays");

    /* the layer stops: every effect left on the real pad is erased */
    e = rumble(3, 7);
    padff_upload(&ff, &e);
    fk.erased = 0;
    padff_clear(&ff);
    CHECK(fk.erased == 2 && !fk.used[0] && !fk.used[1] && !fk.used[2] && !fk.used[3], "clear: %d erased", fk.erased);

    printf("padff-test: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}

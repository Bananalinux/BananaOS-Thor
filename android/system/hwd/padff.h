/*
 * padff: force feedback through the remap layer (pad.c). A game uploads, plays and erases effects on the virtual pad
 * ("Hypnos Pad", uinput); the kernel hands each upload and erase to hypnos-hwd (EV_UINPUT UI_FF_UPLOAD/UI_FF_ERASE),
 * and each play arrives as an EV_FF event. This passes them to the real pad: an effect id on the virtual pad maps
 * to the id the real pad gave the same effect. Pure (the real pad is behind ops), so tests/padff-test.c runs it on
 * a PC.
 *
 * AYN's built-in pad (kernel/ayn common-modules moorechip-joystick.c) has no force feedback: the Thor's rumble is
 * the system vibrator, which the remap layer does not touch. This is for a pad that has it.
 */
#ifndef HYPNOS_PADFF_H
#define HYPNOS_PADFF_H

#include <linux/input.h>

#define PADFF_MAX 64   /* effect ids on the virtual pad: 0..PADFF_MAX-1 (ff_effects_max is capped to this) */

struct padff_ops {
    int (*upload)(void *ctx, struct ff_effect *e);   /* e->id -1: new; the real id written back. 0 or -errno */
    int (*erase)(void *ctx, int id);                  /* 0 or -errno */
    void (*event)(void *ctx, int code, int value);    /* EV_FF to the real pad: play/stop an id, or gain/autocenter */
};

struct padff {
    int real[PADFF_MAX];          /* the real pad's id for each virtual id, -1 none */
    struct padff_ops ops;
    void *ctx;
};

void padff_init(struct padff *f, const struct padff_ops *ops, void *ctx);
/* UI_FF_UPLOAD: e is the effect as uploaded to the virtual pad (e->id the virtual id); 0 or -errno for retval */
int padff_upload(struct padff *f, const struct ff_effect *e);
/* UI_FF_ERASE: the virtual id; 0 or -errno */
int padff_erase(struct padff *f, int virt_id);
/* EV_FF written to the virtual pad */
void padff_event(struct padff *f, int code, int value);
/* every effect erased from the real pad (the layer stops) */
void padff_clear(struct padff *f);

#endif

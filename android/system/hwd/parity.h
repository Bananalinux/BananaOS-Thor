/*
 * The stock Thor's features LineageOS 24.0 lacks or scatters, behind hypnos-hwd's socket (PROTOCOL.md, "Stock
 * parity"; docs/gaming-lineage/parity.md is the checklist):
 *   PAD     the pad's own settings on AYN's moorechip driver (layout, trigger mode and threshold, M1/M2, "ban on
 *           use" ignore mask, calibration), kept and put back at every start; the remap layer (padmap.h)
 *   TOUCH   either digitiser's touches kept from Android (EVIOCGRAB on its evdev node), and given back
 *   BYPASS  "direct power supply": the battery not charged while the charger runs the handheld
 * Panels off, dock mode and brightness are not here: they belong to the framework (device states, DisplayManager;
 * android/system/sepolicy/README.md), which ThorMenu drives.
 * Kept in <state_file>.parity, apart from hw.c's settings.
 */
#ifndef HYPNOS_HWD_PARITY_H
#define HYPNOS_HWD_PARITY_H

#include "hw.h"
#include "padff.h"
#include "padmap.h"

struct parity_config {
    char joystick[HWD_PATH];     /* class/moorechip-joystick/joystick */
    char touch_top[64];          /* the digitisers' input names: fts_ts, fts_ts_secondary */
    char touch_bottom[64];
    char battery_class[HWD_PATH];   /* class/qcom-battery (charging_enabled) */
    char battery_psy[HWD_PATH];  /* class/power_supply/battery (capacity) */
    char pad_name[128];          /* the built-in pad's input name: "Xbox Wireless Controller" */
    int bypass_floor_pct;        /* under this, bypass gives way and the battery charges (15) */
    int bypass_resume_pct;       /* and bypass comes back at this (20) */
    char reassert_ms[64];        /* after start, when the pad and lights are checked and put back ("10000,30000,...") */
};

struct parity_state {
    /* the pad: empty or -1 means "never set here": left as the kernel or AynParts has it */
    char layout[16], triggers[16], m1[24], m2[24], ignore[16], calibration[160];
    int threshold;
    char remap[512];             /* padmap's words; empty: the layer is off */
    int bypass;                  /* asked for */
};

struct parity {
    struct parity_config cfg;
    struct parity_state st;
    char state_file[HWD_PATH + 16];
    /* running */
    int bypass_held;             /* bypass suspended: the battery under the floor */
    int touch_fd[2];             /* top, bottom: the grabbed digitiser (touch off), or -1 (not kept across starts) */
    struct padmap map;
    int pad_fd, ui_pad_fd, ui_mouse_fd;   /* the grabbed pad, the virtual pad and mouse (uinput) */
    int ff_on;                   /* the real pad has force feedback, passed through (padff.h) */
    struct padff ff;
    char pad_path[HWD_PATH];
    long long next_bypass, next_remap;
    int watch_fd;                /* inotify on the pad's nodes: another writer (AynParts) is answered at once */
    long long started_ms;        /* for reassert_ms */
    int reassert_done;           /* how many of reassert_ms have run */
};

void parity_init(struct parity *p, struct hwd *h, const char *conf);
void parity_apply(struct parity *p, struct hwd *h);
int parity_save(const struct parity *p);
/* a command line (argv as split by hypnos-hwd.c, raw the whole line): 1 if it was one of parity's, with the
 * reply in out */
int parity_command(struct parity *p, struct hwd *h, int argc, char **argv, const char *raw, char *out, size_t n);
/* the timers: the bypass floor, a remap waiting for its pad; returns the ms until it wants to run again */
int parity_tick(struct parity *p, struct hwd *h, long long now_ms);
void parity_caps(struct parity *p, struct hwd *h, char *out, size_t n);
void parity_stop(struct parity *p);   /* touch given back, the pad released */
/* another writer of the pad's nodes: kept settings written back, a new calibration taken in. Returns how many
 * nodes it changed. parity_watch_read drains the inotify fd (P.watch_fd, polled by hypnos-hwd.c) and runs it. */
int parity_reconcile(struct parity *p, struct hwd *h);
void parity_watch_read(struct parity *p, struct hwd *h);

/* the device side (pad.c): the remap layer's grab and uinput devices; the digitisers' grab */
int pad_remap_start(struct parity *p, struct hwd *h);   /* 0, or -1 if the pad or uinput isn't there */
void pad_remap_stop(struct parity *p);
void pad_remap_read(struct parity *p, long long now_ms);
void pad_remap_ui_read(struct parity *p);   /* the virtual pad's fd (poll it while ff_on): a game's rumble */
int pad_remap_tick(struct parity *p, long long now_ms, int elapsed_ms);   /* 1 while it wants ticks */
int input_open_by_name(struct hwd *h, const char *name, char *path, size_t n);   /* an fd, or -1 */

#endif

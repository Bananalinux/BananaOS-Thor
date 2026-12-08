/*
 * The glue between the per-game profiles (gameprof.h) and hypnos-hwd (android/system/hwd), which calls it in five
 * places (docs/gaming-lineage/gaming.md, "Integration into hypnos-hwd"):
 *
 *   gameprof_hwd_init(&H, broadcast)              in main(), after hwd_apply_all()
 *   } else if (eq(cmd, "PROFILE")) {              in command():
 *       int r = gameprof_hwd_command(argc, argv, out, sizeof out, now_ms());
 *       ... "OK <out>" for 0, "ERR badarg profile" for -1, "ERR failed profile" for -3
 *   gameprof_hwd_tick(now) / gameprof_hwd_deadline()   in the poll loop's timers
 *   gameprof_hwd_state_save(&H)                   instead of hwd_state_save(&H) in save()
 *   gameprof_hwd_restore_now()                    before the daemon exits (optional: the next start re-reads the
 *                                                 kept baseline anyway)
 */
#ifndef HYPNOS_GAMEPROF_HWD_H
#define HYPNOS_GAMEPROF_HWD_H

#include "gameprof.h"

struct hwd;

/* where the lists are (HYPNOS_GAMEPROF_SYS / HYPNOS_GAMEPROF_USER override them, for the tests) */
#define GAMEPROF_SYS_FILE "/system_ext/etc/hypnos/game-profiles.conf"
#define GAMEPROF_USER_FILE "/data/misc/hypnos/game-profiles.conf"

void gameprof_hwd_init(struct hwd *h, void (*broadcast)(const char *line));
int gameprof_hwd_command(int argc, char **argv, char *out, size_t n, long long now_ms);
long long gameprof_hwd_tick(long long now_ms);   /* the next deadline (ms), or -1 */
long long gameprof_hwd_deadline(void);
int gameprof_hwd_state_save(struct hwd *h);
void gameprof_hwd_restore_now(void);
/* GAME START / GAME END's perf and system: 1 when the profile in front sets that key (kept for after the game,
 * nothing to write now), 0 when the caller writes it (gp_session_set) */
int gameprof_hwd_session(const char *key, const char *val);
struct gameprof *gameprof_hwd_profiles(void);   /* for tests and STATS-like reporting */

#endif

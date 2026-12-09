/*
 * The fallback for knowing what is in the foreground without the Thor menu: the packages whose processes are in
 * the top-app cpuset (Android's task profiles move the resumed apps' processes there: on the Thor, the game on the
 * top screen and the frontend on the bottom one). Off by default (game-profiles.conf: poll_ms = 0); the normal
 * source is the menu's "PROFILE FOREGROUND". Meant for bring-up and for builds without the menu.
 *
 * What it needs on the device (docs/gaming-lineage/gaming.md, "Integration"): read access to /dev/cpuset (SELinux
 * type cgroup) and to apps' /proc/<pid>/cmdline (proc is mounted hidepid=invisible, gid=readproc, so the daemon
 * needs the readproc group; SELinux: r_dir_file(hypnos_hwd, appdomain)).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "gameprof.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int read_name(const char *proc_root, long pid, char *out, size_t n)
{
    char path[GP_PATH];
    snprintf(path, sizeof path, "%s/%ld/cmdline", proc_root, pid);
    FILE *f = fopen(path, "re");
    if (!f)
        return -1;
    size_t r = fread(out, 1, n - 1, f);
    fclose(f);
    /* a name that doesn't fit (no end and no ":" in what was read): cut short it could be another package's */
    if (r == n - 1 && !memchr(out, 0, r) && !memchr(out, ':', r))
        return -1;
    out[r] = 0;                     /* cmdline is NUL-separated: the first word is the process name */
    out[strcspn(out, ":")] = 0;     /* "com.example.game:remote" belongs to com.example.game */
    return gp_valid_pkg(out) && strchr(out, '.') ? 0 : -1;   /* app processes are named after their package */
}

int gp_topapp_read(const char *dev_root, const char *proc_root, char pkgs[][GP_PKG], int max)
{
    static const char *const files[] = {"cpuset/top-app/cgroup.procs", "cpuset/top-app/tasks"};
    char path[GP_PATH], line[32], name[GP_PKG];
    FILE *f = NULL;
    int n = 0;
    for (unsigned i = 0; i < sizeof files / sizeof files[0] && !f; i++) {
        snprintf(path, sizeof path, "%s/%s", dev_root, files[i]);
        f = fopen(path, "re");
    }
    if (!f)
        return -1;
    while (n < max && fgets(line, sizeof line, f)) {
        char *end;
        long pid = strtol(line, &end, 10);
        if (pid <= 0 || read_name(proc_root, pid, name, sizeof name))
            continue;
        int dup = 0;
        for (int j = 0; j < n && !dup; j++)
            dup = !strcmp(pkgs[j], name);
        if (!dup)
            snprintf(pkgs[n++], GP_PKG, "%s", name);
    }
    fclose(f);
    return n;
}

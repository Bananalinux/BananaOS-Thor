#!/bin/sh
# HypnOS home/boot: the boot's milestones on a Thor, in milliseconds since the kernel started, from the logs
# Android already writes (docs/gaming-lineage/home-boot.md, "Measuring the boot"). Run it on the computer:
#
#   boot-markers.sh [-s SERIAL] [--home PACKAGE]   capture from a Thor that has just booted (adb), then print
#   boot-markers.sh --from DIR [--home PACKAGE]    print from a capture made earlier (DIR/events.log, DIR/main.log,
#                                                  DIR/bootstat.txt; the live mode saves exactly these, in ./boot-<time>)
#
# PACKAGE is the HOME app (org.hypnos.launcher for HypnosLauncher, rip.moth.cocoonshell for Cocoon) whose first
# "Displayed" line marks "the launcher on screen". Without --home the first "Displayed" line of any app is printed.
#
# Sources (frameworks/base at lineage-24.0):
#   events log  boot_progress_* (am/EventLogTags.logtags and EventLogTags.logtags, value = uptime ms),
#               wm_boot_animation_done (wm/EventLogTags.logtags 31007, written when the animation has stopped and
#               WindowManager enables the screen and input), wm_activity_launch_time (30009)
#   main log    "ActivityTaskManager: Displayed <component> for user 0: +XmsYms" (ActivityMetricsLogger.logAppDisplayed;
#               the line's own uptime stamp is when the first frame was drawn), "ThemeHomeDelay" lines:
#               "not delayable" (ActivityManagerService: the wait is off, the normal case here), "ThemeOverlayController
#               ready" (SystemUI released Home), "not responding" (Home waited the full 15 s: a bug to fix)
#   bootstat    boot_complete (sys.boot_completed, set by ActivityManagerService.finishBooting), in seconds
#
# The logs must be read soon after boot: the ring buffers are small. Exit status 2 when no marker was found.

set -eu

serial=""
home=""
from=""
while [ $# -gt 0 ]; do
    # (an option without its value would otherwise stop the script on set -u with status 2: "no marker found")
    case "$1" in -s|--home|--from) [ $# -ge 2 ] || { echo "boot-markers: $1 needs a value" >&2; exit 1; } ;; esac
    case "$1" in
        -s) serial="$2"; shift 2 ;;
        --home) home="$2"; shift 2 ;;
        --from) from="$2"; shift 2 ;;
        -h|--help) sed -n '2,/^$/{/^#/p;}' "$0"; exit 0 ;;   # the header comment, up to the first blank line
        *) echo "boot-markers: unknown argument $1" >&2; exit 1 ;;
    esac
done

if [ -z "$from" ]; then
    adb="adb"
    [ -n "$serial" ] && adb="adb -s $serial"
    from="boot-$(date +%Y%m%d-%H%M%S)"
    mkdir -p "$from"
    $adb wait-for-device
    $adb logcat -b events -d -v uptime > "$from/events.log"
    $adb logcat -b main -b system -d -v uptime > "$from/main.log"
    $adb shell bootstat -p > "$from/bootstat.txt" 2>/dev/null || true
    echo "boot-markers: saved in $from" >&2
fi

for f in events.log main.log; do
    [ -r "$from/$f" ] || { echo "boot-markers: $from/$f missing" >&2; exit 1; }
done
[ -r "$from/bootstat.txt" ] || : > "$from/bootstat.txt"

awk -v home="$home" '
    # logcat -v uptime: "  12.345  pid  tid L tag: message"; the first field is uptime in seconds
    function stamp_ms(s) { return int(s * 1000 + 0.5) }
    function put(name, ms) { if (!(name in seen)) { seen[name] = 1; order[++n] = name; when[name] = ms } }

    FILENAME ~ /events\.log$/ && /boot_progress_[a-z_]+: / {
        for (i = 1; i <= NF; i++) if ($i ~ /^boot_progress_[a-z_]+:$/) { name = $i; sub(/:$/, "", name); put(name, $(i + 1) + 0) }
        next
    }
    FILENAME ~ /events\.log$/ && /wm_boot_animation_done: / {
        for (i = 1; i <= NF; i++) if ($i == "wm_boot_animation_done:") put("wm_boot_animation_done (screen + input on)", $(i + 1) + 0)
        next
    }
    FILENAME ~ /main\.log$/ && /ThemeHomeDelay/ {
        if (/not delayable/) put("ThemeHomeDelay off (Home not held)", stamp_ms($1))
        else if (/not responding/) put("ThemeHomeDelay TIMEOUT (Home held 15 s for SystemUI theme)", stamp_ms($1))
        else if (/ready with user|notified ThemeOverlayController/) put("ThemeHomeDelay released (SystemUI theme ready)", stamp_ms($1))
        next
    }
    FILENAME ~ /main\.log$/ && / Displayed / {
        for (i = 1; i <= NF; i++) if ($i == "Displayed") comp = $(i + 1)
        if (home != "" && index(comp, home "/") == 1) put("home first frame (" comp ")", stamp_ms($1))
        else if (home == "") put("first Displayed (" comp ")", stamp_ms($1))
        next
    }
    FILENAME ~ /bootstat\.txt$/ && /boot_complete[a-z_]*:/ {
        if ($1 == "boot_complete:") put("sys.boot_completed (bootstat, s resolution)", ($2 + 0) * 1000)
        next
    }
    END {
        if (n == 0) { print "boot-markers: no marker found" > "/dev/stderr"; exit 2 }
        # sort by time (insertion sort: a dozen lines)
        for (i = 1; i <= n; i++) { k = order[i]; j = i - 1
            while (j > 0 && when[order[j]] > when[k]) { order[j + 1] = order[j]; j-- }
            order[j + 1] = k }
        printf "%10s  %s\n", "ms", "marker"
        for (i = 1; i <= n; i++) printf "%10d  %s\n", when[order[i]], order[i]
    }
' "$from/events.log" "$from/main.log" "$from/bootstat.txt"

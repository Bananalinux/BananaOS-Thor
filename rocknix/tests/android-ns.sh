#!/bin/sh
# banana-android's mount safety (the 2026-11-30 Thor outage: rbind copies of /dev and /sys stayed shared, and their
# unmount took the host's /dev/pts, cgroups... with it). Checks:
# - shared_under finds mounts that still propagate (shared:N) under a prefix in a mountinfo file;
# - open_view refuses, before any mount, when the namespace holder is not in a mount namespace of its own;
# - mount_view refuses to mount in a namespace that still propagates.
HERE=$(cd "$(dirname "$0")/.." && pwd)
B=$HERE/android/banana-android
fail=0
T=$(mktemp -d)
cat > "$T/mountinfo" <<'MI'
22 1 259:3 / / rw,noatime shared:1 - ext4 /dev/sda19 rw
23 22 0:5 / /dev rw,nosuid shared:2 - devtmpfs devtmpfs rw
24 23 0:21 / /dev/pts rw,nosuid shared:3 - devpts devpts rw
40 22 0:30 / /run/banana-android/root rw master:5 - ext4 /dev/sda19 rw
41 40 0:5 / /run/banana-android/root/dev rw - devtmpfs devtmpfs rw
42 41 0:21 / /run/banana-android/root/dev/pts rw shared:3 - devpts devpts rw
43 40 0:31 / /run/banana-android/root/sys rw master:7 - sysfs sysfs rw
MI
out=$(BA_LIB=1 sh -c ". '$B'; shared_under /run/banana-android/root '$T/mountinfo'")
[ "$out" = /run/banana-android/root/dev/pts ] || { echo "FAIL android-ns: shared_under gave '$out'"; fail=1; }
out=$(BA_LIB=1 sh -c ". '$B'; shared_under /nonexistent '$T/mountinfo'")
[ -z "$out" ] || { echo "FAIL android-ns: shared_under false positive '$out'"; fail=1; }
[ "$(BA_LIB=1 sh -c ". '$B'; shared_under / '$T/mountinfo'" | wc -l)" = 4 ] || { echo "FAIL android-ns: shared_under / count"; fail=1; }

# fake tools: unshare runs the holder WITHOUT a new namespace; every mount is logged
mkdir -p "$T/bin" "$T/home/host/usr/bin" "$T/home/kmod" "$T/run"
touch "$T/home/host/usr/bin/waydroid" "$T/home/host/usr/bin/env"; chmod +x "$T/home/host/usr/bin/waydroid"
printf '#!/bin/sh\necho "mount $*" >> %s/mounts.log\n' "$T" > "$T/bin/mount"
printf '#!/bin/sh\nwhile [ "${1#-}" != "$1" ]; do [ "$1" = --propagation ] && shift; shift; done\nexec "$@"\n' > "$T/bin/unshare"
printf '#!/bin/sh\nexec "$@"\n' > "$T/bin/setsid"
chmod +x "$T/bin/"*
PATH=$T/bin:$PATH BA_SELF=$B BA_HOME=$T/home BA_RUN=$T/run BA_LIB=1 sh -c ". '$B'; open_view" > "$T/out" 2>&1
rc=$?
[ $rc != 0 ] || { echo "FAIL android-ns: open_view accepted a holder in the host's namespace"; fail=1; }
grep -q "shares ROCKNIX's mount namespace" "$T/out" || { echo "FAIL android-ns: wrong refusal: $(cat "$T/out")"; fail=1; }
[ ! -s "$T/mounts.log" ] || { echo "FAIL android-ns: mounted before the checks: $(cat "$T/mounts.log")"; fail=1; }
[ -z "$(cat "$T/run/ns.pid" 2>/dev/null)" ] || ! kill -0 "$(cat "$T/run/ns.pid")" 2>/dev/null ||
    { echo "FAIL android-ns: holder left running"; kill "$(cat "$T/run/ns.pid")"; fail=1; }

# mount_view in a namespace whose / still propagates (the real /proc/self/mountinfo here is shared on most systems;
# use a copy of the fake one through a tiny awk shim is not possible, so check the guard text instead)
grep -q 'shared_under / /proc/self/mountinfo' "$B" || { echo "FAIL android-ns: mount_view lost its propagation guard"; fail=1; }

# ROCKNIX has no standalone `test`/`[` binary (shell builtins only): whatever nsenter or chroot executes must be a
# real program, so checks go through `sh -c` (run 2 on 2026-11-30 waited for dbus forever on `in_ns test -S`).
bad=$(grep -nE '(in_ns|in_root|nsenter[^|;]* -m|chroot "?\$[A-Z_]+"?)[[:space:]]+(test|\[|cd|read|export|set|exit|\.)[[:space:]]' "$B")
[ -z "$bad" ] || { echo "FAIL android-ns: a shell builtin run through nsenter/chroot: $bad"; fail=1; }
printf 'x() { in_ns test -S /a; }\n' > "$T/bad.sh"
grep -qE '(in_ns|in_root|nsenter[^|;]* -m|chroot "?\$[A-Z_]+"?)[[:space:]]+(test|\[|cd|read|export|set|exit|\.)[[:space:]]' "$T/bad.sh" ||
    { echo "FAIL android-ns: the builtin check misses 'in_ns test'"; fail=1; }

# shared propagation may only ever be switched on for the view itself (inside its own namespace)
bad=$(grep -nE 'rshared|make-shared|MS_SHARED' "$B" | grep -vE '^[0-9]+:[[:space:]]*#' | grep -v 'MS_REC, MS_SHARED = ' | grep -v 'MS_REC | MS_SHARED' )
[ -z "$bad" ] || { echo "FAIL android-ns: shared propagation set somewhere unexpected: $bad"; fail=1; }
grep -q "MS_REC | MS_SHARED, None) != 0:" "$B" && grep -q "' \"\$ROOT\" ||" "$B" ||
    { echo "FAIL android-ns: the view (only) is not made shared"; fail=1; }
# the propagation helper itself, on a path that is no mount point: must fail cleanly (not crash, not succeed)
helper=$(awk "/python3 -I -c 'import ctypes/,/strerror/" "$B" | sed "1s/.*python3 -I -c '//; \$s/' \"\\\$ROOT\" ||\$//")
err=$(python3 -I -c "$helper" /nonexistent-ba-path 2>&1) && { echo "FAIL android-ns: propagation helper succeeded on a bad path"; fail=1; }
case "$err" in "mount propagation: "*) ;; *) echo "FAIL android-ns: propagation helper: $err"; fail=1;; esac

# android_pid: the first servicemanager (else surfaceflinger, zygote) that can see /apex's linker; never one without
P=$T/proc; mkdir -p "$P/10/r/apex/com.android.runtime/bin" "$P/20/r/apex/com.android.runtime/bin" "$P/5" "$P/30"
printf '/system/bin/servicemanager\0' > "$P/5/cmdline"; ln -s /nonexistent "$P/5/root"         # early ns, no /apex
printf '/system/bin/surfaceflinger\0' > "$P/10/cmdline"; ln -s "$P/10/r" "$P/10/root"
touch "$P/10/r/apex/com.android.runtime/bin/linker64"
printf '/system/bin/servicemanager\0/dev/binder\0' > "$P/20/cmdline"; ln -s "$P/20/r" "$P/20/root"
touch "$P/20/r/apex/com.android.runtime/bin/linker64"
printf 'sh\0' > "$P/30/cmdline"
got=$(BA_PROC=$P BA_LIB=1 sh -c ". '$B'; android_pid")
[ "$got" = 20 ] || { echo "FAIL android-ns: android_pid gave '$got', want 20 (servicemanager with /apex)"; fail=1; }
rm -rf "$P/20"
got=$(BA_PROC=$P BA_LIB=1 sh -c ". '$B'; android_pid")
[ "$got" = 10 ] || { echo "FAIL android-ns: android_pid fallback gave '$got', want 10"; fail=1; }
rm -rf "$P/10"
BA_PROC=$P BA_LIB=1 sh -c ". '$B'; android_pid" > /dev/null && { echo "FAIL android-ns: android_pid accepted a process without /apex"; fail=1; }
rm -rf "$T"
[ $fail = 0 ] && echo "android-ns: all passed"
exit $fail

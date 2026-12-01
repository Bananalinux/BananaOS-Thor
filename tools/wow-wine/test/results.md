# copied-syscall regression test: red before, green after

Host: x86_64 Ubuntu 24.04; the aarch64 Wine trees run through qemu-user 8.2 (binfmt_misc). Command: `tools/wow-wine/test/run-test.sh <files dir> <new prefix>`. Each run makes a fresh prefix (`wineboot -i`), then runs `C:\copied-syscall.exe`. Exit 0 = pass, 1 = the bug, 2 = could not run. These are the runs on the final trees, after the code-review fixes.

## Red: GE-Proton11-12-aarch64 release (the Wine on the Thor)

GE's release asset `GE-Proton11-12-aarch64.tar.gz` (its published SHA-512 `a6b1ce66…09bcc` checked), its `files/`. Run against a Debian 13 arm64 root, because it needs glibc 2.38.

```
wine: wine-11.0 (Staging)
-- main thread
    NtQuerySystemTime: 6 instructions: d2800b48 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    NtClose: 6 instructions: d28001e8 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    exception c0000005 at pc 00000000007F000C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtQuerySystemTime: status e0dead01, original 134406414305691148, copy 0
    exception c0000005 at pc 00000000007F010C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtClose on a bad handle: status e0dead01 (want c0000008)
-- new thread
    NtQuerySystemTime: 6 instructions: d2800b48 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    NtClose: 6 instructions: d28001e8 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    exception c0000005 at pc 00000000007F000C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtQuerySystemTime: status e0dead01, original 134406414305782082, copy 0
    exception c0000005 at pc 00000000007F010C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtClose on a bad handle: status e0dead01 (want c0000008)
FAILED: 4 failure(s)
exit code: 1
```

## Red: the same tree built by `build.sh` without the patch (`STOCK=1`)

`wine-GE-Proton11-12-aarch64-stock.tar.zst` (SHA-256 `ec82fd9ae7672c7a99068c16538466f2a77a406e621abbf082b29fd32b9a1be9`, not published), run against the Debian 12 sysroot (glibc 2.36).

```
wine: wine-11.0 (Staging)
-- main thread
    NtQuerySystemTime: 6 instructions: d2800b48 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    NtClose: 6 instructions: d28001e8 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    exception c0000005 at pc 00000000007F000C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtQuerySystemTime: status e0dead01, original 134406414485293628, copy 0
    exception c0000005 at pc 00000000007F010C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtClose on a bad handle: status e0dead01 (want c0000008)
-- new thread
    NtQuerySystemTime: 6 instructions: d2800b48 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    NtClose: 6 instructions: d28001e8 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    exception c0000005 at pc 00000000007F000C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtQuerySystemTime: status e0dead01, original 134406414485384825, copy 0
    exception c0000005 at pc 00000000007F010C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtClose on a bad handle: status e0dead01 (want c0000008)
FAILED: 4 failure(s)
exit code: 1
```

## Green: `build.sh` with the patch

`wine-GE-Proton11-12-aarch64-wow.tar.zst` (SHA-256 `82a3e0789bfda781fc9e7bf386ce7cce03eca8a2f884226d65ef65c832afb7a6`, the same from two from-scratch builds), run against the Debian 12 sysroot (glibc 2.36).

```
wine: wine-11.0 (Staging)
-- main thread
    NtQuerySystemTime: 5 instructions: d2800b48 aa1e03e9 f9417e50 d63f0200 d65f03c0
    NtClose: 5 instructions: d28001e8 aa1e03e9 f9417e50 d63f0200 d65f03c0
ok   copied NtQuerySystemTime: status 00000000, original 134406414639468223, copy 134406414639468386
ok   copied NtClose on a bad handle: status c0000008 (want c0000008)
-- new thread
    NtQuerySystemTime: 5 instructions: d2800b48 aa1e03e9 f9417e50 d63f0200 d65f03c0
    NtClose: 5 instructions: d28001e8 aa1e03e9 f9417e50 d63f0200 d65f03c0
ok   copied NtQuerySystemTime: status 00000000, original 134406414639544233, copy 134406414639544336
ok   copied NtClose on a bad handle: status c0000008 (want c0000008)
PASSED: 0 failure(s)
exit code: 0
```

## Wine's own ntdll tests, stock vs patched

`ntdll_test.exe` built from each tree (a side build with tests enabled; the patched tree's has the updated thunk
pattern in `virtual.c`), run under each tree's own Wine through qemu-user. These ran on the first builds. The review fixes since then changed the
build scripts and `winedump` (a host tool), not the runtime code under test:

| Unit | Stock (`STOCK=1`) | Patched |
|---|---|---|
| `time` | 10656 tests, 0 failures | 10656 tests, 0 failures |
| `sync` | 437 tests, 0 failures | 437 tests, 0 failures |
| `thread` | 51 tests, 0 failures; 13 of 14 runs, 1 qemu crash | 51 tests, 0 failures; 13 of 14 runs, 1 qemu crash |
| `exception` | 909 tests, 92 failures | 909 tests, 92 failures: the same 92 lines (only the register values printed differ) |
| `virtual`, `om`, `info` | qemu-user crashes early | qemu-user crashes early, at the same point |

So no difference that the patch causes, as far as qemu-user can run them. The `exception` failures are qemu-user's
(FP/NEON context contents, debug registers); `virtual`'s `test_syscalls` (which copies 32 bytes of a thunk and finds
syscall numbers by the thunk's pattern) is the one Wine test that touches the change and needs a real aarch64 Linux
box: the owner's Thor can run it (`wine ntdll_test.exe virtual`).

Note: under qemu-user, a program started from a path outside the prefix (e.g. `/tmp/x.exe`) crashed inside qemu on
both the stock and the patched Wine; `run-test.sh` therefore runs the test from `C:\`.

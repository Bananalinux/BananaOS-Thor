# copied-syscall regression test: red before, green after

Host: x86_64 Ubuntu 24.04, the aarch64 Wine trees run through qemu-user 8.2 (binfmt_misc), `tools/wow-wine/test/run-test.sh <files dir> <new prefix>`. Each run: a fresh prefix (`wineboot -i`), then `C:\copied-syscall.exe`. Exit 0 = pass, 1 = the bug.

## Red: GE-Proton11-12-aarch64 release (the Wine on the Thor)

GE's release asset `GE-Proton11-12-aarch64.tar.gz` (SHA-512 `a6b1ce66…09bcc`, as published), its `files/`, run against a Debian 13 arm64 root (it needs glibc 2.38).

```
wine: wine-11.0 (Staging)
-- main thread
    NtQuerySystemTime: 6 instructions: d2800b48 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    NtClose: 6 instructions: d28001e8 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    exception c0000005 at pc 00000000007F000C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtQuerySystemTime: status e0dead01, original 134406387638292373, copy 0
    exception c0000005 at pc 00000000007F010C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtClose on a bad handle: status e0dead01 (want c0000008)
-- new thread
    NtQuerySystemTime: 6 instructions: d2800b48 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    NtClose: 6 instructions: d28001e8 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    exception c0000005 at pc 00000000007F000C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtQuerySystemTime: status e0dead01, original 134406387638386140, copy 0
    exception c0000005 at pc 00000000007F010C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtClose on a bad handle: status e0dead01 (want c0000008)
FAILED: 4 failure(s)
exit code: 1
```

## Red: the same tree built by `build.sh` without the patch (`STOCK=1`)

`wine-GE-Proton11-12-aarch64-stock.tar.zst` (not published), run against the Debian 12 sysroot (glibc 2.36).

```
wine: wine-11.0 (Staging)
-- main thread
    NtQuerySystemTime: 6 instructions: d2800b48 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    NtClose: 6 instructions: d28001e8 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    exception c0000005 at pc 00000000007F000C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtQuerySystemTime: status e0dead01, original 134406391646143339, copy 0
    exception c0000005 at pc 00000000007F010C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtClose on a bad handle: status e0dead01 (want c0000008)
-- new thread
    NtQuerySystemTime: 6 instructions: d2800b48 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    NtClose: 6 instructions: d28001e8 aa1e03e9 58000090 f9400210 d63f0200 d65f03c0
    exception c0000005 at pc 00000000007F000C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtQuerySystemTime: status e0dead01, original 134406391646240146, copy 0
    exception c0000005 at pc 00000000007F010C (copy at 00000000007F0000), fault address 0000000000000000
FAIL copied NtClose on a bad handle: status e0dead01 (want c0000008)
FAILED: 4 failure(s)
exit code: 1
```

## Green: `build.sh` with the patch

`wine-GE-Proton11-12-aarch64-wow.tar.zst`, SHA-256 `d56f7454a8fa92f7c5a00486406759109ac1e51532ddead6ea6dc449f7ef42ba`, run against the Debian 12 sysroot (glibc 2.36).

```
wine: wine-11.0 (Staging)
-- main thread
    NtQuerySystemTime: 5 instructions: d2800b48 aa1e03e9 f9417e50 d63f0200 d65f03c0
    NtClose: 5 instructions: d28001e8 aa1e03e9 f9417e50 d63f0200 d65f03c0
ok   copied NtQuerySystemTime: status 00000000, original 134406387812101227, copy 134406387812101341
ok   copied NtClose on a bad handle: status c0000008 (want c0000008)
-- new thread
    NtQuerySystemTime: 5 instructions: d2800b48 aa1e03e9 f9417e50 d63f0200 d65f03c0
    NtClose: 5 instructions: d28001e8 aa1e03e9 f9417e50 d63f0200 d65f03c0
ok   copied NtQuerySystemTime: status 00000000, original 134406387812170025, copy 134406387812170126
ok   copied NtClose on a bad handle: status c0000008 (want c0000008)
PASSED: 0 failure(s)
exit code: 0
```

## Wine's own ntdll tests, stock vs patched

`ntdll_test.exe` built from each tree (a side build with tests enabled; the patched tree's has the updated thunk
pattern in `virtual.c`), run under each tree's own Wine through qemu-user:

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

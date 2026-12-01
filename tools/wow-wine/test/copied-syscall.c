/*
 * Regression test for the "copied syscall thunk" bug of aarch64 Wine (BananaOS, tools/wow-wine).
 *
 * WoW Forever's ARM64 client copies ntdll's Nt* syscall thunks and calls the copies. On Windows that works: an ARM64
 * thunk is "svc #n; ret" and has no position-dependent parts. Wine 11's aarch64 thunk loads the dispatcher through a
 * PC-relative literal placed after its "ret", so a copy of the thunk (the instructions up to and including "ret")
 * reads that literal from whatever follows the copy, and the call goes astray.
 *
 * This program copies the thunks of NtQuerySystemTime and NtClose, up to and including their "ret", into fresh
 * executable memory (zero-filled after the copy, as a fresh allocation is), calls the copies on the main thread and on
 * a new thread, and checks the results against the originals. A crash inside a copy is caught by a vectored exception
 * handler and reported as a failure (the thunk keeps the caller's return address in x9, so the handler can return to
 * the caller with an error status).
 *
 * Exit code 0: every check passed; 1: a check failed. Build: aarch64-w64-mingw32-clang -O2 -o copied-syscall.exe
 * copied-syscall.c (see run-test.sh). LGPL-2.1-or-later, like Wine.
 */

#include <windows.h>
#include <winternl.h>
#include <stdio.h>
#include <string.h>

#ifndef __aarch64__
#error "aarch64 Windows target only"
#endif

#define STATUS_COPY_CRASHED  ((NTSTATUS)0xE0DEAD01)
#ifndef STATUS_INVALID_HANDLE
#define STATUS_INVALID_HANDLE ((NTSTATUS)0xC0000008)
#endif

typedef NTSTATUS (WINAPI *query_time_fn)(LARGE_INTEGER *);
typedef NTSTATUS (WINAPI *close_fn)(HANDLE);

static volatile LONG in_copy;
static BYTE *copy_mem;
static SIZE_T copy_size = 0x1000;
static int failures;

static LONG CALLBACK catch_copy_crash(EXCEPTION_POINTERS *ep)
{
    CONTEXT *ctx = ep->ContextRecord;

    if (!in_copy) return EXCEPTION_CONTINUE_SEARCH;
    printf("    exception %08lx at pc %p (copy at %p), fault address %p\n",
           (unsigned long)ep->ExceptionRecord->ExceptionCode, (void *)ctx->Pc, copy_mem,
           ep->ExceptionRecord->NumberParameters > 1 ? (void *)ep->ExceptionRecord->ExceptionInformation[1] : NULL);
    in_copy = 0;
    /* the thunk saved the caller's return address in x9 ("mov x9, x30") before it went astray */
    ctx->X0 = STATUS_COPY_CRASHED;
    ctx->Pc = ctx->X9;
    return EXCEPTION_CONTINUE_EXECUTION;
}

/* copy the thunk's instructions up to and including its "ret", the way an application copies a Windows thunk */
static void *copy_thunk(void *thunk, BYTE *dest, const char *name)
{
    const UINT *code = thunk;
    unsigned int i;

    for (i = 0; i < 16; i++) if (code[i] == 0xd65f03c0 /* ret */) break;
    if (i == 16)
    {
        printf("FAIL %s: no ret in the first 16 instructions\n", name);
        failures++;
        return NULL;
    }
    printf("    %s: %u instructions:", name, i + 1);
    for (unsigned int j = 0; j <= i; j++) printf(" %08x", code[j]);
    printf("\n");
    memcpy(dest, code, (i + 1) * 4);
    return dest;
}

static void check(const char *what, int ok, const char *detail)
{
    printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, detail ? ": " : "", detail ? detail : "");
    if (!ok) failures++;
}

static void run_checks(const char *where)
{
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    query_time_fn orig_time = (query_time_fn)GetProcAddress(ntdll, "NtQuerySystemTime");
    close_fn orig_close = (close_fn)GetProcAddress(ntdll, "NtClose");
    query_time_fn copy_time;
    close_fn copy_close;
    LARGE_INTEGER t_orig = {0}, t_copy = {0};
    NTSTATUS status;
    DWORD old;
    char msg[160];

    printf("-- %s\n", where);
    /* fresh memory: what follows each copy is zero */
    VirtualProtect(copy_mem, copy_size, PAGE_READWRITE, &old);
    memset(copy_mem, 0, copy_size);
    copy_time = (query_time_fn)copy_thunk((void *)orig_time, copy_mem, "NtQuerySystemTime");
    copy_close = (close_fn)copy_thunk((void *)orig_close, copy_mem + 0x100, "NtClose");
    VirtualProtect(copy_mem, copy_size, PAGE_EXECUTE_READ, &old);
    FlushInstructionCache(GetCurrentProcess(), copy_mem, copy_size);
    if (!copy_time || !copy_close) return;

    orig_time(&t_orig);
    in_copy = 1;
    status = copy_time(&t_copy);
    in_copy = 0;
    snprintf(msg, sizeof(msg), "status %08lx, original %lld, copy %lld", (unsigned long)status,
             (long long)t_orig.QuadPart, (long long)t_copy.QuadPart);
    check("copied NtQuerySystemTime", status == 0 && t_copy.QuadPart >= t_orig.QuadPart &&
          t_copy.QuadPart - t_orig.QuadPart < 10 * 10000000LL, msg);

    in_copy = 1;
    status = copy_close((HANDLE)(ULONG_PTR)0xdead0);
    in_copy = 0;
    snprintf(msg, sizeof(msg), "status %08lx (want %08lx)", (unsigned long)status,
             (unsigned long)STATUS_INVALID_HANDLE);
    check("copied NtClose on a bad handle", status == STATUS_INVALID_HANDLE, msg);
}

static DWORD WINAPI thread_proc(void *arg)
{
    run_checks("new thread");
    return 0;
}

int main(void)
{
    HANDLE thread;

    setvbuf(stdout, NULL, _IONBF, 0);
    copy_mem = VirtualAlloc(NULL, copy_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!copy_mem) { printf("FAIL VirtualAlloc\n"); return 1; }
    AddVectoredExceptionHandler(1, catch_copy_crash);

    run_checks("main thread");
    thread = CreateThread(NULL, 0, thread_proc, NULL, 0, NULL);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);

    printf("%s: %d failure(s)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}

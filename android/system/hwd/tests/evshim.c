/*
 * An LD_PRELOAD stand-in for evdev in hwd-test.sh: plain files named event* under a directory whose path holds
 * "/evshim/" answer EVIOCGNAME (the file's first line) and EVIOCGID (its second: "vendor product version" in hex).
 * Any other ioctl on them fails (ENOTTY); an EVIOCGBIT(0) is also written to $EVSHIM_LOG, so the test sees which
 * device the daemon went on to use. Every other fd goes to the real ioctl.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <linux/input.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int ioctl(int fd, unsigned long req, ...)
{
    static int (*real)(int, unsigned long, ...);
    char link[64], path[1024];
    ssize_t k;
    va_list ap;
    void *arg;
    va_start(ap, req);
    arg = va_arg(ap, void *);
    va_end(ap);
    snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
    k = readlink(link, path, sizeof path - 1);
    if (k > 0) {
        char *base;
        path[k] = 0;
        base = strrchr(path, '/');
        if (strstr(path, "/evshim/") && base && !strncmp(base + 1, "event", 5)) {
            char name[256] = "", ids[64] = "";
            FILE *f = fopen(path, "re");
            if (f) {
                if (fgets(name, sizeof name, f))
                    fgets(ids, sizeof ids, f);
                fclose(f);
            }
            name[strcspn(name, "\n")] = 0;
            if (_IOC_TYPE(req) == 'E' && _IOC_NR(req) == 0x06) {   /* EVIOCGNAME(len) */
                size_t n = _IOC_SIZE(req);
                if (n) {
                    snprintf(arg, n, "%s", name);
                    return (int)strlen(arg) + 1;
                }
            } else if (req == EVIOCGID) {
                unsigned v, p, ver;
                struct input_id *id = arg;
                if (sscanf(ids, "%x %x %x", &v, &p, &ver) == 3) {
                    memset(id, 0, sizeof *id);
                    id->vendor = (unsigned short)v;
                    id->product = (unsigned short)p;
                    id->version = (unsigned short)ver;
                    return 0;
                }
            } else if (_IOC_TYPE(req) == 'E' && _IOC_NR(req) == 0x20) {   /* EVIOCGBIT(0, len) */
                const char *log = getenv("EVSHIM_LOG");
                FILE *l = log ? fopen(log, "ae") : NULL;
                if (l) {
                    fprintf(l, "%s\n", base + 1);
                    fclose(l);
                }
            }
            errno = ENOTTY;
            return -1;
        }
    }
    if (!real)
        real = (int (*)(int, unsigned long, ...))dlsym(RTLD_NEXT, "ioctl");
    return real(fd, req, arg);
}

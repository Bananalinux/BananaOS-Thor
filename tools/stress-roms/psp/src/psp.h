/* pspstress - PSP system call prototypes (imported by NID through gen/stubs.S, see build.py) and basics.
 * GPL-3.0, own code. Names follow the public NID names PPSSPP's HLE tables use. */
#ifndef PSP_H
#define PSP_H

typedef unsigned int u32;
typedef int s32;
typedef unsigned short u16;
typedef short s16;
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned long long u64;

/* sceDisplay */
int sceDisplaySetMode(int mode, int width, int height);
int sceDisplaySetFrameBuf(void *topaddr, int bufferwidth, int pixelformat, int sync);
int sceDisplayWaitVblankStart(void);
int sceDisplayGetVcount(void);
/* sceGe_user */
int sceGeListEnQueue(const void *list, void *stall, int cbid, void *arg);
int sceGeListSync(int qid, int syncType);
int sceGeDrawSync(int syncType);
void *sceGeEdramGetAddr(void);
/* sceAudio */
int sceAudioChReserve(int channel, int samplecount, int format);
int sceAudioOutputPannedBlocking(int channel, int leftvol, int rightvol, void *buf);
/* ThreadManForUser */
int sceKernelCreateThread(const char *name, int (*entry)(u32 args, void *argp), int prio, int stacksize,
                          u32 attr, void *opt);
int sceKernelStartThread(int thid, u32 arglen, void *argp);
int sceKernelDelayThread(u32 usec);
int sceKernelExitDeleteThread(int status);
int sceKernelSleepThread(void);
u32 sceKernelGetSystemTimeLow(void);
/* LoadExecForUser */
void sceKernelExitGame(void);
/* UtilsForUser */
int sceKernelDcacheWritebackAll(void);
int sceKernelDcacheWritebackRange(const void *p, u32 size);
int sceKernelIcacheInvalidateRange(const void *p, u32 size);
/* IoFileMgrForUser */
int sceIoOpen(const char *file, int flags, int mode);
int sceIoWrite(int fd, const void *data, u32 size);
int sceIoClose(int fd);
int sceIoDevctl(const char *dev, u32 cmd, void *indata, int inlen, void *outdata, int outlen);
/* scePower */
int scePowerSetClockFrequency(int cpufreq, int ramfreq, int busfreq);

#define PSP_O_WRONLY 0x0002
#define PSP_O_CREAT  0x0200
#define PSP_O_TRUNC  0x0400

#define THREAD_ATTR_USER 0x80000000u
#define THREAD_ATTR_VFPU 0x00004000u

/* util.c */
void *memcpy(void *d, const void *s, unsigned n);
void *memset(void *d, int c, unsigned n);
unsigned strlen(const char *s);
float fsin(float x);
float fcos(float x);
float fsqrt(float x);
static inline float fabsf_(float x) { return x < 0.0f ? -x : x; }

/* deterministic RNG (xorshift32), reseeded per phase */
extern u32 g_rng;
static inline u32 rnd(void) { u32 x = g_rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; g_rng = x; return x; }
static inline int rndi(int n) { return (int)((rnd() >> 8) % (u32)n); }
static inline float rndf(void) { return (float)(rnd() >> 8) * (1.0f / 16777216.0f); }

/* checksum fold (FNV-1a style, 32-bit words) */
static inline u32 fold(u32 h, u32 v) { return (h ^ v) * 16777619u; }
u32 fold_buf(u32 h, const void *p, u32 bytes);

#endif

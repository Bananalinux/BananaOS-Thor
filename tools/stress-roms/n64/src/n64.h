/* n64stress - hardware definitions (own code, GPL-3.0). Register names follow the public n64brew documentation. */
#ifndef N64_H
#define N64_H
#include <stdint.h>

typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16;
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64; typedef int64_t s64;

#define REG(a) (*(volatile u32 *)(a))
#define KSEG0(p) ((u32)(p) | 0x80000000u)
#define KSEG1(p) ((u32)(p) | 0xA0000000u)
#define PHYS(p) ((u32)(p) & 0x1FFFFFFFu)
#define UNCACHED(p) ((void *)KSEG1(PHYS(p)))

/* SP */
#define SP_STATUS   REG(0xA4040010)
/* DP command */
#define DPC_START   REG(0xA4100000)
#define DPC_END     REG(0xA4100004)
#define DPC_CURRENT REG(0xA4100008)
#define DPC_STATUS  REG(0xA410000C)
#define DPC_CLOCK   REG(0xA4100010)
/* MI */
#define MI_MODE     REG(0xA4300000)
#define MI_INTR     REG(0xA4300008)
#define MI_MASK     REG(0xA430000C)
/* VI */
#define VI_CTRL     REG(0xA4400000)
#define VI_ORIGIN   REG(0xA4400004)
#define VI_WIDTH    REG(0xA4400008)
#define VI_V_INTR   REG(0xA440000C)
#define VI_V_CURRENT REG(0xA4400010)
#define VI_BURST    REG(0xA4400014)
#define VI_V_SYNC   REG(0xA4400018)
#define VI_H_SYNC   REG(0xA440001C)
#define VI_H_SYNC_LEAP REG(0xA4400020)
#define VI_H_VIDEO  REG(0xA4400024)
#define VI_V_VIDEO  REG(0xA4400028)
#define VI_V_BURST  REG(0xA440002C)
#define VI_X_SCALE  REG(0xA4400030)
#define VI_Y_SCALE  REG(0xA4400034)
/* AI */
#define AI_DRAM_ADDR REG(0xA4500000)
#define AI_LEN      REG(0xA4500004)
#define AI_CONTROL  REG(0xA4500008)
#define AI_STATUS   REG(0xA450000C)
#define AI_DACRATE  REG(0xA4500010)
#define AI_BITRATE  REG(0xA4500014)
/* PI */
#define PI_DRAM_ADDR REG(0xA4600000)
#define PI_CART_ADDR REG(0xA4600004)
#define PI_RD_LEN   REG(0xA4600008)  /* RDRAM -> cart */
#define PI_WR_LEN   REG(0xA460000C)  /* cart -> RDRAM */
#define PI_STATUS   REG(0xA4600010)
#define PI_DOM2_LAT REG(0xA4600024)
#define PI_DOM2_PWD REG(0xA4600028)
#define PI_DOM2_PGS REG(0xA460002C)
#define PI_DOM2_RLS REG(0xA4600030)

#define MI_INTR_SP 0x01
#define MI_INTR_SI 0x02
#define MI_INTR_AI 0x04
#define MI_INTR_VI 0x08
#define MI_INTR_PI 0x10
#define MI_INTR_DP 0x20

#define CART_ROM  0x10000000u
#define CART_SRAM 0x08000000u

/* ---- RDRAM map (physical; 4 MiB, works without the Expansion Pak) ---- */
#define RAM_PROBE   0x00000400u  /* 32 B companion probe block */
#define RAM_REPORT  0x00000420u  /* results block, see README */
#define RAM_FB0     0x00100000u
#define RAM_FB1     0x00126000u
#define RAM_ZBUF    0x0014C000u
#define RAM_DL      0x00172000u  /* one RDP command list (the RDP is idle before it is rebuilt) */
#define DL_BYTES    0x000E0000u
#define RAM_AUDIO   0x00252000u  /* 3 x 6.5 KiB AI buffers (3 vblanks of 32 kHz stereo) */
#define RAM_STREAM  0x00257000u  /* 32 KiB ADPCM ring, PI DMA from cart */
#define RAM_ASSETS  0x00260000u  /* textures, PI DMA at scene load */
#define RAM_OVL     0x00300000u  /* code overlay, TLB-mapped at 0x7F000000 */
#define RAM_LEVEL   0x00320000u  /* "level data", 512 KiB scene-load DMA */
#define RAM_FB2     0x003A0000u  /* third frame buffer (triple buffering) */
#define OVL_VADDR   0x7F000000u

/* ---- ROM map (cart offsets), kept in sync with build.py ---- */
#define ROM_MAIN    0x00001000u
#define ROM_OVL     0x00100000u
#define ROM_ASSETS  0x00120000u
#define ROM_LEVEL   0x001C0000u
#define ROM_STREAM  0x00240000u

#define FB_W 320
#define FB_H 240

static inline u32 c0_count(void) { u32 v; __asm__ volatile("mfc0 %0, $9" : "=r"(v)); return v; }
static inline u32 c0_status(void) { u32 v; __asm__ volatile("mfc0 %0, $12" : "=r"(v)); return v; }
static inline void c0_set_status(u32 v) { __asm__ volatile("mtc0 %0, $12\n\tnop\n\tnop" :: "r"(v)); }

/* cache ops on the VR4300: D lines 16 B, I lines 32 B */
static inline void dcache_wb(const void *p, u32 n) {
	u32 a = (u32)p & ~15u, e = (u32)p + n;
	for (; a < e; a += 16) __asm__ volatile(".set push\n\t.set mips3\n\tcache 0x19, 0(%0)\n\t.set pop" :: "r"(a) : "memory");
}
static inline void dcache_inv(const void *p, u32 n) {
	u32 a = (u32)p & ~15u, e = (u32)p + n;
	for (; a < e; a += 16) __asm__ volatile(".set push\n\t.set mips3\n\tcache 0x11, 0(%0)\n\t.set pop" :: "r"(a) : "memory");
}
static inline void icache_inv(const void *p, u32 n) {
	u32 a = (u32)p & ~31u, e = (u32)p + n;
	for (; a < e; a += 32) __asm__ volatile(".set push\n\t.set mips3\n\tcache 0x10, 0(%0)\n\t.set pop" :: "r"(a) : "memory");
}

void *memcpy(void *d, const void *s, unsigned n);
void *memset(void *d, int c, unsigned n);

/* PI DMA (boot.S / main.c) */
void pi_read(u32 ram_phys, u32 cart, u32 len);   /* cart -> RDRAM, waits */
void pi_write(u32 ram_phys, u32 cart, u32 len);  /* RDRAM -> cart (SRAM), waits */
void pi_read_start(u32 ram_phys, u32 cart, u32 len);
void pi_wait(void);

#ifdef PROF
extern u32 g_prof[16];
#define PROF_BEGIN(n) u32 _pc##n = c0_count()
#define PROF_END(n) (g_prof[n] += c0_count() - _pc##n)
#else
#define PROF_BEGIN(n) do {} while (0)
#define PROF_END(n) do {} while (0)
#endif
extern volatile u32 g_vi_count, g_dp_count, g_ai_count, g_pi_count, g_exc;
#endif

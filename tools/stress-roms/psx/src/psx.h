/* psxstress - hardware definitions, GTE access, small helpers. Own code, GPL-3.0.
   Register facts from psx-spx (problemkaputt.de/psx-spx.htm). No SDK, no BIOS calls. */
#ifndef PSX_H
#define PSX_H

typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef signed short s16;
typedef unsigned int u32;
typedef signed int s32;

#define IO(a) (*(volatile u32 *)(0x1F800000u + (a)))
#define IO16(a) (*(volatile u16 *)(0x1F800000u + (a)))

/* interrupts */
#define I_STAT IO(0x1070)
#define I_MASK IO(0x1074)
/* DMA: channel n at 0x1080 + 16*n */
#define DMA_MADR(n) IO(0x1080 + 16 * (n))
#define DMA_BCR(n) IO(0x1084 + 16 * (n))
#define DMA_CHCR(n) IO(0x1088 + 16 * (n))
#define DPCR IO(0x10F0)
#define DICR IO(0x10F4)
/* root counters */
#define T_COUNT(n) IO(0x1100 + 16 * (n))
#define T_MODE(n) IO(0x1104 + 16 * (n))
#define T_TARGET(n) IO(0x1108 + 16 * (n))
/* GPU */
#define GP0 IO(0x1810)
#define GP1 IO(0x1814)
#define GPUSTAT IO(0x1814)
/* SPU */
#define SPU_VOICE(v, r) IO16(0x1C00 + 16 * (v) + (r))
#define SPU_REG(r) IO16(0x1C00 + (r))
#define SPU_MAINVOL_L SPU_REG(0x180)
#define SPU_MAINVOL_R SPU_REG(0x182)
#define SPU_REVVOL_L SPU_REG(0x184)
#define SPU_REVVOL_R SPU_REG(0x186)
#define SPU_KON_LO SPU_REG(0x188)
#define SPU_KON_HI SPU_REG(0x18A)
#define SPU_KOFF_LO SPU_REG(0x18C)
#define SPU_KOFF_HI SPU_REG(0x18E)
#define SPU_PMON_LO SPU_REG(0x190)
#define SPU_PMON_HI SPU_REG(0x192)
#define SPU_NON_LO SPU_REG(0x194)
#define SPU_NON_HI SPU_REG(0x196)
#define SPU_EON_LO SPU_REG(0x198)
#define SPU_EON_HI SPU_REG(0x19A)
#define SPU_REVBASE SPU_REG(0x1A2)
#define SPU_ADDR SPU_REG(0x1A6)
#define SPU_FIFO SPU_REG(0x1A8)
#define SPU_CNT SPU_REG(0x1AA)
#define SPU_XFER SPU_REG(0x1AC)
#define SPU_STAT SPU_REG(0x1AE)
#define SPU_CDVOL_L SPU_REG(0x1B0)
#define SPU_CDVOL_R SPU_REG(0x1B2)
#define SPU_EXTVOL_L SPU_REG(0x1B4)
#define SPU_EXTVOL_R SPU_REG(0x1B6)

/* COP0 */
static inline u32 cop0_sr(void) { u32 v; __asm__ volatile("mfc0 %0, $12\n nop" : "=r"(v)); return v; }
static inline void cop0_set_sr(u32 v) { __asm__ volatile("mtc0 %0, $12\n nop\n nop" ::"r"(v)); }

/* ---- GTE (COP2). mtc2/mfc2/lwc2/swc2 are known to the assembler; ctc2/cfc2 and the commands are .word.
   mfc2/cfc2 have a load delay: a nop follows. A command after mtc2/lwc2 needs two instructions in between. */
#define GTE_CMD(op) __asm__ volatile("nop\n nop\n .word " #op ::: "memory")
#define GTE_RTPS() GTE_CMD(0x4A180001)
#define GTE_RTPT() GTE_CMD(0x4A280030)
#define GTE_NCLIP() GTE_CMD(0x4B400006)
#define GTE_AVSZ3() GTE_CMD(0x4B58002D)
#define GTE_AVSZ4() GTE_CMD(0x4B68002E)
#define GTE_NCDS() GTE_CMD(0x4AE80413)
#define GTE_NCDT() GTE_CMD(0x4AF80416)
#define GTE_DPCS() GTE_CMD(0x4A780010)
#define GTE_MVMVA_RT_V0() GTE_CMD(0x4A480012) /* MVMVA sf=1, mx=RT, v=V0, cv=TR: R*V0+TR -> MAC1-3/IR1-3 */

#define GTE_MTC2(reg, val) __asm__ volatile("mtc2 %0, $" #reg ::"r"(val))
#define GTE_LWC2(reg, ptr) __asm__ volatile("lwc2 $" #reg ", 0(%0)" ::"r"(ptr) : "memory")
#define GTE_SWC2(reg, ptr) __asm__ volatile("swc2 $" #reg ", 0(%0)" ::"r"(ptr) : "memory")
#define GTE_MFC2(reg, var) __asm__ volatile("mfc2 %0, $" #reg "\n nop" : "=r"(var))
/* ctc2 rt=$t0 ($8): 0x48C00000 | 8<<16 | rd<<11 */
#define GTE_CTC2(rd, val) \
	__asm__ volatile("move $8, %0\n .word (0x48C80000 | ((" #rd ") << 11))\n nop" ::"r"(val) : "$8")

typedef struct { s16 x, y, z, pad; } SVEC;          /* GTE V0..V2 layout (lwc2 VXY, VZ) */
typedef struct { s16 m[3][3]; s16 pad; s32 t[3]; } MATRIX;

static inline void gte_set_rot(const MATRIX *m)
{
	const u32 *w = (const u32 *)m;
	GTE_CTC2(0, w[0]); GTE_CTC2(1, w[1]); GTE_CTC2(2, w[2]); GTE_CTC2(3, w[3]); GTE_CTC2(4, w[4]);
}
static inline void gte_set_trans(const MATRIX *m) { GTE_CTC2(5, m->t[0]); GTE_CTC2(6, m->t[1]); GTE_CTC2(7, m->t[2]); }
static inline void gte_set_light(const MATRIX *m)
{
	const u32 *w = (const u32 *)m;
	GTE_CTC2(8, w[0]); GTE_CTC2(9, w[1]); GTE_CTC2(10, w[2]); GTE_CTC2(11, w[3]); GTE_CTC2(12, w[4]);
}
static inline void gte_set_lcolor(const MATRIX *m)
{
	const u32 *w = (const u32 *)m;
	GTE_CTC2(16, w[0]); GTE_CTC2(17, w[1]); GTE_CTC2(18, w[2]); GTE_CTC2(19, w[3]); GTE_CTC2(20, w[4]);
}
/* load V0..V2 from three SVECs */
static inline void gte_ldv3(const SVEC *a, const SVEC *b, const SVEC *c)
{
	__asm__ volatile("lwc2 $0, 0(%0)\n lwc2 $1, 4(%0)\n lwc2 $2, 0(%1)\n lwc2 $3, 4(%1)\n lwc2 $4, 0(%2)\n lwc2 $5, 4(%2)"
			 ::"r"(a), "r"(b), "r"(c) : "memory");
}
static inline void gte_ldv0(const SVEC *a) { __asm__ volatile("lwc2 $0, 0(%0)\n lwc2 $1, 4(%0)" ::"r"(a) : "memory"); }

/* small helpers */
static inline void *memcpy_w(void *d, const void *s, u32 words)
{
	u32 *dd = d; const u32 *ss = s;
	while (words--) *dd++ = *ss++;
	return d;
}
void *memcpy(void *d, const void *s, u32 n);
void *memset(void *d, int c, u32 n);

/* the fixed-seed generator every scene uses (xorshift32) */
extern u32 rng_state;
static inline u32 rnd(void)
{
	u32 x = rng_state;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return rng_state = x;
}
static inline u32 hmix(u32 h, u32 v) { return ((h << 5) | (h >> 27)) ^ (v + 0x9E3779B9u); }

/* sin/cos: 4096 units per turn, Q12 results (table generated by build.py) */
extern const s16 sin_q12[4096];
static inline s32 isin(s32 a) { return sin_q12[a & 4095]; }
static inline s32 icos(s32 a) { return isin(a + 1024); }

#endif

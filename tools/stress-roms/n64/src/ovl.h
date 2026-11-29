/* n64stress - code overlay interface. The overlay is linked at 0x7F000000 (a TLB-mapped segment, like the code
 * overlays some N64 games run from mapped memory), loaded from the cart by PI DMA, patched at run time. */
#ifndef OVL_H
#define OVL_H
#include "n64.h"

typedef struct { s32 x, y, vx, vy; u32 col; s32 life; } Part;      /* 16.16 fixed point */
typedef struct { u32 pc, acc, regs[8], steps; const u8 *code; u32 len; } VM;

typedef struct {
	u32 magic;                                                   /* 'OVL1' */
	u32 (*particles)(Part *p, u32 n, const s16 *floor, u32 tick);
	u32 (*script)(VM *vm, u32 steps);
	u32 (*smc)(u32 x);
	u32 *smc_site;                                               /* the instruction the CPU rewrites */
} OvlTable;

#define OVL ((volatile OvlTable *)OVL_VADDR)
#endif

/* n64stress - overlay code (runs from the TLB-mapped segment at 0x7F000000; own code, GPL-3.0).
 * Built with -mlong-calls and kept self-contained: it calls nothing in the main image. */
#include "ovl.h"

u32 ovl_smc(u32 x);
extern u32 ovl_smc_site[];

static u32 particles(Part *p, u32 n, const s16 *floor, u32 tick)
{
	u32 h = tick * 2654435761u;
	for (u32 i = 0; i < n; i++, p++) {
		if (p->life <= 0) {
			/* respawn from an emitter that moves deterministically */
			u32 r = (i * 2246822519u) ^ (tick * 3266489917u);
			p->x = (40 + (s32)((tick * 3 + i * 7) % 240)) << 16;
			p->y = 60 << 16;
			p->vx = (s32)(r & 0x3FFFF) - 0x20000;
			p->vy = -(s32)((r >> 14) & 0x3FFFF) - 0x10000;
			p->life = 60 + (s32)((r >> 7) & 63);
			p->col = 0xF8000001u | ((r & 0x3E) << 5) | ((r >> 9) & 0x3E) << 0;
			continue;
		}
		p->vy += 0x2400;                      /* gravity */
		p->vx -= p->vx >> 6;                  /* drag */
		p->x += p->vx; p->y += p->vy;
		s32 px = p->x >> 16;
		if (px < 0) { p->x = 0; p->vx = -p->vx; }
		else if (px > 318) { p->x = 318 << 16; p->vx = -p->vx; }
		s32 fl = floor[(p->x >> 16) & 511];
		if ((p->y >> 16) > fl) { p->y = fl << 16; p->vy = -(p->vy >> 1) - (p->vy >> 2); p->vx += (s32)(h & 0x3FF) - 0x200; }
		p->life--;
		h = (h ^ (u32)p->x) * 16777619u ^ (u32)p->y;
	}
	return h;
}

/* a small bytecode VM, the way games run AI/cutscene scripts: branchy, table-driven */
static u32 script(VM *vm, u32 steps)
{
	u32 pc = vm->pc, acc = vm->acc;
	for (u32 i = 0; i < steps; i++) {
		u8 op = vm->code[pc % vm->len], arg = vm->code[(pc + 1) % vm->len];
		pc += 2;
		switch (op & 15) {
		case 0: acc += arg; break;
		case 1: acc ^= vm->regs[arg & 7]; break;
		case 2: vm->regs[arg & 7] = acc; break;
		case 3: acc = (acc << (arg & 7)) | (acc >> (32 - (arg & 7) - 1) >> 1); break;
		case 4: if (acc & 1) pc += arg & 0x1E; break;
		case 5: acc = acc * 33 + vm->regs[(arg >> 3) & 7]; break;
		case 6: vm->regs[arg & 7] += vm->regs[(arg >> 3) & 7]; break;
		case 7: if ((acc & 0xFF) < arg) pc -= arg & 0x0E; break;
		case 8: acc -= arg * 3; break;
		case 9: acc = ovl_smc(acc); break;
		case 10: vm->regs[arg & 7] ^= acc >> 3; break;
		case 11: acc = acc / ((arg | 1)); break;
		case 12: acc += vm->regs[0] & vm->regs[1]; break;
		case 13: pc += (acc % 5) * 2; break;
		case 14: vm->regs[(acc >> 5) & 7] = arg; break;
		default: acc = ~acc; break;
		}
		acc += pc ^ (i << 3);                 /* keeps the state moving (no short cycles) */
	}
	vm->pc = pc % vm->len; vm->acc = acc; vm->steps += steps;
	return acc;
}

__attribute__((section(".ovl.head"), used)) const OvlTable ovl_table = {
	0x4F564C31u, particles, script, ovl_smc, ovl_smc_site,
};

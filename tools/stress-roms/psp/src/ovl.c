/* pspstress - code overlays. The functions in section .ovl are copied into RAM slots at run time and called
 * there (games load AI/battle/menu overlays the same way); after each copy, and after patching an immediate
 * in the running copy (self-modifying code), the D-cache is written back and the I-cache invalidated through
 * UtilsForUser - what invalidates a dynarec's compiled blocks. Rules for .ovl code (checked by build.py):
 * leaf functions only, no j/jal, no jump tables (built with -fno-jump-tables), position independent.
 * GPL-3.0, own code. */
#include "ovl.h"

#define OVL __attribute__((section(".ovl"), noinline, used))

/* A tiny script VM like the AI/event interpreters games ship in overlays. 8 inlined variants (different
 * constants) make the overlay ~6 KB of code (plus the particle routine), a typical hot AI overlay size. */
#define VM_VARIANT(K1, K2, K3)                                                                           \
	for (int i = 0; i < n; i++) {                                                                       \
		Actor *ac = &a[i];                                                                              \
		u32 pc = ac->pc;                                                                                \
		for (int step = 0; step < steps; step++) {                                                      \
			u32 op = code[pc & (codelen - 1)];                                                          \
			u32 arg = code[(pc + 1) & (codelen - 1)];                                                   \
			pc += 2;                                                                                    \
			if (op < 2) { ac->x += ac->vx * (s32)(arg + K1) >> 6; ac->y += ac->vy * (s32)(arg + K1) >> 6; } \
			else if (op < 4) { s32 t = ac->vx; ac->vx = -ac->vy; ac->vy = t + (s32)K2; }               \
			else if (op < 6) { if (ac->hp < (s32)(arg * K3)) pc += arg & 7; }                           \
			else if (op < 8) { Actor *t = &a[(ac->target + arg) % (u32)n];                              \
				s32 dx = t->x - ac->x, dy = t->y - ac->y;                                               \
				if (dx * (dx >> 4) + dy * (dy >> 4) < (s32)(K1 << 10)) { t->hp -= (s32)(arg & 15) + 1; ac->state ^= 1; } } \
			else if (op < 10) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;            \
				ac->target = seed % (u32)n; }                                                           \
			else if (op < 12) { pc = (pc + (arg << 1)) & (codelen - 1); }                               \
			else if (op < 14) { ac->timer += (s32)arg; if (ac->timer > (s32)K2 * 8) { ac->timer = 0; break; } } \
			else { ac->hp += (s32)(op & 3); if (ac->hp > 1000) ac->hp = 1000; if (ac->hp < 0) ac->hp = 900; } \
			if (ac->x > (1 << 16)) ac->vx = -ac->vx; if (ac->x < -(1 << 16)) ac->vx = -ac->vx;         \
			if (ac->y > (1 << 16)) ac->vy = -ac->vy; if (ac->y < -(1 << 16)) ac->vy = -ac->vy;         \
		}                                                                                               \
		ac->pc = pc & (codelen - 1);                                                                    \
		h = (h ^ (u32)ac->x ^ ((u32)ac->hp << 16)) * 16777619u;                                         \
	}

OVL u32 ovl_ai(Actor *a, int n, const u8 *code, int codelen, int steps, u32 variant) {
	u32 h = 2166136261u, seed = 0x9E3779B9u ^ variant;
	u32 k = 0;
	/* the immediate below is what ovl_patch() rewrites in the RAM copy (self-modifying code) */
	__asm__ volatile("addiu %0, %0, 0x1234" : "+r"(k));
	h ^= k;
	switch (variant & 7) {   /* compiled to a compare chain with -fno-jump-tables */
	case 0: VM_VARIANT(3, 5, 7) break;
	case 1: VM_VARIANT(5, 3, 9) break;
	case 2: VM_VARIANT(7, 11, 5) break;
	case 3: VM_VARIANT(9, 7, 3) break;
	case 4: VM_VARIANT(11, 13, 11) break;
	case 5: VM_VARIANT(13, 9, 13) break;
	case 6: VM_VARIANT(15, 15, 15) break;
	default: VM_VARIANT(17, 17, 17) break;
	}
	return h;
}

/* particle integrator (fixed point), the kind of per-effect update battle overlays carry */
OVL u32 ovl_particles(Particle *p, int n, s32 gravity, s32 floor_y) {
	u32 alive = 0, h = 0;
	for (int i = 0; i < n; i++) {
		Particle *q = &p[i];
		if (q->life <= 0) continue;
		q->vy += gravity;
		q->vx -= q->vx >> 5;
		q->vz -= q->vz >> 5;
		q->x += q->vx; q->y += q->vy; q->z += q->vz;
		if (q->y < floor_y) { q->y = floor_y; q->vy = -(q->vy >> 1); }
		q->life--;
		alive++;
		h = (h + (u32)q->x * 31u + (u32)q->y) ^ (h >> 3);
	}
	return h ^ alive;
}

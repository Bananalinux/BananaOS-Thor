/* pspstress - overlay manager: two 32 KB RAM slots used in turn, like a game's overlay area. GPL-3.0. */
#include "ovl.h"

extern char __ovl_start[], __ovl_end[];
#define SLOT_SIZE (32 * 1024)
static u8 slots[2][SLOT_SIZE] __attribute__((aligned(64)));
static u32 patch_off[2];
u32 g_ovl_loads, g_ovl_patches;

u32 ovl_size(void) { return (u32)(__ovl_end - __ovl_start); }

void ovl_load(int slot) {
	u32 n = ovl_size();
	if (n > SLOT_SIZE) n = SLOT_SIZE;
	memcpy(slots[slot], __ovl_start, n);
	/* find the marker "addiu rX, rX, 0x1234" once per copy (a relocation-like fixup pass) */
	patch_off[slot] = 0;
	const u32 *w = (const u32 *)slots[slot];
	for (u32 i = 0; i < n / 4; i++) {
		u32 x = w[i];
		if ((x & 0xFC00FFFFu) == 0x24001234u && ((x >> 21) & 31) == ((x >> 16) & 31)) { patch_off[slot] = i * 4; break; }
	}
	sceKernelDcacheWritebackRange(slots[slot], n);
	sceKernelIcacheInvalidateRange(slots[slot], n);
	g_ovl_loads++;
}

void ovl_patch(int slot, u32 imm) {
	if (!patch_off[slot]) return;
	u32 *p = (u32 *)(slots[slot] + patch_off[slot]);
	*p = (*p & 0xFFFF0000u) | (imm & 0x7FFFu);
	sceKernelDcacheWritebackRange(p, 4);
	sceKernelIcacheInvalidateRange(p, 4);
	g_ovl_patches++;
}

ai_fn ovl_ai_in(int slot) { return (ai_fn)(void *)(slots[slot] + ((char *)(void *)ovl_ai - __ovl_start)); }
part_fn ovl_part_in(int slot) { return (part_fn)(void *)(slots[slot] + ((char *)(void *)ovl_particles - __ovl_start)); }

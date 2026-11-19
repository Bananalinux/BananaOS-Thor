/* psxstress - code overlays: two AI modules linked at OVL_BASE, copied in turn from their load images
   (as games load overlays from disc), then patched in place now and then. Both stress a dynarec's code
   invalidation. Own code, GPL-3.0. */
#include "stress.h"

extern char __ovla_load[], __ovla_size[], __ovlb_load[], __ovlb_size[];
struct ovl_api *ovl;

void ovl_load(int which)
{
	const u32 *src = (const u32 *)(which ? __ovlb_load : __ovla_load);
	u32 size = (u32)(which ? __ovlb_size : __ovla_size);
	memcpy_w((void *)OVL_BASE, src, (size + 3) / 4);
	flush_icache();
	ovl = (struct ovl_api *)OVL_BASE;
}

void ovl_patch(int value)
{
	*ovl->tunable_insn = 0x24020000u | (value & 0xFFFF);   /* addiu $v0, $zero, value */
	flush_icache();
}

/* ---- overlay A: seek AI (agents steer toward targets, retarget on arrival, separation from neighbours) */
#define OVA __attribute__((section(".ovla.text")))
int ovla_tunable(void);
static OVA void a_update(struct agent *a, int n, u32 frame, s32 w, s32 h)
{
	s32 accel = ovla_tunable();
	for (int i = 0; i < n; i++) {
		struct agent *e = &a[i];
		s32 dx = e->tx - e->x, dy = e->ty - e->y;
		if ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) < (16 << 8) || ++e->timer > 400) {
			e->tx = ((e->x >> 8) * 37 + frame * 13 + i * 101) % w << 8;
			e->ty = ((e->y >> 8) * 53 + frame * 7 + i * 61) % h << 8;
			e->timer = 0;
		}
		e->vx += dx > 0 ? accel : -accel;
		e->vy += dy > 0 ? accel : -accel;
		if (i) {                                     /* separation from the previous agent */
			s32 sx = e->x - a[i - 1].x, sy = e->y - a[i - 1].y;
			if (sx > -(12 << 8) && sx < (12 << 8) && sy > -(12 << 8) && sy < (12 << 8)) {
				e->vx += sx > 0 ? 8 : -8;
				e->vy += sy > 0 ? 8 : -8;
			}
		}
		e->vx -= e->vx >> 4; e->vy -= e->vy >> 4;
		e->x += e->vx; e->y += e->vy;
		if (e->x < 0) { e->x = 0; e->vx = -e->vx; }
		if (e->y < 0) { e->y = 0; e->vy = -e->vy; }
		if (e->x > w << 8) { e->x = w << 8; e->vx = -e->vx; }
		if (e->y > h << 8) { e->y = h << 8; e->vy = -e->vy; }
	}
}
__attribute__((section(".ovla.hdr"), used)) static struct ovl_api ova_api = {
	0x41564F31, a_update, ovla_tunable, (u32 *)ovla_tunable };

/* ---- overlay B: formation/wave AI (agents follow sine paths around an anchor, kinds change behaviour) */
#define OVB __attribute__((section(".ovlb.text")))
int ovlb_tunable(void);
static OVB void b_update(struct agent *a, int n, u32 frame, s32 w, s32 h)
{
	s32 amp = ovlb_tunable() * 6;
	for (int i = 0; i < n; i++) {
		struct agent *e = &a[i];
		s32 ph = frame * (8 + (i & 7)) + i * 300;
		s32 ax = (w / 2 + ((isin(ph) * (w / 3)) >> 12)) << 8;
		s32 ay = (h / 2 + ((icos(ph * 2 + e->kind * 400) * (h / 3)) >> 12)) << 8;
		switch (e->kind & 3) {
		case 0: e->vx = (ax - e->x) >> 5; e->vy = (ay - e->y) >> 5; break;
		case 1: e->vx = (ax - e->x) >> 4; e->vy += (ay > e->y ? amp : -amp); break;
		case 2: e->vx += (ax > e->x ? amp : -amp); e->vy = (ay - e->y) >> 4; break;
		default: e->vx = ((ax - e->x) >> 6) + ((isin(ph * 3) * amp) >> 10); e->vy = (ay - e->y) >> 6; break;
		}
		if (e->vx > 1200) e->vx = 1200;
		if (e->vx < -1200) e->vx = -1200;
		if (e->vy > 1200) e->vy = 1200;
		if (e->vy < -1200) e->vy = -1200;
		e->x += e->vx; e->y += e->vy;
		if (++e->timer > 600) { e->kind++; e->timer = 0; }
	}
}
__attribute__((section(".ovlb.hdr"), used)) static struct ovl_api ovb_api = {
	0x42564F31, b_update, ovlb_tunable, (u32 *)ovlb_tunable };

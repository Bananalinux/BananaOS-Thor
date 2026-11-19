/* pspstress - freestanding helpers. GPL-3.0, own code. */
#include "psp.h"

u32 g_rng = 0x1234567u;

void *memcpy(void *d, const void *s, unsigned n) {
	u8 *dd = d; const u8 *ss = s;
	if ((((u32)dd | (u32)ss | n) & 3) == 0) {
		u32 *dw = (u32 *)dd; const u32 *sw = (const u32 *)ss;
		for (n >>= 2; n >= 4; n -= 4, dw += 4, sw += 4) { u32 a = sw[0], b = sw[1], c = sw[2], e = sw[3]; dw[0] = a; dw[1] = b; dw[2] = c; dw[3] = e; }
		while (n--) *dw++ = *sw++;
		return d;
	}
	while (n--) *dd++ = *ss++;
	return d;
}

void *memset(void *d, int c, unsigned n) {
	u8 *dd = d;
	if ((((u32)dd | n) & 3) == 0) {
		u32 v = (u8)c; v |= v << 8; v |= v << 16;
		u32 *dw = (u32 *)dd;
		for (n >>= 2; n; n--) *dw++ = v;
		return d;
	}
	while (n--) *dd++ = (u8)c;
	return d;
}

unsigned strlen(const char *s) { unsigned n = 0; while (s[n]) n++; return n; }

/* sin: reduce to [-pi/2, pi/2], 9th-order odd Taylor polynomial (|err| < 4e-6) */
float fsin(float x) {
	const float tp = 6.2831853f, ip = 0.15915494f;
	float k = x * ip;
	int ki = (int)(k + (k >= 0.0f ? 0.5f : -0.5f));
	x -= (float)ki * tp;
	if (x > 1.5707963f) x = 3.1415927f - x;
	else if (x < -1.5707963f) x = -3.1415927f - x;
	float x2 = x * x;
	return x * (1.0f + x2 * (-0.16666667f + x2 * (0.0083333310f + x2 * (-0.00019840874f + x2 * 2.7525562e-6f))));
}
float fcos(float x) { return fsin(x + 1.5707963f); }
float fsqrt(float x) { return __builtin_sqrtf(x); }

u32 fold_buf(u32 h, const void *p, u32 bytes) {
	const u32 *w = p;
	for (u32 i = 0; i < bytes / 4; i++) h = fold(h, w[i]);
	return h;
}

/* n64stress - CPU-side T&L: transform, frustum test, near/guard-band clipping, projection (own code, GPL-3.0) */
#include "g3d.h"

#define NEAR G3D_NEAR
#define FAR G3D_FAR
#define GUARD G3D_GUARD

float g3d_fpx = 180.0f;
u32 g3d_submitted, g3d_culled, g3d_clipped;
static float vis_nx, vis_ny, vis_fpx;
int g3d_cull_back;
float g3d_fog_near, g3d_fog_far;

#define PI_F 3.14159265f
float fsin(float a)
{
	/* range reduce to [-pi, pi], then a 7th order odd polynomial (good to ~1e-4) */
	float k = a * (1.0f / (2.0f * PI_F));
	int i = (int)(k + (k >= 0 ? 0.5f : -0.5f));
	a -= (float)i * 2.0f * PI_F;
	if (a > PI_F * 0.5f) a = PI_F - a;
	else if (a < -PI_F * 0.5f) a = -PI_F - a;
	float a2 = a * a;
	return a * (1.0f - a2 * (1.0f / 6.0f - a2 * (1.0f / 120.0f - a2 * (1.0f / 5040.0f))));
}
float fcos(float a) { return fsin(a + PI_F * 0.5f); }
float fsqrt(float v) { float r; __asm__("sqrt.s %0, %1" : "=f"(r) : "f"(v)); return r; }

void m34_view(M34 *v, float cx, float cy, float cz, float yaw, float pitch)
{
	/* camera looks along +z after the rotation; yaw about y, pitch about x */
	float sy = fsin(yaw), cy_ = fcos(yaw), sp = fsin(pitch), cp = fcos(pitch);
	float r[9] = { cy_, 0, -sy,  -sy * sp, cp, -cy_ * sp,  sy * cp, sp, cy_ * cp };
	for (int i = 0; i < 3; i++) {
		v->m[i * 4 + 0] = r[i * 3 + 0]; v->m[i * 4 + 1] = r[i * 3 + 1]; v->m[i * 4 + 2] = r[i * 3 + 2];
		v->m[i * 4 + 3] = -(r[i * 3 + 0] * cx + r[i * 3 + 1] * cy + r[i * 3 + 2] * cz);
	}
}

void m34_model(M34 *out, const M34 *view, float x, float y, float z, float yaw, float scale)
{
	float s = fsin(yaw) * scale, c = fcos(yaw) * scale;
	/* model = T(x,y,z) * Ry(yaw) * S(scale); out = view * model */
	float mm[12] = { c, 0, s, x,  0, scale, 0, y,  -s, 0, c, z };
	const float *a = view->m;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 4; j++) {
			float v = a[i * 4 + 0] * mm[0 + j] + a[i * 4 + 1] * mm[4 + j] + a[i * 4 + 2] * mm[8 + j];
			if (j == 3) v += a[i * 4 + 3];
			out->m[i * 4 + j] = v;
		}
	}
}

int g3d_visible(const M34 *m, float x, float y, float z, float radius)
{
	const float *a = m->m;
	float vx = a[0] * x + a[1] * y + a[2] * z + a[3];
	float vy = a[4] * x + a[5] * y + a[6] * z + a[7];
	float vz = a[8] * x + a[9] * y + a[10] * z + a[11];
	if (vz < NEAR - radius || vz > FAR + radius) return 0;
	/* side planes: |vx| * fpx/160 <= vz  -> normalised plane distance */
	float kx = g3d_fpx * (1.0f / 160.0f), ky = g3d_fpx * (1.0f / 120.0f);
	if (vis_fpx != g3d_fpx) { vis_fpx = g3d_fpx; vis_nx = fsqrt(1.0f + kx * kx); vis_ny = fsqrt(1.0f + ky * ky); }
	float nx = vis_nx, ny = vis_ny;
	if (vx * kx - vz > radius * nx || -vx * kx - vz > radius * nx) return 0;
	if (vy * ky - vz > radius * ny || -vy * ky - vz > radius * ny) return 0;
	return 1;
}

/* clip codes + perspective projection + depth + fog for one vertex (attributes s,t,r,g,b are set by the caller) */
void g3d_project(CV *o)
{
	PROF_BEGIN(3);
	float x = o->cx, y = o->cy, w = o->cw, gw = GUARD * w;
	u32 cc = 0;
	if (w < NEAR) cc |= CC_NEAR | CC_BEHIND;
	if (x > gw) cc |= CC_GXP;
	if (-x > gw) cc |= CC_GXN;
	if (y > gw) cc |= CC_GYP;
	if (-y > gw) cc |= CC_GYN;
	if (x > w) cc |= CC_XP;
	if (-x > w) cc |= CC_XN;
	if (y > w) cc |= CC_YP;
	if (-y > w) cc |= CC_YN;
	if (w > FAR) cc |= CC_FAR;
	o->cc = cc;
	o->a = 255.0f;
	if (cc & CC_NEAR) { PROF_END(3); return; }
	float q = 1.0f / w;
	o->x = 160.0f + x * q * 160.0f;
	o->y = 120.0f - y * q * 120.0f;
	/* depth that is linear in screen space: (1/near - 1/w) / (1/near - 1/far) */
	float z = (1.0f / NEAR - q) * (1.0f / (1.0f / NEAR - 1.0f / FAR));
	o->z = z > 1.0f ? 1.0f : z;
	o->q = q;
	if (g3d_fog_far > 0) {
		float f = (w - g3d_fog_near) * (255.0f / (g3d_fog_far - g3d_fog_near));
		o->a = f < 0 ? 0 : (f > 255.0f ? 255.0f : f);
	}
	PROF_END(3);
}

static void emit(const CV *a, const CV *b, const CV *c, u32 flags, u32 tile)
{
	if (g3d_cull_back) {
		float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
		if (area >= 0) { g3d_culled++; return; }
	}
	rdp_tri((const SV *)a, (const SV *)b, (const SV *)c, flags, tile);
}

/* plane distance: >= 0 inside */
static inline float pd(const CV *v, int p)
{
	switch (p) {
	case 0: return v->cw - NEAR;
	case 1: return GUARD * v->cw - v->cx;
	case 2: return GUARD * v->cw + v->cx;
	case 3: return GUARD * v->cw - v->cy;
	default: return GUARD * v->cw + v->cy;
	}
}
static void lerp(const CV *a, const CV *b, float t, CV *o)
{
	/* attributes s..a and the clip position */
	const float *pa = &a->s, *pb = &b->s; float *po = &o->s;
	for (int i = 0; i < 9; i++) po[i] = pa[i] + (pb[i] - pa[i]) * t;
	float fa = o->a;
	g3d_project(o);
	if (g3d_fog_far <= 0) o->a = fa;
}

void g3d_tri(const CV *a, const CV *b, const CV *c, u32 flags, u32 tile)
{
	g3d_submitted++;
	u32 and_cc = a->cc & b->cc & c->cc, or_cc = a->cc | b->cc | c->cc;
	/* trivial reject: all three outside one frustum plane (or all behind the near plane) */
	if (and_cc & (CC_XP | CC_XN | CC_YP | CC_YN | CC_FAR | CC_BEHIND)) { g3d_culled++; return; }
	if (!(or_cc & CC_CLIP)) { emit(a, b, c, flags, tile); return; }
	g3d_clipped++;
	/* Sutherland-Hodgman against the planes that cut it */
	CV buf[2][9]; int n = 3;
	buf[0][0] = *a; buf[0][1] = *b; buf[0][2] = *c;
	int cur = 0;
	for (int p = 0; p < 5 && n >= 3; p++) {
		if (!(or_cc & (1u << p))) continue;
		CV *in = buf[cur], *o = buf[cur ^ 1]; int m = 0;
		for (int i = 0; i < n; i++) {
			const CV *s = &in[i], *e = &in[(i + 1) % n];
			float ds = pd(s, p), de = pd(e, p);
			if (ds >= 0) { if (m < 9) o[m++] = *s; }
			if ((ds >= 0) != (de >= 0) && m < 9) lerp(s, e, ds / (ds - de), &o[m++]);
		}
		n = m; cur ^= 1;
	}
	for (int i = 1; i + 1 < n; i++) emit(&buf[cur][0], &buf[cur][i], &buf[cur][i + 1], flags, tile);
}

#include "launchfx.h"
#include "box3d.h"
#include "cart3d.h"
#include "pool.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

namespace banana
{
	namespace
	{
		inline float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
		inline float easeInOut(float t) { t = clamp01(t); return t < 0.5f ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3.0f) / 2; }
		inline float easeOut(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }
		inline float smooth(float a, float b, float x) { float t = clamp01((x - a) / (b - a)); return t * t * (3 - 2 * t); }
		inline float lerp(float a, float b, float k) { return a + (b - a) * k; }
		// (t ms through a phase that starts at a and lasts len: 0..1)
		inline float phase(double t, double a, double len) { return clamp01((float)((t - a) / len)); }

		// rows y0..y1 shared out over the frame's threads
		template <class F> void rows(int y0, int y1, const F& fn)
		{
			const int n = y1 - y0, band = 16;
			if (n <= 0) return;
			Pool::get().run((n + band - 1) / band, [&](int i)
			{
				for (int y = y0 + i * band; y < std::min(y1, y0 + (i + 1) * band); y++) fn(y);
			});
		}

		// ---- pixels as the screens hold them: premultiplied 0xAARRGGBB, worked on two channels at a time (red and blue,
		// alpha and green: 16-bit lanes in one word), never one by one in floats: a frame's millions of pixels on the
		// Thor's cores in a few milliseconds

		// a and b mixed, f (0..256) of b
		inline uint32_t lerpP(uint32_t a, uint32_t b, uint32_t f)
		{
			const uint32_t g = 256 - f;
			const uint32_t rb = (((a & 0xff00ffu) * g + (b & 0xff00ffu) * f) >> 8) & 0xff00ffu;
			const uint32_t ag = (((a >> 8) & 0xff00ffu) * g + ((b >> 8) & 0xff00ffu) * f) & 0xff00ff00u;
			return rb | ag;
		}
		// q faded to k (0..256)
		inline uint32_t mulP(uint32_t q, uint32_t k)
		{
			return ((((q & 0xff00ffu) * k) >> 8) & 0xff00ffu) | ((((q >> 8) & 0xff00ffu) * k) & 0xff00ff00u);
		}
		// q over the opaque pixel d
		inline void overP(uint32_t& d, uint32_t q)
		{
			if (!q) return;
			const uint32_t na = 255 - (q >> 24), e = d;
			const uint32_t rb = (((e & 0xff00ffu) * na + 0x800080u) >> 8) & 0xff00ffu, g = (((e & 0x00ff00u) * na + 0x008000u) >> 8) & 0x00ff00u;
			uint32_t r = (q & 0xff00ffu) + rb, gg = (q & 0x00ff00u) + g;
			// (light added past white: held at white, lane by lane)
			if (r & 0x01000100u) r = (r & 0xff00ffu) | ((r & 0x01000000u) ? 0xff0000u : 0) | ((r & 0x100u) ? 0xffu : 0);
			if (gg & 0x10000u) gg = 0xff00u;
			d = 0xff000000u | (r & 0xff00ffu) | (gg & 0x00ff00u);
		}
		// a sprite's colour at (u, v) (its px; their centres at i + 0.5), bilinear; transparent outside it
		inline uint32_t sampleP(const FxSprite& s, float u, float v)
		{
			u -= 0.5f; v -= 0.5f;
			if (u < -1 || v < -1 || u >= s.w || v >= s.h) return 0;
			const int x0 = (int)std::floor(u), y0 = (int)std::floor(v);
			const uint32_t fx = (uint32_t)((u - x0) * 256), fy = (uint32_t)((v - y0) * 256);
			auto at = [&](int x, int y) -> uint32_t { return (unsigned)x < (unsigned)s.w && (unsigned)y < (unsigned)s.h ? s.px[(size_t)y * s.w + x] : 0; };
			const uint32_t c00 = at(x0, y0), c10 = at(x0 + 1, y0), c01 = at(x0, y0 + 1), c11 = at(x0 + 1, y0 + 1);
			if (!(c00 | c10 | c01 | c11)) return 0;
			return lerpP(lerpP(c00, c10, fx), lerpP(c01, c11, fx), fy);
		}
		inline uint32_t premul(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
		{
			if (!a) return 0;
			return ((uint32_t)a << 24) | ((uint32_t)((r * a + 127) / 255) << 16) | ((uint32_t)((g * a + 127) / 255) << 8) | (uint32_t)((b * a + 127) / 255);
		}
		inline uint32_t packRgb(float r, float g, float b, float a = 255)
		{
			auto c = [](float v) { return (uint32_t)std::lround(std::min(255.0f, std::max(0.0f, v))); };
			return (c(a) << 24) | (c(r) << 16) | (c(g) << 8) | c(b);
		}
		inline void rgbOf(uint32_t c, float o[3]) { o[0] = (float)((c >> 16) & 255); o[1] = (float)((c >> 8) & 255); o[2] = (float)(c & 255); }
		inline uint32_t k256(float k) { return (uint32_t)std::lround(clamp01(k) * 256); }

		struct Box { int x0, y0, x1, y1; };
		Box clipTo(float x0, float y0, float x1, float y1, int W, int H)
		{
			return { std::max(0, (int)std::floor(x0)), std::max(0, (int)std::floor(y0)), std::min(W, (int)std::ceil(x1)), std::min(H, (int)std::ceil(y1)) };
		}
		// what this frame drew on (LaunchFx::frame's: the part of the screen to clear and show again next time)
		Damage* touched = nullptr;
		inline void note(const Box& b) { if (touched && b.x1 > b.x0 && b.y1 > b.y0) touched->add({ b.x0, b.y0, b.x1, b.y1 }); }

		// what is done to a sprite's colour as it is drawn: faded (alpha), turned towards a light colour (glowK of glow),
		// and a band of light across it (sweep: where the band's middle is, 0..1 from its left to its right; < -1 none)
		struct Look { float alpha = 1, glowK = 0; float glow[3] = { 255, 255, 255 }; float sweep = -2; };
		// the band's light d from its middle (a soft middle and a softer skirt), 0..256, in 1/256ths of d
		struct SweepTable
		{
			uint16_t k[2 * 166 + 1];
			SweepTable()
			{
				for (int i = 0; i <= 2 * 166; i++)
				{
					const float d = (i - 166) / 256.0f;
					k[i] = (uint16_t)std::lround(256 * (0.55f * std::exp(-d * d * 220) + 0.18f * std::exp(-d * d * 18)));
				}
			}
		};
		const SweepTable sweepK;
		inline uint32_t shade(uint32_t q, const Look& lk, float su, float sv)
		{
			if (!q) return 0;
			// (the band's light: none this far from its middle)
			const float d = lk.sweep > -1 ? (su + 0.42f * (sv - 0.5f)) - lk.sweep : 9;
			if (lk.glowK <= 0)
			{
				if (std::fabs(d) < 0.645f)
				{
					// (light added in the band, up to the pixel's own alpha: lanes, no floats)
					const uint32_t kk = sweepK.k[(int)(d * 256) + 166], a = q >> 24;
					const uint32_t add = (kk * a) >> 8;
					auto ch = [&](int sh, float gw) { const uint32_t v = ((q >> sh) & 255) + ((add * (uint32_t)(gw * 0.35f + 166)) >> 8); return std::min(a, v) << sh; };
					q = (q & 0xff000000u) | ch(16, lk.glow[0]) | ch(8, lk.glow[1]) | ch(0, lk.glow[2]);
				}
				return lk.alpha < 1 ? mulP(q, k256(lk.alpha)) : q;
			}
			float c[4] = { (float)((q >> 16) & 255), (float)((q >> 8) & 255), (float)(q & 255), (float)(q >> 24) };
			if (lk.glowK > 0)
				for (int i = 0; i < 3; i++) c[i] = lerp(c[i], lk.glow[i] * c[3] / 255, lk.glowK);
			if (std::fabs(d) <= 0.65f)
			{
				// (a band leaning 24 degrees, a soft middle and a softer skirt: light passing over glossy plastic)
				const float k = 0.55f * std::exp(-d * d * 220) + 0.18f * std::exp(-d * d * 18);
				for (int i = 0; i < 3; i++) c[i] = std::min(c[3], c[i] + k * c[3] * (lk.glow[i] / 255 * 0.35f + 0.65f));
			}
			for (int i = 0; i < 4; i++) c[i] *= lk.alpha;
			return packRgb(c[0], c[1], c[2], c[3]);
		}

		// a sprite drawn with its anchor at (cx, cy), k screen px a sprite px
		void drawSprite(uint32_t* dst, int W, int H, const FxSprite& s, float cx, float cy, float k, const Look& lk)
		{
			if (s.empty() || k <= 0.001f || lk.alpha <= 0.002f) return;
			const float x0 = cx - s.ax * k, y0 = cy - s.ay * k;
			const Box b = clipTo(x0, y0, x0 + s.w * k, y0 + s.h * k, W, H);
			note(b);
			const float inv = 1 / k;
			const bool plain = lk.glowK <= 0 && lk.sweep <= -1;
			const uint32_t ka = k256(lk.alpha);
			if (std::fabs(k - 1) < 1e-4f && plain)
			{
				// (at its own size: each pixel its own, placed on whole pixels, no sampling)
				const int ix = (int)std::lround(x0), iy = (int)std::lround(y0);
				const Box c = clipTo((float)ix, (float)iy, (float)(ix + s.w), (float)(iy + s.h), W, H);
				note(c);
				rows(c.y0, c.y1, [&](int y)
				{
					uint32_t* row = dst + (size_t)y * W;
					const uint32_t* src = &s.px[(size_t)(y - iy) * s.w - ix];
					for (int x = c.x0; x < c.x1; x++) if (src[x]) overP(row[x], ka < 256 ? mulP(src[x], ka) : src[x]);
				});
				return;
			}
			rows(b.y0, b.y1, [&](int y)
			{
				uint32_t* row = dst + (size_t)y * W;
				const float v = (y + 0.5f - y0) * inv;
				float u = (b.x0 + 0.5f - x0) * inv;
				for (int x = b.x0; x < b.x1; x++, u += inv)
				{
					uint32_t q = sampleP(s, u, v);
					if (!q) continue;
					if (plain) { if (ka < 256) q = mulP(q, ka); }
					else q = shade(q, lk, u / s.w, v / s.h);
					overP(row[x], q);
				}
			});
		}

		// The case turning: of its pictures made at a few angles, the two either side of the angle it is at now, each
		// turned the rest of the way by a perspective warp of its front's plane (a small turn: the front's plane moved
		// exactly, the spine's narrow strip nearly), and mixed by how near each is. So the two agree and nothing doubles.
		// (yaw: degrees; S: screen px a millimetre; F: the camera's distance and zc the front's, millimetres: box3d's.)
		// A column of the screen is a column of each picture, scaled: worked out once a column, not a pixel
		struct Turned { const FxSprite* s; float yaw; };
		void drawTurn(uint32_t* dst, int W, int H, const Turned& a, const Turned& b, float yaw, float cx, float cy, float S, float F, float zc)
		{
			// (warped, the two agree: mixed only round the middle between them, one picture alone either side)
			const float f = std::fabs(a.yaw - b.yaw) < 0.01f ? 0 : smooth(0.3f, 0.7f, (a.yaw - yaw) / (a.yaw - b.yaw));
			const float ry = yaw * (float)M_PI / 180, cyw = std::cos(ry), syw = std::sin(ry);
			struct One { const FxSprite* s; float c, sn, w, k; };
			One ones[2] = { { a.s, std::cos(a.yaw * (float)M_PI / 180), std::sin(a.yaw * (float)M_PI / 180), 1 - f, 0 },
				{ b.s, std::cos(b.yaw * (float)M_PI / 180), std::sin(b.yaw * (float)M_PI / 180), f, 0 } };
			// (where they can reach: each picture's box at this size, and a little more for the warp)
			float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
			for (One& o : ones)
			{
				if (o.w <= 0.004f || !o.s || o.s->empty()) { o.w = 0; continue; }
				o.k = S / o.s->scale;
				const float m = 0.06f * o.s->w * o.k;
				x0 = std::min(x0, cx - o.s->ax * o.k - m); x1 = std::max(x1, cx + (o.s->w - o.s->ax) * o.k + m);
				y0 = std::min(y0, cy - o.s->ay * o.k - m); y1 = std::max(y1, cy + (o.s->h - o.s->ay) * o.k + m);
			}
			if (x1 < x0) return;
			const Box bb = clipTo(x0, y0, x1, y1, W, H);
			note(bb);
			const int n = bb.x1 - bb.x0;
			if (n <= 0) return;
			// each column: where it is in each picture (u), and how a row there maps into it (v = ay + ys * kv)
			std::vector<float> col((size_t)n * 4);
			std::vector<uint8_t> ok((size_t)n);
			const float inv = 1 / S;
			for (int i = 0; i < n; i++)
			{
				const float xs = (bb.x0 + i + 0.5f - cx) * inv, den = xs * syw - F * cyw;
				if (std::fabs(den) < 1e-4f) continue;
				// the point of the front's plane seen in this column at this angle...
				const float X = (F * zc * syw - xs * F + xs * zc * cyw) / den;
				const float ymul = (F - (-X * syw + zc * cyw)) / F;
				ok[(size_t)i] = 1;
				for (int j = 0; j < 2; j++)
				{
					const One& o = ones[j];
					if (o.w <= 0) continue;
					// ...where it is in that picture
					const float xp = X * o.c + zc * o.sn, zp = -X * o.sn + zc * o.c, p = F / (F - zp);
					col[(size_t)i * 4 + j * 2] = o.s->ax + xp * p * o.s->scale;
					col[(size_t)i * 4 + j * 2 + 1] = ymul * p * o.s->scale;
				}
			}
			const uint32_t fb = k256(ones[1].w), useA = ones[0].w > 0, useB = ones[1].w > 0;
			rows(bb.y0, bb.y1, [&](int y)
			{
				uint32_t* row = dst + (size_t)y * W;
				const float ys = (y + 0.5f - cy) * inv;
				for (int i = 0; i < n; i++)
				{
					if (!ok[(size_t)i]) continue;
					const float* c = &col[(size_t)i * 4];
					const uint32_t qa = useA ? sampleP(*ones[0].s, c[0], ones[0].s->ay + ys * c[1]) : 0;
					const uint32_t qb = useB ? sampleP(*ones[1].s, c[2], ones[1].s->ay + ys * c[3]) : 0;
					overP(row[bb.x0 + i], !useB ? qa : !useA ? qb : lerpP(qa, qb, fb));
				}
			});
		}

		// the lid: the front-on picture turned th radians about its spine (the hinge, hx on the screen) towards you and
		// to the left, in perspective (F: the camera's distance, px; the view's middle cx, cy); past edge-on its inside
		// (k: the picture's size, screen px a picture px, about (cx, cy)). A column of the screen is a column of the lid
		void drawLid(uint32_t* dst, int W, int H, const FxSprite& s, float lidX0, float lidX1, float cx, float cy, float k, float th, float F,
			uint32_t back, float alpha)
		{
			if (s.empty() || alpha <= 0.002f || k <= 0.001f) return;
			const float x0 = cx - s.ax * k, y0 = cy - s.ay * k, ik = 1 / k;
			const float hx = x0 + lidX0 * k, a = hx - cx, lw = (lidX1 - lidX0) * k;
			const float ct = std::cos(th), st = std::sin(th);
			const bool front = F * ct + a * st > 0;
			float bc[3];
			rgbOf(back, bc);
			// (its outline: the hinge and the far edge, top and bottom, projected)
			float minX = hx, maxX = hx, minY = y0, maxY = y0 + s.h * k;
			for (float d : { 0.0f, lw })
			{
				const float p = F / std::max(1.0f, F - d * st), px = cx + (a + d * ct) * p;
				minX = std::min(minX, px); maxX = std::max(maxX, px);
				minY = std::min(minY, cy + (y0 - cy) * p); maxY = std::max(maxY, cy + (y0 + s.h * k - cy) * p);
			}
			const Box b = clipTo(minX - 1, minY - 1, maxX + 1, maxY + 1, W, H);
			note(b);
			const int n = b.x1 - b.x0;
			if (n <= 0) return;
			const float lightK = front ? 0.92f + 0.08f * ct : 0.75f + 0.25f * std::fabs(ct);
			// each column: where it is on the lid (u), how its rows map (v = va + y * vb), and its inside's colour
			struct Col { float u, va, vb; uint32_t inside; bool ok; };
			std::vector<Col> cols((size_t)n);
			for (int i = 0; i < n; i++)
			{
				Col& c = cols[(size_t)i];
				c.ok = false;
				const float dx = b.x0 + i + 0.5f - cx, den = F * ct + dx * st;
				if (std::fabs(den) < 1e-3f) continue;
				const float d = F * (dx - a) / den;
				if (d < -1 || d > lw + 1) continue;
				const float p = F / std::max(1.0f, F - d * st);
				c.ok = true;
				c.u = lidX0 + d * ik;
				c.vb = ik / p;
				c.va = (0.5f - cy) / p * ik + (cy - y0) * ik;
				const float g = lightK * (1 - 0.18f * (d / std::max(1.0f, lw)));
				c.inside = packRgb(bc[0] * g, bc[1] * g, bc[2] * g);
			}
			const uint32_t ka = k256(alpha), kf = k256(lightK * alpha);
			rows(b.y0, b.y1, [&](int y)
			{
				uint32_t* row = dst + (size_t)y * W;
				for (int i = 0; i < n; i++)
				{
					const Col& c = cols[(size_t)i];
					if (!c.ok) continue;
					uint32_t q = sampleP(s, c.u, c.va + y * c.vb);
					if (!q) continue;
					// (the front lit as it turns; the inside: its plastic, in the lid's outline)
					q = front ? mulP(q, kf) : mulP(c.inside, ((q >> 24) * ka) >> 8);
					overP(row[b.x0 + i], q);
				}
			});
		}

		// light added round a point (a glow: r its radius, px; its middle white) and along a line through it (the flare)
		void drawGlow(uint32_t* dst, int W, int H, float cx, float cy, float r, float k, const float col[3])
		{
			if (k <= 0.002f || r <= 0.1f) return;
			const Box b = clipTo(cx - r * 3, cy - r * 3, cx + r * 3, cy + r * 3, W, H);
			note(b);
			const float inv = 1 / (r * r);
			rows(b.y0, b.y1, [&](int y)
			{
				uint32_t* row = dst + (size_t)y * W;
				for (int x = b.x0; x < b.x1; x++)
				{
					const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, e = std::exp(-(dx * dx + dy * dy) * inv) * k;
					if (e < 0.002f) continue;
					const float wk = clamp01(e - 0.6f) * 2.5f, m = std::min(1.0f, e);
					overP(row[x], packRgb(lerp(col[0], 255, wk) * m, lerp(col[1], 255, wk) * m, lerp(col[2], 255, wk) * m, 0));
				}
			});
		}
		void drawFlare(uint32_t* dst, int W, int H, float cx, float cy, float half, float k, const float col[3])
		{
			if (k <= 0.002f || half <= 1) return;
			const float sig = 26, core = 1.6f;
			const Box b = clipTo(cx - half - 40, cy - sig * 3, cx + half + 40, cy + sig * 3, W, H);
			note(b);
			const int n = b.x1 - b.x0;
			if (n <= 0) return;
			// (fading out towards its ends: a column's share)
			std::vector<float> along((size_t)n), core2((size_t)n);
			for (int i = 0; i < n; i++)
			{
				const float dx = std::fabs(b.x0 + i + 0.5f - cx) / half;
				along[(size_t)i] = clamp01(1 - dx * dx) * clamp01(1 - dx);
				core2[(size_t)i] = std::sqrt(along[(size_t)i]);
			}
			rows(b.y0, b.y1, [&](int y)
			{
				uint32_t* row = dst + (size_t)y * W;
				const float dy = y + 0.5f - cy;
				const float glow = std::exp(-dy * dy / (sig * sig)) * 0.55f * k, line = std::exp(-dy * dy / (core * core)) * k;
				if (glow + line < 0.002f) return;
				for (int i = 0; i < n; i++)
				{
					const float g = glow * along[(size_t)i], l = line * core2[(size_t)i];
					if (g + l < 0.002f) continue;
					overP(row[b.x0 + i], packRgb(col[0] * g + lerp(col[0], 255, 0.75f) * l, col[1] * g + lerp(col[1], 255, 0.75f) * l,
						col[2] * g + lerp(col[2], 255, 0.75f) * l, 0));
				}
			});
		}

		// ---- the pictures made ahead ---------------------------------------------------------------------------------

		// the disc: the cover printed on it, a mirrored ring round the clear hub, the hole; the label's lacquer catching
		// the light in two soft spokes (a disc's sheen)
		FxSprite makeDisc(const rnds::Bitmap& art, int D)
		{
			FxSprite s;
			s.w = s.h = D;
			s.px.assign((size_t)D * D, 0);
			s.ax = s.ay = D / 2.0f;
			const rnds::Bitmap cov = rnds::cover(art, D, D);
			const float R = D / 2.0f;
			rows(0, D, [&](int y)
			{
				for (int x = 0; x < D; x++)
				{
					const float dx = x + 0.5f - R, dy = y + 0.5f - R, r = std::sqrt(dx * dx + dy * dy) / R;
					if (r > 1.01f || r < 0.115f) continue;
					const float edge = clamp01((1 - r) * R + 0.5f) * clamp01((r - 0.125f) * R + 0.5f);	// (smooth outline)
					float c[3], a = 1;
					if (r < 0.19f) { c[0] = c[1] = c[2] = 215; a = 0.35f; }			// the clear hub
					else if (r < 0.29f)
					{
						// the mirror ring: bright where it faces the light
						const float ang = std::atan2(dy, dx), m = 0.5f + 0.5f * std::cos(2 * (ang + 0.9f));
						c[0] = c[1] = c[2] = 120 + 120 * m; a = 1;
					}
					else if (r > 0.982f) { c[0] = c[1] = c[2] = 200; a = 0.5f; }	// the clear rim
					else
					{
						const uint8_t* p = cov.empty() ? nullptr : &cov.px[((size_t)y * cov.w + x) * 4];
						for (int i = 0; i < 3; i++) c[i] = p ? p[i] : 128;
						// (the label's edge a touch darker; the sheen)
						const float ang = std::atan2(dy, dx), sheen = std::pow(std::max(0.0f, std::cos(2 * (ang - 0.55f))), 10.0f) * 0.16f;
						const float vig = 1 - 0.12f * smooth(0.85f, 0.98f, r) - 0.08f * (1 - smooth(0.29f, 0.34f, r));
						for (int i = 0; i < 3; i++) c[i] = std::min(255.0f, c[i] * vig + 255 * sheen);
					}
					a *= edge;
					s.px[(size_t)y * D + x] = premul((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2], (uint8_t)std::lround(a * 255));
				}
			});
			return s;
		}

		// a rounded rectangle's coverage at a pixel (corner radii: rl on the left, rr on the right)
		inline float rrect(float x, float y, float w, float h, float rl, float rr)
		{
			const float r = x < w / 2 ? rl : rr;
			const float qx = std::fabs(x - w / 2) - (w / 2 - r), qy = std::fabs(y - h / 2) - (h / 2 - r);
			const float d = std::min(std::max(qx, qy), 0.0f) + std::sqrt(std::max(qx, 0.0f) * std::max(qx, 0.0f) + std::max(qy, 0.0f) * std::max(qy, 0.0f)) - r;
			return clamp01(0.5f - d);
		}

		// the opened case's inside: the back half's moulding in its plastic (a jewel case's black tray), a lip round it,
		// and where the item sits: a disc's hub, a cartridge's well
		FxSprite makeTray(const FxSprite& front, const LaunchArt& a, uint32_t plastic, float D, bool caseKind)
		{
			FxSprite t;
			t.w = front.w; t.h = front.h; t.ax = front.ax; t.ay = front.ay; t.scale = front.scale;
			t.px.assign((size_t)t.w * t.h, 0);
			// (the front's lit box)
			int x0 = t.w, x1 = -1, y0 = t.h, y1 = -1;
			for (int y = 0; y < t.h; y++)
				for (int x = 0; x < t.w; x++)
					if ((front.px[(size_t)y * t.w + x] >> 24) > 128) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
			if (x1 < x0) return t;
			const float S = front.scale, w = (float)(x1 - x0 + 1), h = (float)(y1 - y0 + 1);
			float pc[3];
			rgbOf(plastic, pc);
			const float lum = (0.3f * pc[0] + 0.59f * pc[1] + 0.11f * pc[2]) / 255;
			float in[3];
			for (int i = 0; i < 3; i++) in[i] = lum > 0.5f ? pc[i] * 0.80f : std::min(255.0f, pc[i] + 10);
			const float rl = (caseKind ? D * BOX_SPINE_R : 0.9f) * S, rr = (caseKind ? 1.6f : 0.9f) * S, lip = 2.6f * S;
			const float icx = t.ax + a.itemX * S, icy = t.ay + a.itemY * S;	// (where the item sits)
			const float ih = a.itemMm * S, iw = a.disc ? ih : ih * cartAspect("nds");
			rows(y0, y1 + 1, [&](int y)
			{
				for (int x = x0; x <= x1; x++)
				{
					const float lx = x + 0.5f - x0, ly = y + 0.5f - y0;
					const float cov = rrect(lx, ly, w, h, rl, rr);
					if (cov <= 0) continue;
					// (lit from the top, the lip's wall: a light line inside the edge, a shade inside that)
					float k = 1.05f - 0.16f * (ly / h);
					const float inner = rrect(lx - lip, ly - lip, w - 2 * lip, h - 2 * lip, std::max(1.0f, rl - lip), std::max(1.0f, rr - lip));
					k *= 1 + 0.10f * (1 - inner) - 0.06f * clamp01(inner) * (1 - rrect(lx - lip - 3, ly - lip - 3, w - 2 * lip - 6, h - 2 * lip - 6, std::max(1.0f, rl - lip), std::max(1.0f, rr - lip)));
					const float dx = x + 0.5f - icx, dy = y + 0.5f - icy;
					if (a.disc)
					{
						// the hub: a raised ring of teeth round a dark middle
						const float r = std::sqrt(dx * dx + dy * dy) / S;
						if (r < 11) k *= r < 7.2f ? 0.72f : 1.12f + 0.05f * std::cos(std::atan2(dy, dx) * 12);
						else if (r < a.itemMm / 2 + 1.5f && r > a.itemMm / 2 - 0.6f) k *= 0.9f;	// (the disc's seat)
					}
					else if (std::fabs(dx) < iw / 2 + 1.2f * S && std::fabs(dy) < ih / 2 + 1.2f * S) k *= 0.82f;	// (the cartridge's well)
					t.px[(size_t)y * t.w + x] = premul((uint8_t)std::min(255.0f, in[0] * k), (uint8_t)std::min(255.0f, in[1] * k), (uint8_t)std::min(255.0f, in[2] * k),
						(uint8_t)std::lround(cov * 255));
				}
			});
			return t;
		}

		bool isDiscShape(const std::string& s)
		{
			static const char* const D[] = { "ps2", "gc", "wii", "wiiu", "ps3", "xbox", "x360", "dvd", "psp", "psx", "cd", "dc", "saturn", "segacd" };
			for (const char* d : D) if (s == d) return true;
			return false;
		}
		double msSince(std::chrono::steady_clock::time_point t0)
		{
			return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		}
	}

	FxSprite fxSprite(const rnds::Bitmap& b)
	{
		FxSprite s;
		if (b.empty() || b.alpha) return s;
		s.w = b.w; s.h = b.h; s.ax = b.w / 2.0f; s.ay = b.h / 2.0f;
		s.px.resize((size_t)b.w * b.h);
		for (size_t i = 0; i < s.px.size(); i++) s.px[i] = premul(b.px[i * 4], b.px[i * 4 + 1], b.px[i * 4 + 2], b.px[i * 4 + 3]);
		return s;
	}

	size_t LaunchArt::bytes() const
	{
		size_t n = tray.bytes() + item.bytes();
		for (const FxSprite& p : poses) n += p.bytes();
		return n;
	}

	std::string launchKey(const LaunchSource& s)
	{
		char b[128];
		snprintf(b, sizeof b, "|%g|%g|%g|%d|%d|%d|%d", s.yaw, s.pitch, s.light, s.boxW, s.boxH, s.screenW, s.screenH);
		return s.src + "|" + s.shape + "|" + s.system + b + "|" + s.title + "|" + s.font;
	}

	void launchStart(LaunchArt& a, const LaunchSource& s)
	{
		if (a.kind == LaunchArt::FLAT) return;
		BoxPose p;
		p.yaw = s.yaw + s.turn; p.pitch = s.pitch; p.light = s.light; p.scale = s.scale;
		BoxPlace pl;
		if (!placeBox(s.shape, a.artW, a.artH, p, s.boxW, s.boxH, pl)) return;
		a.startScale = pl.scale; a.startAx = pl.cx; a.startAy = pl.cy; a.startYaw = p.yaw;
	}

	std::shared_ptr<LaunchArt> prepareLaunch(const LaunchSource& s, const std::atomic<bool>* cancel)
	{
		const auto t0 = std::chrono::steady_clock::now();
		auto stop = [&] { return cancel && cancel->load(); };
		const rnds::Bitmap art = rnds::decodeFile(s.src);
		if (art.empty() || art.alpha) return nullptr;
		auto a = std::make_shared<LaunchArt>();
		a->key = launchKey(s);
		BoxPose lp;
		lp.yaw = s.yaw; lp.pitch = s.pitch; lp.light = s.light;
		const BoxPrint print{ s.title, s.font };
		BoxPlace pl;
		// (a ready-made render, or a system with no case: the picture itself comes forward)
		if (s.shape == "ready" || s.shape == "none" || isRenderedBox(art) || !placeBox(s.shape, art.w, art.h, lp, s.boxW, s.boxH, pl))
		{
			a->kind = LaunchArt::FLAT;
			a->ms = msSince(t0);
			return a;
		}
		a->startScale = pl.scale; a->startAx = pl.cx; a->startAy = pl.cy;
		a->kind = (LaunchArt::Kind)pl.kind;
		a->boxH = pl.H; a->boxWmm = pl.W; a->boxDmm = pl.D; a->startYaw = s.yaw;
		a->artW = art.w; a->artH = art.h;
		// in front: as big as fits 74 % of the screen's height and 56 % of its width, the front's perspective counted
		const float SF = std::min(0.74f * s.screenH / (pl.H * 1.03f), 0.56f * s.screenW / (pl.W * 1.03f));
		static const float YAW[3] = { 14, 6, 0 }, PITCH[3] = { 0.6f, 0.25f, 0 };
		for (int i = 0; i < 3; i++)
		{
			if (stop()) return nullptr;
			BoxPose p = lp;
			p.yaw = YAW[i]; p.pitch = s.pitch * PITCH[i]; p.scale = SF;
			BoxPlace at;
			FxSprite& sp = a->poses[i];
			sp = fxSprite(renderBox(s.shape, art, p, 4096, 4096, &at, &print));
			if (sp.empty()) return nullptr;
			sp.ax = at.cx; sp.ay = at.cy; sp.scale = SF;
		}
		// the front-on pose's front, along its middle row: the lid's hinge and its far edge
		{
			const FxSprite& f = a->poses[2];
			const int y = std::min(f.h - 1, std::max(0, (int)f.ay));
			int x0 = f.w, x1 = -1;
			for (int x = 0; x < f.w; x++) if ((f.px[(size_t)y * f.w + x] >> 24) > 128) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
			a->lidX0 = (float)std::max(0, x0); a->lidX1 = (float)std::max(x0 + 1, x1 + 1);
		}
		if (stop()) return nullptr;
		// the cartridge or the disc, and where it sits
		const std::string base = boxBaseShape(s.shape);	// ("ds@eu": "ds")
		a->disc = isDiscShape(base);
		if (!a->disc)
		{
			a->itemMm = base == "md" || base == "sms" ? 0.5f * pl.H : a->kind == LaunchArt::CARD ? 0.42f * pl.H : 33;
			a->itemX = a->kind == LaunchArt::CARD ? 0 : 0.12f * pl.W;
			a->itemY = a->kind == LaunchArt::CARD ? 0 : -0.04f * pl.H;
			// (one height for every game: the card's buffer of shapes is kept per pose and size, cart3d.cpp)
			CartPose cp;
			cp.yaw = 0; cp.pitch = 0; cp.height = std::max(64, (int)std::lround(0.42f * s.screenH));
			a->item = fxSprite(renderCart(s.system, art, cp));
			if (!a->item.empty()) a->item.scale = (a->item.h * (1 - 2 * CART_MARGIN)) / a->itemMm;
			else a->disc = true;	// (no card for it: a disc after all)
		}
		if (a->disc)
		{
			a->itemMm = a->kind == LaunchArt::JEWEL ? 118 : std::min(120.0f, 0.89f * pl.W);
			a->itemX = a->kind == LaunchArt::JEWEL ? 6.5f : 0;
			a->itemY = 0;
			const int D = std::max(64, (int)std::lround(0.62f * s.screenH));
			a->item = makeDisc(art, D);
			a->item.scale = D / a->itemMm;
		}
		if (stop()) return nullptr;
		if (a->kind != LaunchArt::CARD)
		{
			a->tray = makeTray(a->poses[2], *a, a->kind == LaunchArt::JEWEL ? 0x161618u : pl.plastic, pl.D, a->kind == LaunchArt::CASE);
			float pc[3];
			rgbOf(a->kind == LaunchArt::JEWEL ? 0x2a2a2eu : pl.plastic, pc);
			a->lidBack = 0xff000000u | ((uint32_t)(pc[0] * 0.55f) << 16) | ((uint32_t)(pc[1] * 0.55f) << 8) | (uint32_t)(pc[2] * 0.55f);
		}
		a->ms = msSince(t0);
		return a;
	}

	LaunchPrep::~LaunchPrep()
	{
		if (cancel) *cancel = true;
		if (job.valid()) job.wait();
	}

	void LaunchPrep::poll(bool wait)
	{
		if (!job.valid()) return;
		if (!wait && job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
		std::shared_ptr<LaunchArt> a = job.get();
		if (a && !cancel->load()) art = a;
		jobKey.clear();
	}

	void LaunchPrep::start(const LaunchSource& s)
	{
		art.reset();	// (one case's pictures at a time)
		cancel = std::make_shared<std::atomic<bool>>(false);
		jobKey = launchKey(s);
		job = std::async(std::launch::async, [s, c = cancel] { return prepareLaunch(s, c.get()); });
	}

	void LaunchPrep::see(const LaunchSource& s, double now, double restMs)
	{
		poll();
		const std::string k = launchKey(s);
		if ((art && art->key == k) || jobKey == k) return;
		if (k != seen) { seen = k; seenAt = now; }
		if (job.valid()) { *cancel = true; return; }	// (another case's: given up, this one next time round)
		if (now - seenAt >= restMs) start(s);
	}

	std::shared_ptr<LaunchArt> LaunchPrep::take(const LaunchSource& s, double waitMs)
	{
		poll();
		const std::string k = launchKey(s);
		if (art && art->key == k) return art;
		if (job.valid() && jobKey != k)
		{
			// (another case's, still being made: given up without waiting for its picture to finish)
			*cancel = true;
			std::thread([j = std::move(job)]() mutable { j.wait(); }).detach();
			jobKey.clear();
		}
		if (!job.valid()) start(s);
		if (waitMs >= 0 && job.wait_for(std::chrono::microseconds((long long)(waitMs * 1000))) != std::future_status::ready) return nullptr;
		poll(true);
		return art && art->key == k ? art : nullptr;
	}

	void LaunchPrep::drop()
	{
		if (job.valid())
		{
			// (given up: it stops at its next picture, on its own - a game's start doesn't wait for it)
			*cancel = true;
			std::thread([j = std::move(job)]() mutable { j.wait(); }).detach();
			jobKey.clear();
		}
		art.reset();
		seen.clear();
		seenAt = -1;
	}

	const char* LaunchFx::kindName() const
	{
		if (!art || art->kind == LaunchArt::FLAT) return "flat";
		return art->kind == LaunchArt::CASE ? "case" : art->kind == LaunchArt::JEWEL ? "jewel" : "box";
	}

	void LaunchFx::begin(int caseScreen, const std::vector<uint32_t>* und, const int sw[2], const int sh[2], FxSprite st,
		float sx, float sy, float sw0, std::shared_ptr<const LaunchArt> a, uint32_t acc)
	{
		on = true;
		redrawAll();
		cs = caseScreen < 0 || caseScreen > 1 ? 0 : caseScreen;
		for (int i = 0; i < 2; i++) { W[i] = sw[i]; H[i] = sh[i]; under[i] = und[i]; }
		start = std::move(st);
		art = a;
		accent = acc & 0xffffff;
		// the case as it was drawn: its own picture at sw0 / its width on the screen
		const float k = start.w > 0 ? sw0 / start.w : 1;
		const bool flat = !art || art->kind == LaunchArt::FLAT;
		if (flat) { start.ax = start.w / 2.0f; start.ay = start.h / 2.0f; start.scale = 1; }
		else { start.ax = art->startAx; start.ay = art->startAy; start.scale = art->startScale; }
		c0x = sx + start.ax * k; c0y = sy + start.ay * k;
		s0 = start.scale * k;
		ctx = W[cs] / 2.0f; cty = H[cs] / 2.0f;
		// (flat: forward to 62 % of the screen's height)
		sF = flat ? 0.62f * H[cs] / std::max(1.0f, (float)start.h) : art->poses[2].scale;
		if (flat) { tTurn = 300; tOpen = tLift = 300; tInto = 380; tFlash = 520; tEnd = 640; }
		else if (art->kind == LaunchArt::CARD) { tTurn = 300; tOpen = 300; tLift = 480; tInto = 720; tFlash = 860; tEnd = 980; }
		else { tTurn = 300; tOpen = 280; tLift = 520; tInto = 760; tFlash = 900; tEnd = 1020; }
	}

	void LaunchFx::frame(double t, uint32_t* const scr[2], Damage* changed)
	{
		if (!on) return;
		const int os = 1 - cs;
		uint32_t* top = scr[cs];
		const int TW = W[cs], TH = H[cs];
		float acc[3];
		rgbOf(accent, acc);
		Damage now[2];
		// (a screen gone black: only what the last frame drew on it cleared, and shown again)
		auto clearLast = [&](int sc, uint32_t* px, int w)
		{
			const Damage& d = drewLast[sc];
			if (d.empty()) return;
			rows(d.y0, d.y1, [&](int y) { std::fill(px + (size_t)y * w + d.x0, px + (size_t)y * w + d.x1, 0xff000000u); });
			now[sc].add(d);
		};
		// ---- the screen with the case: everything else into black (260 ms), then black under it
		if (t >= 260 && blackLast[cs]) clearLast(cs, top, TW);
		else
		{
			now[cs] = { 0, 0, TW, TH };
			const float k = 1 - easeOut(phase(t, 0, 260));
			const uint32_t* u = under[cs].size() == (size_t)TW * TH ? under[cs].data() : nullptr;
			const uint32_t m = (uint32_t)std::lround(k * 256);
			rows(0, TH, [&](int y)
			{
				uint32_t* d = top + (size_t)y * TW;
				if (!u || m == 0) { std::fill(d, d + TW, 0xff000000u); return; }
				const uint32_t* s = u + (size_t)y * TW;
				for (int x = 0; x < TW; x++)
				{
					const uint32_t c = s[x];
					d[x] = 0xff000000u | ((((c & 0xff00ffu) * m) >> 8) & 0xff00ffu) | ((((c & 0x00ff00u) * m) >> 8) & 0x00ff00u);
				}
			});
		}
		blackLast[cs] = t >= 260;
		// ---- the other screen: it sinks (48 px) into black in 380 ms; the flare's light reaches its top edge
		{
			uint32_t* bot = scr[os];
			const int BW = W[os], BH = H[os];
			const float p = easeInOut(phase(t, 0, 380));
			const uint32_t* u = under[os].size() == (size_t)BW * BH ? under[os].data() : nullptr;
			Damage drew;
			if (p >= 1 && blackLast[os]) clearLast(os, bot, BW);
			else if (!u || p >= 1) { std::fill(bot, bot + (size_t)BW * BH, 0xff000000u); now[os] = { 0, 0, BW, BH }; }
			else
			{
				now[os] = { 0, 0, BW, BH };
				const int dy = (int)std::lround(48 * p);
				const uint32_t m = (uint32_t)std::lround((1 - p) * (1 - p) * 256);
				rows(0, BH, [&](int y)
				{
					uint32_t* d = bot + (size_t)y * BW;
					if (y < dy || m == 0) { std::fill(d, d + BW, 0xff000000u); return; }
					const uint32_t* s = u + (size_t)(y - dy) * BW;
					for (int x = 0; x < BW; x++)
					{
						const uint32_t c = s[x];
						d[x] = 0xff000000u | ((((c & 0xff00ffu) * m) >> 8) & 0xff00ffu) | ((((c & 0x00ff00u) * m) >> 8) & 0x00ff00u);
					}
				});
			}
			blackLast[os] = p >= 1;
			const float fl = phase(t, tFlash, 30) * (1 - phase(t, tFlash + 30, tEnd - tFlash - 30));
			if (fl > 0)
			{
				// (the accent's light from above: the top 150 rows, strongest at the edge)
				const int n = std::min(BH, 150);
				drew = { 0, 0, BW, n };
				rows(0, n, [&](int y)
				{
					const float g = 0.22f * fl * (1 - y / (float)n) * (1 - y / (float)n);
					const uint32_t q = packRgb(acc[0] * g, acc[1] * g, acc[2] * g, 0);
					uint32_t* d = bot + (size_t)y * BW;
					for (int x = 0; x < BW; x++) overP(d[x], q);
				});
			}
			now[os].add(drew);
			drewLast[os] = drew;
		}
		Damage drewTop;
		touched = &drewTop;
		const bool flat = !art || art->kind == LaunchArt::FLAT;
		// ---- the case comes forward, turning to face you
		const float e = easeInOut(phase(t, 0, tTurn));
		const float cx = lerp(c0x, ctx, e), cy = lerp(c0y, cty, e);
		const float S = s0 * std::pow(sF / s0, e);	// (its size grows evenly: by the same ratio each frame)
		// the case and its inside, from the lift on fading and falling back
		const float lift = easeInOut(phase(t, tLift, tInto - tLift));
		// (at its own size: drawn pixel for pixel, no sampling, while it fades)
		const float caseA = 1 - easeInOut(phase(t, tLift, (tInto - tLift) * 0.7)), caseK = 1;
		// where the item is and how big: in the case, risen out of it, then lifted to the front, then away into the screen
		Look ilk;
		for (int i = 0; i < 3; i++) ilk.glow[i] = lerp(acc[i], 255, 0.55f);
		if (flat)
		{
			// the picture itself: forward, a light across it, then away
			const float into = phase(t, tInto, tFlash - tInto);
			const float k = (S / start.scale) * std::pow(1 - into, 2.4f);
			ilk.sweep = lerp(-0.4f, 1.4f, phase(t, 200, 260));
			if (t < 200 || t > 460) ilk.sweep = -2;
			ilk.glowK = smooth(0.45f, 1.0f, into);
			if (into < 1) drawSprite(top, TW, TH, start, cx, cy, k, ilk);
		}
		else
		{
			const LaunchArt& A = *art;
			const bool cardBox = A.kind == LaunchArt::CARD;
			// (the poses: the layout's own picture, then 14, 6 and 0 degrees)
			const Turned P[4] = { { &start, A.startYaw }, { &A.poses[0], 14 }, { &A.poses[1], 6 }, { &A.poses[2], 0 } };
			const float yaw = A.startYaw * (1 - e);
			int i = 0;
			while (i < 2 && yaw < P[i + 1].yaw) i++;
			const FxSprite& front = A.poses[2];
			const float F = 4.0f * std::max(front.w, front.h);	// (the camera box3d sees it from: 4 box sizes away)
			// the item's place in the case (screen px, at the case's size in front)
			float restX = ctx + A.itemX * sF, restY = cty + A.itemY * sF;
			if (cardBox)
			{
				// (in the box: its top under the box's top edge; risen: two fifths of it out)
				const float topY = cty - front.ay;
				int y0 = 0;
				for (; y0 < front.h; y0++) if ((front.px[(size_t)y0 * front.w + (int)front.ax] >> 24) > 128) break;
				const float boxTop = topY + y0, ih = A.itemMm * sF;
				const float rise = easeOut(phase(t, tOpen, tLift + 60 - tOpen));
				restX = ctx;
				restY = lerp(boxTop + ih * 0.5f + 2 * sF, boxTop - ih * 0.12f, rise);
			}
			const float kRest = sF / A.item.scale;	// (the item's sprite at the case's size)
			const float into = phase(t, tInto, tFlash - tInto + 40);
			float ix = lerp(restX, ctx, lift), iy = lerp(restY, cty - 0.02f * TH, lift);
			float ik = kRest * std::pow(1 / kRest, lift);
			if (into > 0) { ik *= std::pow(1 - into, 2.4f); iy = lerp(cty - 0.02f * TH, cty, into); ix = ctx; }
			ilk.sweep = lerp(-0.4f, 1.4f, phase(t, tLift + 80, tInto + 60 - tLift - 80));
			if (t < tLift + 80 || t > tInto + 60) ilk.sweep = -2;
			ilk.glowK = smooth(0.45f, 1.0f, into);
			const bool itemShown = t >= tOpen && into < 1;
			if (t < tTurn)
			{
				// (the turn: two poses mixed; nothing opens yet)
				drawTurn(top, TW, TH, P[i], P[i + 1], yaw, cx, cy, S, 4.0f * std::max(A.boxWmm, A.boxH), A.boxDmm / 2);
			}
			else
			{
				// the case in front: its inside (the item in it) under the lid swinging open, or the box with the
				// cartridge rising out of its top (drawn behind it)
				const float ccx = ctx, ccy = cty;
				if (cardBox)
				{
					if (itemShown && lift < 0.5f) drawSprite(top, TW, TH, A.item, ix, iy, ik, ilk);
					Look lk;
					lk.alpha = caseA;
					drawSprite(top, TW, TH, front, ccx, ccy, caseK, lk);
					if (itemShown && lift >= 0.5f) drawSprite(top, TW, TH, A.item, ix, iy, ik, ilk);
				}
				else
				{
					Look lk;
					lk.alpha = caseA;
					drawSprite(top, TW, TH, A.tray, ccx, ccy, caseK, lk);
					const float th = (float)(115 * M_PI / 180) * easeInOut(phase(t, tOpen, tLift + 40 - tOpen));
					// (the item under the lid while it opens; over it once it lifts towards you)
					if (itemShown && lift <= 0) drawSprite(top, TW, TH, A.item, ix, iy, ik, ilk);
					drawLid(top, TW, TH, front, A.lidX0, A.lidX1, ccx, ccy, caseK, th, F, A.lidBack, caseA);
					if (itemShown && lift > 0) drawSprite(top, TW, TH, A.item, ix, iy, ik, ilk);
				}
			}
		}
		// ---- the point of light it falls into, and the flare across the screen
		{
			const float into = phase(t, tInto, tFlash - tInto + 40);
			const float pt = smooth(0.55f, 1.0f, into) * (1 - phase(t, tFlash + 20, tEnd - tFlash - 20));
			drawGlow(top, TW, TH, ctx, cty, 6 + 22 * phase(t, tFlash - 40, 120), 1.1f * pt, acc);
			const float fp = phase(t, tFlash, tEnd - tFlash);
			const float fk = easeOut(phase(t, tFlash, 40)) * (1 - easeInOut(phase(t, tFlash + 30, tEnd - tFlash - 30)));
			drawFlare(top, TW, TH, ctx, cty, 0.46f * TW * easeOut(fp * 1.6f), fk, acc);
		}
		touched = nullptr;
		now[cs].add(drewTop);
		drewLast[cs] = drewTop;
		if (changed) for (int i = 0; i < 2; i++) changed[i] = now[i];
	}
}

#include "soft.h"
#include <unordered_set>
#include "pool.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <chrono>

namespace banana
{
	// all four channels of a premultiplied word times k/255, rounded
	static inline uint32_t mul255(uint32_t p, uint32_t k)
	{
		uint32_t rb = (p & 0x00ff00ffu) * k + 0x00800080u;
		rb = ((rb + ((rb >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
		uint32_t ag = ((p >> 8) & 0x00ff00ffu) * k + 0x00800080u;
		ag = (ag + ((ag >> 8) & 0x00ff00ffu)) & 0xff00ff00u;
		return rb | ag;
	}

	// source-over, both premultiplied
	static inline uint32_t over(uint32_t s, uint32_t d)
	{
		uint32_t sa = s >> 24;
		if (sa == 255) return s;
		if (sa == 0 && s == 0) return d;
		return s + mul255(d, 255 - sa);
	}

	// the same arithmetic four pixels at a time (each channel in a 16-bit lane: x * k / 255 rounded, as mul255): the
	// rows' blends below give the same words as the loops of single pixels
	typedef uint8_t V8 __attribute__((vector_size(16)));
	typedef uint16_t V16 __attribute__((vector_size(32)));
	static inline V16 wide(V8 v) { return __builtin_convertvector(v, V16); }
	static inline V8 narrow(V16 v) { return __builtin_convertvector(v, V8); }
	static inline V16 div255(V16 t) { t += 128; return (t + (t >> 8)) >> 8; }
	static inline V8 load4(const uint32_t* p) { V8 v; memcpy(&v, p, 16); return v; }
	static inline void store4(uint32_t* p, V8 v) { memcpy(p, &v, 16); }
	static inline V8 alphas(V8 v) { return __builtin_shufflevector(v, v, 3, 3, 3, 3, 7, 7, 7, 7, 11, 11, 11, 11, 15, 15, 15, 15); }
	// source-over of premultiplied words, s + d * (255 - s's alpha) (as over(): its two shortcuts give the same)
	static inline V8 over4(V8 s, V8 d) { return s + narrow(div255(wide(d) * wide((V8)(255 - alphas(s))))); }

	// a row of premultiplied words over a row
	static void overRow(uint32_t* d, const uint32_t* s, int n)
	{
		int i = 0;
		for (; i + 4 <= n; i += 4) store4(d + i, over4(load4(s + i), load4(d + i)));
		for (; i < n; i++) d[i] = s[i] + mul255(d[i], 255 - (s[i] >> 24));
	}

	// a row of coverage times a premultiplied colour over a row
	static void coverRow(uint32_t* d, const uint8_t* c, uint32_t col, int n)
	{
		int i = 0;
		V8 colv = (V8)(uint32_t __attribute__((vector_size(16)))){ col, col, col, col };
		V16 colw = wide(colv);
		for (; i + 4 <= n; i += 4)
		{
			uint32_t c4; memcpy(&c4, c + i, 4);
			V8 cv = (V8)(uint32_t __attribute__((vector_size(16)))){ c4, c4, c4, c4 };
			cv = __builtin_shufflevector(cv, cv, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3);
			V8 sv = narrow(div255(colw * wide(cv)));
			store4(d + i, over4(sv, load4(d + i)));
		}
		for (; i < n; i++) d[i] = over(mul255(col, c[i]), d[i]);
	}

	static inline uint32_t tinted(uint32_t p, uint32_t tr, uint32_t tg, uint32_t tb, uint32_t ta);

	// a row of premultiplied words, tinted (tinted()), over a row
	static void tintRow(uint32_t* d, const uint32_t* s, uint32_t tr, uint32_t tg, uint32_t tb, uint32_t ta, int n)
	{
		int i = 0;
		V16 k = { (uint16_t)tb, (uint16_t)tg, (uint16_t)tr, 255, (uint16_t)tb, (uint16_t)tg, (uint16_t)tr, 255,
			(uint16_t)tb, (uint16_t)tg, (uint16_t)tr, 255, (uint16_t)tb, (uint16_t)tg, (uint16_t)tr, 255 };
		V16 a = (V16){} + (uint16_t)ta;
		for (; i + 4 <= n; i += 4)
		{
			V16 sw = div255(div255(wide(load4(s + i)) * k) * a);
			store4(d + i, over4(narrow(sw), load4(d + i)));
		}
		for (; i < n; i++) d[i] = over(tinted(s[i], tr, tg, tb, ta), d[i]);
	}

	static inline uint32_t premul(const rnds::Color& c)
	{
		float a = std::min(1.0f, std::max(0.0f, c.a));
		auto ch = [a](float v) { return (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, v)) * a * 255); };
		return ((uint32_t)std::lround(a * 255) << 24) | (ch(c.r) << 16) | (ch(c.g) << 8) | ch(c.b);
	}

	// a premultiplied word times a tint (straight colour and alpha)
	static inline uint32_t tinted(uint32_t p, uint32_t tr, uint32_t tg, uint32_t tb, uint32_t ta)
	{
		uint32_t a = p >> 24, r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
		auto m = [](uint32_t x, uint32_t y) { uint32_t t = x * y + 128; return (t + (t >> 8)) >> 8; };
		r = m(m(r, tr), ta); g = m(m(g, tg), ta); b = m(m(b, tb), ta); a = m(a, ta);
		return (a << 24) | (r << 16) | (g << 8) | b;
	}

	static void findInterior(SoftTex& t);

	// a row's runs from each pixel's alpha (or coverage): the byte at a[0], a[step], ... of each row, rows stride
	// bytes apart
	static void encodeRuns(SoftTex& t, const uint8_t* a, size_t step, size_t stride)
	{
		t.rowAt.resize(t.h + 1);
		t.runs.clear();
		t.runs.reserve((size_t)t.h * 4);
		for (int y = 0; y < t.h; y++)
		{
			t.rowAt[y] = (uint32_t)t.runs.size();
			const uint8_t* r = a + (size_t)y * stride;
			int x = 0;
			while (x < t.w)
			{
				uint8_t v = r[(size_t)x * step];
				int e = x + 1;
				uint32_t k;
				if (v == 0) { k = SoftTex::CLEAR; while (e < t.w && r[(size_t)e * step] == 0) e++; }
				else if (v == 255) { k = SoftTex::SOLID; while (e < t.w && r[(size_t)e * step] == 255) e++; }
				else { k = SoftTex::MIXED; while (e < t.w && (uint8_t)(r[(size_t)e * step] - 1) < 254) e++; }
				t.runs.push_back((k << 30) | (uint32_t)(e - x));
				x = e;
			}
		}
		t.rowAt[t.h] = (uint32_t)t.runs.size();
		findInterior(t);
	}

	// a rectangle of solid pixels: the longest solid run of the middle row (or its middle part), as many rows up and
	// down as have a solid run over the same columns; the biggest of a few
	static void findInterior(SoftTex& t)
	{
		t.ix0 = t.iy0 = t.ix1 = t.iy1 = 0;
		if (t.w <= 0 || t.h <= 0 || t.rowAt.size() != (size_t)t.h + 1) return;
		auto solidOver = [&t](int y, int l, int r)
		{
			int x = 0;
			for (uint32_t i = t.rowAt[y]; i < t.rowAt[y + 1]; i++)
			{
				int len = (int)(t.runs[i] & 0x3fffffffu);
				if (x + len > l) return (int)(t.runs[i] >> 30) == SoftTex::SOLID && x <= l && x + len >= r;
				x += len;
			}
			return false;
		};
		int m = t.h / 2, L = 0, R = 0, x = 0;
		for (uint32_t i = t.rowAt[m]; i < t.rowAt[m + 1]; i++)
		{
			int len = (int)(t.runs[i] & 0x3fffffffu);
			if ((int)(t.runs[i] >> 30) == SoftTex::SOLID && len > R - L) { L = x; R = x + len; }
			x += len;
		}
		if (R - L < 8) return;
		int64_t best = 0;
		for (int cut : { 0, 1, 2, 3 })
		{
			int l = L + (R - L) * cut / 8, r = R - (R - L) * cut / 8;
			int y0 = m, y1 = m + 1;
			while (y0 > 0 && solidOver(y0 - 1, l, r)) y0--;
			while (y1 < t.h && solidOver(y1, l, r)) y1++;
			if ((int64_t)(r - l) * (y1 - y0) > best) { best = (int64_t)(r - l) * (y1 - y0); t.ix0 = l; t.ix1 = r; t.iy0 = y0; t.iy1 = y1; }
		}
	}

	// the alpha byte of the premultiplied words' rows (the word's top byte: the fourth in memory)
	static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "the alpha byte is read from the words' memory");
	static void encodeRuns(SoftTex& t) { encodeRuns(t, (const uint8_t*)t.px.data() + 3, 4, (size_t)t.w * 4); }

	TexMem texMem;

	// the textures keeping blended rows or scaled samples (SoftTex::keeps), for letGoOffScreen. A texture can be let go
	// of on any thread (a picture worker's): its own lock
	static std::mutex keptLock;
	static std::unordered_set<SoftTex*> kept;

	SoftTex::~SoftTex()
	{
		if (keeps) { std::lock_guard<std::mutex> l(keptLock); kept.erase(this); }
		texMem.count--;
		(sample ? texMem.samples : texMem.pixels) -= counted;
		for (auto& r : vRows) texMem.rows -= (int64_t)r.lanes.capacity() * 8;
	}

	void SoftTex::dropKept()
	{
		for (auto& r : vRows) { texMem.rows -= (int64_t)r.lanes.capacity() * 8; r = Rows(); }
		scaled.clear();
		scaled.shrink_to_fit();
	}

	void SoftBackend::keep(SoftTex* t)
	{
		if (t->keeps) return;
		std::lock_guard<std::mutex> l(keptLock);
		t->keeps = true;
		kept.insert(t);
	}

	void SoftBackend::letGoOffScreen()
	{
		// kept while they fit in eight screens' worth (25 MB at the RG DS Plus' 1024x768, 10 MB at 640x480: a shelf
		// scrolled back over the covers it just passed draws them as fast as before); over that, those of the textures off
		// the screens longest go. (a screen's list is seen every time it ends, unchanged or not: 2 frameNo a frame of both
		// screens; one not seen in four frames is off them)
		const int64_t budget = (int64_t)8 * DW * DH * 4;
		if (texMem.rows.load() + texMem.samples.load() <= budget) return;
		const uint64_t KEEP = 8;
		std::lock_guard<std::mutex> l(keptLock);
		std::vector<SoftTex*> off;
		for (SoftTex* t : kept) if (t->seen + KEEP < frameNo) off.push_back(t);
		std::sort(off.begin(), off.end(), [](const SoftTex* a, const SoftTex* b) { return a->seen < b->seen; });
		for (SoftTex* t : off)
		{
			if (texMem.rows.load() + texMem.samples.load() <= budget) break;
			t->dropKept();
			t->keeps = false;
			kept.erase(t);
		}
	}

	void SoftBackend::letGoKept()
	{
		std::lock_guard<std::mutex> l(keptLock);
		for (SoftTex* t : kept) { t->dropKept(); t->keeps = false; }
		kept.clear();
	}

	SoftBackend::SoftBackend(int w, int h) : W(w), H(h), DW(w), DH(h)
	{
		for (int s = 0; s < 2; s++)
		{
			SW[s] = w; SH[s] = h;
			scr[s].assign((size_t)W * H, 0xff000000u);
			dmg[s] = { 0, 0, W, H };
		}
	}

	void SoftBackend::setScreens(int w0, int h0, int w1, int h1)
	{
		const int ws[2] = { w0, w1 }, hs[2] = { h0, h1 };
		for (int s = 0; s < 2; s++)
		{
			SW[s] = ws[s] > 0 ? ws[s] : DW; SH[s] = hs[s] > 0 ? hs[s] : DH;
			ident[s] = SW[s] == DW && SH[s] == DH;
			sk[s] = std::min((float)SW[s] / DW, (float)SH[s] / DH);
			sx[s] = std::round((SW[s] - DW * sk[s]) / 2); sy[s] = std::round((SH[s] - DH * sk[s]) / 2);
			if (ident[s]) { sk[s] = 1; sx[s] = sy[s] = 0; }
			scr[s].assign((size_t)SW[s] * SH[s], 0xff000000u);
			cbuf[s].clear(); cdirty[s] = false;
			drawn[s].clear();	// (laid out for the old stage: not to be drawn again)
		}
		W = SW[cur]; H = SH[cur];
		invalidate();
	}

	size_t SoftBackend::bufferBytes() const
	{
		size_t n = (dirty.capacity() + tiles.capacity() * sizeof(Clip));
		for (int s = 0; s < 2; s++)
			n += (scr[s].capacity() + cbuf[s].capacity() + base[s].px.capacity()) * 4 + (last[s].capacity() + base[s].items.capacity()) * sizeof(Item) +
				rec[s].capacity() * sizeof(Cmd);
		return n + items.capacity() * sizeof(Item);
	}

	bool SoftBackend::stageArea(float& x, float& y, float& w, float& h) const
	{
		if (ident[cur]) return false;
		x = -sx[cur] / sk[cur]; y = -sy[cur] / sk[cur]; w = SW[cur] / sk[cur]; h = SH[cur] / sk[cur];
		return true;
	}

	bool SoftBackend::screenToCanvas(int s, float px, float py, float& x, float& y) const
	{
		x = (px - sx[s]) / sk[s]; y = (py - sy[s]) / sk[s];
		return x >= 0 && y >= 0 && x < DW && y < DH;
	}

	// what the boot animation drew in a staged screen's canvas buffer, fitted onto the screen (nearest neighbour)
	void SoftBackend::flushCanvas(int s) const
	{
		if (!cdirty[s]) return;
		cdirty[s] = false;
		std::fill(scr[s].begin(), scr[s].end(), 0xff000000u);
		int x0 = (int)sx[s], y0 = (int)sy[s], w = (int)std::lround(DW * sk[s]), h = (int)std::lround(DH * sk[s]);
		for (int y = 0; y < h && y0 + y < SH[s]; y++)
		{
			const uint32_t* src = &cbuf[s][(size_t)std::min(DH - 1, (int)((y + 0.5f) / sk[s])) * DW];
			uint32_t* d = &scr[s][(size_t)(y0 + y) * SW[s] + x0];
			for (int x = 0; x < w && x0 + x < SW[s]; x++) d[x] = src[std::min(DW - 1, (int)((x + 0.5f) / sk[s]))];
		}
		dmg[s] = { 0, 0, SW[s], SH[s] };
	}

	rnds::TexPtr SoftBackend::upload(const rnds::Bitmap& b, bool smooth)
	{
		auto t = std::make_shared<SoftTex>();
		t->w = b.w; t->h = b.h; t->alpha = b.alpha; t->smooth = smooth;
		if (b.empty()) return t;
		size_t n = (size_t)b.w * b.h;
		if (b.alpha)
		{
			t->a8.assign(b.px.begin(), b.px.begin() + n);
			encodeRuns(*t, t->a8.data(), 1, (size_t)b.w);
			t->account();
			return t;
		}
		t->px.resize(n);
		// (a big one, a full-screen shade or backdrop, in parts on the cores: E18. A call while the cores are busy
		// with another runs on this thread alone, as before)
		const int parts = n >= (1u << 19) ? 8 : 1;
		std::atomic<bool> opaque{ true };
		Pool::get().run(parts, [&](int pi)
		{
			const size_t i0 = n * pi / parts, i1 = n * (pi + 1) / parts;
			const uint8_t* s = b.px.data() + i0 * 4;
			bool op = true;
			for (size_t i = i0; i < i1; i++, s += 4)
			{
				uint32_t a = s[3];
				if (a == 255) { t->px[i] = 0xff000000u | ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2]; continue; }
				op = false;
				auto m = [a](uint32_t v) { uint32_t x = v * a + 128; return (x + (x >> 8)) >> 8; };
				t->px[i] = (a << 24) | (m(s[0]) << 16) | (m(s[1]) << 8) | m(s[2]);
			}
			if (!op) opaque = false;
		});
		t->opaque = opaque;
		if (opaque)
		{
			// (all solid, a full-screen backdrop's gradient: one solid run a row, without reading the pixels again)
			t->rowAt.resize(t->h + 1);
			t->runs.assign(t->h, ((uint32_t)SoftTex::SOLID << 30) | (uint32_t)t->w);
			for (int y = 0; y <= t->h; y++) t->rowAt[y] = (uint32_t)y;
			findInterior(*t);
			return t;
		}
		encodeRuns(*t);
		t->account();
		return t;
	}

	// already this backend's words and all opaque: each row one solid run
	rnds::TexPtr SoftBackend::uploadXRGB(std::vector<uint32_t>&& px, int w, int h)
	{
		auto t = std::make_shared<SoftTex>();
		if (w <= 0 || h <= 0 || px.size() < (size_t)w * h) return t;
		t->w = w; t->h = h; t->alpha = false; t->smooth = false; t->opaque = true; t->stream = true;
		t->px = std::move(px);
		t->px.resize((size_t)w * h);
		t->runs.assign((size_t)h, ((uint32_t)SoftTex::SOLID << 30) | (uint32_t)w);
		t->rowAt.resize((size_t)h + 1);
		for (int y = 0; y <= h; y++) t->rowAt[y] = (uint32_t)y;
		findInterior(*t);	// (from the runs alone: a row each)
		t->account();
		return t;
	}

	void SoftBackend::beginScreen(int screen)
	{
		cur = screen;
		W = SW[cur]; H = SH[cur];
		rec[cur].clear();
	}

	// pixels whose centres fall in [v, v + len): GL's rasterization rule
	// clamped to +-2^24 px, NaN to the far left (off every screen): a layout theme can put a picture at 1e30, and a cast
	// out of int's range is undefined
	static inline int edge(float v) { float c = std::ceil(v - 0.5f); return c >= 16777216.0f ? 16777216 : c > -16777216.0f ? (int)c : -16777216; }

	static inline bool overlaps(int ax0, int ay0, int ax1, int ay1, int bx0, int by0, int bx1, int by1)
	{
		return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
	}

	// the pixels a draw or fill can touch in its clip (empty: none)
	SoftBackend::Clip SoftBackend::bounds(const Cmd& c, const Clip& cl) const
	{
		Clip none = { 0, 0, 0, 0 };
		if (c.w <= 0 || c.h <= 0 || c.c[3] <= 0) return none;
		int bx0 = edge(c.x), by0 = edge(c.y), bx1 = edge(c.x + c.w), by1 = edge(c.y + c.h);
		if (c.op == Cmd::DRAW)
		{
			auto t = (const SoftTex*)c.tex.get();
			if (!t || t->w <= 0 || t->h <= 0) return none;
			if (std::fabs(c.w - t->w) < 0.01f && std::fabs(c.h - t->h) < 0.01f) { bx1 = bx0 + t->w; by1 = by0 + t->h; }
		}
		Clip r = { std::max(cl.x0, bx0), std::max(cl.y0, by0), std::min(cl.x1, bx1), std::min(cl.y1, by1) };
		return r.x0 < r.x1 && r.y0 < r.y1 ? r : none;
	}

	// the recorded list as draws with their boxes: clips resolved, what can't touch a pixel left out
	void SoftBackend::resolve()
	{
		items.clear();
		clips.clear();
		clips.push_back({ 0, 0, W, H });
		for (auto& c : rec[cur])
		{
			switch (c.op)
			{
			case Cmd::PUSH:
			{
				const Clip& p = clips.back();
				Clip n = { std::max(p.x0, edge(c.x)), std::max(p.y0, edge(c.y)), std::min(p.x1, edge(c.x + c.w)), std::min(p.y1, edge(c.y + c.h)) };
				if (n.x1 < n.x0) n.x1 = n.x0;
				if (n.y1 < n.y0) n.y1 = n.y0;
				clips.push_back(n);
				break;
			}
			case Cmd::POP: if (clips.size() > 1) clips.pop_back(); break;
			default:
			{
				Clip b = bounds(c, clips.back());
				if (b.x0 < b.x1)
				{
					if (c.op == Cmd::DRAW && c.tex) static_cast<SoftTex*>(c.tex.get())->seen = frameNo;
					items.push_back({ std::move(c), b, { 0, 0, 0, 0 } });
					items.back().opq = opaqueBox(items.back());
				}
			}
			}
		}
	}

	// a rectangle to draw again: the tiles it touches
	void SoftBackend::addDirty(const Clip& r)
	{
		for (int ty = r.y0 / TH; ty <= (r.y1 - 1) / TH; ty++)
			memset(&dirty[(size_t)ty * tilesX + r.x0 / TW], 1, (r.x1 - 1) / TW - r.x0 / TW + 1);
	}

	// the pixels a draw or fill covers with solid colour: a fill or a draw whose tint is solid, over its texture's
	// solid rectangle (at its own size) or all of an opaque texture (scaled: every sample is a blend of solid texels)
	SoftBackend::Clip SoftBackend::opaqueBox(const Item& it) const
	{
		Clip none = { 0, 0, 0, 0 };
		const Cmd& c = it.c;
		if (std::lround(std::min(1.0f, std::max(0.0f, c.c[3])) * 255) != 255) return none;
		if (c.op == Cmd::FILL) return it.box;
		auto t = (const SoftTex*)c.tex.get();
		bool exact = std::fabs(c.w - t->w) < 0.01f && std::fabs(c.h - t->h) < 0.01f;
		if (!exact) return t->opaque ? it.box : none;
		int bx0 = edge(c.x), by0 = edge(c.y);
		Clip r = { std::max(it.box.x0, bx0 + t->ix0), std::max(it.box.y0, by0 + t->iy0), std::min(it.box.x1, bx0 + t->ix1), std::min(it.box.y1, by0 + t->iy1) };
		return r.x0 < r.x1 && r.y0 < r.y1 ? r : none;
	}

	// a tile from black (as ES's renderer clears before each frame: the screen's corners aren't covered by the engine),
	// every draw that touches it clipped to it, from the last draw that covers all of it with solid colour (what is
	// under that can't show). Drawn tile by tile, a tile's pixels stay in the cache from draw to draw; each pixel sees
	// the same draws in the same order as drawn in one go, the same result

	// the first n draws over a tile of the pixels px (rows of W), from black, or from the background kept if those
	// draws start with its draws (from = their count)
	void SoftBackend::composeTile(const Clip& t, uint32_t* px, const std::vector<Item>& list, size_t n, size_t fromBase, uint32_t clear, bool layerTop)
	{
		size_t from = n;
		while (from > 0)
		{
			const Clip& o = list[from - 1].opq;
			if (o.x0 <= t.x0 && o.y0 <= t.y0 && o.x1 >= t.x1 && o.y1 >= t.y1) break;
			from--;
		}
		// a video's frame over all of the tile with its layer straight over it, both at their own size and untinted: in
		// one pass (what drawing the one and then the other gives, word for word)
		if (layerTop && n >= 2 && from == n - 1)
		{
			const Cmd& v = list[n - 2].c;
			const Cmd& l = list[n - 1].c;
			auto vt = (const SoftTex*)v.tex.get();
			auto q = [](float c) { return std::lround(std::min(1.0f, std::max(0.0f, c)) * 255) == 255; };
			if (v.op == Cmd::DRAW && vt && !vt->alpha && vt->opaque && std::fabs(v.w - vt->w) < 0.01f && std::fabs(v.h - vt->h) < 0.01f &&
				q(v.c[0]) && q(v.c[1]) && q(v.c[2]) && q(v.c[3]))
			{
				layerOver((const SoftTex*)l.tex.get(), edge(l.x), edge(l.y), vt, edge(v.x), edge(v.y), t);
				return;
			}
		}
		if (from > 0) from--;
		else if (!fromBase)
			for (int y = t.y0; y < t.y1; y++) std::fill(px + (size_t)y * W + t.x0, px + (size_t)y * W + t.x1, clear);
		if (fromBase && from < fromBase)
		{
			const uint32_t* b = base[cur].px.data();
			for (int y = t.y0; y < t.y1; y++) memcpy(px + (size_t)y * W + t.x0, b + (size_t)y * W + t.x0, (size_t)(t.x1 - t.x0) * 4);
			from = fromBase;
		}
		for (size_t i = from; i < n; i++)
		{
			const Item& it = list[i];
			const Clip& b = it.box;
			if (!overlaps(b.x0, b.y0, b.x1, b.y1, t.x0, t.y0, t.x1, t.y1)) continue;
			Clip cl = { std::max(b.x0, t.x0), std::max(b.y0, t.y0), std::min(b.x1, t.x1), std::min(b.y1, t.y1) };
			const Cmd& c = it.c;
			rnds::Color col(c.c[0], c.c[1], c.c[2], c.c[3]);
			if (c.op == Cmd::DRAW) doDraw((SoftTex*)c.tex.get(), c.x, c.y, c.w, c.h, col, cl);
			else doFill(c.x, c.y, c.w, c.h, col, cl);
		}
	}

	// the background: the screen's first draws when they have stayed the same for a while and cover the screen more
	// than about twice (a tile drawn again then starts from a copy of them). Kept while the list starts with them;
	// made again at most every half second
	void SoftBackend::updateBase(const std::vector<Item>& old)
	{
		Base& b = base[cur];
		if (b.n && (b.n > items.size() || !std::equal(b.items.begin(), b.items.end(), items.begin()))) { b.n = 0; b.items.clear(); }
		size_t p = 0;
		while (p < items.size() && p < old.size() && items[p] == old[p]) p++;
		b.hist[b.histAt++ % 8] = p;
		size_t stable = p;
		for (size_t h : b.hist) stable = std::min(stable, h);
		if (stable <= b.n || frameNo < b.built + 60) return;
		auto area = [this](size_t n) { uint64_t a = 0; for (size_t i = 0; i < n; i++) a += (uint64_t)(items[i].box.x1 - items[i].box.x0) * (items[i].box.y1 - items[i].box.y0); return a; };
		uint64_t screen = (uint64_t)W * H, now = area(stable);
		if (now < screen * 2 || now < area(b.n) + screen / 2) return;
		b.px.resize((size_t)W * H);
		b.n = 0;
		tgt = b.px.data();
		int tx = (W + TW - 1) / TW, ty = (H + TH - 1) / TH;
		Pool::get().run(tx * ty, [&](int i) { int x = i % tx * TW, y = i / tx * TH; composeTile({ x, y, std::min(W, x + TW), std::min(H, y + TH) }, b.px.data(), items, stable, 0); });
		b.items.assign(items.begin(), items.begin() + stable);
		b.n = stable;
		b.built = frameNo;
	}

	void SoftBackend::endScreen()
	{
		auto t0 = std::chrono::steady_clock::now();
		struct Timed { std::chrono::steady_clock::time_point t0; double& ms; ~Timed() { ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); } } timed{ t0, composeMs };
		frameNo++;
		if (dim[cur] < 1) rec[cur].push_back({ Cmd::FILL, nullptr, 0, 0, (float)W, (float)H, { 0, 0, 0, 1 - std::max(0.0f, dim[cur]) } });
		drawn[cur] = rec[cur];
		if (overlay) overlay(cur);
		resolve();
		letGoOffScreen();
		std::vector<Item>& old = last[cur];
		if (!replaying)
		{
			bool same = !full[cur] && items.size() == old.size();
			for (size_t i = 0; same && i < items.size(); i++)
			{
				const Item& a = items[i];
				const Item& b = old[i];
				if (a == b) continue;
				auto ta = (const SoftTex*)a.c.tex.get(), tb = (const SoftTex*)b.c.tex.get();
				Item c = b;
				c.c.tex = a.c.tex;
				same = a.c.op == Cmd::DRAW && ta && tb && ta->stream && tb->stream && a == c;
			}
			settled[cur] = same;
		}
		if (!full[cur]) updateBase(old);
		else
		{
			// (a frame drawn in full: the background copy only if this list still starts with its draws, as
			// updateBase checks for the others - it was used unchecked, and another view's background stood in)
			Base& b = base[cur];
			if (b.n && (b.n > items.size() || !std::equal(b.items.begin(), b.items.end(), items.begin()))) dropBase(cur);
		}
		tilesX = (W + TW - 1) / TW; tilesY = (H + TH - 1) / TH;
		dirty.assign((size_t)tilesX * tilesY, 0);
		bool any = false;
		if (full[cur])
		{
			addDirty({ 0, 0, W, H });
			full[cur] = false;
		}
		else
		{
			// match the new list against the old one in order (a draw found a little further on means the ones
			// skipped over went away); what isn't matched is drawn again where it was and where it is
			const size_t window = 256;
			size_t p = 0;
			for (auto& it : items)
			{
				size_t e = std::min(old.size(), p + window), j = p;
				while (j < e && !(old[j] == it)) j++;
				if (j < e)
				{
					for (; p < j; p++) addDirty(old[p].box);
					p = j + 1;
				}
				else addDirty(it.box);
			}
			for (; p < old.size(); p++) addDirty(old[p].box);
			for (uint8_t d : dirty) any |= d;
			if (!any) { skipped++; std::swap(items, old); return; }
		}
		// the tiles shared out among the cores (each tile's pixels are its own; a scaled draw's samples, kept on its
		// texture, are made by one thread at a time)
		tiles.clear();
		for (int ty = 0; ty < tilesY; ty++)
			for (int tx = 0; tx < tilesX; tx++)
				if (dirty[(size_t)ty * tilesX + tx])
				{
					Clip t = { tx * TW, ty * TH, std::min(W, (tx + 1) * TW), std::min(H, (ty + 1) * TH) };
					touch(t);
					redrawn += (uint64_t)(t.x1 - t.x0) * (t.y1 - t.y0);
					tiles.push_back(t);
				}
		size_t fromBase = base[cur].n;
		const bool lay = overVideo(old, fromBase);
		const std::vector<Item>& list = lay ? comp : items;
		tgt = scr[cur].data();
		Pool::get().run((int)tiles.size(), [&](int i) { composeTile(tiles[i], scr[cur].data(), list, list.size(), fromBase, 0xff000000u, lay); });
		std::swap(items, old);
	}

	// whether this frame is a video's next frame under draws that stayed the same (the list ends with the same draws as
	// the last one, and the last draw that changed is a video's frame), and the layer of those draws is there to stand
	// in for them (made here the second frame in a row it could): then comp is the list to compose
	bool SoftBackend::overVideo(const std::vector<Item>& old, size_t fromBase)
	{
		Layer& L = layer[cur];
		const size_t n = items.size(), m = old.size();
		size_t q = 0;
		while (q < n && q < m && items[n - 1 - q] == old[m - 1 - q]) q++;
		const size_t k = n - 1 - q;	// (q < n: the draw that changed last)
		const bool video = q > 0 && q < n && items[k].c.op == Cmd::DRAW && ((const SoftTex*)items[k].c.tex.get())->stream &&
			fromBase <= k + 1;	// (the background copy can't hold the frame: it changes each time)
		if (!video) { L.streak = 0; if (L.tex) dropLayer(cur); return false; }
		if (!L.tex || L.items.size() != q || !std::equal(L.items.begin(), L.items.end(), items.begin() + (k + 1)))
		{
			if (L.tex) dropLayer(cur);
			if (++L.streak < 2) return false;
			buildLayer(k + 1);
		}
		layerFrames++;
		comp.assign(items.begin(), items.begin() + (k + 1));
		comp.push_back(L.item);
		return true;
	}

	// the draws from `from` on, composed over nothing (premultiplied, transparent where none draws) in the box they can
	// touch: the layer's picture, and the draw of it that stands in for them
	void SoftBackend::buildLayer(size_t from)
	{
		Layer& L = layer[cur];
		layerBuilds++;
		L.items.assign(items.begin() + from, items.end());
		Clip u = L.items[0].box;
		for (const Item& it : L.items)
		{
			u.x0 = std::min(u.x0, it.box.x0); u.y0 = std::min(u.y0, it.box.y0);
			u.x1 = std::max(u.x1, it.box.x1); u.y1 = std::max(u.y1, it.box.y1);
		}
		std::vector<uint32_t> px((size_t)W * H);
		tgt = px.data();
		const int tx0 = u.x0 / TW, ty0 = u.y0 / TH, tx = (u.x1 - 1) / TW - tx0 + 1, ty = (u.y1 - 1) / TH - ty0 + 1;
		Pool::get().run(tx * ty, [&](int i)
		{
			int x = (tx0 + i % tx) * TW, y = (ty0 + i / tx) * TH;
			Clip t = { std::max(u.x0, x), std::max(u.y0, y), std::min(u.x1, x + TW), std::min(u.y1, y + TH) };
			composeTile(t, px.data(), L.items, L.items.size(), 0, 0);
		});
		auto lt = std::make_shared<SoftTex>();
		lt->w = u.x1 - u.x0; lt->h = u.y1 - u.y0;
		lt->px.resize((size_t)lt->w * lt->h);
		bool opaque = true;
		for (int y = 0; y < lt->h; y++)
		{
			const uint32_t* r = &px[(size_t)(u.y0 + y) * W + u.x0];
			std::copy(r, r + lt->w, &lt->px[(size_t)y * lt->w]);
			for (int x = 0; x < lt->w && opaque; x++) opaque = (r[x] >> 24) == 255;
		}
		lt->opaque = opaque;
		encodeRuns(*lt);
		L.tex = lt;
		L.item.c = { Cmd::DRAW, lt, (float)u.x0, (float)u.y0, (float)lt->w, (float)lt->h, { 1, 1, 1, 1 } };
		L.item.box = u;
		L.item.opq = opaqueBox(L.item);
	}

	bool SoftBackend::replay(int screen, const rnds::TexPtr& from, const rnds::TexPtr& to)
	{
		if (screen < 0 || screen > 1 || !from || !to) return false;
		std::vector<Cmd>& d = drawn[screen];
		size_t n = 0;
		for (const Cmd& c : d) n += c.op == Cmd::DRAW && c.tex == from;
		if (n == 0 || !settled[screen]) return false;
		beginScreen(screen);
		rec[cur] = d;
		for (Cmd& c : rec[cur]) if (c.op == Cmd::DRAW && c.tex == from) c.tex = to;
		replaying = true;
		endScreen();
		replaying = false;
		return true;
	}

	// a staged screen (setScreens): the canvas's coordinates onto the screen's. A solid fill over the whole canvas is a
	// background: it fills the whole screen
	void SoftBackend::draw(const rnds::TexPtr& t, float x, float y, float w, float h, const rnds::Color& tint)
	{
		if (!ident[cur]) { const float k = sk[cur]; x = sx[cur] + x * k; y = sy[cur] + y * k; w *= k; h *= k; }
		rec[cur].push_back({ Cmd::DRAW, t, x, y, w, h, { tint.r, tint.g, tint.b, tint.a } });
	}

	void SoftBackend::fill(float x, float y, float w, float h, const rnds::Color& c)
	{
		if (!ident[cur])
		{
			if (x <= 0 && y <= 0 && x + w >= DW && y + h >= DH) { x = 0; y = 0; w = (float)SW[cur]; h = (float)SH[cur]; }
			else { const float k = sk[cur]; x = sx[cur] + x * k; y = sy[cur] + y * k; w *= k; h *= k; }
		}
		rec[cur].push_back({ Cmd::FILL, nullptr, x, y, w, h, { c.r, c.g, c.b, c.a } });
	}

	void SoftBackend::pushClip(float x, float y, float w, float h)
	{
		if (!ident[cur])
		{
			// (a clip over the whole canvas: the whole screen, so a background drawn in it fills the screen too)
			if (x <= 0 && y <= 0 && x + w >= DW && y + h >= DH) { x = 0; y = 0; w = (float)SW[cur]; h = (float)SH[cur]; }
			else { const float k = sk[cur]; x = sx[cur] + x * k; y = sy[cur] + y * k; w *= k; h *= k; }
		}
		rec[cur].push_back({ Cmd::PUSH, nullptr, x, y, w, h, { 0, 0, 0, 0 } });
	}

	void SoftBackend::popClip()
	{
		rec[cur].push_back({ Cmd::POP, nullptr, 0, 0, 0, 0, { 0, 0, 0, 0 } });
	}

	void SoftBackend::doFill(float x, float y, float w, float h, const rnds::Color& c, const Clip& cl)
	{
		int x0 = std::max(cl.x0, edge(x)), y0 = std::max(cl.y0, edge(y));
		int x1 = std::min(cl.x1, edge(x + w)), y1 = std::min(cl.y1, edge(y + h));
		if (x0 >= x1 || y0 >= y1) return;
		uint32_t p = premul(c);
		for (int yy = y0; yy < y1; yy++)
		{
			uint32_t* d = &tgt[(size_t)yy * W];
			if ((p >> 24) == 255)
				std::fill(d + x0, d + x1, p);
			else
			{
				// the same colour over each pixel: the source's share is a constant
				uint32_t k = 255 - (p >> 24);
				for (int xx = x0; xx < x1; xx++) d[xx] = p + mul255(d[xx], k);
			}
		}
	}

	// a premultiplied word's channels spread into 32-bit lanes: red and blue, alpha and green
	static inline uint64_t lanesRB(uint32_t p) { return (uint64_t)(p & 0xffu) | ((uint64_t)(p & 0xff0000u) << 16); }
	static inline uint64_t lanesAG(uint32_t p) { return (uint64_t)((p >> 8) & 0xffu) | ((uint64_t)((p >> 8) & 0xff0000u) << 16); }

	// coverage between four texels, fx and fy in 1/256
	static inline uint32_t bilinearA8(const uint8_t* r0, const uint8_t* r1, int a, int b, uint32_t fx, uint32_t fy)
	{
		uint32_t top = r0[a] * (256 - fx) + r0[b] * fx, bot = r1[a] * (256 - fx) + r1[b] * fx;
		return (top * (256 - fy) + bot * fy) >> 16;
	}

	// a premultiplied word between four texels: the four weights sum to 65536, so each channel's weighted sum fits
	// a 32-bit lane and two channels go through each multiply
	static inline uint32_t bilinear(const uint32_t* r0, const uint32_t* r1, int a, int b, uint32_t fx, uint32_t fy)
	{
		uint64_t wa = (256 - fx) * (256 - fy), wb = fx * (256 - fy), wc = (256 - fx) * fy, wd = fx * fy;
		uint32_t pa = r0[a], pb = r0[b], pc = r1[a], pd = r1[b];
		const uint64_t half = 0x0000800000008000ull, lane = 0x000000ff000000ffull;
		uint64_t rb = ((lanesRB(pa) * wa + lanesRB(pb) * wb + lanesRB(pc) * wc + lanesRB(pd) * wd + half) >> 16) & lane;
		uint64_t ag = ((lanesAG(pa) * wa + lanesAG(pb) * wb + lanesAG(pc) * wc + lanesAG(pd) * wd + half) >> 16) & lane;
		return (uint32_t)rb | (uint32_t)(rb >> 16) | ((uint32_t)ag << 8) | ((uint32_t)(ag >> 16) << 8);
	}

	// a smooth RGBA texture's columns blended down to each row of a draw's box [by0, by1) (see SoftTex::vLanes)
	const uint64_t* SoftBackend::vertical(SoftTex* t, float y, float h, int64_t stepY, int by0, int by1)
	{
		double phY = (by0 + 0.5) - y;
		int rows = by1 - by0;
		auto same = [&](const SoftTex::Rows& r) { return r.phY == phY && r.h == h && r.rows == rows; };
		if (same(t->vRows[0])) return t->vRows[0].lanes.data();
		std::swap(t->vRows[0], t->vRows[1]);	// most recent first
		if (same(t->vRows[0])) return t->vRows[0].lanes.data();
		SoftTex::Rows& r = t->vRows[0];
		keep(t);
		r.phY = phY; r.h = h; r.rows = rows;
		const int64_t had = (int64_t)r.lanes.capacity() * 8;
		r.lanes.resize((size_t)rows * t->w * 2);
		texMem.rows += (int64_t)r.lanes.capacity() * 8 - had;
		for (int j = 0; j < rows; j++)
		{
			int64_t sv = (int64_t)(((by0 + j + 0.5) - y) * stepY) - 32768;
			int syA = (int)(sv >> 16); uint64_t fy = (uint64_t)((sv >> 8) & 255);
			if (sv < 0) { syA = 0; fy = 0; }
			int syB = std::min(syA + 1, t->h - 1);
			syA = std::min(syA, t->h - 1);
			const uint32_t* r0 = &t->px[(size_t)syA * t->w];
			const uint32_t* r1 = &t->px[(size_t)syB * t->w];
			uint64_t* o = &r.lanes[(size_t)j * t->w * 2];
			for (int i = 0; i < t->w; i++)
			{
				o[2 * i] = lanesRB(r0[i]) * (256 - fy) + lanesRB(r1[i]) * fy;
				o[2 * i + 1] = lanesAG(r0[i]) * (256 - fy) + lanesAG(r1[i]) * fy;
			}
		}
		return r.lanes.data();
	}

	// the source columns of n pixels from x0 of a draw at x whose box starts at bx0 (16.16 steps from pixel centres,
	// counted from the box, so a pixel samples the same texels however the draw is clipped)
	void SoftBackend::columns(const SoftTex* t, float x, int64_t stepX, int bx0, int x0, int n)
	{
		int64_t su0 = (int64_t)(((bx0 + 0.5) - x) * stepX) - (t->smooth ? 32768 : 0) + (int64_t)(x0 - bx0) * stepX;
		colA.resize(n); colB.resize(n); colF.resize(n);
		for (int i = 0; i < n; i++)
		{
			int64_t su = su0 + (int64_t)i * stepX;
			if (!t->smooth) { colA[i] = std::min(std::max((int)(su >> 16), 0), t->w - 1); continue; }
			int sxA = (int)(su >> 16); uint32_t fx = (uint32_t)((su >> 8) & 255);
			if (su < 0) { sxA = 0; fx = 0; }
			colB[i] = std::min(sxA + 1, t->w - 1);
			colA[i] = std::min(sxA, t->w - 1);
			colF[i] = fx;
		}
	}

	// the texture's samples for the pixels [x0, x1) x [y0, y1) of a draw at (x, y) w x h, untinted: premultiplied words
	// (RGBA) or coverage (alpha) into rows of stride pixels. What the scaled draw below blends, pixel for pixel
	void SoftBackend::sample(const SoftTex* t, float x, float y, float w, float h, int x0, int y0, int x1, int y1, uint32_t* px, uint8_t* a8, int stride)
	{
		int64_t stepX = (int64_t)((double)t->w / w * 65536.0), stepY = (int64_t)((double)t->h / h * 65536.0);
		int n = x1 - x0;
		columns(t, x, stepX, x0, x0, n);	// [x0, x1) is the draw's whole box
		for (int yy = y0; yy < y1; yy++)
		{
			size_t o = (size_t)(yy - y0) * stride;
			int64_t sv = (int64_t)(((yy + 0.5) - y) * stepY) - (t->smooth ? 32768 : 0);
			if (!t->smooth)
			{
				int sy = std::min(std::max((int)(sv >> 16), 0), t->h - 1);
				if (t->alpha) { const uint8_t* row = &t->a8[(size_t)sy * t->w]; for (int i = 0; i < n; i++) a8[o + i] = row[colA[i]]; }
				else { const uint32_t* row = &t->px[(size_t)sy * t->w]; for (int i = 0; i < n; i++) px[o + i] = row[colA[i]]; }
				continue;
			}
			int syA = (int)(sv >> 16); uint32_t fy = (uint32_t)((sv >> 8) & 255);
			if (sv < 0) { syA = 0; fy = 0; }
			int syB = std::min(syA + 1, t->h - 1);
			syA = std::min(syA, t->h - 1);
			if (t->alpha)
			{
				const uint8_t* r0 = &t->a8[(size_t)syA * t->w];
				const uint8_t* r1 = &t->a8[(size_t)syB * t->w];
				for (int i = 0; i < n; i++) a8[o + i] = (uint8_t)bilinearA8(r0, r1, colA[i], colB[i], colF[i], fy);
			}
			else
			{
				const uint32_t* r0 = &t->px[(size_t)syA * t->w];
				const uint32_t* r1 = &t->px[(size_t)syB * t->w];
				for (int i = 0; i < n; i++) px[o + i] = bilinear(r0, r1, colA[i], colB[i], colF[i], fy);
			}
		}
	}

	// a row of premultiplied words over another row, into a third (overRow's arithmetic)
	static void overRowFrom(uint32_t* d, const uint32_t* s, const uint32_t* u, int n)
	{
		int i = 0;
		for (; i + 4 <= n; i += 4) store4(d + i, over4(load4(s + i), load4(u + i)));
		for (; i < n; i++) d[i] = s[i] + mul255(u[i], 255 - (s[i] >> 24));
	}

	// the tile t of the layer's picture l (its top-left at lx, ly) over a video's frame v (at vx, vy; all of the tile):
	// where the picture is clear the frame's words, where solid its own, else the one blended over the other - the frame
	// is read once and nothing is written twice
	void SoftBackend::layerOver(const SoftTex* l, int lx, int ly, const SoftTex* v, int vx, int vy, const Clip& t)
	{
		const int a0 = std::max(t.x0, lx), e0 = std::min(t.x1, lx + l->w);
		const uint32_t* runs = l->runs.data();
		for (int yy = t.y0; yy < t.y1; yy++)
		{
			uint32_t* d = &tgt[(size_t)yy * W];
			// (the frame's column i at vr[i]: screen x is vr[x - vx])
			const uint32_t* vr = &v->px[(size_t)(yy - vy) * v->w];
			auto frame = [&](int a, int e) { if (a < e) memcpy(d + a, vr + (a - vx), (size_t)(e - a) * 4); };
			const int sy = yy - ly;
			if (sy < 0 || sy >= l->h || a0 >= e0) { frame(t.x0, t.x1); continue; }
			frame(t.x0, a0);
			const uint32_t* lr = &l->px[(size_t)sy * l->w];
			const int cx0 = a0 - lx, cx1 = e0 - lx;
			int x = 0;
			uint32_t r = l->rowAt[sy], rEnd = l->rowAt[sy + 1];
			for (; r < rEnd; r++)
			{
				int len = (int)(runs[r] & 0x3fffffffu);
				if (x + len > cx0) break;
				x += len;
			}
			for (; r < rEnd && x < cx1; r++)
			{
				int len = (int)(runs[r] & 0x3fffffffu), kind = (int)(runs[r] >> 30);
				int a = std::max(x, cx0), e = std::min(x + len, cx1);
				x += len;
				if (kind == SoftTex::CLEAR) frame(lx + a, lx + e);
				else if (kind == SoftTex::SOLID) memcpy(d + (lx + a), lr + a, (size_t)(e - a) * 4);
				else overRowFrom(d + (lx + a), lr + a, vr + (lx + a - vx), e - a);
			}
			frame(e0, t.x1);
		}
	}

	// a texture at its own size with its top-left at (bx0, by0), over the pixels [x0, x1) x [y0, y1): its rows' runs
	void SoftBackend::blitRuns(const SoftTex* t, int bx0, int by0, int x0, int y0, int x1, int y1, uint32_t tr, uint32_t tg, uint32_t tb, uint32_t ta, uint32_t tintWord)
	{
		bool plain = tr == 255 && tg == 255 && tb == 255 && ta == 255;
		// the visible columns [cx0, cx1) of the texture
		int cx0 = x0 - bx0, cx1 = x1 - bx0;
		bool solidTint = (tintWord >> 24) == 255;
		const uint32_t* runs = t->runs.data();
		for (int yy = y0; yy < y1; yy++)
		{
			// d[bx0 + i]: the texture's column i (bx0 can be left of the screen: row + bx0 alone points before the
			// buffer, which is undefined even when only visible columns are written)
			uint32_t* d = &tgt[(size_t)yy * W];
			int sy = yy - by0;
			int x = 0;
			uint32_t r = t->rowAt[sy], rEnd = t->rowAt[sy + 1];
			// runs wholly left of the visible columns
			for (; r < rEnd; r++)
			{
				int len = (int)(runs[r] & 0x3fffffffu);
				if (x + len > cx0) break;
				x += len;
			}
			for (; r < rEnd && x < cx1; r++)
			{
				int len = (int)(runs[r] & 0x3fffffffu), kind = (int)(runs[r] >> 30);
				int a = std::max(x, cx0), e = std::min(x + len, cx1);
				x += len;
				if (kind == SoftTex::CLEAR) continue;
				if (t->alpha)
				{
					const uint8_t* s = &t->a8[(size_t)sy * t->w];
					if (kind == SoftTex::SOLID && solidTint) std::fill(d + (bx0 + a), d + (bx0 + e), tintWord);
					else coverRow(d + (bx0 + a), s + a, tintWord, e - a);
				}
				else
				{
					const uint32_t* s = &t->px[(size_t)sy * t->w];
					if (plain && kind == SoftTex::SOLID) memcpy(d + (bx0 + a), s + a, (size_t)(e - a) * 4);
					else if (plain) overRow(d + (bx0 + a), s + a, e - a);	// a mixed run: always a blend
					else tintRow(d + (bx0 + a), s + a, tr, tg, tb, ta, e - a);
				}
			}
		}
	}

	void SoftBackend::doDraw(SoftTex* t, float x, float y, float w, float h, const rnds::Color& tint, const Clip& cl)
	{
		int bx0 = edge(x), by0 = edge(y), bx1 = edge(x + w), by1 = edge(y + h);
		bool exact = std::fabs(w - t->w) < 0.01f && std::fabs(h - t->h) < 0.01f;
		if (exact) { bx1 = bx0 + t->w; by1 = by0 + t->h; }
		int x0 = std::max(cl.x0, bx0), y0 = std::max(cl.y0, by0);
		int x1 = std::min(cl.x1, bx1), y1 = std::min(cl.y1, by1);
		if (x0 >= x1 || y0 >= y1) return;

		auto q = [](float v) { return (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, v)) * 255); };
		uint32_t tr = q(tint.r), tg = q(tint.g), tb = q(tint.b), ta = q(tint.a);
		uint32_t tintWord = premul(tint);	// what an alpha texture's coverage scales
		if (exact) { blitRuns(t, bx0, by0, x0, y0, x1, y1, tr, tg, tb, ta, tintWord); return; }
		// (E18) a strip, one pixel high drawn as tall as the box at its own width (or one wide, as wide at its own
		// height): a straight gradient's shade (layout.cpp). Each row is the strip as it is, or each row one colour:
		// blended a row at a time, and a row the colour leaves clear skipped
		if (!t->alpha && !t->px.empty() && ((t->h == 1 && std::fabs(w - t->w) < 0.01f) || (t->w == 1 && std::fabs(h - t->h) < 0.01f)))
		{
			const bool plain = tr == 255 && tg == 255 && tb == 255 && ta == 255;
			if (t->h == 1)
			{
				bx1 = bx0 + t->w;
				x1 = std::min(cl.x1, bx1);
				if (x0 >= x1) return;
				const int n = x1 - x0;
				const uint32_t* s = &t->px[x0 - bx0];
				for (int yy = y0; yy < y1; yy++)
				{
					uint32_t* d = &tgt[(size_t)yy * W + x0];
					if (plain) overRow(d, s, n);
					else tintRow(d, s, tr, tg, tb, ta, n);
				}
				return;
			}
			by1 = by0 + t->h;
			y1 = std::min(cl.y1, by1);
			const int n = x1 - x0;
			for (int yy = y0; yy < y1; yy++)
			{
				uint32_t c = t->px[yy - by0];
				if (!plain) c = tinted(c, tr, tg, tb, ta);
				if (c == 0) continue;
				uint32_t* d = &tgt[(size_t)yy * W + x0];
				if (c >> 24 == 255) { std::fill(d, d + n, c); continue; }
				const V8 cv = (V8)(uint32_t __attribute__((vector_size(16)))){ c, c, c, c };
				int i = 0;
				for (; i + 4 <= n; i += 4) store4(d + i, over4(cv, load4(d + i)));
				for (; i < n; i++) d[i] = over(c, d[i]);
			}
			return;
		}
		std::lock_guard<std::mutex> scaledHeld(scaledLock);

		// scaled at a size and phase it was scaled at before: the samples kept from then (the tint is applied as
		// they are drawn, as below)
		SoftTex::Scaled key = { (bx0 + 0.5) - x, (by0 + 0.5) - y, w, h, bx1 - bx0, by1 - by0, frameNo, nullptr };
		size_t k = 0;
		while (k < t->scaled.size() && !t->scaled[k].same(key)) k++;
		if (k < t->scaled.size())
		{
			std::rotate(t->scaled.begin(), t->scaled.begin() + k, t->scaled.begin() + k + 1);	// most recent first
			SoftTex::Scaled& e = t->scaled[0];
			if (!e.tex && e.frame != frameNo && (int64_t)key.bw * key.bh <= (int64_t)W * H / 4)
			{
				// the second time: sample the whole box once
				auto st = std::make_shared<SoftTex>();
				st->w = key.bw; st->h = key.bh; st->alpha = t->alpha;
				if (t->alpha) st->a8.resize((size_t)st->w * st->h); else st->px.resize((size_t)st->w * st->h);
				sample(t, x, y, w, h, bx0, by0, bx1, by1, st->px.data(), st->a8.data(), st->w);
				if (t->alpha) encodeRuns(*st, st->a8.data(), 1, (size_t)st->w);
				else encodeRuns(*st);
				st->sample = true;
				st->account();
				e.tex = st;
			}
			if (e.tex) { blitRuns(e.tex.get(), bx0, by0, x0, y0, x1, y1, tr, tg, tb, ta, tintWord); return; }
		}
		else
		{
			// the first time: remembered, drawn directly
			const size_t keepN = 8;
			keep(t);
			if (t->scaled.size() >= keepN) t->scaled.pop_back();
			t->scaled.insert(t->scaled.begin(), key);
		}
		bool plain = tr == 255 && tg == 255 && tb == 255 && ta == 255;

		// scaled: each column's source position, then each row's
		int64_t stepX = (int64_t)((double)t->w / w * 65536.0), stepY = (int64_t)((double)t->h / h * 65536.0);
		int n = x1 - x0;
		columns(t, x, stepX, bx0, x0, n);
		const uint64_t* vrows = t->smooth && !t->alpha ? vertical(t, y, h, stepY, by0, by1) : nullptr;
		for (int yy = y0; yy < y1; yy++)
		{
			uint32_t* d = &tgt[(size_t)yy * W + x0];
			int64_t sv = (int64_t)(((yy + 0.5) - y) * stepY) - (t->smooth ? 32768 : 0);
			if (!t->smooth)
			{
				int sy = std::min(std::max((int)(sv >> 16), 0), t->h - 1);
				if (t->alpha)
				{
					const uint8_t* row = &t->a8[(size_t)sy * t->w];
					for (int i = 0; i < n; i++) { uint8_t c = row[colA[i]]; if (c) d[i] = over(mul255(tintWord, c), d[i]); }
				}
				else
				{
					const uint32_t* row = &t->px[(size_t)sy * t->w];
					for (int i = 0; i < n; i++) { uint32_t s = row[colA[i]]; if (!plain) s = tinted(s, tr, tg, tb, ta); d[i] = over(s, d[i]); }
				}
				continue;
			}
			int syA = (int)(sv >> 16); uint32_t fy = (uint32_t)((sv >> 8) & 255);
			if (sv < 0) { syA = 0; fy = 0; }
			int syB = std::min(syA + 1, t->h - 1);
			syA = std::min(syA, t->h - 1);
			if (t->alpha)
			{
				const uint8_t* r0 = &t->a8[(size_t)syA * t->w];
				const uint8_t* r1 = &t->a8[(size_t)syB * t->w];
				for (int i = 0; i < n; i++)
				{
					uint32_t cov = bilinearA8(r0, r1, colA[i], colB[i], colF[i], fy);
					if (cov) d[i] = over(mul255(tintWord, cov), d[i]);
				}
				continue;
			}
			// the weighted sum split exactly: ((256 - fx) * V(a) + fx * V(b) + 32768) >> 16 with V a column's two
			// texels times (256 - fy) and fy
			const uint64_t* v = &vrows[(size_t)(yy - by0) * t->w * 2];
			const uint64_t half = 0x0000800000008000ull, lane = 0x000000ff000000ffull;
			for (int i = 0; i < n; i++)
			{
				uint64_t fx = colF[i], gx = 256 - fx;
				const uint64_t* va = v + 2 * colA[i];
				const uint64_t* vb = v + 2 * colB[i];
				uint64_t rb = ((va[0] * gx + vb[0] * fx + half) >> 16) & lane;
				uint64_t ag = ((va[1] * gx + vb[1] * fx + half) >> 16) & lane;
				uint32_t s = (uint32_t)rb | (uint32_t)(rb >> 16) | ((uint32_t)ag << 8) | ((uint32_t)(ag >> 16) << 8);
				if (!plain) s = tinted(s, tr, tg, tb, ta);
				d[i] = over(s, d[i]);
			}
		}
	}
}

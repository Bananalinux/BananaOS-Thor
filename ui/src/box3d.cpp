#include "box3d.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

namespace banana
{
	namespace
	{
		// ---- the cases, in millimetres (measured from retail boxes, rounded): width, height, depth ------------------------
		enum Kind { CASE, JEWEL, CARD };
		struct Spec
		{
			const char* id;
			Kind kind;
			float W, H, D;			// a cardboard box's W / H come from its cover (H 140, W by its aspect); D is then D * H / 140
			uint32_t plastic;		// the case's plastic (a card: unused)
			float band;				// the spine's top band (share of its height; 0 none) and its colour
			uint32_t bandCol;
		};
		const Spec SPECS[] = {
			// keep cases: a clear sleeve over the printed insert, which wraps round the rounded spine; a plastic frame round
			// the cover on the front
			{ "ds", CASE, 125, 137, 14, 0xe8e9eb, 0.12f, 0xf2f2f0 },
			{ "3ds", CASE, 125, 137, 11, 0xeeeeec, 0.12f, 0xf4f4f2 },
			{ "ps2", CASE, 135, 190, 14, 0x161618, 0.13f, 0x111113 },
			{ "gc", CASE, 135, 190, 14, 0x151517, 0, 0 },
			{ "wii", CASE, 135, 190, 14, 0xf1f2f2, 0.12f, 0xf4f5f5 },
			{ "wiiu", CASE, 135, 190, 11, 0x1f62b4, 0.12f, 0x1e5fae },
			{ "switch", CASE, 105, 170, 11, 0xd5241c, 0.12f, 0xe1261d },
			{ "psp", CASE, 104, 177, 14, 0x1b1c1f, 0.12f, 0x141416 },
			{ "vita", CASE, 105, 135, 12, 0x2457a5, 0.12f, 0x1f4f98 },
			{ "xbox", CASE, 135, 190, 14, 0x17181a, 0, 0 },
			{ "x360", CASE, 135, 190, 14, 0x2f7d3b, 0.1f, 0x5cb02a },
			{ "ps3", CASE, 135, 171, 12, 0x2c5c9e, 0.12f, 0x101012 },
			{ "dvd", CASE, 135, 190, 14, 0x161618, 0, 0 },
			// the Mega Drive's and the Master System's black plastic clamshells (a case with a deeper body)
			{ "md", CASE, 130, 185, 22, 0x141416, 0, 0 },
			{ "sms", CASE, 130, 185, 18, 0x141416, 0, 0 },
			// CD jewel cases: the front's left strip is the hinge (the tray's plastic shows), the booklet 120 x 120 under the lid
			{ "psx", JEWEL, 142, 125, 10.4f, 0x111113, 0, 0 },
			{ "cd", JEWEL, 142, 125, 10.4f, 0x111113, 0, 0 },
			// cardboard boxes: the cover is the whole front; depth for a 140 mm tall box
			{ "card-gb", CARD, 0, 140, 26, 0, 0, 0 },
			{ "card-nes", CARD, 0, 140, 34, 0, 0, 0 },
			{ "card-snes", CARD, 0, 140, 36, 0, 0, 0 },
			{ "card-n64", CARD, 0, 140, 38, 0, 0, 0 },
			{ "card", CARD, 0, 140, 22, 0, 0, 0 },
		};
		const Spec* specOf(const std::string& id)
		{
			for (const Spec& s : SPECS) if (id == s.id) return &s;
			return nullptr;
		}
		// the front's cover window (millimetres in from the left (spine), right, top and bottom)
		void insets(const Spec& s, float& l, float& r, float& t, float& b, float rSpine)
		{
			if (s.kind == CARD) { l = r = t = b = 0; return; }
			if (s.kind == JEWEL) { l = 17; r = 4; t = b = 2.5f; return; }
			l = rSpine; r = 2.6f; t = b = 2.8f;	// (the insert runs on round the spine: no frame on that side)
		}

		struct V3 { float x, y, z; };
		inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
		inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
		inline V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
		inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
		inline V3 norm(V3 a) { float l = std::sqrt(dot(a, a)); return l > 0 ? a * (1 / l) : a; }
		inline float len2(float x, float y) { return std::sqrt(x * x + y * y); }

		// the box's shape: its outline seen from above (x, z) a rectangle whose spine-side corners (x < 0) are rounded by
		// rs and the others by ro, stood up along y with its top and bottom edges rounded by re
		struct Shape
		{
			float hx, hy, hz, rs, ro, re;
			float sdf(V3 p) const
			{
				// the outline, shrunk by re (rounded back out by re below)
				float bx = hx - re, bz = hz - re;
				float r = std::max(0.02f, (p.x < 0 ? rs : ro) - re);
				r = std::min(r, std::min(bx, bz));
				float qx = std::fabs(p.x) - bx + r, qz = std::fabs(p.z) - bz + r;
				float d2 = std::min(std::max(qx, qz), 0.0f) + len2(std::max(qx, 0.0f), std::max(qz, 0.0f)) - r;
				float wy = std::fabs(p.y) - (hy - re);
				return std::min(std::max(d2, wy), 0.0f) + len2(std::max(d2, 0.0f), std::max(wy, 0.0f)) - re;
			}
			V3 normal(V3 p) const
			{
				// (the tetrahedron's four samples)
				const float e = 0.01f;
				const V3 a{ 1, -1, -1 }, b{ -1, -1, 1 }, c{ -1, 1, -1 }, d{ 1, 1, 1 };
				return norm(a * sdf(p + a * e) + b * sdf(p + b * e) + c * sdf(p + c * e) + d * sdf(p + d * e));
			}
		};

		struct Rgb { float r, g, b; };
		inline Rgb rgbOf(uint32_t c) { return { ((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f }; }
		inline Rgb mixc(Rgb a, Rgb b, float k) { return { a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k }; }

		// an RGBA picture sampled with bilinear filtering (u, v 0..1)
		struct Tex
		{
			const rnds::Bitmap* b = nullptr;
			Rgb at(float u, float v) const
			{
				float fx = std::min(std::max(u * b->w - 0.5f, 0.0f), (float)(b->w - 1)), fy = std::min(std::max(v * b->h - 0.5f, 0.0f), (float)(b->h - 1));
				int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, b->w - 1), y1 = std::min(y0 + 1, b->h - 1);
				float dx = fx - x0, dy = fy - y0;
				auto p = [&](int x, int y) { return &b->px[((size_t)y * b->w + x) * 4]; };
				const uint8_t *a = p(x0, y0), *bb = p(x1, y0), *c = p(x0, y1), *d = p(x1, y1);
				float o[3];
				for (int k = 0; k < 3; k++) o[k] = ((a[k] * (1 - dx) + bb[k] * dx) * (1 - dy) + (c[k] * (1 - dx) + d[k] * dx) * dy) / 255.0f;
				return { o[0], o[1], o[2] };
			}
		};
		// a strip of colours along one edge of the cover (its outer few per cent averaged, then softened along the edge):
		// what the box's spine, top and other side show, as the printed wrap continues the front's edge
		std::vector<Rgb> edgeStrip(const rnds::Bitmap& a, int side)	// 0 left, 1 right, 2 top, 3 bottom
		{
			bool vert = side < 2;
			int n = vert ? a.h : a.w, depth = std::max(1, (int)std::lround((vert ? a.w : a.h) * 0.03f));
			std::vector<Rgb> s((size_t)n);
			for (int i = 0; i < n; i++)
			{
				float acc[3] = { 0, 0, 0 };
				for (int j = 0; j < depth; j++)
				{
					int x = vert ? (side == 0 ? j : a.w - 1 - j) : i, y = vert ? i : (side == 2 ? j : a.h - 1 - j);
					const uint8_t* p = &a.px[((size_t)y * a.w + x) * 4];
					for (int k = 0; k < 3; k++) acc[k] += p[k];
				}
				s[(size_t)i] = { acc[0] / depth / 255, acc[1] / depth / 255, acc[2] / depth / 255 };
			}
			// softened: a box 2% of the edge's length, twice
			int rad = std::max(1, n / 50);
			for (int pass = 0; pass < 2; pass++)
			{
				std::vector<Rgb> t(s.size());
				for (int i = 0; i < n; i++)
				{
					Rgb sum{ 0, 0, 0 };
					int c = 0;
					for (int j = std::max(0, i - rad); j <= std::min(n - 1, i + rad); j++) { sum.r += s[(size_t)j].r; sum.g += s[(size_t)j].g; sum.b += s[(size_t)j].b; c++; }
					t[(size_t)i] = { sum.r / c, sum.g / c, sum.b / c };
				}
				s.swap(t);
			}
			return s;
		}
		inline Rgb stripAt(const std::vector<Rgb>& s, float t)
		{
			if (s.empty()) return { 0.5f, 0.5f, 0.5f };
			int i = std::min((int)s.size() - 1, std::max(0, (int)(t * s.size())));
			return s[(size_t)i];
		}
	}

	std::string boxShapeFor(const std::string& system, float artAspect)
	{
		std::string s = system;
		for (const char* pre : { "pokedaisy-" }) if (s.compare(0, strlen(pre), pre) == 0) s = s.substr(strlen(pre));
		struct Alias { const char* sys; const char* shape; };
		static const Alias ALIASES[] = {
			{ "nds", "ds" }, { "bananads", "ds" }, { "3ds", "3ds" }, { "n3ds", "3ds" },
			{ "ps2", "ps2" }, { "gc", "gc" }, { "gamecube", "gc" }, { "wii", "wii" }, { "wiiu", "wiiu" },
			{ "switch", "switch" }, { "psp", "psp" }, { "vita", "vita" }, { "psvita", "vita" },
			{ "xbox", "xbox" }, { "x360", "x360" }, { "xbox360", "x360" }, { "ps3", "ps3" }, { "ps4", "dvd" },
			{ "megadrive", "md" }, { "md", "md" }, { "genesis", "md" }, { "mastersystem", "sms" }, { "sms", "sms" },
			{ "psx", "psx" }, { "ps1", "psx" }, { "playstation", "psx" },
			{ "dc", "cd" }, { "dreamcast", "cd" }, { "saturn", "cd" }, { "segacd", "cd" }, { "megacd", "cd" }, { "3do", "cd" },
			{ "pcecd", "cd" }, { "pcenginecd", "cd" }, { "tg16cd", "cd" }, { "neocd", "cd" }, { "neogeocd", "cd" }, { "pcfx", "cd" },
			{ "cdi", "cd" }, { "amigacd32", "cd" },
			{ "gb", "card-gb" }, { "gbc", "card-gb" }, { "gba", "card-gb" }, { "gamegear", "card-gb" }, { "gg", "card-gb" },
			{ "ngp", "card-gb" }, { "ngpc", "card-gb" }, { "wonderswan", "card-gb" }, { "wonderswancolor", "card-gb" }, { "wsc", "card-gb" },
			{ "lynx", "card-gb" }, { "vb", "card-gb" }, { "virtualboy", "card-gb" }, { "pokemini", "card-gb" }, { "pmini", "card-gb" },
			{ "nes", "card-nes" }, { "fds", "card-nes" }, { "famicom", "card-nes" }, { "a2600", "card-nes" }, { "atari2600", "card-nes" },
			{ "a5200", "card-nes" }, { "atari5200", "card-nes" }, { "a7800", "card-nes" }, { "atari7800", "card-nes" },
			{ "coleco", "card-nes" }, { "colecovision", "card-nes" }, { "intv", "card-nes" }, { "intellivision", "card-nes" },
			{ "o2", "card-nes" }, { "odyssey2", "card-nes" }, { "vectrex", "card-nes" }, { "sg-1000", "card-nes" }, { "sg1000", "card-nes" },
			{ "snes", "card-snes" }, { "sfc", "card-snes" }, { "satellaview", "card-snes" }, { "sufami", "card-snes" },
			{ "sega32x", "card-snes" }, { "32x", "card-snes" }, { "pce", "card-snes" }, { "pcengine", "card-snes" }, { "tg16", "card-snes" },
			{ "jaguar", "card-snes" }, { "atarijaguar", "card-snes" }, { "neogeo", "card-n64" },
			{ "n64", "card-n64" }, { "n64dd", "card-n64" },
		};
		std::string shape;
		for (const Alias& a : ALIASES) if (s == a.sys) { shape = a.shape; break; }
		const Spec* sp = specOf(shape);
		if (!sp) return "";
		// a cover far from the case's window (a 4:3 picture on a tall case): a cardboard box of the cover's own shape
		if (sp->kind != CARD && artAspect > 0)
		{
			float l, r, t, b;
			insets(*sp, l, r, t, b, sp->D * 0.45f);
			float want = (sp->W - l - r) / (sp->H - t - b);
			if (artAspect > want * 1.22f || artAspect < want / 1.22f) return "card";
		}
		return shape;
	}

	bool isRenderedBox(const rnds::Bitmap& a)
	{
		if (a.empty() || a.alpha || a.w < 8 || a.h < 8) return false;
		auto al = [&](int x, int y) { return a.px[((size_t)y * a.w + x) * 4 + 3]; };
		return al(0, 0) < 16 && al(a.w - 1, 0) < 16 && al(0, a.h - 1) < 16 && al(a.w - 1, a.h - 1) < 16;
	}

	namespace
	{
		// a box's model and where the camera sees it: its measures, its shape, the pose's turn and the picture's frame
		struct View
		{
			float W = 0, H = 0, D = 0;
			Shape sh{};
			float cy = 1, sy = 0, cp = 1, sp = 0;
			float CD = 0, minx = 0, miny = 0, scale = 0;
			int OW = 0, OH = 0;
			V3 rot(V3 v) const { V3 a = { v.x * cy + v.z * sy, v.y, -v.x * sy + v.z * cy }; return { a.x, a.y * cp - a.z * sp, a.y * sp + a.z * cp }; }
			V3 unrot(V3 v) const { V3 a = { v.x, v.y * cp + v.z * sp, -v.y * sp + v.z * cp }; return { a.x * cy - a.z * sy, a.y, a.x * sy + a.z * cy }; }
		};
		View viewOf(const Spec& s, int artW, int artH, const BoxPose& pose, int boxW, int boxH)
		{
			View v;
			// the box's measures (a cardboard one: its front the cover's shape)
			v.W = s.W; v.H = s.H; v.D = s.D;
			if (s.kind == CARD) { v.W = v.H * artW / (float)artH; v.D = s.D * std::sqrt(v.W * v.H) / 140; }
			Shape& sh = v.sh;
			sh.hx = v.W / 2; sh.hy = v.H / 2; sh.hz = v.D / 2;
			if (s.kind == CASE) { sh.rs = v.D * 0.45f; sh.ro = 1.6f; sh.re = 1.2f; }
			else if (s.kind == JEWEL) { sh.rs = sh.ro = 0.9f; sh.re = 0.7f; }
			else { sh.rs = sh.ro = 0.6f; sh.re = 0.6f; }
			// the pose: object to camera (yaw about y, then pitch about x) and back; the camera 4 box-heights away
			float yaw = pose.yaw * (float)M_PI / 180, pitch = pose.pitch * (float)M_PI / 180;
			v.cy = std::cos(yaw); v.sy = std::sin(yaw); v.cp = std::cos(pitch); v.sp = std::sin(pitch);
			v.CD = 4.0f * std::max(v.W, v.H);
			float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
			for (int i = 0; i < 8; i++)
			{
				V3 c = v.rot({ (i & 1) ? sh.hx : -sh.hx, (i & 2) ? sh.hy : -sh.hy, (i & 4) ? sh.hz : -sh.hz });
				float k = v.CD / (v.CD - c.z), px = c.x * k, py = -c.y * k;
				minx = std::min(minx, px); maxx = std::max(maxx, px); miny = std::min(miny, py); maxy = std::max(maxy, py);
			}
			float m = 0.01f * (maxy - miny);
			minx -= m; maxx += m; miny -= m; maxy += m;
			v.minx = minx; v.miny = miny;
			if (pose.scale > 0)
			{
				// (a scale asked for: the picture as big as the box is at it, up to 4096 px a side)
				v.scale = pose.scale;
				v.OW = std::max(1, std::min(4096, (int)std::ceil((maxx - minx) * v.scale)));
				v.OH = std::max(1, std::min(4096, (int)std::ceil((maxy - miny) * v.scale)));
			}
			else
			{
				v.scale = std::min(boxW / (maxx - minx), boxH / (maxy - miny));
				if (s.kind == CARD && artW * 100 != artH * 112)
				{
					// a cardboard box: the scale a cover a little wider than square (112:100) gets, so one system's boxes
					// stand the same height whatever their covers' shapes (a tall Japanese cover next to a square US
					// one); a box too wide for the frame at it is made smaller
					View sq = viewOf(s, 112, 100, pose, boxW, boxH);
					v.scale = std::min(sq.scale, boxW / (maxx - minx));
				}
				v.OW = std::max(1, std::min(boxW, (int)std::ceil((maxx - minx) * v.scale)));
				v.OH = std::max(1, std::min(boxH, (int)std::ceil((maxy - miny) * v.scale)));
			}
			return v;
		}
		void placeOf(const Spec& s, const View& v, BoxPlace& p)
		{
			p.scale = v.scale;
			p.cx = -v.minx * v.scale; p.cy = -v.miny * v.scale;
			p.W = v.W; p.H = v.H; p.D = v.D;
			p.kind = s.kind == CASE ? 0 : s.kind == JEWEL ? 1 : 2;
			p.plastic = s.plastic;
		}
	}

	bool placeBox(const std::string& shapeId, int artW, int artH, const BoxPose& pose, int boxW, int boxH, BoxPlace& place)
	{
		const Spec* sp = specOf(shapeId);
		if (!sp || artW <= 0 || artH <= 0 || boxW < 8 || boxH < 8) return false;
		placeOf(*sp, viewOf(*sp, artW, artH, pose, boxW, boxH), place);
		return true;
	}

	rnds::Bitmap renderBox(const std::string& shapeId, const rnds::Bitmap& art, const BoxPose& pose, int boxW, int boxH, BoxPlace* place)
	{
		const Spec* sp = specOf(shapeId);
		if (!sp || art.empty() || art.alpha || boxW < 8 || boxH < 8) return rnds::Bitmap();
		const Spec& s = *sp;
		const View vw = viewOf(s, art.w, art.h, pose, boxW, boxH);
		if (place) placeOf(s, vw, *place);
		const Shape& sh = vw.sh;
		float inL, inR, inT, inB;
		insets(s, inL, inR, inT, inB, sh.rs);
		const float ax0 = -sh.hx + inL, ax1 = sh.hx - inR, ay0 = sh.hy - inT, ay1 = -sh.hy + inB;	// the cover's window
		auto rot = [&](V3 v) { return vw.rot(v); };
		auto unrot = [&](V3 v) { return vw.unrot(v); };
		const float CD = vw.CD, minx = vw.minx, miny = vw.miny, scale = vw.scale;
		const int OW = vw.OW, OH = vw.OH;

		// the cover at about the size it is drawn (sampled bilinear from there: no shimmer from a big scan), and its edges
		const float frontPx = (ax1 - ax0) * scale * 1.1f, frontPy = (ay0 - ay1) * scale * 1.1f;
		rnds::Bitmap cov = rnds::cover(art, std::max(8, std::min(art.w, (int)std::lround(frontPx))), std::max(8, std::min(art.h, (int)std::lround(frontPy))));
		if (cov.empty()) return rnds::Bitmap();
		Tex tex{ &cov };
		const std::vector<Rgb> eL = edgeStrip(cov, 0), eR = edgeStrip(cov, 1), eT = edgeStrip(cov, 2), eB = edgeStrip(cov, 3);
		const Rgb plastic = rgbOf(s.plastic), band = rgbOf(s.bandCol);
		const float lightK = std::min(3.0f, std::max(0.0f, pose.light));

		const V3 eye = unrot({ 0, 0, CD });
		const V3 key = unrot(norm({ -0.55f, 0.75f, 0.6f })), fill = unrot(norm({ 0.8f, 0.15f, 0.45f })), rim = unrot(norm({ 0.2f, 0.6f, -0.75f }));
		const float bx[3] = { sh.hx + 0.2f, sh.hy + 0.2f, sh.hz + 0.2f };

		// one ray: its colour (premultiplied: rgb lit, a 1 on the box) and what it hit (for the edges' extra samples)
		struct Hit { float r, g, b, a; int id; };
		auto trace = [&](float sx, float sy) -> Hit
		{
			V3 dir = unrot(norm({ sx / CD, -sy / CD, -1 }));
			float t0 = 0, t1 = 1e9f;
			const float o[3] = { eye.x, eye.y, eye.z }, dd[3] = { dir.x, dir.y, dir.z };
			for (int a = 0; a < 3; a++)
			{
				if (std::fabs(dd[a]) < 1e-7f) { if (std::fabs(o[a]) > bx[a]) return { 0, 0, 0, 0, 0 }; continue; }
				float ta = (-bx[a] - o[a]) / dd[a], tb = (bx[a] - o[a]) / dd[a];
				if (ta > tb) std::swap(ta, tb);
				t0 = std::max(t0, ta); t1 = std::min(t1, tb);
			}
			if (t0 > t1) return { 0, 0, 0, 0, 0 };
			float t = t0;
			V3 p{};
			bool hit = false;
			for (int i = 0; i < 64 && t <= t1; i++)
			{
				p = eye + dir * t;
				float d = sh.sdf(p);
				if (d < 0.004f) { hit = true; break; }
				t += d;
			}
			if (!hit) return { 0, 0, 0, 0, 0 };
			V3 n = sh.normal(p), view = norm(eye - p);
			// what it is: the cover (under clear plastic, or the cardboard's print), the printed wrap round the spine and
			// edges, or the case's plastic
			Rgb col;
			int id;
			bool glossy;	// under the clear sleeve / the lid (sharp reflections), else satin plastic or matte card
			float u = 0, v = 0;
			const bool front = n.z > 0.8f, back = n.z < -0.8f;
			if (front && p.x >= ax0 && p.x <= ax1 && p.y <= ay0 && p.y >= ay1)
			{
				u = (p.x - ax0) / (ax1 - ax0); v = (ay0 - p.y) / (ay0 - ay1);
				col = tex.at(u, v); id = 1; glossy = s.kind != CARD;
			}
			else if (s.kind == CARD)
			{
				// the print runs round every side: each continues the front's nearest edge
				float fy = (sh.hy - p.y) / (2 * sh.hy), fx = (p.x + sh.hx) / (2 * sh.hx);
				if (back) col = mixc(stripAt(eT, fx), stripAt(eB, fx), fy);
				else if (std::fabs(n.x) >= std::fabs(n.y)) col = p.x < 0 ? stripAt(eL, fy) : stripAt(eR, fy);
				else col = p.y > 0 ? stripAt(eT, fx) : stripAt(eB, fx);
				col = mixc(col, { 0.92f, 0.91f, 0.88f }, front ? 0 : 0.08f);	// (the board's cut edges a touch paler)
				id = front ? 2 : back ? 3 : std::fabs(n.x) >= std::fabs(n.y) ? (p.x < 0 ? 4 : 5) : (p.y > 0 ? 6 : 7);
				glossy = false;
			}
			else if (s.kind == CASE && p.x < ax0 + 0.01f && std::fabs(n.y) < 0.7f && p.y <= ay0 + 1.5f && p.y >= ay1 - 1.5f)
			{
				// the insert's spine under the sleeve: the front's left edge carried round, the system's band at its top
				float fy = (sh.hy - p.y) / (2 * sh.hy);
				col = s.band > 0 && fy < s.band ? band : stripAt(eL, fy);
				col = mixc(col, { 0, 0, 0 }, 0.06f);
				id = s.band > 0 && fy < s.band ? 8 : 9;
				glossy = true;
			}
			else if (s.kind == JEWEL && n.x < -0.7f && p.z < sh.hz - 2.2f)
			{
				// the jewel case's spine: the back insert's folded edge seen through the tray
				float fy = (sh.hy - p.y) / (2 * sh.hy);
				col = mixc(stripAt(eL, fy), plastic, 0.25f); id = 10; glossy = true;
			}
			else
			{
				col = plastic; id = 11 + (front ? 0 : back ? 1 : n.x < -0.5f ? 2 : n.x > 0.5f ? 3 : n.y > 0 ? 4 : 5);
				glossy = s.kind == JEWEL;
				if (s.kind == JEWEL && front)
				{
					// the hinge strip: two moulded lines down the lid's left part
					float hx = p.x + sh.hx;
					if (std::fabs(hx - 4.5f) < 0.35f || std::fabs(hx - 12.0f) < 0.35f) col = mixc(col, { 1, 1, 1 }, 0.12f);
				}
			}
			// the light: a key from the top left in front, a fill from the right, a rim from behind; the studio's softboxes
			// reflected (sharper on the clear plastic, faint on card), stronger at grazing angles (Fresnel)
			float shin = glossy ? 90.0f : s.kind == CARD ? 18.0f : 40.0f, ks = (glossy ? 0.5f : s.kind == CARD ? 0.08f : 0.28f) * lightK;
			auto blinn = [&](V3 L, float i) { V3 h = norm(L + view); return i * ks * std::pow(std::max(0.0f, dot(n, h)), shin); };
			float dif = 0.3f + 0.72f * std::max(0.0f, dot(n, key)) + 0.26f * std::max(0.0f, dot(n, fill)) + 0.1f * std::max(0.0f, dot(n, rim));
			float spec = blinn(key, 1.0f) + blinn(fill, 0.35f);
			V3 R = rot(n * (2 * dot(n, view)) - view);
			float soft = glossy ? 0.03f : 0.1f;
			auto boxLight = [&](V3 c, float size) { float a = dot(R, norm(c)); return std::min(1.0f, std::max(0.0f, (a - (1 - size)) / soft + 0.5f)); };
			float env = 1.5f * boxLight({ -0.2f, 0.85f, -0.4f }, 0.12f) + 0.5f * boxLight({ 0.1f, 0.7f, 0.7f }, 0.05f) + 0.8f * boxLight({ -0.95f, 0.15f, 0.3f }, 0.05f) + 0.04f;
			float cosv = std::max(0.0f, dot(n, view)), f0 = glossy ? 0.045f : 0.03f;
			float fres = f0 + (1 - f0) * std::pow(1 - cosv, 5);
			spec += env * fres * (s.kind == CARD ? 0.3f : 0.8f) * lightK;
			if (id == 1) dif = std::min(1.12f, dif * 1.08f + 0.04f);	// (the cover a little brighter: it is the picture)
			return { col.r * dif + spec, col.g * dif + spec, col.b * dif + spec, 1, id };
		};

		// one ray a pixel; then where a pixel's neighbours hit something else (the box's outline, a face's or the cover's
		// edge), four more in a rotated grid, averaged
		std::vector<Hit> px((size_t)OW * OH);
		auto pass = [&](int y0, int y1, bool edges)
		{
			for (int y = y0; y < y1; y++)
				for (int x = 0; x < OW; x++)
				{
					size_t at = (size_t)y * OW + x;
					if (!edges) { px[at] = trace((x + 0.5f) / scale + minx, (y + 0.5f) / scale + miny); continue; }
					int id = px[at].id;
					bool differ = false;
					for (int k = 0; k < 4 && !differ; k++)
					{
						int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
						if (nx < 0 || ny < 0 || nx >= OW || ny >= OH) continue;
						differ = px[(size_t)ny * OW + nx].id != id;
					}
					if (!differ) continue;
					static const float OFF[4][2] = { { 0.125f, 0.375f }, { 0.625f, 0.125f }, { 0.375f, 0.875f }, { 0.875f, 0.625f } };
					float acc[4] = { px[at].r, px[at].g, px[at].b, px[at].a };
					for (auto& o : OFF)
					{
						Hit h = trace((x + o[0]) / scale + minx, (y + o[1]) / scale + miny);
						acc[0] += h.r; acc[1] += h.g; acc[2] += h.b; acc[3] += h.a;
					}
					// (the id stays as it was: the neighbours' pass still reads it)
					px[at].r = acc[0] / 5; px[at].g = acc[1] / 5; px[at].b = acc[2] / 5; px[at].a = acc[3] / 5;
				}
		};
		auto shared = [&](bool edges)
		{
			int nt = std::max(1, std::min(4, (int)std::thread::hardware_concurrency()));
			std::vector<std::thread> ts;
			for (int i = 1; i < nt; i++) ts.emplace_back(pass, OH * i / nt, OH * (i + 1) / nt, edges);
			pass(0, OH / nt, edges);
			for (auto& t : ts) t.join();
		};
		shared(false);
		shared(true);

		// a soft shoulder instead of a hard clip at white
		auto shoulder = [](float v) { return v < 0.8f ? v : 0.8f + 0.2f * (1 - std::exp(-(v - 0.8f) / 0.2f)); };
		rnds::Bitmap out;
		out.w = OW; out.h = OH;
		out.px.assign((size_t)OW * OH * 4, 0);
		for (size_t i = 0, n = (size_t)OW * OH; i < n; i++)
		{
			const Hit& h = px[i];
			if (h.a < 1.0f / 255) continue;
			uint8_t* o = &out.px[i * 4];
			o[0] = (uint8_t)std::lround(std::min(1.0f, shoulder(h.r / h.a)) * 255);
			o[1] = (uint8_t)std::lround(std::min(1.0f, shoulder(h.g / h.a)) * 255);
			o[2] = (uint8_t)std::lround(std::min(1.0f, shoulder(h.b / h.a)) * 255);
			o[3] = (uint8_t)std::lround(std::min(1.0f, h.a) * 255);
		}
		return out;
	}
}

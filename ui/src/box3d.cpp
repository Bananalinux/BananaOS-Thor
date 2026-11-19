#include "box3d.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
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
			float band;				// the spine's top band (share of its height; 0 none) and its colour (0: the spine's own)
			uint32_t bandCol;
			const char* mark;		// the system's name printed in the band (plain words)
		};
		// (a flat spine with round edges, as the sleeve's plastic is moulded)
		const float SPINE_R = BOX_SPINE_R;
		const Spec SPECS[] = {
			// keep cases: a clear sleeve over the printed insert, which wraps round the spine; a plastic frame round the
			// cover on the front. The spine's printing: the system's mark in a band at its top (plain words, no logos)
			// (a DS case is wider than it is tall, 135 x 122 x 15: black in North America and Japan, clear in Europe; a 3DS
			// case the same front, slimmer, white)
			{ "ds", CASE, 135, 122, 15, 0x1b1b1d, 0.12f, 0, "NINTENDO DS" },
			{ "3ds", CASE, 135, 122, 11, 0xeeeeec, 0.12f, 0, "NINTENDO 3DS" },
			{ "ps2", CASE, 135, 190, 14, 0x161618, 0.13f, 0x111113, "PlayStation 2" },
			{ "gc", CASE, 135, 190, 14, 0x151517, 0, 0, "NINTENDO GAMECUBE" },
			{ "wii", CASE, 135, 190, 14, 0xf1f2f2, 0.12f, 0xf4f5f5, "Wii" },
			{ "wiiu", CASE, 135, 190, 11, 0x1f62b4, 0.12f, 0x1e5fae, "Wii U" },
			{ "switch", CASE, 105, 170, 11, 0xd5241c, 0.12f, 0xe1261d, "NINTENDO SWITCH" },
			{ "psp", CASE, 104, 177, 14, 0x1b1c1f, 0.12f, 0x141416, "PSP" },
			{ "vita", CASE, 105, 135, 12, 0x2457a5, 0.12f, 0x1f4f98, "PS Vita" },
			{ "xbox", CASE, 135, 190, 14, 0x17181a, 0, 0, "XBOX" },
			{ "x360", CASE, 135, 190, 14, 0x2f7d3b, 0.1f, 0x5cb02a, "XBOX 360" },
			{ "ps3", CASE, 135, 171, 12, 0x2c5c9e, 0.12f, 0x101012, "PS3" },
			{ "dvd", CASE, 135, 190, 14, 0x161618, 0, 0, "" },
			// the Mega Drive's and the Master System's black plastic clamshells (a case with a deeper body)
			{ "md", CASE, 130, 185, 22, 0x141416, 0, 0, "SEGA" },
			{ "sms", CASE, 130, 185, 18, 0x141416, 0, 0, "SEGA" },
			// CD jewel cases: the front's left strip is the hinge (the tray's plastic shows), the booklet 120 x 120 under the lid
			{ "psx", JEWEL, 142, 125, 10.4f, 0x111113, 0, 0, "PlayStation" },
			{ "cd", JEWEL, 142, 125, 10.4f, 0x111113, 0, 0, "" },
			// cardboard boxes: the cover is the whole front; depth for a 140 mm tall box
			{ "card-gb", CARD, 0, 140, 26, 0, 0, 0, "" },
			{ "card-nes", CARD, 0, 140, 34, 0, 0, 0, "" },
			{ "card-snes", CARD, 0, 140, 36, 0, 0, 0, "" },
			{ "card-n64", CARD, 0, 140, 38, 0, 0, 0, "" },
			{ "card", CARD, 0, 140, 22, 0, 0, 0, "" },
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
		inline float lumOf(Rgb c) { return 0.3f * c.r + 0.59f * c.g + 0.11f * c.b; }
		// the colour most of a part of the cover is (x0..x1, y0..y1 px): its pixels counted in bins of 4 bits a channel,
		// the fullest bin's own average - a spine-side strip's ground, not the letters printed on it
		Rgb dominant(const rnds::Bitmap& a, int x0, int y0, int x1, int y1)
		{
			x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(a.w, std::max(x0 + 1, x1)); y1 = std::min(a.h, std::max(y0 + 1, y1));
			std::vector<uint32_t> n(4096, 0);
			std::vector<float> sum(4096 * 3, 0);
			for (int y = y0; y < y1; y++)
				for (int x = x0; x < x1; x++)
				{
					const uint8_t* p = &a.px[((size_t)y * a.w + x) * 4];
					int bin = (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | (p[2] >> 4);
					n[(size_t)bin]++;
					sum[(size_t)bin * 3] += p[0]; sum[(size_t)bin * 3 + 1] += p[1]; sum[(size_t)bin * 3 + 2] += p[2];
				}
			size_t best = (size_t)(std::max_element(n.begin(), n.end()) - n.begin());
			if (!n[best]) return { 0.5f, 0.5f, 0.5f };
			return { sum[best * 3] / n[best] / 255, sum[best * 3 + 1] / n[best] / 255, sum[best * 3 + 2] / n[best] / 255 };
		}

		// the fonts the spines are printed in, loaded once each (the picture workers share them)
		std::shared_ptr<rnds::Font> fontAt(const std::string& path)
		{
			static std::mutex m;
			static std::map<std::string, std::shared_ptr<rnds::Font>> fonts;
			std::lock_guard<std::mutex> l(m);
			auto it = fonts.find(path);
			if (it != fonts.end()) return it->second;
			std::shared_ptr<rnds::Font> f = rnds::Font::load(path);
			fonts[path] = f;
			return f;
		}

		// what is printed on a spine: rows along it (top to bottom), columns across it (front to back), at ppm px a mm
		struct Print
		{
			int L = 0, A = 0;
			float ppm = 1;
			std::vector<Rgb> px;
			Rgb at(float fy, float fz) const
			{
				float fx = std::min(std::max(fz * A - 0.5f, 0.0f), (float)(A - 1)), fr = std::min(std::max(fy * L - 0.5f, 0.0f), (float)(L - 1));
				int c0 = (int)fx, r0 = (int)fr, c1 = std::min(c0 + 1, A - 1), r1 = std::min(r0 + 1, L - 1);
				float dx = fx - c0, dy = fr - r0;
				auto p = [&](int r, int c) { return px[(size_t)r * A + c]; };
				return mixc(mixc(p(r0, c0), p(r0, c1), dx), mixc(p(r1, c0), p(r1, c1), dx), dy);
			}
			// a fill along [a0, a1) mm of its length
			void band(float a0, float a1, Rgb c)
			{
				for (int r = std::max(0, (int)(a0 * ppm)); r < std::min(L, (int)std::ceil(a1 * ppm)); r++)
					for (int k = 0; k < A; k++) px[(size_t)r * A + k] = c;
			}
			// one line of text reading down the spine (its letters' tops to the front: an American spine), centred in
			// [a0, a1) mm along it and across it, size mm tall letters (smaller down to minSize to fit, then cut short
			// with an ellipsis); its length in mm, 0 when nothing was printed
			float text(const std::string& s, const std::shared_ptr<rnds::Font>& font, float size, float minSize, float a0, float a1, Rgb col, bool draw = true)
			{
				if (s.empty() || !font || a1 - a0 < 1) return 0;
				rnds::Verbatim named;	// (a game's title is printed as it is, never translated)
				rnds::TextStyle st;
				st.font = font;
				const float room = (a1 - a0) * ppm;
				st.size = std::max(4.0f, size * ppm);
				std::u32string t = rnds::utf8to32(s);
				rnds::TextLine line = rnds::layoutLine(t, st);
				if (line.width > room)
				{
					st.size = std::max(4.0f, std::max(minSize, size * 0.97f * room / line.width) * ppm);	// (a little under: whole-px advances)
					line = rnds::layoutEllipsis(t, st, (int)room);
				}
				if (line.text.empty() || line.width <= 0) return 0;
				if (!draw) return line.width / ppm;
				const float asc = font->ascent(st.size);
				rnds::TextBitmap tb = rnds::renderLine(line, st, 1, asc);
				const rnds::Bitmap& b = tb.bmp;
				if (b.empty()) return 0;
				// (the bitmap's x runs along the spine, its y across it; its letters' middle (caps' and lower case's) on the
				// spine's middle)
				const int r0 = (int)std::lround((a0 + a1) / 2 * ppm - line.width / 2) - tb.padX;
				const int c0 = (int)std::lround(A / 2.0f - (asc - 0.36f * st.size)) - tb.padY;
				for (int y = 0; y < b.h; y++)
				{
					const int c = c0 + y;
					if (c < 0 || c >= A) continue;
					for (int x = 0; x < b.w; x++)
					{
						const int r = r0 + x;
						const uint8_t cov = b.px[(size_t)y * b.w + x];
						if (!cov || r < 0 || r >= L) continue;
						Rgb& d = px[(size_t)r * A + c];
						d = mixc(d, col, cov / 255.0f);
					}
				}
				return line.width / ppm;
			}
		};
		// a dark or a light ink, whichever reads on the ground
		inline Rgb inkOn(Rgb ground) { return lumOf(ground) > 0.55f ? Rgb{ 0.08f, 0.08f, 0.09f } : Rgb{ 0.96f, 0.96f, 0.95f }; }
		// a spine H x D mm printed at ppm px a mm: the ground colour, the system's band and name at its top, the title
		Print spinePrint(const Spec& s, float H, float D, float ppm, Rgb ground, const BoxPrint* pr)
		{
			Print p;
			p.ppm = std::max(1.0f, std::min(ppm, 4096 / std::max(H, 1.0f)));
			p.L = std::max(2, (int)std::ceil(H * p.ppm)); p.A = std::max(2, (int)std::ceil(D * p.ppm));
			p.px.assign((size_t)p.L * p.A, ground);
			std::shared_ptr<rnds::Font> font = pr && !pr->font.empty() ? fontAt(pr->font) : nullptr;
			const float edge = std::max(2.0f, 0.04f * H);	// (the print's margin at either end)
			float top = edge;
			const char* mark = s.mark ? s.mark : "";
			if (s.kind != CARD && (*mark || s.band > 0))
			{
				// the band: as long as the system's name needs (its letters 36 % of the depth tall) or the case's own
				Rgb bandCol = s.bandCol ? rgbOf(s.bandCol) : ground;
				float mk = 0.36f * D, len = font && *mark ? p.text(mark, font, mk, 0.22f * D, 0, 0.3f * H, bandCol, false) : 0;
				float bandLen = std::min(0.3f * H, std::max(s.band * H, len + 2 * edge));
				p.band(0, bandLen, bandCol);
				if (s.bandCol && (lumOf(bandCol) > 0.3f) != (lumOf(ground) > 0.3f)) p.band(bandLen - 0.25f, bandLen + 0.25f, mixc(bandCol, { 0, 0, 0 }, 0.35f));
				if (font && *mark) p.text(mark, font, mk, 0.22f * D, edge / 2, bandLen, inkOn(bandCol));
				top = bandLen + edge;
			}
			// the title: its letters half the depth tall (9 mm at most: a cardboard box's wide side), smaller to fit
			if (font && pr && !pr->title.empty())
			{
				const float size = std::min(0.5f * D, 9.0f);
				p.text(pr->title, font, size, size * 0.62f, top, H - edge, inkOn(ground));
			}
			return p;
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
			insets(*sp, l, r, t, b, sp->D * SPINE_R);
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
			if (s.kind == CASE) { sh.rs = v.D * SPINE_R; sh.ro = 1.6f; sh.re = 1.2f; }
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
			p.w = v.OW; p.h = v.OH;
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

	rnds::Bitmap renderBox(const std::string& shapeId, const rnds::Bitmap& art, const BoxPose& pose, int boxW, int boxH, BoxPlace* place,
		const BoxPrint* print)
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

		// the cover at about the size it is drawn (sampled bilinear from there: no shimmer from a big scan)
		const float frontPx = (ax1 - ax0) * scale * 1.1f, frontPy = (ay0 - ay1) * scale * 1.1f;
		rnds::Bitmap cov = rnds::cover(art, std::max(8, std::min(art.w, (int)std::lround(frontPx))), std::max(8, std::min(art.h, (int)std::lround(frontPy))));
		if (cov.empty()) return rnds::Bitmap();
		Tex tex{ &cov };
		// the sides' print: each one flat colour, the one most of the cover's edge next to it is (a spine is printed in one
		// ground colour, not the front's picture smeared round it); the spine with the system's name and the title
		const int ew = std::max(2, cov.w / 25), eh = std::max(2, cov.h / 25);
		const Rgb gL = dominant(cov, 0, 0, ew, cov.h), gR = dominant(cov, cov.w - ew, 0, cov.w, cov.h);
		const Rgb gT = dominant(cov, 0, 0, cov.w, eh), gB = dominant(cov, 0, cov.h - eh, cov.w, cov.h);
		const Print spine = spinePrint(s, vw.H, vw.D, std::max(1.0f, scale * 1.5f), gL, print);
		const Rgb plastic = rgbOf(s.plastic);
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
				// printed card: the spine (left side) with the title, the other sides each their flat colour; the board's
				// folded edges a paler line where the print wears off them
				float fy = (sh.hy - p.y) / (2 * sh.hy), fz = (sh.hz - p.z) / (2 * sh.hz);
				const bool side = std::fabs(n.x) >= std::fabs(n.y);
				if (back) col = mixc(gT, gB, 0.5f);
				else if (side) col = p.x < 0 ? spine.at(fy, fz) : gR;
				else col = p.y > 0 ? gT : gB;
				const float axis = std::max(std::fabs(n.x), std::max(std::fabs(n.y), std::fabs(n.z)));
				if (axis < 0.985f) col = mixc(col, { 0.93f, 0.92f, 0.89f }, std::min(1.0f, (0.985f - axis) * 3.5f) * 0.55f);
				id = front ? 2 : back ? 3 : side ? (p.x < 0 ? 4 : 5) : (p.y > 0 ? 6 : 7);
				glossy = false;
			}
			else if (s.kind == CASE && p.x < ax0 + 0.01f && std::fabs(n.y) < 0.7f && p.y <= ay0 + 1.5f && p.y >= ay1 - 1.5f)
			{
				// the insert's spine under the sleeve: printed in the cover's spine-side colour, the system's band and
				// name at its top, the title along it
				float fy = (sh.hy - p.y) / (2 * sh.hy), fz = (sh.hz - p.z) / (2 * sh.hz);
				col = mixc(spine.at(fy, fz), { 0, 0, 0 }, 0.04f);
				id = 9;
				glossy = true;
			}
			else if (s.kind == JEWEL && n.x < -0.7f && p.z < sh.hz - 2.2f)
			{
				// the jewel case's spine: the back insert's folded edge, printed, seen through the tray's clear plastic
				float fy = (sh.hy - p.y) / (2 * sh.hy), fz = (sh.hz - 2.2f - p.z) / (2 * sh.hz - 2.2f);
				col = mixc(spine.at(fy, fz), plastic, 0.15f); id = 10; glossy = true;
			}
			else
			{
				col = plastic; id = 11 + (front ? 0 : back ? 1 : n.x < -0.5f ? 2 : n.x > 0.5f ? 3 : n.y > 0 ? 4 : 5);
				glossy = s.kind == JEWEL;
				if (s.kind == CASE && front)
				{
					// the frame's lip round the cover window: a moulded step, darker in its shadow
					const float ox = std::max(0.0f, std::max(ax0 - p.x, p.x - ax1)), oy = std::max(0.0f, std::max(p.y - ay0, ay1 - p.y));
					const float dx = len2(ox, oy);
					if (p.x > ax0 && dx < 0.45f) col = mixc(col, { 0, 0, 0 }, 0.3f * (1 - dx / 0.45f));
				}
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

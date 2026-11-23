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
		// ---- the cases, in millimetres: width, height, depth (the retail packaging's, see SPECS) ------------------------
		enum Kind { CASE, JEWEL, CARD };
		// what a spine is printed with, top to bottom (plain words in a band, never a logo's picture)
		enum SpineFlag : unsigned
		{
			ACROSS = 1,			// the system's name printed across the spine (a short one: "Wii") instead of along it
			UP = 2,				// its words read bottom to top (most European and Japanese spines) instead of top to bottom
			FOOT = 4,			// the system's band at its foot (an American GameCube spine) instead of its top
			ICON = 8,			// the game's square icon (a piece of its cover) under the band (3DS, Wii U)
			ART = 16,			// the ground is the art's own colour (its most common; a pale one: its strongest), not the
								// cover's spine-side edge's (an American DS spine: the cover's left strip is the white logo strip)
			INK = 32,			// the title in the cover's own strong colour (a white 3DS spine)
			OBI = 64,			// a jewel case's spine card (a Japanese obi): wrapped round its left edge, its front flap over
								// the hinge strip
		};
		struct SpineStyle
		{
			uint32_t ground = 0;	// a fixed ground (0: the cover's colour, see ART)
			float band = 0;			// the system's band (mm; 0 none) and its colour (0: the ground)
			uint32_t bandCol = 0;
			const char* mark = "";	// the system's name printed in the band ("NINTENDO|DS": the part after | larger)
			unsigned flags = 0;
			uint32_t corner = 0;	// a European spine's region triangle at its foot (green: the UK's; 1: the cover's strong colour)
			uint32_t markCol = 0;	// the name's ink (0: whichever reads on the band)
		};
		struct Spec
		{
			const char* id;			// "ds", "ds@eu": a region's own edition ("na", "eu", "jp"); the plain id is the default
			Kind kind;
			float W, H, D;			// a cardboard box: its front's usual shape (a cover of another shape keeps its own, as tall)
			float corner;			// the outline's corners seen from the front
			float frame;			// a keep case's plastic border round the cover (top, bottom, opening side); a jewel case's
									// hinge strip left of the booklet
			uint32_t plastic;		// the case's plastic; a jewel case's tray; a card: unused
			bool clear;				// clear plastic (a European DS case; a jewel case's tray: the tray card shows through it)
			SpineStyle spine;
		};
		// (a flat spine with round edges, as the sleeve's plastic is moulded)
		const float SPINE_R = BOX_SPINE_R;
		const uint32_t WHITE = 0xf4f4f2, BLACK = 0x141416, GREY = 0x8e9093, TRIANGLE = 0x2f9a48, NRED = 0xe60012, CLEAR = 0xdfe4e6;
		// Sources (2026-11-19 research; W x H x D): Wikipedia's keep case table (DS 135x122x15, 3DS 135x122x12, DVD-size
		// 190x135x14, Switch 170x105x10), replacement-case makers (ZedLabz, Bags Unlimited), retroprotection.com's box
		// protectors (the boxes a few mm under them), collectors' scans on LaunchBox for each spine's layout
		const Spec SPECS[] = {
			// keep cases: a clear sleeve over the printed insert, which wraps from the front round the spine to the back; the
			// case's plastic a border round the cover on the front
			// DS: black in North America and Japan, clear and deeper in Europe; the spine's top white with the system's
			// name, then a colour of the game's (America), black (Japan), or all white with the region triangle (Europe)
			{ "ds", CASE, 135, 122, 15, 3, 2.6f, 0x232326, false, { 0, 35, WHITE, "NINTENDO|DS", ART } },
			{ "ds@eu", CASE, 135, 122, 20, 3, 2.6f, CLEAR, true, { WHITE, 44, WHITE, "NINTENDO|DS", 0, TRIANGLE } },
			{ "ds@jp", CASE, 135, 122, 15, 3, 2.6f, 0x232326, false, { BLACK, 35, WHITE, "NINTENDO|DS" } },
			// 3DS: white in every region; a white spine, the system's name, the game's icon, its title in its colour
			{ "3ds", CASE, 135, 122, 12, 3, 3.2f, 0xf0f0ee, false, { WHITE, 30, WHITE, "NINTENDO|3DS", ICON | INK } },
			{ "3ds@eu", CASE, 135, 122, 12, 3, 3.2f, 0xf0f0ee, false, { WHITE, 30, WHITE, "NINTENDO|3DS", ICON | INK, TRIANGLE } },
			// DVD-size keep cases. PlayStation 2: black (Europe's dark navy); the spine's top the system's name (Europe's in a
			// black block), the title down it
			{ "ps2", CASE, 135, 190, 14, 4, 2.2f, 0x18181a, false, { 0, 26, 0, "PlayStation 2" } },
			{ "ps2@eu", CASE, 135, 190, 14, 4, 2.2f, 0x161b2a, false, { 0, 26, BLACK, "PlayStation 2" } },
			// GameCube: black; the black band with the system's name at the American spine's foot, the European one's top
			{ "gc", CASE, 135, 190, 14, 4, 2.2f, 0x18181a, false, { 0, 34, BLACK, "NINTENDO|GAMECUBE", FOOT } },
			{ "gc@eu", CASE, 135, 190, 14, 4, 2.2f, 0x18181a, false, { 0, 34, BLACK, "NINTENDO|GAMECUBE", 0, TRIANGLE } },
			// Wii: white; a white spine, the grey name across its top, a dark title
			{ "wii", CASE, 135, 190, 14, 4, 2.2f, 0xf3f4f4, false, { WHITE, 22, WHITE, "Wii", ACROSS, 0, GREY } },
			{ "wii@eu", CASE, 135, 190, 14, 4, 2.2f, 0xf3f4f4, false, { WHITE, 22, WHITE, "Wii", ACROSS, TRIANGLE, GREY } },
			// Wii U: cerulean blue; the American spine white (the game's icon, its title in its colour), the European blue
			{ "wiiu", CASE, 135, 190, 14, 4, 2.2f, 0x1f8fcf, false, { WHITE, 26, WHITE, "Wii U", ACROSS | ICON | INK, 0, GREY } },
			{ "wiiu@eu", CASE, 135, 190, 14, 4, 2.2f, 0x1f8fcf, false, { 0x0095c8, 26, 0x0095c8, "Wii U", ACROSS | ICON, TRIANGLE } },
			// Switch: clear plastic, a red spine (Japan's: a red top block with the name, then the art)
			{ "switch", CASE, 105, 170, 10, 3, 2.0f, CLEAR, true, { NRED, 12, NRED } },
			{ "switch@jp", CASE, 105, 170, 10, 3, 2.0f, CLEAR, true, { 0, 24, NRED, "NINTENDO|SWITCH", ACROSS | ART } },
			// Xbox: opaque green, a black band with the name in green; Xbox 360: lime green, a white band, the name in grey
			{ "xbox", CASE, 135, 190, 14, 4, 2.2f, 0x2f8a35, false, { 0, 30, BLACK, "XBOX", 0, 0, 0x7cc242 } },
			{ "x360", CASE, 135, 190, 14, 4, 2.2f, 0x5cb83c, false, { 0, 38, WHITE, "XBOX 360", 0, 0, GREY } },
			// PlayStation 3 (Blu-ray size): clear, a dark band with the name; PSP (UMD): clear, black band; Vita: blue
			{ "ps3", CASE, 135, 171.5f, 13, 4, 2.0f, CLEAR, true, { 0, 22, BLACK, "PS3", ACROSS } },
			{ "psp", CASE, 104, 177, 14, 3, 2.0f, CLEAR, true, { 0, 22, BLACK, "PSP", ACROSS } },
			{ "vita", CASE, 105, 135, 12, 3, 2.0f, 0x2a5cb4, false, { 0, 28, 0x2b4fb3, "PS VITA" } },
			{ "dvd", CASE, 135, 190, 14, 4, 2.2f, 0x161618, false, {} },
			// Sega's black plastic cases: Mega Drive / Genesis, Master System (Europe's: SEGA at the spine's top, the name
			// lower down; Japan's: a black top block)
			{ "md", CASE, 128, 180, 24, 3, 2.4f, 0x141416, false, { 0, 22, BLACK, "SEGA|GENESIS" } },
			{ "md@eu", CASE, 128, 180, 24, 3, 2.4f, 0x141416, false, { 0, 26, 0x1f5fb8, "SEGA|MEGA DRIVE" } },
			{ "md@jp", CASE, 128, 180, 24, 3, 2.4f, 0x141416, false, { 0, 30, BLACK, "MEGA DRIVE" } },
			{ "sms", CASE, 128, 177, 24, 3, 2.4f, 0x141416, false, { 0, 22, BLACK, "SEGA|MASTER SYSTEM" } },
			// the long case (Saturn and Sega CD in North America, PlayStation's first): a clear shell, a black tray, the
			// insert under its clear front; Europe's Saturn case black and tall; Japan's a jewel case with a spine card
			{ "saturn", CASE, 146, 208, 23, 3, 3.0f, CLEAR, true, { 0, 26, 0, "SEGA|SATURN" } },
			{ "saturn@eu", CASE, 135, 190, 15, 4, 2.4f, 0x141416, false, { BLACK, 26, BLACK, "SEGA|SATURN" } },
			{ "saturn@jp", JEWEL, 142, 125, 10.4f, 1.2f, 20, 0x111113, false, { WHITE, 26, WHITE, "SEGA|SATURN", OBI } },
			{ "segacd", CASE, 146, 208, 23, 3, 3.0f, CLEAR, true, { 0, 26, 0, "SEGA CD" } },
			{ "segacd@eu", JEWEL, 142, 125, 18, 1.2f, 20, 0x111113, false, { 0, 26, BLACK, "MEGA-CD" } },
			{ "segacd@jp", JEWEL, 142, 125, 10.4f, 1.2f, 20, 0x111113, false, { 0, 26, BLACK, "MEGA-CD" } },
			// CD jewel cases: the 120 mm booklet under the clear lid, the hinge strip left of it showing the tray.
			// PlayStation: a black tray; Europe's 18 mm deep, its spine black with the title down it; Japan's spine card
			{ "psx", JEWEL, 142, 125, 10.4f, 1.2f, 20, 0x111113, false, { 0, 22, 0, "PlayStation" } },
			{ "psx@eu", JEWEL, 142, 125, 18, 1.2f, 20, 0x111113, false, { BLACK, 22, BLACK, "PlayStation" } },
			{ "psx@jp", JEWEL, 142, 125, 10.4f, 1.2f, 20, 0x111113, false, { WHITE, 24, WHITE, "PlayStation", OBI } },
			// Dreamcast: a clear tray (the tray card shows through), the spine white or black as the cover's left band;
			// Europe's deeper, a blue spine (Pantone 660); Japan's white tray
			{ "dc", JEWEL, 142, 125, 10.4f, 1.2f, 20, 0, true, { 0, 22, 0, "Dreamcast" } },
			{ "dc@eu", JEWEL, 142, 125, 18, 1.2f, 20, 0, true, { 0x3a75c4, 22, 0x3a75c4, "Dreamcast" } },
			{ "dc@jp", JEWEL, 142, 125, 10.4f, 1.2f, 20, 0xe8e8e6, false, { WHITE, 22, WHITE, "Dreamcast" } },
			{ "cd", JEWEL, 142, 125, 10.4f, 1.2f, 20, 0x111113, false, {} },
			// cardboard boxes: the cover is the whole front; the edition's usual front shape (a cover of another keeps its own)
			// Game Boy / Color: square in the West, portrait in Japan; Game Boy Advance: square, landscape in Japan
			{ "card-gb", CARD, 127, 127, 24, 0.8f, 0, 0, false, {} },
			{ "card-gb@jp", CARD, 97, 122, 21, 0.8f, 0, 0, false, { 0, 0, 0, "", UP } },
			{ "card-gba", CARD, 127, 127, 24, 0.8f, 0, 0, false, {} },
			{ "card-gba@jp", CARD, 138, 90, 24, 0.8f, 0, 0, false, { 0, 0, 0, "", UP } },
			// NES: portrait (Europe's too); Famicom: a small landscape box
			{ "card-nes", CARD, 127, 180, 24, 0.8f, 0, 0, false, {} },
			{ "card-nes@jp", CARD, 139, 98, 22, 0.8f, 0, 0, false, { 0, 0, 0, "", UP } },
			// Super NES and Nintendo 64: landscape (Europe's too); Super Famicom and Japan's N64: portrait
			{ "card-snes", CARD, 182, 128, 33, 0.8f, 0, 0, false, {} },
			{ "card-snes@jp", CARD, 107, 193, 32, 0.8f, 0, 0, false, { 0, 0, 0, "", UP } },
			{ "card-n64", CARD, 182, 129, 36, 0.8f, 0, 0, false, {} },
			{ "card-n64@jp", CARD, 139, 191, 31, 0.8f, 0, 0, false, { 0, 0, 0, "", UP } },
			// Game Gear: a portrait box
			{ "card-gg", CARD, 111, 157, 25, 0.8f, 0, 0, false, {} },
			{ "card", CARD, 140, 140, 22, 0.8f, 0, 0, false, {} },
		};
		// the spec of a shape id ("ds@eu": that region's, else the plain one's)
		const Spec* specOf(const std::string& id)
		{
			for (const Spec& s : SPECS) if (id == s.id) return &s;
			const size_t at = id.find('@');
			if (at != std::string::npos)
			{
				const std::string base = id.substr(0, at);
				for (const Spec& s : SPECS) if (base == s.id) return &s;
			}
			return nullptr;
		}
		// the front's cover window (millimetres in from the left (spine), right, top and bottom)
		void insets(const Spec& s, float& l, float& r, float& t, float& b, float rSpine)
		{
			if (s.kind == CARD) { l = r = t = b = 0; return; }
			if (s.kind == JEWEL) { l = s.frame; r = s.W - s.frame - 120; t = b = (s.H - 120) / 2; return; }
			l = rSpine; r = t = b = s.frame;	// (the insert runs on round the spine: no border on that side)
		}

		struct V3 { float x, y, z; };
		inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
		inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
		inline V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
		inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
		inline V3 norm(V3 a) { float l = std::sqrt(dot(a, a)); return l > 0 ? a * (1 / l) : a; }
		inline float len2(float x, float y) { return std::sqrt(x * x + y * y); }
		// a rounded rectangle's distance (half sizes bx, by; corners r)
		inline float rrect(float x, float y, float bx, float by, float r)
		{
			r = std::min(r, std::min(bx, by));
			const float qx = std::fabs(x) - bx + r, qy = std::fabs(y) - by + r;
			return std::min(std::max(qx, qy), 0.0f) + len2(std::max(qx, 0.0f), std::max(qy, 0.0f)) - r;
		}

		// the box's shape: its outline seen from above (x, z) a rectangle whose spine-side corners (x < 0) are rounded by rs
		// and the others by ro, cut by its outline seen from the front (x, y) with corners rounded by rc; the edges where
		// the two meet (the top's and the bottom's) rounded by about re
		struct Shape
		{
			float hx, hy, hz, rs, ro, rc, re;
			float sdf(V3 p) const
			{
				float r = std::min(p.x < 0 ? rs : ro, std::min(hx, hz));
				const float qx = std::fabs(p.x) - hx + r, qz = std::fabs(p.z) - hz + r;
				const float a = std::min(std::max(qx, qz), 0.0f) + len2(std::max(qx, 0.0f), std::max(qz, 0.0f)) - r;
				const float b = rrect(p.x, p.y, hx, hy, rc);
				// (a smooth maximum: a fillet of about re where the faces meet)
				const float k = 1.17f * re, h = std::max(k - std::fabs(a - b), 0.0f) / k;
				return std::max(a, b) + h * h * k * 0.25f;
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
		inline Rgb scalec(Rgb a, float k) { return { a.r * k, a.g * k, a.b * k }; }
		const Rgb RGB_WHITE{ 1, 1, 1 }, RGB_BLACK{ 0, 0, 0 };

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
		// the systems' names are printed in the title's family's bold (Inter-SemiBold.ttf: Inter-Bold.ttf beside it), else in
		// the title's font
		std::shared_ptr<rnds::Font> markFontFor(const std::string& title)
		{
			const size_t dash = title.rfind('-'), dot = title.rfind('.');
			if (dash != std::string::npos && dot != std::string::npos && dot > dash)
			{
				std::shared_ptr<rnds::Font> bold = fontAt(title.substr(0, dash) + "-Bold" + title.substr(dot));
				if (bold) return bold;
			}
			return fontAt(title);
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
			// one line of text centred in [a0, a1) mm along the spine and across it: reading down it (its letters' tops
			// to the front: an American spine), up it (tops to the back: a European or Japanese one), or across it; size
			// mm tall letters (smaller down to minSize to fit, then cut short with an ellipsis); its length along the spine
			// in mm, 0 when nothing was printed
			enum Dir { DOWN, UP, ACROSS };
			float text(const std::string& s, const std::shared_ptr<rnds::Font>& font, float size, float minSize, float a0, float a1, Rgb col,
				Dir dir = DOWN, bool draw = true)
			{
				if (s.empty() || !font || a1 - a0 < 1) return 0;
				rnds::Verbatim named;	// (a game's title is printed as it is, never translated)
				rnds::TextStyle st;
				st.font = font;
				// (across: the line's room is the spine's width, its letters as tall as the room along it allows)
				const float room = dir == ACROSS ? A * 0.86f : (a1 - a0) * ppm;
				st.size = std::max(4.0f, size * ppm);
				std::u32string t = rnds::utf8to32(s);
				rnds::TextLine line = rnds::layoutLine(t, st);
				if (line.width > room)
				{
					st.size = std::max(4.0f, std::max(minSize, size * 0.97f * room / line.width) * ppm);	// (a little under: whole-px advances)
					line = rnds::layoutEllipsis(t, st, (int)room);
				}
				if (line.text.empty() || line.width <= 0) return 0;
				const float asc = font->ascent(st.size);
				if (!draw) return dir == ACROSS ? st.size / ppm : line.width / ppm;
				rnds::TextBitmap tb = rnds::renderLine(line, st, 1, asc);
				const rnds::Bitmap& b = tb.bmp;
				if (b.empty()) return 0;
				// the bitmap's x along the line, y down its letters; the letters' middle (caps' and lower case's) on the
				// spine's middle (along it) or the band's (across it)
				const float mid = asc - 0.36f * st.size;
				for (int y = 0; y < b.h; y++)
					for (int x = 0; x < b.w; x++)
					{
						const uint8_t cov = b.px[(size_t)y * b.w + x];
						if (!cov) continue;
						const float lx = x - tb.padX - line.width / 2.0f, ly = y - tb.padY - mid;	// (from the line's middle)
						int r, c;
						if (dir == DOWN) { r = (int)std::lround((a0 + a1) / 2 * ppm + lx); c = (int)std::lround(A / 2.0f + ly); }
						else if (dir == UP) { r = (int)std::lround((a0 + a1) / 2 * ppm - lx); c = (int)std::lround(A / 2.0f - ly); }
						else { r = (int)std::lround((a0 + a1) / 2 * ppm + ly); c = (int)std::lround(A / 2.0f - lx); }	// (left to right: back to front)
						if (r < 0 || r >= L || c < 0 || c >= A) continue;
						Rgb& d = px[(size_t)r * A + c];
						d = mixc(d, col, cov / 255.0f);
					}
				return dir == ACROSS ? st.size / ppm : line.width / ppm;
			}
		};
		// a dark or a light ink, whichever reads on the ground
		inline Rgb inkOn(Rgb ground) { return lumOf(ground) > 0.55f ? Rgb{ 0.08f, 0.08f, 0.09f } : Rgb{ 0.96f, 0.96f, 0.95f }; }
		inline float satOf(Rgb c) { const float mx = std::max(c.r, std::max(c.g, c.b)), mn = std::min(c.r, std::min(c.g, c.b)); return mx > 0 ? (mx - mn) / mx : 0; }
		// the colours a spine takes from its cover: the spine-side edge's, the art's own (the most common, a pale one: the
		// strongest), its strongest (the most common of its saturated, mid-light colours)
		struct CoverColours { Rgb edge, art, strong; };
		Rgb strongOf(const rnds::Bitmap& a, int x0)
		{
			std::vector<uint32_t> n(4096, 0);
			std::vector<float> sum(4096 * 3, 0);
			for (int y = 0; y < a.h; y += 2)
				for (int x = std::max(0, x0); x < a.w; x += 2)
				{
					const uint8_t* p = &a.px[((size_t)y * a.w + x) * 4];
					const Rgb c{ p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f };
					const float l = lumOf(c);
					if (satOf(c) < 0.45f || l < 0.12f || l > 0.85f) continue;
					int bin = (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | (p[2] >> 4);
					n[(size_t)bin]++;
					sum[(size_t)bin * 3] += p[0]; sum[(size_t)bin * 3 + 1] += p[1]; sum[(size_t)bin * 3 + 2] += p[2];
				}
			size_t best = (size_t)(std::max_element(n.begin(), n.end()) - n.begin());
			if (!n[best]) return { 0.2f, 0.2f, 0.22f };
			return { sum[best * 3] / n[best] / 255, sum[best * 3 + 1] / n[best] / 255, sum[best * 3 + 2] / n[best] / 255 };
		}
		CoverColours coverColours(const rnds::Bitmap& cov)
		{
			CoverColours c;
			const int ew = std::max(2, cov.w / 25), skip = cov.w * 14 / 100;	// (a DS cover's logo strip: its left 14 %)
			c.edge = dominant(cov, 0, 0, ew, cov.h);
			c.strong = strongOf(cov, skip);
			c.art = dominant(cov, skip, 0, cov.w, cov.h);
			if (lumOf(c.art) > 0.8f && satOf(c.art) < 0.2f) c.art = c.strong;
			return c;
		}

		// a spine H x D mm printed at ppm px a mm, as its system's are: its ground, the system's band and name, the game's
		// icon, the title along it, a European spine's coloured corner
		Print spinePrint(const Spec& s, float H, float D, float ppm, const CoverColours& cc, const rnds::Bitmap& cov, const BoxPrint* pr)
		{
			const SpineStyle& st = s.spine;
			Print p;
			p.ppm = std::max(1.0f, std::min(ppm, 4096 / std::max(H, 1.0f)));
			p.L = std::max(2, (int)std::ceil(H * p.ppm)); p.A = std::max(2, (int)std::ceil(D * p.ppm));
			const Rgb ground = st.ground ? rgbOf(st.ground) : st.flags & ART ? cc.art : cc.edge;
			p.px.assign((size_t)p.L * p.A, ground);
			std::shared_ptr<rnds::Font> font = pr && !pr->font.empty() ? fontAt(pr->font) : nullptr;
			std::shared_ptr<rnds::Font> markFont = pr && !pr->font.empty() ? markFontFor(pr->font) : nullptr;
			const float edge = std::max(2.0f, 0.03f * H);	// (the print's margin at either end)
			const Print::Dir dir = st.flags & UP ? Print::UP : Print::DOWN;
			float top = edge, bottom = H - edge;
			if (st.band > 0)
			{
				const Rgb bandCol = st.bandCol ? rgbOf(st.bandCol) : ground;
				const float len = std::min(0.4f * H, st.band);
				const bool foot = st.flags & FOOT;
				const float b0 = foot ? H - len : 0, b1 = foot ? H : len;
				p.band(b0, b1, bandCol);
				// (a hairline where a band of another tone meets the ground)
				if (std::fabs(lumOf(bandCol) - lumOf(ground)) > 0.25f) { const float at = foot ? b0 : b1; p.band(at - 0.15f, at + 0.15f, mixc(bandCol, ground, 0.5f)); }
				if (markFont && *st.mark)
				{
					// the name: "NINTENDO|DS": its first word small, the second large, one after the other along the spine
					// (or stacked across it)
					const std::string mark = st.mark;
					const size_t bar = mark.find('|');
					const std::string w1 = bar == std::string::npos ? mark : mark.substr(0, bar), w2 = bar == std::string::npos ? "" : mark.substr(bar + 1);
					const Rgb ink = st.markCol ? rgbOf(st.markCol) : inkOn(bandCol);
					const float pad = std::min(edge, 0.08f * len);
					if (st.flags & ACROSS)
					{
						const float s1 = w2.empty() ? 0.46f * D : 0.2f * D, s2 = 0.42f * D;
						const float h1 = p.text(w1, markFont, s1, 0.1f * D, b0, b1, ink, Print::ACROSS, false);
						const float h2 = w2.empty() ? 0 : p.text(w2, markFont, s2, 0.12f * D, b0, b1, ink, Print::ACROSS, false);
						const float gap = w2.empty() ? 0 : 0.12f * D, a0 = (b0 + b1) / 2 - (h1 + gap + h2) / 2;
						p.text(w1, markFont, s1, 0.1f * D, a0, a0 + h1, ink, Print::ACROSS);
						if (!w2.empty()) p.text(w2, markFont, s2, 0.12f * D, a0 + h1 + gap, a0 + h1 + gap + h2, ink, Print::ACROSS);
					}
					else
					{
						const float s1 = w2.empty() ? 0.42f * D : 0.26f * D, s2 = 0.72f * D;
						float l1 = p.text(w1, markFont, s1, 0.2f * D, 0, H, ink, dir, false);
						float l2 = w2.empty() ? 0 : p.text(w2, markFont, s2, 0.3f * D, 0, H, ink, dir, false);
						const float gap = w2.empty() ? 0 : 0.18f * D, room = len - 2 * pad, k = std::min(1.0f, room / std::max(0.01f, l1 + gap + l2));
						// (both words smaller alike when they don't fit; the words' order follows the reading direction)
						l1 *= k; l2 *= k;
						const float a0 = (b0 + b1) / 2 - (l1 + gap * k + l2) / 2;
						const bool down = dir == Print::DOWN;
						const float f0 = down ? a0 : a0 + l2 + gap * k, f1 = down ? a0 + l1 + gap * k : a0;
						p.text(w1, markFont, s1 * k, 0.2f * D * k, f0, f0 + l1, ink, dir);
						if (!w2.empty()) p.text(w2, markFont, s2 * k, 0.3f * D * k, f1, f1 + l2, ink, dir);
					}
				}
				if (foot) bottom = b0 - edge;
				else top = b1 + edge;
			}
			if (st.flags & ICON)
			{
				// the game's icon: a square from the middle of its cover, rounded, under the band
				const float side = 0.7f * D, i0 = top;
				Tex t{ &cov };
				const float cx = 0.5f, cy = 0.45f, half = 0.2f * std::min(cov.w, cov.h);
				for (int r = (int)(i0 * p.ppm); r < std::min(p.L, (int)((i0 + side) * p.ppm)); r++)
					for (int c = (int)((D - side) / 2 * p.ppm); c < std::min(p.A, (int)((D + side) / 2 * p.ppm)); c++)
					{
						const float ux = (c / p.ppm - (D - side) / 2) / side, uy = (r / p.ppm - i0) / side;	// 0..1
						if (rrect(ux - 0.5f, uy - 0.5f, 0.5f, 0.5f, 0.18f) > 0) continue;
						// (its letters' tops to the front: the icon turned as the words are)
						const float iu = dir == Print::DOWN ? uy : 1 - uy, iv = dir == Print::DOWN ? 1 - ux : ux;
						p.px[(size_t)r * p.A + c] = t.at(cx + (iu - 0.5f) * 2 * half / cov.w, cy + (iv - 0.5f) * 2 * half / cov.h);
					}
				top = i0 + side + edge;
			}
			if (st.corner)
			{
				// the coloured corner at its foot, on the front's side
				const Rgb cc2 = st.corner == 1 ? cc.strong : rgbOf(st.corner);
				const float hgt = 0.55f * D;
				for (int r = std::max(0, (int)((H - hgt) * p.ppm)); r < p.L; r++)
				{
					const float d = H - r / p.ppm;	// (from the foot)
					for (int c = 0; c < (int)(p.A * (1 - d / hgt)); c++) p.px[(size_t)r * p.A + c] = cc2;
				}
				bottom = std::min(bottom, H - hgt - 0.5f * edge);
			}
			// the title: its letters half the depth tall (9 mm at most: a cardboard box's wide side), smaller to fit
			if (font && pr && !pr->title.empty())
			{
				const float size = std::min(0.5f * D, 9.0f);
				Rgb ink = inkOn(ground);
				if (st.flags & INK)
				{
					ink = cc.strong;
					while (lumOf(ink) > 0.45f) ink = scalec(ink, 0.85f);	// (dark enough to read on white)
				}
				p.text(pr->title, font, size, size * 0.62f, top, bottom, ink, dir);
			}
			return p;
		}

		struct Alias { const char* sys; const char* shape; const char* region; };
		// the systems' ids (BananaOS's, ROCKNIX's / EmulationStation's) and the case their games came in; a system that is one
		// region's names it (a Famicom's games are Japanese)
		const Alias ALIASES[] = {
			{ "nds", "ds", "" }, { "bananads", "ds", "" }, { "ndsiware", "ds", "" }, { "3ds", "3ds", "" }, { "n3ds", "3ds", "" },
			{ "ps2", "ps2", "" }, { "gc", "gc", "" }, { "gamecube", "gc", "" }, { "wii", "wii", "" }, { "wiiu", "wiiu", "" },
			{ "switch", "switch", "" }, { "psp", "psp", "" }, { "vita", "vita", "" }, { "psvita", "vita", "" },
			{ "xbox", "xbox", "" }, { "x360", "x360", "" }, { "xbox360", "x360", "" }, { "ps3", "ps3", "" }, { "ps4", "dvd", "" },
			{ "megadrive", "md", "eu" }, { "megadriveh", "md", "eu" }, { "md", "md", "" }, { "genesis", "md", "na" }, { "genh", "md", "na" },
			{ "megadrive-japan", "md", "jp" }, { "mastersystem", "sms", "" }, { "sms", "sms", "" },
			{ "psx", "psx", "" }, { "ps1", "psx", "" }, { "playstation", "psx", "" },
			{ "dc", "dc", "" }, { "dreamcast", "dc", "" }, { "saturn", "saturn", "" }, { "segacd", "segacd", "na" }, { "megacd", "segacd", "eu" },
			{ "3do", "cd", "" }, { "pcecd", "cd", "jp" }, { "pcenginecd", "cd", "jp" }, { "tg16cd", "cd", "na" }, { "neocd", "cd", "" },
			{ "neogeocd", "cd", "" }, { "pcfx", "cd", "jp" }, { "cdi", "cd", "" }, { "amigacd32", "cd", "" },
			{ "gb", "card-gb", "" }, { "gbh", "card-gb", "" }, { "gbc", "card-gb", "" }, { "gbch", "card-gb", "" },
			{ "gba", "card-gba", "" }, { "gbah", "card-gba", "" }, { "gamegear", "card-gg", "" }, { "gg", "card-gg", "" }, { "ggh", "card-gg", "" },
			{ "ngp", "card-gb", "" }, { "ngpc", "card-gb", "" }, { "wonderswan", "card-gb", "jp" }, { "wonderswancolor", "card-gb", "jp" },
			{ "wsc", "card-gb", "jp" }, { "lynx", "card-gb", "" }, { "atarilynx", "card-gb", "" }, { "vb", "card-gb", "" },
			{ "virtualboy", "card-gb", "" }, { "pokemini", "card-gb", "" }, { "pmini", "card-gb", "" }, { "megaduck", "card-gb", "" },
			{ "supervision", "card-gb", "" },
			{ "nes", "card-nes", "" }, { "nesh", "card-nes", "" }, { "fds", "card-nes", "jp" }, { "famicom", "card-nes", "jp" },
			{ "a2600", "card-nes", "" }, { "atari2600", "card-nes", "" }, { "a5200", "card-nes", "" }, { "atari5200", "card-nes", "" },
			{ "a7800", "card-nes", "" }, { "atari7800", "card-nes", "" }, { "coleco", "card-nes", "" }, { "colecovision", "card-nes", "" },
			{ "intv", "card-nes", "" }, { "intellivision", "card-nes", "" }, { "o2", "card-nes", "" }, { "odyssey2", "card-nes", "" },
			{ "videopac", "card-nes", "eu" }, { "vectrex", "card-nes", "" }, { "sg-1000", "card-nes", "jp" }, { "sg1000", "card-nes", "jp" },
			{ "snes", "card-snes", "" }, { "snesh", "card-snes", "" }, { "snesmsu1", "card-snes", "" }, { "sfc", "card-snes", "jp" },
			{ "satellaview", "card-snes", "jp" }, { "sufami", "card-snes", "jp" },
			{ "sega32x", "card-snes", "" }, { "32x", "card-snes", "" }, { "pce", "card-snes", "jp" }, { "pcengine", "card-snes", "jp" },
			{ "supergrafx", "card-snes", "jp" }, { "tg16", "card-snes", "na" }, { "jaguar", "card-snes", "" }, { "atarijaguar", "card-snes", "" },
			{ "neogeo", "card-n64", "" }, { "n64", "card-n64", "" }, { "n64dd", "card-n64", "jp" },
		};
		inline float aspectGap(float a, float b) { return std::fabs(std::log(std::max(1e-3f, a) / std::max(1e-3f, b))); }
	}

	std::string boxShapeFor(const std::string& system, float artAspect, const std::string& region)
	{
		std::string s = system;
		for (const char* pre : { "pokedaisy-" }) if (s.compare(0, strlen(pre), pre) == 0) s = s.substr(strlen(pre));
		const Alias* al = nullptr;
		for (const Alias& a : ALIASES) if (s == a.sys) { al = &a; break; }
		if (!al) return "";
		const Spec* sp = specOf(al->shape);
		if (!sp) return "";
		std::string shape = al->shape;
		// the region's edition: the file's, else the system's. Where the editions differ in shape (a Super Famicom box is
		// tall, a Super NES one wide; Japan's Saturn games came in jewel cases, America's in long cases) the one whose
		// front the cover fits, the region's when it fits about as well
		const std::string reg = !region.empty() ? region : al->region, pre = shape + "@", mine = pre + reg;
		auto window = [](const Spec& e)
		{
			if (e.kind == CARD) return e.W / e.H;
			float l, r, t, b;
			insets(e, l, r, t, b, e.D * SPINE_R);
			return (e.W - l - r) / (e.H - t - b);
		};
		auto score = [&](const Spec& e) { return (artAspect > 0 ? aspectGap(artAspect, window(e)) : 0) - (!reg.empty() && mine == e.id ? 0.15f : 0); };
		if (sp->kind == CARD)
		{
			// a cardboard box: the region's edition when there is one, else the system's own; never by the cover's shape
			// (one list's boxes are then one size, and a scraped cover of another shape is fitted onto the front)
			for (const Spec& e : SPECS) if (mine == e.id) { shape = e.id; sp = &e; }
			return shape;
		}
		for (const Spec& e : SPECS)
			if (std::strncmp(e.id, pre.c_str(), pre.size()) == 0 && score(e) < score(*sp)) { shape = e.id; sp = &e; }
		// a cover far from the case's window (a 4:3 picture on a tall case): a cardboard box of the cover's own shape
		if (sp->kind != CARD && artAspect > 0 && aspectGap(artAspect, window(*sp)) > std::log(1.22f)) return "card";
		return shape;
	}

	float boxFrontAspect(const std::string& system)
	{
		const std::string shape = boxShapeFor(system, 0, "");
		const Spec* sp = shape.empty() ? nullptr : specOf(shape);
		if (!sp) return 0;
		if (sp->kind == CARD) return sp->W / sp->H;
		float l, r, t, b;
		insets(*sp, l, r, t, b, sp->D * SPINE_R);
		return (sp->W - l - r) / (sp->H - t - b);
	}

	std::string boxBaseShape(const std::string& shape)
	{
		const size_t at = shape.find('@');
		return at == std::string::npos ? shape : shape.substr(0, at);
	}

	std::string boxRegionOf(const std::string& fileName)
	{
		// (the file's own name: a folder's tags are another thing's)
		const size_t slash = fileName.find_last_of('/');
		const std::string name = slash == std::string::npos ? fileName : fileName.substr(slash + 1);
		struct Word { const char* w; const char* region; };
		static const Word WORDS[] = {
			{ "USA", "na" }, { "Canada", "na" }, { "Brazil", "na" }, { "U", "na" },
			{ "Europe", "eu" }, { "Australia", "eu" }, { "UK", "eu" }, { "Germany", "eu" }, { "France", "eu" }, { "Spain", "eu" },
			{ "Italy", "eu" }, { "Netherlands", "eu" }, { "Sweden", "eu" }, { "Scandinavia", "eu" }, { "Denmark", "eu" },
			{ "Norway", "eu" }, { "Finland", "eu" }, { "Portugal", "eu" }, { "Greece", "eu" }, { "Poland", "eu" }, { "Russia", "eu" },
			{ "E", "eu" }, { "Japan", "jp" }, { "J", "jp" },
		};
		// each "(...)" group in turn, its comma-separated words: the first one that is a region
		for (size_t open = name.find('('); open != std::string::npos; open = name.find('(', open + 1))
		{
			const size_t close = name.find(')', open);
			if (close == std::string::npos) break;
			const std::string group = name.substr(open + 1, close - open - 1);
			size_t at = 0;
			while (at <= group.size())
			{
				size_t comma = group.find(',', at);
				if (comma == std::string::npos) comma = group.size();
				std::string w = group.substr(at, comma - at);
				while (!w.empty() && w.front() == ' ') w.erase(0, 1);
				while (!w.empty() && w.back() == ' ') w.pop_back();
				for (const Word& r : WORDS) if (w == r.w) return r.region;
				at = comma + 1;
			}
		}
		return "";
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
			// the box's measures: its system's own, whatever the cover's shape (the cover is fitted onto its front). Only the
			// box of no system in particular ("card") takes its cover's shape. (A system's cardboard boxes took each
			// cover's shape until 2026-11-23: a GBA list's boxes changed size at every step, the owner's Thor)
			v.W = s.W; v.H = s.H; v.D = s.D;
			const bool anyBox = s.kind == CARD && std::strcmp(s.id, "card") == 0;
			if (anyBox) v.W = v.H * artW / (float)artH;
			Shape& sh = v.sh;
			sh.hx = v.W / 2; sh.hy = v.H / 2; sh.hz = v.D / 2;
			sh.rc = s.corner;
			if (s.kind == CASE) { sh.rs = v.D * SPINE_R; sh.ro = 1.6f; sh.re = 1.2f; }
			else if (s.kind == JEWEL) { sh.rs = sh.ro = 0.9f; sh.re = 0.7f; }
			else { sh.rs = sh.ro = 0.7f; sh.re = 0.7f; }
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
				// (a cover 12 % wider than the box's usual shape: the widest of its system's usual ones)
				const int stdW = (int)std::lround(s.W * 11.2f), stdH = (int)std::lround(s.H * 10);
				if (anyBox && (long)artW * stdH != (long)artH * stdW)
				{
					// a cardboard box: the scale the widest usual cover gets, so one system's boxes stand the same height
					// whatever their covers' shapes (a tall Japanese cover next to a square US one); a box too wide for
					// the frame at it is made smaller
					View sq = viewOf(s, stdW, stdH, pose, boxW, boxH);
					v.scale = std::min(sq.scale, boxW / (maxx - minx));
				}
				v.OW = std::max(1, std::min(boxW, (int)std::ceil((maxx - minx) * v.scale)));
				v.OH = std::max(1, std::min(boxH, (int)std::ceil((maxy - miny) * v.scale)));
			}
			return v;
		}

		// ---- the studio's light -----------------------------------------------------------------------------------------
		// a product shot's: a big soft key above in front and to the left, a tall strip light on the right (its edge is what
		// the cover's sleeve reflects as the sheen that slides over it as the box turns), a soft light overhead (the top
		// edges' highlight), a rim from behind on the left (the spine's back edge), a dark floor. The surfaces: a clear
		// sleeve or lid (sharp reflections), satin moulded plastic (blurred ones), laminated card (a faint, wide sheen)
		enum Finish { GLOSS, SATIN, CARDBOARD };
		struct Lit { float dif, spec; };
		inline float smooth01(float x) { x = std::min(1.0f, std::max(0.0f, x)); return x * x * (3 - 2 * x); }
		// a light's area seen in direction (azimuth, elevation; degrees): a0..a1, e0..e1, its edges blurred by blur degrees
		inline float area(float az, float el, float a0, float a1, float e0, float e1, float blur)
		{
			return smooth01((az - a0) / blur + 0.5f) * smooth01((a1 - az) / blur + 0.5f) * smooth01((el - e0) / blur + 0.5f) * smooth01((e1 - el) / blur + 0.5f);
		}
		Lit light(V3 n, V3 view, Finish f, bool cover, float lightK, const View& vw)
		{
			// (n, view: the model's space; the lights are the camera's)
			const V3 nc = vw.rot(n);
			auto lam = [&](V3 L) { return std::max(0.0f, dot(nc, norm(L))); };
			// diffuse: the key, the strip, a sky above brighter than the floor below
			const float sky = 0.5f + 0.5f * nc.y;
			float dif = 0.26f + 0.16f * sky + 0.62f * lam({ -0.55f, 0.6f, 0.75f }) + 0.18f * lam({ 0.9f, 0.1f, 0.4f }) + 0.08f * lam({ -0.3f, 0.4f, -0.85f });
			if (cover) dif = std::min(1.1f, 0.12f + dif);	// (the cover a little brighter: it is the picture)
			// reflections: the mirror direction, the lights' areas in it, blurred by the finish
			const V3 R = vw.rot(n * (2 * dot(n, view)) - view);
			const float az = std::atan2(R.x, R.z) * 57.29578f, el = std::asin(std::min(1.0f, std::max(-1.0f, R.y))) * 57.29578f;
			const float blur = f == GLOSS ? 5.0f : f == SATIN ? 22.0f : 40.0f;
			float env = 1.3f * area(az, el, -75, -18, 12, 70, blur)		// the key
				+ 1.0f * area(az + 0.6f * el, 0, 40, 80, -1, 1, blur * 1.3f)		// the strip on the right, its edge slanted
				* area(0, el, -1, 1, -30, 45, blur)
				+ 0.9f * area(az, el, -60, 60, 62, 95, blur)				// overhead
				+ 0.7f * area(az, el, -175, -120, 0, 50, blur);			// the rim behind on the left
			env += 0.05f * sky;
			const float cosv = std::max(0.0f, dot(n, view));
			const float f0 = f == GLOSS ? 0.05f : f == SATIN ? 0.04f : 0.025f;
			const float fres = f0 + (1 - f0) * std::pow(1 - cosv, 5) * (f == CARDBOARD ? 0.35f : 1.0f);
			const float k = f == GLOSS ? 2.6f : f == SATIN ? 1.6f : 0.9f;
			return { dif, env * fres * k * lightK };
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
		const float CD = vw.CD, minx = vw.minx, miny = vw.miny, scale = vw.scale;
		const int OW = vw.OW, OH = vw.OH;

		// the cover at about the size it is drawn (sampled bilinear from there: no shimmer from a big scan)
		const float frontPx = (ax1 - ax0) * scale * 1.1f, frontPy = (ay0 - ay1) * scale * 1.1f;
		rnds::Bitmap cov = rnds::cover(art, std::max(8, std::min(art.w, (int)std::lround(frontPx))), std::max(8, std::min(art.h, (int)std::lround(frontPy))));
		if (cov.empty()) return rnds::Bitmap();
		Tex tex{ &cov };
		// the sides' print: each one flat colour, the one most of the cover's edge next to it is (a spine is printed in one
		// ground colour, not the front's picture smeared round it); the spine as its system's are printed
		const int ew = std::max(2, cov.w / 25), eh = std::max(2, cov.h / 25);
		const Rgb gR = dominant(cov, cov.w - ew, 0, cov.w, cov.h);
		const Rgb gT = dominant(cov, 0, 0, cov.w, eh), gB = dominant(cov, 0, cov.h - eh, cov.w, cov.h);
		const Print spine = spinePrint(s, vw.H, vw.D, std::max(1.0f, scale * 1.5f), coverColours(cov), cov, print);
		const Rgb plastic = rgbOf(s.plastic);
		const float lightK = std::min(3.0f, std::max(0.0f, pose.light));

		const V3 eye = vw.unrot({ 0, 0, CD });
		const float bx[3] = { sh.hx + 0.2f, sh.hy + 0.2f, sh.hz + 0.2f };

		// one ray: its colour (premultiplied: rgb lit, a 1 on the box) and what it hit (for the edges' extra samples)
		struct Hit { float r, g, b, a; int id; };
		auto trace = [&](float sx, float sy) -> Hit
		{
			V3 dir = vw.unrot(norm({ sx / CD, -sy / CD, -1 }));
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
			for (int i = 0; i < 72 && t <= t1; i++)
			{
				p = eye + dir * t;
				float d = sh.sdf(p);
				if (d < 0.004f) { hit = true; break; }
				t += d;
			}
			if (!hit) return { 0, 0, 0, 0, 0 };
			V3 n = sh.normal(p), view = norm(eye - p);
			// what it is: the cover (under the clear sleeve or lid, or the cardboard's print), the printed wrap round the
			// spine, or the case's plastic; the normal it is lit by (a moulded step's wall tilts it)
			Rgb col;
			int id;
			Finish fin;
			V3 ln = n;
			const bool front = n.z > 0.8f, back = n.z < -0.8f;
			const bool side = !front && !back && std::fabs(n.x) >= std::fabs(n.y);
			const float fy = (sh.hy - p.y) / (2 * sh.hy), fz = (sh.hz - p.z) / (2 * sh.hz);	// (the spine's print: top 0, front 0)
			const bool inWindow = p.x >= ax0 && p.x <= ax1 && p.y <= ay0 && p.y >= ay1;
			if (front && inWindow)
			{
				col = tex.at((p.x - ax0) / (ax1 - ax0), (ay0 - p.y) / (ay0 - ay1)); id = 1;
				fin = s.kind == CARD ? CARDBOARD : GLOSS;
			}
			else if (s.kind == CARD)
			{
				// printed card: the spine (left side) as its system's are printed, the other sides each their flat colour;
				// the board's folded edges a paler line where the print wears off them
				if (back) col = mixc(gT, gB, 0.5f);
				else if (side) col = p.x < 0 ? spine.at(fy, fz) : gR;
				else col = p.y > 0 ? gT : gB;
				const float axis = std::max(std::fabs(n.x), std::max(std::fabs(n.y), std::fabs(n.z)));
				if (axis < 0.985f) col = mixc(col, { 0.93f, 0.92f, 0.89f }, std::min(1.0f, (0.985f - axis) * 3.5f) * 0.5f);
				id = front ? 2 : back ? 3 : side ? (p.x < 0 ? 4 : 5) : (p.y > 0 ? 6 : 7);
				fin = CARDBOARD;
			}
			else if (s.kind == CASE && p.x < ax0 && !back && (n.z > 0.5f ? p.y <= ay0 && p.y >= ay1 : std::fabs(n.y) < 0.7f))
			{
				// the insert under the sleeve, wrapping from the front round the spine: the front's own edge where it faces
				// the front, then the spine's print
				col = n.z > 0.5f ? tex.at(0, (ay0 - p.y) / (ay0 - ay1)) : spine.at(fy, fz);
				id = 9;
				fin = GLOSS;
			}
			else if (s.kind == JEWEL && (s.spine.flags & OBI) && p.x < ax0 && !back && (side || front))
			{
				// a Japanese spine card wrapped round the left edge: printed paper over the spine and the hinge strip
				col = side ? spine.at(fy, fz) : spine.at(fy, 0.04f);
				id = side ? 20 : 21;
				fin = CARDBOARD;
			}
			else if (s.kind == JEWEL && side && p.x < 0)
			{
				// the jewel case's spine: the tray card's folded edge, printed, seen through the base's clear wall; in
				// front of it the lid's hinge, clear
				const float lid = 2.6f;
				col = p.z > sh.hz - lid ? mixc(plastic, RGB_WHITE, 0.32f) : mixc(spine.at(fy, (sh.hz - lid - p.z) / (2 * sh.hz - lid)), plastic, 0.08f);
				id = p.z > sh.hz - lid ? 10 : 11;
				fin = GLOSS;
			}
			else
			{
				id = 12 + (front ? 0 : back ? 1 : n.x < -0.5f ? 2 : n.x > 0.5f ? 3 : n.y > 0 ? 4 : 5);
				fin = s.clear || s.kind == JEWEL ? GLOSS : SATIN;
				col = plastic;
				if (s.kind == JEWEL)
				{
					// clear plastic over the tray (the tray card through a clear one): the lid's part (the front's) lighter
					const Rgb tray = s.clear ? spine.at(0.5f, 0.5f) : plastic;
					col = front ? (p.x < ax0 ? tray : mixc(tray, RGB_WHITE, 0.22f)) : p.z > sh.hz - 4.6f ? mixc(tray, RGB_WHITE, 0.36f) : mixc(tray, RGB_WHITE, 0.14f);
					if (front && p.x < ax0)
					{
						// the hinge strip: the lid's hinge, a round clear bar down its left edge, then the tray's ribbed
						// spine seen through the flat lid
						const float hx = p.x + sh.hx;
						if (hx < 6.0f)
						{
							const float k = std::min(1.0f, std::max(-1.0f, (hx - 3.6f) / 2.4f));
							ln = norm(n + V3{ k * 1.1f, 0, 0 });
							col = mixc(tray, RGB_WHITE, 0.3f);
						}
						else ln = norm(n + V3{ 0.22f * std::sin(hx * 5.236f), 0, 0 });	// (ribs 1.2 mm apart)
					}
				}
				if (s.kind == CASE && front)
				{
					// the border's wall round the cover window: a moulded step facing into it (lit as its facing says)
					const float ox = std::max(0.0f, std::max(ax0 - p.x, p.x - ax1)), oy = std::max(0.0f, std::max(p.y - ay0, ay1 - p.y));
					const float w = 0.55f;
					if (ox < w && oy < w && (ox > 0 || oy > 0))
					{
						const V3 in = ox > oy ? V3{ p.x > ax1 ? -1.0f : 1.0f, 0, 0 } : V3{ 0, p.y > ay0 ? -1.0f : 1.0f, 0 };
						ln = norm(n + in * 1.4f);
					}
				}
				if (s.kind == CASE && !front && !back && std::fabs(p.z) < 0.32f && p.x > -sh.hx + sh.rs)
					col = scalec(col, s.clear ? 0.8f : 0.55f);	// (the seam where the case's two halves meet)
			}
			const Lit lt = light(ln, view, fin, id == 1, lightK, vw);
			return { col.r * lt.dif + lt.spec, col.g * lt.dif + lt.spec, col.b * lt.dif + lt.spec, 1, id };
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

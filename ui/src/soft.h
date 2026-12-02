#pragma once
// banana-ui: the Pixel engine's Backend in software. The engine already rasterizes everything (boxes, text, fitted
// pictures) into bitmaps at device size, so drawing is mostly copying them into place: textures are kept as
// premultiplied XRGB words (or A8 coverage for text), and a draw at its own size is a straight blend with no
// sampling. Each screen is composed in ordinary cached memory and only the part that changed is copied to the
// panel's scanout buffer, which is uncached (reading it back to blend would be many times slower).
#include "../rnds/RndsUI.h"
#include "kms.h"
#include <cstdint>
#include <cstring>
#include <atomic>
#include <functional>
#include <mutex>
#include <vector>

namespace banana
{
	// what the software textures hold now (bytes), for the headless "mem" op: pictures, the samples kept of scaled
	// draws, and the blended rows of smooth ones
	struct TexMem { std::atomic<int64_t> pixels{ 0 }, samples{ 0 }, rows{ 0 }; std::atomic<int> count{ 0 }; };
	extern TexMem texMem;

	struct SoftTex : rnds::Tex
	{
		SoftTex() { texMem.count++; }
		~SoftTex();
		bool sample = false;	// (the samples kept of another texture's scaled draw)
		// the last frame a screen's draw list held it (SoftBackend's frameNo), and whether it keeps blended rows or scaled
		// samples: those of a texture off the screens go after a few frames (SoftBackend::letGoOffScreen)
		uint64_t seen = 0;
		bool keeps = false;
		void dropKept();
		int64_t counted = 0;
		// (what it holds counted in texMem, once its pixels are made)
		void account()
		{
			int64_t now = (int64_t)px.capacity() * 4 + (int64_t)a8.capacity() + (int64_t)(runs.capacity() + rowAt.capacity()) * 4;
			(sample ? texMem.samples : texMem.pixels) += now - counted;
			counted = now;
		}
		std::vector<uint32_t> px;	// premultiplied 0xAARRGGBB (RGBA textures)
		std::vector<uint8_t> a8;	// coverage (alpha textures)
		bool opaque = false;		// every pixel has alpha 255: plain copies
		bool smooth = false;
		bool stream = false;	// a video's frame (uploadXRGB): the next one replaces it in the same place (see Layer)
		// each row as runs of one kind: clear (skipped), solid (copied, or filled for alpha textures), mixed (blended).
		// A run is (kind << 30) | length; row y's runs are runs[rowAt[y] .. rowAt[y + 1])
		enum { CLEAR = 0, SOLID = 1, MIXED = 2 };
		std::vector<uint32_t> runs;
		std::vector<uint32_t> rowAt;
		// a rectangle of solid pixels inside it [ix0, ix1) x [iy0, iy1) (empty: none found): drawn at its own size
		// with a solid tint, what is under it there can't show
		int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
		// drawn at another size: what a scaled draw samples depends only on its size and where its first pixel's
		// centre falls in the texture (the sub-pixel phase), so a draw seen again at a size and phase (a tile at rest,
		// or moving by whole pixels) keeps its samples and is copied from then on. The last few, most recent first;
		// an entry with no samples was seen once
		struct Scaled
		{
			double phX, phY; float w, h; int bw, bh;
			uint64_t frame;	// the frame it was first seen in (a draw seen in more tiles of one frame isn't seen again)
			std::shared_ptr<SoftTex> tex;
			bool same(const Scaled& o) const { return phX == o.phX && phY == o.phY && w == o.w && h == o.h && bw == o.bw && bh == o.bh; }
		};
		std::vector<Scaled> scaled;
		// a smooth RGBA texture's rows blended down to a draw's rows (each texel column's two rows by the row's
		// fraction, channels in 32-bit lanes: red and blue, then alpha and green), for the last height and vertical
		// phase it was drawn at (the last two: the shelf draws its tiles at rest and the selected one, growing): a draw
		// moving sideways only blends across columns
		struct Rows { double phY = -1; float h = -1; int rows = 0; std::vector<uint64_t> lanes; };
		Rows vRows[2];
	};

	class SoftBackend : public rnds::Backend
	{
	public:
		SoftBackend(int w, int h);
		rnds::TexPtr uploadXRGB(std::vector<uint32_t>&& px, int w, int h) override;
		// the canvas the menu draws in (device px; 4:3), the same for both screens
		int width() const { return DW; }
		int height() const { return DH; }
		// each screen its own size (the AYN Thor's 1920x1080 top and 1240x1080 bottom): the canvas is staged in it,
		// as large as fits and centred, and the menu's backgrounds fill the rest (stageArea). The screens' contents go
		// (all of it is drawn again). Equal to the canvas: as before
		void setScreens(int w0, int h0, int w1, int h1);
		int screenWidth(int s) const { return SW[s]; }
		int screenHeight(int s) const { return SH[s]; }
		bool staged(int s) const { return !ident[s]; }
		bool stageArea(float& x, float& y, float& w, float& h) const override;
		float stageScale() const override { return ident[cur] ? 1.0f : sk[cur]; }
		// a rectangle in the backend's units (the canvas's) on screen s, in its px (the stage's fit)
		void toScreen(int s, float& x, float& y, float& w, float& h) const
		{
			if (ident[s]) return;
			x = sx[s] + x * sk[s]; y = sy[s] + y * sk[s]; w *= sk[s]; h *= sk[s];
		}
		// a point of screen s (its px) in the canvas; false outside the stage
		bool screenToCanvas(int s, float px, float py, float& x, float& y) const;
		// the composed screen, 0xXXRRGGBB rows of screenWidth(screen) words
		const uint32_t* pixels(int screen) const { flushCanvas(screen); return scr[screen].data(); }
		// the part touched since the last call (empty: none); clears the mark
		Damage takeDamage(int screen) { flushCanvas(screen); Damage d = dmg[screen]; dmg[screen] = Damage(); return d; }
		// everything again (new scanout buffers): the next frame is drawn in full
		// (the background copy goes too: it is another screen's draws now - a game's panel, 2026-11-03)
		void invalidate() { for (int s = 0; s < 2; s++) { dmg[s] = { 0, 0, SW[s], SH[s] }; last[s].clear(); full[s] = true; dropBase(s); } }
		// a game is starting: every texture's blended rows and scaled samples let go, the screens' too (made again when
		// drawn scaled again). Kept up to eight screens' worth for quick redraws - 36 MB at the AYN Thor's canvas after a
		// game's return - they were held for the length of every game after it (docs/THOR-QOL-PERF-2026-12.md Q6)
		void letGoKept();
		// a screen's pixels to draw on directly (the boot animation): all of it counts as changed, and the engine's
		// next frame is drawn over all of it
		// (a staged screen: a canvas-sized buffer, fitted onto the screen when the frame is taken)
		uint32_t* canvas(int screen)
		{
			dmg[screen] = { 0, 0, SW[screen], SH[screen] }; last[screen].clear(); full[screen] = true; dropBase(screen);
			if (ident[screen]) return scr[screen].data();
			cbuf[screen].assign((size_t)DW * DH, 0xff000000u);
			cdirty[screen] = true;
			return cbuf[screen].data();
		}

		// a screen's own pixels at its own size to draw on directly (a fade over what was drawn there): all of it counts
		// as changed, and the engine's next frame is drawn over all of it
		uint32_t* screenPixels(int screen)
		{
			flushCanvas(screen);
			dmg[screen] = { 0, 0, SW[screen], SH[screen] }; last[screen].clear(); full[screen] = true; dropBase(screen);
			return scr[screen].data();
		}

		// screenPixels, but nothing counted as changed until damage() says what was (an animation drawing a part)
		uint32_t* screenPixelsRaw(int screen)
		{
			flushCanvas(screen);
			last[screen].clear(); full[screen] = true; dropBase(screen);
			return scr[screen].data();
		}
		void damage(int screen, const Damage& d) { dmg[screen].add(d); }

		// (touches nothing of the backend's but the new texture: callable from the picture workers)
		rnds::TexPtr upload(const rnds::Bitmap& b, bool smooth) override;
		void draw(const rnds::TexPtr& t, float x, float y, float w, float h, const rnds::Color& tint) override;
		void fill(float x, float y, float w, float h, const rnds::Color& c) override;
		void pushClip(float x, float y, float w, float h) override;
		void popClip() override;
		void beginScreen(int screen) override;
		void endScreen() override;
		bool replay(int screen, const rnds::TexPtr& from, const rnds::TexPtr& to) override;

		// drawn over every screen just before it ends (the menu's notices), so it is part of the screen's draw list
		std::function<void(int screen)> overlay;
		// E10, the engine-drawn pages when untouched (the OLED panels' burn-in): each screen's brightness, 1 as drawn.
		// Under 1, black at 1 - dim over the whole screen, under the overlay (a notice stays bright). The host sets it
		// for a frame of Settings and puts it back to 1
		float dim[2] = { 1, 1 };

		// screens drawn this frame whose draw list matched the previous frame's (left as they were)
		int skipped = 0;
		// what the backend's own buffers hold (bytes): the screens, the canvas copies, the backgrounds' copies
		size_t bufferBytes() const;
		// pixels redrawn (the changed rectangles' area), for the benchmark
		uint64_t redrawn = 0;
		// time spent composing the screens (endScreen), ms, for the benchmark
		double composeMs = 0;
		// frames composed with a video's layer, and the layers made (videobench)
		uint64_t layerFrames = 0, layerBuilds = 0;

	private:
		// a screen's draws are recorded and only run at endScreen. The list is compared with the last frame's, draw by
		// draw (each with the rectangle it can touch, its clip resolved): the same draws over the same (immutable)
		// textures in the same order draw the same pixels, so only the rectangles of the draws that came, went or
		// changed are cleared and drawn again, with every draw that touches them clipped to them
		struct Cmd
		{
			enum Op { DRAW, FILL, PUSH, POP } op;
			rnds::TexPtr tex;	// held, so its address can't be reused by a new texture while it is compared
			float x, y, w, h;
			float c[4];
		};
		struct Clip { int x0, y0, x1, y1; };
		struct Item
		{
			Cmd c;
			Clip box;	// the pixels it can touch: its rectangle in its clip
			Clip opq;	// the pixels it covers with solid colour (nothing under them shows; empty: none). Not compared
			bool operator==(const Item& o) const
			{
				return c.op == o.c.op && c.tex == o.c.tex && c.x == o.c.x && c.y == o.c.y && c.w == o.c.w && c.h == o.c.h &&
					!memcmp(c.c, o.c.c, sizeof c.c) && box.x0 == o.box.x0 && box.y0 == o.box.y0 && box.x1 == o.box.x1 && box.y1 == o.box.y1;
			}
		};
		std::vector<Cmd> rec[2];
		std::vector<Cmd> drawn[2];	// the last frame's draws before the overlay's (what replay draws again)
		// the screen's last frame drawn by its owner (not replayed) was the one before it but for videos' frames: the
		// draws had settled (a fade, a picture still loading, a hook that changed while the frame was laid out: not yet)
		bool settled[2] = { false, false };
		bool replaying = false;
		std::vector<Item> items, last[2];
		std::vector<uint8_t> dirty;	// the tiles to draw again (TW x TH pixels each, rows of tilesX)
		int tilesX = 0, tilesY = 0;
		static const int TW = 64, TH = 32;
		bool full[2] = { true, true };
		void resolve();
		Clip bounds(const Cmd& c, const Clip& clip) const;
		void addDirty(const Clip& r);
		std::vector<Clip> tiles;	// the tiles to draw this frame
		std::mutex scaledLock;		// (a scaled draw keeps its samples on its texture, and uses colA ... below)
		// (clear: what a pixel starts from when no draw covers it: black on a screen, nothing in a layer)
		// (layerTop: the list's last draw is a video's layer, see Layer)
		void composeTile(const Clip& t, uint32_t* px, const std::vector<Item>& list, size_t n, size_t fromBase, uint32_t clear = 0xff000000u, bool layerTop = false);
		void layerOver(const SoftTex* l, int lx, int ly, const SoftTex* v, int vx, int vy, const Clip& t);
		// a screen's first n draws composed (the background under what moves), kept while its list starts with them
		struct Base { std::vector<uint32_t> px; std::vector<Item> items; size_t n = 0; uint64_t built = 0; size_t hist[8] = {}; unsigned histAt = 0; };
		Base base[2];
		void updateBase(const std::vector<Item>& old);
		// the layer over a video: everything drawn after a video's frame (the draws that stay the same while its frames
		// come), composed once over nothing into one premultiplied picture. While the list ends with those draws and only
		// the frame under them changed, a tile is drawn as the draws up to the frame, then that picture: one blend a
		// pixel instead of one a draw (the Thor's top screen: a full-screen video under a gradient, the cover and its
		// shadow, the texts; every frame of the video composed the whole screen through all of them). Made once the
		// same draws have stayed over the frames for two frames; dropped when they change
		struct Layer { std::shared_ptr<SoftTex> tex; std::vector<Item> items; Item item; int streak = 0; };
		Layer layer[2];
		std::vector<Item> comp;	// the draws composed this frame when the layer stands in for its draws
		bool overVideo(const std::vector<Item>& old, size_t fromBase);
		void buildLayer(size_t from);
		void dropLayer(int s) { layer[s].tex.reset(); layer[s].items.clear(); layer[s].item.c.tex.reset(); }
		void dropBase(int s) { base[s].n = 0; base[s].items.clear(); dropLayer(s); }
		// the blended rows and scaled samples of the textures no screen's draw list has held for a few frames let go
		// (kept on every texture ever scaled, they were most of the menu's memory: 108 MB of rows on the RG DS Plus' Pixel
		// shelf after 200 games, 2026-11-18); made again when such a texture is drawn scaled again
		void letGoOffScreen();
		void keep(SoftTex* t);
		uint32_t* tgt = nullptr;	// the pixels drawn on (the screen's, or its background's)
		Clip opaqueBox(const Item& it) const;
		uint64_t frameNo = 0;
		const uint64_t* vertical(SoftTex* t, float y, float h, int64_t stepY, int by0, int by1);
		void columns(const SoftTex* t, float x, int64_t stepX, int bx0, int x0, int n);
		void sample(const SoftTex* t, float x, float y, float w, float h, int x0, int y0, int x1, int y1, uint32_t* px, uint8_t* a8, int stride);
		void blitRuns(const SoftTex* t, int bx0, int by0, int x0, int y0, int x1, int y1, uint32_t tr, uint32_t tg, uint32_t tb, uint32_t ta, uint32_t tintWord);
		void doDraw(SoftTex* t, float x, float y, float w, float h, const rnds::Color& tint, const Clip& cl);
		void doFill(float x, float y, float w, float h, const rnds::Color& c, const Clip& cl);
		int W, H, cur = 0;	// (W, H: the current screen's size, while it is drawn)
		int DW, DH, SW[2], SH[2];
		bool ident[2] = { true, true };
		float sk[2] = { 1, 1 }, sx[2] = { 0, 0 }, sy[2] = { 0, 0 };	// the stage: screen = canvas * sk + (sx, sy)
		std::vector<uint32_t> cbuf[2];
		mutable bool cdirty[2] = { false, false };
		void flushCanvas(int s) const;	// (the screen's pixels and damage are its cache: mutable)
		mutable std::vector<uint32_t> scr[2];
		mutable Damage dmg[2];
		std::vector<Clip> clips;
		std::vector<int> colA, colB;	// a scaled draw's source columns (and their blend) for each pixel of a row
		std::vector<uint32_t> colF;
		void touch(const Clip& r) { dmg[cur].add({ r.x0, r.y0, r.x1, r.y1 }); }
	};
}

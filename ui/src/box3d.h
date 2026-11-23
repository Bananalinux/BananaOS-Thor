#pragma once
// A game's box in 3D, made from its 2D front cover: a model of the retail case its system's games came in, in its region's
// edition (a black American DS case, a clear deeper European one; a DVD-size keep case in its plastic's colour; a CD jewel
// case with its ribbed hinge strip; a cardboard box of the edition's shape), the cover laid on its front, its spine printed
// as that system's are (the system's band and name where real ones have them, the ground the cover's colour or the
// system's own, the game's title along it), lit as a product shot (the clear sleeve's sheen, satin plastic, laminated
// card) and seen a little from the side. Ray-marched in software once per game, size and angle (the layout keeps the
// picture with its other pictures); no model files, only the measures in box3d.cpp's SPECS (with their sources).
// A ready-made 3D render (ScreenScraper's "box-3D", LaunchBox's "Box - 3D": a box on a transparent background) is drawn
// as it is instead (isRenderedBox).
#include "../rnds/RndsRaster.h"
#include <string>

namespace banana
{
	struct BoxPose
	{
		float yaw = 22;		// degrees, turned to the right: its spine (left side) shows
		float pitch = 5;	// degrees, tipped back: its top edge shows
		float light = 1;	// the shine's strength (0: matte, 1: the studio's, 2: twice)
		float scale = 0;	// px a millimetre (0: as large as fits the picture's box): poses of one box at one size
	};
	// where a box landed in its picture: its px a millimetre, the picture's px of its centre (the model's origin) and its
	// size (px), and what it is (its measures in millimetres; kind 0 a keep case, 1 a CD jewel case, 2 a cardboard box;
	// its plastic)
	struct BoxPlace
	{
		float scale = 0, cx = 0, cy = 0;
		int w = 0, h = 0;
		float W = 0, H = 0, D = 0;
		int kind = 0;
		uint32_t plastic = 0;
	};
	// a keep case's spine-side corners' radius, a share of its depth (the launch animation's tray has the same outline)
	constexpr float BOX_SPINE_R = 0.3f;
	// what is printed along the spine: the game's title, in the font file given ("" either: no title)
	struct BoxPrint
	{
		std::string title, font;
	};
	// the case a system's games came in ("ds", "ps2", "psx", "card-snes"... see box3d.cpp), or "" (no box: the theme's 2D
	// cover instead). artAspect (width / height of the cover, 0 not known): a cover far from the case's shape (a US SNES
	// cover on a portrait case) gets a cardboard box of its own shape instead of being cut. region ("na", "eu", "jp":
	// boxRegionOf; "" the system's own, else the cover's shape for a cardboard box): that edition's case where it differs,
	// as "<shape>@<region>" ("ds@eu": the clear European DS case)
	std::string boxShapeFor(const std::string& system, float artAspect, const std::string& region = "");
	// the front of the box a system's games came in, width / height (its own edition, no region: one figure for a whole
	// list of that system's games); 0 for a system with no box known. A theme sizes a list's tiles by it, so they are
	// one size whatever each cover's shape
	float boxFrontAspect(const std::string& system);
	// a shape without its region ("ds@eu": "ds")
	std::string boxBaseShape(const std::string& shape);
	// the box with the cover on its front, fitted into w x h (its size: contained, the picture as small as the box allows),
	// straight alpha; empty for an unknown shape or no art
	// (place: where the box landed in it, when not null; print: the spine's title)
	rnds::Bitmap renderBox(const std::string& shape, const rnds::Bitmap& art, const BoxPose& pose, int w, int h, BoxPlace* place = nullptr,
		const BoxPrint* print = nullptr);
	// the same place worked out without the picture (artW x artH: the cover's size); false for an unknown shape
	bool placeBox(const std::string& shape, int artW, int artH, const BoxPose& pose, int w, int h, BoxPlace& place);
	// a picture that already is a 3D box: transparent in all four corners
	bool isRenderedBox(const rnds::Bitmap& art);
	// the region a game's file name names (its last part's No-Intro / Redump tags, "(USA, Europe)": the first one; or
	// GoodTools' "(U)"): "na" (North America, Brazil), "eu" (Europe, Australia), "jp" (Japan), "" none or another
	std::string boxRegionOf(const std::string& fileName);
}

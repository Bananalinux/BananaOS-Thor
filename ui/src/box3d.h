#pragma once
// A game's box in 3D, made from its 2D front cover: a model of the case its system's games came in (a DS case, a DVD-style
// keep case, a CD jewel case, a cardboard box...), the cover laid on its front, its spine printed as a real one is (one
// flat colour taken from the cover's spine-side edge, the system's name in a band at its top, the game's title along
// it), its other sides plain plastic or plain printed card, lit and seen a little from the side. Ray-marched in software once per game, size and angle (the
// layout keeps the picture with its other pictures); no model files, only the shapes' measures below.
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
	// the case a system's games came in ("ds", "keep", "jewel", "card"... see box3d.cpp), or "" (no box: the theme's 2D
	// cover instead). artAspect (width / height of the cover, 0 not known): a cover far from the case's shape (a US SNES
	// cover on a portrait case) gets a cardboard box of its own shape instead of being cut
	std::string boxShapeFor(const std::string& system, float artAspect);
	// the box with the cover on its front, fitted into w x h (its size: contained, the picture as small as the box allows),
	// straight alpha; empty for an unknown shape or no art
	// (place: where the box landed in it, when not null; print: the spine's title)
	rnds::Bitmap renderBox(const std::string& shape, const rnds::Bitmap& art, const BoxPose& pose, int w, int h, BoxPlace* place = nullptr,
		const BoxPrint* print = nullptr);
	// the same place worked out without the picture (artW x artH: the cover's size); false for an unknown shape
	bool placeBox(const std::string& shape, int artW, int artH, const BoxPose& pose, int w, int h, BoxPlace& place);
	// a picture that already is a 3D box: transparent in all four corners
	bool isRenderedBox(const rnds::Bitmap& art);
}

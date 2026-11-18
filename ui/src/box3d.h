#pragma once
// A game's box in 3D, made from its 2D front cover: a model of the case its system's games came in (a DS case, a DVD-style
// keep case, a CD jewel case, a cardboard box...), the cover laid on its front, its spine and edges coloured from the
// cover's own edges, lit and seen a little from the side. Ray-marched in software once per game, size and angle (the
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
	};
	// the case a system's games came in ("ds", "keep", "jewel", "card"... see box3d.cpp), or "" (no box: the theme's 2D
	// cover instead). artAspect (width / height of the cover, 0 not known): a cover far from the case's shape (a US SNES
	// cover on a portrait case) gets a cardboard box of its own shape instead of being cut
	std::string boxShapeFor(const std::string& system, float artAspect);
	// the box with the cover on its front, fitted into w x h (its size: contained, the picture as small as the box allows),
	// straight alpha; empty for an unknown shape or no art
	rnds::Bitmap renderBox(const std::string& shape, const rnds::Bitmap& art, const BoxPose& pose, int w, int h);
	// a picture that already is a 3D box: transparent in all four corners
	bool isRenderedBox(const rnds::Bitmap& art);
}

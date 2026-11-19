#pragma once
// banana-ui: when a compositor's window must be handed the whole screen, not only the frame's changed part (kms_sdl.cpp).
// A window's surface that is new (the compositor resized the window - a background app took its fullscreen and gave it
// back - or the toolkit made it again) holds nothing of the menu: memory handed back from somewhere else, on the AYN Thor
// a stale frame of Discord's left in the menu's top screen after Hide (2026-11-19). The present after it is whole, and so
// are the next few after an expose, a size change or the menu's wake from under an app (soon): the toolkit may make the
// surface again a frame later than the event says.
#include <algorithm>

namespace banana
{
	struct PresentFull
	{
		const void* surf = nullptr;	// (the surface the last present went to)
		int force = 0;				// (whole presents still owed)
		void soon(int frames = 3) { force = std::max(force, frames); }
		// a present to surface sf: true when it must be the whole screen
		bool take(const void* sf)
		{
			const bool whole = sf != surf || force > 0;
			surf = sf;
			if (force > 0) force--;
			return whole;
		}
	};
}

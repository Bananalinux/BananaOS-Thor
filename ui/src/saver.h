#pragma once
// banana-ui: what a press or touch does while the screensaver is up (main.cpp's input handler), in the menu and over
// a game held under it (the Home menu: the OLED panels would keep the frozen menu otherwise; stream A, A8).
namespace banana
{
	struct SaverInput { bool wake = false, swallow = false; };
	// saverOn: the saver is up; down: a press or a touch's start; homeKey: the Home button; held: a game waits under
	// the menu. A press or touch wakes the menu and goes no further, but the Home button over a held game wakes it and
	// goes on to its own job (the game back), so one press does what the player meant
	inline SaverInput saverInput(bool saverOn, bool down, bool homeKey, bool held)
	{
		SaverInput r;
		r.wake = saverOn && down;
		r.swallow = saverOn && !(held && homeKey && down);
		return r;
	}
}

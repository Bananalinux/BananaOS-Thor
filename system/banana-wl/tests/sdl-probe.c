/* sdl-probe: an SDL2 window that runs its event loop for a while and says it came through (system/tests/banana-wl-test.sh).
 *
 *   sdl-probe <title> [<milliseconds>]
 * Opens a full-screen SDL window (the Wayland video driver, as banana-ui under banana-wl), pumps SDL's events for
 * <milliseconds> (1500 by default), prints
 *   sdl <title> ok keyboard-focus=<0|1>
 * and ends with status 0. SDL 2.30 crashes in xkb_state_update_mask on a wl_keyboard enter or modifiers that comes
 * before a keymap (a compositor advertising a keyboard it has none of): then there is no line and the status is a signal.
 * Built by the test where SDL2's development files are installed (pkg-config sdl2).
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
	const char *title = argc > 1 ? argv[1] : "sdl-probe";
	Uint32 ms = argc > 2 ? (Uint32)atoi(argv[2]) : 1500;
	if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "sdl-probe: %s\n", SDL_GetError()); return 2; }
	SDL_Window *w = SDL_CreateWindow(title, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 640, 480,
					 SDL_WINDOW_FULLSCREEN_DESKTOP);
	if (!w) { fprintf(stderr, "sdl-probe: %s\n", SDL_GetError()); SDL_Quit(); return 2; }
	SDL_Surface *s = SDL_GetWindowSurface(w);
	Uint32 end = SDL_GetTicks() + ms;
	while (!SDL_TICKS_PASSED(SDL_GetTicks(), end)) {
		SDL_Event e;
		while (SDL_PollEvent(&e)) {}
		if (s) { SDL_FillRect(s, NULL, SDL_MapRGB(s->format, 0x40, 0x80, 0xc0)); SDL_UpdateWindowSurface(w); }
		SDL_Delay(20);
	}
	printf("sdl %s ok keyboard-focus=%d\n", title, SDL_GetKeyboardFocus() == w);
	fflush(stdout);
	SDL_DestroyWindow(w);
	SDL_Quit();
	return 0;
}

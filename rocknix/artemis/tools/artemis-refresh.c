// SPDX-License-Identifier: MIT
// artemis-refresh: an OLED panel refresh for the AYN Thor's two screens (BananaOS' Artemis). Moving colour noise over a
// slowly turning hue, full screen on both outputs, for a few seconds: every subpixel lit and dark in turn, nothing
// still, so a long stream's or menu's static parts even out. Smooth colours, no hard flashes.
// Its windows are "Artemis Refresh" (the top screen) and "Artemis Refresh Bottom" (ROCKNIX's sway moves "...Bottom"
// windows to the bottom screen); run-artemis makes both full screen.
//   artemis-refresh [seconds, default 10]
#include <SDL.h>

#include <stdio.h>
#include <stdlib.h>

static Uint32 seed = 0x9e3779b9u;

static void draw(SDL_Renderer* r, int w, int h, Uint32 now, int salt)
{
    float hue = (now % 4000) / 4000.0f * 6.0f;
    int cell = 40;
    seed ^= (Uint32)salt * 2654435761u;
    for (int y = 0; y < h; y += cell) {
        for (int x = 0; x < w; x += cell) {
            seed = seed * 1664525u + 1013904223u;
            float hh = hue + ((seed >> 24) & 0xff) / 255.0f * 2.0f;
            float f = hh - (int)hh;
            int k = ((int)hh) % 6;
            Uint8 v = (Uint8)(80 + ((seed >> 8) & 0x7f)), a = (Uint8)(v * (1 - f)), b = (Uint8)(v * f);
            Uint8 rgb[6][3] = {{v, b, 0}, {a, v, 0}, {0, v, b}, {0, a, v}, {b, 0, v}, {v, 0, a}};
            SDL_SetRenderDrawColor(r, rgb[k][0], rgb[k][1], rgb[k][2], 255);
            SDL_Rect rc = {x, y, cell, cell};
            SDL_RenderFillRect(r, &rc);
        }
    }
    SDL_RenderPresent(r);
}

int main(int argc, char** argv)
{
    int secs = argc > 1 ? atoi(argv[1]) : 10;
    if (secs <= 0 || secs > 120) {
        secs = 10;
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "artemis-refresh: %s\n", SDL_GetError());
        return 1;
    }
    const char* titles[2] = {"Artemis Refresh", "Artemis Refresh Bottom"};
    SDL_Window* win[2];
    SDL_Renderer* ren[2];
    for (int i = 0; i < 2; i++) {
        win[i] = SDL_CreateWindow(titles[i], SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1280, 720,
                                  SDL_WINDOW_FULLSCREEN_DESKTOP);
        ren[i] = win[i] ? SDL_CreateRenderer(win[i], -1, SDL_RENDERER_SOFTWARE) : NULL;
        if (!ren[i]) {
            fprintf(stderr, "artemis-refresh: %s\n", SDL_GetError());
            return 1;
        }
    }
    fprintf(stderr, "artemis-refresh: %d s on both screens\n", secs);
    Uint32 start = SDL_GetTicks();
    while (SDL_GetTicks() - start < (Uint32)secs * 1000) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                secs = 0;
            }
        }
        Uint32 now = SDL_GetTicks();
        for (int i = 0; i < 2; i++) {
            int w, h;
            SDL_GetWindowSize(win[i], &w, &h);
            draw(ren[i], w, h, now, i + 1);
        }
        SDL_Delay(30);
    }
    for (int i = 0; i < 2; i++) {
        SDL_DestroyRenderer(ren[i]);
        SDL_DestroyWindow(win[i]);
    }
    SDL_Quit();
    fprintf(stderr, "artemis-refresh: done\n");
    return 0;
}

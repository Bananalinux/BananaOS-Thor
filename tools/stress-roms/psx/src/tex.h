/* psxstress - procedural texture pages. GPL-3.0. */
#ifndef TEX_H
#define TEX_H
#include "psx.h"

enum { T_NOISE, T_LINE, T_STRIPE, T_PAINT, T_WINDOWS, T_TIRE, T_TREE, T_MOUNT, T_RADIAL, T_BRICK, T_CHECKER,
       T_WATER, T_CHAR, T_SMOKE };
struct tilespec { u8 kind, param; u16 c0, c1; };
#define C555(r, g, b) ((u16)(((r) >> 3) | (((g) >> 3) << 5) | (((b) >> 3) << 10)))

extern u8 tex_page[256 * 256 / 2];
void tex_build(const struct tilespec spec[16], int page_x, int clut_x, int clut_y);
u16 *tex_clut_row(int tile);

#endif

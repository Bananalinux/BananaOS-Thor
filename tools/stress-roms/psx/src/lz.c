/* psxstress - incremental LZSS decoder: the CPU side of streaming data from disc (decompress as it arrives).
   Format (own, written by build.py): a flag byte per 8 tokens, LSB first; 1 = literal byte,
   0 = match: b0, b1 -> offset ((b1 & 0xF0) << 4 | b0) + 1, length (b1 & 15) + 3. GPL-3.0. */
#include "stress.h"

u8 lz_out[128 * 1024] __attribute__((aligned(4)));
static u32 sp, dp, flags, nbits, h;

void lz_reset(void) { sp = dp = 0; nbits = 0; h = 0; }

void lz_run(u32 bytes)
{
	const u8 *src = lz_blob;
	u8 *out = lz_out;
	u32 end = dp + bytes;
	while (dp < end) {
		if (dp >= lz_blob_out_size) {             /* the "file" is done: hash it, start the next pass */
			h = hmix(h, dp);
			end -= dp;
			sp = dp = 0; nbits = 0;
			continue;
		}
		if (!nbits) { flags = src[sp++]; nbits = 8; }
		if (flags & 1) {
			out[dp++] = src[sp++];
		} else {
			u32 b0 = src[sp], b1 = src[sp + 1];
			sp += 2;
			u32 off = (((b1 & 0xF0) << 4) | b0) + 1, len = (b1 & 15) + 3;
			u8 *d = out + dp, *s = d - off;
			dp += len;
			while (len--) *d++ = *s++;
		}
		flags >>= 1; nbits--;
		if ((dp & 255) < 4) h = hmix(h, out[dp - 1] | dp << 8);
	}
}

u32 lz_hash(void) { return h; }

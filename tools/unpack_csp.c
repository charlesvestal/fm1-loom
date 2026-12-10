/* SPDX-License-Identifier: MPL-2.0 */
/* A packed card file (CSP1, DDPCM 4-bit: tools/pack_csp.c) back to int16 samples, for tools/sfz_pack.py --mono on
 * files already packed (the stereo folded to mono there).
 *   unpack_csp < file.csp > int16 samples (interleaved as packed); its header (512 bytes) on stderr, as is */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static const int16_t cs_dd4_lut[64][16] = {
#include "lut.inc"
};
static int c16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static void dec(const uint8_t *in, int16_t *o, int step)   /* (as cstream.c cs_dd4_dec) */
{
    int s1 = (int16_t)(in[0] | in[1] << 8), s2 = s1;
    const int16_t *m = cs_dd4_lut[((s1 << 3) & 0x38) | (in[2] >> 5)];
    const int pr = in[2] >> 4 & 1;
    int code = in[2] & 15;
    o[0] = (int16_t)s1;
    for (int k = 1; k < 32; k++) {
        if (k >= 2)
            code = k & 1 ? in[2 + (k >> 1)] & 15 : in[2 + (k >> 1)] >> 4;
        const int p = pr ? 2 * s1 - s2 : s1;
        s2 = s1;
        s1 = c16(p + m[code]);
        o[k * step] = (int16_t)s1;
    }
}
int main(void)
{
    uint8_t h[512], sec[512];
    if (fread(h, 1, 512, stdin) != 512 || memcmp(h, "CSP1", 4) || h[4] != 3)
        return 1;
    const int ch = h[5];
    const uint32_t n = (uint32_t)h[12] | (uint32_t)h[13] << 8 | (uint32_t)h[14] << 16 | (uint32_t)h[15] << 24,
                   fps = ch == 1 ? 896u : 448u;
    fwrite(h, 1, 512, stderr);
    int16_t blk[64];
    for (uint32_t f0 = 0; f0 < n && fread(sec, 1, 512, stdin) == 512; f0 += fps)
        for (uint32_t j = 0; j < fps && f0 + j < n; j += 32) {
            for (int c = 0; c < ch; c++)
                dec(sec + ((j >> 5) * (uint32_t)ch + (uint32_t)c) * 18u, blk + c, ch);
            const uint32_t k = n - f0 - j < 32 ? n - f0 - j : 32;
            fwrite(blk, 2, k * (uint32_t)ch, stdout);
        }
    return 0;
}

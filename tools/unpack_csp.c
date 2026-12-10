/* SPDX-License-Identifier: MPL-2.0 */
/* A packed card file (CSP1, fm1-base cdd.h: tools/pack_csp.c) back to int16 samples, for tools/sfz_pack.py --mono on
 * files already packed (the stereo folded to mono there).
 *   unpack_csp < file.csp > int16 samples (interleaved as packed); its header (512 bytes) on stderr, as is
 * Built with -I base/lib/cards. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "cdd.h"
int main(void)
{
    uint8_t h[512], sec[512];
    if (fread(h, 1, 512, stdin) != 512 || memcmp(h, "CSP1", 4) || h[4] != 3 || h[7] != 1)
        return 1;
    const int ch = h[5];
    const uint32_t n = (uint32_t)h[12] | (uint32_t)h[13] << 8 | (uint32_t)h[14] << 16 | (uint32_t)h[15] << 24,
                   fps = ch == 1 ? 896u : 448u;
    if (ch != 1 && ch != 2)
        return 1;
    fwrite(h, 1, 512, stderr);
    int16_t blk[64], pv[64], o[64];
    for (uint32_t f0 = 0; f0 < n && fread(sec, 1, 512, stdin) == 512; f0 += fps)
        for (uint32_t j = 0; j < fps && f0 + j < n; j += 32) {
            cdd_sector_block(sec, j, ch, blk, j ? pv : 0);
            memcpy(pv, blk, sizeof blk);
            const uint32_t k = n - f0 - j < 32 ? n - f0 - j : 32;
            for (uint32_t i = 0; i < k; i++)
                for (int c = 0; c < ch; c++)
                    o[i * (uint32_t)ch + (uint32_t)c] = blk[2 * i + (uint32_t)c];
            fwrite(o, 2, k * (uint32_t)ch, stdout);
        }
    return 0;
}

/* SPDX-License-Identifier: MPL-2.0 */
/* A sample as fm1-base's packed card file (CSP1, cdd.h's 4-bit DPCM: base/lib/cards card.c cs_pack_begin, the same header
 * and sectors), for files the card build reads packed from the start (tools/factory_files.py: the 909 cymbals).
 *   pack_csp RATE ROOT [CH [LS LE]] < int16 samples (CH 1 or 2, interleaved) > file.csp   (LS LE: its loop, frames;
 *   none: no loop)
 * Built on the computer by factory_files.py and sfz_pack.py, with fm1-base's own encoder (dd4enc.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cstream.h"
#include "dd4enc.c"

int main(int argc, char **argv)
{
    static int16_t x[1 << 25];                        /* (6 minutes of stereo at 44.1 kHz) */
    uint8_t o[512];
    if (argc != 3 && argc != 4 && argc != 6)
        return 2;
    const uint32_t rate = (uint32_t)atoi(argv[1]), root = (uint32_t)atoi(argv[2]);
    const int ch = argc > 3 ? atoi(argv[3]) : 1;
    const uint32_t ls = argc > 5 ? (uint32_t)atoi(argv[4]) : 0, le = argc > 5 ? (uint32_t)atoi(argv[5]) : 0;
    if (ch != 1 && ch != 2)
        return 2;
    const uint32_t n = (uint32_t)fread(x, 2, sizeof x / 2, stdin) / (uint32_t)ch, per = CS_DD4_FPS(ch);
    memset(o, 0, sizeof o);
    memcpy(o, "CSP1", 4);
    o[4] = 3;                                         /* CSP_DD4 */
    o[5] = (uint8_t)ch;
    o[6] = (uint8_t)root;
    o[7] = 1;                                         /* (the format's version) */
    for (int i = 0; i < 4; i++) {
        o[8 + i] = (uint8_t)(rate >> (8 * i));
        o[12 + i] = (uint8_t)(n >> (8 * i));
        o[16 + i] = (uint8_t)(ls >> (8 * i));         /* (ls = le: no loop) */
        o[20 + i] = (uint8_t)(le >> (8 * i));
    }
    fwrite(o, 1, 512, stdout);
    for (uint32_t f0 = 0; f0 < n; f0 += per) {
        cs_dd_put(x + f0 * (uint32_t)ch, n - f0 < per ? n - f0 : per, ch, o);
        fwrite(o, 1, 512, stdout);
    }
    return 0;
}

/* SPDX-License-Identifier: MPL-2.0 */
/* A sample as fm1-base's packed card file (CSP1, DDPCM 4-bit: base/lib/cards card.c cs_pack_begin, the same header
 * and sectors), for files the card build reads packed from the start (tools/factory_files.py: the 909 cymbals).
 *   pack_csp RATE ROOT < int16 mono samples > file.csp
 * Built on the computer by factory_files.py, with fm1-base's own encoder (dd4enc.c) and its table (lut.inc, taken from
 * cstream.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cstream.h"
const int16_t cs_dd4_lut[64][16] = {
#include "lut.inc"
};
#include "dd4enc.c"

int main(int argc, char **argv)
{
    static int16_t x[1 << 22];
    uint8_t o[512];
    if (argc != 3)
        return 2;
    const uint32_t rate = (uint32_t)atoi(argv[1]), root = (uint32_t)atoi(argv[2]);
    const uint32_t n = (uint32_t)fread(x, 2, sizeof x / 2, stdin), per = CS_DD4_FPS(1);
    memset(o, 0, sizeof o);
    memcpy(o, "CSP1", 4);
    o[4] = 3;                                         /* CSP_DD4 */
    o[5] = 1;
    o[6] = (uint8_t)root;
    for (int i = 0; i < 4; i++) {
        o[8 + i] = (uint8_t)(rate >> (8 * i));
        o[12 + i] = (uint8_t)(n >> (8 * i));          /* (ls, le: 0, no loop) */
    }
    fwrite(o, 1, 512, stdout);
    for (uint32_t f0 = 0; f0 < n; f0 += per) {
        cs_dd_put(x + f0, n - f0 < per ? n - f0 : per, 1, o);
        fwrite(o, 1, 512, stdout);
    }
    return 0;
}

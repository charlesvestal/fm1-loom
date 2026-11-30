/* SPDX-License-Identifier: MPL-2.0 */
/* app/res.c against regions it may be given: this build's (tools/gen_res.py), none, an older version's without a
 * section, and damaged ones. Every section found lies inside the region. (On the FM-1 the platform already refuses a
 * region that is not this build's: fm1-base device/res.c checks its length and CRC.)
 *   res_test RES.BIN */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const uint8_t *region;
static uint32_t region_n;
static const uint8_t *plat_res(uint32_t *len)
{
    *len = region ? region_n : 0u;
    return region;
}
#include "../../app/res.c"
#include "wavetables.h"                             /* (WT: what the region must hold, byte for byte) */

static int fails;
static void check(const char *what, int ok)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
#define T_909 RES_TAG('N', '9', 'S', '1')
#define T_L RES_TAG('L', 'F', 'L', '1')
#define T_WT RES_TAG('W', 'T', 'B', '1')
static int inside(const uint8_t *p, uint32_t n) { return p >= region && n <= region_n && p <= region + region_n - n; }

int main(int argc, char **argv)
{
    static uint8_t full[1 << 17], b[1 << 17];
    uint32_t n, len, i;
    const uint8_t *p;
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
    if (!f) {
        printf("res_test RES.BIN\n");
        return 2;
    }
    n = (uint32_t)fread(full, 1, sizeof full, f);
    fclose(f);

    check("no region: nothing", !res_section(T_L, &len) && !len && !res_data(T_L, 1) && !res_samples(&len) && !len);
    region = full, region_n = n;
    p = res_section(T_L, &len);
    check("this build's region: the letters, inside it", p && len > 4000u && inside(p, len));
    check("  asked for as many bytes as it has, and for one more", res_data(T_L, len) == p && !res_data(T_L, len + 1u));
    p = res_samples(&len);
    check("  the 909 cymbals, inside it", p && len > 60000u && inside(p, len));

    p = res_section(T_WT, &len);
    check("  jacquard's wavetables, inside it, each byte the synth's own table", p && len == sizeof WT && inside(p, len) &&
          !memcmp(p, WT, sizeof WT));
    check("  asked for as many bytes as they are, and for one more", res_data(T_WT, sizeof WT) == p && !res_data(T_WT, sizeof WT + 1u));

    memcpy(b, full, n);                              /* an older version's: large type's three faces, no letters of L */
    region = b;
    for (i = 8; memcmp(b + i, "LFL1", 4); i += 12)
        ;
    memcpy(b + i, "LFT1", 4);
    check("a region without the letters: missing, the cymbals there", !res_data(T_L, 1) && res_samples(&len));

    memcpy(b, full, n);
    memset(b + i + 8, 0xFF, 4);                      /* the section's length past the region's end */
    check("a section too long: missing", !res_section(T_L, &len) && !len);
    memcpy(b, full, n);
    memset(b + i + 4, 0xFF, 4);                      /* its place past the end */
    check("a section past the end: missing", !res_section(T_L, &len));
    memcpy(b, full, n);
    b[0] ^= 1;
    check("another magic: nothing", !res_section(T_L, &len) && !res_samples(&len));
    memset(b, 0xFF, n);
    check("erased flash: nothing", !res_section(T_L, &len));
    memcpy(b, full, n);
    b[4] = b[5] = 0xFF;                              /* more sections than fit */
    check("a count past the end: nothing", !res_section(T_L, &len));
    for (region_n = 0, i = 1, memcpy(b, full, n); region_n < 64u; region_n++)   /* cut short anywhere in its head */
        if (res_section(T_L, &len))
            i = 0;
    check("cut short in its head: nothing", (int)i);
    printf(fails ? "res: %d FAILED\n" : "res: all ok\n", fails);
    return fails != 0;
}

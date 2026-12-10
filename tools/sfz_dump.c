/* SPDX-License-Identifier: MPL-2.0 */
/* An .sfz file's regions as the FM-1 reads them (app/sfz.c), one a line, for tools/sfz_pack.py: each region's numbers
 * as name=value, tab-separated, its sample's whole path last; then "sw N", the keyswitch the file starts on (-1 none).
 *   sfz_dump FILE.sfz */
#include <stdio.h>
#include "sfz.h"

static void on_region(void *u, const sfz_region_t *g, const char *path)
{
    (void)u;
    printf("lokey=%d\thikey=%d\tlovel=%d\thivel=%d\troot=%d\tloop=%d\ttrigger=%d\tseq_len=%d\tseq_pos=%d\tsw=%d\t"
           "cents=%d\tvolume=%g\toffset=%u\tls=%u\tle=%u\tamp_a=%g\tamp_d=%g\tamp_s=%g\tamp_r=%g\tveltrack=%g\tamp=%g\t"
           "cc1_amp=%g\tcc1_pitch=%g\tcc1_cut=%g\tfil=%d\tcutoff=%g\tres=%g\tfil_keytrack=%g\tfil_a=%g\tfil_d=%g\t"
           "fil_s=%g\tfil_r=%g\tfil_depth=%g\tplfo_hz=%g\tplfo_depth=%g\tplfo_delay=%g\talfo_hz=%g\talfo_depth=%g\t"
           "flfo_hz=%g\tflfo_depth=%g\tpan=%g\tpath=%s\n",
           g->lokey, g->hikey, g->lovel, g->hivel, g->root, g->loop, g->trigger, g->seq_len, g->seq_pos, g->sw_last,
           g->cents, (double)g->volume, (unsigned)g->offset, (unsigned)g->ls, (unsigned)g->le, (double)g->amp_a,
           (double)g->amp_d, (double)g->amp_s, (double)g->amp_r, (double)g->veltrack, (double)g->amp,
           (double)g->cc1_amp, (double)g->cc1_pitch, (double)g->cc1_cut, g->fil, (double)g->cutoff, (double)g->res,
           (double)g->fil_keytrack, (double)g->fil_a, (double)g->fil_d, (double)g->fil_s, (double)g->fil_r,
           (double)g->fil_depth, (double)g->plfo_hz, (double)g->plfo_depth, (double)g->plfo_delay,
           (double)g->alfo_hz, (double)g->alfo_depth, (double)g->flfo_hz, (double)g->flfo_depth, (double)g->pan, path);
}

int main(int argc, char **argv)
{
    static sfz_t p;
    char b[4096];
    size_t n;
    FILE *f;
    if (argc != 2 || !(f = fopen(argv[1], "rb")))
        return 2;
    sfz_begin(&p, argv[1], on_region, 0);
    while ((n = fread(b, 1, sizeof b, f)) > 0)
        sfz_feed(&p, b, (uint32_t)n);
    sfz_end(&p);
    fclose(f);
    printf("sw %d\n", p.sw_default);
    return 0;
}

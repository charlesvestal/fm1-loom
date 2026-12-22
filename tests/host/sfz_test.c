/* SPDX-License-Identifier: MPL-2.0 */
/* app/sfz.c: an SFZ file's regions, fed in blocks of every size (tests/host/sfz_test.sh) */
#include <stdio.h>
#include <string.h>
#include "../../app/sfz.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static sfz_region_t got[16];
static char gp[16][SFZ_PATH];
static int ng;
static void cb(void *u, const sfz_region_t *r, const char *path)
{
    (void)u;
    if (ng < 16) {
        got[ng] = *r;
        strcpy(gp[ng], path);
    }
    ng++;
}
static void run(const char *path, const char *text, uint32_t blk)
{
    static sfz_t p;
    ng = 0;
    sfz_begin(&p, path, cb, 0);
    for (uint32_t i = 0, n = (uint32_t)strlen(text); i < n; i += blk)
        sfz_feed(&p, text + i, n - i < blk ? n - i : blk);
    sfz_end(&p);
}

static const char *PIANO =
    "// a piano\r\n"
    "<control> default_path=samples\\ \n"
    "<global> ampeg_release=0.8 amp_veltrack=80 /* a block\n comment */ volume=-3\n"
    "<group> lovel=1 hivel=64 trigger=attack\n"
    "<region> sample=Piano C3 soft.wav lokey=c3 hikey=e3 pitch_keycenter=c3\n"
    "<region> sample=Piano F#3 soft.wav lokey=f3 hikey=a3 pitch_keycenter=f#3 tune=-12 loop_mode=loop_continuous loop_start=100 loop_end=5000\n"
    "<group> lovel=65 hivel=127 volume=0\n"
    "<region> sample=../shared/./hard.wav key=60 transpose=-1 tune=5\n"
    "<group> trigger=release\n"
    "<region> sample=rel.wav lokey=0 hikey=127\n"
    "<group> seq_length=2 sw_last=c1\n"
    "<region> seq_position=2 sample=rr2.wav amplitude_oncc1=50 cutoff_oncc1=1200 pitch_oncc1=-100\n"
    "<region>sample=last.wav key=db5";

int main(void)
{
    /* Keep signed tune and transpose independent across inherited scopes.
     * After a long line, a short filter must not pick up a stale pole count. */
    run("/samples/scoped.sfz",
        "<global> tune=-30\n"
        "<master> transpose=1\n"
        "<group> tune=-10\n"
        "<region> transpose=2 sample=a.wav\n"
        "<region> sample=b.wav\n"
        "<group> tune=-30\n"
        "<region> transpose=1 sample=c.wav\n"
        "<region> transpose=-1 tune=20 sample=d.wav\n"
        "<region> pitch=20 transpose=-1 sample=e.wav\n"
        "<region> transpose=2 tune=-15 transpose=1 sample=f.wav\n"
        "<group> sample=k.wav fil_type=hpf_2p\n"
        "<region>\n"
        "// 44444444444444444444\n"
        "fil_type=lpf\n"
        "<region> fil_type=lpf_1p\n"
        "<region> fil_type=lpf_2p\n"
        "<region> fil_type=lpf_4p\n"
        "<region> fil_type=lpf_6p\n"
        "<region> fil_type=hpf_4p\n"
        "<region> fil_type=bpf_2p\n"
        "<region> fil_type=\n", 3);
    CHECK(ng == 14);
    CHECK(got[0].cents == 190 && got[1].cents == 90 && got[2].cents == 70);
    CHECK(got[3].cents == -80 && got[4].cents == -80 && got[5].cents == 85);
    CHECK(got[6].fil == SFZ_FIL_LP12 && got[7].fil == SFZ_FIL_LP12 && got[8].fil == SFZ_FIL_LP12);
    CHECK(got[9].fil == SFZ_FIL_LP24 && got[10].fil == SFZ_FIL_LP24);
    CHECK(got[11].fil == SFZ_FIL_HP && got[12].fil == SFZ_FIL_BP && got[13].fil == SFZ_FIL_HP);

    CHECK(sfz_note("c4") == 60);
    CHECK(sfz_note("C#4") == 61);
    CHECK(sfz_note("db4") == 61);
    CHECK(sfz_note("b3") == 59);
    CHECK(sfz_note("c-1") == 0);
    CHECK(sfz_note("72") == 72);
    CHECK(sfz_note("x") == -1);
    static const uint32_t B[] = {1, 2, 7, 64, 100000};
    for (unsigned b = 0; b < sizeof B / sizeof B[0]; b++) {
        run("/samples/Keys/piano.sfz", PIANO, B[b]);
        CHECK(ng == 6);
        CHECK(!strcmp(gp[0], "/samples/Keys/samples/Piano C3 soft.wav"));
        CHECK(got[0].lokey == 48 && got[0].hikey == 52 && got[0].root == 48);
        CHECK(got[0].lovel == 1 && got[0].hivel == 64);
        CHECK(got[0].volume == -3.0f && got[0].amp_r == 0.8f && got[0].veltrack == 80.0f);
        CHECK(got[0].loop == SFZ_LOOP_FILE && got[0].ls == SFZ_NO_LOOP);
        CHECK(got[1].root == 54 && got[1].cents == -12);
        CHECK(got[1].loop == SFZ_LOOP_CONT && got[1].ls == 100 && got[1].le == 5000);
        CHECK(!strcmp(gp[2], "/samples/Keys/shared/hard.wav"));
        CHECK(got[2].lokey == 60 && got[2].hikey == 60 && got[2].root == 60);
        CHECK(got[2].cents == -95);
        CHECK(got[2].lovel == 65 && got[2].volume == 0.0f && got[2].amp_r == 0.8f);
        CHECK(got[3].trigger == SFZ_TRIG_RELEASE && got[3].lovel == 1 && got[3].hivel == 127);
        CHECK(got[4].seq_len == 2 && got[4].seq_pos == 2 && got[4].sw_last == 24);
        CHECK(got[4].cc1_amp == 50.0f && got[4].cc1_cut == 1200.0f && got[4].cc1_pitch == -100.0f);
        CHECK(got[4].trigger == SFZ_TRIG_ATTACK);
        CHECK(!strcmp(gp[5], "/samples/Keys/samples/last.wav") && got[5].root == 73);
    }
    run("/samples/x.sfz", "<region> sample=/abs/a.wav\n<region> lokey=1\n", 3);   /* (one without a sample: none) */
    CHECK(ng == 1 && !strcmp(gp[0], "/abs/a.wav"));
    /* (a converted file's <curve> first, then <global> on lines of their own, a region's opcodes after it; a <curve>
     * between keeps the global's) */
    run("/samples/K4/k.sfz", "<curve>\nindex=100\nv000=0.0\n<global>\nampeg_release=0.5\n<group>\nvolume=-6\n"
        "<region>\nsample=Samples/d#0.wav\nlokey=26\nhikey=28\npitch_keycenter=27\nloop_mode=no_loop\n"
        "<curve>\nv001=1\n<region>\nsample=Samples/x.wav\n", 5);
    CHECK(ng == 2 && !strcmp(gp[0], "/samples/K4/Samples/d#0.wav"));
    CHECK(got[0].lokey == 26 && got[0].hikey == 28 && got[0].root == 27 && got[0].loop == SFZ_LOOP_NONE);
    CHECK(got[0].amp_r == 0.5f && got[0].volume == -6.0f);
    CHECK(got[1].amp_r == 0.5f && got[1].volume == -6.0f);
    /* (a converted DecentSampler file: its knobs' defaults as set_hdccN, the mic groups muted but by their knob) */
    run("/samples/d.sfz", "<control>\nset_hdcc102=1.0\nset_hdcc103=0\nset_hdcc111=0.5\n<global>\nampeg_release=0\n"
        "ampeg_release_oncc111=10\n<group>\nvolume=-80\nvolume_oncc102=80\n<region> sample=a.wav\n"
        "<group>\nvolume=-80\nvolume_oncc103=80\n<region> sample=b.wav\n", 4);
    CHECK(ng == 2 && got[0].volume == 0.0f && got[1].volume == -80.0f);
    CHECK(got[0].amp_r > 4.9f && got[0].amp_r < 5.1f && got[1].amp_r > 4.9f && got[1].amp_r < 5.1f);
    /* (a filter: its type, cutoff from a CC the file sets, or open when it doesn't; an LFO) */
    run("/samples/f.sfz", "<global>\nfil_type=lpf_4p\ncutoff=1.00\ncutoff_oncc103=17310\nresonance=3\n"
        "fileg_attack=0.1 fileg_depth=2400\npitchlfo_freq=5 pitchlfo_depth=20\n<region> sample=a.wav pan=-50\n", 3);
    CHECK(ng == 1 && got[0].fil == SFZ_FIL_LP24 && got[0].cutoff > 17310.0f && got[0].cutoff < 17312.0f);
    CHECK(got[0].res == 3.0f && got[0].fil_a > 0.09f && got[0].fil_depth == 2400.0f && got[0].fil_d < 0.0f);
    CHECK(got[0].plfo_hz == 5.0f && got[0].plfo_depth == 20.0f && got[0].pan == -50.0f);
    run("/samples/f.sfz", "<control> set_hdcc103=0.5\n<global> cutoff=100 cutoff_oncc103=1000\n<region> sample=a.wav\n", 3);
    CHECK(ng == 1 && got[0].cutoff > 590.0f && got[0].cutoff < 610.0f && got[0].fil == SFZ_FIL_NONE);
    printf(fails ? "sfz: %d failed\n" : "sfz: ok\n", fails);
    return fails != 0;
}

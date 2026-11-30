/* SPDX-License-Identifier: MPL-2.0 */
/* A fingerprint of each of many slice runs in which no track has points of its own, a line each: what must stay as it was
 * at 9cd658e (tests/fixtures/slices_9cd658e.txt, made by live_base.sh from that commit's dsp/ with -DBASE).
 *   even choices: every live change of count, by the knob, a lock and back, and by an LFO, at many moments, in every mode
 *   and gate, with legato notes, retriggers, steals, sample changes and the gate turned
 *   a lock or the knob and a note in the same call, at every frame of a chunk: every even choice to every other
 *   an even note stolen by a track at another even choice
 *   custom (a sample with points and one without): the same with no change of SLICES
 * Left out: a custom note stolen by a track with other settings (the new rule: they no longer cut it), and the only thing
 * that differs between even choices and 9cd658e, an even note stolen by a track at custom: there its fade went to the
 * slice the thief's custom gave it, now it plays on (live_test.c) */
#include "live.h"

static uint32_t sum(void)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < at; i++) {
        uint32_t u;
        memcpy(&u, &out[i], 4);
        h = (h ^ (u == 0x80000000u ? 0u : u)) * 16777619u;
    }
    return h;
}
int main(void)
{
    static const int AT[5] = {0, 700, 2000, 3990, 4060};
    static const char *const EV[13] = {"nothing", "legato", "the same slice again", "mono back", "off", "gate down", "gate up",
                                       "sample", "pitch", "steal, same track", "steal, another", "steal, knit",
                                       "sample, a later slice"};
    bank_make(0);
    for (int smp = 0; smp < 2; smp++)
        for (int from = 0; from <= SL_CUSTOM; from++)
            for (int to = 0; to < SL_CUSTOM + 3; to++) {   /* the count it turns to; from: none; above: an LFO, up and down */
                if (from == SL_CUSTOM && to < SL_CUSTOM)
                    continue;                    /* (SLICES changed under a custom note: the new rule's) */
                for (int ev = 0; ev < 13; ev++)   /* (a custom note stolen by knit: the new
                                                  * rule's, live_test.c) */
                    for (int mode = 0; mode < 3 && (from != SL_CUSTOM || ev != 11); mode++) {
                        uint32_t h = 17;
                        for (int a = 0; a < 5; a++)
                            for (int gate = 0; gate < 2; gate++)
                                for (int lock = 0; lock < (to < SL_CUSTOM ? 3 : 1); lock++) {
                                    start(smp, mode == 0 ? VM_POLY : mode == 1 ? VM_MONO : VM_LEGATO, gate ? 64 : 127);
                                    for (int t = 0; t < 3; t++)
                                        par[t][TP_E2] = (uint8_t)from;
                                    if (to > SL_CUSTOM) {
                                        par[0][TP_LTYPE] = LT_WAVE;
                                        par[0][TP_LSPEED] = 70;
                                        par[0][TP_LDEST] = LD_SYNTH;
                                        par[0][TP_LX] = 1;
                                        par[0][TP_LAMT] = to == SL_CUSTOM + 1 ? 127 : 0;
                                    }
                                    if (ev == 12)
                                        par[0][TP_E3] = 67;   /* (a fraction of a sample a frame) */
                                    if (ev >= 9 && ev < 12)
                                        synth_limit(S, 1);
                                    synth_note_on(S, 0, 67, 100, 0, 9);
                                    synth_note_on(S, 0, ev == 12 ? 66 : 62, 100, 0, 1);
                                    go(AT[a]);
                                    if (to < SL_CUSTOM) {
                                        if (lock)
                                            synth_lock(S, 0, TP_E2, to);
                                        else
                                            par[0][TP_E2] = (uint8_t)to;
                                        if (lock == 2) {   /* (and let go again) */
                                            go(50);
                                            synth_lock(S, 0, TP_E2, (int)LOCK_NONE);
                                        }
                                    }
                                    go((a * 13) % 40);
                                    switch (ev) {
                                    case 1: synth_note_on(S, 0, 64, 100, 0, 2); break;
                                    case 2: synth_note_on(S, 0, 62 + 96 / 2, 100, 0, 2); break;
                                    case 3: synth_note_off(S, 0, 1); break;
                                    case 4: synth_note_off(S, 0, 1), synth_note_off(S, 0, 9); break;
                                    case 5: par[0][TP_E4] = 12; break;
                                    case 6: par[0][TP_E4] = 127; break;
                                    case 7: case 12: par[0][TP_E1] = (uint8_t)(smp_factory() + !smp); break;
                                    case 8: par[0][TP_E3] = 76; break;
                                    case 9: synth_note_on(S, 0, 63, 100, 0, 2); break;
                                    case 10: synth_note_on(S, 1, 63, 100, 0, 2); break;
                                    case 11: synth_note_on(S, 3, 63, 100, 0, 2); break;
                                    default: break;
                                    }
                                    go(2500);
                                    if (ev == 1) {
                                        synth_note_off(S, 0, 2);
                                        go(700);
                                    }
                                    h = (h ^ sum()) * 16777619u;
                                }
                        printf("sample %s, SLICES %d, %s%d, %s, mode %d: %08x\n", smp ? "own" : "none", from,
                               to < SL_CUSTOM ? "to " : to == SL_CUSTOM ? "kept " : "LFO ", to, EV[ev], mode, (unsigned)h);
                    }
            }
    {
        static const char *const K[6] = {"poly", "mono", "mono again", "legato", "back mono", "back legato"};
        for (int from = 0; from < SL_CUSTOM; from++)
            for (int to = 0; to < SL_CUSTOM; to++)
                for (int lfo = 0; lfo < 2; lfo++)
                    for (int kind = 0; kind < 6; kind++) {
                        uint32_t h = 17;
                        for (int lock = 0; lock < 2; lock++)
                            for (int off = 0; off < 64; off++)
                                for (int gate = 0; gate < 2; gate++) {
                                    start(0, kind == 0 ? VM_POLY : kind == 3 || kind == 5 ? VM_LEGATO : VM_MONO, gate ? 64 : 127);
                                    par[0][TP_E2] = (uint8_t)from;
                                    if (lfo) {
                                        par[0][TP_LTYPE] = LT_WAVE;
                                        par[0][TP_LSPEED] = 70;
                                        par[0][TP_LDEST] = LD_SYNTH;
                                        par[0][TP_LX] = 1;
                                        par[0][TP_LAMT] = 100;
                                    }
                                    if (kind >= 4)
                                        synth_note_on(S, 0, 66, 100, 0, 9);
                                    synth_note_on(S, 0, 61, 100, 0, 1);
                                    go(320 + off);
                                    if (lock)
                                        synth_lock(S, 0, TP_E2, to);
                                    else
                                        par[0][TP_E2] = (uint8_t)to;
                                    if (kind >= 4)
                                        synth_note_off(S, 0, 1);
                                    else
                                        synth_note_on(S, 0, kind == 2 ? 61 : 66, 100, 0, 2);
                                    go(300);
                                    h = (h ^ sum()) * 16777619u;
                                }
                        printf("at every frame of a chunk, SLICES %d to %d%s and a note, %s: %08x\n", from, to, lfo ? " (an LFO)" : "",
                               K[kind], (unsigned)h);
                    }
        for (int from = 0; from < SL_CUSTOM; from++)
            for (int to = 0; to < SL_CUSTOM; to++)
                for (int smp = 0; smp < 2; smp++) {
                    uint32_t h = 17;
                    for (int off = 0; off < 64; off += 3)
                        for (int key = 61; key < 93; key += 5) {
                            start(smp, VM_POLY, off & 1 ? 64 : 127);
                            synth_limit(S, 1);
                            par[0][TP_E2] = (uint8_t)from;
                            par[1][TP_E2] = (uint8_t)to;
                            synth_note_on(S, 0, key, 100, 0, 1);
                            go(130 + off);
                            synth_note_on(S, 1, 63, 100, 0, 2);
                            go(600);
                            h = (h ^ sum()) * 16777619u;
                        }
                    printf("sample %s, SLICES %d stolen by a track at %d: %08x\n", smp ? "own" : "none", from, to, (unsigned)h);
                }
    }
    return 0;
}

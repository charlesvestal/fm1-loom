/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8's MIDI CC map: a CC on a track's channel (its own, 1-8, unless set: engine_ch_tracks), 9 / 10 (FX 1 / 2)
 * or 11 (the master) while no track is set to them, or any other channel (the instrument track selected, inst_trk;
 * none with Setup's OTHER CHANS on ignore)
 * sets a parameter as its knob would, scaled onto the parameter's range (CC 113-116 on any channel: KNOB 1-4 of the
 * page shown, cc_page_knob); a track's CC
 * is also recorded into its own lane while recording. Channel 11's Program Change and notes 36-67 pick scenes 1-32,
 * its notes 72-95 hold throws (cc_throw).
 * The other way: a mapped value changed by hand (a knob, a SEL list row) goes out as its CC, with CC OUT on; a scene
 * change as its Program Change, with SCENES OUT on. The packets come from engine.c's ring (raw, from the interrupt),
 * looked up here in the main loop. Part of app.c's unity build, after ui.c: is_aux, is_drum, inst_trk, set_tp. */

#define CC_NONE 0xFFu                         /* (the map's "nothing here") */
#define CC_MUTE 0xFEu                         /* the track's mute, not a parameter */
#define CC_KSEND1 0xFDu                       /* a kit: every sound's send 1 / 2 by an offset */
#define CC_KSEND2 0xFCu
#define CC_S2MIX 0xFBu                        /* insert 2's mix (TP_S2MIX: past a byte, and past TP_DRUM0) */
/* tracks 1-8: the CC, what it sets on a synth, on a kit */
static const struct { uint8_t cc, syn, kit; } CC_TRK[] = {
    {7, TP_LEVEL, TP_LEVEL}, {10, TP_PAN, TP_PAN},  {91, TP_SEND1, CC_KSEND1}, {93, TP_SEND2, CC_KSEND2},
    {9, CC_MUTE, CC_MUTE},   {74, TP_CUT, TP_KTRK}, {71, TP_RES, TP_CUT},      {73, TP_A, CC_NONE},
    {72, TP_R, CC_NONE},        {75, TP_D, CC_NONE},   {5, TP_PORTA, CC_NONE},     {1, TP_LAMT, CC_NONE},
    {76, TP_LSPEED, CC_NONE}, {94, TP_S1MIX, TP_S1MIX}, {95, CC_S2MIX, CC_S2MIX}};   /* (#37: 76 the LFO's speed, as
                                              * GM2's vibrato rate; 94 / 95 the inserts' mixes, effects depths 4 / 5) */
/* a kit's sounds 1-11: CC first + sound */
#define CC_KMUTE 16
#define CC_KPAN 80
#define CC_KLEVEL 102
/* FX 1 / 2: the return level (7, and 19: the slot's mix), the three knobs (its slot 1's), low-pass / high-pass; fx1:
 * FX 1 only (93, its feed into FX 2) */
static const struct { uint8_t cc; uint16_t par; uint8_t fx1; } CC_FX[] = {
    {7, TP_CMIX, 0}, {16, TP_CAMT, 0}, {17, TP_CTONE, 0}, {18, TP_S1K3, 0}, {19, TP_CMIX, 0}, {74, TP_CUT, 0},
    {75, TP_FENV, 0}, {93, TP_SEND2, 1}};
/* the master */
static const struct { uint8_t cc, m; } CC_MST[] = {
    {7, MS_LEVEL},  {16, MS_EQ_LO}, {17, MS_EQ_MID}, {18, MS_EQ_HI}, {19, MS_CLIP},  {20, MS_CTYPE}, {21, MS_CAMT},
    {22, MS_CTONE}, {23, MS_CMIX},  {24, MS_PERC},   {25, MS_MEL},   {26, MS_COMP},  {27, MS_PUMP},  {28, MS_PUMP_REL},
    {29, MS_CK3},   {30, MS_DFILT}, {31, MS_MELF},   {74, MS_MFILT}, {71, MS_FRES}};   /* (20..23 and 29: its slot's
                                              * effect, knobs 1, 2, mix, knob 3; 30 the drums' filter, 31 the melodic
                                              * group's, 74 the mix's, 71 their resonance: a track's cutoff and
                                              * resonance CCs) */

static int cc_to(int v, int lo, int hi) { return lo + (v * (hi - lo) + 63) / 127; }   /* 0..127 onto lo..hi */
/* CC IN endless (Setup; proj.rsv[3] CC_IN_ENDLESS): an encoder's value is a turn, not a place (fm1-base midi_rel.h:
 * about 64, 65 +1 and 63 -1, or signed, 1 +1 and 127 -1) */
#include "midi_rel.h"
static int cc_rel;                            /* (this message: endless) */
#define cc_delta midi_rel_delta
static int cc_on(int v) { return v >= 64; }  /* a mute: a switch, absolute even when endless (a pad's 0 / 127; #39) */

static void cc_par(int t, int p, int v)       /* a track's parameter from a CC (recorded as a knob turn would be) */
{
    if (cc_rel && !cc_delta(v))                /* (endless: 64, or 0, turns nothing) */
        return;
    if (cc_rel)                                /* endless: the turn on its value, in the knob's own steps */
        set_tp(t, p, proj.trk[t].par[p] + cc_delta(v));   /* (set_tp clamps to the range) */
    else if (is_aux(t))
        set_tp(t, p, v);                       /* an FX track's knobs: 0..127 as they come */
    else {
        const tp_info_t *in = tp_info_par(p, proj.trk[t].par);
        set_tp(t, p, cc_to(v, in->lo, in->hi > 127 ? 127 : in->hi));   /* (a knob past 127, the envelopes': CCs as before) */
    }
    if (seq.rec && playing() && !is_aux(t))
        seq_rec_knob(&seq, t, p, proj.trk[t].par[p]);
}
static void cc_master(int m, int v)
{
    int nv = cc_rel ? clampi(proj.master[m] + cc_delta(v), 0, master_max(m)) : cc_to(v, 0, master_max(m));
    if (nv == proj.master[m])                  /* (as the master list's knob: no undo step for a value that holds) */
        return;
    undo_master();
    proj.master[m] = (uint8_t)nv;
    engine_master(m, proj.master[m]);
    mark_dirty();
}
static uint8_t cc_ksend[NTRK][2] = {[0 ... NTRK - 1] = {64, 64}};   /* a kit's last CC 91 / 93 (the offsets' base) */
static void cc_mute(int t, int on)            /* as Arrange's black key: the note mute now, in the scene playing
                                              * (the Mix page's audio mutes have no CC: CC 9 stays the note mute,
                                              * the one a scene changes and CC 9 out reports) */
{
    if ((int)(seq.mute >> t & 1u) != on) {
        set_mute(t, on);
        say(on ? T(MUTED) : T(UNMUTED), nm_at(TRACK_NAME, t));
    }
}
static void cc_kmute(int t, int snd, int on)  /* a kit's sound, as Arrange's (the first four kits) */
{
    int k = kit_slot(t);
    if (k >= 0 && (int)(seq.kmute[k] >> snd & 1u) != on)
        kit_sound_mute(t, snd);
}
static void cc_kit_send(int t, int which, int v)   /* every sound's send moved by the CC's change: eleven lanes for
                                                    * one knob, so this move is not recorded (a kit sound's own
                                                    * send is, from set_tp) */
{
    int d = cc_rel ? cc_delta(v) : v - cc_ksend[t][which];
    if (!d)
        return;
    if (!cc_rel)
        cc_ksend[t][which] = (uint8_t)v;
    for (int k = 0; k < DL_NSOUND; k++) {
        int p = TP_DRUM(k, DP_SEND1 + which);
        set_tp(t, p, proj.trk[t].par[p] + d);    /* (set_tp clamps to the send's range) */
    }
}
static void cc_track(int t, int cc, int v)
{
    int kit = is_drum(t);
    if (proj.trk[t].par[TP_ENGINE] == EG_MIDI) {  /* a MIDI track: no sound to set (its knobs' CC numbers sit where an
                                                   * envelope would): only its mute */
        if (cc == 9)
            cc_mute(t, cc_on(v));
        return;
    }
    if (kit && cc >= CC_KMUTE && cc < CC_KMUTE + DL_NSOUND) {
        cc_kmute(t, cc - CC_KMUTE, cc_on(v));
        return;
    }
    if (kit && cc >= CC_KPAN && cc < CC_KPAN + DL_NSOUND) {
        cc_par(t, TP_DRUM(cc - CC_KPAN, DP_PAN), v);
        return;
    }
    if (kit && cc >= CC_KLEVEL && cc < CC_KLEVEL + DL_NSOUND) {
        cc_par(t, TP_DRUM(cc - CC_KLEVEL, DP_VOLUME), v);
        return;
    }
    for (uint32_t i = 0; i < sizeof CC_TRK / sizeof CC_TRK[0]; i++)
        if (CC_TRK[i].cc == cc) {
            int p = kit ? CC_TRK[i].kit : CC_TRK[i].syn;
            if (p == CC_MUTE)
                cc_mute(t, cc_on(v));
            else if (p == CC_KSEND1 || p == CC_KSEND2)
                cc_kit_send(t, p == CC_KSEND2, v);
            else if (p == CC_S2MIX)
                cc_par(t, TP_S2MIX, v);
            else if (p < TP_DRUM0) {
                cc_par(t, p, v);
                if ((p == TP_SEND1 || p == TP_SEND2) && !cc_rel)   /* a synth's send: keep the kit's base current too
                                                        * (91 / 93's last value), so a track turned back into a kit
                                                        * doesn't jump */
                    cc_ksend[t][p == TP_SEND2] = (uint8_t)v;
            }
            return;
        }
}
static uint8_t cc_scene_quiet = 0xFF;         /* the last scene asked for over MIDI: its landing is not sent back
                                                * out; cleared the moment any scene change is seen (ui_frame) */
static void cc_scene(int n)                   /* as a white key on Arrange: made if unused, cued by SCENES SWITCH */
{
    if (n < 0 || n >= NSCENE)
        return;
    cc_scene_quiet = (uint8_t)n;               /* quiet for whichever scene lands next, even this one again */
    scene_go(n, scene_when());
}
/* the master's channel's notes 72-83 the drums' throws, 84-95 the melodic tracks': an octave's white and black notes in
 * the order of the throw keys' (seq.h PX_*). Held as those keys are: LATCH, white 16's both groups and REC too */
static void cc_throw(int n, int on)
{
    static const uint8_t PX[NPUNCH] = {PX_MUTE, PX_WARBLE, PX_STUTTER, PX_PAN, PX_REPEAT, PX_ECHO, PX_OCTAVE, PX_BUILD,
                                       PX_CHOP, PX_FLOOR, PX_RING, PX_JUMBLE};
    if (n >= 0 && n < 2 * NPUNCH)
        punch_fx(PX[n % NPUNCH] + (n >= NPUNCH ? PX_MEL : 0), on);
}
/* ---- the step keys from MIDI in: a pad controller's 16 pads (#173; ui.c pads_in presses them) ---- */
static void cc_step(int n, int on)
{
    if (n < 0 || n > 15)
        return;
    if (on) {
        pad_down |= (uint16_t)(1u << n);
        pad_up &= (uint16_t)~(1u << n);
    } else
        pad_up |= (uint16_t)(1u << n);
}
/* ---- the keys from MIDI in ---- */
/* A note for the track on the screen (its own channel, or 12 to 16) does here, in the main loop, what a key on the
 * FM-1's keyboard does beside playing it (engine.c midi_in has played it, and queues it while eng_midi_trk is its
 * track):
 *  - step record (REC tapped while stopped, ui.c rec_tap): it writes the cursor step through step_rec_key /
 *    step_rec_key_up as the keys do: held together, a chord; the last release moves on; the first note's velocity the
 *    step's (the keys write 100); a kit's sounds on notes 36-46 (C1 up);
 *  - chord mode (a step held, SEQ tapped: ui.chordmode on Steps): it writes the chord onto the held steps
 *    (step_chord_key; with the pool picker, the pitch class);
 *  - else the notes a step writes: the notes down are what the next step tap writes (chord_add, ui.rem: what the
 *    keys do with SEQ held, "the line above the grid says the notes a step will write"; a MIDI keyboard needs no SEQ,
 *    its keys never pick steps).
 * Only a note counted here is let go here (md: what counted it): an off from before a mode, or on another track's
 * channel, moves nothing; a mode left is not let go into */
enum { MD_SREC = 1, MD_CHORD = 2, MD_MEM = 4 };   /* what counted the note down */
static uint8_t md[128];
static void key_midi(int ch, int note, int on, int vel)
{
    int trk = sel_trk(), t = engine_ch_tracks(ch) >> trk & 1 ? trk : -1;
    int srec = ui.rec_armed && !playing(), cmode = ui.chordmode && ui.page == P_STEPS && !is_drum(trk);
    uint8_t *m = &md[note & 127];
    if (is_drum(trk))                              /* a kit: sound i on its first note + i, the key i + 1 */
        note = note - kit_note0(proj.trk[trk].par) + 1;
    if (!on) {                                     /* a release: let go from whatever counted it */
        if ((*m & MD_SREC) && srec)
            step_rec_key_up();
        if ((*m & MD_CHORD) && cmode && !ui.chord_pool)
            step_chord_key_up();
        if (*m & MD_MEM)
            chord_del(note);
        *m = 0;
        return;
    }
    if (t < 0 || t != trk || !is_seqt(trk) || (is_drum(trk) && (note < 1 || note > NDRUM)))
        return;
    if (cmode) {                                   /* (as the keys: chord mode writes, the memory stays) */
        if (*m & MD_CHORD)
            return;
        *m |= MD_CHORD;
        if (ui.chord_pool)
            pool_toggle(trk, ui.chord_pat % NPATT, note % 12);
        else
            step_chord_key(note);
        return;
    }
    if (!is_drum(trk) && !(*m & MD_MEM)) {
        *m |= MD_MEM;
        chord_remember(note);
    }
    if (srec && !(*m & MD_SREC)) {
        *m |= MD_SREC;
        step_rec_key(note);
        if (ui.srec_down == 1 && vel)              /* (the chord's first note: its velocity is the step's) */
            pat_stw(&pats, tpat(trk), ui.cursor)->vel = (uint8_t)vel;
    }
}

/* CC 113-116 on any channel: KNOB 1-4 of the page shown (a controller's knobs follow the FM-1's). A knob on a
 * parameter takes the value as that parameter's CC would; one on anything else (a SEL list, a lock or step, an
 * effect's slot) takes the change as a turn: endless as it comes, absolute against the CC's last value (its first
 * value only sets where it is). Never accelerated, never echoed out (cc_hand stays 0) */
#define CC_PAGE_K1 113
static uint8_t cc_page_last[4] = {0xFF, 0xFF, 0xFF, 0xFF};
static void cc_page_knob(int k, int v)
{
    int tg, p = knob_target(k, &tg), d;
    touch(k);
    if (p >= 0) {
        if (tg == MODT_MST)
            cc_master(p, v);
        else
            cc_par(tg, p, v);
        cc_page_last[k] = (uint8_t)v;
        return;
    }
    d = cc_rel ? cc_delta(v) : cc_page_last[k] == 0xFF ? 0 : v - cc_page_last[k];
    if (!cc_rel)
        cc_page_last[k] = (uint8_t)v;
    if (!d)
        return;
    ui.enc_t[EN_K1 + k] = plat_ms() - 1000u;   /* (a turn long after the last: accel leaves it as it is) */
    knob_do(k, d);
}
static void cc_in(uint32_t pkt)
{
    int st = (int)(pkt >> 8 & 0xFFu), ch = st & 15, ty = st & 0xF0, d1 = (int)(pkt >> 16 & 0x7Fu),
        v = (int)(pkt >> 24 & 0x7Fu);
    int m = engine_ch_tracks(ch);              /* (0: FX 1's, FX 2's or the master's) */
    if (ty == 0xC0) {                         /* Program Change: on the master's channel, the scene */
        if (!m && ch == CH_MASTER)
            cc_scene(d1);
        return;
    }
    if (ty == 0x90 || ty == 0x80) {
        if (!m && ch == CH_MASTER) {                /* the master's channel's notes 36-67: scenes 1-32 */
            if (ty == 0x90 && v && d1 >= 36 && d1 <= 67)
                cc_scene(d1 - 36);
            cc_throw(d1 - CC_THROW0, ty == 0x90 && v);
            cc_step(d1 - CC_STEP0, ty == 0x90 && v);
        } else                                /* a track's note: the main loop's key (step record, chord mode, the
                                               * notes a step writes) */
            key_midi(ch, d1, ty == 0x90 && v, v);
        return;
    }
    if (ty != 0xB0)
        return;
    cc_rel = (proj.rsv[3] & CC_IN_ENDLESS) != 0;   /* (a turn of nothing: cc_par, cc_master, cc_kit_send) */
    if (d1 >= CC_PAGE_K1 && d1 < CC_PAGE_K1 + 4) {   /* (not on a channel ignored: OTHER CHANS) */
        if (!m && ch > CH_MASTER && eng_midi_trk >= NTRK)
            return;
        cc_page_knob(d1 - CC_PAGE_K1, v);
        return;
    }
    if (m) {
        for (int t = 0; t < NTRK; t++)
            if (m >> t & 1)
                cc_track(t, d1, v);
    } else if (ch == CH_MASTER) {
        for (uint32_t i = 0; i < sizeof CC_MST / sizeof CC_MST[0]; i++)
            if (CC_MST[i].cc == d1)
                cc_master(CC_MST[i].m, v);
    } else if (ch == CH_FX1 || ch == CH_FX2) {
        int ft = ch == CH_FX1 ? AUX_FX1 : AUX_FX2;
        for (uint32_t i = 0; i < sizeof CC_FX / sizeof CC_FX[0]; i++)
            if (CC_FX[i].cc == d1 && !(CC_FX[i].fx1 && ft != AUX_FX1))
                cc_par(ft, CC_FX[i].par, v);
    }
}
static void cc_in_drain(void)                 /* the main loop: what MIDI in brought since the last frame */
{
    uint32_t pkt;
    while (engine_cc_take(&pkt))
        cc_in(pkt);
}

/* ---- out: a mapped value changed by hand (a knob, a SEL list row), with CC OUT on ---- */
static uint32_t cc_out_last, cc_out_n;        /* (the host's expect ccouts, ccst, ccd1, ccd2) */
static int cc_from(int x, int lo, int hi) { return hi > lo ? ((x - lo) * 127 + (hi - lo) / 2) / (hi - lo) : 0; }
static void cc_out(int st, int d1, int d2)   /* a channel message out over USB (st: 0xB0 / 0xC0 | channel); the
                                              * host's expect ccouts, ccst, ccd1, ccd2 count every message this
                                              * sends, CCs and scenes' Program Changes alike */
{
    cc_out_last = (uint32_t)st << 16 | (uint32_t)d1 << 8 | (uint32_t)d2;
    cc_out_n++;
    plat_midi_send((uint32_t)st >> 4 | (uint32_t)st << 8 | (uint32_t)d1 << 16 | (uint32_t)d2 << 24, TO_USB | TO_BLE);
}
static void cc_send(int st, int d1, int d2)  /* a CC out, with CC OUT on (st: 0xB0 | channel) */
{
    if (!(proj.rsv[2] & CC_OUT_OFF))
        cc_out(st, d1, d2);
}
static int cc_of(int t, int p)                /* the CC a track's parameter has, -1 none */
{
    if (t == AUX_FX1 || t == AUX_FX2) {
        for (uint32_t i = 0; i < sizeof CC_FX / sizeof CC_FX[0]; i++)
            if (CC_FX[i].par == p && !(t == AUX_FX2 && p == TP_SEND2))
                return CC_FX[i].cc;
        return -1;
    }
    if (t >= NTRK || proj.trk[t].par[TP_ENGINE] == EG_MIDI)
        return -1;                               /* (a MIDI track's knobs send their own CCs: engine.c midi_knob_cc) */
    if (is_drum(t) && tp_is_dkey(p)) {          /* (a key's knob 5..8: no CC) */
        int k = (p - TP_DRUM0) / DP_N, q = (p - TP_DRUM0) % DP_N;
        return q == DP_PAN ? CC_KPAN + k : q == DP_VOLUME ? CC_KLEVEL + k : -1;
    }
    if (p == TP_S2MIX)
        p = CC_S2MIX;
    else if (p >= TP_DRUM0)
        return -1;                       /* a kit key's on a synth: none (the map's 0xFC..0xFF marks sit past
                                          * TP_DRUM0 too, at real kit-key indices: never a synth's own parameter) */
    for (uint32_t i = 0; i < sizeof CC_TRK / sizeof CC_TRK[0]; i++)
        if ((is_drum(t) ? CC_TRK[i].kit : CC_TRK[i].syn) == p)
            return CC_TRK[i].cc;
    return -1;
}
static void cc_out_param(int t, int p)        /* set_tp: a track's parameter changed */
{
    int cc = cc_hand ? cc_of(t, p) : -1, ch;
    const tp_info_t *in;
    if (cc < 0 || (t < NTRK && !(proj.trk[t].par[TP_CHAN] & 1u)))
        return;
    ch = t < NTRK ? tp_midi_ch(proj.trk[t].par, t) : t == AUX_FX1 ? CH_FX1 : CH_FX2;
    in = tp_info_par(p, proj.trk[t].par);
    cc_send(0xB0 | ch, cc, is_aux(t) ? proj.trk[t].par[p]
                                     : in->hi > 127 ? (proj.trk[t].par[p] > 127 ? 127 : proj.trk[t].par[p])
                                                    : cc_from(proj.trk[t].par[p], in->lo, in->hi));
}
static void cc_out_master(int m)              /* master_knob, the master's list rows: a master value changed */
{
    if (!cc_hand)
        return;
    for (uint32_t i = 0; i < sizeof CC_MST / sizeof CC_MST[0]; i++)
        if (CC_MST[i].m == m)
            cc_send(0xB0 | CH_MASTER, CC_MST[i].cc, cc_from(proj.master[m], 0, master_max(m)));
}
/* ui_frame: a track's note mute changed, however (Arrange, a scene, a CC in): CC 9 on its channel, 127 muted, 0 not,
 * with CC OUT on and the track's MIDI OUT on, so a controller's mute pads follow (#31). A mute that came in by CC 9
 * goes back out too: the same value in again changes nothing */
static uint16_t cc_mute_sent = 0xFFFFu;       /* (0xFFFF: boot, nothing sent yet: the first look only notes them) */
static void cc_out_mutes(void)
{
    uint16_t m = seq.mute, d = (uint16_t)(m ^ cc_mute_sent);
    if (cc_mute_sent == 0xFFFFu)
        d = 0;
    cc_mute_sent = m;
    for (int t = 0; t < NTRK && d; t++)
        if ((d >> t & 1u) && (proj.trk[t].par[TP_CHAN] & 1u))
            cc_send(0xB0 | tp_midi_ch(proj.trk[t].par, t), 9, (m >> t & 1u) ? 127 : 0);
}
static void cc_out_scene(int n)               /* ui_frame: the scene playing changed */
{
    int q = cc_scene_quiet == n;
    cc_scene_quiet = 0xFF;                     /* quiet lives only till the next scene change, of any kind */
    if (q)
        return;
    if (proj.rsv[2] & SCENES_OUT)              /* its own switch: CC OUT does not govern this (SCENES OUT alone) */
        cc_out(0xC0 | CH_MASTER, n, 0);
}

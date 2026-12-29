/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8's render for the WAV export page (app/web/export; the browser build only, app/web.c exports it): a slot
 * opened as GLO's list opens it, then its song played once from the top, or one scene a number of times (a song of
 * that scene alone, made for the render: the wasm is thrown away after), to its end. The audio is fm1-base's
 * web_render. */

int loom_render_open(int slot)                   /* slot 0..2 loaded: its song's slots, or -1 (empty) */
{
    if (slot < 0 || slot >= NPROJ || !project_exists(slot))
        return -1;
    ui.ask_arg = (uint8_t)slot;
    do_load_proj();
    return pats.song.len;
}
uint32_t loom_render_scenes(void)                /* the scenes that exist: bit s for scene s + 1 */
{
    uint32_t m = 0;
    for (int s = 0; s < NSCENE; s++)
        m |= (uint32_t)(pats.scene[s].used != 0) << s;
    return m;
}
/* a pass of the scene in sixteenths: the longest loop, at its scale, of the tracks with notes in it that the scene
 * does not mute (none: track 1's). Half sixteenths a step as seq.c's TS_HALVES */
static uint32_t scene_six(int sc)
{
    static const uint8_t HALVES[NTS] = {1, 2, 4, 6, 8, 10, 12, 16, 32};
    const scene_t *s = &pats.scene[sc];
    uint32_t most = 0, first = 0;
    for (int t = 0; t < NSEQT; t++) {
        const tpat_t *p = &pats.pat[t][s->pat[t] % NPATT];
        uint32_t len;
        int f, e, notes = 0;
        pat_loop(p, &f, &e);
        len = (uint32_t)(e - f) * HALVES[TP_SC(p) < NTS ? TP_SC(p) : TS_1] / 2u;
        if (!t)
            first = len;
        for (int k = f; k < e && !notes; k++)
            notes = !step_empty(pat_st(&pats, p, k));
        if (notes && !(s->mute >> t & 1u) && len > most)
            most = len;
    }
    return most ? most : first;
}
static int render_song(int scene, int loops)     /* scene < 0: the song once; else scene (0..) loops times. Its bars */
{
    song_t *sg = &pats.song;
    int bars = 0;
    if (scene >= 0) {                            /* (a song slot counts bars: the passes rounded up
                                                  * to whole bars) */
        int sc = scene % NSCENE;
        const uint32_t bar = seq_bar_six(&pats);
        int left = (int)((scene_six(sc) * (uint32_t)(loops < 1 ? 1 : loops) + bar - 1u) / bar);
        const uint8_t m = sg->meter;
        memset(sg, 0, sizeof *sg);
        sg->meter = m;
        while (left > 0 && sg->len < NSONG) {    /* (a slot plays SONG_BARS at most) */
            int b = left > SONG_BARS ? SONG_BARS : left;
            sg->slot[sg->len].scene = (uint8_t)sc;
            sg->slot[sg->len++].rep = (uint8_t)b;
            left -= b;
        }
    }
    sg->loop = 0;                                /* (once: its end stops the transport) */
    for (int i = 0; i < sg->len; i++)
        bars += sg->slot[i].rep ? sg->slot[i].rep : 1;
    return bars;
}
int loom_render_start(int scene, int loops)      /* plays it: its bars */
{
    const int bars = render_song(scene, loops);
    ui.rec_armed = 0;                            /* (no count-in, no recording) */
    ui.page = P_SONG;                            /* as PLAY SONG: from the top */
    ui.name_slot = 0;
    play_press();
    return bars;
}
/* the song still going (or about to start): its end stops the transport at its last bar line (seq.c six_tick);
 * the tail is rendered after */
int loom_render_playing(void) { return seq.playing || seq.req_start; }

/* ---- the notes as written, for a MIDI file: the patterns' own, in the scenes' order, nothing played. Every step
 * plays, whatever its chance, condition or tricks; no groove, conductor, players or weave. Times in RM_SIX a sixteenth
 * (384 a quarter: a step's nudge, 1/24 of it, is whole at every scale, the half's too, where it moves half as far) */
#define RM_SIX 96u
typedef struct { uint32_t at, len; uint8_t note, vel, rsv[2]; } rm_ev_t;   /* (12 bytes: render.js reads them) */
static rm_ev_t rm_ev[SONG_BARS * 2 * METER_MAX * NDRUM];    /* a song slot of a track: half-sixteenth steps of every sound */
/* track t's notes in song slot k (of the song render_song left): how many, in rm_ev. As the sequencer: a track starts
 * its pattern's loop again when a slot gives it another pattern, else it carries on; muted tracks and kit sounds are
 * silent meanwhile */
/* Euclid's entry e (pattern.h LANE_EUC) hits the j-th step since the pattern started (q0: its place, f the loop's start,
 * span its length): its velocity, 0 none. As seq.c eu_on: its own length counts the steps, else the place */
static int rm_eu(int t, int pat, int e, uint32_t j, int q0, int f, int span)
{
    const int k = lane_val(pats.lane, NLANE, t, pat, LANE_EUC, EU_AT(e) + EU_PULSES);
    const int own = lane_val(pats.lane, NLANE, t, pat, LANE_EUC, EU_AT(e) + EU_LEN);
    const int r = lane_val(pats.lane, NLANE, t, pat, LANE_EUC, EU_AT(e) + EU_ROT);
    const int v = lane_val(pats.lane, NLANE, t, pat, LANE_EUC, EU_AT(e) + EU_VEL);
    const int n = own != LOCK_NONE && own ? own : span;
    const int i = own != LOCK_NONE && own ? (int)(j % (uint32_t)own) : q0 - f;
    if (k == LOCK_NONE || !k || !eu_hit(k, n, r == LOCK_NONE ? 0 : r, i))
        return 0;
    return v == LOCK_NONE || !v ? 100 : v;
}
static int render_midi(int t, int k)
{
    static const uint8_t HALVES[NTS] = {1, 2, 4, 6, 8, 10, 12, 16, 32};
    const song_t *sg = &pats.song;
    const int kit = t >= 0 && t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE;
    uint32_t from = 0, at = 0, to, step, len, km = 0, cut;
    int n = 0, pat = -1, f, e, kn = 0;
    const scene_t *sc = 0;
    const tpat_t *p;
    if (t < 0 || t >= NTRK || k < 0 || k >= sg->len)
        return 0;
    for (int i = 0; i <= k; i++) {                   /* where its pattern started */
        sc = &pats.scene[sg->slot[i].scene];
        if (i)
            at += (sg->slot[i - 1].rep ? sg->slot[i - 1].rep : 1u) * seq_bar_six(&pats) * RM_SIX;
        f = sc->pat[t] == PAT_NONE ? -2 : sc->pat[t] < NPATT ? sc->pat[t] : 0;   /* ("-": stopped, from step 1 after) */
        if (f != pat) {
            pat = f;
            from = at;
        }
    }
    if ((sc->mute >> t & 1u) || sc->pat[t] == PAT_NONE)
        return 0;
    for (int i = 0; i < t; i++)
        kn += proj.trk[i].par[TP_ENGINE] == EG_DRUMLINE;
    if (kit && kn < NKITM)
        km = sc->kmute[kn];
    to = at + (sg->slot[k].rep ? sg->slot[k].rep : 1u) * seq_bar_six(&pats) * RM_SIX;
    cut = (uint32_t)slot_cut(&sg->slot[k]);          /* the cut at its end */
    if (cut)
        to -= RM_SIX * (cut == 3 ? seq_bar_six(&pats) : cut * (uint32_t)meter_beat(meter_of(sg->meter)));
    p = &pats.pat[t][pat];
    step = RM_SIX / 2u * HALVES[TP_SC(p) < NTS ? TP_SC(p) : TS_1];
    pat_loop(p, &f, &e);
    for (uint32_t j = (at - from) / step; from + j * step < to + step; j++) {   /* (a nudge: half a step at most. A step
                                                  * is the slot's it sounds in, as one early before a new pattern) */
        const int q0 = f + (int)(j % (uint32_t)(e - f));
        const step_t *st0 = pat_st(&pats, p, q0);
        const int32_t nd = (int32_t)(step / 24u) * st0->nudge / (step == RM_SIX / 2u ? 2 : 1);
        const uint32_t on = from + j * step + (uint32_t)(j || nd > 0 ? nd : 0);   /* (the first can't start early) */
        const int ev = !kit && step_empty(st0) ? rm_eu(t, pat, 0, j, q0, f, e - f) : 0;   /* (Euclid's note there) */
        if ((step_empty(st0) && !kit && !ev) || on < at || on >= to)
            continue;
        len = st0->len ? (uint32_t)step_len_q(st0->len) * step / 4u : step * (p->nlen > 100 ? 100u : p->nlen) / 100u;
        uint8_t nt[SNOTES] = {0};
        if (!kit)
            step_notes(st0, nt);
        for (int i = 0; i < (kit ? NDRUM : SNOTES); i++) {
            const int own = kit ? drum_len_plays(drum_len(pats.lane, t, pat, i), p) : 0, q = own ? (int)(j % (uint32_t)own) : q0;
            const step_t *st = own ? pat_st(&pats, p, q) : st0;   /* (a drum with a length of its own: its step) */
            int note = kit ? (kit_has(st, i + 1) && !(km >> i & 1u) ? kit_note0(proj.trk[t].par) + i : 0) : nt[i], v = st->vel ? st->vel : 100;
            if (kit && !note && !(km >> i & 1u) && (v = rm_eu(t, pat, i, j, q0, f, e - f)) > 0)
                note = kit_note0(proj.trk[t].par) + i;                /* (Euclid's sound, its velocity) */
            else if (!kit && ev && !i) {
                const int en = lane_val(pats.lane, NLANE, t, pat, LANE_EUC, EU_NOTE);
                note = en == LOCK_NONE || !en ? 60 : en;
                v = ev;
            } else if (!note)
                v = st->vel ? st->vel : 100;
            if (own)
                len = st->len ? (uint32_t)step_len_q(st->len) * step / 4u : step * (p->nlen > 100 ? 100u : p->nlen) / 100u;
            if (!note || note > 127 || n >= (int)(sizeof rm_ev / sizeof rm_ev[0]))
                continue;
            if (kit && kit_has(st, i + 1)) {          /* a sound's own velocity */
                const int l = lane_find(pats.lane, t, pat, LANE_VEL0 + i, q);
                if (l >= 0 && pats.lane[l].val[LV(q)] != LOCK_NONE)
                    v = pats.lane[l].val[LV(q)];
            }
            rm_ev[n].at = on;
            rm_ev[n].len = !len ? 1u : cut && on + len > to ? to - on : len;
            rm_ev[n].note = (uint8_t)note;
            rm_ev[n++].vel = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v);
        }
    }
    return n;
}

/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8's pages: the state the input layer (ui.c) and the screen share, and the drawing. Part of the unity
 * build, after project.c and before ui.c; the host simulator includes it too. Polly's framework: a header
 * (the page, the tempo, REC, unsaved; messages and questions in an alert box), the main band (the page's
 * picture), the tag (where you are: track > pattern > scene, the page dots), the four knobs' strip (with
 * the track's ink under the values), the encoders' line and the footer (what the keys do here).
 * Each band is drawn only when what it shows changed (a hash of it). Over the main band: a help card (a
 * button held alone), a list (SEL). The look: below. */

/* The look: a theme (THEMES[]), and in every theme each instrument track its own ink, so the steps, the arrange
 * rows and the mix say whose they are at a glance. On a track's pages its ink is K_NOW (solid: sounding now, the
 * playhead, the picture's line, the background's colour as text on it) and K_TINT (its ink thinned over the
 * background: the steps with notes). Red (K_REC) only for recording, locks and questions. */
#include "cards.h"                                    /* the packed strings, names and help cards (tools/gen_cards.py) */
#define BPE_NULL 0xFFFEu
static uint32_t bpe_num(uint32_t i)                  /* BPE_NUM's i-th number of 10 bits (always within two bytes) */
{
    const uint8_t *p = BPE_NUM + (i * 10u >> 3);
    return (uint32_t)(p[0] | p[1] << 8) >> (i * 10u & 7u) & 1023u;
}
/* Unpack the pool's text at *at (its first digit of 2 bits) into dst (up to lim-1 chars), *at past its end after
 * (tools/textpack.py says how a text is packed). */
static __attribute__((noinline)) char *bpe_next(char *dst, uint32_t lim, uint32_t *at)
{
    uint32_t n = *at, up = 0;                        /* up: capitals: 1 the next letter, 2 the word, 4 the text (a place
                                                      * past the texts) */
    uint32_t code = 0, to = 0;                        /* to: where the piece ends that is being read */
    uint16_t stk[2 * BPE_STK_MAX], *q = stk;
    char *end = dst + (lim ? lim - 1u : 0u);
    if (n >= BPE_END)
        n -= BPE_UP, up = 4;
    for (;;) {
        const uint16_t *k = BPE_COUNT[code];
        const uint8_t *r = BPE_TEXT + (n >> 2);
        uint32_t c = 0, v = 0, w = (uint32_t)(r[0] << 16 | r[1] << 8 | r[2]) << (n & 3u) * 2u;
        for (;; c += *k++) {                         /* a piece's code, a digit at a time */
            v = v << 2 | (w >> 22 & 3u);
            w <<= 2;
            n++;
            if (v < *k)
                break;
            v -= *k;
        }
        c += v;
        if (code)
            c = bpe_num(code > 1u ? c + BPE_THIRD : c);
        for (v = 0; c >= BPE_COUNT[0][v]; v++)       /* the length of its first code */
            c -= BPE_COUNT[0][v];
        r = BPE_RUN + BPE_RUNS[v];
        if (c >= *r) {                               /* a longer one: on in it, back here at its end */
            *q++ = (uint16_t)n;
            *q++ = (uint16_t)to;
            n = BPE_OWN + BPE_PLACE[v];
            c -= *r;
            r += *r + 1u;
            for (v = *r++; c >= *r; c -= *r++)
                n += *r * v++;
            n += c * v;
            to = n + v;
            code = 0;
            continue;
        }
        c = r[1u + c];
        for (code = 1; n == to; code = 2) {
            to = *--q;
            n = *--q;
        }
        if (!c) {
            *dst = 0;
            *at = up & 4u ? n + BPE_UP : n;
            return dst;
        } else if (c >= BPE_CAP) {
            up |= c - BPE_CAP + 1u;
            code = 0;
        } else {
            const uint32_t letter = c - 'A' < 26u;
            if (!letter && c - '0' >= 10u)
                code = 0;
            if (c >= 'A' && !(up & (letter ? 7u : 1u)))
                c |= 32u;                            /* (the pool's letters are the capitals' codes) */
            up &= letter ? 6u : 4u;
            if (dst < end)
                *dst++ = (char)c;
        }
    }
}
static __attribute__((noinline)) char *bpe_cat_n(char *dst, int16_t off, uint32_t lim)
{
    uint32_t at = (uint16_t)off;
    return bpe_next(dst, lim, &at);
}
static __attribute__((noinline)) char *bpe_cat(char *dst, int16_t off)
{
    return bpe_cat_n(dst, off, TXT_MAX);
}
static char *bpe_cat_num(char *b, int16_t off, uint32_t v);
/* the names (names.h) */
static int txt_packed(const char *s)                 /* (not NULL, nor a plain text) */
{
    return s && (uintptr_t)s - TXT_BASE + 32768u < 65536u;
}
const char *txt(const char *s, char b[static TXT_MAX])
{
    const uint16_t at = (uint16_t)NAME_OF(s);
    if (!txt_packed(s))
        return s;
    if (at >= NM_CC0)
        bpe_cat_num(b, NM(cc_), at - NM_CC0);
    else
        bpe_cat(b, at);
    return b;
}
char txt0(const char *s)
{
    char b[TXT_MAX];
    return s ? *txt(s, b) : 0;
}
const char *nm_at(names_t t, uint32_t i)
{
    static uint16_t was[3];                          /* the last one asked for (its table, i, place): on from there, so a
                                                      * list gone through costs one pass */
    const uint16_t tu = (uint16_t)t;
    uint32_t at = tu, k = 0;
    char b[1];
    if (tu >= NAMES_RAM0)                            /* (a table made in RAM: synth.c lparam_of) */
        return NAMES_OWN[tu - NAMES_RAM0][i];
    if (tu == was[0] && i >= was[1])
        k = was[1], at = was[2];
    for (; k < i; k++)                               /* past the texts before it */
        bpe_next(b, 1, &at);
    was[0] = tu, was[1] = (uint16_t)i, was[2] = (uint16_t)at;
    return TXT_AT(at);
}
static __attribute__((noinline)) int bpe_has_prefix(const char *s, int16_t off)   /* s starts with the pool's text off */
{
    char b[TXT_MAX];
    const char *p = txt(TXT(off), b);
    while (*p && *p == *s)
        p++, s++;
    return !*p;
}

typedef struct {
    const char *name;
    uint16_t bg, panel, panel2, line, faint, dim, text, now_m, rec, aux;
    uint16_t ink[NTRK];
    uint8_t tint, mid;                                /* the ink's share over the background, of 16 */
} theme_t;
/* the themes (Setup: THEME; the project keeps it in rsv[1]: theme_ix); b/w is the default */
static const theme_t THEMES[] = {
    {T(tape_deck), RGB(24, 18, 14), RGB(44, 34, 26), RGB(70, 56, 42), RGB(74, 60, 46), RGB(120, 100, 80),
     RGB(190, 170, 140), RGB(244, 230, 200), RGB(150, 130, 104), RGB(230, 70, 40), RGB(150, 250, 40),
     {RGB(230, 180, 50), RGB(214, 96, 48), RGB(160, 170, 70), RGB(70, 170, 160), RGB(110, 150, 200), RGB(180, 110, 150),
      RGB(210, 170, 120), RGB(150, 190, 150)}, 6, 9},
    {T(blueprint), RGB(16, 48, 104), RGB(24, 62, 128), RGB(40, 84, 156), RGB(60, 100, 170), RGB(110, 140, 200),
     RGB(170, 195, 235), RGB(240, 246, 255), RGB(130, 160, 215), RGB(255, 110, 90), RGB(240, 110, 255),
     {RGB(255, 150, 190), RGB(120, 240, 230), RGB(255, 200, 80), RGB(180, 240, 120), RGB(255, 170, 110),
      RGB(210, 180, 255), RGB(240, 120, 120), RGB(200, 230, 200)}, 7, 11},
    {"b/w", RGB(0, 0, 0), RGB(30, 30, 34), RGB(58, 58, 64), RGB(60, 60, 66), RGB(96, 96, 102),
     RGB(150, 150, 156), RGB(235, 235, 238), RGB(130, 130, 138), RGB(232, 44, 38), RGB(150, 250, 40),
     {RGB(255, 92, 170), RGB(40, 204, 192), RGB(244, 200, 60), RGB(104, 152, 255), RGB(255, 136, 64),
      RGB(40, 175, 80), RGB(178, 136, 255), RGB(214, 176, 136)}, 6, 9},
};
#define NTHEMES (sizeof THEMES / sizeof THEMES[0])
#define THEME_BW 2
#define THEME_SET 0x80u                               /* rsv[1]: a theme picked since 0.11 (before: 0 the default, then the
                                                       * tape deck, now b/w; 1 and 2 as they were) */
#define LARGE_TYPE 0x40u                              /* rsv[1] with THEME_SET: large type (Setup > SEL > LARGE TYPE) */
static int theme_ix(void)
{
    uint32_t v = proj.rsv[1];
    return (int)(v & THEME_SET ? (v & 0x3Fu) % NTHEMES : v % NTHEMES ? v % NTHEMES : THEME_BW);
}
static void theme_step(int d)
{
    proj.rsv[1] = (uint8_t)(THEME_SET | (proj.rsv[1] & THEME_SET ? proj.rsv[1] & LARGE_TYPE : 0u) |
                            (uint32_t)(theme_ix() + (int)NTHEMES + d) % NTHEMES);
}
static int large_type(void) { return (proj.rsv[1] & (THEME_SET | LARGE_TYPE)) == (THEME_SET | LARGE_TYPE); }
static void large_type_set(int on)
{
    proj.rsv[1] = (uint8_t)(THEME_SET | (on ? LARGE_TYPE : 0u) | (uint32_t)theme_ix());
}
typedef struct { int16_t hdr_h, main_y, main_h, tag_y, tag_h, knb_y, knb_h, enc_y, foot_y; uint8_t compact; } bands_t;
/* the input's and the screen's state (hottest scalars first for short pi32v2 [r+N] offsets; arrays last) */
static struct {
    /* 0..15: 16 hottest byte fields (2-byte b[r+N] loads/stores) */
    uint8_t page;
    uint8_t dsound;                                  /* a drum track: the key shown 0..10 */
    uint8_t bar;                                     /* Steps: the bar shown 0..3 */
    uint8_t lg;                                      /* the band is not BANDS[0] (large_on) */
    uint8_t lockpg;                                  /* a step held + EDIT / ENV / FX / LFO: the lock editor's page + 1 */
    uint8_t held_used;                               /* a held step was edited: its release toggles nothing */
    uint8_t trickpg;                                 /* a step held + ARP: its tricks on the knobs */
    uint8_t ask;                                     /* a question on screen (SEL yes, HOME no) */
    uint8_t rec_armed;                               /* REC tapped while stopped: step record */
    uint8_t held_first;                              /* the first held step (the one edited) */
    uint8_t card;                                    /* a help card on screen: its button + 1 */
    uint8_t name_slot;
    uint8_t cursor;                                  /* step record: the step the keys write */
    int8_t touched;
    uint8_t ask_arg;
    uint8_t mod_lane;                                /* the lane picked (ALGORITHM), of the pattern's */
    /* 16..31: hottest 16-bit fields (2-byte h[r+N] offsets <= 30) */
    uint16_t held;                                   /* Steps: the white keys down as steps (bit = cell) */
    uint16_t sel_steps, sel_released;                 /* lock clearing: the held steps captured by SEL and those let go */
    uint8_t sel_lock_trk, sel_lock_pat, sel_lock_bar;
    uint16_t solo;                                   /* the black keys held on Mix: the tracks soloed at the mixer (bit t) */
    uint16_t k_n, k_t, k_m;                          /* current page's track ink, thinned, half thinned */
    uint16_t chord_held;                             /* chord mode: the steps it writes to */
    uint16_t wv_held, wv_latched;                    /* the WEAVE track's keys: the tracks woven now (seq.wv_live) */
    /* 32..63: hottest 32-bit/pointer fields (2-byte [r+N] offsets <= 60) */
    const theme_t *th;
    const bands_t *bd;
    uint32_t btn, keys, btn_used;
    int32_t mr0;
    uint32_t frame;
    const theme_t *k_tp;                             /* the theme k_now .. were made in */
    /* 64..255: remaining scalars (all within 4-byte [r+N] range) */
    uint8_t wv_step;                                 /* WEAVE's Steps: the step held (0xFF none) */
    uint8_t chordmode;                               /* a step held, SEQ tapped: the keys write its chord */
    int8_t oct;                                      /* the keys' octave -4..4 */
    uint8_t grid_low[NTRK];                          /* the Grid's lowest MIDI note + 1, 0 follows the notes shown */
    uint8_t dirty;                                   /* the project changed since it was saved */
    uint8_t px_mode;                                 /* a throw at both groups: PXB_* */
    uint8_t pick_kit, pick_kslot;                    /* a kit track's KIT and SAVE KIT */
    uint8_t scene_pg;                                /* Arrange, Song: the white keys are scenes 1-16 (0) or 17-32 (1) */
    uint8_t len_key;                                 /* a later step held with the first alone, + 1: a tap sets length */
    uint8_t mdr;
    uint8_t any_btn;
    uint8_t msg_kind, msg_no;
    uint8_t bar_want, bar_cut;                       /* the bar chosen, which a shorter track shows its last bar for */
    uint8_t nrem, rem_fx, nchord;
    uint8_t held_pg, held_multi;
    uint8_t freeplay;                                /* Steps, SEQ tapped: the keys play the track */
    uint8_t chord_anchor, chord_pat, chord_pool, chord_down;   /* anchor: the first held step when the editor opened */
    uint8_t srec_origin, srec_trk, srec_pat, srec_down;
    uint8_t rec_held, rec_latched;                   /* REC down while playing (momentary); REC + PLAY latched it */
    uint8_t last_inst;                               /* the instrument track selected last (the FX pages audition it) */
    uint8_t solo_tap_trk, solo_tap_mut;              /* Mix: the last tap's track, the state it changed + 1 */
    uint8_t pick_engine, pick_slot, pick_weave, pick_save;
    uint8_t pick_bt, pick_clear, pick_paste;
    int8_t pick_shift, pick_rot;                     /* SHIFT NOTES' semitones and ROTATE's steps, never 0 */
    uint8_t playing, scene_seen, scene_from, scene_made;
    uint8_t mod_pat, alg_from, mod_from, mod_tap_l, mod_learn;
    uint8_t mpick_t, mpick_p, mpick_k, thr_edit;
    uint8_t sl_k, sl_zoom, sl_start, sl_new, sl_last, sl_on, sl_fixed;
    uint8_t cat_k, cat_n;
    uint16_t wv_last, srec_span, solo_lat;
    uint16_t preset_i, pick_preset;                  /* (more than 255 presets and user slots) */
    uint16_t mod_tap;
    uint32_t act_t, msg_until, undo_tip, touch_until;
    uint32_t play_t, punch_latched, px_held, px_ms, solo_tap_t, sl_keys;
    void (*ask_yes)(void);
    void (*ask_no)(void);
    /* arrays last */
    uint8_t rem[SN], chord[8], pg_last[8];
    uint8_t kmode[NKEYS], knote[NKEYS];              /* each held key: KM_*, its note / scene / fx */
    char msg[2][32];                                 /* (the second part up to 31: "set Weave on the ARP page") */
    char ask_q[48];
    uint32_t sig[5];
    uint32_t btn_t[NB], enc_t[NE], key_t[NKEYS];
} ui LOOM_CR;
#define theme (ui.th)
#define THEME_OF_PROJ() (&THEMES[theme_ix()])
#define AUTOSAVE_OFF 4u                              /* proj.rsv[2]: LOOM-8 saves only when SAVE is pressed */
#define LOOP_FREE 8u                                  /* proj.rsv[2]: a loop throw let go drifts (seq.loop_free) */
#define SCENES_AT_END 2u                              /* proj.rsv[2]: a scene's key waits for T1's pattern's end (bit 0: REC's mode) */
#define SCENES_AT_2 8u                               /* proj.rsv[3]: it waits for every 2 bars, or 4 (before 0.43 a load
                                                      * cleared both: the next bar there) */
#define SCENES_AT_4 16u
#define CC_OUT_OFF 16u                                /* proj.rsv[2]: no MIDI CCs out (midicc.c; on by default) */
#define SCENES_OUT 32u                                 /* proj.rsv[2]: a scene change's Program Change out (midicc.c;
                                                        * off by default, old and new projects alike) */
#define CC_IN_ENDLESS 1u                               /* proj.rsv[3]: CCs in from endless encoders, each a turn
                                                        * (midicc.c cc_delta; absolute by default) */
#define REC_EXTEND 32u                                 /* proj.rsv[3]: REC's MODE extend (rsv[2] bit 0 replace; seq.rec_extend) */
#define REC_OVERDUB 64u                                /* proj.rsv[3]: REC's MODE overdub (none of the three: auto) */
#define OTHER_CH_OFF 128u                              /* proj.rsv[3]: MIDI on channels no track, FX or master is
                                                        * on is ignored (Setup's OTHER CHANS; issue #68) */
NAMES(AUDITION_TEXT, 3, "off", "when stopped", "on");
/* KIT's audition (ui.c kit_tick, #78): a visit to the KIT row; custom (pick_kit NKITS) the track's own kit when it is
 * none of the stored kits (ui.c kit_stored: the factory kits and the user's, by their sounds), first on the row while the
 * visit lasts, kept in the visit's undo step (no RAM of its own) */
static struct { uint8_t soon, on, trk, from, cust; uint32_t t; } kaud;   /* (from: the row's kit before the visit) */
static uint8_t kit_quiet;                                    /* (a visit's later loads: no undo step) */
static uint8_t kit_stored(int trk);
static __attribute__((noinline)) int audition(void)                              /* SETTINGS > PLAYING: 0 off, 1 when stopped (the default), 2 on */
{
    return (int)((proj.rsv[9] / AUD_ALWAYS & 3u) + 1u) % 3;   /* (its two bits: 0 when stopped, AUD_ALWAYS, AUD_NEVER) */
}
#define MOD_VIEW_OFF 2u                                /* proj.rsv[3]: no MOD VIEW (on by default, old FM-1s too) */
#define K_BG theme->bg
#define K_PANEL theme->panel
#define K_PANEL2 theme->panel2
#define K_LINE theme->line
#define K_DIM theme->dim
#define K_FAINT theme->faint
#define K_TEXT theme->text
#define K_NOW_M theme->now_m
#define K_REC theme->rec
#define K_SEL K_TEXT                                  /* the cursor, a held step, the knob last turned */
#define K_NOW (ui.k_n)
#define K_TINT (ui.k_t)
#define K_NOW_T (ui.k_m)                                 /* the playhead on an empty step: the ink half thinned */
#define k_now (ui.k_n)
#define k_tint (ui.k_t)
#define k_mid (ui.k_m)
#define k_th (ui.k_tp)
static uint16_t trk_ink(int t) { return t >= 0 && t < NTRK ? theme->ink[t] : theme->aux; }
static uint16_t ink_mix(uint16_t ink, uint32_t a)    /* the ink at a/16 over the background */
{
    uint32_t pr = K_BG >> 11, pg = K_BG >> 5 & 63u, pb = K_BG & 31u;
    uint32_t r = ink >> 11, g = ink >> 5 & 63u, b = ink & 31u;
    return (uint16_t)(((r * a + pr * (16u - a)) / 16u) << 11 | ((g * a + pg * (16u - a)) / 16u) << 5 |
                      (b * a + pb * (16u - a)) / 16u);
}
static uint16_t trk_tint(int t) { return ink_mix(trk_ink(t), theme->tint); }
static uint16_t col_mix(uint16_t a, uint16_t b, uint32_t s)   /* a moved s/16 of the way to b */
{
    uint32_t ar = a >> 11, ag = a >> 5 & 63u, ab = a & 31u, br = b >> 11, bg = b >> 5 & 63u, bb = b & 31u;
    return (uint16_t)(((ar * (16u - s) + br * s) / 16u) << 11 | ((ag * (16u - s) + bg * s) / 16u) << 5 |
                      (ab * (16u - s) + bb * s) / 16u);
}

/* the pages (the spec's Buttons table): a button opens its first page; SELECT turns them. EDIT: the engine
 * (a drum track: the shown key's knobs) and Play (a drum track: the key's model, random, pan, volume); ENV: the
 * envelope, the filter, the filter envelope (a drum track: the shown key's envelope and filter, then the kit's
 * envelope and the kit's bus filter: four pages); FX: the track's own: its two inserts (a kit's on the whole
 * kit, after its bus filter), its sends and the throws (FX 1 and FX 2 are GLO's since 2026-11-26, after Mix:
 * page_group, grp_page); ARP three with the arp (its page 2, then hold). EDIT on a synth
 * track: the sound first, then how it plays: Engine, Sub where the engine has a second page of knobs (TP_X1..X4:
 * rayon's fall, acid's drive), Play (mode, glide, bend, octave), Play 2 (volume); rayon: Engine, Sub, Ops (P_KMOD),
 * Play, Play 2; knit: Engine, Osc 2 (osc 2's interval, fine, wave, shape), Mod (P_KMOD: sync, sweep, cross, the sub's
 * type), Levels (the Sub page: osc 2's level, sub, noise, analog), Play, Play 2; a kit or an FX track
 * Engine and Play; the conductor Engine, Play (routing), Sub (Follow) */
enum { P_ARRANGE, P_SONG, P_STEPS, P_BAR, P_EUC, P_GRID, P_ENGINE, P_PLAY, P_PLAY2, P_SUB, P_OSC2, P_KMOD, P_ENV, P_FILTER, P_ENV2, P_KITF, P_MENV1, P_MENV2, P_CHARACTER, P_INSERT, P_SENDS,
       P_FX1, P_FX2, P_THROWS, P_LFO, P_LFO2, P_PLAYERS, P_PLAYERS2, P_PLAYERS3, P_WEAVE, P_MIX, P_MASTER, P_MASTER2, P_MFILT, P_MASTER3, P_GLFO, P_SETUP,
       P_VOICES, P_STATUS, P_MOD, P_NOFX, NPAGES };   /* (P_MOD: the MOD track's one page, SEQ's when it is picked; P_NOFX: FX on
                                                 * COND and WEAVE, which take no effects) */
NAMES(PAGE_NAME, NPAGES, "Arrange", "Song", "Steps", "Feel", "Euclid", "Grid", "Engine", "Notes", "Output", "Sub", "Osc 2", "Mod",
                         "Amp Env",
                         "Filter", "Filter Env", "Kit Filter", "Mod Env 1", "Mod Env 2", "Insert 1", "Insert 2", "Sends", "FX 1",
                         "FX 2", "Throws", "LFO", "LFO 2", "Players", "Players 2", "Hold", "Weave", "Mix",
                         "Master EQ", "Master FX", "Master Filter", "Master Out", "LFO", "Setup",
                         "Voices", "Debug", "Lanes", "Effects");
static char *s_cat(char *b, const char *s);
static char *num_s(uint32_t v, char *b);
NAMES(DIR_NAME, NDIR, "forward", "reverse", "ping-pong", "random");   /* (Steps' KNOB 4) */
NAMES(GLFO_SHAPE, NGS + 1, "off", "sine", "triangle", "saw up", "saw down", "square", "random", "pump");
NAMES(GLFO_DEST, NGD, "cutoff", "reso", "pitch", "pan", "volume", "FX 1", "FX 2", "insert 1");
static void glfo_rate_text(int v, char *t)       /* synth.c glfo_hz: 16 bars .. 1/16 synced, then 0.02 .. 10 Hz */
{
    NAMES(GLFO_SYNC, GL_SYNC_N, "16 bars", "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8",
                                "1/16");
    if (v < GL_SYNC_N) {
        s_cat(t, nm_at(GLFO_SYNC, v));
        return;
    }
    {
        uint32_t c = (uint32_t)(0.02f * fm_exp2f((float)(v - GL_SYNC_N) * (8.96578428f / 118.0f)) * 100.0f + 0.5f);
        char *e = num_s(c / 100u, t);
        *e++ = '.';
        *e++ = (char)('0' + c / 10u % 10u);
        *e++ = (char)('0' + c % 10u);
        s_cat(e, T(_Hz));
    }
}
static uint32_t glfo_route(void)                 /* the tracks it moves: bit t */
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    return (uint32_t)(g[TP_LX] & 15u) | (uint32_t)(g[TP_LX2] & 15u) << 4;
}
/* a master page's knob k: its value (fx.h MS_*); Master FX's are its slot's (slot_knobs) */
static int mst_m(int p, int k)                       /* (Throws: KNOB 2 to 4, the three filters, #115) */
{
    return p == P_THROWS ? MS_DFILT + k - 1 : p == P_MASTER ? MS_EQ_LO + k : p == P_MFILT ? MS_DFILT + k : MS_PERC + k;
}
/* Master FX's slot as a track's slot 1 (synth.h TP_SLOT[0]): its knobs' names, ranges and texts as a track's are */
static const uint8_t MS_SLOT[SL_N] = {MS_CTYPE, MS_CAMT, MS_CTONE, MS_CK3, MS_CMIX, MS_CX1, MS_CX2, MS_CX3, MS_CX4};
static void mst_par(uint8_t *par)
{
    for (int i = 0; i < NTP; i++)
        par[i] = 0;
    for (int j = 0; j < SL_N; j++)
        par[TP_SLOT[0][j]] = proj.master[MS_SLOT[j]];
}
static const struct { uint8_t btn, first, n; } PAGE_BTN[] = {
    {B_HOME, P_ARRANGE, 2}, {B_SEQ, P_STEPS, 4}, {B_EDIT, P_ENGINE, 6}, {B_ENV, P_ENV, 6}, {B_FX, P_CHARACTER, 6},
    {B_LFO, P_LFO, 2}, {B_ARP, P_PLAYERS, 4}, {B_GLO, P_MIX, 9}, {B_SEQ, P_MOD, 1}};   /* (ranges; FX 1 and FX 2
                                                     * are GLO's: page_group) */   /* (the last: the MOD track's,
                                                     * page_button) */
#define NPAGE_BTN (sizeof PAGE_BTN / sizeof PAGE_BTN[0])
#define G_GLO 7                                      /* (PAGE_BTN's GLO, EDIT) */
#define G_EDIT 2
#define G_FX 4
static int page_group(int p)
{
    if (p == P_FX1 || p == P_FX2)                    /* (FX 1 and FX 2: GLO's, after Mix) */
        return G_GLO;
    if (p == P_NOFX)
        return G_FX;
    if (p == P_THROWS && proj.trk_sel == AUX_PUNCH)  /* (the THROW track's own page: its EDIT) */
        return G_EDIT;
    for (uint32_t i = 0; i < NPAGE_BTN; i++)
        if (p >= PAGE_BTN[i].first && p < PAGE_BTN[i].first + PAGE_BTN[i].n)
            return (int)i;
    return 0;
}
#define DEBUG_PAGE (DEBUG_BUILD && LOOM_DEBUGPG)
static int group_n(int g);                           /* the pages a button has now (the track decides) */
NAMES(BTN_LABEL, NB, "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                     "PLAY", "REC", "OCT-", "OCT+");

/* the tracks: 1-8, then the aux tracks (the tag's short names, the pages' long ones) */
NAMES(TRACK_NAME, NALLTRK, "T1", "T2", "T3", "T4", "T5", "T6", "T7", "T8", "COND", "THROW",
                           "FX 1", "FX 2", "WEAVE");
NAMES(NOTE_NAME, 12, "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B");
/* the step components (SC_*: the OP-XY's 14, on the white keys with HOME and a step held), their letter on
 * the grid and their name */
static const uint16_t COMP_NAME_OFF[NSC] = {S_NONE, S_PULSE, S_HOLD, S_RATCHET, S_VELOCITY, S_RAMP_UP, S_RAMP_DOWN, S_RANDOM, S_GLIDE, S_BEND, S_TONALITY, S_JUMP, S_CYCLE_LOCK, S_CYCLE_TRICK, S_CYCLE_STEP, S_FLAM};
NAMES(COMP_GLYPH, NSC, "", "P", "H", "M", "V", "^", "v", "?", "~", "B", "T", "J", "L", "C", "S",
                       "F");
NAMES(VEL_VAL, 10, "4", "8", "16", "32", "64", "100", "112", "127", "0", "random");
static const uint16_t RAMP_VAL_OFF[10] = {S_N_2_IN_1_OCT, S_N_3_IN_1_OCT, S_N_4_IN_1_OCT, S_N_5_IN_1_OCT, S_N_6_IN_1_OCT, S_N_2_IN_3_OCT, S_N_3_IN_3_OCT, S_N_4_IN_3_OCT, S_N_5_IN_3_OCT, S_RANDOM};   /* steps over one / three octaves */
NAMES(PORTA_VAL, 10, "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "off", "random");
static const uint16_t BEND_VAL_OFF[10] = {S_DOWN_UP, S_UP_DOWN, S_BUMP_DOWN, S_BUMP_UP, S_SPRING_OUT, S_SPRING_IN, S_FADE_DOWN, S_FADE_UP, S_RANDOM_1, S_RANDOM_2};
static const uint16_t TON_VAL_OFF[10] = {S_IGNORE, S_TRANSPOSE, S_OCT_UP, S_N_5TH_UP, S_N_3RD_UP, S_SEMI_UP, S_SEMI_DOWN, S_SNAP_33, S_SNAP_66, S_SNAP_100};
static const uint16_t JUMP_MOVE_OFF[6] = {S_FORWARD, S_BACK, S_FWD_OR_BACK, S_STAY, S_ALIGN, S_RANDOM};   /* 4..9 */
NAMES(TS_NAME, NTS, "1/2", "1", "2", "3", "4", "5", "6", "8", "16");
NAMES(LIGHTS_NAME, 3, "off", "on", "keys");
/* Setup's CLOCK: the knob's order (internal, receive, send) and the stored SEQ_CLK_* (0, 1 were off, on) */
NAMES(CLOCK_NAME, SEQ_NCLK, "internal", "receive", "send");
static const uint8_t CLOCK_POS[SEQ_NCLK] = {0, 2, 1};                  /* SEQ_CLK_* -> the knob's position */
static const uint8_t CLOCK_AT[SEQ_NCLK] = {SEQ_CLK_INTERNAL, SEQ_CLK_RECEIVE, SEQ_CLK_SEND};
/* REC's CLICK: the knob's order (off, count only, rec only, on) and the stored SEQ_METRO_* (0, 1, 2 were off, rec only, on) */
NAMES(METRO_NAME, SEQ_NMETRO, "off", "count only", "rec only", "on");
static const uint8_t METRO_POS[SEQ_NMETRO] = {0, 2, 3, 1};             /* SEQ_METRO_* -> the knob's position */
static const uint8_t METRO_AT[SEQ_NMETRO] = {SEQ_METRO_OFF, SEQ_METRO_COUNT, SEQ_METRO_REC, SEQ_METRO_ON};
NAMES(ONOFF, 2, "off", "on");
NAMES(LINK_NAME, 9, "off", "T1", "T2", "T3", "T4", "T5", "T6", "T7", "T8");
NAMES(FOLLOW_NAME, NBM, "no", "diatonic", "transpose", "harmony", "degree");
NAMES(CORE2_NAME, 4, "one core", "two cores", "lost", "barred");
NAMES(USBA_NAME, 3, "follows volume", "full level", "stereo");
NAMES(BRAIN_KNOB, 4, "key", "scale", "hear", "snap");

/* the keys: 0 = F3; the white and the black ones in order */
static const uint8_t WHITE_K[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK_K[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
#define KEY_BASE 53                                  /* F3 at octave 0 */
#define PXB_KEY 26                                   /* white 16 on Throws: a throw at both groups (ui.px_mode) */
enum { PXB_ON = 1, PXB_HELD = 2, PXB_USED = 4 };      /* tapped on; held; a throw pressed meanwhile (no tap) */
enum { KM_NONE, KM_PLAY, KM_STEP, KM_SCENE, KM_MUTE, KM_PUNCH, KM_BRAIN, KM_SOUND,
       KM_TRACK, KM_SAVE, KM_SOLO, KM_SCALE, KM_ROUTE, KM_STEPSOUND, KM_IDLE, KM_WEAVE, KM_BARK,
       KM_STEPCHORD };   /* KM_IDLE: does nothing */   /* what a held key does */

/* ui defined above (with theme/band/inks in one struct) */

/* SEL: the screen as a list: the page's knobs, then its actions */
enum { LK_KNOB, LK_MORE, LK_ACTION, LK_PICK, LK_NOTE, LK_HEAD, LK_MENU };   /* LK_NOTE: a line that says what to do;
                                                                    * LK_HEAD: a section's name (neither ever picked);
                                                                    * LK_MENU: a submenu (its id an SM_*), SEL opens it */
enum { A_CLEAR_NOTES, A_CLEAR_LOCKS, A_CLEAR_BOTH, A_COPY_PAT, A_PASTE_PAT, A_DUP_BAR,
       A_ENGINE, A_PRESET, A_SCRAMBLE, A_SAVE_PRESET, A_INIT, A_FOLLOW, A_INSERT_SLOT, A_DELETE_SLOT, A_CLEAR_SONG,
       A_PLAY_SONG, A_NEW_PROJ, A_USB_AUDIO, A_CLEAR_SCENE, A_PANIC, A_EFFECT, A_REMOVE_NOTE,
       A_COUNT_IN, A_PLAYMODE, A_FTYPE, A_FX_HP, A_FX_LP, A_FX_SEND, A_WEAVE, A_THEME, A_PUMP_BY, A_PUMP_REL,
       A_PUMP_ACC, A_LEVEL, A_SCENE_AT, A_SAVE_TO, A_AUTOSAVE, A_RANDOM_SOUNDS, A_MIDI_OUT, A_LOOP_FREE, A_COPY_BAR,
       A_COPY_STEP, A_PASTE_BAR, A_PASTE_STEP, A_PASTE_LOCKS, A_DOUBLE, A_CLEAR_STEP_LOCKS, A_CC_OUT, A_SCENES_OUT,
       A_KIT, A_SAVE_KIT, A_MIDI_CC, A_USB_HOST, A_BT_MIDI, A_BT_AUDIO, A_BT_ADEV, A_BT_DEVICE, A_BT_DEV, A_BT_LOOK,
       A_BT_FORGET, A_BT_DISCONNECT, A_CLEAR, A_ROTATE, A_PASTE, A_COPY_EMPTY, A_CLEAR_BAR,
       A_COPY_SOUND, A_PASTE_SOUND, A_COPY_KEY, A_PASTE_KEY, A_COPY_SCENE, A_PASTE_SCENE, A_DUP_SLOT, A_KIT_FILTER,
       A_SHIFT, A_LARGE_TYPE, A_CC_IN, A_OTHER_CH, A_MOD_VIEW, A_CPU, A_PROJ1, A_PROJ_LAST = A_PROJ1 + NPROJ - 1,
       A_MOD_LANE, A_MOD_REMOVE, A_MOD_CLEAR, A_MOD_TRK, A_MOD_PG, A_MOD_KNOB, A_MOD_ADD, A_MOD_LEARN,
       A_MOD_KIND, A_MOD_TTRK, A_MOD_TPG, A_MOD_TKNOB, A_MOD_TLEARN, A_GO_FX1, A_GO_FX2, A_K1LEVEL, A_KSWTO, A_SLOT_X1, A_SLOT_X2, A_SLOT_X3, A_SLOT_X4,
       A_ME_TGT1, A_ME_SUS1, A_ME_LOOP1, A_ME_TGT2, A_ME_SUS2, A_ME_LOOP2,
       A_SL_ADD, A_SL_REMOVE, A_SL_START, A_SL_SAMPLE, A_MIDI_CH, A_LOOP_LEAD, A_RISE, A_TAIL, A_DEL_BAR, A_CLEAR_STEP,
       A_AUDITION, A_METER, A_CLEAR_SOUND, A_KNOTE, A_SYNC, A_LOOP_BAR, A_CUT,
#if FM1B_USB_DRIVE
       A_CARD,                                      /* (LOOM-8 SD: CARD, with USB PORT host) */
#endif
#if FM1B_MAPPS
       A_REC_SAMPLE,                                /* (LOOM-8 SD: the sampler m-app, and back: ui.c sampler_open) */
#endif
       NACTIONS };   /* (A_ME_*: the mod envelopes' rows,
                                                     * set as A_SLOT_X* are) */   /* (A_SLOT_X*: a slot page's
                                                     * extras; A_GO_FX*: Sends' way to GLO's FX 1, FX 2) */
static const char METER_NAME[NMETER][5] = {"4/4", "3/4", "5/4", "6/4", "7/4", "6/8", "7/8", "12/8"};   /* (MET_*) */
_Static_assert(sizeof ACTION_NAME_OFF / sizeof ACTION_NAME_OFF[0] == NACTIONS, "ACTION_NAME_OFF matches NACTIONS");
NAMES(CLEAR_WHAT, 3, "notes", "locks", "notes and locks");
_Static_assert(NACTIONS <= 160, "pick_sets bitmask fits 5x32");
/* a pick ALGORITHM sets at once (a setting: SEL does nothing there, #140), as against a choice SEL then carries out */
static int pick_sets(int a)
{
#define PS_BIT(x, w) (((unsigned)(x) >> 5) == (w) ? (1u << ((x) & 31)) : 0u)
#if FM1B_USB_DRIVE
#define PS_CARD(w) PS_BIT(A_CARD, w)
#else
#define PS_CARD(w) 0u
#endif
#define PS_WORD(w) ( \
    PS_BIT(A_FOLLOW, w) | PS_BIT(A_USB_AUDIO, w) | PS_BIT(A_COUNT_IN, w) | PS_BIT(A_THEME, w) | \
    PS_BIT(A_LARGE_TYPE, w) | PS_BIT(A_PLAYMODE, w) | PS_BIT(A_FTYPE, w) | PS_BIT(A_FX_HP, w) | \
    PS_BIT(A_FX_LP, w) | PS_BIT(A_FX_SEND, w) | PS_BIT(A_PUMP_BY, w) | PS_BIT(A_PUMP_REL, w) | \
    PS_BIT(A_PUMP_ACC, w) | PS_BIT(A_LEVEL, w) | PS_BIT(A_SCENE_AT, w) | PS_BIT(A_AUTOSAVE, w) | \
    PS_BIT(A_MIDI_OUT, w) | PS_BIT(A_MIDI_CH, w) | PS_BIT(A_LOOP_FREE, w) | PS_BIT(A_CC_OUT, w) | \
    PS_BIT(A_SCENES_OUT, w) | PS_BIT(A_MIDI_CC, w) | PS_BIT(A_USB_HOST, w) | PS_BIT(A_KIT_FILTER, w) | \
    PS_BIT(A_CC_IN, w) | PS_BIT(A_OTHER_CH, w) | PS_BIT(A_MOD_VIEW, w) | PS_BIT(A_CPU, w) | \
    PS_BIT(A_MOD_TRK, w) | PS_BIT(A_MOD_PG, w) | PS_BIT(A_MOD_KNOB, w) | PS_BIT(A_MOD_KIND, w) | \
    PS_BIT(A_MOD_TTRK, w) | PS_BIT(A_MOD_TPG, w) | PS_BIT(A_MOD_TKNOB, w) | PS_BIT(A_K1LEVEL, w) | \
    PS_BIT(A_KSWTO, w) | PS_BIT(A_METER, w) | PS_BIT(A_LOOP_LEAD, w) | PS_BIT(A_RISE, w) | PS_BIT(A_TAIL, w) | \
    PS_BIT(A_AUDITION, w) | PS_BIT(A_SLOT_X1, w) | PS_BIT(A_SLOT_X2, w) | PS_BIT(A_SLOT_X3, w) | \
    PS_BIT(A_SLOT_X4, w) | PS_BIT(A_ME_TGT1, w) | PS_BIT(A_ME_SUS1, w) | PS_BIT(A_ME_LOOP1, w) | \
    PS_BIT(A_ME_TGT2, w) | PS_BIT(A_ME_SUS2, w) | PS_BIT(A_ME_LOOP2, w) | PS_BIT(A_KNOTE, w) | PS_BIT(A_SYNC, w) | \
    PS_BIT(A_CUT, w) | PS_BIT(A_BT_AUDIO, w) | PS_BIT(A_BT_MIDI, w) | \
    PS_CARD(w))
    static const uint32_t M[5] = {PS_WORD(0), PS_WORD(1), PS_WORD(2), PS_WORD(3), PS_WORD(4)};
#undef PS_WORD
#undef PS_CARD
#undef PS_BIT
    return (unsigned)a < NACTIONS && (M[(unsigned)a >> 5] >> (a & 31) & 1u);
}
/* a MIDI track's eight rows of A_MIDI_CC: each knob's CC (ui.c list_midi_knob reads the digit back) */
NAMES(MIDI_CC_ROW, 8, "KNOB 1 CC", "KNOB 2 CC", "KNOB 3 CC", "KNOB 4 CC", "KNOB 5 CC",
                      "KNOB 6 CC", "KNOB 7 CC", "KNOB 8 CC");
/* the weave's ways (pattern.h WV_*): what this pattern keeps of itself */
NAMES(WEAVE_NAME, NWV, "bars", "steps", "rhythm", "pitch");
#define LIST_ROWS 42                  /* (HOME's, EDIT's: their pages' knobs, their actions, the sections' names; knit's the longest: 42 since Play 2's GROUP) */
#define LIST_SHOWN 10                 /* rows of LIST_RH on the screen (a section's name is LIST_HH) */
#define LIST_RH (LARGE ? 26 : 20)     /* (large type: taller rows, about seven on the screen) */
#define LIST_HH (LARGE ? 20 : 14)
#if LOOM_CARD
/* the card's files browser's state (drawn by draw_fb below; driven by ui.c fb_*) */
#define FB_MAX 256                                   /* a folder's rows, at most (".." included) */
#define FB_NAME 64                                   /* a row's name kept for drawing (the screen shows ~30: its end kept) */
#define FB_FULL_H (2 * LIST_RH)                      /* (the picked row's whole name: two lines under the rows) */
#define FB_ROWS ((LIST_SHOWN * 20 - FB_FULL_H) / LIST_RH)   /* (LIST_VIS: in large type, fewer) */
static struct {
    uint8_t on, trk, up;                             /* up: a ".." row first (a folder inside /samples) */
    uint8_t sfz;                                     /* 1: a multisample's instruments (the card's .sfz files), not WAVs */
    uint16_t p;                                      /* the knob's parameter */
    int16_t n, sel, top, ctop, fsel, usev;           /* rows; picked; first shown; names from; full's row; value */
    int32_t use;                                     /* the file in use's place in the list (-1 none), for value usev */
    char dir[CLIB_PATH];                             /* the folder: "" (/samples) or "a/b/" */
    uint32_t pos[FB_MAX];                            /* each row's place in the card's list */
    uint8_t fold[FB_MAX];                            /* 1: a folder */
    char name[LIST_SHOWN][FB_NAME];   /* the rows shown, top first */
    char full[CLIB_PATH];                            /* the picked row's whole name */
} cfb;
static int list_row_sample(int r);                /* (below: a SEL list's row, a sample knob's) */
static int32_t fb_fit(int32_t x, int32_t y, const felucca_font_t *f, const char *s, int32_t w, uint16_t c);
static const char *fb_dir_name(void)              /* the open folder's own name (its last part) */
{
    static char b[FB_NAME];
    uint32_t n = 0, a = 0;
    while (cfb.dir[n])
        n++;
    if (n)
        n--;                                         /* (its "/") */
    a = n;
    while (a && cfb.dir[a - 1] != '/')
        a--;
    uint32_t k = 0;
    for (uint32_t i = a; i < n && k < sizeof b - 1u; i++)
        b[k++] = cfb.dir[i];
    b[k] = 0;
    return b;
}
#endif
static struct {
    uint8_t open, n, sel, top;
    uint8_t step_sel;                                /* the step menu owns the SEL selection until it closes */
    uint8_t bt;                                      /* a Bluetooth list instead of the page's: 1 audio, 2 MIDI devices
                                                      * (BLUETOOTH's: HOME goes back there) */
    uint8_t sub;                                     /* the submenu open (SM_*), SM_TOP: the button's own list */
    struct {
        const char *name;
        union {
            char val[28];
            struct { char label[27]; uint8_t note; } remove;
        };
        uint8_t kind, id, off, two;                  /* two: a switch (1 off, 2 on); off: dimmed, SEL says why */
    } row[LIST_ROWS];
} lst LOOM_CR;
static int row_opens(int i);
/* the submenus: GLO's PROJECTS and SETTINGS (BLUETOOTH, MIDI, SCREEN, PLAYING; ADVANCED in a debug build) and a
 * page's knobs (SM_PAGE + the page) under a list's actions. HOME goes up one */
enum { SM_TOP, SM_PROJECTS, SM_SETTINGS, SM_BT, SM_MIDI, SM_SCREEN, SM_PLAYING, SM_ADVANCED, SM_LFOT, SM_MORE_NOTES, SM_PAGE = 64 };   /* (SM_LFOT: the LFO's targets) */
NAMES(SM_NAME, SM_MORE_NOTES + 1, "", "Projects", "Settings", "Bluetooth", "MIDI", "Screen",
                            "Playing", "Advanced", "LFO Target", "More Notes");
static int sm_parent(int s) { return s >= SM_BT && s <= SM_ADVANCED ? SM_SETTINGS : SM_TOP; }
static const char *list_title(void);                /* (below: the list's name, in the header) */

/* the undo: one stage, whatever was changed last (HOME + REC swaps it back, HOME + PLAY swaps again: redo): a
 * pattern with its locks, a track's sound (or T2-T8 at once), the master, the arrangement (song, scenes, weave), or a
 * track's slice points */
enum { U_PAT, U_SOUND, U_MASTER, U_ARR, U_CUTS };
#define UNDO_LANES 25                     /* (a pattern's lanes, one a page of 64 steps: as many as fit beside the song's stage) */
static struct {
    uint8_t valid, redo, kind, trk, n, pt, nl, rsv;
    uint32_t t;
    union {
        struct { tpat_t pat; step_t st[PAGE_STEPS]; lane_t lane[UNDO_LANES]; } p;   /* (pat's settings; its steps
                                                      * in st: pat.pg[0] 1 if it had them, pg[1..] unused) */
        trk_t s[NTRK - 1];
        struct { trk_t s; cuts_t cut; } sc;          /* U_CUTS: cut, a track's points (v[0] 0: none). PASTE SOUND's
                                                      * U_SOUND (nl 1): its sound and them */
        uint8_t master[NMS];
        struct { song_t song; scene_t scene[NSCENE]; wvpat_t weave[NPATT]; } a;
    } u;
} undo LOOM_CR;
/* steps being moved (a step held, OCT-/OCT+: ui.c step_move) or just pasted: where they came from and how far they are.
 * The undo's stage holds the pattern as it was before, so each press puts back what they were over */
static struct {
    uint8_t on, copy;                                /* copy: PASTE STEP's, from src of track strk's pattern spt */
    uint8_t rot;                                     /* ROTATE: the pattern's every step, not set's */
    uint8_t snd;                                     /* a kit: the sound moved, 0xFF the whole step */
    uint8_t base, first;                             /* the bar's first step they were held on, the first key */
    uint8_t src, strk, spt;
    uint16_t set, keys;                              /* the keys held then (bits); keys: those still down */
    int16_t d;                                       /* steps moved so far */
} smv;
enum { CK_PAT, CK_BAR, CK_STEP };
NAMES(RISE_NAME, NRISE, "off", "1 bar", "2 bars", "4 bars");   /* a song slot's riser (seq.c) */
NAMES(TAIL_NAME, NTAIL, "cut", "1 beat", "1 bar", "2 bars");
NAMES(END_NAME, NENDING, "none", "riser", "cut");   /* how a slot ends (slot_ending) */
NAMES(CUT_NAME, NCUT, "off", "1 beat", "2 beats", "1 bar");   /* the silence at a slot's end (slot_cut) */
static uint8_t loop_lead = 4;                    /* LOOP LEAD-IN: the bars before the change a loop of it plays
                                                 * (SEQ + PLAY on Song; 2, 4 or 8; not saved) */
static uint8_t clip_ok, clip_trk, clip_pat, clip_kind, clip_from;   /* COPY PATTERN / BAR / STEP: which (CK_*: the
                                                 * bar's or the step's first step), read at PASTE (no copy kept: the
                                                 * pool is short) */
static uint8_t snd_clip, key_clip, key_clip_k, scene_clip;   /* COPY SOUND (the track + 1), COPY DRUM (the kit track + 1,
                                                 * its key), COPY SCENE (the scene + 1): read at PASTE, as above */

/* ---------------------------------------------------------- helpers --- */
static int smp_index(const uint8_t *p)               /* its sample (TP_E1), past the last: the last, as the engine plays */
{
    return p[TP_E1] < smp_slots() ? p[TP_E1] : smp_slots() - 1;
}
static char *num_s(uint32_t v, char *b)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
    return b;
}
static char *num_i(int32_t v, char *b)
{
    if (v < 0) {
        *b++ = '-';
        v = -v;
    }
    return num_s((uint32_t)v, b);
}
static char *s_cat(char *b, const char *s)
{
    char t[TXT_MAX];
    s = txt(s, t);
    while (*s)
        *b++ = *s++;
    *b = 0;
    return b;
}
static __attribute__((noinline)) char *s_cat2(char *b, const char *a, const char *c) { return s_cat(s_cat(b, a), c); }
static __attribute__((noinline)) char *s_num(char *b, const char *p, uint32_t v) { return num_s(v, s_cat(b, p)); }
static __attribute__((noinline)) char *s_num_s(char *b, uint32_t v, const char *s) { return s_cat(num_s(v, b), s); }
static __attribute__((noinline)) char *bpe_cat_num(char *b, int16_t off, uint32_t v) { return num_s(v, bpe_cat(b, off)); }
static uint32_t hash_u(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static __attribute__((noinline)) uint32_t hash_tag(uint32_t tag) { return hash_u(2166136261u, tag); }
static __attribute__((noinline)) uint32_t hash_tag2(uint32_t tag, uint32_t v) { return hash_u(hash_tag(tag), v); }
static __attribute__((noinline)) uint32_t hash_bytes(uint32_t h, const uint8_t *p, int n)
{
    for (int i = 0; i < n; i++)
        h = hash_u(h, p[i]);
    return h;
}
static uint32_t hash_s(uint32_t h, const char *s)
{
    if (txt_packed(s))                               /* (its place says which) */
        return hash_u(h, (uint32_t)(uintptr_t)s);
    while (s && *s)
        h = hash_u(h, (uint8_t)*s++);
    return h;
}
static uint32_t s_len(const char *s)
{
    char t[TXT_MAX];
    uint32_t n = 0;
    s = txt(s, t);
    while (s[n])
        n++;
    return n;
}
static int s_eq(const char *a, const char *b)
{
    char ta[TXT_MAX], tb[TXT_MAX];
    a = txt(a, ta), b = txt(b, tb);
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
static char *upcase(char *s)
{
    for (char *c = s; *c; c++)
        if (*c >= 'a' && *c <= 'z')
            *c = (char)(*c - 32);
    return s;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
#include "seq/chords.h"
static const char *chord_shape_name(const uint8_t *notes, int n);
#include "bt.c"                                      /* Bluetooth audio and MIDI devices: their state, their words */
static char *note_name(int n, char *b)               /* "C4" (60), "Eb3" */
{
    char *e = s_cat(b, nm_at(NOTE_NAME, (n % 12 + 12) % 12));
    return num_i(n / 12 - 1, e);
}
static const int8_t SIN32[32] = {0, 20, 38, 56, 71, 83, 92, 98, 100, 98, 92, 83, 71, 56, 38, 20,
                                 0, -20, -38, -56, -71, -83, -92, -98, -100, -98, -92, -83, -71, -56, -38, -20};
static int32_t sin100(uint32_t k) { return SIN32[k & 31u]; }
static int32_t cos100(uint32_t k) { return SIN32[(k + 8u) & 31u]; }

/* a rounded box; the corners anti-aliased (each corner pixel by its distance from the corner's centre) */
static void cv_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
#ifdef GFX_AUDIT
    gfx_audit_box(x, y, w, h);
#endif
    if (r > h / 2)
        r = h / 2;
    if (r > w / 2)
        r = w / 2;
    if (r < 1) {
        cv_rect(x, y, w, h, c);
        return;
    }
    cv_rect(x, y + r, w, h - 2 * r, c);
    cv_rect(x + r, y, w - 2 * r, r, c);
    cv_rect(x + r, y + h - r, w - 2 * r, r, c);
    for (int32_t j = 0; j < r; j++)
        for (int32_t i = 0; i < r; i++) {
            float dx = (float)r - ((float)i + 0.5f), dy = (float)r - ((float)j + 0.5f), d2 = dx * dx + dy * dy;
            float cov = (float)r + 0.5f - (d2 > 1.0f ? f_sqrt1(d2) : 1.0f);
            uint32_t a = cov >= 1.0f ? 256u : cov <= 0.0f ? 0u : (uint32_t)(cov * 256.0f);
            cv_blend(x + i, y + j, c, a);                     /* the four corners, mirrored */
            cv_blend(x + w - 1 - i, y + j, c, a);
            cv_blend(x + i, y + h - 1 - j, c, a);
            cv_blend(x + w - 1 - i, y + h - 1 - j, c, a);
        }
}
static void cv_frame(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c, uint16_t in)
{
    cv_round(x, y, w, h, r, c);
    cv_round(x + 1, y + 1, w - 2, h - 2, r > 0 ? r - 1 : 0, in);
}
static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(cx - text_w(f, s) / 2, y, f, s, c);
}
static void text_r(int32_t xr, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(xr - text_w(f, s), y, f, s, c);
}
static int32_t cap_y(int32_t top, int32_t h, const felucca_font_t *f)
{
    int32_t c2 = f == &FONT_L ? 28 : f == &FONT_M ? 21 : f->data || f == &LFONT_M ? 14 : 2 * f->base - 15;   /* (large type's) */
    return (2 * top + h - 1 - c2) >> 1;
}
static int32_t text_fit(int32_t x, int32_t y, const felucca_font_t *f, const char *s, int32_t w, uint16_t c)
{
    char b[48], t[TXT_MAX];
    uint32_t n;
    s = txt(s, t);
    for (n = 0; n < sizeof b - 1u && s[n]; n++)
        b[n] = s[n];
    b[n] = 0;
    loom_track |= lt_on && text_w(f, b) > w;         /* (large type: too wide, the letters 1 px closer first) */
    while (n && text_w(f, b) > w)
        b[--n] = 0;
#ifdef GFX_AUDIT
    if (s[n])                                        /* (the layout audit: a text cut to fit is cut off on the screen) */
        ga_report("CUT TO FIT", s, b, x, y + cv_oy);
#endif
    x = cv_text(x, y, f, b, c);
    loom_track = 0;
    return x;
}
static uint32_t s_find_sp(const char *s)            /* the first space's place (the end: none) */
{
    uint32_t i = 0;
    while (s[i] && s[i] != ' ')
        i++;
    return i;
}
/* a knob's name as it is shown, however its table spells it ("TEMPO", "low cut"): a capital on each word ("Low Cut",
 * "Bits/Rate"), an abbreviation (ABBR: add a new one there) whole ("Send To FX 2"). A SEL list's names stay in capitals */
#define LABEL_MAX 24
static const char *label(const char *s, char *b)     /* b: LABEL_MAX */
{
    static const char ABBR[] = "FX  CC HP LP FM ";
    char t[TXT_MAX];
    uint32_t n = 0;
    s = txt(s, t);
    while (s[n] && n < LABEL_MAX - 1u) {
        const uint32_t len = s_find_sp(s + n);
        int up = 0;
        for (const char *a = ABBR; *a; a += s_find_sp(a) + 1u) {
            uint32_t i = 0;
            while (i < len && a[i] == (s[n + i] & ~32))
                i++;
            up |= i == len && a[i] == ' ';
        }
        for (uint32_t e = n + len + 1u; s[n] && n < e && n < LABEL_MAX - 1u; n++) {
            const char c = s[n];
            b[n] = (char)((c | 32) < 'a' || (c | 32) > 'z' ? c : up || !n || b[n - 1] < '0' ? c & ~32 : c | 32);
        }
    }
    b[n] = 0;
    return b;
}
static uint32_t s_find_c(const char *s, char c)    /* the first c's place past the first letter (0: none) */
{
    for (uint32_t i = 1; s[0] && s[i]; i++)
        if (s[i] == c)
            return i;
    return 0;
}
static int upper_only(const char *s)
{
    while (*s)
        if ((uint8_t)*s++ > 95u)
            return 0;
    return 1;
}
static int32_t wrap_do(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, const char *s, uint16_t c, int draw)
{
    char line[48];
    while (*s) {
        uint32_t n = 0, cut = 0;
        while (s[n] && n < sizeof line - 1u) {
            line[n] = s[n];
            line[n + 1] = 0;
            if (text_w(f, line) > w)
                break;
            n++;
            if (!s[n] || s[n] == ' ')
                cut = n;
        }
        if (!cut)
            cut = n ? n : 1;
        line[cut] = 0;
        if (draw)
            cv_text(x, y, f, line, c);
        y += f->h > 17 ? f->h + 1 : 17;           /* (a line's pitch: 17, a larger face its height) */
        s += cut;
        while (*s == ' ')
            s++;
    }
    return y;
}

/* Compact 4-arg drawing primitives (fits pi32v2 r0..r3 with zero stack spill and zero per-call &theme/&FONT_* loads). */
enum {
    CK_BG, CK_PANEL, CK_PANEL2, CK_LINE, CK_FAINT, CK_DIM, CK_TEXT, CK_NOW_M, CK_REC,
    CK_NOW, CK_TINT, CK_NOW_T, CK_AUX
};
#define CK_SEL CK_TEXT
_Static_assert(__builtin_offsetof(theme_t, rec) == __builtin_offsetof(theme_t, bg) + 8 * sizeof(uint16_t),
               "theme_t palette order matches CK_BG..CK_REC");
static uint16_t ui_col(uint32_t c)
{
    c &= 15u;
    if (c < 9u)
        return (&theme->bg)[c];
    return c == CK_NOW ? k_now : c == CK_TINT ? k_tint : c == CK_AUX ? theme->aux : k_mid;
}
static const felucca_font_t COMPACT_FONT = {.h = 11, .last = 126, .px = 10, .base = 9};
enum { FT_XS, FT_S, FT_B, FT_M, FT_L, FT_LXS, FT_LS, FT_LB, FT_LM, FT_S_CAP, FT_B_LS, FT_XS_LS, FT_COMPACT };
static const felucca_font_t *ui_font(uint32_t f)
{
    static const felucca_font_t *const FX[5] = {&LFONT_L, &LFONT_XS, &LFONT_S, &LFONT_B, &LFONT_M};
    f &= 15u;
    if (f < 4u)
        return lt_f[f];
    if (f == FT_COMPACT)
        return &COMPACT_FONT;
    if (f == FT_S_CAP)
        return lt_on ? &LFONT_XS : lt_f[1];
    if (f == FT_B_LS)
        return lt_on ? &LFONT_S : lt_f[2];
    if (f == FT_XS_LS)                               /* (the setting, not lt_on: Steps draws with that off) */
        return ui.lg ? &LFONT_S : &LFONT_XS;
    return FX[f < 9u ? f - 4u : 1u];
}
#define S16(x) (__builtin_constant_p(x) ? (int32_t)(int16_t)(x) : (int32_t)(x))
#define AL_L 0u
#define AL_C (1u << 8)
#define AL_R (2u << 8)
#define FSPEC(f, a, c) ((int32_t)((uint32_t)(c) | ((uint32_t)(f) << 4) | (uint32_t)(a)))
#define FCAP(f, a, c, h) S16((uint32_t)FSPEC(f, a, c) | ((uint32_t)(h) << 10))
static inline uint32_t fwcap_w(int32_t w) { return (uint32_t)(w > 0 ? (w < 255 ? w : 255) : 0); }
#define FWCAP(f, w, c, h) ((uint32_t)(c) | ((uint32_t)(f) << 4) | \
    ((__builtin_constant_p(w) ? (uint32_t)(w) : fwcap_w(w)) << 8) | ((uint32_t)(h) << 16))
#define FWCAP_C(f, w, c, h) (FWCAP(f, w, c, h) | (1u << 22))
#define HRC(h, r, c) S16((uint32_t)(c) | ((uint32_t)(h) << 4) | ((uint32_t)(r) << 12))
#define HFR(h, r, fg, bg) ((uint32_t)(fg) | ((uint32_t)(h) << 4) | ((uint32_t)(r) << 12) | ((uint32_t)(bg) << 16))
static __attribute__((noinline)) void ui_r(int32_t x, int32_t y, int32_t w, int32_t hrc)
{
    const uint32_t u = (uint32_t)hrc;
    const int32_t h = (int32_t)((u >> 4) & 255u), r = (int32_t)((u >> 12) & 15u);
    const uint16_t c = ui_col(u);
    if (r)
        cv_round(x, y, w, h, r, c);
    else
        cv_rect(x, y, w, h, c);
}
static __attribute__((noinline)) void ui_hline(int32_t x, int32_t y, int32_t w) { ui_r(x, y, w, HRC(1, 0, CK_LINE)); }
#define WHR(w, h, r) (((r) || (h) >= 128) ? (int32_t)((uint32_t)(w) | ((uint32_t)(h) << 8) | ((uint32_t)(r) << 16)) : S16((uint32_t)(w) | ((uint32_t)(h) << 8)))
static __attribute__((noinline)) void cv_box(int32_t x, int32_t y, int32_t whr, uint16_t c)
{
    const uint32_t u = (uint32_t)whr;
    const int32_t w = (int32_t)(u & 255u), h = (int32_t)((u >> 8) & 255u), r = (int32_t)((u >> 16) & 31u);
    if (r)
        cv_round(x, y, w, h, r, c);
    else
        cv_rect(x, y, w, h, c);
}
static __attribute__((noinline)) void ui_fr(int32_t x, int32_t y, int32_t w, uint32_t hfr)
{
    cv_frame(x, y, w, (int32_t)((hfr >> 4) & 255u), (int32_t)((hfr >> 12) & 15u),
             ui_col(hfr), ui_col(hfr >> 16));
}
static __attribute__((noinline)) int32_t ui_t(int32_t x, int32_t y, const char *s, int32_t fc)
{
    const uint32_t u = (uint32_t)fc;
    const felucca_font_t *f = ui_font(u >> 4);
    const uint16_t col = ui_col(u);
    const uint32_t bh = (u >> 10) & 63u, al = (u >> 8) & 3u;
    if (bh)
        y = cap_y(y, (int32_t)bh, f);
    if (al == 1u)
        x -= text_w(f, s) / 2;
    else if (al == 2u)
        x -= text_w(f, s);
    return cv_text(x, y, f, s, col);
}
#define ui_tb(x, y, at, fc) ui_t(x, y, TXT(at), fc)
static __attribute__((noinline)) int32_t ui_tf(int32_t x, int32_t y, const char *s, uint32_t wfc)
{
    const felucca_font_t *f = ui_font(wfc >> 4);
    const int32_t mw = (int32_t)((wfc >> 8) & 255u);
    const uint32_t bh = (wfc >> 16) & 63u;
    if (bh)
        y = cap_y(y, (int32_t)bh, f);
    if (wfc & (1u << 22)) {
        const int32_t tw = text_w(f, s);
        x -= (tw < mw ? tw : mw) / 2;
    }
    return text_fit(x, y, f, s, mw, ui_col(wfc));
}
static __attribute__((noinline)) int32_t ui_wrap(int32_t x, int32_t y, const char *s, uint32_t wfc)
{
    return wrap_do(x, y, (int32_t)((wfc >> 8) & 255u), ui_font(wfc >> 4), s, ui_col(wfc), 1);
}
static __attribute__((noinline)) int32_t ui_tw(uint32_t ft, const char *s) { return text_w(ui_font(ft), s); }
#define SEP_W 13
static int32_t segs_w(const felucca_font_t *f, const char *s)
{
    char b[48];
    int32_t w = 0;
    uint32_t n = 0;
    for (;; s++) {
        if (*s == '|' || *s == '>' || !*s) {
            b[n] = 0;
            w += text_w(f, b);
            n = 0;
            if (!*s)
                return w;
            w += SEP_W;
        } else if (n < sizeof b - 1u)
            b[n++] = *s;
    }
}
static int32_t segs(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    char b[48];
    uint32_t n = 0;
    for (;; s++) {
        if (*s == '|' || *s == '>' || !*s) {
            b[n] = 0;
            x = cv_text(x, y, f, b, c);
            n = 0;
            if (!*s)
                return x;
            if (*s == '>')
                for (int j = 0; j < 7; j++)
                    ui_r(x + 4 + (j < 4 ? j : 6 - j), y + 6 + j, 2, HRC(1, 0, CK_FAINT));
            else
                cv_box(x + 5, y + 8, WHR(3, 3, 1), c);
            x += SEP_W;
        } else if (n < sizeof b - 1u)
            b[n++] = *s;
    }
}

/* --------------------------------------------------------- the model --- */
/* the bands, top to bottom: the header, the main band (a page's picture), the tag, the knobs, the hints (the
 * encoders' line, the footer). Large type (Setup > SEL > LARGE TYPE, gfx_loom.c loom_type) gives the header, the
 * tag and the knobs more room and the picture less; the hints stay where and as they are. No band keeps a margin at
 * the screen's edges: the glass has its own frame */
static const bands_t BANDS[] = {{20, 20, 124, 144, 14, 158, 50, 208, 224, 0},
                                {27, 27, 89, 116, 24, 140, 68, 208, 224, 0},
                                {27, 27, 105, 132, 24, 156, 68, 224, 224, 0}};    /* (large, Steps: one hint row) */
static const bands_t COMPACT_BANDS[] = {{20, 20, 166, 186, 13, 199, 26, 225, 225, 1}, /* (regular melody) */
                                        {27, 27, 143, 170, 20, 190, 35, 225, 225, 1}, /* (large melody) */
                                        {24, 24, 153, 177, 13, 190, 35, 225, 225, 1}, /* (large drums: 11 rows of 12 px) */
                                        {20, 20, 157, 177, 13, 190, 35, 225, 225, 1}}; /* (regular drums) */
#define band (ui.bd)
#define large_on (ui.lg)
#define HDR_H (band->hdr_h)
#define MAIN_Y (band->main_y)
#define MAIN_H (band->main_h)
#define TAG_Y (band->tag_y)
#define TAG_H (band->tag_h)                          /* the small font's descenders fit */
#define KNB_Y (band->knb_y)
#define KNB_H (band->knb_h)
#define ENC_Y (band->enc_y)
#define FOOT_Y (band->foot_y)
#define LARGE large_on                               /* large type on (gfx_loom.c lt_on) */
#define PILL_O_H (LARGE ? 24 : 20)
static int32_t pill_o(int32_t x, int32_t y, int32_t w, const char *s, uint16_t c, uint16_t fg)
{
    const int32_t h = PILL_O_H;                  /* (large type: its 20 px face touched a 20 px pill) */
    if (!w)
        w = text_w(&FONT_S, s) + 16;
    cv_round(x, y, w, h, 6, c);
    ui_r(x + 1, y + 1, w - 2, HRC(h - 2, 5, CK_BG));
    text_c(x + w / 2, cap_y(y, h, &FONT_S), &FONT_S, s, fg);
    return x + w;
}
#define PIC_H (MAIN_H - 32)                          /* an engine's picture under its name */
#define PLOT_Y 12                                    /* a curve's top and height, the line that names it 3 px under it */
#define PLOT_H (MAIN_H - 36)
static __attribute__((noinline)) int32_t ly_c(int32_t ab) { return (int32_t)(LARGE ? ((uint32_t)ab >> 8) & 255u : (uint32_t)ab & 255u); }
#define LY(a, b) ((__builtin_constant_p(a) && __builtin_constant_p(b) && (uint32_t)(a) < 256u && (uint32_t)(b) < 256u) \
                  ? ly_c(S16((uint32_t)(a) | ((uint32_t)(b) << 8))) : (LARGE ? (b) : (a)))
#define MY(y) (LARGE ? (y) * 89 / 120 : (y))       /* a y in the main band, scaled to large type's shorter band */
#define F_CAP (&LFONT_XS)                            /* a page's explanation ("tracks that follow"): small in large type
                                                      * too, as the hints */
enum { AL_INFO, AL_DONE, AL_UNDO, AL_REDO, AL_ASK, AL_NO };

static int sel_trk(void) { return proj.trk_sel < NALLTRK ? proj.trk_sel : 0; }
static int mod_sel(void) { return proj.trk_sel == AUX_MOD; }   /* the MOD track picked (sel_trk: T1's, unused there) */
static int is_aux(int t) { return t >= NTRK; }
static int is_seqt(int t) { return t < NSEQT; }
static int step_note_page(int p) { return p == P_STEPS || p == P_GRID; }
static int steps_page(int p) { return step_note_page(p) || p == P_BAR; }
static int is_drum(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE; }
static int is_midi(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_MIDI; }   /* (no sound: notes and CCs
                                                                                         * out, synth.h EG_MIDI) */
static int is_knit(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_KNIT; }
static int is_rayon(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_RAYON; }
static int is_tulle(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_TULLE; }
static int is_lace(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_LACE; }
static int is_tartan(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_TARTAN; }
static int is_acid(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_ACID; }   /* (its 303's own envelope:
                                                                                         * no Filter Env page) */
/* the Slices page (P_SUB on a slice track), there while its SLICES knob is custom (never a lock's or an LFO's: not a
 * lock editor's page either). Its sample (0: none, or too short for two slices: no edits), the points in effect at
 * custom, how many slices and the one selected (from 0) */
static int slices_on(int t)
{
    return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_SLICE && proj.trk[t].par[TP_E2] == SL_CUSTOM && !ui.lockpg;
}
static int sl_page(void) { return ui.page == P_SUB && slices_on(sel_trk()); }
static const smp_t *cuts_smp(int trk)
{
    const smp_t *sm = trk >= 0 && trk < NTRK && proj.trk[trk].par[TP_ENGINE] == EG_SLICE ? smp_get(smp_index(proj.trk[trk].par)) : 0;
    return sm && sm->n >= 2u * SMP_CUT_MIN ? sm : 0;
}
#define SL_ZOOM 4                                    /* x1 << 4 at most */
typedef struct { const smp_t *s; smp_pts_t pt; int n, k, from; } sl_t;
static int sl_now(sl_t *v)                           /* 0: no such sample */
{
    v->s = cuts_smp(sel_trk());
    if (!v->s)
        return 0;
    v->pt = engine_cuts_pts(sel_trk(), v->s, &v->from);
    v->n = sl_slices(v->pt, SL_CUSTOM);
    v->k = ui.sl_k < v->n ? ui.sl_k : v->n - 1;
    return 1;
}
/* a page's name: a drum track's Play page is its Key page, its Filter Env page the key's */
static int step_held(void) { return steps_page(ui.page) && ui.held && is_seqt(sel_trk()); }   /* the knobs: the step's */
static const char *page_name_of(int p, int trk)
{
    static const struct { uint8_t eg, pg; name_t name; } OV[] = {
        {EG_DRUMLINE, P_PLAY, NM(Sound)}, {EG_ACID, P_ENV, NM(Envelope)}, {EG_DRUMLINE, P_PLAY2, NM(Sends)},
        {EG_DRUMLINE, P_SUB, NM(Engine_2)}, {EG_MIDI, P_SUB, NM(Engine_2)}, {EG_SAMPLE, P_SUB, NM(Loop)},
        {EG_KNIT, P_SUB, NM(Levels)}, {EG_RAYON, P_KMOD, NM(Ops)}, {EG_TULLE, P_KMOD, NM(Grain)},
        {EG_LACE, P_SUB, NM(Exciter)}, {EG_TARTAN, P_SUB, NM(Voices)}, {EG_TARTAN, P_KMOD, NM(Morph)},
    };
    if (trk == AUX_WEAVE && p == P_ENGINE)
        return T(Weave);
    if (trk == AUX_BRAIN && p == P_SUB)
        return T(Follow);
    if (trk == AUX_BRAIN && p == P_PLAY)             /* (which tracks follow it: black keys 1-8) */
        return T(Routing);
    if (trk < NTRK) {
        const uint8_t eg = proj.trk[trk].par[TP_ENGINE];
        if (p == P_PLAYERS3 && eg != EG_DRUMLINE && proj.trk[trk].par[TP_PLAYER] % NPL == PL_RAND)
            return T(Players_3);                      /* (the arp's page 3 is Hold) */
        if (p == P_SUB && slices_on(trk))
            return T(Slices);
        for (uint32_t i = 0; i < sizeof OV / sizeof OV[0]; i++)
            if (OV[i].eg == eg && OV[i].pg == p)
                return TXT(OV[i].name);
    }
    return nm_at(PAGE_NAME, p % NPAGES);
}
/* the filter type the Filter pages' PRESETS and their list turn: a drum track's key's own (its Envelope and
 * Filter pages), the kit bus's (Kit env, Kit Filter), else the voice filter's */
static int ftype_param(int trk, int page)
{
    if (is_drum(trk) && (page == P_ENV || page == P_FILTER || page == P_ENV2))
        return TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE);
    return TP_FTYPE;
}
static int is_fx(int t) { return t == AUX_FX1 || t == AUX_FX2; }
static int cur_scene(void) { return seq.scene < NSCENE ? seq.scene : 0; }
static int cur_pat(int t) { return is_seqt(t) ? seq.ppat[t] % NPATT : 0; }
static __attribute__((noinline)) int pat_none(int t) { return t >= 0 && t < NTRK && pats.scene[cur_scene()].pat[t] == PAT_NONE; }   /* ("-": no pattern) */
static tpat_t *tpat(int t) { return &pats.pat[is_seqt(t) ? t : 0][cur_pat(t)]; }
/* Global-free UI-layer wrappers for &pats / pats.lane (eliminates 6 B address loads, 5th-arg spills, and pat_st inlining). */
static __attribute__((noinline)) const step_t *pst(const tpat_t *tp, int i) { return pat_st(&pats, tp, i); }
static __attribute__((noinline)) step_t *pstw(tpat_t *tp, int i) { return pat_stw(&pats, tp, i); }
static __attribute__((noinline)) int lfind(int trk, int pat, int param, int step) { return lane_find(pats.lane, trk, pat, param, step); }
static int step_lock_value(int trk, int pat, int param, int step)
{
    const int ln = lfind(trk, pat, param, step);
    return ln < 0 ? LOCK_NONE : pats.lane[ln].val[LV(step)];
}
static int step_o2_wave(int trk, int pt, int step)
{
    const int lock = step_lock_value(trk, pt, TP_O2WAVE, step);
    return lock == LOCK_NONE ? proj.trk[trk].par[TP_O2WAVE] : lock;
}
static __attribute__((noinline)) int lalloc(int trk, int pat, int param, int step) { return lane_alloc(pats.lane, trk, pat, param, step); }
static __attribute__((noinline)) void lclear(int k) { lane_clear(pats.lane, k); }
static __attribute__((noinline)) int mval(int k, int step) { return mod_val_at(pats.lane, k, step); }
static __attribute__((noinline)) int mlpg(int k, int step) { return mod_lane_pg(pats.lane, k, step); }
static __attribute__((noinline)) int mlpgw(int k, int step) { return mod_lane_pgw(pats.lane, k, step); }
static int playing(void) { return seq.playing; }
#define NCIN 4                                       /* the count-in's choices (proj.rsv[0]): off, 1 bar, 2 bars, on note */
#define CIN_NOTE 3
static int recording(void) { return seq.rec || seq.rec_wait || ui.rec_armed; }
static int page_btn_held(int b);
/* a kit's EDIT pages: the white keys put the key shown (black keys pick it) on the bar's steps, as Steps does; while
 * recording, or with EDIT held, they play the kit as before */
static int kit_edit_steps(void)
{
    int t = sel_trk();
    return is_drum(t) && PAGE_BTN[page_group(ui.page)].btn == B_EDIT && !recording() && !page_btn_held(B_EDIT);
}
static int step_shown(int i) { return ui.bar * 16 + i; }
#define STEP_TAP_MS 700u                         /* a step's key let go sooner: a tap */
static int step_length_pending(void)
{
    const int end = ui.len_key - 1;
    return end >= 0 && !ui.held_used && (ui.held >> end & 1u) &&
           plat_ms() - ui.key_t[WHITE_K[end]] < STEP_TAP_MS;
}

/* MIDI note 0 marks an empty sequencer note. */
enum { GRID_PITCHES = 25, GRID_LOW_MIN = 1, GRID_LOW_MAX = 128 - GRID_PITCHES, GRID_F = KEY_BASE % 12 };

static int grid_low_note(int trk)
{
    int note = KEY_BASE;   /* an empty bar starts at F3, regardless of the notes chosen or played */
    if (is_aux(trk))
        return note;
    if (ui.grid_low[trk])
        return clampi(ui.grid_low[trk] - 1, GRID_LOW_MIN, GRID_LOW_MAX);
    if (!pat_none(trk)) {
        for (int i = step_shown(0); i < step_shown(16) && i < tp_len(tpat(trk)); i++) {
            const int n = pst(tpat(trk), i)->note[0];
            if (n > 0 && n <= 127) {
                note = n;
                break;
            }
        }
    }
    /* Start on the F at or below the first note, including the clipped ends of the MIDI range. */
    return clampi((note + 12 - GRID_F) / 12 * 12 + GRID_F - 12, GRID_LOW_MIN, GRID_LOW_MAX);
}

static void grid_pitch_text(int low, char *text)
{
    const int high = low + GRID_PITCHES - 1;
    char *end = s_cat(note_name(low, text), "-");
    num_i(high / 12 - 1, end);
}
/* LOOP BAR: the bar track trk loops, or will from the next bar line (seq_bar_go); -1 none */
static int bar_loop(int trk)
{
    const seq_trk_t *tr = &seq.t[trk];
    const int q = tr->bq_go != 0xFF, f = q ? tr->bq_f : tpat(trk)->lstart, e = q ? tr->bq_e : tpat(trk)->lend;
    return f || e ? f / 16 : -1;
}
/* the page shown, by what its knobs edit: "Step 5" or "3 steps" while held (the knobs show the first's) */
static const char *page_title(void)
{
    static char t[12];
    const int n = __builtin_popcount(ui.held);
    if (!step_held())
        return page_name_of(ui.page, sel_trk());
    if (n > 1)
        s_num_s(t, (uint32_t)n, T(_steps));
    else
        s_num(t, T(Step_), (uint32_t)step_shown(ui.held_first) + 1u);
    return t;
}
static step_t *chord_step(int t, int i)              /* chord mode's held cell i: in the bar and pattern it began in */
{
    return pstw(&pats.pat[is_seqt(t) ? t : 0][ui.chord_pat % NPATT], (ui.chord_anchor & ~15) + i);
}
static int home_held(void) { return ui.btn >> B_HOME & 1u; }
/* REC's MODE: 0 auto (no bit: a project saved before it was there opens in it), 1 overdub (proj.rsv[3] REC_OVERDUB),
 * 2 replace (rsv[2] bit 0), 3 extend (rsv[3] REC_EXTEND): seq.rec_auto, rec_replace, rec_extend */
static int rec_mode(void)
{
    return proj.rsv[2] & 1u ? 2 : proj.rsv[3] & REC_EXTEND ? 3 : proj.rsv[3] & REC_OVERDUB ? 1 : 0;
}
static void rec_mode_set(int m)
{
    proj.rsv[2] = (uint8_t)((proj.rsv[2] & ~1u) | (m == 2));   /* (bit 1: SCENES_AT_END) */
    proj.rsv[3] = (uint8_t)((proj.rsv[3] & ~(REC_EXTEND | REC_OVERDUB)) | (m == 3 ? REC_EXTEND : m == 1 ? REC_OVERDUB : 0));
    seq.rec_auto = (uint8_t)(m == 0);
    seq.rec_replace = (uint8_t)(m == 2);
    seq.rec_extend = (uint8_t)(m == 3);
}
/* REC held: its knobs are the record settings while stopped and on Steps and Bar; on a sound page while playing,
 * the page's own, recorded as they turn (a punch-in of motion, as the keys punch in notes) */
static int list_proj(void);
static int rec_settings(void)                        /* (not on a saved project's row: REC deletes it) */
{
    return (ui.btn >> B_REC & 1u) && !home_held() && list_proj() < 0 && (!playing() || steps_page(ui.page));
}
static int kit_slot(int t)                           /* a kit track's place among the kits (scene_t kmute), -1 none */
{
    int k = 0;
    if (!is_drum(t))
        return -1;
    for (int i = 0; i < t; i++)
        k += is_drum(i);
    return k < NKITM ? k : -1;
}
static int pl_lock_page(void) { return ui.lockpg >= P_PLAYERS + 1 && ui.lockpg <= P_PLAYERS3 + 1; }   /* (a held step's) */
static int step_player_from_lock(int trk, int lock)
{
    return lock < NPL ? lock : proj.trk[trk].par[TP_PLAYER] % NPL;
}
static int step_player(int trk, int pt, int step)
{
    return step_player_from_lock(trk, step_lock_value(trk, pt, TP_PLAYER, step));
}
static int remembered_step_notes(int player, const uint8_t **notes)
{
    static const uint8_t middle_c = 60;
    *notes = player == PL_RAND && !ui.nrem ? &middle_c : ui.rem;
    return player == PL_RAND || !ui.nrem ? 1 : ui.nrem;
}
/* a track's player (a kit has none); on a held step's Players pages, the step's own when it has a lock (the pages
 * follow it: an arp's second page on a step locked to arp) */
static int pl_type(int t)
{
    if (is_aux(t) || is_drum(t))
        return PL_OFF;
    if ((pl_lock_page() || ui.trickpg) && t == sel_trk())   /* (its tricks too: the dots count its pages) */
        return step_player(t, cur_pat(t), step_shown(ui.held_first));
    return proj.trk[t].par[TP_PLAYER] % NPL;
}
static int inst_trk(void) { return is_aux(sel_trk()) ? ui.last_inst % NTRK : sel_trk(); }   /* the keys' instrument */
static int fx_page(int p) { return p == P_FX1 || p == P_FX2; }
/* the track a page's knobs edit: the FX pages their effect track, Character and Sends the instrument */
static int page_trk(int p)
{
    return p == P_FX1 ? AUX_FX1 : p == P_FX2 ? AUX_FX2 : p == P_SENDS || p == P_CHARACTER || p == P_INSERT ? inst_trk()
                                                                                                  : sel_trk();
}
/* the slot pages (one layout, one code: Insert 1 and 2, FX 1 and 2, Master FX): a page's slot (0, 1) and track, Insert
 * 1 slot 1 and Insert 2 slot 2 of the instrument, FX 1 / 2 their effect track's slot 1, Master FX the master's (trk
 * -1); slot_vals its values (Master FX's into mp, mst_par) */
static int slot_page(int p, int *trk)
{
    *trk = p == P_FX1 ? AUX_FX1 : p == P_FX2 ? AUX_FX2 : p == P_MASTER2 ? -1 : inst_trk();
    return p == P_INSERT;
}
static int slot_pg(int p) { return p == P_CHARACTER || p == P_INSERT || fx_page(p) || p == P_MASTER2 ? p : -1; }
static int fx_pg(int t) { return t == AUX_FX1 ? P_FX1 : P_FX2; }   /* an effect track's own page */
static int list_slot_pg(void) { return slot_pg(ui.page) >= 0 ? ui.page : fx_pg(sel_trk()); }   /* (an FX track's EDIT) */
static void mst_par(uint8_t *par);
static const uint8_t *slot_vals(int pg, uint8_t *mp, int *trk, int *q)
{
    *q = slot_page(pg, trk);
    if (*trk >= 0)
        return proj.trk[*trk].par;
    mst_par(mp);
    return mp;
}
static const uint8_t *mod_shown(int trk, const uint8_t *par, uint8_t *buf, int n);
static int kit_x_page(int t)                         /* a kit whose key shown has eight knobs: its
                                                      * knobs 5..8 on Engine 2 (TP_DRUMX) */
{
    return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE &&
           dm_knobs(proj.trk[t].par[TP_DRUM(ui.dsound % DL_NSOUND, DP_MODEL)] % NDM) > 4;
}
static int x_page(int t)                             /* the engine has a second page of knobs (TP_X1..X4) */
{
    int e = t < NTRK ? proj.trk[t].par[TP_ENGINE] : -1, m = t < NTRK ? proj.trk[t].par[TP_E4] % NSM : 0;
    return e == EG_RAYON || e == EG_KNIT || e == EG_MIDI || e == EG_ACID || e == EG_TULLE || e == EG_LACE ||
           e == EG_TARTAN || (e == EG_SAMPLE && (m == SM_LOOP || m == SM_PINGPONG)) ||   /* (the
                                                                                     * sample's loop page: looping) */
           slices_on(t) || kit_x_page(t);
}
/* Page list and count for button group g on the current track (single source of truth for group_n & grp_page). */
static __attribute__((noinline)) int grp_pages(int g, const uint8_t **out)
{
    static const uint8_t P_ENG1[] = {P_ENGINE};
    static const uint8_t P_BRN[] = {P_ENGINE, P_PLAY, P_SUB};
    static const uint8_t P_KNP[] = {P_ENGINE, P_OSC2, P_KMOD, P_SUB, P_PLAY, P_PLAY2};
    static const uint8_t P_RYP[] = {P_ENGINE, P_SUB, P_KMOD, P_PLAY, P_PLAY2};
    static const uint8_t P_SUB4[] = {P_ENGINE, P_SUB, P_PLAY, P_PLAY2};
    static const uint8_t P_ENP[] = {P_ENV, P_FILTER, P_ENV2, P_MENV1, P_MENV2};
    static const uint8_t P_ACID[] = {P_ENV, P_FILTER, P_MENV1, P_MENV2};
    static const uint8_t P_FXP[] = {P_CHARACTER, P_INSERT, P_SENDS, P_THROWS};
    static const uint8_t P_ARPP[] = {P_PLAYERS, P_WEAVE, P_PLAYERS2, P_PLAYERS3};
    static const uint8_t P_ARPO[] = {P_PLAYERS, P_WEAVE, P_PLAYERS2};
    static const uint8_t P_ARPK[] = {P_PLAYERS, P_WEAVE};
    static const uint8_t P_WVO[] = {P_WEAVE};
    static const uint8_t P_THR[] = {P_THROWS}, P_NFX[] = {P_NOFX, P_THROWS};
#if FM1B_SD
    static const uint8_t P_GLP[] = {P_MIX, P_FX1, P_FX2, P_MASTER, P_MASTER2, P_MFILT, P_MASTER3, P_GLFO, P_VOICES, P_STATUS};
#else
    static const uint8_t P_GLP[] = {P_MIX, P_FX1, P_FX2, P_MASTER, P_MASTER2, P_MFILT, P_MASTER3, P_GLFO, P_STATUS};
#endif
    const int trk = sel_trk(), b = PAGE_BTN[g].btn;
    *out = 0;
    switch (b) {
    case B_SEQ:
        if (trk == AUX_WEAVE)
            return 1;
        if (is_aux(trk) && PAGE_BTN[g].first == P_STEPS)
            return 3;
        return PAGE_BTN[g].n;
    case B_EDIT:
        if (trk == AUX_PUNCH) { *out = P_THR; return 1; }
        if (trk == AUX_WEAVE) return 1;
        if (trk == AUX_BRAIN) { *out = P_BRN; return 3; }
        if (is_aux(trk)) return 2;
        if (is_knit(trk)) { *out = P_KNP; return 6; }
        if (is_rayon(trk) || is_tulle(trk) || is_tartan(trk)) { *out = P_RYP; return 5; }
        if (x_page(trk)) { *out = P_SUB4; return 4; }
        return 3;
    case B_ENV:
        if (is_midi(trk)) { *out = P_ENG1; return 1; }
        if (is_drum(trk)) return 4;
        if (is_acid(trk)) { *out = P_ACID; return 4; }
        *out = P_ENP; return 5;
    case B_LFO:
        if (!is_aux(trk) && proj.trk[trk].par[TP_LTYPE] == LT_OFF) return 1;
        return PAGE_BTN[g].n;
    case B_FX:
        if (is_midi(trk) || trk == AUX_PUNCH) { *out = P_THR; return 1; }
        if (trk == AUX_BRAIN || trk == AUX_WEAVE) { *out = P_NFX; return 2; }   /* (no sound of their own to put through one) */
        *out = P_FXP; return 4;
    case B_GLO:
        *out = P_GLP;
        return DEBUG_PAGE ? (int)sizeof P_GLP : (int)sizeof P_GLP - 1;
    case B_ARP:
        if (is_aux(trk)) { *out = P_WVO; return 1; }
        if (is_drum(trk) || pl_type(trk) == PL_OFF) { *out = P_ARPK; return 2; }
        if (pl_type(trk) == PL_ARP || pl_type(trk) == PL_RAND) { *out = P_ARPP; return 4; }
        *out = P_ARPO; return 3;
    default:
        return PAGE_BTN[g].n;
    }
}
static int group_n(int g)
{
    const uint8_t *p;
    return grp_pages(g, &p);
}
/* a track's weave (its settings' rsv[0..2]): the track woven in + 1 (0: none), its pattern, the rule */
static int wv_from(int t) { return t < NSEQT && proj.trk[t].rsv[0] <= NSEQT ? proj.trk[t].rsv[0] : 0; }
static int wv_pat(int t) { return proj.trk[t].rsv[1] % NPATT; }
static int wv_rule(int t) { return proj.trk[t].rsv[2] % NWV; }
static int wv_cued(int t) { return proj.trk[t].rsv[3] & 1u; }   /* PLAYS: 0 always, 1 only on the WEAVE track */
/* a track's group, drums or melodic: the throws it takes, its fills, the master filter it goes through. A kit's always
 * drums; a synth track's Play 2 GROUP (proj.trk[t].rsv[3] bits 1-2: 0 its engine's, a slice track drums and the rest
 * melodic; 1 drums; 2 melodic: a project saved before has 0, the throws as they were) */
#define GRP_SHIFT 1
static int trk_drums(int t)
{
    unsigned g = proj.trk[t].rsv[3] >> GRP_SHIFT & 3u;
    return t < NTRK && (proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE || g == 1u ||
                        (g != 2u && proj.trk[t].par[TP_ENGINE] == EG_SLICE));
}
static int grp_knob(int t) { return t < NTRK && !is_drum(t) && !is_midi(t); }   /* (Play 2's KNOB 1) */
/* the arp's KEYS (its Hold page's KNOB 2; proj.trk[t].rsv[3] bit 3): notes, or chords: each key gives the arp the
 * strum's chord on that key (seq.h player_t arp_chords; #50) */
#define ARP_CHORDS 8u
static int arp_chords(int t) { return (proj.trk[t].rsv[3] & ARP_CHORDS) != 0; }
/* the arp's STEPS (the same page's KNOB 4; rsv[3]'s high four bits: 2..16 as 1..15; 0 never set, 16): its HITS, KNOB 3
 * (TP_RUP), are spread over them. Set with the first hits, so a project from before them, whose TP_RUP a random player
 * may have left there, has none (project.c project_load) */
static int arp_steps(int t) { const int n = proj.trk[t].rsv[3] >> 4; return n ? n + 1 : ARP_STEPS; }
static void arp_steps_set(int t, int n) { proj.trk[t].rsv[3] = (uint8_t)((proj.trk[t].rsv[3] & 15u) | (unsigned)(n - 1) << 4); }
static int wv_kind(int t) { return t == AUX_PUNCH ? WK_FX : is_drum(t) ? WK_KIT : WK_MEL; }
/* "T2 P5": track t's pattern p (0-based); its end */
static __attribute__((noinline)) char *trk_pat(char *o, int t, int p)
{
    return s_num(s_cat(o, nm_at(TRACK_NAME, t)), " P", (uint32_t)p + 1u);
}
static int grp_page(int g, int i)
{
    const uint8_t *p;
    const int n = grp_pages(g, &p);
    return p ? p[i >= 0 && i < n ? i : 0] : PAGE_BTN[g].first + i;
}
static int grp_index(int p)
{
    int g = page_group(p), n = group_n(g);
    for (int i = 0; i < n; i++)
        if (grp_page(g, i) == p)
            return i;
    return -1;
}
/* a wave's or a drift's LFO moves one target (TP_LDEST's module, TP_LX its control): LFO's KNOB 4, TP_LX, turns through all
 * the modules' (ui.c lfo_turn), and LFO 2's KNOB 1, TP_LDEST, only its start, on each note or free */
static int lfo_aims(const uint8_t *par) { return tp_lfo_aims(par[TP_LTYPE] % NLT); }
static int lfo_page_param(int page, int k, int type)
{
    static const int8_t P[2][4] = {{TP_LTYPE, TP_LSPEED, TP_LAMT, TP_LDEST}, {TP_LX, TP_LX2, -1, -1}};
    if (tp_lfo_aims(type) && ((page == P_LFO && k == 3) || (page == P_LFO2 && !k)))
        return page == P_LFO ? TP_LX : TP_LDEST;
    return P[page == P_LFO2][k];
}
static int step_lfo_type(int trk, int pt, int step)
{
    const int lock = step_lock_value(trk, pt, TP_LTYPE, step);
    return lock == LOCK_NONE ? proj.trk[trk].par[TP_LTYPE] : lock;
}
static int step_lfo_dest(int trk, int pt, int step, int type)
{
    const int lock = step_lock_value(trk, pt, TP_LDEST, step);
    return lock == LOCK_NONE ? tp_lfo_base(proj.trk[trk].par, TP_LDEST, type) : lock;
}
static int step_lfo_page(int page) { return page == P_LFO || page == P_LFO2; }
static int step_lfo_pages(void)
{
    const int trk = sel_trk();
    return step_lfo_type(trk, cur_pat(trk), step_shown(ui.held_first)) == LT_OFF ? 1 : 2;
}
static void step_lfo_context(uint8_t *par, int trk, int pt, int step)
{
    const int type = step_lfo_type(trk, pt, step);
    par[TP_LTYPE] = (uint8_t)type;
    par[TP_LDEST] = (uint8_t)step_lfo_dest(trk, pt, step, type);
}
/* the TP_* a page's knob k edits, -1 none */
static int tp_page_param(int p, int k, int trk)
{
    static const int8_t M[][4] = {                    /* (a row a page, from P_ENGINE to P_MIX) */
        {TP_E1, TP_E2, TP_E3, TP_E4}, {TP_VMODE, TP_PORTA, TP_BEND, TP_OCT}, {-1, -1, -1, TP_VOLUME},
        {TP_X1, TP_X2, TP_X3, TP_X4}, {-1, -1, -1, -1}, {-1, -1, -1, -1},   /* (Osc 2, Mod: knit's, below) */
        {TP_A, TP_D, TP_S, TP_R},
        {TP_CUT, TP_RES, TP_FENV, TP_KTRK}, {TP_FA, TP_FD, TP_FS, TP_FR}, {TP_CUT, TP_RES, TP_FENV, TP_KTRK},
        {-1, -1, -1, -1}, {-1, -1, -1, -1},        /* (Mod Env 1, 2: past the int8 table, below) */
        {-1, -1, -1, -1}, {-1, -1, -1, -1},        /* (Insert 1, 2: their slots', below) */
        {TP_SEND1, TP_SEND2, TP_PAN, TP_LEVEL},
        {TP_E1, TP_E2, TP_E3, TP_E4}, {TP_E1, TP_E2, TP_E3, TP_E4}, {-1, -1, -1, -1},
        {-1, -1, -1, -1},
        {-1, -1, -1, -1}, {TP_PLAYER, TP_P1, TP_P2, TP_P3}, {TP_AP1, TP_AP2, TP_AP3, TP_AP4},
        {TP_P4, -1, -1, -1}, {-1, -1, -1, -1}, {TP_SEND1, TP_SEND2, TP_PAN, TP_LEVEL}};
    if (p < P_ENGINE || p > P_MIX || p == P_THROWS || p == P_WEAVE || k < 0 || k > 3)
        return -1;
    if (fx_page(p) || ((p == P_CHARACTER || p == P_INSERT) && !is_aux(trk)))   /* a slot's three knobs and its mix (the
                                                      * effect tracks' own whatever trk is) */
        return TP_SLOT[p == P_INSERT][k == 3 ? SL_MIX : SL_K1 + k];
    if (p == P_MENV1 || p == P_MENV2) {              /* attack, decay, release, amount (TARGET, SUSTAIN, LOOP: the
                                                      * SEL list's, list_menv): sustain 0 by default, so an ADR */
        static const uint8_t MK[4] = {ME_A, ME_D, ME_R, ME_AMT};
        return is_aux(trk) || is_drum(trk) || is_midi(trk) ? -1 : TP_ME(p - P_MENV1, MK[k]);
    }
    if (p == P_SENDS)                                /* (a kit's: the key's own, below) */
        return is_aux(trk) ? -1 : is_drum(trk) && k < 2 ? TP_DRUM(ui.dsound % DL_NSOUND, DP_SEND1 + k)
                                                        : M[p - P_ENGINE][k];
    if (p == P_CHARACTER || p == P_INSERT)
        return -1;
    if (is_aux(trk)) {
        if (p == P_MIX)                              /* (the conductor and the throws: no sound, no fader) */
            return k == 3 && is_fx(trk) ? TP_CMIX : -1;
        if (trk == AUX_BRAIN && (p == P_ENGINE || p == P_SUB))   /* key, scale, link, snap; the Follow page: its track */
            return p == P_SUB ? (k ? -1 : TP_E1) : k < 3 ? TP_E2 + k : TP_BSNAP;
        if (p == P_ENGINE)
            return is_fx(trk) ? tp_page_param(P_FX1, k, trk) : (trk == AUX_PUNCH || trk == AUX_WEAVE) && k ? -1 : TP_E1 + k;
        if (p == P_PLAY && is_fx(trk)) {             /* an FX track's page 2: high-pass, low-pass, the feed into FX 2 */
            static const int8_t F2[4] = {TP_FENV, TP_CUT, TP_SEND2, -1};
            return k == 2 && trk != AUX_FX1 ? -1 : F2[k];
        }
        return -1;
    }
    if (is_drum(trk)) {
        static const struct { uint8_t pg; int8_t dp[4]; } DPG[] = {
            {P_ENGINE, {DP_K1, DP_K2, DP_K3, DP_K4}},
            {P_PLAY,   {DP_MODEL, DP_RANDOM, DP_PAN, DP_VOLUME}},
            {P_ENV,    {DP_ATTACK, DP_HOLD, DP_DECAY, DP_LAG}},
            {P_FILTER, {DP_CUT, DP_RES, DP_FENV, DP_DRIVE}},
            {P_PLAY2,  {DP_SEND1, DP_SEND2, -1, -1}},
        };
        const int key = ui.dsound % DL_NSOUND;
        if (p == P_SUB)                              /* the key's knobs 5..8 (a model's with eight) */
            return kit_x_page(trk) ? TP_DRUMX(key, k) : -1;
        for (uint32_t i = 0; i < sizeof DPG / sizeof DPG[0]; i++)
            if (DPG[i].pg == p)
                return DPG[i].dp[k] < 0 ? -1 : TP_DRUM(key, DPG[i].dp[k]);
        if (p == P_MIX)                              /* (a kit has no track sends: FX, Sends has its keys') */
            return k < 2 ? -1 : M[p - P_ENGINE][k];
        if (p == P_ENV2)                             /* the key's filter envelope: attack, decay, its reach (Filter's env) */
            return k < 2 ? TP_DFE(key, k) : k == 2 ? TP_DRUM(key, DP_FENV) : -1;
        if (p >= P_PLAYERS && p <= P_PLAYERS3)       /* a kit: its drums' players are no parameters (kp_knobs) */
            return -1;
    }
    if (p == P_SUB && (!x_page(trk) || slices_on(trk)))   /* (the Slices page's are the track's points: sl_knobs) */
        return -1;
    if (is_midi(trk) && (p == P_PLAY || p == P_PLAY2)) {   /* MIDI's as they were: volume on Play, the octave alone */
        static const int8_t MP[2][4] = {{TP_VMODE, TP_PORTA, TP_BEND, TP_VOLUME}, {TP_OCT, -1, -1, -1}};
        return MP[p == P_PLAY2][k];
    }
    if (step_lfo_page(p))
        return lfo_page_param(p, k, proj.trk[trk].par[TP_LTYPE]);
    if (p == P_PLAY2 && k == 2)                      /* a synth's low cut, beside its volume (a kit: none) */
        return is_drum(trk) || is_midi(trk) ? -1 : TP_HPF;
    if (is_knit(trk) && p == P_SUB)                  /* knit's Levels: osc 2, sub, noise, analog (its volume: Play 2) */
        return k < 3 ? TP_X2 + k : TP_KANALOG;
    if (p == P_KMOD)                                 /* knit's Mod page: sync, sweep, cross, the sub's type; rayon's
                                                      * Ops page: how ops 3 and 4 join, op 3's ratio, depth, feedback */
        return is_knit(trk) || is_tartan(trk) ? TP_KSYNC + k : is_rayon(trk) ? TP_ROPS + k
             : is_tulle(trk) && k < 2 ? TP_KSYNC + k : -1;
    if (p == P_OSC2) {                               /* knit's osc 2: its interval, fine tune, wave, shape (past the
                                                      * int8 table) */
        static const uint16_t O2[4] = {TP_X1, TP_O2FINE, TP_O2WAVE, TP_O2SHAPE};
        return is_knit(trk) ? O2[k] : -1;
    }
    if (pl_type(trk) == PL_RAND) {                  /* random: P1..P3, AP1..AP4, octave */
        if (p == P_PLAYERS)
            return TP_PLAYER + k;
        if (p == P_PLAYERS2)
            return TP_AP1 + k;
        if (p == P_PLAYERS3)
            return k == 0 ? TP_P4 : k == 1 ? TP_RUP : -1;   /* the octaves down and up */
    }
    if (p == P_PLAYERS2 && pl_type(trk) == PL_ECHO)   /* the echo's: pitch, speed, gate, chance */
        return k ? TP_AP1 + k - 1 : TP_P4;
    if (p == P_PLAYERS2 && pl_type(trk) != PL_ARP)
        return k == 0 ? TP_P4 : -1;
    if (p == P_PLAYERS3 && pl_type(trk) != PL_ARP)
        return -1;
    if (p == P_PLAYERS3 && k == 2)                  /* the arp's hits */
        return TP_RUP;
    return M[p - P_ENGINE][k];
}

/* a pen for smooth curves: pen_to draws an anti-aliased line from the last point (pen_up lifts it) */
/* bands taller than the canvas (app.h APP_CANVAS_PX: 40 rows) draw in strips: the band's rows r0 .. r0 + CV_ROWS - 1, the
 * drawing as it would be on the whole band (cv_oy: the offset; cv_y0, cv_y1: the strip's rows), sent to its own rows */
#define CV_ROWS ((int32_t)(APP_CANVAS_PX / 240u))
static void strip_begin(int32_t band_h, int32_t r0, uint16_t bg)
{
    int32_t n = band_h - r0 < CV_ROWS ? band_h - r0 : CV_ROWS;
    cv_begin(240, (uint32_t)n, bg);
    cv_oy = -r0, cv_y0 = 0, cv_y1 = n;
#ifdef GFX_AUDIT
    ga_lo = -r0, ga_hi = band_h - r0, ga_quiet = r0 > 0;   /* (the first strip audits the whole band) */
#endif
}
typedef struct { float x, y, px, py; int down, steep; } pen_t;   /* (px, py: the last segment's start; steep: its axis,
                                                                 * -1 none yet) */
static void pen_up(pen_t *p) { p->down = 0; }
static void pen_to(pen_t *p, float x, float y, uint16_t c)
{
    if (p->down) {
        int st = f_abs(y - p->y) > f_abs(x - p->x);
        if (p->steep >= 0 && st != p->steep)     /* the curve turns to the other axis: the last segment's end column too */
            cv_line_ex(p->px, p->py, p->x, p->y, c, 1.7f, 1);
        p->steep = cv_line_ex(p->x, p->y, x, y, c, 1.7f, 0);
        p->px = p->x, p->py = p->y;
    } else
        p->steep = -1;
    p->x = x, p->y = y, p->down = 1;
}
static __attribute__((noinline)) void pen_oval_n(float cx, float cy, float rx, float ry, uint32_t nc)
{
    const int n = (int)(nc >> 16);
    const uint16_t c = (uint16_t)nc;
    pen_t pn = {0};
    for (int k = 0; k <= n; k++) {
        float t = (float)k / (float)n;
        pen_to(&pn, cx + rx * fm_sin_turns(t + 0.25f), cy + ry * fm_sin_turns(t), c);
    }
}
#define pen_oval(cx, cy, rx, ry, c) pen_oval_n((cx), (cy), (rx), (ry), (24u << 16) | (uint32_t)(c))
static float ease_exp(float t)                       /* 1 -> 0 along an exponential, reaching 0 at t = 1 */
{
    static const float E4 = 0.0183156f;              /* exp(-4) */
    return (fm_expf(-4.0f * t) - E4) / (1.0f - E4);
}

/* ---------------------------------------------------------- alerts --- */
#define AL_X 27
static void alert_box(int kind)
{
    const uint32_t fill = kind == AL_ASK ? CK_REC : kind == AL_NO ? CK_PANEL2 : CK_PANEL;
    const uint32_t edge = kind == AL_ASK || kind == AL_NO ? CK_TEXT : CK_DIM;
    const uint32_t mark = kind == AL_ASK ? CK_REC : CK_BG;
    int32_t bx = 5, by = (HDR_H - 16) / 2;
    ui_r(0, 0, 240, HRC(HDR_H, 7, edge));
    ui_r(1, 1, 238, HRC(HDR_H - 2, 6, fill));
    ui_r(bx, by, 16, HRC(16, 8, edge));
    if (kind == AL_DONE) {
        for (int j = 0; j < 3; j++)
            ui_r(bx + 4 + j, by + 7 + j, 2, HRC(2, 0, mark));
        for (int j = 0; j < 5; j++)
            ui_r(bx + 7 + j, by + 9 - j, 2, HRC(2, 0, mark));
    } else if (kind == AL_UNDO || kind == AL_REDO) {
        int f = kind == AL_REDO, o = f ? -1 : 1;
        ui_r(bx + 5 + o, by + 5, 6, HRC(2, 0, mark));
        ui_r(bx + (f ? 4 : 10) + o, by + 5, 2, HRC(6, 0, mark));
        ui_r(bx + 5 + o, by + 9, 6, HRC(2, 0, mark));
        for (int j = 0; j < 3; j++)
            cv_rect(bx + (f ? 13 - j : 2 + j) + o, by + 6 - j, 1, 2 * j + 1, ui_col(mark));
    } else
        ui_t(bx + 8, by, kind == AL_ASK ? "?" : kind == AL_NO ? "!" : "i", FCAP(FT_LB, AL_C, mark, 16));
}
static void tempo_text(char *t)                      /* "120.0" */
{
    char *e = num_s(proj.tempo_x10 / 10u, t);
    *e++ = '.';
    num_s(proj.tempo_x10 % 10u, e);
}
/* the engine's meters (eng_peak, the loudest since the last look), taken once a frame for everything that reads them:
 * the header's meter, the Mix page, the engine pictures */
static uint16_t ui_peak[NALLTRK];
static uint8_t ui_ghost[NTRK];                   /* (eng_ghost, taken with the meters) */
static void meters_take(void)
{
    for (int t = 0; t < NALLTRK; t++) {
        ui_peak[t] = eng_peak[t];
        eng_peak[t] = 0;
    }
    for (int t = 0; t < NTRK; t++) {
        ui_ghost[t] = eng_ghost[t];
        eng_ghost[t] = 0;
    }
}
static float lin_db(float g);
/* the header's meter, before the track's pill: what the track plays now (its level after the fader, falling 24 dB
 * a second, -45 to -9 dB: activity more than level; the aux tracks make no sound: what they do now lights it). 0 .. HM_H pixels */
#define HM_H 17
static int hdr_meter(int trk)
{
    static float db = -60.0f;
    static uint32_t last;
    uint32_t now = plat_ms(), dt = now - last;
    float v;
    last = now;
    if (trk >= NTRK && !is_fx(trk)) {            /* COND, THROW: a step with something on it, playing; WEAVE: a
                                                  * track weaving */
        const step_t *st;
        if (trk == AUX_WEAVE)
            return (seq.wv_live | (playing() ? seq.wv_rec : 0)) ? HM_H : 0;
        if (!playing() || trk >= NSEQT)
            return 0;
        st = pst(tpat(trk), eng_step[trk] % NSTEP);
        return step_empty(st) ? 0 : HM_H;
    }
    v = lin_db((float)ui_peak[trk] * (1.0f / 16383.5f));
    db = fm_maxf(v, db - (float)(dt > 1000u ? 1000u : dt) * 0.024f);
    if (db <= -45.0f)
        return 0;
    return 1 + (int)((fm_minf(db, -9.0f) + 45.0f) * (float)(HM_H - 1) / 36.0f);
}
/* the battery, small and upright at the header's right (plat_battery): three bars from the foot, red at one or none;
 * a USB host powering the FM-1, a bolt instead. 7 wide; -1 (not read yet): nothing */
#define BATT_W (LARGE ? 10 : 7)                 /* (large type: half as big again, rows 1..22) */
static void draw_batt(int32_t x, int b)
{
    static const struct {
        uint8_t nx, nw, nh, by, bh, br, bar_y, bar_s, bar_h;
        float bx[4], byf[4], bw;
    } BS[2] = {
        {2, 3, 2, 2, 13, 1, 11, 3, 2, {4.3f, 1.7f, 4.3f, 1.5f}, {4.0f, 9.0f, 7.0f, 13.0f}, 1.2f},
        {3, 4, 3, 3, 20, 2, 17, 6, 4, {6.4f, 2.6f, 6.4f, 2.3f}, {6.0f, 13.5f, 10.5f, 20.0f}, 1.6f},
    };
    const int lg = LARGE != 0;
    const uint32_t c = b >= 0 && b <= 1 ? CK_REC : CK_DIM;
    ui_r(x + BS[lg].nx, BS[lg].by - 2, BS[lg].nw, HRC(BS[lg].nh, 0, c));
    ui_r(x, BS[lg].by, BATT_W, HRC(BS[lg].bh, BS[lg].br, c));
    ui_r(x + 1, BS[lg].by + 1, BATT_W - 2, HRC(BS[lg].bh - 2, BS[lg].br - 1, CK_BG));
    if (b == 4) {
        for (int i = 0; i < 3; i++)
            cv_linef((float)x + BS[lg].bx[i], BS[lg].byf[i], (float)x + BS[lg].bx[i + 1], BS[lg].byf[i + 1], K_TEXT, BS[lg].bw);
        return;
    }
    for (int i = 0; i < b && i < 3; i++)
        ui_r(x + 2, BS[lg].bar_y - i * BS[lg].bar_s, BATT_W - 4, HRC(BS[lg].bar_h, 0, b <= 1 ? CK_REC : CK_TEXT));
}
#ifdef PLAT_HOST
static int msg_too_wide;                         /* hints and messages that did not fit (the host fails on them) */
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static void hdr_cut_(const felucca_font_t *f, const char *s, int32_t room)   /* a message's part cut in the header */
{
    static char last[64];
    if (text_w(f, s) <= room || !strncmp(last, s, sizeof last - 1u))
        return;
    strncpy(last, s, sizeof last - 1u);
    printf("  FAIL message cut in the header: %s\n", s);
    msg_too_wide++;
}
#endif
static __attribute__((noinline)) void draw_header(void)
{
    char t[40];
    int mh = 0;
    int msg = plat_ms() < ui.msg_until, rec = recording(), ext = seq.ext, ask = ui.ask, cnt = seq.count_in;
    int pk = BT_PASSKEY();                     /* a pairing's code, waiting to be typed on the phone */
    uint32_t h = hash_u(2166136261u + (uint32_t)(pk + 1) + ((uint32_t)lst.bt << 24) + ((uint32_t)(lst.open ? lst.sub : 0) << 16), ui.page | (uint32_t)msg << 8 | (uint32_t)ui.dirty << 9 | (uint32_t)rec << 11 |
                                         (uint32_t)ext << 12 | (uint32_t)ask << 14 | (uint32_t)proj.tempo_x10 << 16);
    h = hash_u(h, (uint32_t)(plat_battery() + 1));
    h = hash_u(h, (uint32_t)cnt | (uint32_t)playing() << 8 | (uint32_t)is_drum(sel_trk()) << 9 |
                      (uint32_t)page_trk(ui.page) << 10 | (uint32_t)trk_ink(page_trk(ui.page)) << 16);
    h = hash_u(h, (uint32_t)cur_scene() | (uint32_t)seq.rec_wait << 8 | (uint32_t)ui.held << 16);   /* (held: page_title) */
    {                                                /* (page_name_of: its engine's, player's or slices' own name) */
        const int trk = sel_trk();
        h = hash_u(h, ui.bar | (uint32_t)proj.trk[trk].par[TP_ENGINE] << 8 | (uint32_t)slices_on(trk) << 15 |
                          (uint32_t)proj.trk[trk].par[TP_PLAYER] << 16);
    }
    if (msg)
        h = hash_u(h, ui.msg_until ^ (uint32_t)ui.msg_no << 31);
    if (ask)
        h = hash_s(h, ui.ask_q);
    meters_take();
    if (((ui.page >= P_STEPS && ui.page <= P_PLAYERS3) || ui.page == P_WEAVE) &&
        (ui.page != P_THROWS || sel_trk() == AUX_PUNCH) && !fx_page(ui.page))
        mh = hdr_meter(page_trk(ui.page));
    h = hash_u(h, (uint32_t)mh);
#if LOOM_CARD
    h = cfb.on ? hash_s(hash_u(h, 0x46u), cfb.dir) : h;   /* (the card's files: the folder open, its name) */
#endif
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    cv_begin(240, HDR_H, K_BG);
    if (pk >= 0) {                                   /* (first: a pairing waits only so long) */
        int32_t x;
        alert_box(AL_INFO);
        x = ui_t(AL_X, 0, T(PIN), FCAP(FT_B, AL_L, CK_TEXT, HDR_H));
        for (int i = 5, v = pk; i >= 0; i--, v /= 10)
            t[i] = (char)('0' + v % 10);
        t[6] = 0;
        ui_t(x + 8, 0, t, FCAP(FT_B, AL_L, CK_TEXT, HDR_H));
    } else if (ask) {
        alert_box(AL_ASK);
        if (ui_tw(FT_B, ui.ask_q) <= 236 - AL_X)
            ui_t(AL_X, 0, ui.ask_q, FCAP(FT_B, AL_L, CK_TEXT, HDR_H));
        else if (ui_tw(FT_S, ui.ask_q) <= 236 - AL_X)
            ui_t(AL_X, 0, ui.ask_q, FCAP(FT_S, AL_L, CK_TEXT, HDR_H));
        else
            ui_tf(AL_X, 0, ui.ask_q, FWCAP(FT_XS, 236 - AL_X, CK_TEXT, HDR_H));
    } else if (cnt && playing()) {
        int32_t x = ui_tb(1, 0, S_COUNT_IN, FCAP(FT_B, AL_L, CK_TEXT, HDR_H));
        num_s((uint32_t)cnt, t);
        ui_t(x + 8, 0, t, FCAP(FT_B, AL_L, CK_REC, HDR_H));
        ui_r(231, HDR_H / 2 - 4, 9, HRC(9, 4, CK_REC));
    } else if (msg) {
        int no = ui.msg_no;
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
#define hdr_cut(f, s, room) hdr_cut_(f, s, room)
#else
#define hdr_cut(f, s, room) ((void)0)
#endif
        int32_t x;
        alert_box(no ? AL_NO : ui.msg_kind);
        {   /* (large type: a long first part a size down, the second after it as room allows) */
            const felucca_font_t *mf = LARGE && ui_tw(FT_B, ui.msg[0]) > 140 ? &LFONT_B : &FONT_B;
            x = cv_text(AL_X, cap_y(0, HDR_H, mf), mf, ui.msg[0], K_TEXT);
        }
        {   /* the second part smaller when it does not fit (cut only past the smallest) */
            int32_t room = 236 - (x + 8);
            const felucca_font_t *f = ui_tw(FT_B, ui.msg[1]) <= room ? &FONT_B
                                    : ui_tw(FT_S, ui.msg[1]) <= room ? &FONT_S
                                    : !LARGE || ui_tw(FT_XS, ui.msg[1]) <= room ? &FONT_XS
                                    : ui_tw(FT_LS, ui.msg[1]) <= room ? &LFONT_S : &LFONT_XS;   /* (large: 15, 12) */
            if (LARGE && f == &LFONT_XS && text_w(f, ui.msg[1]) > room) {   /* (two lines of 12 px in the 27) */
                char l1[48];
                uint32_t n = 0, cut = 0;
                for (; ui.msg[1][n] && n < sizeof l1 - 1u; n++) {
                    l1[n] = ui.msg[1][n];
                    l1[n + 1] = 0;
                    if (l1[n] == ' ' && text_w(f, l1) <= room)
                        cut = n;
                }
                if (cut) {
                    l1[cut] = 0;
                    cv_text(x + 8, 0, f, l1, K_DIM);
                    hdr_cut(f, ui.msg[1] + cut + 1, room);
                    text_fit(x + 8, 12, f, ui.msg[1] + cut + 1, room, K_DIM);
                } else {
                    hdr_cut(f, ui.msg[1], room);
                    text_fit(x + 8, cap_y(0, HDR_H, f), f, ui.msg[1], room, K_DIM);
                }
            } else {
                if (LARGE)                           /* (the normal header's check: ui.c say_as) */
                    hdr_cut(f, ui.msg[1], room);
                text_fit(x + 8, cap_y(0, HDR_H, f), f, ui.msg[1], room, K_DIM);
            }
        }
    } else if (seq.rec_wait && playing()) {      /* recording on the first note: waiting for it */
        ui_tb(1, 0, S_PLAY_A_NOTE, FCAP(FT_B, AL_L, CK_TEXT, HDR_H));
        ui_r(231, HDR_H / 2 - 4, 9, HRC(9, 4, CK_REC));
    } else {
        const int32_t ph = HDR_H - 3;                /* (its pills from the screen's top, 3 px under them) */
        int32_t r = 240, x = 0;
        const char *bn = nm_at(BTN_LABEL, PAGE_BTN[page_group(ui.page)].btn);
        const char *pn = lst.open ? list_title() : page_title();
#if LOOM_CARD
        if (cfb.on)
            pn = cfb.dir[0] ? fb_dir_name() : cfb.sfz ? "instruments" : "samples";   /* (the folder open) */
#endif
        int32_t w = ui_tw(FT_XS, bn) + 6;
        if (((ui.page >= P_STEPS && ui.page <= P_PLAYERS3) || ui.page == P_WEAVE || ui.page == P_MOD || ui.page == P_NOFX) &&
            (ui.page != P_THROWS || sel_trk() == AUX_PUNCH) && !fx_page(ui.page)) {   /* a track's page (the MOD track's:
                                                      * its own pill; FX 1 and 2: GLO's, named by their title) */
            int pt = ui.page == P_MOD ? AUX_BRAIN : page_trk(ui.page);
            const char *tn = ui.page == P_MOD ? T(MOD) : nm_at(TRACK_NAME, pt);
            int32_t tw = ui_tw(FT_XS, tn) + 10;
            ui_r(x, 0, 5, HRC(ph, 2, CK_PANEL));    /* the meter's well, then its level from the foot */
            if (mh)
                cv_round(x, ph - mh * ph / HM_H, 5, mh * ph / HM_H, 2, trk_ink(pt));
            x += 9;
            cv_round(x, 0, tw, ph, ph / 2, trk_ink(pt));
            ui_t(x + 5, 0, tn, FCAP(FT_XS, AL_L, CK_BG, ph));
            x += tw + 5;
        }
        int32_t end;                                 /* (where the tempo starts, 8 px before it; recording: its dot) */
        if (ext)
            s_cat(t, T(ext));
        else
            tempo_text(t);
        end = r - (plat_battery() >= 0 ? BATT_W + 5 : 0) - ui_tw(FT_S, t) - (rec ? 24 : 8);
        if (LARGE)
            w += 4;
        /* large type: the button's pill gives way when the page's name would not fit even a size down */
        if (!LARGE || x + w + 6 + ui_tw(FT_LB, pn) <= end) {
            ui_fr(x, 0, w, HFR(ph, 3, CK_DIM, CK_BG));
            ui_t(x + (LARGE ? 5 : 3), 0, bn, FCAP(FT_XS, AL_L, CK_DIM, ph));
            x += w + 6;
        }
        {   /* the page's name (large type: a size down when it would meet the tempo, the battery) */
            const felucca_font_t *nf = &FONT_B;
            if (LARGE) {
                int32_t room = end - x;
                if (text_w(nf, pn) > room)
                    nf = &LFONT_B;
                if (text_w(nf, pn) > room) {         /* (still too long: as far as it goes) */
                    x = text_fit(x, cap_y(0, ph, nf), nf, pn, room, K_TEXT);
                    nf = 0;
                }
            }
#if LOOM_CARD
            if (nf && cfb.on) {                      /* (a folder's name: cut in the middle to meet the tempo) */
                x = fb_fit(x, cap_y(0, ph, nf), nf, pn, end - x, K_TEXT);
                nf = 0;
            }
#endif
            if (nf)
                x = cv_text(x, cap_y(0, ph, nf), nf, pn, K_TEXT);   /* (pn: page_name_of) */
        }
        if (plat_battery() >= 0) {               /* the battery at the right, by the tempo */
            r -= BATT_W;
            draw_batt(r, plat_battery());
            r -= 5;
        }
        r -= ui_tw(FT_S, t);
        ui_t(r, 0, t, FCAP(FT_S, AL_L, CK_TEXT, ph));
        r -= 6;
        if (rec) {                                   /* (before the scene: the scene gives way) */
            r -= 10;
            ui_r(r, ph / 2 - 4, 9, HRC(9, 4, CK_REC));
            r -= 6;
        }
        s_num(t, "S", (uint32_t)cur_scene() + 1u);   /* the scene playing, on every page */
        if (r - ui_tw(FT_S, t) >= x + 6) {
            r -= ui_tw(FT_S, t);
            ui_t(r, 0, t, FCAP(FT_S, AL_L, CK_DIM, ph));
            r -= 6;
        }
        if (ui.dirty && LARGE && r - 8 >= x + 4)    /* large type: unsaved, a dot */
            ui_r(r - 7, ph / 2 - 3, 7, HRC(7, 3, CK_DIM));
        else if (ui.dirty && r - ui_tw(FT_XS, T(unsaved)) >= x + 6)   /* (where it fits: a long name before it) */
            ui_tb(r, 0, S_UNSAVED, FCAP(FT_XS, AL_R, CK_DIM, ph));
    }
    cv_blit(0, 0);
}

/* ------------------------------------------------------- MOD VIEW --- */
/* MOD VIEW (Setup; proj.rsv[3] MOD_VIEW_OFF): what the LFOs and the envelopes do inside the selected track's newest
 * voice, drawn while it sounds (silent: what its free-running LFO and the shared LFO do): a tick on a knob an LFO
 * moves, the Filter page's curve at the cutoff as it sounds, a dot on the Envelope pages' curves. The engine writes it once a block (synth.h synth_mod); mv is the screen's
 * copy, taken every other frame (so the pictures redraw at 30 fps at most, and only for a change they show). Off
 * while the audio's load is high: over MV_GUARD_ON % until under MV_GUARD_OFF % (the guard's average) */
#define MV_GUARD_ON 80u
#define MV_GUARD_OFF 70u
static synth_mod_t mv = {.of = NTRK, .mp = {-1, -1}};
static uint8_t mv_guard;
static uint32_t mv_sus;                             /* (when the Envelope page's note reached its sustain, ms | 1; 0 not in it) */
static int32_t mv_fc, mv_dot = -1;                  /* (the host's checks: the Filter curve's cutoff, x; the
                                                     * Envelope page's dot, x, -1 none) */
static int mod_view(void) { return !(proj.rsv[3] & MOD_VIEW_OFF) && !mv_guard; }
static float mv_menv(int p)                         /* what the mod envelopes add to parameter p now (knob units) */
{
    return (p == mv.mp[0] ? mv.moff[0] : 0.0f) + (p == mv.mp[1] ? mv.moff[1] : 0.0f);
}
/* the MOD lanes' values as MOD VIEW shows them (the knobs' words and bars, the pictures): taken each frame, or four
 * times a second while the audio's load is over MV_SLOW % (a glide moves them every block: each frame the knob band
 * and a page's curves drawn again, the main loop's time the audio's busy blocks leave it) */
#define MV_SLOW 60u
static uint8_t mv_snap[NMODL];
static uint32_t mv_snap_ms;
static void mv_take(uint32_t ld)
{
    const uint32_t now = plat_ms();
    if (ld > MV_SLOW && now - mv_snap_ms < 250u)
        return;
    mv_snap_ms = now;
    for (int i = 0; i < NMODL; i++)
        mv_snap[i] = i < seq.mod_n ? seq.lrt[seq.mod_lane[i] % NLANE].applied : LOCK_NONE;
}
static int mv_value(int tgt, int p)                 /* the value MOD VIEW shows on (tgt, p), -1 none (seq_mod_value's) */
{
    const uint16_t key = (uint16_t)(tgt << 9 | p);
    for (int i = 0; i < seq.mod_n && i < NMODL; i++)
        if ((seq.mod_own >> i & 1u) && seq.mod_tgt[i] == key)
            return mv_snap[i] == LOCK_NONE ? -1 : mv_snap[i];
    return -1;
}
static void mod_take(void)
{
    int trk = sel_trk(), want;
    uint32_t ld = guard_avg_q8 >> 8;                 /* (engine.c: the load the overload guard averages) */
    if (ld > MV_GUARD_ON)
        mv_guard = 1;
    else if (ld < MV_GUARD_OFF)
        mv_guard = 0;
    mv_take(ld);
    want = mod_view() && trk < NTRK;                 /* (a kit or a MIDI track: no voice of its own sounds) */
    synth_mod.trk = (uint8_t)(want ? trk : 0xFF);
    if (ui.frame & 1u)
        return;
    mv = *(const synth_mod_t *)&synth_mod;           /* (torn by a block at worst: one odd frame) */
    if (!want || mv.of != trk)
        mv.of = NTRK;
}

/* ----------------------------------------------------------- knobs --- */
typedef struct {
    const char *name;
    char val[24];
    int32_t num, max;
    int32_t live;                                    /* (max > 0) a lock or a motion's value now, as num; -1 none: a dot */
    int32_t mod;                                     /* (max > 0) MOD VIEW: 1 + an LFO's value now, as num; 0 none: a tick */
    uint8_t ctr;                                     /* the bar from its centre (a master filter's: LP to the left, HP
                                                      * to the right, off a mark at the centre) */
    uint8_t file;                                    /* its value a file's name (a sample, an instrument): never split at a
                                                      * hyphen ("Zero-" / "G_Deep" ran into "sample"), at a space as before */
    uint8_t lst;                                     /* its value a choice from a list, not an amount: where it is in the list
                                                      * (knob_bar: a pill an option, or a thumb) */
    uint8_t glb;                                     /* the project's, on a page in the track's color: its bar in the project's */
} knob_t;
/* 4-arg knob setter (fits r0..r3, zero stack spill on pi32v2); kv0 for bar-less knobs. */
static __attribute__((noinline)) void kv_bar(knob_t *k, const char *name, const char *val, uint32_t nm)
{
    char t[TXT_MAX];
    uint32_t i;
    k->name = name;
    val = txt(val, t);
    for (i = 0; i < sizeof k->val - 1u && val[i]; i++)
        k->val[i] = val[i];
    k->val[i] = 0;
    k->num = (int16_t)(nm & 0xFFFFu);
    k->max = (uint16_t)(nm >> 16);
}
static __attribute__((noinline)) void kv0(knob_t *k, const char *name, const char *val) { kv_bar(k, name, val, 0u); }
static inline void kv(knob_t *k, const char *name, const char *val, int32_t num, int32_t max)
{
    if (!num && !max)
        kv0(k, name, val);
    else
        kv_bar(k, name, val, ((uint32_t)(uint16_t)(int16_t)num) | ((uint32_t)(uint16_t)max << 16));
}
static __attribute__((noinline)) void kn(knob_t *k, const char *name, int32_t v, int32_t max)
{
    k->name = name;
    num_i(v, k->val);
    k->num = v;
    k->max = max;
}
/* the Euclid page's (P_EUC): the entry it shows (a kit: the key shown; a synth track: its one), and its values (none: 0)
 * on the pattern shown; the length its hits go round (its own, else the pattern's loop) */
static int eu_entry(int trk) { return is_drum(trk) ? ui.dsound % NDRUM : 0; }
static int eu_get(int trk, int f)
{
    const int v = lane_val(pats.lane, NLANE, trk, cur_pat(trk), LANE_EUC, f == EU_NOTE ? EU_NOTE : EU_AT(eu_entry(trk)) + f);
    return v == LOCK_NONE ? 0 : v;
}
/* Show Euclid's hits as they fall from the start of the pattern loop. */
static int eu_step_at(const lane_t *lane, int entry, int f, int e, int s)
{
    const uint8_t *v = &lane->val[EU_AT(entry)];
    const int k = v[EU_PULSES];
    if (!k || k == LOCK_NONE || s < f || s >= e)
        return 0;
    const int own = v[EU_LEN] == LOCK_NONE ? 0 : v[EU_LEN];
    const int rot = v[EU_ROT] == LOCK_NONE ? 0 : v[EU_ROT];
    return eu_hit(k, own ? own : e - f, rot, s - f);
}
static int eu_step(int trk, int s)
{
    const int lane = lfind(trk, cur_pat(trk), LANE_EUC, 0);
    int f, e;
    pat_loop(tpat(trk), &f, &e);
    return lane >= 0 && eu_step_at(&pats.lane[lane], eu_entry(trk), f, e, s);
}
/* the Players page of a kit: the key shown's player (pattern.h LANE_KPL) */
NAMES(KP_NAME, NKP, "off", "ghost", "fill");
NAMES(GHOST_AT, NGW, "all", "before", "after", "offbeat");
NAMES(FILL_AT, NKF, "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "scene");
NAMES(FILL_LEN, 4, "1 beat", "2 beats", "3 beats", "1 bar");
static int kp_page(int trk, int pg) { return pg == P_PLAYERS && trk < NTRK && is_drum(trk); }
static void kp_knobs(knob_t *k, int trk)
{
    kp_t e;
    char t[8];
    kp_get(pats.lane, trk, ui.dsound % NDRUM, &e);
    kv(&k[0], T(PLAYER), nm_at(KP_NAME, e.type), e.type, NKP - 1);
    if (e.type == KP_GHOST) {
        s_cat(num_s(e.amount * 5u, t), "%"), kv(&k[1], T(AMOUNT), t, e.amount, 20);
        s_cat(num_s(e.level * 5u + 5u, t), "%"), kv(&k[2], T(LEVEL), t, e.level, 19);
        kv(&k[3], T(WHERE), nm_at(GHOST_AT, e.where), e.where, NGW - 1);
    } else if (e.type == KP_FILL) {
        kv(&k[1], T(EVERY), nm_at(FILL_AT, e.every), e.every, NKF - 1);
        kv(&k[2], T(LENGTH), nm_at(FILL_LEN, e.len), e.len, 3);
        s_cat(num_s(e.density * 5u, t), "%"), kv(&k[3], T(DENSITY), t, e.density, 20);
    }
}
static int eu_len(int trk)
{
    int f, e;
    pat_loop(tpat(trk), &f, &e);
    return eu_get(trk, EU_LEN) ? eu_get(trk, EU_LEN) : e - f;
}
/* the master filter's three knobs (fx.h MS_DFILT, MS_MELF, MS_MFILT): which (0 drums, 1 melodic, 2 mix; -1 another) */
static int mfilt_k(int m) { return m == MS_DFILT ? 0 : m == MS_MELF ? 1 : m == MS_MFILT ? 2 : -1; }
/* a master filter's knob: "LP 5.8 kHz", "off", "HP 120 Hz" */
static void mfilt_text(int v, char *t)
{
    float hz = master_filter_hz(v);
    char *e;
    if (hz == 0.0f) {
        s_cat(t, T(off));
        return;
    }
    e = s_cat(t, hz < 0.0f ? T(HP_) : T(LP_));
    hz = fm_fabsf(hz);
    if (hz < 1000.0f) {
        s_cat(num_i((int32_t)(hz + 0.5f), e), T(_Hz));
    } else {
        int32_t d = (int32_t)(hz * 0.01f + 0.5f);   /* (tenths of a kHz) */
        e = num_i(d / 10, e);
        *e++ = '.';
        s_cat(num_i(d % 10, e), T(_kHz));
    }
}
/* its knob: "drum LP" "5.8 kHz", "melodic" "off", "mix HP" "120 Hz" */
NAMES(MFILT_NAME, 9, "drums", "drum LP", "drum HP", "melodic", "mel LP", "mel HP", "mix", "mix LP", "mix HP");
static void mfilt_knob(knob_t *k, int m, int v)
{
    const float hz = master_filter_hz(v);
    const int f = mfilt_k(m);
    char t[16];
    mfilt_text(v, t);
    kv(k, nm_at(MFILT_NAME, f * 3 + (hz > 0.0f ? 1 : hz < 0.0f ? 2 : 0)), hz != 0.0f ? t + 3 : t, v, 127);
    k->ctr = 1;
}
/* the master's pump: its depth (0 .. 24 dB), its source, its release */
static void pump_text(int v, char *t)
{
    int d = (v * 240 + 63) / 127;
    char *e = num_i(d / 10, t);
    *e++ = '.';
    e = num_i(d % 10, e);
    s_cat(e, T(_dB));
}
static const char *pump_by_text(int v, char *t)
{
    if (v == PB_KICK)
        return T(kick);
    if (v == PB_METRO)
        return T(metronome);
    num_i(v - PB_T1 + 1, s_cat(t, "T"));
    return t;
}
static __attribute__((noinline)) void kname_raw(knob_t *k, const char *name, uint32_t tab_n, int v)
{
    const names_t names = (names_t)(uint16_t)tab_n;
    const int n = (int)(tab_n >> 16), c = clampi(v, 0, n - 1);
    kv_bar(k, name, nm_at(names, c), (uint32_t)(uint16_t)c | ((uint32_t)(uint16_t)(n > 1 ? n - 1 : 0) << 16));
    k->lst = 1;
}
static inline void kname(knob_t *k, const char *name, names_t names, int v, int n)
{
    kname_raw(k, name, (uint32_t)(uint16_t)names | ((uint32_t)(uint16_t)n << 16), v);
}
static const char *short_name(const char *n)        /* a knob name short enough for the strip */
{
    char b[TXT_MAX];
    const char *s = txt(n, b);
    return s_eq(s, T(modulation)) ? T(mod) : s_eq(s, T(envelope)) ? T(env) : n;
}
/* a track parameter's knob: its name and value as synth.c prints them (the value v, or the track's); kpar_val: of a
 * track's values par */
static void kpar_val(knob_t *k, const uint8_t *par, int p, int v);
static void ktp_val(knob_t *k, int trk, int p, int v)
{
    if (is_fx(trk) && p == TP_CMIX)                  /* (an FX track's mix: its return, a level as a track's fader) */
        p = TP_LEVEL;
#if LOOM_CARD
    const char *pn = card_pick_name(trk, p);     /* (a card file shown while the knob turns: ui.c card_turn) */
    if (pn) {
        kv(k, short_name(TXT(tp_info_par(p, proj.trk[trk].par)->name)), pn, 0, 0);
        return;
    }
#endif
    kpar_val(k, proj.trk[trk].par, p, v);
}
static int knob_param_visible(const tp_info_t *in)
{
    const char c0 = txt0(TXT(in->name));
    return c0 && c0 != '-';
}
static void kpar_val(knob_t *k, const uint8_t *par, int p, int v)
{
    const tp_info_t *in;
    char num[16], unit[6], val[24], *e;
    in = tp_info_par(p, par);
    if (!knob_param_visible(in))
        return;
    tp_text_par(p, v, par, num, unit);
    e = s_cat(val, num);
    if (unit[0]) {
        if (unit[0] != '%')
            e = s_cat(e, " ");
        s_cat(e, unit);
    }
    kv(k, short_name(TXT(in->name)), val, v - in->lo, in->hi - in->lo);
    if (p == TP_LDEST && in->hi == NLD - 1)          /* (the LFO's start: one of two) */
        k->num = v >= LD_FREE, k->max = 1;
    if (p == TP_LX && lfo_aims(par)) {               /* (the LFO's target: its place among all the track has) */
        int m, x, n = 0;
        k->num = 0;
        for (int i = 0; i < NLFO_TARGET; i++)
            if (lfo_target_at(par, i, &m, &x)) {
                if (x == v && (par[TP_ENGINE] == EG_MIDI || m == (par[TP_LDEST] & 3)))
                    k->num = n;
                n++;
            }
        k->max = n - 1;
    }
    k->file = in->kind == PK_SAMPLE || in->kind == PK_INST;
    k->ctr = in->kind == PK_BIP || in->kind == PK_BIPST || in->kind == PK_CENT;   /* (a value either side of a centre,
                                                  * an amount, semitones or cents: filled from it, #110) */
    k->lst = pk_is_choice(in->kind) ||
             p == TP_CHAN || in->name == NM(target) || in->name == NM(control) ||
             (in->hi == NMIDI_CC - 1 && in->kind == PK_NUM);   /* (numbers that pick: a channel, a target, a way to
                                                  * play, the MIDI engine's CCs) */
}
static void ktp(knob_t *k, int trk, int p)
{
    if (p >= 0 && p < NTP) {
        int lv = engine_live(trk, p);
        ktp_val(k, trk, p, proj.trk[trk].par[p]);
        if (lv >= 0 && k->max > 0 && !((p == TP_LX || p == TP_LDEST) && lfo_aims(proj.trk[trk].par))) {   /* the base
                                                  * shown, the locked value now a dot on its bar */
            const tp_info_t *in = tp_info_par(p, proj.trk[trk].par);
            lv -= in->lo;
            k->live = lv < 0 ? 0 : lv > k->max ? k->max : lv;
        }
        if (mv.of == trk && k->max > 0) {            /* MOD VIEW: an LFO or a mod envelope moves it, a tick */
            int m = f_floor((p == mv.lp ? mv.loff : 0.0f) + (p == mv.gp ? mv.goff : 0.0f) + mv_menv(p) + 0.5f);
            if (p == mv.lp || p == mv.gp || p == mv.mp[0] || p == mv.mp[1])
                k->mod = 1 + clampi(m + (k->live >= 0 ? k->live : k->num), 0, k->max);
        }
    }
}
/* ---------------------------------------------------------- the MOD track --- */
/* its page (P_MOD) edits the scene's MOD pattern (a scene with none, "-": the one edited last, ui.mod_pat); ALGORITHM
 * picks one of its lanes (ui.mod_lane). A lane's target: a parameter of T1-T8, FX 1 or FX 2, or the master's
 * (MODT_MST: fx.h MS_*) */
static int mod_pat_now(void)
{
    int m = pats.scene_mod[cur_scene()];
    return m ? (m - 1) % NPATT : ui.mod_pat % NPATT;
}
static int mod_none(void) { return !pats.scene_mod[cur_scene()]; }   /* the scene's MOD pattern "-": no lanes shown */
NAMES(LANE_SHAPE_NAME, NLS, "step", "ramp", "slow start", "slow end", "smooth");   /* (LS_*) */
static int mod_lanes_now(uint8_t *ix) { return mod_none() ? 0 : mod_lanes(pats.lane, mod_pat_now(), ix); }
/* the step KNOB 4 sets with none held: the one last tapped on the lane picked (-1: none, or the lane or the length
 * changed since) */
static int mod_tap_step(int l)
{
    const int st = ui.mod_tap - 1;
    return l >= 0 && ui.mod_tap && ui.mod_tap_l == l + 1 && st < md_len(&pats.mod[mod_pat_now()]) ? st : -1;
}
static int mod_lane_now(void)                        /* the lane picked: its pool index, -1 none */
{
    uint8_t ix[NMODL];
    int n = mod_lanes_now(ix);
    return n ? ix[ui.mod_lane < n ? ui.mod_lane : n - 1] : -1;
}
static int mod_val(int tgt, int p) { return tgt == MODT_MST ? proj.master[p % NMS] : proj.trk[tgt % NALLTRK].par[p % NTP]; }
static int mod_lo(int tgt, int p) { return tgt == MODT_MST ? 0 : tp_info_par(p, proj.trk[tgt % NALLTRK].par)->lo; }
static int mod_hi(int tgt, int p) { return tgt == MODT_MST ? master_max(p) : tp_info_par(p, proj.trk[tgt % NALLTRK].par)->hi; }
/* a target a lane can take: a knob of a sound, an effect or the master, or an instrument track's player (not what picks
 * an engine, an effect, a type, a model, a channel, a route) */
static int mod_target_ok(int tgt, int p)
{
    const tp_info_t *in;
    if (tgt == MODT_MST)
        return p >= 0 && p < NMS && p != MS_CTYPE && p != MS_PUMP_BY && p != MS_PUMP_ACC;
    if ((tgt < 0 || tgt >= NTRK) && tgt != AUX_FX1 && tgt != AUX_FX2)
        return 0;
    if (p == TP_PLAYER && (tgt >= NTRK || proj.trk[tgt].par[TP_ENGINE] == EG_DRUMLINE))
        return 0;                                    /* (the player: an instrument track's; the sequencer keeps it, seq.c
                                                      * s_player) */
    if (p < 0 || p >= NTP || p == TP_ENGINE || p == TP_CHAN || p == TP_BRAIN || p == TP_LTYPE ||
        p == TP_FTYPE || p == TP_SLOT[0][SL_EF] || p == TP_SLOT[1][SL_EF] ||
        (tp_is_dkey(p) && ((p - TP_DRUM0) % DP_N == DP_MODEL || (p - TP_DRUM0) % DP_N == DP_FTYPE)))
        return 0;
    in = tp_info_par(p, proj.trk[tgt].par);
    if (tgt < NTRK && (p == TP_PLAYER || tp_is_player_control(p)))
        return in && txt0(TXT(in->name)) && txt0(TXT(in->name)) != '-';   /* (the player's: named values too, step by
                                                      * step as a lock) */
    return in && txt0(TXT(in->name)) && txt0(TXT(in->name)) != '-' && in->kind != PK_NAMES && in->kind != PK_SAMPLE &&
           in->kind != PK_INST;
}
/* a target's knob: its name and the value v as its page shows them */
static void mod_knob_v(knob_t *k, int tgt, int p, int v)
{
    if (tgt != MODT_MST) {
        ktp_val(k, tgt, p, v);
        return;
    }
    for (int j = 0; j < SL_N; j++)
        if (MS_SLOT[j] == p) {                       /* Master FX's knobs: as its page says them */
            uint8_t mp[NTP];
            mst_par(mp);
            kpar_val(k, mp, TP_SLOT[0][j], v);
            if (k->name)
                return;
        }
    if (mfilt_k(p) >= 0)
        mfilt_knob(k, p, v);
    else if (p == MS_PUMP) {
        char t[12];
        pump_text(v, t);
        kv(k, nm_at(MS_NAME, p), t, v, 127);
    } else
        kn(k, nm_at(MS_NAME, p % NMS), v, master_max(p));
}
/* its name: "T2 cutoff", "T1 hat decay", "FX 1 time", "master mix" (the knob's name: drum LP / HP, mix LP / HP
 * name the filter's side now; the lane's is the knob's: "master melodic") */
static void mod_tgt_name(int tgt, int p, char *t)
{
    knob_t k;
    char *e;
    memset(&k, 0, sizeof k);
    mod_knob_v(&k, tgt, p, tgt == MODT_MST && mfilt_k(p) >= 0 ? MS_FILT_OFF : mod_val(tgt, p));
    e = s_cat2(t, tgt == MODT_MST ? T(master) : nm_at(TRACK_NAME, tgt % NALLTRK), " ");
    if (tgt < NTRK && (tp_is_dkey(p) || tp_is_dknob2(p)))   /* a kit key's: which */
        e = s_cat2(e, nm_at(DL_SOUND_NAME, (tp_is_dkey(p) ? (p - TP_DRUM0) / DP_N : (p - TP_DRUMX0) / DPX_N) % DL_NSOUND), " ");
    s_cat(e, k.name ? k.name : "?");
}
/* the pages a lane's target is picked from (the SEL list's ADD LANE): a track's sound pages (EDIT's, ENV's, Insert 1
 * and 2, Sends, LFO's), an FX track's two, the master's four; each with a knob a lane can take */
static int mod_page_param(int tgt, int pg, int k)
{
    uint8_t keep = proj.trk_sel;
    int p;
    if (tgt == MODT_MST)
        return pg == P_MASTER2 ? MS_SLOT[k == 3 ? SL_MIX : SL_K1 + k] : mst_m(pg, k);
    proj.trk_sel = (uint8_t)tgt;                     /* (the pages' knobs are the track picked's) */
    p = tp_page_param(pg, k, tgt);
    proj.trk_sel = keep;
    return p;
}
/* knob k of the page shown: its target (*tgt a track, MODT_MST the master) and parameter, -1 none (a list, a lock or
 * step editor, a page of no sound) */
static int knob_target(int k, int *tgt)
{
    int pg = ui.page, trk = sel_trk();
    if (lst.open || ui.lockpg || ui.held || ui.trickpg || rec_settings() || k < 0 || k > 3)
        return -1;
    if (pg == P_MASTER || pg == P_MASTER2 || pg == P_MFILT || pg == P_MASTER3 || (pg == P_THROWS && k > 0)) {
        *tgt = MODT_MST;
        return mod_page_param(MODT_MST, pg, k);
    }
    if (pg == P_FX1 || pg == P_FX2)
        trk = pg == P_FX1 ? AUX_FX1 : AUX_FX2;
    *tgt = trk;
    return tp_page_param(pg, k, trk);
}
/* the MOD VIEW of a knob a MOD lane holds (mv_value): the value playing (its words, its bar), the knob's own a
 * tick on the bar */
static void kmod(knob_t *k, int tgt, int p)
{
    knob_t m;
    const int v = mv_value(tgt, p), own = k->num;
    if (v < 0 || k->max <= 0 || !k->name)
        return;
    memset(&m, 0, sizeof m);
    if (tgt == MODT_MST)
        mod_knob_v(&m, tgt, p, v);
    else
        ktp_val(&m, tgt, p, v);
    if (!m.name)
        return;
    memcpy(k->val, m.val, sizeof k->val);
    k->num = m.num;
    k->live = -1;
    k->mod = 1 + clampi(own, 0, k->max);
}
/* a track's values (or the master's: trk MODT_MST, NMS of them) with MOD VIEW's: the values the MOD lanes play on it
 * (the pictures': a filter's curve, a slot's picture at the value it sounds at) */
static const uint8_t *mod_shown(int trk, const uint8_t *par, uint8_t *buf, int n)
{
    int any = 0;
    if (!seq.mod_own || !mod_view())
        return par;
    for (int i = 0; i < seq.mod_n; i++) {
        const int tg = seq.mod_tgt[i] >> 9, p = seq.mod_tgt[i] & 511, v = i < NMODL ? mv_snap[i] : LOCK_NONE;
        if (!(seq.mod_own >> i & 1u) || tg != trk || p >= n || v == LOCK_NONE)
            continue;
        if (!any)
            memcpy(buf, par, (size_t)n);
        any = 1;
        buf[p] = (uint8_t)v;
    }
    return any ? buf : par;
}
static int mod_pages(int tgt, uint8_t *out)
{
    static const uint8_t BT[5] = {B_EDIT, B_ENV, B_FX, B_LFO, B_ARP}, MP[4] = {P_MASTER, P_MASTER2, P_MFILT, P_MASTER3};
    uint8_t keep = proj.trk_sel, all[24];
    int n = 0, m = 0;
    if (tgt == MODT_MST)
        for (int i = 0; i < 4; i++)
            all[n++] = MP[i];
    else if (tgt == AUX_FX1 || tgt == AUX_FX2) {
        all[n++] = P_ENGINE;
        all[n++] = P_PLAY;
    } else {
        proj.trk_sel = (uint8_t)tgt;
        for (uint32_t b = 0; b < 5; b++)
            for (uint32_t g = 0; g < NPAGE_BTN; g++)
                if (PAGE_BTN[g].btn == BT[b] && PAGE_BTN[g].first != P_MOD)
                    for (int i = 0; i < group_n((int)g) && n < 24; i++) {
                        int pg = grp_page((int)g, i);
                        if (pg != P_FX1 && pg != P_FX2 && pg != P_THROWS)
                            all[n++] = (uint8_t)pg;
                    }
        proj.trk_sel = keep;
    }
    for (int i = 0; i < n; i++) {
        int any = 0;
        for (int k = 0; k < 4; k++)
            any |= mod_target_ok(tgt, mod_page_param(tgt, all[i], k));
        if (any)
            out[m++] = all[i];
    }
    return m;
}
static int mod_tgt_at(int i)                         /* a target's place in TRACK's choices: T1-T8, FX 1, FX 2, the
                                                      * master */
{
    i %= NTRK + 3;
    return i < NTRK ? i : i == NTRK ? AUX_FX1 : i == NTRK + 1 ? AUX_FX2 : MODT_MST;
}
static int mod_tgt_place(int tgt) { return tgt == MODT_MST ? NTRK + 2 : tgt == AUX_FX1 ? NTRK : tgt == AUX_FX2 ? NTRK + 1 : tgt; }
static int mod_pick_tgt(void) { return mod_tgt_at(ui.mpick_t); }   /* ADD LANE's track */
/* target (tgt, p)'s page (its place among mod_pages, *pg the page) and knob (0..3), -1 none of them shows it */
static int mod_locate(int tgt, int p, int *pi, int *pg)
{
    uint8_t pl[24];
    const int n = mod_pages(tgt, pl);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 4; k++)
            if (mod_page_param(tgt, pl[i], k) == p) {
                *pi = i;
                *pg = pl[i];
                return k;
            }
    return -1;
}
/* ADD LANE's target as picked: its parameter, -1 none (*pg: its page) */
static int mod_pick_param(int *pg)
{
    uint8_t pl[24];
    int tgt = mod_pick_tgt(), n = mod_pages(tgt, pl), p;
    *pg = n ? pl[ui.mpick_p % n] : -1;
    if (!n)
        return -1;
    p = mod_page_param(tgt, *pg, ui.mpick_k & 3);
    return mod_target_ok(tgt, p) ? p : -1;
}

/* a length in steps, from quarter steps: "1/2", "1", "1 1/2", "8"; 0: the pattern's note length, "1/2 auto" */
static void quarters_text(int q, char *t)
{
    NAMES(QUARTERS, 4, "", "1/4", "1/2", "3/4");
    char *e = t;
    *t = 0;
    if (q >= 4) {
        e = num_s((uint32_t)q / 4u, t);
        if (q & 3)
            e = s_cat(e, " ");
    }
    if (q & 3 || !q)
        s_cat(e, q ? nm_at(QUARTERS, q & 3) : "0");
}
static void step_len_text(int len, char *t, int nlen)
{
    if (len) {
        quarters_text(step_len_q(len), t);
        return;
    }
    if (nlen == 25 || nlen == 50 || nlen == 75 || nlen == 100)
        quarters_text(nlen / 25, t);
    else
        s_num_s(t, (uint32_t)nlen, "%");
    s_cat(t + s_len(t), T(_auto));
}
static void cond_text(int c, char *t)
{
    if (!c)
        s_cat(t, T(always));
    else if (c < COND_AB)
        s_num_s(t, (uint32_t)c, "%");
    else if (c == COND_NFILL)
        bpe_cat(t, S_NOT_FILL);
    else if (c >= COND_FILL) {
        t = s_cat(t, c < COND_LAST ? T(FILL) : T(LAST));
        if ((c - COND_FILL) & 3)
            s_num_s(s_cat(t, " "), 100u - 25u * (uint32_t)((c - COND_FILL) & 3), "%");
    } else {
        int a, b;
        cond_ab(c - COND_AB, &a, &b);
        s_num(num_s((uint32_t)a, t), ":", (uint32_t)b);
    }
}
static const char *comp_val_text(int comp, int v, char *t)
{
    switch (comp) {
    case SC_VELOCITY: return nm_at(VEL_VAL, clampi(v, 0, 9));
    case SC_RAMP_UP: case SC_RAMP_DOWN: case SC_RANDOM: return TXT(RAMP_VAL_OFF[clampi(v, 0, 9)]);
    case SC_PORTAMENTO: return nm_at(PORTA_VAL, clampi(v, 0, 9));
    case SC_BEND: return TXT(BEND_VAL_OFF[clampi(v, 0, 9)]);
    case SC_TONALITY: return TXT(TON_VAL_OFF[clampi(v, 0, 9)]);
    case SC_JUMP:                                    /* "to 13", "to 49": a beat (0..3, then 10..21), or a move */
        if (v >= 4 && v <= 9)
            return TXT(JUMP_MOVE_OFF[v - 4]);
        s_num(t, T(to_), (uint32_t)(v < 4 ? v * 4 : (clampi(v, 10, JUMP_LAST) - 6) * 4) + 1u);
        return t;
    case SC_SKIP_LOCK: case SC_SKIP_COMP: case SC_SKIP: {   /* "on 4", "not 4", "1st/4" of the cycle */
        int n = (int)SK_N((uint32_t)v), m = (int)SK_MODE((uint32_t)v);
        char *e;
        if (n >= SC_RANDOM_VAL)
            return T(random);
        e = bpe_cat(t, m == 0 ? S_ON : m == 1 ? S_NOT : S_N_1ST_OF);
        num_s((uint32_t)n + 1u, e);
        return t;
    }
    default:
        if (v >= SC_RANDOM_VAL)
            return T(random);
        num_s((uint32_t)v + 1u, t);
        return t;
    }
}
/* ---- a kit's hits: each sound on a step its own chance and tricks (pattern.h LANE_HIT0 lanes into pats.hit) ---- */
static void hit_of_step(const step_t *st, hit_t *h)
{
    h->cond = st->cond;
    h->comp = st->comp;
    h->cval = st->cval;
    h->comp2 = st->comp2;
    h->cval2 = st->cval2;
}
/* sound snd (0..)'s settings on step s of pattern pt, as it plays: its own, or the step's */
static void hit_get(int trk, int pt, int s, int snd, hit_t *h)
{
    const hit_t *o = step_hit(&pats, trk, pt, s, snd);
    if (o)
        *h = *o;
    else
        hit_of_step(pst(&pats.pat[trk][pt], s), h);
}
/* a held step's chance and tricks are the sound shown's, on a kit step it is on; else the step's own (a synth's, an
 * empty kit step's: its jump) */
static int hit_edits(int trk, int s) { return is_drum(trk) && kit_has(pst(tpat(trk), s), ui.dsound % NDRUM + 1); }
static void hit_view(int trk, int s, hit_t *h)   /* what the knobs show for step s */
{
    if (hit_edits(trk, s))
        hit_get(trk, cur_pat(trk), s, ui.dsound % NDRUM, h);
    else
        hit_of_step(pst(tpat(trk), s), h);
}
/* what step s's cell marks: a chance on any of its sounds; the tricks of the sound shown, or of the first with any */
static void hit_marks(int trk, int pt, int s, const step_t *st, hit_t *h)
{
    uint32_t m = is_drum(trk) ? kit_mask(st) : 0u;
    int cond = 0, shown = ui.dsound % NDRUM;
    hit_t o;
    hit_of_step(st, h);
    if (!m)
        return;
    h->comp = h->comp2 = 0;
    if (m >> shown & 1u) {
        hit_get(trk, pt, s, shown, &o);
        h->comp = o.comp, h->cval = o.cval, h->comp2 = o.comp2, h->cval2 = o.cval2;
    }
    for (; m; m &= m - 1u) {
        hit_get(trk, pt, s, __builtin_ctz(m), &o);
        if (!cond)
            cond = o.cond;
        if (!h->comp && !h->comp2)
            h->comp = o.comp, h->cval = o.cval, h->comp2 = o.comp2, h->cval2 = o.cval2;
    }
    h->cond = (uint8_t)cond;          /* the first sound's with one (its mark) */
}
static int hit_same(const hit_t *a, const hit_t *b)
{
    return a->cond == b->cond && a->comp == b->comp && a->cval == b->cval && a->comp2 == b->comp2 && a->cval2 == b->cval2;
}
/* the entries no lane points at (the undo's pattern's lanes count: undoing brings them back) are free again */
static void hits_gc(void)
{
    uint64_t used = 0;
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && lane_is_hit(pats.lane[k].param))
            for (int i = 0; i < PAGE_STEPS; i++)
                if (pats.lane[k].val[i] < NHIT)
                    used |= 1ull << pats.lane[k].val[i];
    if (undo.valid && undo.kind == U_PAT && undo.nl != 0xFFu)
        for (int k = 0; k < undo.nl && k < UNDO_LANES; k++)
            if (lane_is_hit(undo.u.p.lane[k].param))
                for (int i = 0; i < PAGE_STEPS; i++)
                    if (undo.u.p.lane[k].val[i] < NHIT)
                        used |= 1ull << undo.u.p.lane[k].val[i];
    for (int k = 0; k < NHIT; k++)
        if (!(used >> k & 1u))
            memset(&pats.hit[k], 0, sizeof pats.hit[k]);
}
/* the entry of these settings (an entry once pointed at never changes: the interrupt may be reading it), -1 none left */
static int hit_intern(const hit_t *h)
{
    int k, f = -1;
    for (k = 0; k < NHIT; k++) {
        if (hit_same(&pats.hit[k], h))
            return k;
        if (f < 0 && hit_plain(&pats.hit[k]))
            f = k;
    }
    if (f < 0) {
        hits_gc();
        for (k = 0; k < NHIT && f < 0; k++)
            if (hit_plain(&pats.hit[k]))
                f = k;
    }
    if (f >= 0)
        pats.hit[f] = *h;
    return f;
}
static void lane_drop_empty(int ln)              /* a lane with no step left on it goes (the lanes are few) */
{
    for (int i = 0; i < PAGE_STEPS; i++)
        if (pats.lane[ln].val[i] != LOCK_NONE)
            return;
    lclear(ln);
}
enum { HIT_OK, HIT_NO_LANE, HIT_NO_ROOM };
/* sound snd (0..) on step s of pattern pt gets these settings (plain: none of its own). The step's own settings,
 * while it still has any, go to each of its sounds first (as their own), so the others keep playing as they did */
static int hit_put(int trk, int pt, int s, int snd, const hit_t *h)
{
    step_t *st = pstw(&pats.pat[trk][pt], s);
    hit_t sh;
    int ln, k;
    hit_of_step(st, &sh);
    if (!hit_plain(&sh)) {
        uint32_t m = kit_mask(st);
        if ((k = hit_intern(&sh)) < 0)
            return HIT_NO_ROOM;
        for (; m; m &= m - 1u)
            if (!step_hit(&pats, trk, pt, s, __builtin_ctz(m))) {
                if ((ln = lalloc(trk, pt, (int)(LANE_HIT0 + (unsigned)__builtin_ctz(m)), s)) < 0)
                    return HIT_NO_LANE;
                pats.lane[ln].val[LV(s)] = (uint8_t)k;
            }
        st->comp = st->comp2 = SC_NONE;           /* (every sound has it now: the step's own goes) */
        st->cval = st->cval2 = 0;
        st->cond = 0;
    }
    ln = lfind(trk, pt, (int)(LANE_HIT0 + (unsigned)snd), s);
    if (hit_plain(h)) {
        if (ln >= 0) {
            pats.lane[ln].val[LV(s)] = LOCK_NONE;
            lane_drop_empty(ln);
        }
        return HIT_OK;
    }
    if ((k = hit_intern(h)) < 0)
        return HIT_NO_ROOM;
    if (ln < 0 && (ln = lalloc(trk, pt, (int)(LANE_HIT0 + (unsigned)snd), s)) < 0)
        return HIT_NO_LANE;
    pats.lane[ln].val[LV(s)] = (uint8_t)k;
    return HIT_OK;
}
static void hit_sound_off(int trk, int pt, int s, int snd)   /* a sound taken off a step: its settings and pitch there go */
{
    for (int i = 0; i < 2; i++) {
        int ln = lfind(trk, pt, (int)((i ? LANE_TUNE0 : LANE_HIT0) + (unsigned)snd), s);
        if (ln >= 0) {
            pats.lane[ln].val[LV(s)] = LOCK_NONE;
            lane_drop_empty(ln);
        }
    }
}

static void step_knobs(knob_t *k)
{
    const tpat_t *tp = tpat(sel_trk());
    const step_t *st = pst(tp, step_shown(ui.held_first));
    char t[16];
    if (is_drum(sel_trk())) {                         /* a kit: the velocity of the sound shown (its own, or the step's) */
        int own = kit_has(st, ui.dsound % NDRUM + 1) ? step_vel(pats.lane, sel_trk(), cur_pat(sel_trk()),
                                                              step_shown(ui.held_first), ui.dsound % NDRUM) : 0;
        kn(&k[0], T(VELOCITY), own ? own : st->vel, 127);
    } else
        kn(&k[0], T(VELOCITY), st->vel, 127);
    if (ui.held_pg) {                                 /* its second page */
        num_i(st->nudge, st->nudge > 0 ? s_cat(t, "+") : t);
        kv(&k[0], T(NUDGE), t, st->nudge + 12, 24);
    k[0].ctr = 1;
        return;
    }
    t[0] = 0;
    step_len_text(st->len, t, tp->nlen);
    kv(&k[1], T(LENGTH), t, st->len, step_len_code(tp_len(tp) * 4));
    t[0] = 0;
    {
        hit_t h;
        hit_view(sel_trk(), step_shown(ui.held_first), &h);   /* (a kit: the sound shown's) */
        cond_text(h.cond, t);
        kv(&k[2], T(CHANCE), t, h.cond, COND_END - 1);
        k[2].lst = 1;
    }
    if (is_drum(sel_trk())) {                         /* the sound shown's pitch (its own, or the step's): semitones */
        int sh = step_shown(ui.held_first), own = kit_has(st, ui.dsound % NDRUM + 1) ?
            step_tune_own(pats.lane, sel_trk(), cur_pat(sel_trk()), sh, ui.dsound % NDRUM) : LOCK_NONE;
        int semi = own != LOCK_NONE ? own - TUNE_0 : step_tune(pats.lane, sel_trk(), cur_pat(sel_trk()), sh);
        char *e = t;
        if (semi > 0)
            e = s_cat(e, "+");
        s_cat(num_i(semi, e), T(_st));
        kv(&k[3], T(PITCH), t, semi + TUNE_MAX, 2 * TUNE_MAX);
        k[3].ctr = 1;
    } else {                                          /* the step's (first) note */
        int n = 0;
        for (int i = 0; i < SN && !n; i++)
            n = st->note[i];
        if (sel_trk() == AUX_PUNCH) {                 /* (a throw: its effect, #186) */
            const int fx = PX_VALID(n - 1) ? (n - 1) & 15 : 0;
            kv(&k[3], T(EFFECT), n ? nm_at(PUNCH_NAME, fx) : "-", fx, NPUNCH - 1);
            k[3].lst = 1;
            return;
        }
        if (n && pl_type(sel_trk()) == PL_RAND)
            s_cat(t, T(on));                           /* (a random slot: its pitch is drawn) */
        else if (n)
            note_name(n, t);
        else
            s_cat(t, "-");
        kv(&k[3], T(PITCH), t, n, 127);
    }
}
/* HOME + a step held: the strip shows the step's components and their values */
static void comp_knobs(knob_t *k)
{
    hit_t h;                                          /* (a kit: the sound shown's) */
    char t[16];
    hit_view(sel_trk(), step_shown(ui.held_first), &h);
    for (int i = 0; i < 2; i++) {
        const uint8_t c = (uint8_t)SC_OF(i ? h.comp2 : h.comp), v = i ? h.cval2 : h.cval, tc = (uint8_t)TC_OF(i ? h.comp2 : h.comp);
        kv(&k[i * 2], i ? T(TRICK_2) : T(TRICK_1), c ? TXT(COMP_NAME_OFF[c % NSC]) : "-", c, NSC - 1);
        k[i * 2].lst = 1;
        if (ui.trickpg == 2) {                       /* its chance (#75): as a step's */
            static char ct[2][16];
            const int cv = tc ? pats.tcond[tc - 1] : 0;
            ct[i][0] = 0;
            cond_text(cv, ct[i]);
            if (c) {
                kv(&k[i * 2 + 1], T(CHANCE), ct[i], cv, COND_END - 1);
                k[i * 2 + 1].lst = 1;
            } else
                kv0(&k[i * 2 + 1], T(CHANCE), "-");
        } else if (c) {
            const int vn = sc_is_skip(c) ? (int)SK_MODE(v) * 10 + (int)SK_N(v) : v;
            const int vm = sc_is_skip(c) ? 29 : c == SC_JUMP ? JUMP_LAST : 9;
            kv(&k[i * 2 + 1], T(VALUE), comp_val_text(c, v, t), vn, vm);
            k[i * 2 + 1].lst = 1;                    /* (a named value of the trick's: a choice) */
        } else
            kv0(&k[i * 2 + 1], T(VALUE), "-");
    }
}
/* The lock editor and its knob gestures use the same parameter buffer for the selected step. */
static uint8_t lock_par[NTP] LOOM_CR;
/* the lock editor: a step held + EDIT / ENV / FX / LFO: that page's four, with the lock's value ("-": none) */
static void lock_knobs(knob_t *k)
{
    int trk = sel_trk(), pg = ui.lockpg - 1, pt = cur_pat(trk), step = step_shown(ui.held_first);
    uint8_t *pp = lock_par;
    if (step_lfo_page(pg)) {
        const uint8_t *par = proj.trk[trk].par;
        memcpy(pp, par, NTP);
        step_lfo_context(pp, trk, pt, step);
        const int type = pp[TP_LTYPE];
        for (int i = 0; i < 4; i++) {
            const int p = lfo_page_param(pg, i, type);
            if (p < 0)
                continue;
            const int v = step_lock_value(trk, pt, p, step);
            const int base = p == TP_LTYPE ? par[p] : tp_lfo_base(par, p, type);
            kpar_val(&k[i], pp, p, v == LOCK_NONE ? base : v);
            if (k[i].name && v == LOCK_NONE)
                kv0(&k[i], k[i].name, "-");
        }
        return;
    }
    for (int i = 0; i < 4; i++) {
        int p = tp_page_param(pg, i, trk), ln;
        if (p < 0)
            continue;
        if (p == TP_O2SHAPE) {
            const uint8_t *par = proj.trk[trk].par;
            const int wave = step_o2_wave(trk, pt, step);
            const int v = step_lock_value(trk, pt, p, step);
            memcpy(pp, par, NTP);
            pp[TP_O2WAVE] = (uint8_t)wave;
            kpar_val(&k[i], pp, p, v == LOCK_NONE ? o2_shape_base(par, wave) : v);
            if (k[i].name && v == LOCK_NONE)
                kv0(&k[i], k[i].name, "-");
            continue;
        }
        if (pl_lock_page()) {                       /* (Players: the knobs as the step's player names them) */
            const uint8_t *par = proj.trk[trk].par;
            const int player = pl_type(trk);
            memcpy(pp, par, NTP);
            pp[TP_PLAYER] = (uint8_t)player;
            ln = lfind(trk, cur_pat(trk), p, step);
            int v = ln < 0 ? LOCK_NONE : pats.lane[ln].val[LV(step)];
            if (p == TP_AP1 && player == PL_ARP && v < ARP_GATE_LO)
                v = ARP_GATE_LO;
            const int base = tp_is_player_control(p) ? tp_player_base(par, p, player) : par[p];
            kpar_val(&k[i], pp, p, v == LOCK_NONE ? base : v);
            if (v == LOCK_NONE)
                kv0(&k[i], k[i].name, "-");
            continue;
        }
        ktp(&k[i], trk, p);
        if (!k[i].name)
            continue;
        ln = lfind(trk, cur_pat(trk), p, step);
        if (ln < 0 || pats.lane[ln].val[LV(step)] == LOCK_NONE)
            kv0(&k[i], k[i].name, "-");
        else
            ktp_val(&k[i], trk, p, pats.lane[ln].val[LV(step)]);
    }
}
/* an FX track's effect (its slot 1's), and how the screen names it: "chorus", or "reverb hall" */
static int fx_ef(int trk) { return proj.trk[trk].par[TP_CTYPE] % NEF; }
static int fx_mode(int trk) { return proj.trk[trk].par[TP_S1X1] % NRV; }
static const char *fx_label(int trk)
{
    static char t[2][24];
    static uint8_t at;
    char *o = t[at++ & 1u];
    if (fx_ef(trk) != EF_REVERB)
        return nm_at(EF_N, fx_ef(trk));
    o[0] = 0;
    s_cat2(s_cat(o, nm_at(EF_N, EF_REVERB)), " ", nm_at(RV_NAME, fx_mode(trk)));
    return o;
}
/* an effect's four knobs, 00..99; the delay's time as a note ("1/8D", or what the line plays: "1/4 as 1/8") and its
 * fine in % */
static char *dl_name(char *o, int d, int h)
{
    o = s_num(o, "1/", (uint32_t)FX_DL_NOTE[d] << h);
    if (FX_DL_MARK[d])
        *o++ = FX_DL_MARK[d], *o = 0;
    return o;
}
/* a slot page's knobs: its effect's three as the catalog names them and the mix (a send's: its return, a level as a
 * track's fader); the delay's time as what the line plays ("1/4 as 1/8": too long for it), its repeats at the top
 * "hold" */
static void slot_knobs(knob_t *k, int pg)
{
    uint8_t mp[NTP];
    int trk, q;
    const uint8_t *par = slot_vals(pg, mp, &trk, &q);
    const uint16_t *sl = TP_SLOT[q];
    for (int i = 0; i < 4; i++) {
        int p = sl[i == 3 ? SL_MIX : SL_K1 + i];
        if (trk < 0)
            kpar_val(&k[i], par, p, par[p]);
        else
            ktp(&k[i], trk, p);
    }
    if (trk >= 0 && is_fx(trk))
        k[3].name = T(return);
    if (par[sl[SL_EF]] == EF_DELAY) {
        char t[24];
        int v = par[sl[SL_K1]], d = fx_delay_div(v);
        int h = fx_delay_halves(v, par[sl[SL_X1]], seq_tempo(&seq), engine_delay_len(trk, q));
        char *e = dl_name(t, d, h);                  /* (what it plays: the line too short, its time halved, "max") */
        if (h)
            bpe_cat(e, S_CAPPED);
        kv(&k[0], k[0].name, t, d, FX_DL_N - 1);
        k[0].lst = 1;                                /* (the delay's divisions) */
        if (par[sl[SL_K2]] >= 127)                   /* repeats at the top: held (fx_delay_fb 1) */
            kv(&k[1], k[1].name, T(hold), 127, 127);
    }
}
static void aux_engine_knobs(knob_t *k, int trk)
{
    static const struct { names_t tab; uint8_t p, n, mask; } BK[4] = {
        {NOTE_NAME, TP_E2, 12, 0xFFu}, {BS_NAME, TP_E3, NBS, 0xFFu},
        {LINK_NAME, TP_E4, 9, 0xFFu},  {ONOFF, TP_BSNAP, 2, 1u},
    };
    const uint8_t *par = proj.trk[trk].par;
    if (trk == AUX_BRAIN) {
        for (int i = 0; i < 4; i++)
            kname(&k[i], nm_at(BRAIN_KNOB, i), BK[i].tab, par[BK[i].p] & BK[i].mask, BK[i].n);
    } else if (trk == AUX_WEAVE) {
        kname(&k[0], T(latch), ONOFF, par[TP_E1], 2);
    } else
        slot_knobs(k, fx_pg(trk));
}
/* the MOD page's knobs: KNOB 1 the scene's MOD pattern ("-" none), 2 its length, 3 its scale, 4 the lane's target (its
 * own knob: the value a MOD lane holds now a dot); a step held: KNOB 4 the lane's value there ("-" none) */
static void mod_knobs(knob_t *k)
{
    const int pt = mod_pat_now(), sm = pats.scene_mod[cur_scene()], l = mod_lane_now();
    const modpat_t *mp = &pats.mod[pt];
    if (ui.held) {
        if (l >= 0) {
            const lane_t *L = &pats.lane[l];
            const int tg = lane_mod_tgt(L), v = mval(l, step_shown(ui.held_first));
            mod_knob_v(&k[3], tg, L->param, v == LOCK_NONE ? mod_val(tg, L->param) : v);
            if (v == LOCK_NONE)
                kv0(&k[3], k[3].name, "-");
        }
        return;
    }
    {
        static char pn[6];
        pn[0] = 0;
        s_num(pn, "P", (uint32_t)pt + 1u);
        kv(&k[0], T(PATTERN), sm ? pn : "-", sm, NPATT);
        k[0].lst = 1;
    }
    if (!sm)                                         /* (none: KNOB 1 alone) */
        return;
    kn(&k[1], T(PAT_LEN), md_len(mp), MOD_STEPS);
    kname(&k[2], T(SCALE), TS_NAME, mp->scale, NTS);
    if (l >= 0 && !(seq.rec && playing())) {         /* KNOB 4 sets the lane's value on the step last tapped ("-" none
                                                      * there; "STEP -": none tapped) */
        static char sn[10];
        const lane_t *L = &pats.lane[l];
        const int tg = lane_mod_tgt(L), st = mod_tap_step(l), v = st < 0 ? LOCK_NONE : mval(l, st);
        mod_knob_v(&k[3], tg, L->param, v == LOCK_NONE ? mod_val(tg, L->param) : v);
        sn[0] = 0;
        if (st < 0)
            s_cat(sn, "STEP -");
        else
            s_num(sn, T(STEP_), (uint32_t)st + 1u);
        k[3].name = sn;
        if (v == LOCK_NONE)
            kv0(&k[3], sn, "-");
    } else if (l >= 0) {                             /* REC while playing: the target's own, written as it turns */
        const lane_t *L = &pats.lane[l];
        const int tg = lane_mod_tgt(L);
        mod_knob_v(&k[3], tg, L->param, mod_val(tg, L->param));
        if (mod_view())                              /* MOD VIEW: the value playing, the knob's own a tick */
            kmod(&k[3], tg, L->param);
        else if (tg != MODT_MST && k[3].max > 0) {   /* the MOD lane's value now: a dot on its bar */
            int lv = engine_live(tg, L->param);
            if (lv >= 0)
                k[3].live = clampi(lv - mod_lo(tg, L->param), 0, k[3].max);
        }
    }
}
/* the Slices page's: the slice selected, its start as a time in the sample and as a fraction of it (of 65,536: what FINE
 * turns), the zoom */
static const char SL_NAME[] = "slice";           /* (the screen reader says the count after it: sp_knob) */
static void sl_knobs(knob_t *k)
{
    static const char *const NM[4] = {SL_NAME, T(start), T(fine), T(zoom)};
    char t[16], *e;
    sl_t v;
    if (!sl_now(&v)) {
        for (int i = 0; i < 4; i++)
            kv0(&k[i], NM[i], "-");
        return;
    }
    kn(&k[0], NM[0], v.k + 1, 0);
    k[0].num = v.k;
    k[0].max = v.n - 1;
    if (v.k || v.n < (int)SMP_NCUT) {
        uint32_t f = smp_cut_at(v.pt, 65536u, v.n, v.k);
        uint32_t ms = smp_cut_at(v.pt, v.s->n, v.n, v.k) * 1000u / v.s->rate;   /* (SMP_NMAX * 1000 fits) */
        e = num_s(ms / 1000u, t);
        *e++ = '.';                                  /* (four digits; large type three: one line with its unit) */
        for (uint32_t q = 100u, i = ms < 10000u ? LY(3, 2) : ms < 100000u ? LY(2, 1) : 1; i--; q /= 10u)
            *e++ = (char)('0' + ms / q % 10u);
        s_cat(e, " s");
        kv(&k[1], NM[1], t, (int32_t)(f >> 8), 255);
        kn(&k[2], NM[2], (int32_t)f, 65535);
    } else {
        kv0(&k[1], NM[1], T(fixed));
        kv0(&k[2], NM[2], T(fixed));
    }
    s_num(t, "x", 1u << ui.sl_zoom);
    kv(&k[3], NM[3], t, ui.sl_zoom, SL_ZOOM);
}
/* the steps the notes shown go round after, and where they are: the pattern's, or the drum shown's own (drum_len) */
static int shown_own(int trk)
{
    return is_drum(trk) ? drum_len_plays(drum_len(pats.lane, trk, cur_pat(trk), ui.dsound % NDRUM), tpat(trk)) : 0;
}
static int shown_len(int trk) { const int n = shown_own(trk); return n ? n : tp_len(tpat(trk)); }
static int shown_pos(int trk)
{
    const int n = shown_own(trk);
    return n && !seq.t[trk].wv_on ? (int)(seq.t[trk].nstep % (uint32_t)n) : eng_step[trk];
}
static int drum_held(void)                           /* a kit's black key held on Steps or Feel: KNOB 2 its length */
{
    for (int k = 0; steps_page(ui.page) && !ui.held && is_drum(sel_trk()) && k < NKEYS; k++)
        if (ui.kmode[k] == KM_SOUND && (ui.keys >> k & 1u))
            return 1;
    return 0;
}
/* Does HOME + KNOB 2 currently fine-adjust PAT LEN? Used for the panel hints. */
static int pat_len_hint(void)
{
    return !ui.held && !rec_settings() && !ui.lockpg && !ui.trickpg &&
           (ui.page == P_MOD ? !mod_none() : step_note_page(ui.page) && is_seqt(sel_trk()) && !pat_none(sel_trk()) && !drum_held());
}
static void knob_drum_len(knob_t *k)                 /* a number, or past the highest PAT: the pattern's, whatever it is */
{
    const int n = drum_len(pats.lane, sel_trk(), cur_pat(sel_trk()), ui.dsound % NDRUM), top = tp_len(tpat(sel_trk())) + 1;
    char t[8];
    if (n)
        num_s((uint32_t)n, t);
    kv(k, T(DRUM_LEN), n ? t : T(PAT), n ? n : top, top);
}
/* what ROTATE moves: a kit's sound shown alone, else (0xFF) the whole pattern */
static int rot_snd(void) { return is_drum(sel_trk()) ? ui.dsound % NDRUM : 0xFF; }
/* its count for that pattern and sound: kept through other edits (the pattern's length changed: on from there), 0 for
 * another. smv.d is the part of it the undo's stage can take back exactly (rot_now; recording: none, each click goes
 * from the pattern as it is, with what was recorded since) */
static int16_t rot_c;
static uint16_t rot_k;
static uint16_t rot_key(void) { return (uint16_t)((sel_trk() * NPATT + cur_pat(sel_trk())) << 8 | rot_snd()); }
static int rot_now(void) { return smv.on && smv.rot && !seq.rec && smv.snd == rot_snd() && rot_k == rot_key() ? smv.d : 0; }
static void mv_end(void)                              /* an edit: steps moved stay where they are, ROTATE's count too */
{
    if (smv.on && smv.rot)
        rot_c = (int16_t)(rot_c + smv.d);
    smv.on = 0;
}
static __attribute__((noinline)) void ktp_page(knob_t *k, int trk, int p)
{
    for (int i = 0; i < 4; i++)
        ktp(&k[i], trk, tp_page_param(p, i, trk));
}
static __attribute__((noinline)) void kpat_cued(knob_t *k, const char *nm, const char *cue_nm, int trk)
{
    if (playing() && seq.pcue[trk] < NPATT && seq.pcue[trk] != cur_pat(trk)) {
        char c[8], *ce = num_s((uint32_t)cur_pat(trk) + 1u, c);
        *ce++ = '>';
        num_s((uint32_t)seq.pcue[trk] + 1u, ce);
        kv(k, cue_nm, c, seq.pcue[trk] + 1, NPATT);
    } else if (pat_none(trk))
        kv(k, nm, "-", 0, NPATT);
    else
        kn(k, nm, cur_pat(trk) + 1, NPATT);
    k->lst = 1;                                      /* (a pattern picked, not an amount) */
}
static void page_knobs(knob_t *k)
{
    int trk = sel_trk(), p = ui.page;
    tpat_t *tp = tpat(trk);
    char t[16], *e;
    memset(k, 0, 4 * sizeof k[0]);
    for (int i = 0; i < 4; i++)
        k[i].live = -1;
    if (rec_settings()) {                            /* REC held: the record settings */
        NAMES(COUNT_NAME, NCIN, "off", "1 bar", "2 bars", "first note");
        NAMES(REC_MODE_NAME, 4, "auto", "overdub", "replace", "extend");
        kname(&k[0], T(CLICK), METRO_NAME, METRO_POS[proj.metronome < SEQ_NMETRO ? proj.metronome : SEQ_METRO_REC], SEQ_NMETRO);
        kname(&k[1], T(COUNT), COUNT_NAME, (proj.rsv[0] & 15) < NCIN ? proj.rsv[0] & 15 : 0, NCIN);
        if (is_seqt(trk))
            kn(&k[2], T(QUANT), tp->quant, 100);
        kname(&k[3], T(MODE), REC_MODE_NAME, rec_mode(), 4);
        return;
    }
    if (ui.lockpg) {
        lock_knobs(k);
        return;
    }
    if (p == P_MOD) {
        mod_knobs(k);
        return;
    }
    if (steps_page(p) && is_seqt(trk)) {
        if (ui.trickpg) { comp_knobs(k); return; }
        if (ui.held) { step_knobs(k); return; }
    }
    if (sl_page()) {
        sl_knobs(k);
        return;
    }
    if (trk == AUX_BRAIN && p == P_SUB) {            /* the Follow page: the track whose notes set the chords */
        kname(&k[0], T(FOLLOW), LINK_NAME, proj.trk[AUX_BRAIN].par[TP_E1] % 9u, 9);
        return;
    }
    switch (p) {
    case P_ARRANGE:
        tempo_text(t);
        kv(&k[0], T(TEMPO), t, (int)proj.tempo_x10 / 10 - 40, 180);
        kname(&k[1], T(GROOVE), GR_NAME, proj.groove, NGROOVE);
        k[0].glb = k[1].glb = 1;
        if (mod_sel()) {                             /* the MOD track: its pattern in this scene ("-" none) */
            static char mpn[6];
            const int m = pats.scene_mod[cur_scene()];
            mpn[0] = 0;
            s_num(mpn, "P", (uint32_t)m);
            kv(&k[3], T(MOD_PAT), m ? mpn : "-", m, NPATT);
            k[3].lst = 1;
        } else if (is_seqt(trk)) {
            static char pn[12];                      /* the track's pattern in this scene ("T2 PAT"; cued: "1>2";
                                                      * THROW's name too long for a knob: "PATTERN") */
            kn(&k[2], T(AMOUNT), tp->groove, 198);
            k[2].num = tp->groove + 99;
            k[2].ctr = 1;
            pn[0] = 0;
            if (s_len(nm_at(TRACK_NAME, trk)) > 3)      /* (COND PAT did not fit: the chip names the track) */
                bpe_cat(pn, S_PATTERN);
            else
                s_cat2(pn, nm_at(TRACK_NAME, trk), T(_PAT));
            kpat_cued(&k[3], pn, pn, trk);
        }
        break;
    case P_SONG: {
        const song_t *sg = &pats.song;
        int cur = ui.name_slot < sg->len ? ui.name_slot : sg->len;
        kn(&k[0], T(SLOT), cur + 1, NSONG);
        k[0].lst = 1;
        if (cur < sg->len) {
            kn(&k[1], T(SCENE), sg->slot[cur].scene + 1, NSCENE);
            k[1].lst = 1;
            kn(&k[2], T(BARS), sg->slot[cur].rep, SONG_BARS);
        } else {
            kv0(&k[1], T(SCENE), "-");
            kv0(&k[2], T(BARS), "-");
        }
        kv(&k[3], T(AT_END), sg->loop ? T(loop) : T(stop), sg->loop != 0, 1);
        k[3].lst = 1;
        break;
    }
    case P_STEPS: case P_GRID:
        if (trk == AUX_WEAVE) {                      /* its pattern (the scene's) and length; a step held: the step's */
            const wvpat_t *wp = &pats.weave[pats.scene[cur_scene()].weave % NPATT];
            kn(&k[0], T(PATTERN), pats.scene[cur_scene()].weave % NPATT + 1, NPATT);
            k[0].lst = 1;
            if (ui.wv_step < WV_NSTEP)
                kn(&k[1], T(STEP_LEN), wp->st[ui.wv_step].len ? wp->st[ui.wv_step].len : 1, WV_NSTEP);
            else
                kn(&k[1], T(PAT_LEN), wp->len, WV_NSTEP);
            break;
        }
        if (!is_seqt(trk))
            break;
        kpat_cued(&k[0], T(PATTERN), T(NEXT), trk);
        kn(&k[1], T(PAT_LEN), tp_len(tp), NSTEP);
        if (drum_held())
            knob_drum_len(&k[1]);
        kname(&k[2], T(SCALE), TS_NAME, TP_SC(tp), NTS);
        if (p == P_GRID && !is_drum(trk)) {
            const int low = grid_low_note(trk);
            grid_pitch_text(low, t);
            kv(&k[3], T(VIEW_PITCH), t, low, GRID_LOW_MAX);
        } else {
            kname(&k[3], T(DIRECTION), DIR_NAME, (int)TP_DIR(tp), NDIR);   /* (GROOVE: Feel's KNOB 1) */
        }
        break;
    case P_BAR:
        if (!is_seqt(trk))
            break;
        kn(&k[0], T(GROOVE), tp->groove, 198);
        k[0].num = tp->groove + 99;
        k[0].ctr = 1;
        e = num_s(tp->nlen, t);
        s_cat(e, "%");
        kv(&k[1], T(GATE), t, tp->nlen, 100);   /* (the note length of steps with none of their own) */
        if (drum_held())
            knob_drum_len(&k[1]);
        if (lst.open)                                /* (the SEL list's alone: it only matters to a recording, and REC
                                                      * held has it) */
            kn(&k[2], T(QUANT), tp->quant, 100);
        else {                                       /* how far it has been turned */
            char q[8];
            const int n = shown_len(trk), d = rot_k == rot_key() ? (rot_c + (smv.on && smv.rot ? smv.d : 0)) % n : 0;
            num_i(d, d > 0 ? s_cat(q, "+") : q);
            kv(&k[2], T(ROTATE), q, d + n, 2 * n);
        }
        kn(&k[3], T(RAMP), tp->shape, 100);
        break;
    case P_EUC:                                      /* Euclid: its hits of the key shown (a kit) or the track */
        if (!is_seqt(trk) || is_aux(trk))
            break;
        kn(&k[0], T(PULSES), eu_get(trk, EU_PULSES) < eu_len(trk) ? eu_get(trk, EU_PULSES) : eu_len(trk), eu_len(trk));
        if (eu_get(trk, EU_LEN))
            kn(&k[1], T(LENGTH), eu_get(trk, EU_LEN), EU_MAX);
        else
            kv(&k[1], T(LENGTH), T(pattern), 0, EU_MAX);
        kn(&k[2], T(OFFSET), eu_get(trk, EU_ROT) % (eu_len(trk) > 0 ? eu_len(trk) : 1), eu_len(trk) - 1);
        kn(&k[3], T(VELOCITY), eu_get(trk, EU_VEL) ? eu_get(trk, EU_VEL) : 100, 127);
        break;
    case P_ENGINE:
        if (is_aux(trk)) {
            aux_engine_knobs(k, trk);
            break;
        }
        ktp_page(k, trk, p);
        break;
    case P_FX1: case P_FX2: case P_CHARACTER: case P_INSERT: case P_MASTER2:   /* a slot (its effect: PRESETS, SEL) */
        slot_knobs(k, p);
        break;
    case P_SENDS: {                                  /* the instrument's sends (a kit's: the key's), pan and level */
        ktp_page(k, inst_trk(), P_SENDS);
        k[0].name = T(fx_1);
        k[1].name = T(fx_2);
        break;
    }
    case P_PLAY:
        if (is_fx(trk)) {
            static const struct { name_t nm; uint8_t p; } FX2[3] = {
                {NM(LOW_CUT), TP_FENV}, {NM(HIGH_CUT), TP_CUT}, {NM(SEND_TO_FX_2), TP_SEND2}
            };
            const uint8_t *par = proj.trk[trk].par;
            for (int i = 0; i < (trk == AUX_FX1 ? 3 : 2); i++)
                kn(&k[i], TXT(FX2[i].nm), par[FX2[i].p], 127);
        } else if (!is_aux(trk))
            ktp_page(k, trk, p);
        break;
    case P_WEAVE: {                                  /* the track's weave: the track and pattern woven in, the rule */
        int f = wv_from(trk);
        static char wt[8];
        kv(&k[0], T(FROM), f ? nm_at(TRACK_NAME, f - 1) : T(off), f, NSEQT);
        k[0].lst = 1;
        s_num(wt, "P", (uint32_t)wv_pat(trk) + 1u);
        kv(&k[1], T(PATTERN), f ? wt : "-", wv_pat(trk), NPATT - 1);
        k[1].lst = 1;
        kname(&k[2], T(KEEP), WEAVE_NAME, wv_rule(trk), NWV);
        if (f) {
            NAMES(WEAVE_PLAYS, 2, "always", "on WEAVE");
            kname(&k[3], T(PLAYS), WEAVE_PLAYS, wv_cued(trk), 2);
        }
        break;
    }
    case P_THROWS:
        kname(&k[0], T(LATCH), ONOFF, proj.trk[AUX_PUNCH].par[TP_E1] & 1u, 2);
        for (int i = 1; i < 4; i++) {                /* the drums', the melodic tracks', the mix's filter ("drums" "off"
                                                      * here would read as muted) */
            NAMES(MFILT_OFF, 3, "drum filter", "mel filter", "mix filter");
            const int m = mst_m(p, i);
            mfilt_knob(&k[i], m, proj.master[m]);
            if (master_filter_hz(proj.master[m]) == 0.0f)
                k[i].name = nm_at(MFILT_OFF, i - 1);
        }
        break;
    case P_MIX:
        if (is_fx(trk))
            ktp(&k[3], trk, TP_CMIX);
        else if (!is_aux(trk)) {                     /* (the conductor and the throws: no sound, no knobs; a kit's
                                                      * sends are its keys': FX, Sends) */
            ktp_page(k, trk, P_MIX);
            k[0].name = T(FX_1);
            k[1].name = T(FX_2);
        }
        break;
    case P_MASTER: case P_MFILT: case P_MASTER3:
        for (int i = 0; i < 4; i++) {
            int m = mst_m(p, i);
            if (mfilt_k(m) >= 0)                     /* drum LP 5.8 kHz, melodic off, mix HP 120 Hz */
                mfilt_knob(&k[i], m, proj.master[m]);
            else if (m == MS_PUMP) {
                char pt[12];
                pump_text(proj.master[m], pt);
                kv(&k[i], nm_at(MS_NAME, m), pt, proj.master[m], 127);
            } else
                kn(&k[i], nm_at(MS_NAME, m), proj.master[m], 127);
        }
        break;
    case P_GLFO: {                                   /* the shared LFO (synth.h GS_*, GD_*): the conductor's slots */
        const uint8_t *g = proj.trk[AUX_BRAIN].par;
        static char rt[12];
        glfo_rate_text(g[TP_LSPEED], rt);
        kname(&k[0], T(SHAPE), GLFO_SHAPE, g[TP_LTYPE] % (NGS + 1), NGS + 1);
        if (g[TP_LTYPE] == 1 + GS_PUMP) {            /* a pump: its source, depth, release (as a track's pump) */
            static uint8_t pp[NTP] LOOM_CR;          /* (a track's pump, for its knobs' texts: release in TP_LX) */
            pp[TP_LTYPE] = LT_PUMP;
            kpar_val(&k[1], pp, TP_LSPEED, g[TP_LSPEED] > DUCK_KICK ? DUCK_KICK : g[TP_LSPEED]);
            kpar_val(&k[2], pp, TP_LAMT, g[TP_LAMT]);
            kpar_val(&k[3], pp, TP_LX, g[TP_LDEST]);
            break;
        }
        kv(&k[1], T(RATE), rt, g[TP_LSPEED], 127);
        kn(&k[2], T(AMOUNT), (int)g[TP_LAMT] - 64, 127);
        k[2].num = g[TP_LAMT];
        k[2].ctr = 1;
        kname(&k[3], T(TARGET), GLFO_DEST, g[TP_LDEST] % NGD, NGD);
        break;
    }
    case P_SETUP:
        kname(&k[0], T(LIGHTS), LIGHTS_NAME, proj.lights, 3);
        kname(&k[1], T(CLOCK), CLOCK_NAME, CLOCK_POS[proj.clock % SEQ_NCLK], SEQ_NCLK);
        kname(&k[2], T(NOTES_OUT), ONOFF, proj.send_notes != 0, 2);
        kv(&k[3], T(THEME), THEME_OF_PROJ()->name, theme_ix(), (int)NTHEMES - 1);
        k[3].lst = 1;
        break;
    case P_VOICES:
        break;
    case P_STATUS:
        kv(&k[0], T(CORES), proj.one_core ? T(one) : T(two), proj.one_core != 0, 1);
        k[0].lst = 1;
        break;
    default:                                         /* the sound pages: every knob through tp_info_par */
        if (kp_page(trk, p)) {
            kp_knobs(k, trk);
            break;
        }
        if (!is_aux(trk))
            ktp_page(k, trk, p);
        if (p == P_PLAY2 && grp_knob(trk)) {         /* KNOB 1: the track's group (trk_drums) */
            kv(&k[0], T(GROUP), trk_drums(trk) ? T(drums) : T(melodic), trk_drums(trk), 1);
            k[0].lst = 1;
        }
        if (p == P_PLAYERS3 && pl_type(trk) == PL_ARP)   /* KNOB 2: the arp's keys (arp_chords) */
        {
            kv(&k[1], T(KEYS), arp_chords(trk) ? T(chords) : T(notes), arp_chords(trk), 1);
            k[1].lst = 1;
            kn(&k[3], T(STEPS), arp_steps(trk), ARP_STEPS);
        }
        if (p == P_PLAYERS && pl_type(trk) == PL_STRUM && proj.trk[trk].par[TP_P3] == CH_HELD) {   /* KNOB 4, chord, on held:
                                                      * the held chord's name ("m9"), or how many notes it has */
            const player_t *pl = &seq.player[trk];
            const char *nm = pl->nchord ? chord_shape_name(pl->chord, pl->nchord) : 0;
            static char hn[12];
            hn[0] = 0;
            if (nm)
                s_cat(hn, nm);
            else if (pl->nchord)
                s_cat(num_s((uint32_t)pl->nchord, hn), T(_notes));
            else
                s_cat(hn, T(held));
            kv(&k[3], T(chord), hn, CH_HELD, NCHORD - 1);
        }
        break;
    }
    if (seq.mod_own && mod_view())                   /* MOD VIEW: a knob a MOD lane holds shows the value playing */
        for (int i = 0, tg; i < 4; i++) {
            int q = knob_target(i, &tg);
            if (q >= 0)
                kmod(&k[i], tg, q);
        }
}
static int knobs_shown(void)
{
    knob_t k[4];
    page_knobs(k);
    return k[0].name || k[1].name || k[2].name || k[3].name;
}
/* a knob in large type (68 px): its name at 18 px (two words too wide: a line each at 15; one word too
 * wide: 15), its value at 31 (a number with a unit: the unit at 15 after it; a word too wide: 23, then two lines, then
 * 18), the bar at the foot */
#define KL_LW 57                                     /* large type: a knob's label (with 1 px to spare), its value */
#define KL_VW 52                                     /* (no separators: the gaps between them) */
/* a knob's bar (centred at cx, half-width hw, at y), plus live lock/motion dot and MOD VIEW tick */
#define KNOB_PILLS 5                                 /* a list of this many options or fewer: a pill each; 6 and more: a thumb */
#define KNOB_THUMB 10                                /* the thumb's width */
static __attribute__((noinline)) void knob_bar(const knob_t *k, int32_t cx, int32_t hw, int32_t y, int hot)
{
    if (k->max <= 0)
        return;
    const int32_t x = cx - hw, w = 2 * hw, bw = w * clampi(k->num, 0, k->max) / k->max;
    const uint32_t c = hot ? CK_SEL : k->glb ? CK_AUX : CK_NOW;
    if (k->lst) {                                    /* a list's knob: where it is in its options (#106) */
        const int n = k->max + 1, at = clampi(k->num, 0, k->max);
        if (n <= KNOB_PILLS)                         /* a pill for each option, this one lit (as the page dots) */
            for (int i = 0; i < n; i++) {
                const int32_t x0 = x + i * (w + 2) / n, x1 = x + (i + 1) * (w + 2) / n - 2;
                ui_r(x0, y, x1 - x0, HRC(6, 3, i == at ? c : CK_LINE));
            }
        else {                                       /* more: a thumb along a thin track, as a scroll bar's */
            ui_r(x, y + 2, w, HRC(2, 0, CK_LINE));
            ui_r(x + (w - KNOB_THUMB) * at / k->max, y, KNOB_THUMB, HRC(6, 3, c));
        }
    } else {                                         /* an amount: the bar, filled to it */
        ui_r(x, y, w, HRC(6, 3, CK_LINE));
        if (k->ctr) {                                /* (the centre: half the knob's travel) */
            const int32_t at = x + bw;
            if (at < cx - 3)
                ui_r(at, y, cx - at, HRC(6, 3, c));
            else if (at > cx + 3)
                ui_r(cx, y, at - cx, HRC(6, 3, c));
            else
                ui_r(cx - 3, y, 6, HRC(6, 3, c));
        } else if (bw > 0)
            ui_r(x, y, bw < 6 ? 6 : bw, HRC(6, 3, c));
    }
    if (k->live >= 0) {                              /* a lock or a motion holds it now: where, a dot on the bar */
        int32_t lx = x + (w - 6) * k->live / k->max;
        ui_r(lx - 1, y - 2, 8, HRC(10, 4, CK_BG));
        ui_r(lx, y - 1, 6, HRC(8, 3, CK_REC));
    }
    if (k->mod) {                                    /* MOD VIEW's tick across a knob's bar */
        int32_t tx = x + (w - 2) * (k->mod - 1) / k->max;
        ui_r(tx - 1, y - 3, 4, HRC(11, 0, CK_PANEL));
        ui_r(tx, y - 2, 2, HRC(9, 0, CK_TEXT));
    }
}
static void knob_large(int32_t cx, const knob_t *k, int hot, uint32_t vc)
{
    char nm[LABEL_MAX], a[24];
    const char *v = k->val;
    uint32_t i, sp;
    int32_t w;
    label(k->name, nm);
    if (ui_tw(FT_XS, nm) > KL_LW - 1 && s_len(nm) > 4) {   /* a few pixels too wide: the letters 1 px closer */
        loom_track = 1;
        if (ui_tw(FT_XS, nm) > KL_LW - 1)
            loom_track = 0;
    }
    if (ui_tw(FT_XS, nm) <= KL_LW - 1) {
        ui_t(cx, 1, nm, FCAP(FT_XS, AL_C, hot ? CK_TEXT : CK_DIM, 22));
        loom_track = 0;
    }
    else if (nm[sp = (uint32_t)s_find_sp(nm)]) {
        nm[sp] = 0;
        ui_t(cx, -1, nm, FSPEC(FT_LS, AL_C, hot ? CK_TEXT : CK_DIM));
        ui_t(cx, 10, nm + sp + 1, FSPEC(FT_LS, AL_C, hot ? CK_TEXT : CK_DIM));
    } else
        ui_tf(cx, 1, nm, FWCAP_C(FT_LS, KL_LW, hot ? CK_TEXT : CK_DIM, 22));
    sp = (uint32_t)s_find_sp(v);
    for (i = 0; i < sp && i < sizeof a - 1u; i++)
        a[i] = v[i];
    a[i] = 0;
    if (ui_tw(FT_M, v) <= KL_VW)
        ui_t(cx, 22, v, FCAP(FT_M, AL_C, vc, 34));
    else if (v[sp] && v[sp + 1] >= 'A' && s_len(v + sp + 1) <= 3 && (a[0] <= '9' || a[0] == '-' || a[0] == '+') &&
             ui_tw(FT_LM, a) + 2 + ui_tw(FT_LXS, v + sp + 1) - (int32_t)s_len(a) + 1 <= KL_VW) {
        /* a number and its unit (331 ms, 2.9 kHz: three letters at most): the number at 31 with the unit at 15, or
         * at 23 with the unit at 12 */
        int big = ui_tw(FT_M, a) + 3 + ui_tw(FT_LS, v + sp + 1) <= KL_VW;
        const felucca_font_t *f = big ? &FONT_M : &LFONT_M, *u = big ? &LFONT_S : &LFONT_XS;
        int32_t x, y = cap_y(22, 34, f), gap = big ? 3 : 2;
        if (!big && text_w(f, a) + gap + text_w(u, v + sp + 1) > KL_VW)
            loom_track = 1;                          /* (a pixel or two over: the digits 1 px closer) */
        w = text_w(f, a) + gap + text_w(u, v + sp + 1);
        x = cv_text(cx - w / 2, y, f, a, ui_col(vc)) + gap;
        loom_track = 0;
        cv_text(x, y + f->h - u->h - (big ? 3 : 2), u, v + sp + 1, K_DIM);
    } else if (ui_tw(FT_LM, v) <= KL_VW)
        ui_t(cx, 22, v, FCAP(FT_LM, AL_C, vc, 34));
    else if (v[sp]) {                                /* two words: two lines */
        ui_tf(cx, 21, a, FWCAP_C(FT_XS, KL_VW, vc, 0));
        ui_tf(cx, 38, v + sp + 1, FWCAP_C(FT_XS, KL_VW, vc, 0));
    } else if (ui_tw(FT_XS, v) <= KL_VW)
        ui_t(cx, 22, v, FCAP(FT_XS, AL_C, vc, 34));
    else {                                           /* (15 px; a pixel or two over: the letters 1 px closer) */
        loom_track = ui_tw(FT_LS, v) > KL_VW;
        ui_tf(cx, 22, v, FWCAP_C(FT_LS, KL_VW, vc, 34));
        loom_track = 0;
    }
    knob_bar(k, cx, 25, 57, hot);        /* (1 px lower sat on the hints, 1 px higher met a two-line value's second line) */
}
static void knobs_paint(const knob_t *k, int now_touch)   /* the knob band (draw_knobs), one strip of it */
{
    uint32_t i;
    if (!(k[0].name || k[1].name || k[2].name || k[3].name))
        return;
    ui_r(0, 0, 240, HRC(KNB_H - (band->compact ? 1 : 2), 6, CK_PANEL));
    for (i = 0; i < 4; i++) {
        int32_t x = (int32_t)i * 60, cx = x + 30;
        int hot = now_touch && ui.touched == (int)i, lock = ui.lockpg && !s_eq(k[i].val, "-");
        const uint32_t vc = hot ? CK_SEL : lock ? CK_REC : CK_TEXT;
        if (i && !LARGE)                             /* (large type: the gaps alone) */
            ui_r(x, 10, 1, HRC(KNB_H - 22, 0, CK_LINE));
        if (!k[i].name)
            continue;
        if (band->compact) {
            const int roomy = KNB_H > 28;
            const int label_font = roomy ? FT_LXS : FT_COMPACT;
            /* Use the smaller value font for knob 4 so long direction names fit. */
            const int value_font = roomy && i != 3 ? FT_LS : label_font;
            char nm[LABEL_MAX];
            ui_tf(cx, 1 + roomy, label(k[i].name, nm), FWCAP_C(label_font, 56, hot ? CK_TEXT : CK_DIM, 0));
            ui_tf(cx, KNB_H / 2, k[i].val, FWCAP_C(value_font, 56, vc, 0));
            continue;
        }
        if (LARGE) {
            knob_large(cx, &k[i], hot, vc);
            continue;
        }
        char nm[LABEL_MAX];
        ui_tf(cx, -1, label(k[i].name, nm), FWCAP_C(FT_XS, 60, hot ? CK_TEXT : CK_DIM, 0));   /* (1 px up: "Target" clear of
                                                  * a two-line value's first) */
        if (upper_only(k[i].val) && ui_tw(FT_M, k[i].val) <= 48)   /* (48 px: clear of the lines between) */
            ui_t(cx, 12, k[i].val, FCAP(FT_M, AL_C, vc, 28));
        else if (ui_tw(FT_B, k[i].val) <= 48)
            ui_t(cx, 12, k[i].val, FCAP(FT_B, AL_C, vc, 28));
        else if (ui_tw(FT_XS, k[i].val) <= 48)
            ui_t(cx, 12, k[i].val, FCAP(FT_XS, AL_C, vc, 28));
        else if (k[i].val[s_find_sp(k[i].val)] || (!k[i].file && s_find_c(k[i].val, '-'))) {   /* two words: two lines ("ramp" /
                                                  * "down"; "ping-" / "pong": a hyphen stays on the first) */
            char a[24];
            const char *sp = k[i].val + s_find_sp(k[i].val);
            if (!*sp)
                sp = k[i].val + s_find_c(k[i].val, '-');   /* (sp + 1, after the hyphen, starts the second line) */
            uint32_t n = (uint32_t)(sp - k[i].val) + (*sp == '-');
            n = n < sizeof a - 1u ? n : sizeof a - 1u;
            for (uint32_t j = 0; j < n; j++)
                a[j] = k[i].val[j];
            a[n] = 0;
            ui_tf(cx, 12, a, FWCAP_C(FT_XS, 48, vc, 0));
            ui_tf(cx, 24, sp + 1, FWCAP_C(FT_XS, 48, vc, 0));
        } else
#if LOOM_CARD
            fb_fit(cx - 24, cap_y(12, 28, &FONT_XS), &FONT_XS, k[i].val, 48, ui_col(vc));   /* (a card file's long name: its
                                                                                             * start and end) */
#else
            ui_tf(cx - 24, 12, k[i].val, FWCAP(FT_XS, 48, vc, 28));
#endif
        knob_bar(&k[i], cx, 22, 39, hot);   /* (2 px up from the hints: 41 sat on them, 2026-12-20) */
    }
}
static __attribute__((noinline)) void draw_knobs(void)
{
    knob_t k[4];
    uint32_t h = hash_tag(ui.page | (uint32_t)ui.touched << 8), i;
    int now_touch = plat_ms() < ui.touch_until;
    page_knobs(k);
    for (i = 0; i < 4; i++) {
        h = hash_s(h, k[i].val);
        h = hash_s(h, k[i].name);
        h = hash_u(h, (uint32_t)k[i].num << 8 | (uint32_t)(k[i].name != 0) | (uint32_t)(k[i].live + 1) << 20);
        h = hash_u(h, (uint32_t)k[i].max);
        if (k[i].mod)
            h = hash_u(h, (uint32_t)k[i].mod);
    }
    h = hash_u(h, (uint32_t)now_touch | (uint32_t)ui.lockpg << 1);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    for (int32_t r0 = 0; r0 < KNB_H; r0 += CV_ROWS) {   /* (large type's band is taller than the canvas: in strips) */
        strip_begin(KNB_H, r0, K_BG);
        knobs_paint(k, now_touch);
        cv_blit(0, (uint32_t)(KNB_Y + r0));
    }
}

/* ------------------------------------------------- tag, footer, cards --- */
static void track_crumb(char *t)
{
    int trk = sel_trk();
    char *e = s_cat(t, nm_at(TRACK_NAME, trk));
    if (!is_aux(trk)) {
        e = s_cat(e, " ");
        e = s_cat(e, nm_at(EG_NAME, proj.trk[trk].par[TP_ENGINE] % NENGINE));
    }
    if (is_seqt(trk)) {
        e = s_num(e, ">P", (uint32_t)cur_pat(trk) + 1u);
        if (playing() && seq.pcue[trk] < NPATT && seq.pcue[trk] != cur_pat(trk))   /* cued: it comes at the bar */
            e = bpe_cat_num(e, S_NEXT_P, (uint32_t)seq.pcue[trk] + 1u);
        if (seq.wv_always >> trk & 1u)               /* its weave plays (PLAYS always): not all it plays is in its steps */
            e = trk_pat(bpe_cat(e, S_WOVEN_2), wv_from(trk) - 1, wv_pat(trk));
    }
    s_num(e, ">S", (uint32_t)cur_scene() + 1u);
}
/* a track's name and, an instrument's, its engine ("T4 lace"): the start of a page's tag */
static char *trk_eng(char *t, int trk)
{
    char *e = s_cat(t, nm_at(TRACK_NAME, trk));
    if (trk >= 0 && trk < NTRK)
        e = s_cat2(e, " ", nm_at(EG_NAME, proj.trk[trk].par[TP_ENGINE] % NENGINE));
    return e;
}
static void page_tag(char *t)
{
    char *e;
    *t = 0;
    if (rec_settings()) {                            /* (REC held: not the page's knobs) */
        bpe_cat(t, S_RECORD_SETTINGS);
        return;
    }
    if (ui.page == P_MOD) {                          /* MOD>P2>S3>T2 cutoff (a step held: >step 5) */
        int l = mod_lane_now();
        e = mod_none() ? bpe_cat(t, S_MOD_NONE) : s_num(t, "MOD>P", (uint32_t)mod_pat_now() + 1u);
        e = s_num(e, ">S", (uint32_t)cur_scene() + 1u);
        if (ui.held)
            e = s_num(e, ">step ", (uint32_t)step_shown(ui.held_first) + 1u);
        if (l >= 0)
            mod_tgt_name(lane_mod_tgt(&pats.lane[l]), pats.lane[l].param, s_cat(e, ">"));
        return;
    }
    switch (ui.page) {
    case P_ARRANGE:                                  /* the track ALGORITHM picked, as Mix's (#108: which engine it is,
                                                  * the lanes left as they are); the MOD track picked: the scene */
        if (mod_sel())
            e = s_num(t, "S", (uint32_t)cur_scene() + 1u);
        else {
            track_crumb(t);
            e = t + s_len(t);
        }
        if (seq.cue != 0xFFu && seq.cue != seq.scene)
            bpe_cat_num(e, S_NEXT_S, (uint32_t)seq.cue + 1u);
        break;
    case P_SONG:
        bpe_cat_num(t, S_SONG_SLOTS, (uint32_t)pats.song.len);
        break;
    case P_EUC:
        track_crumb(t);
        if (is_drum(sel_trk()))
            s_cat(s_cat(t + s_len(t), ">"), nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND));
        break;
    case P_GRID: case P_STEPS: case P_BAR:
        track_crumb(t);
        if (ui.lockpg) {
            int lp = ui.lockpg - 1;
            e = t + s_len(t);
            if (is_drum(sel_trk()) && (lp == P_ENGINE || lp == P_SUB || lp == P_PLAY || lp == P_PLAY2 || lp == P_ENV ||
                                       lp == P_FILTER || lp == P_SENDS))
                e = s_cat2(e, ">", nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND));   /* the key the locks reach (its
                                                      * sends too: on a step with two sounds, PRESETS picks) */
            s_cat2(e, ">", page_name_of(lp, sel_trk()));
        } else if (ui.trickpg && (!is_drum(sel_trk()) || ui.trickpg == 2)) {
            s_cat2(t + s_len(t), ">", ui.trickpg == 2 ? T(Chances) : T(Tricks));   /* (the first of a held step's ARP pages,
                                                      * the dots after) */
        } else if (step_held() && hit_edits(sel_trk(), step_shown(ui.held_first)))   /* a kit: the sound its knobs
                                                  * reach (the step: the page's title) */
            s_cat2(t + s_len(t), ">", nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND));
        break;
    case P_ENGINE: case P_PLAY: case P_PLAY2: case P_SUB: case P_OSC2: case P_KMOD: case P_ENV: case P_FILTER: case P_ENV2:
    case P_KITF: case P_MENV1: case P_MENV2: case P_LFO: case P_LFO2:
        track_crumb(t);
        if (is_drum(sel_trk()))                      /* the key the knobs edit (the kit's own pages: the whole kit) */
            s_cat2(t + s_len(t), ">", ui.page == P_KITF ? T(all_sounds)
                                             : nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND));
        break;
    case P_SENDS:                                    /* T4 lace>sends: the track and its engine, as elsewhere (#108) */
        e = s_cat2(trk_eng(t, inst_trk()), ">", T(sends));
        if (is_drum(inst_trk()))                     /* a kit's sends are its keys': the one shown */
            s_cat2(e, ">", nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND));
        break;
    case P_CHARACTER: case P_INSERT: case P_FX1: case P_FX2: case P_MASTER2: {   /* T2>drive, FX 2>reverb>hall */
        uint8_t mp[NTP];
        int st, q;
        const uint8_t *par = slot_vals(ui.page, mp, &st, &q);
        const int ef = par[TP_SLOT[q][SL_EF]] % NEF;
        e = s_cat2(st < 0 ? s_cat(t, T(master)) : trk_eng(t, st), ">", nm_at(EF_N, ef));   /* (T4 lace>drive, #108) */
        if (ef == EF_REVERB)
            s_cat2(e, ">", nm_at(RV_NAME, par[TP_SLOT[q][SL_X1]] % NRV));
        break;
    }
    case P_MASTER: case P_MFILT: case P_MASTER3: case P_GLFO: case P_SETUP: case P_VOICES: case P_STATUS:
        bpe_cat(t, S_ALL_TRACKS);
        break;
    case P_PLAYERS:                                  /* (a kit: the drum whose player it is) */
        if (is_drum(sel_trk())) {
            s_cat2(trk_eng(t, sel_trk()), ">", nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND));
            break;
        }
        /* fall through */
    default:
        track_crumb(t);
        break;
    }
}
static void steps_head(int trk, char *nm, char *t);
/* the pages SELECT turns now and the one shown, as the dots and the screen reader count them: the button's own (*n, *d as
 * they come), a held step's two, its tricks' one, its locks' (the module's: ui.c input), REC's settings one */
static void pages_now(int *n, int *d)
{
    if (ui.lockpg && PAGE_BTN[page_group(ui.lockpg - 1)].btn == B_FX)
        *n = 3, *d = ui.lockpg - 1 - P_CHARACTER;    /* (the track's own: two inserts, its sends) */
    else if (ui.lockpg && step_lfo_page(ui.lockpg - 1))
        *n = step_lfo_pages(), *d = ui.lockpg - 1 - P_LFO;
    else if (ui.lockpg)
        *n = group_n(page_group(ui.lockpg - 1)), *d = grp_index(ui.lockpg - 1);
    else if (step_held())
        *n = 2, *d = ui.held_pg;
    if (ui.trickpg || rec_settings())
        *n = ui.trickpg && !rec_settings() ? 2 : 1, *d = ui.trickpg == 2;   /* (tricks, their chances) */
    if ((ui.trickpg || pl_lock_page()) && !is_drum(sel_trk()) && !rec_settings()) {   /* a held step's ARP: its tricks,
                                                  * their chances, then its Players pages with knobs for its player
                                                  * (ui.c's ring) */
        *n = 2, *d = ui.trickpg == 2;
        for (int pg = P_PLAYERS; pg <= P_PLAYERS3; pg++)
            if (tp_page_param(pg, 0, sel_trk()) >= 0) {
                if (ui.lockpg == pg + 1)
                    *d = *n;
                ++*n;
            }
    }
}
/* step record on a play page: the cursor's bar as 16 cells in the tag's place (over the picture it covered the
 * conductor's tracks and more, and stayed there after REC), so the keys' writes are not blind. 1: it is shown */
static int rec_strip(void)
{
    const int trk = sel_trk(), b = ui.cursor / 16;
    const tpat_t *tp;
    uint32_t h;
    if (!ui.rec_armed || playing() || !is_seqt(trk) || ui.page < P_ENGINE || ui.page > P_PLAYERS3)
        return 0;
    tp = tpat(trk);
    h = hash_tag2(0x55u, (uint32_t)ui.cursor | (uint32_t)trk << 8 | (uint32_t)LARGE << 16);
    h = hash_u(h, (uint32_t)tp_len(tp));
    for (int i = 0; i < 16; i++)
        h = hash_u(h, !step_empty(pst(tp, b * 16 + i)));
    if (h == ui.sig[3])
        return 1;
    ui.sig[3] = h;
    cv_begin(240, (uint32_t)TAG_H, K_BG);
    for (int i = 0; i < 16; i++) {
        const int st = b * 16 + i;
        const int32_t x = 1 + i * 15, y = (TAG_H - 10) / 2;
        const uint32_t ck = st >= tp_len(tp) ? CK_BG : !step_empty(pst(tp, st)) ? CK_TINT : CK_PANEL;   /* (as Steps) */
        ui_r(x, y, 13, HRC(10, 2, ck));
        if (st == ui.cursor)
            ui_fr(x - 1, y - 1, 15, HFR(12, 3, CK_REC, ck));
    }
    cv_blit(0, (uint32_t)TAG_Y);
    return 1;
}
static __attribute__((noinline)) void draw_tag(void)
{
    char t[80], *v = t;
    int g = page_group(ui.page), n = group_n(g), d = grp_index(ui.page);
    int32_t r = 239, x, w;
    uint32_t h;
    if (rec_strip())
        return;
    pages_now(&n, &d);
    int big = LARGE, st = big && steps_page(ui.page) && ui.page != P_GRID && is_seqt(sel_trk()) && sel_trk() != AUX_WEAVE;
    const int tall_tag = big && TAG_H >= 15;
    char nm[NAME_LEN + 2], hd[48];
    int nb = 0, pb = -1;
    page_tag(t);
    h = hash_s(hash_tag(ui.page | (uint32_t)n << 8 | (uint32_t)big << 7 | (uint32_t)(d + 1) << 16), t);
    if (big && ui.page == P_ARRANGE) {               /* (the scenes there: which, cued, their use) */
        h = hash_u(h, (uint32_t)cur_scene() | (uint32_t)seq.cue << 8 | (uint32_t)(seq_cue_left(&seq) + 1) << 16 |
                          (uint32_t)(ui.scene_pg & 1) << 30);
        h = hash_u(h, seq.cue_end);
        for (int i = 0; i < NSCENE; i++)
            h = hash_u(h, pats.scene[i].used);
    }
    if (st) {                                        /* large type, Steps: the sound and the bars here */
        const tpat_t *tp = tpat(sel_trk());
        steps_head(sel_trk(), nm, hd);
        nb = (tp_len(tp) + 15) / 16;
        pb = playing() ? eng_step[sel_trk()] / 16 : -1;
        h = hash_u(h, (uint32_t)bar_loop(sel_trk()));
        h = hash_s(hash_s(hash_u(h, (uint32_t)nb | (uint32_t)(pb + 1) << 8 | (uint32_t)ui.bar << 16), nm), hd);
    }
    if (h == ui.sig[3])
        return;
    ui.sig[3] = h;
    cv_begin(240, TAG_H, K_BG);
    if (n > 1) {
        r -= n * 9 - 3;
        for (int i = 0; i < n; i++)
            ui_r(r + i * 9, tall_tag ? 9 : 3, 6, HRC(6, 3, i == d ? CK_TEXT : CK_LINE));
        r -= 8;
    }
    if (big && ui.page == P_ARRANGE) {
        int sc = cur_scene(), cue = seq.cue, left = seq_cue_left(&seq);
        char q[24], *e;
        for (int i = NSCENE - 1; i >= 0; i--) {      /* the 32 scenes, two rows of 16 (used: dim; this: bright) */
            int32_t dx = r - 96 + (i % 16) * 6, dy = 4 + (i / 16) * 8;
            ui_r(dx, dy, 5, HRC(5, 1, pats.scene[i].used ? (i == sc ? CK_NOW : CK_DIM) : CK_LINE));
            if (i == cue && cue != sc)
                ui_fr(dx, dy, 5, HFR(5, 1, CK_TEXT, CK_BG));
        }
        ui_r(r - 100, 4 + (ui.scene_pg & 1) * 8, 2, HRC(5, 0, CK_TEXT));   /* (the white keys' 16, OCT: marked at the left) */
        e = s_num(q, T(scene_), (uint32_t)sc + 1u);
        if (cue != 0xFF && cue != sc) {              /* a scene cued: to which, when (beats left; the pattern's end) */
            e = s_num(e, " > ", (uint32_t)cue + 1u);
            if (left >= 0)
                s_num_s(s_cat(e, T(_in_)), (uint32_t)(left + 4) / 4, "");
            else if (seq.cue_end)
                bpe_cat(e, S_AT_END);
        }
        {   /* (no room for all of it, on another track's narrower tag or in a wider face: without "scene ") */
            const char *qs = ui_tw(FT_S, q) > r - 104 ? q + 6 : q;
            ui_tf(1, 0, qs, FWCAP(FT_S, r - 104, cue != 0xFF && cue != sc ? CK_TEXT : CK_DIM, TAG_H));
        }
        cv_blit(0, TAG_Y);
        return;
    }
    if (st) {
        const int g = ui.bar / NBAR * NBAR;          /* (the four bars of the group shown: 1-4, 5-8 ..) */
        for (int b = g + NBAR - 1; b >= g; b--) {    /* the bars, right to left before the dots */
            uint16_t c = b < nb ? K_DIM : K_LINE, f = b == pb ? K_NOW : c;
            char q[4];
            r -= 20;
            cv_box(r, 2, WHR(18, 20, 4), f);
            if (b == ui.bar)
                cv_frame(r, 2, 18, 20, 4, K_SEL, f);
            if (b == bar_loop(sel_trk()))
                cv_box(r + 2, 23, WHR(14, 2, 0), trk_ink(sel_trk()));
            num_s((uint32_t)b + 1u, q);
            ui_t(r + 9, 2, q, FCAP(FT_XS, AL_C, b == ui.bar || b == pb ? CK_BG : CK_TEXT, 20));
        }
        x = 2;                                       /* (2: a j's tail starts before its place) */
        const int32_t hw = hd[0] ? text_w(&FONT_S, hd) + 8 : 0;   /* (the note whole, the name in what is left: SEQ's
                                                      * third page's dot cut C4 to C) */
        if (nm[0])
            x = ui_tf(x, 0, nm, FWCAP(FT_S, clampi(r - 6 - x - hw, 24, 80), CK_TEXT, TAG_H)) + 8;
        if (hd[0])
            ui_tf(x, 0, hd, FWCAP(FT_S, r - 6 - x, CK_DIM, TAG_H));
        cv_blit(0, TAG_Y);
        return;
    }
    while ((w = segs_w(&FONT_XS, v)) > r && *v) {
        char *c = v;
        while (*c && *c != '>')
            c++;
        if (*c)
            v = c + 1;
        else
            v[s_len(v) - 1] = 0;
    }
    x = r - w;
    segs(x, tall_tag ? 1 : -2, &FONT_XS, v, K_TEXT);
    if (x >= 32)
        ui_hline(0, tall_tag ? 12 : 6, x - 8);
    cv_blit(0, TAG_Y);
}

/* the footer: what the keys do here; a list, a question, a card: what does what */
/* a slot page's hint: what SEL has past the catalog, its effect's extras (a send's: its filter) */
static int page_proj(void)                          /* a page of the whole project, not of a track (page_ink) */
{
    return ui.page == P_SONG || ui.page == P_THROWS || (page_group(ui.page) == G_GLO && ui.page != P_MIX);
}
static int fx_trk(int t) { return t == AUX_FX1 || t == AUX_FX2; }
static void slot_hint(char *t, int pg)
{
    uint8_t mp[NTP];
    int st, q, n = 0;
    const uint8_t *par = slot_vals(pg, mp, &st, &q);
    const int ef = par[TP_SLOT[q][SL_EF]] % NEF;
    char *e = bpe_cat(t, S_PRESET_EFFECT);
    for (int x = 3; x < 7; x++) {
        const char *w = efx_knob_word(ef, par[TP_SLOT[q][SL_X1]], x);
        if (w && !(n == 2 && page_proj()))           /* (two there: room for the track the keys play) */
            e = s_cat2(e, n++ ? ", " : "|SEL ", w);
    }
    if (!n && st >= 0 && is_fx(st))
        e = bpe_cat(e, S_SEL_FILTER);
    if (n < 3)                                       /* (the delay's four: no room) */
        bpe_cat(e, S_KEYS_PLAY_2);
}
/* "KEYS play" with no track named on the page: the one they play after it, "KEYS play T3" (bot_part draws it as the
 * header's pill, #114) */
static int keys_play(const char *s, uint32_t n) { return n >= 9 && !memcmp(s, "KEYS play", 9); }
static void foot_trk(char *t)
{
    const uint32_t n = s_len(t);
    const int trk = sel_trk();                       /* (COND, THROW and WEAVE: their own keys; an FX track's play the last) */
    if (page_proj() && !lst.open && n >= 9 && keys_play(t + n - 9, 9))
        s_cat2(t + n, " ", nm_at(TRACK_NAME, fx_trk(trk) ? inst_trk() : trk));
}
static int list_proj(void)                           /* the saved project the list is on (PROJECTS), from 0; -1 none */
{
    const int s = lst.open && lst.n && lst.row[lst.sel].kind == LK_ACTION ? lst.row[lst.sel].id - A_PROJ1 : -1;
    return s >= 0 && s < NPROJ && !project_away(s) && project_exists(s) ? s : -1;
}
static uint16_t page_footer_str(int trk)
{
    if (list_proj() >= 0)                            /* (PROJECTS, a saved one) */
        return (uint16_t)S_SEL_LOAD_REC_DELETE_HOME_BACK;
    if (rec_settings())                              /* REC held: its knobs, and step record */
        return (uint16_t)(playing() ? S_KNOBS_SET_UP_RECORDING_KEYS_RECORD_PLAY
                                    : S_KNOBS_SET_UP_RECORDING_PLAY_RECORD);
    if ((ui.btn >> B_REC & 1u) && !home_held())      /* (playing, a sound page: the knobs record) */
        return (uint16_t)S_KNOBS_RECORD_MOTION_KEYS_NOTES_PLAY_KEEP;
    if (ui.card)
        return (uint16_t)S_LET_GO_TO_CLOSE_THE_HELP;
#if LOOM_CARD
    if (cfb.on)                                      /* the card's files: open a folder, take a file */
        return (uint16_t)(cfb.sel < cfb.n && (cfb.fold[cfb.sel] || (cfb.up && cfb.sel == 0)) ? S_SEL_OPEN_HOME_UP
                          : cfb.dir[0] ? S_SEL_TAKE_HOME_UP : S_SEL_TAKE_HOME_BACK);
#endif
    if (lst.open && lst.n) {
        int k = lst.row[lst.sel].kind;
#if LOOM_CARD
        if (k == LK_KNOB && list_row_sample(lst.sel))   /* (a sample knob's row: SEL browses the card) */
            return (uint16_t)S_ALGO_CHANGE_SEL_BROWSE;
#endif
        if (k == LK_KNOB && lst.row[lst.sel].id == (P_LFO << 2 | 3) && lfo_aims(proj.trk[sel_trk()].par))
            return (uint16_t)S_ALGO_CHANGE_SEL_TARGETS;    /* (the LFO's target: SEL lists them) */
        if (lst.bt && k == LK_ACTION && lst.row[lst.sel].id == A_BT_DEV)
            return (uint16_t)S_SEL_CONNECT_HOME_BACK;
        if (k == LK_NOTE || lst.row[lst.sel].off)
            return (uint16_t)S_HOME_BACK;
        if (row_opens(lst.sel))
            return (uint16_t)S_SEL_OPEN_HOME_BACK;
        if (lst.row[lst.sel].id == A_MOD_LANE)       /* (a MOD lane's row: SEL picks it) */
            return (uint16_t)S_SEL_CHOOSE_LANE_HOME_BACK;
        return (uint16_t)(k == LK_ACTION ? S_SEL_CONFIRM_HOME_BACK
                          : lst.row[lst.sel].two ? S_SEL_SWITCH_HOME_BACK
                          : k == LK_PICK && !pick_sets(lst.row[lst.sel].id) ? S_ALGO_SET_SEL_CONFIRM_HOME_BACK
                          : S_ALGO_CHANGE_HOME_BACK);
    }
    if (ui.undo_tip && (int32_t)(ui.undo_tip - plat_ms()) > 0 && !ui.btn && !ui.held && !lst.open)
        return (uint16_t)S_HOME_REC_UNDO;
    if (ui.freeplay && step_note_page(ui.page) && !ui.btn)
        return (uint16_t)S_KEYS_PLAY_SEQ_EDIT_STEPS;
    if (!ui.any_btn && ui.page == P_STEPS && !ui.held && !ui.chordmode)
        return (uint16_t)S_WHITE_STEPS_PLAY_PLAY_HOLD_A_BUTTON_FOR;
    if (home_held())
        return (uint16_t)(pat_len_hint() ? S_REC_UNDO_PLAY_REDO_KNOB_2_FINE_LEN
                          : ui.page == P_ARRANGE ? S_REC_UNDO_PLAY_REDO_KNOB_1_FINE_TEMPO : S_REC_UNDO_PLAY_REDO_KNOBS_RESET);
    if ((ui.btn >> B_EDIT & 1u) && PAGE_BTN[page_group(ui.page)].btn == B_EDIT && !is_aux(trk))
        return (uint16_t)S_KEYS_PLAY;
    {
        static const struct { uint8_t pg; uint16_t sid; } PF_DIRECT[] = {
            {P_SONG, (uint16_t)S_WHITE_ADD_SCENE_PLAY_SONG_OCT_1_16_17_32},
            {P_THROWS, (uint16_t)S_KEYS_HOLD_TO_THROW_REC_HOLD_TO_RECORD},
            {P_WEAVE, (uint16_t)S_BLACK_CHOOSE_TRACK_TO_WEAVE_IN_WHITE_CHO},
            {P_MASTER3, (uint16_t)S_SEL_SET_PUMP_AND_LEVEL_KEYS_PLAY},
            {P_GLFO, (uint16_t)S_BLACK_CHOOSE_TRACKS_WHITE_KIT_SOUND_12_F},
            {P_NOFX, (uint16_t)S_KEYS_PLAY}, {P_MASTER, (uint16_t)S_KEYS_PLAY}, {P_MFILT, (uint16_t)S_KEYS_PLAY},
            {P_VOICES, (uint16_t)S_KEYS_PLAY}, {P_STATUS, (uint16_t)S_KEYS_PLAY}, {P_SENDS, (uint16_t)S_KEYS_PLAY},
            {P_ARRANGE, BPE_NULL}, {P_CHARACTER, BPE_NULL}, {P_INSERT, BPE_NULL},
            {P_FX1, BPE_NULL}, {P_FX2, BPE_NULL}, {P_MASTER2, BPE_NULL},
        };
        for (uint32_t i = 0; i < sizeof PF_DIRECT / sizeof PF_DIRECT[0]; i++)
            if (PF_DIRECT[i].pg == ui.page && !(ui.page == P_THROWS && trk == AUX_PUNCH && ui.rec_armed))   /* (step record: below) */
                return PF_DIRECT[i].sid;
    }
    switch (ui.page) {
    case P_EUC:
        if (!is_seqt(trk) || is_aux(trk))
            return (uint16_t)S_ALGO_CHOOSE_ANOTHER_TRACK;
        return (uint16_t)(is_drum(trk) ? S_KEYS_CHOOSE_SOUND : S_KEYS_SET_THE_NOTE);
    case P_STEPS: case P_BAR: case P_GRID:
        if (trk == AUX_WEAVE && steps_page(ui.page))
            return (uint16_t)(ui.wv_step < WV_NSTEP ? S_BLACK_1_10_CHOOSE_TRACKS_WHITE_SET_END : S_WHITE_TAP_TO_ADD_AGAIN_TO_CLEAR);
        if (!is_seqt(trk))
            return (uint16_t)S_ALGO_CHOOSE_ANOTHER_TRACK;
        if (ui.lockpg)
            return (uint16_t)S_KNOBS_LOCK_SELECT_PAGE_SEL_HOLD_AND_TURN;
        if (ui.trickpg == 2)
            return (uint16_t)S_KNOB_2_4_EACH_TRICK_S_CHANCE_SELECT_PAGE;
        if (ui.trickpg)
            return (uint16_t)(is_drum(sel_trk()) ? S_KNOB_1_3_TRICK_KNOB_2_4_VALUE_SELECT_CHANCE : S_KNOB_1_3_TRICK_KNOB_2_4_VALUE_SELECT_PLAYER);
        if (ui.chordmode && step_note_page(ui.page))
            return (uint16_t)(ui.chord_pool ? S_KEYS_CHOOSE_NOTES_SEQ_EXIT : S_KEYS_CHOOSE_CHORD_SEQ_EXIT);
        if (step_length_pending())
            return (uint16_t)S_LET_GO_TO_SET_LENGTH_KNOBS_BOTH_STEPS;
        if (ui.held && is_drum(trk))
            return (uint16_t)S_OCT_MOVE_BLACK_ADD_SOUND_ARP_TRICKS_EDIT;
        if (ui.held & (ui.held - 1u))
            return (uint16_t)S_WHITE_ADD_STEPS_ARP_TRICKS_EDIT_ENV_FX_L;
        if (ui.held)
            return (uint16_t)(is_aux(trk) ? S_OCT_MOVE_WHITE_LENGTH_ARP_TRICKS_SEQ : S_OCT_MOVE_WHITE_LENGTH_ARP_TRICKS_EDIT_EN);
        if (ui.rec_armed)
            return (uint16_t)S_KEYS_WRITE_OCT_MOVE_REC_OCT_CLEAR_REC_DO;
        if (seq.rec || seq.rec_wait)
            return (uint16_t)S_KEYS_RECORD_REC_STOP;
        if (ui.btn >> B_SEQ & 1u)
            return (uint16_t)(is_drum(trk) ? S_KEYS_CHOOSE_SOUND : S_KEYS_CHOOSE_NOTES_OCT_SHIFT_OCTAVE);
        if (ui.page == P_GRID && !is_drum(trk))
            return (uint16_t)(tp_len(tpat(trk)) > 16 ? S_GRID_SEQ_BARS_NOTES : S_GRID_SEQ_NOTES);
        if (steps_page(ui.page) && tp_len(tpat(trk)) > 16)
            return (uint16_t)(is_drum(trk) ? S_WHITE_STEPS_BLACK_SOUND_OCT_BARS_SEQ_HOL
                                           : S_WHITE_STEPS_OCT_BARS_SEQ_HOLD_TO_CHOOSE);
        return (uint16_t)(is_drum(trk) ? S_WHITE_STEPS_BLACK_SOUND_SEQ_HOLD_TO_CHOO
                                       : S_WHITE_STEPS_SEQ_HOLD_TO_CHOOSE_NOTES);
    case P_MIX:
        for (int i = 0; i < NKEYS; i++)             /* a kit's black key held: its keys' audio on the white keys */
            if (ui.kmode[i] == KM_SOLO && (ui.keys >> i & 1u) && (ui.knote[i] & 0x7F) < NTRK &&
                is_drum(ui.knote[i] & 0x7F))
                return (uint16_t)S_WHITE_MUTE_A_SOUND_LET_GO_WHEN_DONE;
        return (uint16_t)S_BLACK_MUTE_SEL_BLACK_WET_ONLY_HOLD_TO_SO;
    case P_MOD:
        return (uint16_t)(ui.mod_learn ? S_TURN_ANY_KNOB_TO_LEARN_IT_SEL_LANES
                          : mod_none() ? S_KNOB_1_CHOOSE_A_MOD_PATTERN
                          : mod_lane_now() < 0 ? S_SEL_ADD_A_LANE_SEL_THEN_TURN_A_KNOB_TO_L
                          : ui.held ? S_KNOB_4_SET_STEP_VALUE_SEL_CLEAR_IT
                          : S_WHITE_ADD_A_VALUE_HOLD_TO_SET_IT_PRESET);
    default:
        if (ui.rec_armed)
            return (uint16_t)S_KEYS_WRITE_OCT_MOVE_REC_OCT_CLEAR_REC_DO;
        if (sl_page())
            return (uint16_t)S_HOLD_A_KEY_OCT_SPLITS_OCT_MERGES;
        if (trk == AUX_BRAIN)
            return (uint16_t)(ui.page == P_PLAY ? S_BLACK_ROUTE_TRACK : ui.page == P_SUB ? S_BLACK_CHOOSE_SOURCE : S_KEYS_CHORD);
        if (trk == AUX_WEAVE)
            return (uint16_t)S_WHITE_1_10_WEAVE_A_TRACK_REC_RECORD;
        if (is_aux(trk))
            return BPE_NULL;
        if (ui.page >= P_PLAYERS && ui.page <= P_PLAYERS3) {
            const int pt = pl_type(trk);
            if (pt == PL_STRUM) return (uint16_t)S_KEY_STRUM_THE_CHORD_KEYS_TOGETHER_SET_CH;
            if (pt == PL_ARP)   return (uint16_t)S_KEYS_HOLD_NOTES_TO_ARPEGGIATE;
            if (pt == PL_RAND)  return (uint16_t)S_HOLD_A_STEP_SEQ_FOR_THE_POOL_WHITE_STEPS;
        }
        if (is_drum(trk) && ui.page == P_FILTER)
            return (uint16_t)S_PRESET_TYPE_BLACK_CHOOSE_SOUND;
        if (is_drum(trk) && ui.page == P_KITF)
            return (uint16_t)S_PRESET_TURN_ON_OR_OFF_KEYS_PLAY;
        if (is_drum(trk) && (ui.page <= P_LFO2 || ui.page == P_PLAYERS))
            return (uint16_t)(!kit_edit_steps() ? S_BLACK_CHOOSE_SOUND_KEYS_PLAY
                              : ui.held ? S_KNOBS_SET_LOCKS_SEL_HOLD_AND_TURN_TO_CLE : S_BLACK_CHOOSE_SOUND_WHITE_SET_ITS_STEPS);
        if (ui.page == P_ENGINE)
            return (uint16_t)S_PRESET_NEXT_SOUND_EDIT_ALGO_ENGINE;
        if (ui.page == P_FILTER && !is_acid(trk))
            return (uint16_t)S_PRESET_FILTER_TYPE_KEYS_PLAY;
        return (uint16_t)S_KEYS_PLAY_REC_HOLD_TO_RECORD;
    }
}
static void page_footer(char *t)
{
    int trk = sel_trk();
    uint16_t sid;
    *t = 0;
    if (ui.ask) {
        if (plat_ms() < ui.msg_until) {
            s_cat2(s_cat(t, ui.msg[0]), " ", ui.msg[1]);
            upcase(t);
        } else
            bpe_cat(t, S_SEL_YES_HOME_NO);
        return;
    }
    sid = page_footer_str(trk);
    if (sid != BPE_NULL) {
        bpe_cat(t, (int16_t)sid);
        foot_trk(t);
        return;
    }
    if (ui.page == P_ARRANGE) {
        for (int i = 0; i < NKEYS; i++)             /* a kit's black key held: its sounds' mutes on the white keys */
            if (ui.kmode[i] == KM_MUTE && (ui.keys >> i & 1u) && is_drum(ui.knote[i] & 0x7F)) {
                bpe_cat(t, ui.knote[i] & 0x80 ? S_WHITE_MUTE_A_SOUND_LET_GO_WHEN_DONE : S_WHITE_MUTE_A_SOUND_LET_GO_TO_MUTE_THE_KI);
                return;
            }
        s_cat(bpe_cat(t, proj.rsv[2] & SCENES_AT_END ? S_WHITE_CUE_SCENE_AT_T1_END_BLACK_MUTE_ALG : S_WHITE_CUE_SCENE_TAP_TWICE_TO_JUMP_BLACK),
              ui.scene_pg ? "1-16" : "17-32");
    } else if (ui.page == P_CHARACTER || ui.page == P_INSERT || ui.page == P_FX1 || ui.page == P_FX2 || ui.page == P_MASTER2) {
        slot_hint(t, ui.page);
        foot_trk(t);
    } else if (is_aux(trk)) {
        s_cat(bpe_cat(t, S_KEYS_PLAY_3), nm_at(TRACK_NAME, ui.last_inst % NTRK));
    }
}
static void enc_line(char *t)
{
    int g = page_group(ui.page), n = group_n(g), p = ui.page, trk = sel_trk();
    char *e = t;
    *t = 0;
    if (ui.ask || (lst.open && lst.n) || ui.card || ui.trickpg)   /* (a step's tricks: their knobs alone, page_footer) */
        return;
    if (home_held()) {
        bpe_cat(t, pat_len_hint() ? S_SELECT_TEMPO_PRESET_SCENE_KNOB_2_FINE_LEN
                   : ui.page == P_ARRANGE ? S_SELECT_TEMPO_PRESET_SCENE_KNOB_1_FINE_TE : S_SELECT_TEMPO_PRESET_SCENE_KNOBS_RESET);
        return;
    }
    if ((ui.btn >> B_EDIT & 1u) && PAGE_BTN[g].btn == B_EDIT && !is_aux(trk)) {   /* EDIT held: ALGORITHM turns the
                                                      * engine (ui.c; a tester didn't find it, 2026-12-04) */
        bpe_cat(t, n > 1 ? S_SELECT_PAGE_ALGO_CHANGE_ENGINE : S_ALGO_CHANGE_ENGINE);
        return;
    }
    if (p == P_ARRANGE)                              /* (ALGORITHM track: with its own hints, page_footer) */
        return;
    if (n > 1 && !rec_settings())     /* SELECT names what it turns to where that is the point of the page */
        e = bpe_cat(t, p == P_CHARACTER ? S_SELECT_INSERT_2 : p == P_INSERT ? S_SELECT_SENDS : p == P_SENDS || p == P_NOFX ? S_SELECT_THROWS : p == P_ENV ? S_SELECT_FILTER : p == P_LFO ? S_SELECT_MORE_KNOBS : S_SELECT_PAGE);
    if (p != P_SONG && (p != P_THROWS || trk == AUX_PUNCH) && (p < P_MASTER || p == P_NOFX) && !sl_page())   /* (Slices: no room; Arrange: its chip) */
        e = bpe_cat(e, *t ? S_ALGO_TRACK : S_ALGO_TRACK_2);
    if (p == P_THROWS && !rec_settings())
        e = s_cat(e, *t ? "|TOP KEY both" : T(TOP_KEY_both));
    if (p == P_MOD)
        e = bpe_cat(e, *t ? S_ALGO_LANE_TRACK : S_ALGO_NEXT_LANE_OR_TRACK);
    {
        const char *a = p == P_ARRANGE ? T(scene) : p == P_SONG ? T(slot)
                        : steps_page(p) && is_drum(trk) ? T(sound)
                        : steps_page(p) && is_seqt(trk) ? T(pattern)
                        : (p == P_ENGINE || p == P_PLAY || p == P_ENV || p == P_ENV2) && is_drum(trk) ? T(key)
                        : p == P_ENGINE && is_fx(trk) ? T(effect)
                        : sl_page() ? T(slice) : p == P_MIX ? T(track) : 0;   /* (Engine, Filter, the FX pages: the footer says it) */
        if (a)
            s_cat(bpe_cat(e, *t ? S_PRESET : S_PRESET_2), a);
    }
}
#define BOT_LH 16
#define BOT_PH 15
#define BOT_PAD 3
#define BOT_PAD_E 5
#define BOT_JOB 3
#define BOT_GAP 10
#define BOT_W 240
#define BOT_PARTS 8
static const char CTL_WORDS[] = "SELECT ALGORITHM PRESETS SEL HOME REC PLAY OCT KEYS WHITE BLACK SAVE EDIT SEQ ENV FX LFO ARP GLO KNOBS ";
static int ctl_is(const char *s, uint32_t n)
{
    for (const char *w = CTL_WORDS; *w; w += s_find_sp(w) + 1u) {
        uint32_t j = 0;
        while (j < n && w[j] == s[j])
            j++;
        if (j == n && w[j] == ' ')
            return 1;
    }
    return 0;
}
static uint32_t ctl_len(const char *s)
{
    uint32_t n = 0, a = 0;
    if (s[0] == 'O' && s[1] == 'C' && s[2] == 'T' && (s[3] == '+' || s[3] == '-') && (s[4] == ' ' || !s[4]))
        return 4;                                    /* "OCT+ rest": one control, its sign part of the name */
    if (s[0] == 'T' && s[1] == 'O' && s[2] == 'P' && s[3] == ' ' && s[4] == 'K')
        return 7;                                    /* "TOP KEY both" (Throws) */
    for (;; n++)
        if (s[n] == '+' || s[n] == ' ' || !s[n]) {
            if (n == a || !ctl_is(s + a, n - a))
                return 0;
            if (s[n] != '+')
                return n;
            a = n + 1;
        }
}
static int s_has_q(const char *s)                   /* a label with a Q: its tail needs the pixel below */
{
    for (; *s; s++)
        if (*s == 'Q')
            return 1;
    return 0;
}
static uint8_t bot_short;                            /* the hints don't fit with the keys' names as printed: ALGORITHM is
                                                      * drawn ALGO (1), PRESETS PRESET (2), both (3) */
static int32_t bot_part(int32_t x, int32_t y, const char *s, uint32_t n, const felucca_font_t *job, int draw)
{
    char b[48];
    uint32_t c = ctl_len(s), a = 0, i;
    int32_t x0 = x;
    if (c > n)
        c = 0;
    for (i = 0; c && i <= c; i++)
        if (i == c || (s[i] == '+' && !(i == 3 && s[0] == 'O'))) {     /* ("OCT+": its sign is part of the name) */
            uint32_t k;
            int32_t w;
            for (k = 0; k < i - a && k < sizeof b - 1u; k++)
                b[k] = s[a + k];
            b[k] = 0;
            const int alg = s_eq(b, T(ALGORITHM)), prs = s_eq(b, T(PRESETS));
            int enc = s_eq(b, T(SELECT)) || alg || prs || s_eq(b, T(KNOBS));
            if (alg && (bot_short & 1))
                b[4] = 0;
            if (prs && (bot_short & 2))
                b[6] = 0;
            int32_t pad = enc ? BOT_PAD_E : BOT_PAD;
            w = ui_tw(FT_XS, b) + 2 * pad;
            if (draw) {
                ui_r(x, y, w, HRC(BOT_PH, enc ? 7 : 2, CK_TEXT));
                ui_r(x + 1, y + 1, w - 2, HRC(BOT_PH - 2, enc ? 6 : 1, CK_BG));
                ui_t(x + pad, cap_y(y, BOT_PH, &FONT_XS) - (s_has_q(b) ? 1 : 0), b, FSPEC(FT_XS, AL_L, CK_TEXT));   /* (Q's tail) */
            }
            x += w;
            if (i < c) {
                if (draw)
                    ui_t(x + 2, y, "+", FCAP(FT_XS, AL_L, CK_TEXT, BOT_PH));
                x += ui_tw(FT_XS, "+") + 4;
            }
            a = i + 1;
        }
    if (c) {
        c++;
        if (c >= n)
            return x - x0;
        x += BOT_JOB;
    }
    const char *pill = c && n >= 12 && keys_play(s, n) && s[9] == ' ' ? s + 10 : 0;   /* "KEYS play T3": the track in its pill */
    const uint32_t pn = pill ? n - 10 : 0;
    if (pill)
        n = 10;
    for (i = 0; c + i < n && i < sizeof b - 1u; i++)
        b[i] = s[c + i];
    b[i] = 0;
    if (draw)
        cv_text(x, cap_y(y, BOT_PH, job), job, b, c ? K_TEXT : K_DIM);
    x += text_w(job, b);
    if (pill) {
        char tn[8];
        for (i = 0; i < pn && i < sizeof tn - 1u; i++)
            tn[i] = pill[i];
        tn[i] = 0;
        const int32_t w = ui_tw(FT_XS, tn) + 8;
        if (draw) {
            cv_round(x, y, w, BOT_PH, BOT_PH / 2, trk_ink(pn == 2 ? tn[1] - '1' : NTRK));   /* (T1-T8, else COND, THROW, WEAVE) */
            ui_t(x + 4, cap_y(y, BOT_PH, &FONT_XS), tn, FSPEC(FT_XS, AL_L, CK_BG));
        }
        x += w;
    }
    return x - x0;
}
static int ne0(const char *e)
{
    int n = *e != 0;
    for (; *e; e++)
        n += *e == '|';
    return n;
}
typedef struct { const char *s[BOT_PARTS]; uint32_t n[BOT_PARTS]; int32_t w[BOT_PARTS]; int cnt; } bot_t;
static void bot_split(bot_t *p, const char *t, const felucca_font_t *job)
{
    while (*t && p->cnt < BOT_PARTS) {
        uint32_t n = 0;
        while (t[n] && t[n] != '|')
            n++;
        p->s[p->cnt] = t;
        p->n[p->cnt] = n;
        p->w[p->cnt] = bot_part(0, 0, t, n, job, 0);
        p->cnt++;
        t += n;
        if (*t)
            t++;
    }
}
static int32_t bot_w(const bot_t *p, int a, int b)
{
    int32_t w = 0;
    for (int i = a; i < b; i++)
        w += p->w[i] + (i > a ? BOT_GAP : 0);
    return w;
}
static void bot_line(const bot_t *p, int a, int b, int32_t y, const felucca_font_t *job)
{
    int32_t tw = 0, gap = 0, x = 0;
    for (int i = a; i < b; i++)
        tw += p->w[i];
    if (b - a > 1) {
        gap = (BOT_W - tw) / (b - a - 1);
        gap = gap > 28 ? 28 : gap;
    }
    for (int i = a; i < b; i++)
        x += bot_part(x, y, p->s[i], p->n[i], job, 1) + gap;
}
static __attribute__((noinline)) void draw_footer_as(void);
static void draw_footer(void)                        /* the hints keep today's faces in large type: they are hints */
{
    int was = lt_on;
    loom_type(0);
    draw_footer_as();
    loom_type(was);
}
static __attribute__((noinline)) void draw_footer_as(void)
{
    char t[80], e[64];
    int list = lst.open && !ui.card, ne = 0, split = -1, k;
    const felucca_font_t *job = &FONT_S;
    bot_t p;
    uint32_t h = hash_tag((uint32_t)list);
    page_footer(t);
    enc_line(e);
    if (list)
        *e = 0;
    h = hash_s(h, t);
    h = hash_s(h ^ 0x80u, e);
    if (h == ui.sig[4])
        return;
    ui.sig[4] = h;
    if (ENC_Y == FOOT_Y && (!list || band->compact)) {     /* one row for page hints, with encoder and help hints in the cards */
        char *c, *o;
        for (c = o = t; *c; ) {                      /* (the footer's parts without "hold a button for help") */
            char *e2 = c;
            while (*e2 && *e2 != '|')
                e2++;
            if (!(e2 - c == 22 && c[0] == 'h' && c[5] == 'a' && c[7] == 'b')) {
                if (o != t)
                    *o++ = '|';
                while (c < e2)
                    *o++ = *c++;
            }
            c = *e2 ? e2 + 1 : e2;
        }
        *o = 0;
        for (int f = 0; f < 8; f++) {
            job = f > 3 || band->compact ? &FONT_XS : &FONT_S;
            bot_short = (uint8_t)(f & 3);
            memset(&p, 0, sizeof p);
            bot_split(&p, t, job);
            if (bot_w(&p, 0, p.cnt) <= BOT_W)
                break;
        }
        while (p.cnt > 1 && bot_w(&p, 0, p.cnt) > BOT_W)
            p.cnt--;                                 /* (the rest: hold a button) */
        cv_begin(240, FOOT_Y + BOT_LH > 240 ? 240 - FOOT_Y : BOT_LH, K_BG);
        bot_line(&p, 0, p.cnt, 0, job);
        cv_blit(0, FOOT_Y);
        return;
    }
    for (int f = 0; f < 2 && split < 0; f++)
        for (int i = 0; i < 4 * (ne0(e) + 1) && split < 0; i++) {
            const int drop = i / 4;                  /* (the keys' short names before a hint less) */
            bot_short = (uint8_t)(i & 3);
            job = f ? &FONT_XS : &FONT_S;
            memset(&p, 0, sizeof p);
            bot_split(&p, e, job);
            p.cnt -= drop;
            ne = p.cnt;
            bot_split(&p, t, job);
            if (bot_w(&p, 0, p.cnt) <= BOT_W)
                split = 0;
            else if (!list)
                for (int d = 0; d < p.cnt && split < 0; d++)
                    for (int sg = -1; sg <= 1 && split < 0; sg += 2) {
                        k = ne + sg * d;
                        if (k > 0 && k < p.cnt && bot_w(&p, 0, k) <= BOT_W && bot_w(&p, k, p.cnt) <= BOT_W)
                            split = k;
                    }
        }
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (split < 0 || job != &FONT_S) {
        printf("  FAIL bottom lines too wide: %s / %s\n", e, t);
        msg_too_wide++;
    }
#endif
    if (split < 0)
        split = p.cnt > 1 ? ne > 0 && ne < p.cnt ? ne : 1 : 0;
    if (list) {
        cv_begin(240, FOOT_Y + BOT_LH > 240 ? 240 - FOOT_Y : BOT_LH, K_BG);
        bot_line(&p, 0, p.cnt, 0, job);
        cv_blit(0, FOOT_Y);
        return;
    }
    cv_begin(240, 2 * BOT_LH, K_BG);
    if (!split)
        bot_line(&p, 0, p.cnt, BOT_LH / 2, job);
    else {
        bot_line(&p, 0, split, 0, job);
        bot_line(&p, split, p.cnt, BOT_LH, job);
    }
    cv_blit(0, ENC_Y);
}

/* the help cards: a button held alone for a second says what it does on this page */
#define PG(p) (1ull << (p))                          /* (more than 32 pages: 64 bits) */
#define PG_ANY (~0ull)
#define PG_SLICES PG(63)                             /* (P_SUB as the Slices page) */
#define PG_STEPS (PG(P_STEPS) | PG(P_BAR) | PG(P_GRID))
#define PG_SOUND (PG(P_ENGINE) | PG(P_PLAY) | PG(P_PLAY2) | PG(P_SUB) | PG(P_OSC2) | PG(P_KMOD) | PG(P_ENV) | PG(P_ENV2) | PG(P_KITF) | PG(P_FILTER) | \
                  PG(P_MENV1) | PG(P_MENV2) | PG_SLICES | \
                  PG(P_CHARACTER) | PG(P_INSERT) | PG(P_LFO) | PG(P_LFO2))
#define LOOM_CARDS_TABLE
#include "cards.h"
#undef LOOM_CARDS_TABLE
#define NCARDS (sizeof CARD / sizeof CARD[0])
/* Unpack help card i's title, l1, and optional l2 (NULL when empty) into caller-owned buf[CARD_BUF_MAX]. */
static void card_unpack(int i, char *buf, const char **title, const char **l1, const char **l2)
{
    uint32_t at = CARD[i].off;
    char *p = buf;
    *title = p;
    p = bpe_next(p, CARD_BUF_MAX, &at) + 1;
    *l1 = p;
    p = bpe_next(p, (uint32_t)(buf + CARD_BUF_MAX - p), &at) + 1;
    *l2 = p;
    bpe_next(p, (uint32_t)(buf + CARD_BUF_MAX - p), &at);
    if (!(*l2)[0])
        *l2 = 0;
}
static int card_find(int btn)
{
    const int pg = sl_page() ? 63 : ui.page;
    for (uint32_t i = 0; i < NCARDS; i++)
        if (CARD[i].btn == btn && (CARD_MASK[CARD[i].mask] >> pg & 1u))
            return (int)i;
    return -1;
}
/* a card's band: the main band (large type: down to the hints, over the tag and the knobs), its lines' pitch */
#define CARD_H (LARGE ? ENC_Y - MAIN_Y : MAIN_H)
#define CARD_LH (LARGE ? FONT_S.h + 1 : 17)
/* where card i's text ends (the box's top in *top): both lines wrapped at CARD_W */
#define CARD_W 216
static int32_t card_end_text(const char *l1, const char *l2, int32_t *top)
{
    int32_t n = wrap_do(0, 0, CARD_W, &FONT_S, l1, 0, 0) / CARD_LH +
                (l2 ? wrap_do(0, 0, CARD_W, &FONT_S, l2, 0, 0) / CARD_LH : 0);
    int32_t bh = 42 + (n - 1) * CARD_LH + (l2 ? 4 : 0), t = 4 + (CARD_H - 8 - bh) / 2;
    if (t < 10)
        t = 10;
    *top = t;
    return t + 30 + n * CARD_LH + (l2 ? 4 : 0);
}
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static void cards_audit(void)                  /* every card on every page it is shown: its text fits the box */
{
    char buf[CARD_BUF_MAX];
    const char *title, *l1, *l2;
    for (uint32_t i = 0; i < NCARDS; i++) {
        int32_t top;
        card_unpack((int)i, buf, &title, &l1, &l2);
        if (card_end_text(l1, l2, &top) - 1 > CARD_H - 4) {
            printf("  FAIL card too long: %s (%s)\n", title, l1);
            msg_too_wide++;
        }
    }
}
#endif
static void card_paint(int i);
static __attribute__((noinline)) void draw_card(void)
{
    int i = card_find(ui.card - 1);
    uint32_t h = hash_tag2(0xCAu, ui.card + ((uint32_t)ui.page << 8));
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    if (LARGE)
        ui.sig[2] = ui.sig[3] = 0;                   /* (the tag and the knobs under it: drawn again after it) */
    for (int32_t off = 0; off < CARD_H; off += CV_ROWS) {   /* (taller than the canvas: in strips) */
        strip_begin(CARD_H, off, K_BG);
        card_paint(i);
        cv_blit(0, (uint32_t)(MAIN_Y + off));
    }
}
static void card_paint(int i)
{
    int32_t x, y;
    char buf[CARD_BUF_MAX];
    const char *title = 0, *l1 = 0, *l2 = 0;
    int32_t top0;
    ui_r(0, 4, 240, HRC(CARD_H - 8, 8, CK_PANEL));
    {
        int32_t top = 4 + (CARD_H - 8 - 20) / 2;
        if (i >= 0) {
            card_unpack(i, buf, &title, &l1, &l2);
            card_end_text(l1, l2, &top);
        } else if (top < 10)
            top = 10;
        x = pill_o(10, top, 0, nm_at(BTN_LABEL, (ui.card - 1) % NB), K_TEXT, K_TEXT);
        top0 = top;
        y = top + 30;                            /* (large type's taller pill: 6 px under it, not 10) */
    }
    if (i >= 0) {
        ui_t(x + 10, top0, title, FCAP(FT_B, AL_L, CK_TEXT, PILL_O_H));
        ui_r(10, y - 6, 220, HRC(1, 0, CK_DIM));
        y = ui_wrap(12, y, l1, FWCAP(FT_S, CARD_W, CK_TEXT, 0));
        if (l2)
            y = ui_wrap(12, y + 4, l2, FWCAP(FT_S, CARD_W, CK_DIM, 0));
    }
}

/* ------------------------------------------------------------- lists --- */
static int row_opens(int i)                       /* a row SEL opens a list from: a submenu, Bluetooth's devices, on
                                                   * LOOM-8 SD a sample knob (the card's files: #174) */
{
    const int k = lst.row[i].kind, id = lst.row[i].id;
#if LOOM_CARD
    if (k == LK_KNOB)
        return list_row_sample(i);
#endif
    return k == LK_MENU || (k == LK_ACTION && (id == A_BT_ADEV || id == A_BT_DEVICE));
}
static const char *list_value(int i)
{
    return lst.row[i].kind == LK_ACTION && lst.row[i].id == A_REMOVE_NOTE ? "" : lst.row[i].val;
}

static __attribute__((noinline)) void list_add(const char *name, const char *val, int kind, int id)
{
    char b[TXT_MAX];
    if (lst.n >= LIST_ROWS)
        return;
    val = txt(val, b);
    lst.row[lst.n].name = name;
    lst.row[lst.n].val[0] = 0;
    if (val)
        for (int i = 0; i < (int)sizeof lst.row[0].val - 1 && val[i]; i++)
            lst.row[lst.n].val[i] = val[i], lst.row[lst.n].val[i + 1] = 0;
    lst.row[lst.n].kind = (uint8_t)kind;
    lst.row[lst.n].id = (uint8_t)id;
    lst.row[lst.n].off = 0;
    lst.row[lst.n].two = 0;
    lst.n++;
}
#define list_add_b(at, val, kind, id) list_add(TXT(at), val, kind, id)
#define list_add_bb(at, vat, kind, id) list_add(TXT(at), TXT(vat), kind, id)
static void list_off(void) { if (lst.n) lst.row[lst.n - 1].off = 1; }   /* the row just added: there, not usable now */
static __attribute__((noinline)) void list_two(int on)   /* the row just added has two values: on or off, a switch
                                                          * (others, "standard" or "host": a setting's arrows) */
{
    const char *v = lst.n ? lst.row[lst.n - 1].val : "";
    if (v[0] == 'o' && (v[1] == 'f' || (v[1] == 'n' && (!v[2] || v[2] == ' '))))
        lst.row[lst.n - 1].two = on ? 2 : 1;
}
static void list_menu(const char *name, const char *val, int sm) { list_add(name, val, LK_MENU, sm); }
static __attribute__((noinline)) void list_act(int id, const char *val) { list_add_b(ACTION_NAME_OFF[id], val, LK_ACTION, id); }
#define list_act_b(id, vat) list_act(id, TXT(vat))
static __attribute__((noinline)) void list_act0(int id) { list_act(id, 0); }
static __attribute__((noinline)) void list_acts(const uint8_t *ids, int n)
{
    for (int i = 0; i < n; i++)
        list_act0(ids[i]);
}
static __attribute__((noinline)) void list_pick(int id, const char *val) { list_add_b(ACTION_NAME_OFF[id], val, LK_PICK, id); }
#define list_pick_b(id, vat) list_pick(id, TXT(vat))
static __attribute__((noinline)) void list_onoff(int id, int on) { list_pick(id, on ? T(on) : T(off)); list_two(on); }
/* Single source of truth for bit-flag toggle settings (drives both list_settings/list_home and ui.c list_change_do). */
typedef struct { uint8_t id, rsv, bit, inv; uint16_t off_s, on_s; } bit_set_t;
static const bit_set_t BIT_SET[] = {
    {A_CC_OUT,     2, CC_OUT_OFF,    1, S_OFF,           S_ON_2},
    {A_SCENES_OUT, 2, SCENES_OUT,    0, S_OFF,           S_ON_2},
    {A_CC_IN,      3, CC_IN_ENDLESS, 0, S_ABSOLUTE,      S_RELATIVE},
    {A_OTHER_CH,   3, OTHER_CH_OFF,  0, S_PLAY_SELECTED, S_IGNORE},
    {A_MOD_VIEW,   3, MOD_VIEW_OFF,  1, S_OFF,           S_ON_2},
    {A_AUTOSAVE,   2, AUTOSAVE_OFF,  1, S_OFF,           S_ON_2},
    {A_LOOP_FREE,  2, LOOP_FREE,     0, S_BACK_IN_TIME,  S_WHERE_IT_LEFT},
};
/* SWITCH SCENES AT: when a scene's key lands (engine.h SCENE_*), in the list's order */
static const uint8_t SCENE_AT[4] = {SCENE_BAR, SCENE_BARS2, SCENE_BARS4, SCENE_END};
static int scene_at(void)
{
    return proj.rsv[2] & SCENES_AT_END ? 3 : proj.rsv[3] & SCENES_AT_4 ? 2 : proj.rsv[3] & SCENES_AT_2 ? 1 : 0;
}
static uint16_t scene_at_name(int when)              /* on Arrange and as a key is pressed */
{
    return when == SCENE_END ? S_AT_T1_END : when == SCENE_BARS4 ? S_N_4_BARS : when == SCENE_BARS2 ? S_N_2_BARS : S_NEXT_BAR;
}
static __attribute__((noinline)) void list_bit_sets(int from, int n)
{
    for (int i = from; i < from + n; i++) {
        const bit_set_t *b = &BIT_SET[i];
        const int on = ((proj.rsv[b->rsv] & b->bit) != 0) ^ b->inv;
        list_pick_b(b->id, on ? b->on_s : b->off_s);
        list_two(on);
    }
}
static const char *list_title(void)               /* the header's name for the list open (and the reader's) */
{
    if (lst.bt)
        return lst.bt == 1 ? T(Audio_Devices) : T(MIDI_Devices);
    if (lst.sub >= SM_PAGE)
        return page_name_of(lst.sub - SM_PAGE, sel_trk());
    if (lst.sub)
        return nm_at(SM_NAME, lst.sub);
    return page_name_of(ui.page, sel_trk());
}
static void proj_slot_text(int slot, char *t)     /* "Project 2", "Project 3 (open)", "Project 1 (empty)": a project is its slot
                                                   * (no names) */
{
    char *e = bpe_cat_num(t, S_PROJECT, (uint32_t)slot + 1u);
    if (slot == proj_slot)
        bpe_cat(e, S_OPEN);
    else if (project_away(slot))
        bpe_cat(e, S_ON_THE_CARD);
    else if (!project_exists(slot))
        bpe_cat(e, S_EMPTY_4);
}
/* the kits (a kit track's SELECT list): the factory kits (Loom, then tools/gen_kits.py's), then the
 * user's (project.c user_kit_name) */
#include "kits.h"
#define NFKITS (1 + NGKITS)
#define NKITS (NFKITS + NUSER_KITS)
static const char *kit_name(int k) { return k == 0 ? TXT(NM(Loom)) : nm_at(GKIT_NAME, k - 1); }
static void kit_label(int k, char *t)              /* "Loom", "K2 deep", "K3 (empty)" */
{
    if (k < NFKITS) {
        s_cat(t, kit_name(k));
        return;
    }
    k -= NFKITS;
    t = s_num(t, "K", (uint32_t)k + 1u);
    if (user_kit_name[k][0])
        s_cat2(t, " ", user_kit_name[k]);
    else
        bpe_cat(t, S_EMPTY_4);
}
static void list_midi_ch(int trk)                  /* the track's MIDI channel: its notes and CCs out, and in */
{
    char v[4];
    num_s((uint32_t)tp_midi_ch(proj.trk[trk].par, trk) + 1u, v);
    list_pick(A_MIDI_CH, v);
}
static void list_midi_out(int trk)                 /* the track's notes out, on its channel (with Setup's NOTES) */
{
    list_onoff(A_MIDI_OUT, proj.trk[trk].par[TP_CHAN] & 1u);
    list_midi_ch(trk);
}
static void list_clip_step(void)
{
    const int multi = (ui.held & (ui.held - 1u)) != 0, ok = clip_ok && clip_kind == CK_STEP;
    const char *why = ok ? 0 : T(no_copy);
    if (multi)
        list_add(T(Clear_steps), 0, LK_ACTION, A_CLEAR_STEP);
    else {
        list_act0(A_CLEAR_STEP);
        list_act0(A_COPY_STEP);
    }
    if (multi)
        list_add(T(Paste_to_steps), why, LK_ACTION, A_PASTE_STEP);
    else
        list_act(A_PASTE_STEP, why);
    if (!ok)
        list_off();
    list_act(A_PASTE_LOCKS, why);
    if (!ok)
        list_off();
    if (multi)
        list_add(T(Clear_locks_on_steps), 0, LK_ACTION, A_CLEAR_STEP_LOCKS);
    else
        list_act0(A_CLEAR_STEP_LOCKS);
}

#define STEP_NOTE_ROWS (8 * SN)                    /* two pages fit the union of all 16 steps */
static void list_step_notes(int trk, int from)
{
    const int kit = is_drum(trk);
    const tpat_t *tp = tpat(trk);
    const int step = step_shown(ui.held_first);
    const step_t *one = !kit && !(ui.held & (ui.held - 1u)) ? pst(tp, step) : 0;
    const int slots = one && !is_aux(trk) && step_player(trk, cur_pat(trk), step) == PL_RAND;
    uint32_t notes[4] = {0, 0, 0, 0};
    int seen = 0, row = 0;
    for (int i = 0; !one && i < 16; i++) {
        if (!(ui.held >> i & 1u))
            continue;
        const step_t *st = pst(tp, step_shown(i));
        if (kit)
            notes[0] |= kit_mask(st) << 1;          /* kit sounds are numbered from 1 */
        else
            for (int j = 0; j < SN && st->note[j]; j++) {
                const uint8_t note = st->note[j];
                if (note < 128)
                    notes[note >> 5] |= 1u << (note & 31);
            }
    }
    for (int i = 0; i < (one ? SN : 127); i++) {
        const int note = one ? one->note[i] : i + 1;
        if (!note || (!one && !(notes[note >> 5] >> (note & 31) & 1u)) || seen++ < from)
            continue;
        if (row == STEP_NOTE_ROWS) {
            list_menu(nm_at(SM_NAME, SM_MORE_NOTES), 0, SM_MORE_NOTES);
            break;
        }
        const int r = lst.n;
        char *label = lst.row[r].remove.label;
        list_add(label, 0, LK_ACTION, A_REMOVE_NOTE);
        char *e = bpe_cat(label, S_REMOVE);
        if (kit)
            s_cat(e, nm_at(DL_SOUND_NAME, note - 1));
        else if (trk == AUX_PUNCH)
            s_cat(e, PX_VALID(note - 1) ? nm_at(PUNCH_NAME, (note - 1) & 15) : T(fx));
        else if (slots)
            s_cat(e, T(slot));
        else
            note_name(note, e);
        lst.row[r].remove.note = (uint8_t)note;
        row++;
    }
}
/* the Bluetooth lists (GLO's AUDIO DEVICE and MIDI DEVICE, SEL): a first line that says what to do, then the
 * devices (audio: the remembered ones first), each labelled */
static char bt_note[32];
static void list_note(const char *t)
{
    bt_note[0] = 0;
    s_cat(bt_note, t);
    list_add(bt_note, 0, LK_NOTE, 0);
}
static void list_bt_audio(void)
{
    int st = BTA(state)(), n = 0, i, k, look = st == PLAT_BTA_SCANNING;
    list_note("");
    for (i = 0; n < BT_ROWS && BTA(known)(i, bt_nm[n]); i++, n++) {
        bt_ix[n] = (uint8_t)(0x80 | i);
        list_add(bt_nm[n], i == bt.cur && st != PLAT_BTA_OFF && st != PLAT_BTA_SCANNING && st != PLAT_BTA_NONE &&
                           st != PLAT_BTA_FOUND ? bt_state_word(st) : T(paired), LK_ACTION, A_BT_DEV);
    }
    k = n;
    for (i = 0; n < BT_ROWS && BTA(found)(i, bt_nm[n]); i++) {
        int seen = 0;
        for (int j = 0; j < k; j++)                  /* (a remembered one found again: its row already) */
            seen |= s_eq(bt_nm[j], bt_nm[n]);
        if (seen)
            continue;
        bt_ix[n] = (uint8_t)i;
        list_add(bt_nm[n++], T(new), LK_ACTION, A_BT_DEV);
    }
    bpe_cat(bt_note, look ? (n ? S_CHOOSE_ONE_AND_PRESS_SEL : S_LOOKING_FOR_DEVICES) : n ? S_CHOOSE_ONE_AND_PRESS_SEL : S_NONE_FOUND_TURN_ON_PAIRING);
    list_act(A_BT_LOOK, look ? T(looking) : "");
    if (k) {
        char nm[17];
        if (ui.pick_bt >= k)
            ui.pick_bt = 0;
        BTA(known)(ui.pick_bt, nm);
        list_pick(A_BT_FORGET, nm);
    }
}
static void list_bt_dev(void)
{
    int n;
    if (btdev_busy()) {
        list_note(TXT(btdev_ready() ? S_PRESS_SEL_TO_DISCONNECT : S_CONNECTING_2));
        list_act(A_BT_DISCONNECT, btdev_name());
        return;
    }
    list_note("");
    for (n = 0; n < BT_ROWS && btdev_found(n, bt_nm[n], 0); n++)
        list_add(bt_nm[n], T(found), LK_ACTION, A_BT_DEV);
    bpe_cat(bt_note, n ? S_CHOOSE_ONE_AND_PRESS_SEL : plat_ms() - bt.t0 < 8000u ? S_LOOKING_FOR_MIDI_DEVICES : S_NONE_FOUND_YET_IS_IT_ON);
}
/* the first empty pattern of a track (its steps all empty), not the one shown; -1 none */
static int pat_first_empty(int trk)
{
    for (int p = 0; p < NPATT; p++) {
        int empty = p != cur_pat(trk);
        for (int i = 0; i < NSTEP && empty; i++)
            empty = step_empty(pst(&pats.pat[trk][p], i));
        if (empty)
            return p;
    }
    return -1;
}
static void list_head(const char *t) { list_add(t, 0, LK_HEAD, 0); }
/* GLO's list, first: the slots (the open one marked) with their tempo and scenes as saved, then SAVE TO and NEW
 * PROJECT */
static void proj_summary(int slot, char *t)        /* "122 bpm, 4 scenes", "98.5 bpm", "empty" */
{
    uint16_t tx;
    uint8_t ns;
    char *e;
    if (project_away(slot)) {                      /* (the card build, the card out) */
        bpe_cat(t, S_ON_THE_CARD_2);
        return;
    }
    if (!project_slot_info(slot, &tx, &ns)) {
        s_cat(t, T(empty));
        return;
    }
    e = num_s(tx / 10u, t);
    if (tx % 10u) {
        *e++ = '.';
        e = num_s(tx % 10u, e);
    }
    e = s_cat(e, T(_bpm));
    if (ns)                                        /* (0: saved before the count was kept) */
        bpe_cat(s_num(e, ", ", ns), ns == 1 ? S_SCENE : S_SCENES);
}
static void list_projects(void)
{
    static char row[NPROJ][12];
    char v[32];                                    /* (list_add copies val) */
    for (int s = 0; s < NPROJ; s++) {
        slot_num(s_cat(row[s], T(PROJECT_)), s);
        /* the open one's: "open, 98.5 bpm, 2 scenes" (after its name there is no room for both) */
        proj_summary(s, s == proj_slot ? s_cat(v, "open, ") : v);
        list_add(row[s], v, LK_ACTION, A_PROJ1 + s);
    }
    proj_slot_text(ui.pick_save % NPROJ, v);
    list_pick(A_SAVE_TO, v);
    list_act0(A_NEW_PROJ);
}
static void list_page_knobs(int p, uint32_t mask)  /* page P's knobs (bit i: knob i) not listed yet */
{
    knob_t k[4];
    uint8_t keep = ui.page;
    ui.page = (uint8_t)p;
    page_knobs(k);
    ui.page = keep;
    for (int i = 0; i < 4; i++) {
        int seen = 0;
        if (!(mask >> i & 1u) || !k[i].name)
            continue;
        for (int j = 0; j < lst.n; j++)          /* (a knob twice on a page, or on Steps and Bar: GROOVE; on two
                                                  * pages of one name, two things: the filter envelope's attack) */
            seen |= lst.row[j].kind == LK_KNOB && ((lst.row[j].id >> 2) == p || (steps_page(lst.row[j].id >> 2) &&
                    steps_page(p))) && s_eq(lst.row[j].name, k[i].name) && s_eq(lst.row[j].val, k[i].val);
        if (!seen) {
            list_add(k[i].name, k[i].val, LK_KNOB, p << 2 | i);
            if (k[i].max == 1)                       /* (on or off: a switch) */
                list_two(k[i].num);
        }
    }
}
static void list_sample_row(int trk)              /* the sound's sample (or instrument), high in EDIT's list: ALGORITHM
                                                   * changes it, SEL browses the card. It is always the Engine page's
                                                   * first knob (synth.c tp_info: k == 0) */
{
    const int p = tp_page_param(P_ENGINE, 0, trk), kd = p >= 0 ? tp_info_par(p, proj.trk[trk].par)->kind : -1;
    if (kd == PK_SAMPLE || kd == PK_INST)
        list_page_knobs(P_ENGINE, 1u);
#if FM1B_MAPPS
    if (kd == PK_SAMPLE)
        list_act0(A_REC_SAMPLE);                  /* (into this knob) */
#endif
}
static void list_page_section(int p)              /* a page's knobs under its name (none new: no name) */
{
    int n = lst.n;
    list_head(page_name_of(p, sel_trk()));
    list_page_knobs(p, 15u);
    if (lst.n == n + 1)
        lst.n = (uint8_t)n;
}
static int pick_amount(int v) { return v ? v : 1; }   /* SHIFT NOTES', ROTATE's amount (never 0) */
static void list_slot_row(const uint8_t *par, int pr, char *nm, int act);
static const uint8_t ME_ROW[3] = {ME_TGT, ME_S, ME_LOOP};   /* a mod envelope's SEL rows (A_ME_TGT1 ..: three each) */
static void list_menv(int e)                     /* mod envelope e's rows: TARGET, SUSTAIN, LOOP */
{
    static char nm[2][3][12];
    for (int r = 0; r < 3; r++)
        list_slot_row(proj.trk[sel_trk()].par, TP_ME(e, ME_ROW[r]), nm[e][r], A_ME_TGT1 + e * 3 + r);
}
/* the MOD page's list, in sections: "lanes" (each its target, glide or step; SEL picks it), "this lane: N, target"
 * (GLIDE / STEP; its target: TRACK, PAGE and KNOB, ALGORITHM moves the lane there at once, its steps and values kept;
 * LEARN: the next knob turned by hand; REMOVE, CLEAR), "new lane" (TRACK, PAGE and KNOB: ALGORITHM; ADD LANE; LEARN:
 * the next knob turned by hand). The scene's MOD pattern "-": a note */
NAMES(MOD_ROW, NMODL, "LANE 1", "LANE 2", "LANE 3", "LANE 4", "LANE 5", "LANE 6", "LANE 7", "LANE 8");
static void list_mod_target(int tg, int p, int ida)   /* TRACK, PAGE, KNOB of target (tg, p): ids ida, + 1, + 2 */
{
    char t[24];
    int pg = -1, pi;
    if (p >= 0 && ida == A_MOD_TTRK)
        mod_locate(tg, p, &pi, &pg);
    else if (ida == A_MOD_TRK)
        p = mod_pick_param(&pg);
    {                                                /* "T5 jacquard - velvet": its engine and its sound */
        char tr[8 + 12 + NAME_LEN];
        char *e = s_cat(tr, tg == MODT_MST ? T(master) : nm_at(TRACK_NAME, tg));
        if (tg < NTRK) {
            const char *eg = nm_at(EG_NAME, proj.trk[tg].par[TP_ENGINE] % NENGINE), *nm = proj.trk[tg].name;
            const int own = nm[0] && !s_eq(nm, eg);
            e = s_cat(s_cat(e, " "), LARGE && own ? nm : eg);   /* (large type: room for the sound's name alone) */
            if (own && !LARGE)
                s_cat(s_cat(e, " - "), nm);
        }
        list_add_b(ACTION_NAME_OFF[ida], tr, LK_PICK, ida);
    }
    {                                                /* the page, with what it holds: "Insert 2 (phaser)", "Engine
                                                      * (knit)", "Filter (lp24)", "Players (arp)" */
        char pn[32];
        char *e = s_cat(pn, pg < 0 ? "-" : page_name_of(pg, tg == MODT_MST ? 0 : tg));
        const char *w = 0;
        if (tg < NTRK) {
            const uint8_t *par = proj.trk[tg].par;
            if (pg == P_CHARACTER || pg == P_INSERT)
                w = nm_at(EF_N, par[pg == P_CHARACTER ? TP_S1TYPE : TP_ITYPE] % NEF);
            else if (pg == P_ENGINE)
                w = nm_at(EG_NAME, par[TP_ENGINE] % NENGINE);
            else if (pg == P_FILTER) {
                const tp_info_t *in = tp_info_par(TP_FTYPE, par);
                if (in->kind == PK_NAMES && in->names)
                    w = nm_at(in->names, par[TP_FTYPE] % (in->hi + 1));
            } else if (pg >= P_PLAYERS && pg <= P_PLAYERS3)
                w = nm_at(tp_info_par(TP_PLAYER, par)->names, par[TP_PLAYER] % NPL);
        }
        if (w)
            s_cat(s_cat(s_cat(e, " ("), w), ")");
        list_add_b(ACTION_NAME_OFF[ida + 1], pn, LK_PICK, ida + 1);
    }
    t[0] = 0;
    if (p >= 0)
        mod_tgt_name(tg, p, t);
    list_add_b(ACTION_NAME_OFF[ida + 2], p >= 0 ? t + s_len(tg == MODT_MST ? T(master_) : nm_at(TRACK_NAME, tg)) + (tg != MODT_MST)
                                          : "-", LK_PICK, ida + 2);
}
static void list_mod(void)
{
    static char th[40];
    uint8_t ix[NMODL];
    char t[40], at[24];                              /* ("T1 string frequency, slow start") */
    const int n = mod_lanes_now(ix), l = mod_lane_now();
    int pg, p;
    list_head(T(lanes));
    if (mod_none()) {
        list_add_bb(S_NO_MOD_PATTERN_YET, S_TURN_KNOB_1, LK_NOTE, 0);
        return;
    }
    if (!n)
        list_add_bb(S_NO_LANES_YET, S_ADD_ONE_BELOW, LK_NOTE, 0);
    for (int i = 0; i < n; i++) {                    /* "T2 cutoff, glide" */
        mod_tgt_name(lane_mod_tgt(&pats.lane[ix[i]]), pats.lane[ix[i]].param, t);
        s_cat2(t + s_len(t), ", ", nm_at(LANE_SHAPE_NAME, lane_shape(&pats.lane[ix[i]])));
        list_add(nm_at(MOD_ROW, i), t, LK_ACTION, A_MOD_LANE);
    }
    if (l >= 0) {                                    /* "this lane: 2, T2 cutoff" (the heads' face has no middle dot) */
        const lane_t *L = &pats.lane[l];
        th[0] = 0;
        mod_tgt_name(lane_mod_tgt(L), L->param,
                     s_num_s(s_cat(th, T(lane_)), (uint32_t)ui.mod_lane % NMODL + 1u, ", "));
        list_head(th);
        list_pick(A_MOD_KIND, nm_at(LANE_SHAPE_NAME, lane_shape(L)));
        list_mod_target(lane_mod_tgt(L), L->param, A_MOD_TTRK);
        static const uint8_t MR[2] = {A_MOD_REMOVE, A_MOD_CLEAR};
        list_act_b(A_MOD_TLEARN, ui.mod_learn == 2 ? S_TURN_A_KNOB : S_FROM_A_KNOB);
        list_acts(MR, 2);
    }
    list_head(T(new_lane));
    list_mod_target(mod_pick_tgt(), -1, A_MOD_TRK);
    p = mod_pick_param(&pg);
    at[0] = 0;
    if (p >= 0)
        mod_tgt_name(mod_pick_tgt(), p, at);
    list_act(A_MOD_ADD, p < 0 ? T(none_on_that_knob) : n >= NMODL ? T(all_eight_used) : at);
    list_act_b(A_MOD_LEARN, ui.mod_learn == 1 ? S_TURN_A_KNOB : S_FROM_A_KNOB);
}
static void list_paste(int ok, const char *what)   /* PASTE: whole or its locks only; nothing of the kind copied: dimmed */
{
    list_add_b(ACTION_NAME_OFF[A_PASTE], !ok ? T(nothing_copied) : ui.pick_paste & 1u ? T(locks_only) : what,
             ok ? LK_PICK : LK_ACTION, A_PASTE);
    if (!ok)
        list_off();
}
/* Steps and Bar: the pattern's actions, then the bar's */
static void list_steps(int trk)
{
    static const uint8_t BA[3] = {A_CLEAR_BAR, A_DUP_BAR, A_DEL_BAR};
    static char bar_t[8];
    char v[16];
    int to = pat_first_empty(trk), paste = clip_ok && clip_kind != CK_STEP;   /* (a step pastes onto steps held) */
    list_head(T(pattern));
    if (to >= 0)
        s_num(v, "P", (uint32_t)to + 1u);
    else
        bpe_cat(v, S_ALL_FULL);
    list_act(A_COPY_EMPTY, v);
    list_act0(A_COPY_PAT);
    list_paste(paste && clip_kind == CK_PAT, "pattern");
    list_pick(A_CLEAR, nm_at(CLEAR_WHAT, ui.pick_clear % 3u));
    if (is_drum(trk)) {                              /* the key shown, alone: "CLEAR HAT" (a tester: the hats cleared
                                                      * at once, 2026-12-15) */
        static char cs_t[20];
        char *e = s_cat(cs_t, T(CLEAR_));
        for (s_cat(e, nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND)); *e; e++)
            *e = *e >= 'a' && *e <= 'z' ? (char)(*e - 32) : *e;
        list_add(cs_t, 0, LK_ACTION, A_CLEAR_SOUND);
    }
    {
        int r = pick_amount(ui.pick_rot);
        s_num(v, r < 0 ? "L" : "R", (uint32_t)(r < 0 ? -r : r));
        list_pick(A_ROTATE, v);
    }
    if (!is_drum(trk) && trk != AUX_PUNCH) {         /* (a kit's notes are its sounds, THROW's its effects) */
        int s = pick_amount(ui.pick_shift);
        s_num(v, s < 0 ? "-" : "+", (uint32_t)(s < 0 ? -s : s));
        list_pick(A_SHIFT, v);
    }
    list_act0(A_DOUBLE);
    s_num(bar_t, T(bar_), (uint32_t)ui.bar + 1u);
    list_head(bar_t);
    list_act(A_LOOP_BAR, bar_loop(trk) == ui.bar ? T(on) : T(off));
    list_act0(A_COPY_BAR);
    list_paste(paste && clip_kind == CK_BAR, "bar");
    list_acts(BA, 3);
}
/* HOME: the page's own first (Song: the song; Arrange: the scenes), then RANDOMIZE PRESETS and ALL NOTES OFF
 * (the projects moved to GLO's list) */
static void list_home(int keep)
{
    static const uint8_t SA[3] = {A_INSERT_SLOT, A_DUP_SLOT, A_DELETE_SLOT};
    static char slot_t[10], end_t[18];               /* the headings: "slot 2", "end of slot 2" */
    static const uint8_t OA[2] = {A_RANDOM_SOUNDS, A_PANIC};
    char scl_t[12];
    for (int i = 0; i < 2; i++)
        if ((i == 0) == (keep == P_SONG)) {
            list_head(T(song));
            list_act0(A_PLAY_SONG);
            list_pick(A_LOOP_LEAD, loop_lead == 2 ? T(2_bars) : loop_lead == 8 ? T(8_bars) : T(4_bars));
            list_act0(A_CLEAR_SONG);
            {                                        /* the slot picked, then its end: a riser and its tail into the
                                                      * next slot, or a cut (none: "-", the rows in their places) */
                const song_slot_t *sl = ui.name_slot < pats.song.len ? &pats.song.slot[ui.name_slot] : 0;
                s_cat(slot_t, T(slot));
                if (sl)
                    s_num(slot_t, T(slot_), (uint32_t)ui.name_slot + 1u);
                s_cat(s_cat(end_t, T(end_of_)), slot_t);
                list_head(slot_t);
                list_acts(SA, 3);
                list_head(end_t);
                {
                    const int e = sl ? slot_ending(sl) : END_NONE;
                    list_pick(A_RISE, sl ? nm_at(END_NAME, e) : "-");
                    if (!sl)
                        list_off();
                    list_pick(A_CUT, e == END_RISER ? nm_at(RISE_NAME, sl->rise) : e ? nm_at(CUT_NAME, slot_cut(sl)) : "-");
                    if (!e)
                        list_off();
                    list_pick(A_TAIL, e == END_RISER ? nm_at(TAIL_NAME, slot_tail(sl)) : "-");
                    if (e != END_RISER)
                        list_off();
                }
            }
        } else {
            list_head(T(scenes));
            list_pick_b(A_SCENE_AT, scene_at() == 3 ? S_T1_END : scene_at_name(SCENE_AT[scene_at()]));
            list_pick(A_METER, METER_NAME[pats.song.meter % NMETER]);
            list_act0(A_COPY_SCENE);
            scl_t[0] = 0;
            if (scene_clip && scene_clip - 1 != cur_scene() && pats.scene[scene_clip - 1].used) {
                s_num(scl_t, T(from_S), (uint32_t)scene_clip);
                list_act(A_PASTE_SCENE, scl_t);
            } else {
                list_act_b(A_PASTE_SCENE, scene_clip ? S_COPIED_FROM_HERE : S_NOTHING_COPIED);
                list_off();
            }
            list_act0(A_CLEAR_SCENE);
        }
    list_head(T(other));
    list_acts(OA, 2);
}
/* PASTE SOUND, from the track copied (none, or another kind: there, dimmed) */
static void list_paste_sound(int paste, int sc, uint16_t nm)   /* (nm: PASTE SOUND, a kit's PASTE KIT) */
{
    char from_t[12];
    from_t[0] = 0;
    if (paste) {
        s_num(from_t, T(from_T), (uint32_t)sc + 1u);
        list_add_b(nm, from_t, LK_ACTION, A_PASTE_SOUND);
        return;
    }
    list_add_bb(nm, snd_clip && sc == sel_trk() ? S_COPIED_FROM_HERE : S_NOTHING_COPIED, LK_ACTION, A_PASTE_SOUND);
    list_off();
}
/* EDIT: the sound's actions (EDIT only: the other buttons' lists are their knobs) */
static void list_sound(int trk)
{
    static const uint8_t EA[3] = {A_INIT, A_SCRAMBLE, A_COPY_SOUND};
    static char nm[NTRK][16];
    char t[24];
    int sc = snd_clip ? snd_clip - 1 : -1, paste = sc >= 0 && sc != trk && sc < NTRK && is_drum(sc) == is_drum(trk);
    if (trk == AUX_BRAIN) {
        list_head(T(follow));
        for (int tr = 0; tr < NTRK; tr++) {
            bpe_cat(s_num(nm[tr], "T", (uint32_t)tr + 1u), S_FOLLOWS);
            list_add(nm[tr], nm_at(FOLLOW_NAME, proj.trk[tr].par[TP_BRAIN] % NBM), LK_PICK, A_FOLLOW);
        }
    } else if (is_drum(trk)) {                     /* the drum shown first (edited most: its sample, its play mode,
                                                    * COPY SOUND for that drum), then the kit (COPY KIT for all
                                                    * eleven), then MIDI */
        const int k = ui.dsound % DL_NSOUND;
        list_head(nm_at(DL_SOUND_NAME, k));
        list_sample_row(trk);                      /* (the drum's sample, on the sample model) */
        list_pick(A_PLAYMODE, nm_at(PM_NAME, proj.trk[trk].par[TP_DRUM(k, DP_MODE)] % NPM));
        list_add_b(ACTION_NAME_OFF[A_COPY_SOUND], 0, LK_ACTION, A_COPY_KEY);
        if (key_clip && key_clip - 1 < NTRK && is_drum(key_clip - 1) && (key_clip - 1 != trk || key_clip_k != k)) {
            char *e = s_cat(t, T(from_));
            if (key_clip - 1 != trk)
                e = s_num_s(s_cat(e, "T"), (uint32_t)key_clip, " ");
            s_cat(e, nm_at(DL_SOUND_NAME, key_clip_k % DL_NSOUND));
            list_add_b(ACTION_NAME_OFF[A_PASTE_SOUND], t, LK_ACTION, A_PASTE_KEY);
        } else {
            list_add_bb(ACTION_NAME_OFF[A_PASTE_SOUND], key_clip ? S_COPIED_FROM_HERE : S_NOTHING_COPIED, LK_ACTION, A_PASTE_KEY);
            list_off();
        }
        list_head(T(kit));
        if (!kaud.on && !kaud.soon)                  /* (a visit's start: on the stored kit the track has, or custom) */
            ui.pick_kit = kit_stored(trk);
        if (ui.pick_kit >= NKITS)
            s_cat(t, T(custom));
        else
            kit_label(ui.pick_kit, t);
        list_pick(A_KIT, t);
        list_pick(A_ENGINE, nm_at(EG_NAME, ui.pick_engine % NENGINE));
        kit_label(NFKITS + ui.pick_kslot % NUSER_KITS, t);
        list_pick(A_SAVE_KIT, t);
        list_add_b(S_RANDOMIZE_KIT, 0, LK_ACTION, A_SCRAMBLE);
        list_add_b(ACTION_NAME_OFF[A_COPY_KEY], 0, LK_ACTION, A_COPY_SOUND);   /* (A_COPY_KEY's name is COPY KIT: a
                                                    * kit's COPY SOUND, all eleven; the drum's own is COPY SOUND) */
        list_paste_sound(paste, sc, ACTION_NAME_OFF[A_PASTE_KEY]);   /* (PASTE KIT) */
        list_midi_out(trk);
        {                                            /* FIRST NOTE: its sounds' MIDI notes from there up (#81): "C2 (36)",
                                                      * the number too (Yamaha's names are an octave off LOOM-8's) */
            const int n0 = kit_note0(proj.trk[trk].par);
            s_cat(num_s((uint32_t)n0, s_cat(note_name(n0, t), " (")), ")");
        }
        list_pick(A_KNOTE, t);
    } else if (!is_aux(trk)) {
        list_head(T(sound));                          /* (the engine first: it decides the presets, and a sample) */
        list_pick(A_ENGINE, nm_at(EG_NAME, ui.pick_engine % NENGINE));
        if (NPRESETS > 0)
            list_pick(A_PRESET, preset_nm(ui.pick_preset % NPRESETS));
        list_sample_row(trk);
        if (proj.trk[trk].par[TP_ENGINE] == EG_SLICE)   /* (one-shot or gated: synth.h TP_SLGATED) */
            list_pick(A_PLAYMODE, nm_at(PM_NAME, proj.trk[trk].par[TP_SLGATED] ? PM_GATED : PM_ONESHOT));
        list_head(T(edit));                           /* (what is done to the sound, apart from what it is) */
        {                                            /* "U3 BASS 2", "U4 (empty)": as the kits' */
            int u = ui.pick_slot % NUSER_PRESETS;
            char *e = s_num(t, "U", (uint32_t)u + 1u);
            if (user_name[u][0])
                s_cat2(e, " ", user_name[u]);
            else
                bpe_cat(e, S_EMPTY_4);
        }
        list_pick(A_SAVE_PRESET, t);
        list_acts(EA, 3);
        list_paste_sound(paste, sc, ACTION_NAME_OFF[A_PASTE_SOUND]);
        list_pick(A_FOLLOW, nm_at(FOLLOW_NAME, proj.trk[trk].par[TP_BRAIN] % NBM));
        if (is_midi(trk)) {                          /* its knobs' CCs (its notes always go out: no MIDI OUT) */
            list_head(T(MIDI));
            list_midi_ch(trk);
            for (int k = 0; k < 8; k++) {
                num_s(proj.trk[trk].par[midi_cc_par(k)] % NMIDI_CC, t);
                list_add(nm_at(MIDI_CC_ROW, k), t, LK_PICK, A_MIDI_CC);
            }
        } else
            list_midi_out(trk);
    }
}
/* a slot's value pr past its page's knobs (a track's values par; none: "-"), its name in capitals: its list row */
static void list_slot_row(const uint8_t *par, int pr, char *nm, int act)
{
    const tp_info_t *in = tp_info_par(pr, par);
    char num[16], unit[6], vt[16], b[TXT_MAX];
    const char *n = txt(TXT(in->name), b);
    if (n[0] == '-')
        return;
    for (int c = 0; c < 11 && n[c]; c++)
        nm[c] = (char)(n[c] >= 'a' && n[c] <= 'z' ? n[c] - 32 : n[c]), nm[c + 1] = 0;
    tp_text_par(pr, par[pr], par, num, unit);
    vt[0] = 0;
    s_cat(unit[0] ? s_cat2(vt, num, unit[0] == '%' ? "" : " ") : s_cat(vt, num), unit);
    list_add(nm, vt, LK_PICK, act);
    if (in->hi - in->lo == 1)
        list_two(par[pr] != in->lo);
}
/* effect ef (the reverb in mode md) would find its memory in a slot page's slot, its own counted free (engine_fits:
 * PRESETS and the list offer only these) */
static int slot_fits(int pg, int ef, int md)
{
    int st, q = slot_page(pg, &st);
    const int send = st < 0 ? 2 : is_fx(st);
    if (ef == EF_DELAY)                          /* (a delay: what its default time needs at the tempo now) */
        return engine_fits(st, q, efx_delay_blocks(EFX[EF_DELAY].def[0], EFX[EF_DELAY].xdef[0], seq_tempo(&seq), 0, send));
    return engine_fits(st, q, efx_need(ef, md, send));
}
/* a slot page's list: the catalog in its groups (the one in use marked; "no memory", dimmed and refused, beside what
 * would find none where the slot is: slot_fits), the effect's extras, a send's filter and FX 1's feed into FX 2 */
static void list_slot(int pg)
{
    static char nm[4][12];
    uint8_t mp[NTP];
    int st, q, g = EFG_NONE;
    const uint8_t *par = slot_vals(pg, mp, &st, &q);
    const int cur = par[TP_SLOT[q][SL_EF]] % NEF;
    for (int i = 0; i < NEF; i++) {
        const int ef = EFX_ORDER[i];
        if (EFX[ef].group != g)
            list_head(nm_at(EFG_NAME, g = EFX[ef].group));
        list_add(nm_at(EF_N, ef), ef == cur ? T(in_use) : slot_fits(pg, ef, EFX[ef].xdef[0]) ? 0 : T(no_memory), LK_ACTION,
                 A_EFFECT);
    }
    if (efx_knob_name(cur, 3))
        list_head(T(more_knobs));
    for (int r = 0; r < 4; r++)
        list_slot_row(par, TP_SLOT[q][SL_X1 + r], nm[r], A_SLOT_X1 + r);
    if (st >= 0 && is_fx(st)) {
        static const uint8_t FP[3] = {TP_FENV, TP_CUT, TP_SEND2};
        char v[8];
        par = proj.trk[st].par;
        list_head(T(send));
        for (int i = 0; i < (st == AUX_FX1 ? 3 : 2); i++) {
            num_s(par[FP[i]], v);
            list_pick(A_FX_HP + i, v);
        }
    }
}
/* SEL on the LFO's TARGET: every target the track has, in groups, the one in use marked (ui.c list_sel) */
static void list_lfo_targets(int trk)
{
    const uint8_t *par = proj.trk[trk].par;
    NAMES(LFOT_GROUP, 5, "envelope", "filter", "sound", "insert 1", "insert 2");   /* (past LD_SYNTH: the engine's) */
    int m, x, was = -1;
    for (int i = 0; i < NLFO_TARGET; i++) {
        const char *nm = lfo_target_at(par, i, &m, &x);
        const int g = m == LD_AMP && x > 2 ? 4 + (x > 5) : m;
        if (!nm)
            continue;
        if (g != was && !is_midi(trk))
            list_head(g ? nm_at(LFOT_GROUP, g - 1) : nm_at(EG_NAME, par[TP_ENGINE] % NENGINE));
        was = g;
        list_add(nm, x == par[TP_LX] && (is_midi(trk) || m == (par[TP_LDEST] & 3)) ? T(in_use) : 0, LK_ACTION, A_EFFECT);
    }
}
/* a GLO page's own rows under PROJECTS and SETTINGS: its knobs (Master Out: the pump and the level too; Voices,
 * Debug: none here, Debug's under ADVANCED) */
static void list_glo_page(int p)
{
    char by[8], rel[12], lev[8];                     /* (list_add copies a value) */
    if (p == P_VOICES || p == P_STATUS)
        return;
    list_page_section(p);
    if (p == P_MASTER3) {
        char *e = num_i((int32_t)(master_pump_ms(proj.master[MS_PUMP_REL]) + 0.5f), rel);
        s_cat(e, T(_ms));
        num_i(proj.master[MS_LEVEL], lev);
        list_pick(A_PUMP_BY, pump_by_text(proj.master[MS_PUMP_BY], by));
        list_pick(A_PUMP_REL, rel);
        list_onoff(A_PUMP_ACC, proj.master[MS_PUMP_ACC]);
        list_pick(A_LEVEL, lev);
    }
}
/* SETTINGS and its submenus: the FM-1's own settings (project.c DEV_BITS: kept across projects) */
static void list_settings(int sm)
{
    char t[24];                                      /* (list_add copies a value) */
    switch (sm) {
    case SM_SETTINGS: {
        static const uint8_t SMS[4] = {SM_MIDI, SM_SCREEN, SM_PLAYING, SM_ADVANCED};
#if FM1B_USB_DRIVE                                  /* (the card build: host is for a USB drive, the card; CARD says
                                                     * which card is in use: a choice once a host takes MIDI devices too) */
        const int host = (proj.rsv[9] & (USB_HOST_ON | DRIVE_USB)) != 0;   /* (app.c want_host) */
        list_pick_b(A_USB_HOST, host ? S_HOST : S_STANDARD);
        list_pick_b(A_CARD, host ? (proj.rsv[9] & DRIVE_USB ? S_USB_DRIVE_2 : S_M_CARD) : plat_sd_state() == 1 ? S_M_CARD : S_NOT_DETECTED);
        if (!host)                                   /* (standard: the m-card's alone, a drive needs the host) */
            list_off();
#elif FM1B_USB_HOST
        list_pick_b(A_USB_HOST, proj.rsv[9] & USB_HOST_ON ? S_HOST : S_STANDARD);
#endif
        t[0] = 0;
        bpe_cat(s_cat2(t, T(MIDI_), bt.midi ? T(on) : T(off)), bt.want ? S_AUDIO_ON : S_AUDIO_OFF);
        list_menu(nm_at(SM_NAME, SM_BT), t, SM_BT);         /* (a row's name is drawn in capitals) */
        list_pick(A_USB_AUDIO, nm_at(USBA_NAME, proj.usb_full < 3u ? proj.usb_full : 0u));
        for (int i = 0; i < (DEBUG_BUILD ? 4 : 3); i++)
            list_menu(nm_at(SM_NAME, SMS[i]), 0, SMS[i]);
        list_add("VERSION " APP_VERSION, 0, LK_NOTE, 0);
        break;
    }
    case SM_BT:                                      /* (two pairs: on / off, then where devices are chosen) */
        list_onoff(A_BT_MIDI, bt.midi);
        bt_dev_text(t, T(choose), T(BT_MIDI_off));
        list_act(A_BT_DEVICE, t);
        list_onoff(A_BT_AUDIO, bt.want);
        bt_adev_text(t);
        list_act(A_BT_ADEV, t);
        break;
    case SM_MIDI:
        list_page_knobs(P_SETUP, 6u);                /* CLOCK, NOTES OUT */
        {   /* SYNC: the steps before (+) or after a clock followed, ms (auto: 75 before a Bluetooth clock) */
            static char sy[8];
            const int i = proj.rsv[9] / SYNC_AT, ms = SYNC_MS[i];
            if (!i)
                s_cat(sy, T(auto));
            else
                s_cat(num_i(ms, ms > 0 ? s_cat(sy, "+") : sy), T(_ms));
            list_pick(A_SYNC, sy);
        }
        list_bit_sets(0, 4);
        break;
    case SM_SCREEN:
        list_page_knobs(P_SETUP, 9u);                /* LIGHTS, THEME */
        list_pick_b(A_LARGE_TYPE, !large_type() ? S_OFF : loom_l ? S_ON_2 : S_ON_REINSTALL);
        list_two(large_type());
        list_bit_sets(4, 1);
        break;
    case SM_PLAYING:
        list_bit_sets(5, 2);
        list_pick(A_AUDITION, nm_at(AUDITION_TEXT, audition()));
        break;
    case SM_ADVANCED:                                /* (a debug build's: releases run at 360 MHz, project.c) */
        if (DEBUG_BUILD) {                           /* the CPU's clock from the next start (project.c app_cpu_396): as
                                                      * chosen, "(restart)" while this start runs at the other */
            static const char *const CPU_TEXT[4] = {"360 MHz", "396 MHz", "360 MHz (restart)", "396 MHz (restart)"};
            const int want = (proj.rsv[3] & CPU_396) != 0;
            list_pick(A_CPU, CPU_TEXT[want | (want != plat_cpu_396()) << 1]);
            list_page_knobs(P_STATUS, 15u);
        }
        break;
    }
}
static int page_has_knobs(int p)                  /* page P shows a knob */
{
    knob_t k[4];
    uint8_t keep = ui.page;
    int n = 0;
    ui.page = (uint8_t)p;
    page_knobs(k);
    ui.page = keep;
    for (int i = 0; i < 4; i++)
        n += k[i].name != 0;
    return n;
}
static void list_knit_extras(void)                /* knit's Mod page extras (the Prophet's: a synced patch's master
                                                   * quiet, the sweep on the pulse's width): no knob of their own */
{
    char lv[8];
    const uint8_t *par = proj.trk[sel_trk()].par;
    lv[0] = 0;
    s_num_s(lv, (uint32_t)((127 - par[TP_K1CUT] % 128) * 100 + 63) / 127u, "%");
    list_head(T(more_knobs));
    list_pick(A_K1LEVEL, lv);
    list_pick_b(A_KSWTO, par[TP_KSWTO] ? S_OSC_1_WIDTH : S_OSC_2_PITCH);
}
static void list_tidy(void);
static void list_build(void)
{
    int keep = ui.page, g = page_group(keep), trk = sel_trk(), b = PAGE_BTN[g].btn, knobs = 1;
    lst.n = 0;
    if (lst.bt) {
        if (lst.bt == 1)
            list_bt_audio();
        else
            list_bt_dev();
        if (lst.sel >= lst.n)
            lst.sel = (uint8_t)(lst.n ? lst.n - 1 : 0);
        if (lst.row[lst.sel].kind == LK_NOTE && lst.n > 1)
            lst.sel = 1;                             /* (the note is never picked) */
        return;
    }
    if (lst.sub) {
        if (lst.sub >= SM_PAGE) {                    /* a page's knobs, and what goes with them */
            const int p = lst.sub - SM_PAGE;
            list_page_knobs(p, 15u);
            if (b == B_ENV && (p == P_MENV1 || p == P_MENV2))   /* (its target, sustain, loop) */
                list_menv(p - P_MENV1);
            if (p == P_KMOD && is_knit(trk))
                list_knit_extras();
        } else if (lst.sub == SM_LFOT)
            list_lfo_targets(trk);
        else if (lst.sub == SM_MORE_NOTES)
            list_step_notes(trk, STEP_NOTE_ROWS);
        else if (lst.sub == SM_PROJECTS)
            list_projects();
        else
            list_settings(lst.sub);
        list_tidy();
        return;
    }
    if (steps_page(keep) && ui.held && is_seqt(trk)) {   /* a step held + SEL: its notes, to remove */
        list_step_notes(trk, 0);
        list_clip_step();
        return;
    }
    if (keep == P_MOD) {
        list_mod();
        knobs = 0;
    } else if (steps_page(keep) && trk == AUX_WEAVE) {     /* WEAVE: its pattern cleared */
        list_act0(A_CLEAR_NOTES);
    } else if (steps_page(keep)) {
        if (is_seqt(trk))
            list_steps(trk);
    } else if (keep == P_WEAVE) {
        char keep_t[12];
        keep_t[0] = 0;
        if (wv_from(trk)) {
            int to = pat_first_empty(trk);
            if (to >= 0)
                s_num(keep_t, "P", (uint32_t)to + 1u);
            else
                bpe_cat(keep_t, S_ALL_FULL);
            list_act(A_WEAVE, keep_t);
        } else {
            list_act_b(A_WEAVE, S_NO_WEAVE);
            list_off();
        }
    } else if (keep == P_ARRANGE || keep == P_SONG) {
        list_home(keep);
    } else if (b == B_GLO) {                         /* PROJECTS and SETTINGS from every GLO page, then the page's own */
        char pj[24];                                 /* (list_add copies a value) */
        pj[0] = 0;
        if (proj_slot < NPROJ)
            s_num_s(bpe_cat(pj, S_PROJECT), (uint32_t)proj_slot + 1u, T(_open));
        else
            bpe_cat(pj, S_NOT_SAVED);
        list_menu(nm_at(SM_NAME, SM_PROJECTS), pj, SM_PROJECTS);
        list_menu(nm_at(SM_NAME, SM_SETTINGS), 0, SM_SETTINGS);
        if (slot_pg(keep) >= 0)
            list_slot(keep);
        else
            list_glo_page(keep);
        knobs = 0;
    } else if (slot_pg(keep) >= 0 || (b == B_EDIT && is_fx(trk))) {
        list_slot(slot_pg(keep) >= 0 ? keep : fx_pg(trk));
        knobs = 0;
    } else if (b == B_ENV && !is_aux(trk)) {
        int fq = ftype_param(trk, keep);
        const tp_info_t *fi = tp_info_par(fq, proj.trk[trk].par);
        if (is_drum(trk)) {                          /* the key's filter and the kit's bus (on: dynamic, or off), on
                                                      * all four pages */
            fq = TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE);
            fi = tp_info_par(fq, proj.trk[trk].par);
            list_add(T(SOUND_FILTER), nm_at(fi->names, proj.trk[trk].par[fq] % (fi->hi + 1u)), LK_PICK, A_FTYPE);
            const int kf = proj.trk[trk].par[TP_FTYPE] == FT_DYNAMIC;
            list_onoff(A_KIT_FILTER, kf);
        } else
            list_pick(A_FTYPE, nm_at(fi->names, proj.trk[trk].par[fq] % (fi->hi + 1u)));
    } else if (sl_page()) {
        sl_t v;
        char at[12], from[4];
        s_cat(at, "-");
        if (sl_now(&v))
            s_num(at, T(slice_), (uint32_t)v.k + 1u);
        num_s(4u << ui.sl_start, from);
        list_act(A_SL_ADD, at);
        list_act(A_SL_REMOVE, at);
        list_pick(A_SL_START, from);
        list_act0(A_SL_SAMPLE);
        knobs = 0;
    } else if (b == B_EDIT) {
        list_sound(trk);
    }
    if (knobs) {                                     /* the button's knobs, page by page (FX: the page's own) */
        const uint8_t *pl;
        const int gn = grp_pages(g, &pl);
        if (b == B_FX) {
            if (keep == P_SENDS) {                   /* (the two effects the sends feed: their pages, GLO's) */
                list_act(A_GO_FX1, fx_label(AUX_FX1));
                list_act(A_GO_FX2, fx_label(AUX_FX2));
            }
            list_page_section(keep);
        } else {
            const int sub = lst.n != 0;
            int kmod = 0;
            if (sub)
                list_head(T(knobs));
            for (int gi = 0; gi < gn; gi++) {
                const int pg = pl ? pl[gi] : PAGE_BTN[g].first + gi;
                if (pg == P_SUB && slices_on(trk))   /* (Sub: its knobs are Slices') */
                    continue;
                if (sub) {
                    if (page_has_knobs(pg))
                        list_menu(page_name_of(pg, trk), 0, SM_PAGE + pg);
                } else {
                    list_page_section(pg);
                    kmod |= pg == P_KMOD;
                    if (b == B_ENV && (pg == P_MENV1 || pg == P_MENV2))   /* (its target, sustain, loop) */
                        list_menv(pg - P_MENV1);
                }
            }
            if (!sub && kmod && is_knit(trk))
                list_knit_extras();
        }
    }
    list_tidy();
}
/* the sections' names where they head something (a name with nothing under it goes); the picked row in the list */
static void list_tidy(void)
{
    int i, j;
    for (i = j = 0; i < lst.n; i++)
        if (lst.row[i].kind != LK_HEAD || (i + 1 < lst.n && lst.row[i + 1].kind != LK_HEAD))
            lst.row[j++] = lst.row[i];
    lst.n = (uint8_t)j;
    if (lst.sel >= lst.n)
        lst.sel = (uint8_t)(lst.n ? lst.n - 1 : 0);
}
static void glyph_enter(int32_t x, int32_t y, uint16_t c)
{
    cv_box(x + 8, y, WHR(2, 7, 0), c);
    cv_box(x + 2, y + 5, WHR(8, 2, 0), c);
    cv_box(x + 2, y + 3, WHR(1, 6, 0), c);
    cv_box(x + 1, y + 4, WHR(1, 4, 0), c);
    cv_box(x, y + 5, WHR(1, 2, 0), c);
}
static void glyph_menu(int32_t x, int32_t y, uint16_t c)   /* a submenu: an arrow to the right, 12 by 9 (#141) */
{
    cv_box(x, y + 4, WHR(11, 2, 0), c);
    for (int j = 0; j < 4; j++)
        cv_rect(x + 8 + j, y + 1 + j, 1, 8 - 2 * j, c);
}
static void glyph_pick(int32_t x, int32_t y, uint16_t c)   /* a setting: a triangle each way, 12 by 7 */
{
    for (int j = 0; j < 4; j++) {
        cv_rect(x + 3 - j, y + j, 1, 7 - 2 * j, c);
        cv_rect(x + 8 + j, y + j, 1, 7 - 2 * j, c);
    }
}
/* a switch (on or off: SEL or ALGORITHM changes it), 14 by 9: outlined with its dot on the left for off, filled with
 * it on the right for on; c its colour, b the row's (CK_*) */
static void glyph_switch(int32_t x, int32_t y, int on, int c, int b)
{
    ui_r(x, y, 14, HRC(9, 4, c));
    if (!on)
        ui_r(x + 1, y + 1, 12, HRC(7, 3, b));
    ui_r(x + (on ? 7 : 2), y + 2, 5, HRC(5, 2, on ? b : c));
}
#define LIST_Y HDR_H
#define LIST_H (FOOT_Y - LIST_Y)
#define LIST_VIS LIST_H
static int list_rh(int i) { return lst.row[i].kind == LK_HEAD ? LIST_HH : LIST_RH; }
static int list_span(int a, int b)                /* rows a..b's height */
{
    int h = 0;
    for (int i = a; i <= b && i < lst.n; i++)
        h += list_rh(i);
    return h;
}
/* the row picked in view, with its section's name when it is the first of a section; open: from its section's
 * name, the list filling the screen (as far up as there is room) */
static void list_scroll(int open)
{
    int s = lst.sel, t = lst.top;
    if (open || t > s)
        t = s;
    if (t == s && s && lst.row[s - 1].kind == LK_HEAD)
        t--;
    if (open)
        while (t > 0 && list_span(t - 1, lst.n - 1) <= LIST_VIS)
            t--;
    while (t < s && list_span(t, s) > LIST_VIS)
        t++;
    lst.top = (uint8_t)t;
}
static void list_paint(int32_t oy)
{
    int32_t y = 1 - oy;
    for (int i = lst.top; i < lst.n && y + oy - 1 + list_rh(i) <= LIST_VIS; y += list_rh(i), i++) {
        int32_t ty = cap_y(y, LIST_RH - 1, &FONT_S) - 1;   /* (descenders clear the foot) */
        int on = i == lst.sel, k = lst.row[i].kind;
        const char *v = list_value(i);
        const int no = (k == LK_ACTION && lst.row[i].id == A_EFFECT && v[0] == 'n') || lst.row[i].off;   /* (an effect
                                                  * with no memory there, a row not usable now: dimmed, SEL refuses it) */
        uint16_t fg = on ? K_BG : no ? K_DIM : K_TEXT;
        if (k == LK_HEAD) {                          /* a section's name: small, a rule after it */
            int32_t e = ui_t(4, cap_y(y, LIST_HH, &FONT_XS) - 1, lst.row[i].name, FSPEC(FT_XS, AL_L, CK_DIM));
            if (e + 6 < 232)
                ui_r(e + 6, y + LIST_HH / 2, 232 - (e + 6), HRC(1, 0, CK_FAINT));
            continue;
        }
        if (k == LK_NOTE) {
            ui_t(8, ty, lst.row[i].name, FSPEC(FT_S, AL_L, CK_DIM));
            continue;
        }
        ui_r(0, y, 232, HRC(LIST_RH - 1, 5, on ? CK_TEXT : CK_PANEL));
        {   /* every row alike: its name regular, in capitals; its value bold; at the right ↵ where SEL carries it out
             * (an action, a choice), ◂▸ where ALGORITHM changes it at once (a setting, a knob), a switch
             * where it is on or off (SEL changes it too), → a submenu */
            char nm[24];
            uint32_t j;
            int now = k == LK_KNOB || (k == LK_PICK && pick_sets(lst.row[i].id));
            const int32_t gy = y + (LIST_RH - 1 - 9) / 2;   /* the glyphs, 9 high, in the row's middle */
            int32_t ne, room, w;
            {
                char nb[TXT_MAX];
                const char *rn = txt(lst.row[i].name, nb);
                for (j = 0; rn[j] && j < sizeof nm - 1u; j++)
                    nm[j] = (char)(rn[j] >= 'a' && rn[j] <= 'z' ? rn[j] - 32 : rn[j]);
            }
            nm[j] = 0;
            ne = cv_text(8, ty, &FONT_S, nm, fg);
            room = 208 - (ne + 6);
            if (*v && room > 8) {                    /* (too long bold: regular, then 15 px, then cut) */
                const felucca_font_t *vf = ui_tw(FT_B, v) <= room ? &FONT_B : ui_tw(FT_S, v) <= room ? &FONT_S
                                         : ui_tw(FT_LS, v) <= room ? &LFONT_S : &LFONT_XS;
                w = text_w(vf, v);
                text_fit(208 - (w < room ? w : room), vf != &FONT_B && vf != &FONT_S ? cap_y(y, LIST_RH - 1, vf) - 1
                                                      : ty,
                         vf, v, room, fg);
            }
            if (no)
                ;
            else if (row_opens(i))
                glyph_menu(214, gy, fg);
            else if (lst.row[i].two)
                glyph_switch(214, gy, lst.row[i].two == 2, on ? CK_BG : CK_TEXT, on ? CK_TEXT : CK_PANEL);
            else if (now)
                glyph_pick(214, gy + 1, fg);
            else
                glyph_enter(214, gy, fg);
        }
    }
    {
        int32_t all = list_span(0, lst.n - 1);
        if (all > LIST_VIS) {
            int32_t th = LIST_VIS - 2, bh = th * LIST_VIS / all, by = lst.top ? th * list_span(0, lst.top - 1) / all : 0;
            ui_r(236, 1 - oy, 4, HRC(th, 2, CK_PANEL));
            ui_r(236, 1 + by - oy, 4, HRC(bh, 2, CK_FAINT));
        }
    }
}
#if LOOM_CARD
/* ---- the card's files: a browser for a sample knob (SEL on its row in the page's SEL list; ui.c fb_*) ----
 * The folders and WAVs under /samples as the card's sorted list has them (fm1-base clib_rows): one folder at a time,
 * ".." first inside one, folders with a "/". SELECT moves, ALGORITHM a screen at a time, SEL opens a folder or takes the
 * file for the knob (loaded in the background), HOME goes up, and from /samples back to the SEL list. Rows cut in the
 * middle to fit; the one picked whole in two lines below them */
static void fb_row_name(int r, char *o, uint32_t max)
{
    o[0] = 0;
    if (cfb.up && r == 0) {
        s_cat(o, "..");
        return;
    }
    if (cfb.sfz ? ms_row_name(cfb.dir, cfb.pos[r], cfb.fold[r], o, max)
                : clib_row_name(cfb.dir, cfb.pos[r], cfb.fold[r], o, max))
        s_cat(o, "?");

}
static void fb_names(void)                           /* the rows shown and the picked one's name, when they changed */
{
    if (cfb.ctop != cfb.top) {
        for (int i = 0; i < FB_ROWS; i++)
            if (cfb.top + i < cfb.n)
                fb_row_name(cfb.top + i, cfb.name[i], FB_NAME);
        cfb.ctop = cfb.top;
    }
    if (cfb.fsel != cfb.sel) {
        if (cfb.sel < cfb.n)
            fb_row_name(cfb.sel, cfb.full, sizeof cfb.full);
        cfb.fsel = cfb.sel;
    }
}
static void fb_load(void)                            /* the folder's rows read (from the card: once a folder) */
{
    cfb.up = cfb.dir[0] != 0;
    cfb.n = (int16_t)(cfb.up + (cfb.sfz ? ms_rows(cfb.dir, cfb.pos + cfb.up, cfb.fold + cfb.up, FB_MAX - cfb.up)
                                        : clib_rows(cfb.dir, cfb.pos + cfb.up, cfb.fold + cfb.up, FB_MAX - cfb.up)));
    cfb.sel = cfb.top = 0;
    cfb.ctop = cfb.fsel = -1;
    cfb.usev = -1;
}
static void fb_scroll(void)
{
    if (cfb.sel < cfb.top)
        cfb.top = cfb.sel;
    if (cfb.sel >= cfb.top + FB_ROWS)
        cfb.top = (int16_t)(cfb.sel - FB_ROWS + 1);
}
static int fb_in_use(int r)                          /* row r: the file the knob plays now */
{
    if (r < cfb.up || cfb.fold[r])
        return 0;
    const int v = proj.trk[cfb.trk].par[cfb.p];
    if (v != cfb.usev) {                             /* (its place looked up once a value: a search on the card) */
        cfb.usev = (int16_t)v;
        cfb.use = cfb.sfz ? (int32_t)ms_pos(v) - 1 : v >= smp_factory() ? clib_pos(v - smp_factory()) : -1;
    }
    return cfb.use >= 0 && (uint32_t)cfb.use == cfb.pos[r];
}
/* s in w pixels: whole, or its start and its end with ".." between (sample names differ at their ends) */
static int32_t fb_fit(int32_t x, int32_t y, const felucca_font_t *f, const char *s, int32_t w, uint16_t c)
{
    char b[FB_NAME + 4];
    uint32_t n = 0, a, z;
    while (s[n])
        n++;
    if (text_w(f, s) <= w)
        return cv_text(x, y, f, s, c);
    z = n > 14u ? 14u : n / 2u;                       /* (the end kept: a number, the extension) */
    for (a = n - z; a > 1 || z > 5u; ) {             /* (the start shorter first; then the end, to 5) */
        if (a > 1)
            a--;
        else
            z--;
        uint32_t k = 0;
        for (uint32_t i = 0; i < a && k < sizeof b - 4u; i++)
            b[k++] = s[i];
        b[k++] = '.';
        b[k++] = '.';
        for (uint32_t i = n - z; i < n && k < sizeof b - 1u; i++)
            b[k++] = s[i];
        b[k] = 0;
        if (text_w(f, b) <= w)
            break;
    }
    return cv_text(x, y, f, b, c);
}
static void fb_paint(int32_t oy)
{
    int32_t y = 1 - oy;
    for (int i = 0; i < FB_ROWS && cfb.top + i < cfb.n; i++, y += LIST_RH) {
        const int r = cfb.top + i, on = r == cfb.sel, use = fb_in_use(r);
        const int32_t ty = cap_y(y, LIST_RH - 1, &FONT_S) - 1;
        const uint16_t fg = on ? K_BG : K_TEXT;
        char t[FB_NAME + 2];
        ui_r(0, y, 232, HRC(LIST_RH - 1, 5, on ? CK_TEXT : CK_PANEL));
        {
            char *e = s_cat(t, cfb.name[i]);
            if (r >= cfb.up && cfb.fold[r])
                s_cat(e, "/");
        }
        if (use)                                     /* (the file playing: a dot before it) */
            cv_box(4, y + LIST_RH / 2 - 3, WHR(5, 5, 2), fg);
        fb_fit(12, ty, &FONT_S, t, r >= cfb.up && cfb.fold[r] ? 196 : 212, fg);
        if (r >= cfb.up && cfb.fold[r])
            glyph_enter(212, ty + 3, fg);
    }
    if (cfb.n > FB_ROWS) {                            /* the scroll bar */
        const int32_t th = FB_ROWS * LIST_RH - 2, bh = th * FB_ROWS / cfb.n, by = th * cfb.top / cfb.n;
        ui_r(236, 1 - oy, 4, HRC(th, 2, CK_PANEL));
        ui_r(236, 1 + by - oy, 4, HRC(bh > 6 ? bh : 6, 2, CK_FAINT));
    }
    y = 1 - oy + FB_ROWS * LIST_RH + 2;              /* the picked row's whole name, in two lines */
    if (!cfb.n) {
        ui_tb(8, cap_y(1 - oy, LIST_RH - 1, &FONT_S) - 1, S_NO_WAVS_HERE, FSPEC(FT_S, AL_L, CK_DIM));
        return;
    }
    {
        const char *s = cfb.full;
        char l1[FB_NAME + 8];
        uint32_t n = 0, cut;
        while (s[n] && n < sizeof l1 - 1u) {         /* the first line: as much as fits, at a space if it can */
            l1[n] = s[n];
            l1[n + 1] = 0;
            if (ui_tw(FT_S, l1) > 238) {
                l1[n] = 0;
                break;
            }
            n++;
        }
        cut = n;
        if (s[n]) {
            uint32_t k = n;
            while (k > n / 2 && s[k] != ' ' && s[k - 1] != '_' && s[k - 1] != '-')
                k--;
            if (s[k] == ' ' || s[k - 1] == '_' || s[k - 1] == '-')   /* (at a space, or after _ or -) */
                cut = k, l1[k] = 0;
        }
        ui_t(1, y, l1, FSPEC(FT_S, AL_L, CK_DIM));
        if (s[cut]) {
            const char *rest = s + cut + (s[cut] == ' ');
            fb_fit(1, y + LIST_RH - 2, &FONT_S, rest, 238, K_DIM);
        }
    }
}
static int list_row_sample(int r)
{
    if (lst.row[r].kind != LK_KNOB || is_aux(sel_trk()))
        return 0;
    const int p = tp_page_param(lst.row[r].id >> 2, lst.row[r].id & 3, sel_trk());
    return p >= 0 && (tp_info_par(p, proj.trk[sel_trk()].par)->kind == PK_SAMPLE ||
                      tp_info_par(p, proj.trk[sel_trk()].par)->kind == PK_INST);
}
static __attribute__((noinline)) void draw_fb(void)
{
    uint32_t h = hash_tag2(0x46u, (uint32_t)cfb.sel | (uint32_t)cfb.top << 16);
    fb_names();
    h = hash_s(hash_u(h, (uint32_t)cfb.n), cfb.dir);
    h = hash_u(h, (uint32_t)proj.trk[cfb.trk].par[cfb.p] | (uint32_t)(cfb.usev < 0) << 8);   /* (a pick: drawn
                                                     * again, the row in use found again) */
    ui.sig[2] = ui.sig[3] = 0;
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    for (int32_t y0 = 0; y0 < LIST_H; y0 += CV_ROWS) {
        const int32_t hb = LIST_H - y0 < CV_ROWS ? LIST_H - y0 : CV_ROWS;
        cv_begin(240, (uint32_t)hb, K_BG);
        fb_paint(y0);
        cv_blit(0, (uint32_t)(LIST_Y + y0));
    }
}
#endif
static __attribute__((noinline)) void draw_list(void)
{
    uint32_t h = hash_tag2(0x4Cu, lst.sel | (uint32_t)lst.top << 8), i;
    const int was = lst.sel < lst.n && !lst.bt, kind = lst.row[lst.sel].kind, id = lst.row[lst.sel].id;
    list_build();
    if (was && lst.sel < lst.n && (lst.row[lst.sel].kind != kind || lst.row[lst.sel].id != id))
        for (i = 0; i < lst.n; i++)                  /* a row came or went above it (KIT's audition loaded a kit
                                                      * with a sample on the drum shown): the same row again
                                                      * (not Bluetooth's: a device found takes the place) */
            if (lst.row[i].kind == kind && lst.row[i].id == id) {
                lst.sel = (uint8_t)i;
                break;
            }
    h = hash_u(h, lst.n);
    for (i = 0; i < lst.n; i++) {
        h = hash_u(h, lst.row[i].kind | (uint32_t)lst.row[i].id << 4);
        h = hash_s(h, lst.row[i].name);
        h = hash_s(h, list_value(i));
    }
    ui.sig[2] = ui.sig[3] = 0;
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    {                                            /* in bands of the canvas's rows at most, split between rows */
        int32_t y0 = 0, i = lst.top;
        while (y0 < LIST_H) {
            int32_t hb = y0 ? 0 : 1, hb0 = hb;
            while (i < lst.n && hb + list_rh(i) <= CV_ROWS && y0 + hb + list_rh(i) <= LIST_VIS + 1)
                hb += list_rh(i++);
            if (hb == hb0)                       /* (no more rows here: the rest, plain) */
                hb = LIST_H - y0 < CV_ROWS ? LIST_H - y0 : CV_ROWS;
            cv_begin(240, (uint32_t)hb, K_BG);
            list_paint(y0);
            cv_blit(0, (uint32_t)(LIST_Y + y0));
            y0 += hb;
        }
    }
}

/* ------------------------------------------------------- the pages --- */
/* the main band in strips (strip_begin): draw_page calls the page once a strip, main_r0 the strip's first row. The
 * first call decides (its hash), the later ones draw on: a page's own state moves on its first call only (main_r0 0) */
#define main_r0 (ui.mr0)
#define main_drawn (ui.mdr)
static int begin_main(uint32_t h)
{
    if (!main_r0) {
        if (h == ui.sig[1])
            return 0;
        ui.sig[1] = h;
        main_drawn = 1;
    }
    strip_begin(MAIN_H, main_r0, K_BG);
    return 1;
}
static void main_blit(void)
{
    /* Main strips are full width or cropped from the left on the drum Grid. */
    cv_blit(240u - cv_w, (uint32_t)(MAIN_Y + main_r0));
}
static uint32_t hash_pat(uint32_t h, const tpat_t *p)
{
    const uint32_t *w = (const uint32_t *)(const void *)p;
    for (uint32_t i = 0; i < sizeof *p / 4u; i++)
        h = hash_u(h, w[i]);
    return h;
}

/* Arrange: eleven rows (the tracks), each its pattern and a playhead, mutes dimmed; the scene big at the right */
#define AR_MH 7                                      /* Arrange's track meters: pixels tall */
/* Arrange in large type: the ten sequenced tracks in two rows of five cells, each its number on its ink (faint:
 * muted), its pattern, "mute" or the sounds the scene mutes, its meter at the right, and at the foot its pattern's
 * bar (the loop bright, the place playing) */
static void arrange_large(const int *mh, const int *amh)
{
    for (int tr = 0; tr < NSEQT; tr++) {
        int32_t cw = 44, ch = 40, x = (tr % 5) * (cw + 5), y = 2 + (tr / 5) * (ch + 4);
        const int none = pat_none(tr);
        int muted = seq.mute >> tr & 1u, pt = seq.ppat[tr] % NPATT, len = none ? 0 : tp_len(tpat(tr)), pos = eng_step[tr];
        int m = tr < NTRK ? mh[tr] : amh[tr - NTRK];
        uint16_t ink = muted || none ? K_FAINT : trk_ink(tr);
        char nm[8], t[12];
        const felucca_font_t *pf;
        ui_r(x, y, cw, HRC(ch, 4, CK_PANEL));
        if (tr == sel_trk())
            ui_fr(x, y, cw, HFR(ch, 4, CK_SEL, CK_PANEL));
        nm[0] = 0;
        if (tr < NTRK)
            num_s((uint32_t)tr + 1u, nm);
        else
            s_cat(nm, tr == AUX_BRAIN ? T(CO) : T(TH));
        cv_box(x + 3, y + 3, WHR(20, 17, 4), ink);
        ui_t(x + 13, y + 3, nm, FCAP(FT_LS, AL_C, CK_BG, 17));
        if (none)
            s_cat(t, "-");
        else
            s_num(t, "P", (uint32_t)pt + 1u);
        pf = ui_tw(FT_XS, t) <= cw - 28 ? &FONT_XS : &LFONT_S;
        text_c(x + 33, cap_y(y + 3, 17, pf), pf, t, muted || none ? K_FAINT : K_TEXT);
        if (muted && !none)
            ui_t(x + 4, y + 20, T(mute), FSPEC(FT_LXS, AL_L, CK_DIM));
        else if (!none && tr < NTRK && kit_slot(tr) >= 0 && seq.kmute[kit_slot(tr)]) {
            s_num_s(t, (uint32_t)__builtin_popcount(seq.kmute[kit_slot(tr)]), T(_off));
            ui_t(x + 4, y + 20, t, FSPEC(FT_LXS, AL_L, CK_DIM));
        }
        if (m > 0)                                   /* its meter: a bar up the cell's right, under the pattern */
            cv_rect(x + cw - 6, y + 34 - 10 * m / AR_MH, 3, 10 * m / AR_MH, ink);
        if (len > 0 && len <= NSTEP) {                /* the pattern's bar: its length of 64 steps, the loop bright */
            int lf, le;
            int32_t bw = (cw - 8) * len / NSTEP, bx = x + 4, by = y + ch - 5;
            pat_loop(tpat(tr), &lf, &le);
            ui_r(bx, by, cw - 8, HRC(2, 0, CK_PANEL2));
            ui_r(bx, by, bw, HRC(2, 0, CK_LINE));
            cv_rect(bx + bw * lf / len, by, bw * le / len - bw * lf / len, 2, muted ? K_FAINT : trk_tint(tr));
            if (playing() && !muted)
                cv_round(bx + (lf == 0 && le == len ? (cw - 10) * (pos % len) / (len > 1 ? len - 1 : 1)
                                                    : (bw - 3) * (pos % len) / (len > 1 ? len - 1 : 1)),
                         by - 2, 3, 6, 1, trk_ink(tr));
        }
    }
}
static void draw_arrange(int trk)
{
    static float a_db[NTRK];
    static uint32_t a_last;
    int sc = cur_scene(), cue = seq.cue, left = seq_cue_left(&seq), mh[NTRK];
    uint32_t now = plat_ms(), dt = now - a_last;
    uint32_t h = hash_tag2(0xA0u, (uint32_t)sc | (uint32_t)cue << 8 | (uint32_t)playing() << 16 |
                                          (uint32_t)trk << 20 | (uint32_t)seq.cue_end << 26 |
                                          (uint32_t)ui.scene_pg << 25);
    h = hash_u(h, (uint32_t)(left + 1) | (uint32_t)meter_of(pats.song.meter) << 16);
    for (int k = 0; k < NKITM; k++)
        h = hash_u(h, seq.kmute[k]);
    a_last = now;
    for (int t = 0; t < NTRK; t++) {             /* each track's meter: what it plays now (Mix's fall; the header's
                                                  * range, -45 to -9 dB: activity more than level) */
        float db = lin_db((float)ui_peak[t] * (1.0f / 16383.5f));
        a_db[t] = dt > 250u ? db : fm_maxf(db, a_db[t] - (float)dt * 0.024f);
        mh[t] = (int)fm_clampf((a_db[t] + 45.0f) * (AR_MH / 36.0f) + 0.5f, 0.0f, (float)AR_MH);
        h = hash_u(h, (uint32_t)mh[t]);
    }
    int amh[2];                                   /* COND and THROW make no sound: a step of theirs playing lights it */
    for (int a = 0; a < 2; a++) {
        const tpat_t *tp = tpat(NTRK + a);
        amh[a] = playing() && !step_empty(pst(tp, eng_step[NTRK + a] % NSTEP)) ? AR_MH : 0;
        h = hash_u(h, (uint32_t)amh[a] << 4 | (uint32_t)a);
    }
    char t[16];
    for (int tr = 0; tr < NSEQT; tr++)                 /* "-" can leave the sequencer's pattern index at P1 */
        h = hash_u(hash_u(h, (uint32_t)seq.ppat[tr] | (uint32_t)pat_none(tr) << 7 | (uint32_t)eng_step[tr] << 8 |
                                 (uint32_t)(seq.mute >> tr & 1u) << 16),
                   (uint32_t)tp_len(tpat(tr)) | (uint32_t)tpat(tr)->lstart << 16 | (uint32_t)tpat(tr)->lend << 24);
    for (int i = 0; i < NSCENE; i++)
        h = hash_u(h, pats.scene[i].used);
    h = hash_u(h, (uint32_t)pats.scene_mod[sc] | (uint32_t)seq.mod_pos << 8 | (uint32_t)seq.mod_pat << 16 |
                      (uint32_t)mod_sel() << 24 | (uint32_t)(seq.mute >> MOD_BIT & 1u) << 25);
    if (!begin_main(h))
        return;
    if (LARGE) {                                     /* large type: the tracks as cells (the scenes: the tag) */
        arrange_large(mh, amh);
        return;
    }
    for (int tr = 0; tr < NTRK; tr++) {
        int32_t y = 2 + tr * 12;
        const int none = pat_none(tr);
        int muted = (seq.mute >> tr & 1u) || none, pt = seq.ppat[tr] % NPATT, len = tp_len(tpat(tr)), pos = eng_step[tr];
        char nm[8];
        s_num(nm, "T", (uint32_t)tr + 1u);
        const int sel = tr == trk && !mod_sel();   /* the track picked: its name and pattern on its color (#114) */
        const uint16_t tk = muted ? K_FAINT : trk_ink(tr), tc = sel ? K_BG : tk;
        if (sel)
            cv_box(5, y - 1, WHR(39, 11, 3), muted ? K_DIM : tk);
        text_c(13, y - 3, &FONT_XS, nm, tc);
        if (mh[tr] > 0)                              /* (its meter, at the left of its number) */
            cv_rect(0, y + 5 - mh[tr], 3, mh[tr], muted ? K_FAINT : trk_ink(tr));
        if (none)
            s_cat(t, "-");
        else
            s_num(t, "P", (uint32_t)pt + 1u);
        text_c(33, y - 3, &FONT_XS, t, tc);
        ui_r(48, y + 3, 92, HRC(2, 0, CK_PANEL2));         /* (92 px: "mute" fits before the rule at 176) */
        int lf, le, bw = 92 * len / NSTEP;
        pat_loop(tpat(tr), &lf, &le);
        if (len > 0 && len <= NSTEP) {
            if (lf == 0 && le == len)
                cv_rect(48, y + 3, bw, 2, muted ? K_LINE : trk_tint(tr));
            else {                                   /* a cropped loop: bright inside, the rest of the pattern dim */
                ui_r(48, y + 3, bw, HRC(2, 0, CK_LINE));
                cv_rect(48 + bw * lf / len, y + 2, bw * le / len - bw * lf / len, 4, muted ? K_FAINT : trk_tint(tr));
            }
        }
        if (playing() && !muted && len > 0) {
            if (lf == 0 && le == len)
                cv_box(48 + 90 * (pos % len) / (len > 1 ? len - 1 : 1), y + 1, WHR(3, 6, 1), trk_ink(tr));
            else                                     /* (inside the loop, repeating) */
                cv_box(48 + (bw - 3) * (pos % len) / (len > 1 ? len - 1 : 1), y + 1, WHR(3, 6, 1), trk_ink(tr));
        }
        if (muted && !none)                          /* ("-": not a mute, the track stopped) */
            ui_t(144, y - 5, T(mute), FSPEC(FT_XS, AL_L, CK_DIM));   /* (centred on its row's line) */
        else if (kit_slot(tr) >= 0 && seq.kmute[kit_slot(tr)]) {   /* its sounds the scene mutes: how many */
            char ko[12];
            s_num_s(ko, (uint32_t)__builtin_popcount(seq.kmute[kit_slot(tr)]), T(_off));
            ui_t(144, y - 5, ko, FSPEC(FT_XS, AL_L, CK_DIM));
        }
    }
    for (int i = 0; i < 3; i++) {                    /* COND, THROW and the MOD track, side by side under them */
        const int mod = i == 2, tr = NTRK + i, m = pats.scene_mod[sc] % (NPATT + 1);
        const int none = mod ? !m : pat_none(tr), muted = seq.mute >> (mod ? MOD_BIT : tr) & 1u;
        const int len = none ? 0 : mod ? md_len(&pats.mod[m - 1]) : tp_len(tpat(tr));
        const int sel = mod ? mod_sel() : tr == trk && !mod_sel();
        const int32_t x = 5 + i * 56, y = 103;
        const uint16_t tk = muted || none ? K_FAINT : theme->aux, tc = sel ? K_BG : tk;
        if (sel)
            cv_box(x, y - 1, WHR(39, 11, 3), muted || none ? K_DIM : tk);
        text_c(x + 8, y - 3, &FONT_XS, mod ? T(MD) : i ? T(TH) : T(CO), tc);
        if (none)
            s_cat(t, "-");
        else
            s_num(t, "P", (uint32_t)(mod ? m : seq.ppat[tr] % NPATT + 1));
        text_c(x + 28, y - 3, &FONT_XS, t, tc);
        if (!mod && amh[i] > 0)
            cv_box(x - 5, y + 5 - AR_MH, WHR(3, AR_MH, 0), tk);
        if (muted && !none)                          /* (no room for "mute": struck through) */
            ui_r(x + 2, y + 4, 35, HRC(1, 0, sel ? CK_BG : CK_DIM));
        ui_r(x, y + 13, 39, HRC(2, 0, CK_PANEL2));
        if (len > 0) {                               /* the pattern across the cell, its loop bright, its step */
            int lf = 0, le = len, pos = mod ? seq.mod_pos : eng_step[tr];
            if (!mod)
                pat_loop(tpat(tr), &lf, &le);
            cv_rect(x + 39 * lf / len, y + 13, 39 * le / len - 39 * lf / len, 2, muted ? K_LINE : ink_mix(tk, theme->tint));
            if (playing() && !muted && (!mod || seq.mod_pat == m - 1))
                cv_box(x + 36 * (pos % len) / (len > 1 ? len - 1 : 1), y + 12, WHR(3, 4, 1), tk);
        }
    }
    ui_r(176, 4, 1, HRC(112, 0, CK_LINE));
    ui_tb(212, 8, cue == 0xFF || cue == sc ? S_SCENE_2 : scene_at_name(seq.cue_end + 1), FSPEC(FT_XS, AL_C, CK_DIM));
    num_s((uint32_t)sc + 1u, t);
    ui_t(212, 24, t, FSPEC(FT_L, AL_C, playing() ? CK_NOW : CK_TEXT));
    if (cue != 0xFF && cue != sc) {
        num_s((uint32_t)cue + 1u, t);
        ui_t(212, 62, t, FSPEC(FT_B, AL_C, CK_TEXT));
        if (left >= 0) {                         /* when it comes: the beats left, a bar counting down */
            int span = seq.cue_end == 1 ? (int)seq.bar_len : seq_bar_six(&pats) * (seq.cue_end ? seq.cue_end : 1), beats = (left + 4) / 4;
            s_num_s(s_cat(t, T(in_)), (uint32_t)beats, beats == 1 ? T(_beat) : T(_beats));
            ui_t(212, 74, t, FSPEC(FT_XS, AL_C, CK_DIM));
            ui_r(188, 87, 48, HRC(2, 0, CK_PANEL2));
            ui_r(188, 87, 48 * (left + 1) / (span > 0 ? span : 16), HRC(2, 0, CK_NOW));
        }
    } else if (meter_of(pats.song.meter) != MET_44)   /* (its time signature, 4/4 not said) */
        ui_t(212, 62, METER_NAME[meter_of(pats.song.meter)], FSPEC(FT_XS, AL_C, CK_DIM));
    for (int i = 0; i < NSCENE; i++) {               /* the 32 scenes, the white keys' page marked at its left */
        int32_t x = 185 + (i % 8) * 7, y = 92 + (i / 8) * 7;
        ui_r(x, y, 5, HRC(5, 1, pats.scene[i].used ? (i == sc ? CK_NOW : CK_DIM) : CK_LINE));
        if (i == cue && cue != sc)
            ui_fr(x, y, 5, HFR(5, 1, CK_TEXT, CK_BG));
    }
    ui_r(181, 92 + ui.scene_pg * 14, 2, HRC(12, 0, CK_DIM));
}

static void draw_song(void)
{
    const song_t *sg = &pats.song;
    int cur = ui.name_slot <= sg->len ? ui.name_slot : sg->len, top = (cur / 16) * 16, pp = seq.song_pos;
    uint32_t h = hash_tag2(0x50u, (uint32_t)cur | (uint32_t)sg->len << 8 | (uint32_t)sg->loop << 16 |
                                          (uint32_t)(seq.song_on && playing() ? pp + 1 : 0) << 20);
    char t[24];
    int32_t fill = 0;                                /* the playing slot's way through, 0..48 px: its bars and the bar's sixteenths */
    if (seq.song_on && playing() && pp < sg->len) {
        int reps = sg->slot[pp].rep ? sg->slot[pp].rep : 1, left = seq.song_rep ? seq.song_rep : 1;
        const int32_t bar = (int32_t)seq_bar_six(&pats);
        int32_t six = (int32_t)(reps - (left > reps ? reps : left)) * bar + (int32_t)seq.bar16;
        fill = six * 48 / (reps * bar);
    }
    h = hash_u(h, (uint32_t)fill | (uint32_t)ui.scene_pg << 16 | (uint32_t)(seq.cl_on && playing()) << 24 |
                      (uint32_t)seq.cl_slot << 25);
    for (int i = top; i < top + 16 && i < sg->len; i++)
        h = hash_u(h, sg->slot[i].scene | (uint32_t)sg->slot[i].rep << 8 | (uint32_t)sg->slot[i].rise << 16 | (uint32_t)slot_cut(&sg->slot[i]) << 18);
    if (!begin_main(h))
        return;
    if (!sg->len) {
        ui_tb(120, LY(40, 18), S_NO_SCENES_IN_THE_SONG_YET, FSPEC(FT_B, AL_C, CK_TEXT));
        ui_tb(120, LY(62, 48), ui.scene_pg ? S_PRESS_A_WHITE_KEY_TO_ADD_SCENE_17_32 : S_PRESS_A_WHITE_KEY_TO_ADD_SCENE_1_16, FSPEC(FT_S_CAP, AL_C, CK_DIM));
        return;
    }
    const int32_t y0 = LY(6, 2), ch = LY(22, 20), cp = LY(27, 22);   /* (four rows in either band) */
    for (int i = top; i < top + 16 && i <= sg->len; i++) {
        int32_t x = (i - top) % 4 * 61, y = y0 + (i - top) / 4 * cp, nx;
        int on = seq.song_on && playing() && i == pp;
        if (i == sg->len) {
            ui_fr(x, y, 56, HFR(ch, 5, i == cur ? CK_SEL : CK_LINE, CK_BG));
            ui_t(x + 28, y + 3, sg->loop ? T(loop) : T(stop), FSPEC(FT_LXS, AL_C, CK_DIM));
            continue;
        }
        ui_r(x, y, 56, HRC(ch, 5, on || i == cur ? (i == cur ? CK_SEL : CK_NOW) : CK_PANEL));
        if (on || i == cur)                          /* (the frame: the playing one's ink, the picked one's) */
            ui_r(x + 2, y + 2, 52, HRC(ch - 4, 4, CK_PANEL));
        if (on) {                                    /* playing: a bar along its foot fills as it plays, to the step */
            ui_r(x + 6, y + ch - 5, 44, HRC(3, 0, CK_PANEL2));
            if (fill > 0)
                ui_r(x + 6, y + ch - 5, fill * 44 / 48, HRC(3, 0, CK_NOW));
        }
        s_num(t, "S", (uint32_t)sg->slot[i].scene + 1u);
        ui_t(x + 6, y, t, FCAP(FT_B, AL_L, CK_TEXT, ch));
        nx = 6 + ui_tw(FT_B, t);
        if (sg->slot[i].rise)                        /* a riser at its end: a wedge at its right edge, inside */
            for (int c = 0; c < 5; c++)
                ui_r(x + 47 + c, y + ch / 2 + 3 - c * 2, 1, HRC(c * 2 + 2, 0, CK_NOW));
        else if (slot_cut(&sg->slot[i]))             /* a cut there: two bars, a pause */
            for (int c = 0; c < 2; c++)
                ui_r(x + 47 + c * 3, y + ch / 2 - 4, 2, HRC(8, 0, CK_NOW));
        {                                            /* its bars (the BARS knob names them), room at their right for the
                                                      * mark; large type: left out where they don't fit beside the scene */
            const int ex = LARGE && !slot_ending(&sg->slot[i]) ? 51 : 44;
            num_s((uint32_t)sg->slot[i].rep, t);
            if (!LARGE || nx + ui_tw(FT_XS, t) <= ex)
                ui_t(x + ex, y, t, FCAP(FT_XS, AL_R, on ? CK_TEXT : CK_DIM, ch));
        }
    }
    if (sg->len >= 16) {
        s_num(s_num(t, T(slots_), (uint32_t)top + 1u), T(_to_), (uint32_t)sg->len);
        ui_t(239, 109, t, FSPEC(FT_XS, AL_R, CK_DIM));
    }
    if (seq.cl_on && playing() && seq.cl_slot < sg->len) {   /* a change looping (SEQ + PLAY): into which slot, under
                                                              * the slots shown (four rows: no room, the header said it) */
        int rows = ((sg->len - top < 16 ? sg->len - top : 15) / 4) + 1;
        int32_t y = (int32_t)MAIN_H - (int32_t)FONT_XS.h;
        if (y >= y0 + (rows - 1) * cp + ch + 2) {
            bpe_cat_num(t, S_LOOPING_INTO_SLOT, (uint32_t)seq.cl_slot + 1u);
            ui_t(1, y, t, FSPEC(FT_XS, AL_L, CK_NOW));
        }
    }
}

/* Steps: what a press writes and the bars' squares, then the bar's 16 cells */
#define ST_X 1
#define ST_CW 30
/* large type: the sound and the bars on the tag (tag_steps), the cells shorter and their rows closer (today's faces) */
#define ST_Y (LARGE ? 2 : 22)
#define ST_CH 48
#define ST_TW (ST_CW - 8)   /* a cell's line: at most this wide, clear of a held cell's two-pixel frame */
#define ST_MID ((ST_CW - 2) / 2)   /* a line's centre */
#define ST_NUM 0            /* the rows' text y in a cell (ink 3-11, 13-21, 23-31, 33-41; large type: no number, the
                             * lines at 15 px from 4 and 17, the marks from 31) */
#define ST_L1 (LARGE ? 11 : 10)
#define ST_L2 (LARGE ? 23 : 20)
#define ST_MK 30
#define ST_TICK (LARGE ? 29 : 26)  /* a kit's ticks' row */
/* a cell's line: 15 px in large type when it fits the cell (26 px: no number now), else today's */
static uint32_t st_ft(const char *s) { return LARGE && ui_tw(FT_LS, s) <= 26 ? FT_LS : FT_XS; }
/* a cell's text: its notes or chord, the shown drum sound, a throw track's effect (draw_steps) */
static int step_on(const step_t *st, int trk)       /* the cell is "on" for the sound shown (drums) or any note */
{
    if (is_drum(trk))
        return kit_has(st, ui.dsound + 1);
    return !step_empty(st);
}
/* a chord from its notes (3 or more): its quality (CQ_*; 0 = none) and its root's pitch class. The root is the
 * lowest note when its intervals match, else the next pitch in order (C E G A is C6, A C E G Am7). A cell names it
 * in full when that fits ("C", "Am", "G7", "Dm7", "Bdim7"), else by the short form ("CM7", "C+", "Co", "Ds2"):
 * draw_steps; the chord editor and the strum player name it in full (chord_name) */
NAMES(CH_SUF, CQ_N - 1, "", "m", "7", "maj7", "m7", "dim", "aug", "sus2", "sus4", "dim7",
                        "m7b5", "6", "m6", "add9", "madd9", "7sus4", "mMaj7", "5", "9", "m9");
NAMES(CH_SHORT, CQ_N - 1, "", "m", "7", "M7", "m7", "o", "+", "s2", "s4", "o7",
                          "m7b5", "6", "m6", "add9", "madd9", "7s4", "mM7", "5", "9", "m9");
static int chord_shape(const uint8_t *notes, int n, int *root)
{
    int sh;
    if (n < 3)                                       /* C and G stay two pitches: "C5" would read as a note */
        return 0;
    sh = chord_find(notes, n, root);
    return chord_full(sh) ? sh : 0;                  /* a fifth, even doubled, stays pitches; 9 and m9 are named */
}
/* a held chord's knob name ("m9", "dim7"): the same shapes, quality alone; 0 none */
static const char *chord_shape_name(const uint8_t *notes, int n)
{
    int root = 0, sh = chord_find(notes, n, &root);
    return !sh ? 0 : sh == CQ_MAJ ? "maj" : nm_at(CH_SUF, sh - 1);
}
/* a chord's name ("Cm7", "Bdim7") after "chord: " and before its notes, or nothing when its notes make no shape */
static char *chord_name(const uint8_t *notes, int n, char *e)
{
    int root = 0, sh = chord_shape(notes, n, &root);
    return sh ? s_cat2(s_cat(e, nm_at(NOTE_NAME, root)), nm_at(CH_SUF, sh - 1), "  ") : e;
}
/* whole note names after what is already in t; leftover notes as " +N" out of nall. Fits maxw in font ft and cap-1 bytes */
static void chord_notes(char *t, const uint8_t *notes, int nn, int nall, uint32_t ft, int32_t maxw, int cap)
{
    char *e = t, *mark, *more;
    int i, shown = 0;
    if (nn < 1)
        return;
    if (cap > 64)
        cap = 64;
    while (*e)
        e++;
    for (i = 0; i < nn; i++) {
        mark = e;
        if (shown)
            e = s_cat(e, " ");
        e = note_name(notes[i], e);
        more = e;
        if (nall - (shown + 1)) {
            e = s_cat(e, " +");
            e = num_s((uint32_t)(nall - (shown + 1)), e);
        }
        if (ui_tw(ft, t) > maxw || e - t >= cap - 1) {
            *mark = 0;
            e = mark;                                /* leftover count is written here, not past the cut */
            break;
        }
        *more = 0;
        e = more;
        shown++;
    }
    if (shown < nall) {
        e = s_cat(e, " +");
        num_s((uint32_t)(nall - shown), e);
        while (shown && (ui_tw(ft, t) > maxw || (int)s_len(t) >= cap)) {
            shown--;                                 /* drop the last whole note and count it in +N */
            e = t;
            while (*e)
                e++;
            while (e > t && e[-1] != ' ')
                e--;
            if (e > t)
                e--;
            *e = 0;
            e = s_cat(e, " +");
            num_s((uint32_t)(nall - shown), e);
        }
    }
}
/* COND's headline names a chord unless it is the scene's home triad. 0: that scale has no major or minor home */
static const uint8_t HOME_SH[NBS] = {CQ_MAJ, CQ_MIN, CQ_MIN, CQ_MAJ, CQ_MAJ, CQ_MIN, CQ_MIN, 0, 0, 0};
static int brain_headline_shape(const uint8_t *nt, int n, int *root)
{
    int sh = chord_shape(nt, n, root);
    return sh && *root == seq.brain_key % 12 && sh == HOME_SH[seq.brain_scale % NBS] ? 0 : sh;
}
static void cell_note(int n, char *b)               /* a note's name in a cell; the octave -1's "C#-1" too wide: "C#" */
{
    note_name(n, b);
    if (ui_tw(FT_XS, b) > ST_TW)
        b[b[1] == '#' || b[1] == 'b' ? 2 : 1] = 0;
}
/* quarter steps drawn as a length bar on Steps (0: none). Stretched notes (> 1 step) and sub-step fractional
 * synth notes (< 1 step) always show; a held 1-step explicit note also shows so turning LENGTH stays continuous */
static int step_bar_q(const step_t *st, int drum, int held)
{
    int q;
    if (step_empty(st) || !st->len)
        return 0;
    q = step_len_q(st->len);
    return q > 4 || (!drum && q < 4) || (held && q == 4) ? q : 0;
}
/* draw either the non-held (held_pass=0, behind cell text/marks) or held (held_pass=1, solid white on top)
 * stacked fractional step length bars for the bar currently shown on Steps */
static void draw_step_bars(const tpat_t *tp, int drum, const uint8_t *lane, int plen, int b0, int held_pass)
{
    for (int s0 = 0; s0 < plen; s0++) {
        const int h0 = s0 >= b0 && s0 < b0 + 16 && (ui.held >> (s0 - b0) & 1u);
        int q, c, rem, ln;
        if (lane[s0] == 0xFFu || h0 != held_pass)
            continue;
        q = step_bar_q(pst(tp, s0), drum, h0);
        if (q > plen * 4)
            q = plen * 4;
        c = (q + 3) / 4;
        rem = ((q - 1) & 3) + 1;
        ln = lane[s0];
        for (int k = 0; k < c; k++) {
            const int sj = (s0 + k) % plen, j = sj - b0, last = k == c - 1;
            const int to_next = !last && (j == 15 || sj == plen - 1);
            const int from_prev = k > 0 && (j == 0 || sj == 0);
            const int start_row = k == 0 || j % 8 == 0 || sj == 0;
            const int end_row = last || j % 8 == 7 || sj == plen - 1;
            int32_t x, y, x0, x1;
            if (j < 0 || j > 15)
                continue;
            x = ST_X + (j % 8) * ST_CW;
            y = ST_Y + (j / 8) * (ST_CH + 4) + ST_CH - 4 - ln * 4;
            x0 = k == 0 ? x + 3 : start_row ? x + 1 : x - 2;
            if (last)
                x1 = c == 1 ? x + 3 + ((ST_CW - 8) * rem + 2) / 4 : x + (ST_CW - 5) * rem / 4;
            else
                x1 = end_row ? x + ST_CW - 5 : x + ST_CW;
            ui_r(x0, y, x1 - x0, HRC(2, 0, h0 ? CK_SEL : CK_DIM));
            if (to_next)                             /* it goes on: past the bar, or round to the start */
                for (int a = 0; a < 3; a++)
                    ui_r(x + ST_CW - 5 + a, y - 2 + a, 1, HRC(6 - 2 * a, 0, h0 ? CK_SEL : CK_TEXT));
            if (from_prev)                           /* it came from another bar (or round from the end) */
                for (int a = 0; a < 3; a++)
                    ui_r(x + a, y - 2 + a, 1, HRC(6 - 2 * a, 0, h0 ? CK_SEL : CK_TEXT));
        }
    }
}
/* WEAVE's Steps: the bar of its pattern, each step the tracks it weaves (names; more: "+n") and how long (the bar) */
static void draw_weave_steps(void)
{
    const wvpat_t *wp = &pats.weave[pats.scene[cur_scene()].weave % NPATT];
    int len = wp->len < 1 ? 16 : wp->len, pos = playing() ? (int)((seq.step_tick + (uint32_t)len - 1u) % (uint32_t)len) : -1;
    uint32_t h = hash_tag2(0x5Bu, (uint32_t)ui.bar | (uint32_t)(pos + 1) << 4 | (uint32_t)ui.wv_step << 12 |
                                          (uint32_t)len << 20 | (uint32_t)pats.scene[cur_scene()].weave << 27);
    char t[24];
    for (int i = 0; i < WV_NSTEP; i++)
        h = hash_u(h, wv_mask(&wp->st[i]) | (uint32_t)wp->st[i].len << 16);
    if (!begin_main(h))
        return;
    bpe_cat_num(t, S_WEAVE_P, (uint32_t)pats.scene[cur_scene()].weave % NPATT + 1u);
    if (!LARGE)                           /* (large type: the cells from the top; the knob says the pattern) */
        ui_t(1, 0, t, FSPEC(FT_XS, AL_L, CK_TEXT));
    for (int i = 0; i < 16; i++) {
        int s = ui.bar % NBAR * 16 + i, in = s < len;   /* (its 64 steps: the bar of the four) */
        const wv_step_t *w = &wp->st[s];
        uint32_t m = wv_mask(w);
        int32_t x = ST_X + (i % 8) * ST_CW, y = ST_Y + (i / 8) * (ST_CH + 4);
        uint32_t bg = !in ? CK_BG : s == pos ? CK_NOW : m ? CK_PANEL2 : CK_PANEL;
        char n[4];
        ui_r(x, y, ST_CW - 2, HRC(ST_CH, 4, bg));
        if (s == ui.wv_step)
            ui_fr(x, y, ST_CW - 2, HFR(ST_CH, 4, CK_SEL, bg));
        num_s((uint32_t)s + 1u, n);
        ui_t(x + 4, y + ST_NUM, n, FSPEC(FT_XS, AL_L, bg == CK_NOW ? CK_BG : CK_DIM));
        if (m) {                                     /* the first track woven, and how many more */
            int first = __builtin_ctz(m), more = __builtin_popcount(m) - 1;
            ui_t(x + ST_MID, y + ST_L1, first < NTRK ? nm_at(TRACK_NAME, first) : first == AUX_BRAIN ? T(CO) : T(TH), FSPEC(FT_XS, AL_C, bg == CK_NOW ? CK_BG : CK_TEXT));
            if (more > 0) {
                s_num(t, "+", (uint32_t)more);
                ui_t(x + ST_MID, y + ST_L2, t, FSPEC(FT_XS, AL_C, bg == CK_NOW ? CK_BG : CK_DIM));
            }
        }
    }
    for (int i = 0; i < 16; i++) {                   /* the lengths, over the cells: a bar from each step on */
        const wv_step_t *w = &wp->st[ui.bar * 16 + i];
        int32_t y = ST_Y + (i / 8) * (ST_CH + 4);
        if (!wv_mask(w) || ui.bar * 16 + i >= len)
            continue;
        for (int j = 0; j < (w->len ? w->len : 1) && i + j < 16 && (i + j) / 8 == i / 8; j++)
            ui_r(ST_X + ((i + j) % 8) * ST_CW + (j ? 0 : 3), y + ST_CH - 4, ST_CW - (j ? 0 : 3) - (j + 1 == (w->len ? w->len : 1) ? 3 : 0), HRC(2, 0, CK_NOW));
    }
}
/* the Steps page's head: an instrument's name (nm) and what a step takes (t: its sound, or the notes held); an aux
 * track's in t alone ("fx: ...", "chord: ...") */
static void steps_head(int trk, char *nm, char *t)
{
    char *e = t;
    nm[0] = t[0] = 0;
    if (!is_aux(trk)) {
        for (int i = 0; i < NAME_LEN; i++)
            nm[i] = proj.trk[trk].name[i];
        nm[NAME_LEN] = 0;
        if (!nm[0])
            s_cat(nm, nm_at(EG_NAME, proj.trk[trk].par[TP_ENGINE] % NENGINE));
        if (is_drum(trk)) {
            e = s_cat(t, nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND));
            if (shown_own(trk))                       /* (its own length) */
                s_num(e, " ", (uint32_t)shown_own(trk));
            return;
        }
    } else if (trk == AUX_PUNCH) {
        e = s_cat(t, "fx: ");
        if (ui.rem_fx && PX_VALID(ui.rem_fx - 1))
        {
            e = s_cat(e, nm_at(PUNCH_NAME, (ui.rem_fx - 1) & 15));
            if (ui.px_mode & PXB_ON)
                s_cat(e, " (both)");
            else
                bpe_cat(e, ui.rem_fx - 1 >= PX_MEL ? S_MELODIC : S_DRUMS);
        }
        else
            bpe_cat(e, S_PLAY_A_KEY_ON_EDIT_FIRST);
        return;
    } else
        e = bpe_cat(t, S_CHORD);
    for (int i = 0; i < ui.nrem && i < SN && (is_aux(trk) || pl_type(trk) != PL_RAND); i++) {   /* (the random
                                                     * player: no notes held for its steps) */
        if (i)
            e = s_cat(e, " ");
        e = note_name(ui.rem[i], e);
    }
}
static void seq_caption(const char *name, const char *summary, int compact)
{
    const felucca_font_t *font = compact ? &LFONT_XS : &FONT_XS;
    const int32_t lim = 175, tw = summary[0] ? text_w(font, summary) + 8 : 0;
    int32_t x = 1;
    if (name[0])
        x = ui_tf(x, 0, name, FWCAP(compact ? FT_LXS : FT_XS, clampi(lim - x - tw, 24, 96), CK_TEXT, 0)) + 8;
    if (summary[0])
        ui_tf(x, 0, summary, FWCAP(compact ? FT_LXS : FT_XS, lim - x, CK_DIM, 0));
}

static __attribute__((noinline)) void seq_bars(int len, int play, int loop, int trk)
{
    const int first = ui.bar / NBAR * NBAR;
    const int compact = band->compact;
    const int height = compact ? 12 : 15, radius = compact ? 3 : 4;
    for (int i = 0; i < NBAR; i++) {
        const int b = first + i, x = 181 + i * 15;
        const uint32_t c = b == play ? CK_NOW : b * 16 < len ? CK_DIM : CK_LINE;
        const uint32_t ink = b == ui.bar || b == play ? CK_BG : CK_TEXT;
        char text[4];
        ui_r(x, 0, 14, HRC(height, radius, c));
        if (b == ui.bar)
            ui_fr(x, 0, 14, HFR(height, radius, CK_SEL, c));
        num_s((uint32_t)b + 1u, text);
        if (compact)
            text_c(x + 7, 1, &COMPACT_FONT, text, ui_col(ink));
        else
            ui_t(x + 7, 0, text, FCAP(FT_XS, AL_C, ink, 15));
        if (b == loop)
            cv_rect(x + (compact ? 2 : 1), height + 2, 12, 2, trk_ink(trk));
    }
}

static __attribute__((noinline)) void draw_steps_as(void);
static void draw_steps(void)                         /* large type: the cells in today's faces (eight across) */
{
    int was = lt_on;
    loom_type(0);
    draw_steps_as();
    loom_type(was);
}
static __attribute__((noinline)) void draw_steps_as(void)
{
    if (sel_trk() == AUX_WEAVE) {
        draw_weave_steps();
        return;
    }
    if (pat_none(sel_trk())) {                   /* "-": no pattern in this scene, so no steps to show */
        const uint32_t h = hash_tag2(0x58u, (uint32_t)sel_trk() | (uint32_t)cur_scene() << 4);
        char t[64];                                  /* (a track's name and the 49 characters after it) */
        if (!begin_main(h))
            return;
        ui_t(1, LY(40, 6), T(No_pattern), FSPEC(FT_L, AL_L, CK_TEXT));   /* (large type: above the sound's row) */
        t[0] = 0;
        bpe_cat(s_cat(t, nm_at(TRACK_NAME, sel_trk())), S_IS_STOPPED_IN_THIS_SCENE);
        ui_wrap(1, LY(80, 40), t, FWCAP(FT_XS_LS, 238, CK_DIM, 0));
        return;
    }
    {
    int trk = sel_trk(), drum = is_drum(trk), pt = cur_pat(trk), ph = shown_pos(trk);
    const int slen = shown_len(trk);
    const tpat_t *tp = tpat(trk);
    uint32_t h = hash_tag2(0x57u, (uint32_t)trk | (uint32_t)pt << 4 | (uint32_t)ui.bar << 8 |
                                          (uint32_t)ui.held << 10 | (uint32_t)ui.dsound << 26);
    char t[40];
    h = hash_u(h, (uint32_t)ph | (uint32_t)playing() << 8 | (uint32_t)ui.rec_armed << 9 | (uint32_t)ui.cursor << 16 |
                      (uint32_t)ui.lockpg << 24 | (uint32_t)(seq.rec_wait != 0) << 30);
    h = hash_u(h, ui.trickpg | (uint32_t)(ui.px_mode & PXB_ON) << 8 | (uint32_t)ui.rem_fx << 16 | (uint32_t)(ui.frame / 8 & 1u) << 31);
    h = hash_pat(h, tp);
    h = hash_s(hash_u(h, proj.trk[trk].par[TP_ENGINE]), proj.trk[trk].name);   /* the sound's name, shown */
    for (int i = 0; i < 4; i++)
        h = hash_u(h, ui.rem[i]);
    h = hash_u(h, lane_count(pats.lane) | (uint32_t)slen << 8);
    if (is_seqt(trk))
        h = hash_u(h, (uint32_t)bar_loop(trk));
    if (!is_seqt(trk)) {
        h = hash_u(h, 0xFEu);
        if (!begin_main(h))
            return;
        ui_t(120, 40, nm_at(TRACK_NAME, trk), FSPEC(FT_B, AL_C, CK_TEXT));
        ui_tb(120, 62, S_HAS_NO_STEPS_TURN_ALGORITHM, FSPEC(FT_S, AL_C, CK_DIM));
        return;
    }
    for (int i = 0; i < 16; i++)
        h = hash_u(h, step_has_lock(pats.lane, trk, pt, ui.bar * 16 + i));
    if (!begin_main(h))
        return;
    if (!LARGE) {                         /* the sound and what a step takes (large type: on the tag) */
        char nm[NAME_LEN + 2];
        steps_head(trk, nm, t);
        seq_caption(nm, t, 0);
        seq_bars(tp_len(tp), playing() ? ph / 16 : -1, bar_loop(trk), trk);
    }
    enum { ST_MAX_LANE = 6 };
    int plen = tp_len(tp) < 1 ? 1 : tp_len(tp) > NSTEP ? NSTEP : tp_len(tp), b0 = ui.bar * 16;
    uint8_t occ[NSTEP], lane[NSTEP], cell_bg[16], cell_fl[16];
    memset(occ, 0, (size_t)plen);
    for (int s0 = 0; s0 < plen; s0++) {
        const int h0 = s0 >= b0 && s0 < b0 + 16 && (ui.held >> (s0 - b0) & 1u);
        int q = step_bar_q(pst(tp, s0), drum, h0), c, ln = 0;
        uint8_t used = 0;
        if (!q) {
            lane[s0] = 0xFFu;
            continue;
        }
        if (q > plen * 4)
            q = plen * 4;
        c = (q + 3) / 4;
        for (int k = 0; k < c; k++)
            used |= occ[(s0 + k) % plen];
        while (ln < ST_MAX_LANE - 1 && (used >> ln & 1u))
            ln++;
        lane[s0] = (uint8_t)ln;
        for (int k = 0; k < c; k++)
            occ[(s0 + k) % plen] |= (uint8_t)(1u << ln);
    }
    for (int i = 0; i < 16; i++) {
        int s = b0 + i, in = s < slen, held = ui.held >> i & 1u, on, implicit;
        const step_t *st = pst(tp, s);
        int32_t x = ST_X + (i % 8) * ST_CW, y = ST_Y + (i / 8) * (ST_CH + 4);
        uint32_t bg;
        on = in && (pl_type(trk) == PL_RAND ? step_slot_on(&pats, tp, s) : step_on(st, trk));
        implicit = on && pl_type(trk) == PL_RAND && !step_slot_set(&pats, tp, s);   /* none set: all on, shown plain */
        bg = !in ? CK_BG : on && !implicit ? CK_TINT : CK_PANEL;
        if (playing() && s == ph && in)
            bg = on ? CK_NOW : CK_NOW_T;
        cell_bg[i] = (uint8_t)bg;
        cell_fl[i] = (uint8_t)((on ? 1u : 0u) | (implicit ? 2u : 0u));
        ui_r(x, y, ST_CW - 2, HRC(ST_CH, 4, bg));
        if (!in)
            ui_fr(x, y, ST_CW - 2, HFR(ST_CH, 4, CK_LINE, CK_BG));
        else if (!on && eu_step(trk, s))            /* Euclid's hit: an inset outline, not a step of yours */
            ui_fr(x + 3, y + 13, ST_CW - 8, HFR(ST_CH - 16, 3, bg == CK_NOW_T ? CK_BG : CK_TEXT, bg));   /* (under the number's
                                                      * ink, 3-11) */
        if (held)
            ui_fr(x, y, ST_CW - 2, HFR(ST_CH, 4, CK_SEL, bg)), ui_fr(x + 1, y + 1, ST_CW - 4, HFR(ST_CH - 2, 3, CK_SEL, bg));
        if ((ui.rec_armed && s == ui.cursor) || (seq.rec_wait && s == 0 && (ui.frame / 8 & 1u)))
            ui_fr(x, y, ST_CW - 2, HFR(ST_CH, 4, CK_REC, bg));
    }
    draw_step_bars(tp, drum, lane, plen, b0, 0);     /* non-held stacked bars behind cell text & marks */
    for (int i = 0; i < 16; i++) {
        int s = b0 + i, on = cell_fl[i] & 1, implicit = cell_fl[i] >> 1 & 1, beat = s < slen && !(s & 3);
        const step_t *st = pst(tp, s);
        int32_t x = ST_X + (i % 8) * ST_CW, y = ST_Y + (i / 8) * (ST_CH + 4);
        uint32_t bg = cell_bg[i], fg = bg == CK_NOW ? CK_BG : CK_TEXT;
        hit_t hm;
        num_s((uint32_t)s + 1u, t);
        ui_t(x + 4, y + ST_NUM, t, FSPEC(FT_XS, AL_L, bg == CK_NOW ? CK_BG : beat ? CK_TEXT : CK_DIM));
        if (beat)                                    /* 1, 5, 9, 13 white and bold: the beats (#119) */
            ui_t(x + 5, y + ST_NUM, t, FSPEC(FT_XS, AL_L, bg == CK_NOW ? CK_BG : CK_TEXT));
        /* the cell, top down, every row in the small font (ink rows from the cell's top): the number and the lock's
         * dot (3-11), line 1 (13-21), line 2 (23-31) or a kit's ticks (26-29), the marks (33-41: the chance's sign
         * at the left, the tricks' letters at the right), the length's bar (42-43). A line is at most ST_TW wide. */
        if (drum && !step_empty(st)) {               /* every sound on the step: a tick each, by key, the shown one bright (the line
                                                      * above the cells names it) */
            uint32_t have = kit_mask(st);
            int nt = __builtin_popcount(have), row1 = nt > 5 ? (nt + 1) / 2 : nt;
            for (int b = 0, j = 0; b < DL_NSOUND; b++)
                if (have >> b & 1u) {                /* up to five a row of 4 px ticks; more: two rows of 3 px */
                    uint32_t tc = b == ui.dsound ? (bg == CK_NOW ? CK_BG : CK_TEXT) : (bg == CK_NOW ? CK_PANEL2 : CK_NOW_M);
                    if (nt <= 5) {
                        int32_t tx = x + (ST_CW - 2) / 2 - (nt * 5 - 1) / 2 + j * 5;
                        ui_r(tx, y + ST_TICK, 4, HRC(4, 1, tc));   /* their own row, over the marks */
                    } else {
                        int r = j >= row1, n = r ? nt - row1 : row1, c = r ? j - row1 : j;
                        int32_t tx = x + (ST_CW - 2) / 2 - (n * 4 - 1) / 2 + c * 4;
                        ui_r(tx, y + ST_TICK - 1 + r * 4, 3, HRC(3, 0, tc));
                    }
                    j++;
                }
        } else if (on) {
            uint32_t dim = bg == CK_NOW ? CK_BG : CK_DIM;
            if (pl_type(trk) == PL_RAND) {
                ui_t(x + ST_MID, y + ST_L1, T(on), FSPEC(FT_XS, AL_C, implicit ? dim : fg));
                if (!implicit) {                     /* its register: the octave its note sets (4: C4, a plain tap) */
                    char o[4];
                    num_i((st->note[0] ? st->note[0] : 60) / 12 - 1, o);
                    ui_t(x + ST_MID, y + ST_L2, o, FSPEC(st_ft(o), AL_C, dim));
                }
            } else if (trk == AUX_PUNCH) {
                int fx = st->note[0] - 1;
                /* the effect in capitals (no descender to meet the line under it), three letters, over its group */
                NAMES(PX_CELL, NPUNCH, "MUT", "STU", "REP", "ECH", "BLD", "FLR", "JMB", "WBL",
                                       "PAN", "OCT", "CHP", "RNG");
                const char *a = PX_VALID(fx) ? nm_at(PX_CELL, (fx & 15) % NPUNCH) : "?", *b = PX_VALID(fx) && fx >= PX_MEL ? T(mel) : T(drm);
                if (st->note[1] && ((st->note[1] - 1) ^ fx) == PX_MEL)   /* (the same throw at both groups) */
                    b = T(both);
                ui_t(x + ST_MID, y + ST_L1, a, FSPEC(st_ft(a), AL_C, fg));
                ui_t(x + ST_MID, y + ST_L2, b, FSPEC(st_ft(b), AL_C, dim));
            } else {                                 /* notes: two lines, each one name (they never fit two a line) */
                char l1[12], l2[12];
                int nn = 0, lo = 0, root = 0, sh;
                uint32_t c2 = fg;
                for (int k = 0; k < SN && st->note[k]; k++) {
                    if (st->note[k] < st->note[lo])
                        lo = k;
                    nn++;
                }
                l2[0] = 0;
                if ((sh = chord_shape(st->note, nn, &root)) != 0) {
                    /* a chord: its name, the bass note under it (dim). The quality in full when the name fits and
                     * the quality has no descender (it would touch the line under it), else short ("CM7", "C+", "Co",
                     * "Ds2"); when even that is too wide ("C#M7", "Ebm7", "F#s4"), the root over its quality (in full
                     * when it fits: "sus4"), the bass left out */
                    char sb[TXT_MAX];
                    const char *suf = txt(nm_at(CH_SUF, sh - 1), sb), *q;
                    for (q = suf; *q; q++)
                        if (*q == 'g' || *q == 'j' || *q == 'p' || *q == 'q' || *q == 'y')
                            suf = nm_at(CH_SHORT, sh - 1);
                    s_cat2(l1, nm_at(NOTE_NAME, root), suf);
                    if (ui_tw(FT_XS, l1) > ST_TW)
                        s_cat2(l1, nm_at(NOTE_NAME, root), nm_at(CH_SHORT, sh - 1));
                    if (ui_tw(FT_XS, l1) > ST_TW) {
                        s_cat(l1, nm_at(NOTE_NAME, root));
                        s_cat(l2, suf);
                        if (ui_tw(FT_XS, l2) > ST_TW)
                            s_cat(l2, nm_at(CH_SHORT, sh - 1));
                    } else
                        cell_note(st->note[lo], l2), c2 = dim;
                } else {                             /* the first note; under it the second, or "+3": three more */
                    cell_note(st->note[0], l1);
                    if (nn == 2)
                        cell_note(st->note[1], l2);
                    else if (nn > 2)
                        s_num(l2, "+", (uint32_t)nn - 1u);
                }
                ui_t(x + ST_MID, y + ST_L1, l1, FSPEC(st_ft(l1), AL_C, fg));
                if (l2[0])
                    ui_t(x + ST_MID, y + ST_L2, l2, FSPEC(st_ft(l2), AL_C, c2));
            }
        }
        hit_marks(trk, pt, s, st, &hm);                  /* (a kit: its sounds' own too) */
        if (hm.comp || hm.comp2) {                   /* the tricks' letters, bottom right */
            char g[4] = {0};
            char *e = g;
            if (hm.comp)
                e = s_cat(e, nm_at(COMP_GLYPH, SC_OF(hm.comp) % NSC));
            if (hm.comp2)
                s_cat(e, nm_at(COMP_GLYPH, SC_OF(hm.comp2) % NSC));
            ui_t(x + ST_CW - 6, y + ST_MK, g, FSPEC(FT_XS, AL_R, fg));
        }
        if (hm.cond) {                              /* a small percent sign (5 x 7): the font's is too wide beside two
                                                     * letters; F a fill, L a last pass, a crossed F not the fill */
            static const uint8_t MK[4][7] = {{0x19, 0x1A, 0x02, 0x04, 0x08, 0x0B, 0x13},
                                             {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},
                                             {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},
                                             {0x1F, 0x11, 0x12, 0x1E, 0x18, 0x10, 0x10}};
            int mk = hm.cond == COND_NFILL ? 3 : hm.cond >= COND_LAST ? 2 : hm.cond >= COND_FILL ? 1 : 0;
            for (int r = 0; r < 7; r++)
                for (int b = 0; b < 5; b++)
                    if (MK[mk][r] >> (4 - b) & 1u)
                        ui_r(x + 3 + b, y + ST_MK + 4 + r, 1, HRC(1, 0, bg == CK_NOW ? CK_BG : CK_DIM));
#ifdef GFX_AUDIT
            ga_text(mk == 0 ? "%" : mk == 2 ? "L" : "F", x + 3, y + ST_MK + 4 + cv_oy, x + 7, y + ST_MK + 10 + cv_oy, 0);   /* audited as a label */
#endif
        }
        if (step_has_lock(pats.lane, trk, pt, s))
            ui_r(x + ST_CW - 9, y + 3, 4, HRC(4, 2, CK_REC));
    }
    if (ui.held)
        draw_step_bars(tp, drum, lane, plen, b0, 1); /* held step's white bar on top */
    }
}


/* the engines' pictures */
/* the engines' pictures: each follows its four knobs (p[TP_E1..E4], 0..127), redrawn as they turn */
static float weft_pic_v(float ph, float d, float kd, float kd2, float mo, float r, int reso)   /* synth.c weft_wave */
{
    float qs = ph < d ? ph * kd : 0.5f + (ph - d) * kd2;
    float qp = ph < 0.5f ? fm_minf(ph * kd, 0.5f) : 0.5f + fm_minf((ph - 0.5f) * kd, 0.5f);
    if (!reso)
        return fm_sin_turns(qs + (qp - qs) * mo + 0.25f);
    {
        float pl = fm_sin_turns(qp + 0.25f), rs = (1.0f - ph) * fm_sin_turns(r * qs);
        return pl + (rs - pl) * mo;
    }
}
/* the engine pictures move while the track sounds and rest when it is quiet: their clock (pic_f) runs only then, and
 * pic_lvl is the track's level (eng_peak, held and falling: a plucked string rings and settles with its note) */
static uint32_t pic_f;
static float pic_lvl;
static void pic_wave(const uint8_t *p)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const uint32_t f = pic_f;
    /* the table's sixteen frames stacked front (scan 0) to back, faint; the frame scan reads drawn bright at its place
     * in the stack, bent as bend bends the phase (synth.c wt_run) and pushed by ripple's second cycle, which slides
     * while the track sounds */
    int t = p[TP_E1];
    enum { WT_PIC = 16 };
    float scan = (float)p[TP_E2] / 127.0f, wp = 0.5f + (float)p[TP_E3] / 127.0f * 0.45f, dr = (float)p[TP_E4] / 127.0f;
    float ka = 0.5f / wp, kb = 0.5f / (1.0f - wp), depth = dr * dr * 0.6f;
    float rate = dr > 0.001f ? fm_exp2f(-7.0f + 8.0f * dr) : 0.0f, mp0 = (float)f / 90.0f;
    int32_t dx = 40, dy = 22, ww = w - dx;
    float amp = (float)(h - dy - 6) / 2.0f, cy0 = (float)(y0 + h) - amp - 3.0f;
    if (wt_missing(t)) {                             /* (the installer writes them after an update) */
        ui_t(x0 + w / 2, y0 + h / 2 - 8, GET_SOUNDS + (LARGE ? 8 : 0), FSPEC(FT_XS, AL_C, CK_DIM));
        return;
    }
    for (int fr = WT_PIC - 1; fr >= 0; fr--) {    /* (16 waves in the stack: the table's 8 frames and the crossfades
                                                  * between them, as wt_value scans it) */
        pen_t pn = {0};
        float d = (float)fr / (float)(WT_PIC - 1), ox = (float)x0 + d * (float)dx, cy = cy0 - d * (float)dy;
        for (int32_t x = 0; x <= ww; x += 3)
            pen_to(&pn, ox + (float)x, cy - wt_value(t, d, (float)x / (float)ww) * amp, K_FAINT);
    }
    {
        pen_t pn = {0};
        float ox = (float)x0 + scan * (float)dx, cy = cy0 - scan * (float)dy;
        for (int32_t x = 0; x <= ww; x++) {
            float ph = (float)x / (float)ww, q = ph < wp ? ph * ka : 0.5f + (ph - wp) * kb;
            if (rate > 0.0f)
                q += depth * fm_sin_turns(mp0 + ph * rate);
            pen_to(&pn, ox + (float)x, cy - wt_value(t, scan, q) * amp, K_NOW);
        }
    }
}
static void pic_rayon(const uint8_t *p)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const uint32_t f = pic_f;
    /* bright: the ring's size; ratio: the modulator's orbit; edge: its dots; wobble: its speed */
    float cx = (float)(x0 + w / 2), cy = (float)(y0 + h / 2), r1 = 14.0f + p[TP_E1] * (float)(h / 2 - 20) / 127.0f;
    float r2 = 4.0f + p[TP_E2] * 16.0f / 127.0f, k = (float)f * (1.0f + (float)(p[TP_E4] / 32)) / 64.0f;
    uint32_t dots = 4u + p[TP_E3] / 10u;
    pen_oval_n(cx, cy, r1, r1, (64u << 16) | (uint32_t)K_DIM);
    {
        float mx = cx + fm_sin_turns(k + 0.25f) * r1, my = cy + fm_sin_turns(k) * r1;
        cv_linef(cx, cy, mx, my, K_DIM, 1.2f);
        for (uint32_t j = 0; j < dots; j++) {
            float t = (float)j / (float)dots;
            cv_dotf(mx + fm_sin_turns(t + 0.25f) * r2, my + fm_sin_turns(t) * r2, 1.3f, K_NOW);
        }
    }
}
static void pic_organ(const uint8_t *p)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const uint32_t f = pic_f;
    /* the six drawbars stops and pedal pull out (synth.c organ_bars), each from the top as far as its level, its
     * footage under it; the rotor at the right: a horn turning at rate, as wide as its amount (still at 1) */
    NAMES(ORGAN_FEET, 6, "16", "8", "4", "2 2/3", "2", "1 1/3");
    float bars[6];
    int32_t bw = 18, gap = 14, bh = h - 22, rx = x0 + w - 21, ry = y0 + bh / 2 + 4, rr = bh / 2 + 2 < 20 ? bh / 2 + 2 : 20;
    int amt = p[TP_E3] < 1 ? 1 : p[TP_E3] > 8 ? 8 : p[TP_E3], rate = p[TP_E4] < 1 ? 1 : p[TP_E4] > 8 ? 8 : p[TP_E4];
    organ_bars(p, bars);
    for (int k = 0; k < 6; k++) {
        int32_t x = x0 + k * (bw + gap), v = 6 + (int32_t)(bars[k] * (float)(bh - 6) + 0.5f);
        ui_r(x, y0, bw, HRC(bh, 3, CK_PANEL2));
        ui_r(x, y0, bw, HRC(v, 3, k == 1 ? CK_NOW : CK_DIM));
        ui_r(x + 3, y0 + v - 4, bw - 6, HRC(2, 0, CK_BG));        /* the bar's handle */
        ui_t(x + bw / 2, y0 + bh + 4, nm_at(ORGAN_FEET, k), FSPEC(FT_LXS, AL_C, CK_DIM));   /* (12 px always: 32 px apart) */
    }
    {
        float a = amt > 1 ? (float)f * 0.012f * (float)rate : 0.0f;   /* (rate 1..8: 0.5 .. 8 Hz, drawn slower) */
        float r = 6.0f + (float)(amt - 1) * 2.0f;
        pen_oval_n((float)rx, (float)ry, (float)rr, (float)rr, (32u << 16) | (uint32_t)K_LINE);
        cv_linef((float)rx - fm_sin_turns(a + 0.25f) * r, (float)ry - fm_sin_turns(a) * r * 0.4f,
                 (float)rx + fm_sin_turns(a + 0.25f) * r, (float)ry + fm_sin_turns(a) * r * 0.4f, K_NOW, 2.0f);
        ui_t(rx, y0 + bh + 4, T(rotor), FSPEC(FT_LXS, AL_C, CK_DIM));
    }
}
static float knit_y(float fr, const uint8_t *p, int osc2);
/* knit (Engine and Osc 2, one picture): osc 1's wave (saw .. square .. pulse) a line a voice, the voices drifting apart
 * as detune opens (one voice: its slow drift) and fanned up and down as width opens; osc 2 at its interval and fine
 * tune, its own wave (when heard: its level on Levels). The page's oscillator bright and on top (o2: Osc 2's), the
 * other faint */
static void pic_knit(const uint8_t *p, int o2)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const uint32_t f = pic_f;
    static const float OFF[7] = {0.0f, 0.3f, -0.3f, 0.6f, -0.6f, 1.0f, -1.0f};
    int n = p[TP_E3] < 1 ? 1 : p[TP_E3] > 7 ? 7 : p[TP_E3], on = p[TP_X2] > 0;
    float det = (float)p[TP_E2] / 127.0f, amp = (float)h / 6.0f, fan = (float)p[TP_E4] / 127.0f * ((float)h / 2.0f - amp - 2.0f);
    float ratio = fm_exp2f(((float)clampi((int)p[TP_X1] - 64, -24, 24) + (float)((int)p[TP_O2FINE] - 64) * 0.01f) * (1.0f / 12.0f));
    ui_hline(x0, y0 + h / 2, w);
    for (int k = 0; k < 2; k++) {                    /* the other oscillator first, the page's on top */
        if ((k == 0) == (o2 != 0)) {                 /* osc 1: its voices, the centre one last */
            for (int j = n - 1; j >= 0; j--) {
                pen_t pn = {0};
                float o = n > 1 ? OFF[j] : 0.0f, drift = n > 1 ? o * det * (float)f / 24.0f : det * 0.1f * fm_sin_turns((float)f / 97.0f);
                float cy = (float)(y0 + h / 2) - o * fan;
                uint16_t col = o2 ? K_FAINT : j == 0 ? K_NOW : K_DIM;
                for (int32_t x = 0; x <= w; x++) {
                    float ph = (float)x / (float)w * 3.0f + drift;
                    pen_to(&pn, (float)(x0 + x), cy - knit_y(ph - fm_floorf(ph), p, 0) * amp, col);
                }
            }
        } else if (on || o2) {                       /* osc 2 (off: on its own page only, dim) */
            pen_t pn = {0};
            for (int32_t x = 0; x <= w; x++) {
                float ph = (float)x / (float)w * 3.0f * ratio;
                pen_to(&pn, (float)(x0 + x), (float)(y0 + h / 2) - knit_y(ph - fm_floorf(ph), p, 1) * amp,
                       !o2 ? K_FAINT : on ? K_NOW : K_DIM);
            }
        }
    }
}
/* acid: three cycles of its wave (saw, or the 303's square) through a resonant low-pass at its cutoff, opened by its env
 * mod as a note's start does: the resonance rings at each edge; the decay's curve dim behind */
static void pic_acid(const uint8_t *p)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const int sq = p[TP_E1] & 1;
    const float cut = (float)p[TP_CUT] / 127.0f, res = (float)p[TP_RES] / 127.0f, env = (float)p[TP_FENV] / 127.0f;
    const float dec = (float)p[TP_D] / 127.0f, amp = (float)h * 0.28f, cy = (float)(y0 + h / 2);
    const float g = 0.03f + 0.25f * cut * cut + 0.2f * env, q = 2.0f - 1.85f * res;
    float lo = 0.0f, bp = 0.0f;
    pen_t pe = {0}, pn = {0};
    ui_hline(x0, y0 + h / 2, w);
    for (int32_t x = 0; x <= w; x++) {               /* the decay: from the top, falling over 0.2 .. 2 s */
        float t = (float)x / (float)w;
        pen_to(&pe, (float)(x0 + x), (float)(y0 + 4) + (float)(h - 8) * (1.0f - fm_expf(-t * (5.0f - 4.0f * dec))), K_LINE);
    }
    for (int pass = 0; pass < 2; pass++)             /* (the first pass settles the filter: the second is drawn) */
        for (int32_t x = 0; x <= w; x++) {
            float ph = (float)x / (float)w * 3.0f, fr = ph - fm_floorf(ph);
            float in = sq ? (fr < 0.5f ? 1.0f : -1.0f) : 1.0f - 2.0f * fr, hi;
            for (int k = 0; k < 2; k++) {            /* a state-variable low-pass, twice a pixel */
                hi = in - lo - q * bp;
                bp += g * hi;
                lo += g * bp;
            }
            if (pass)
                pen_to(&pn, (float)(x0 + x), cy - fm_clampf(lo, -1.6f, 1.6f) * amp, K_NOW);
        }
}
#if LOOM_CARD
/* multi: the instrument's name, its regions loading (or how many; the velocity the second knob fixes), its range on a
 * bar of all 128 notes with the four octaves the keyboard shows marked, and the keyboard: four octaves from the C below
 * the keys' octave (OCT), a mark under each region's root key (where its own sample is), the keys the track sounds lit */
static void pic_multi(const uint8_t *p, int trk)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const int in = p[TP_E1];
    int n = 0, got = 0, lo = 127, hi = 0;
    uint32_t root[4] = {0, 0, 0, 0}, on[4];
    char t[40], *e;
    for (int r = 0; r < MS_NREG; r++) {
        const ms_reg_t *g = &synth_ms[r];
        if (!in || g->inst != in)
            continue;
        n++;
        got += g->e != 0;
        lo = g->lokey < lo ? g->lokey : lo;
        hi = g->hikey > hi ? g->hikey : hi;
        if (g->root < 128)
            root[g->root >> 5] |= 1u << (g->root & 31);
    }
    if (!in || !n) {
        ui_tb(x0 + w / 2, y0 + h / 2 - 6, S_NO_INSTRUMENT, FSPEC(FT_S, AL_C, CK_DIM));
        return;
    }
    const int all = ms_inst_regions(in);
    if (got < n) {                                   /* "loading 6 of 14" (its share), else "14 of 144 regions" (the
                                                      * file's: the share less than all), or "30 regions" */
        e = bpe_cat_num(t, S_LOADING, (uint32_t)got);
        e = s_num(e, T(_of_), (uint32_t)n);
    } else if (all > n) {
        e = num_s((uint32_t)n, t);
        e = bpe_cat(s_num(e, T(_of_), (uint32_t)all), S_REGIONS);
    } else
        e = bpe_cat(num_s((uint32_t)n, t), n == 1 ? S_REGION : S_REGIONS);
    if (p[TP_E2])                                    /* (the velocity knob: a fixed one) */
        bpe_cat_num(e, S_VELOCITY_2, p[TP_E2]);
    {
        const int32_t rw = ui_tw(FT_XS, t);
        ui_tf(x0, y0 + 2, ms_inst_name(in), FWCAP(FT_B, w - rw - 8, CK_TEXT, 0));
        ui_t(x0 + w, y0 + 5, t, FSPEC(FT_XS, AL_R, CK_DIM));
    }
    {   /* the range bar: the instrument's notes of 128, the keyboard's four octaves over it */
        const int32_t by = y0 + 22, v0 = KEY_BASE + ui.oct * 12 - (KEY_BASE + ui.oct * 12) % 12 - 12;
        ui_r(x0, by, w, HRC(2, 0, CK_LINE));
        ui_r(x0 + lo * w / 128, by, ((hi + 1) - lo) * w / 128 > 1 ? ((hi + 1) - lo) * w / 128 : 1, HRC(2, 0, CK_DIM));
        ui_r(x0 + (v0 < 0 ? 0 : v0) * w / 128, by - 1, 48 * w / 128, HRC(1, 0, CK_NOW));
        lo = v0 < 0 ? 0 : v0;
        hi = lo + 47 > 127 ? 127 : lo + 47;
    }
    engine_trk_notes(trk, on);
    int nw = 0;
    for (int k = lo; k <= hi; k++)
        nw += !((0x54Au >> (k % 12)) & 1u);
    const int32_t ww = nw ? w / nw : w, kx = x0 + (w - nw * ww) / 2, ky = y0 + 28, kh = h - 36,
                  bw = ww * 2 / 3 > 2 ? ww * 2 / 3 : 2, bh = kh * 3 / 5;
    for (int pass = 0; pass < 2; pass++)             /* white keys, then the black over them */
        for (int k = lo, wi = 0; k <= hi; k++) {
            const int blk = (0x54Au >> (k % 12)) & 1u, lit = on[k >> 5] >> (k & 31) & 1u,
                      rt = root[k >> 5] >> (k & 31) & 1u;
            const int32_t cx = blk ? kx + wi * ww : kx + wi * ww + ww / 2;   /* (the key's middle) */
            if (!blk && pass == 0) {
                ui_r(kx + wi * ww, ky, ww - 1, HRC(kh, 0, lit ? CK_NOW : CK_TINT));
                if (rt)
                    ui_r(cx - 1, ky + kh + 3, 2, HRC(2, 0, CK_DIM));
            } else if (blk && pass == 1) {
                ui_r(cx - bw / 2, ky, bw, HRC(bh, 0, lit ? CK_NOW : CK_LINE));
                if (rt)
                    ui_r(cx - 1, ky + kh + 3, 2, HRC(2, 0, CK_DIM));
            }
            wi += !blk;
        }
}
#endif
/* cane: the model's instrument. pluck: a string bent at color's place, swinging (longer at a higher timbre); bow:
 * the string and the bow across it at color's place, heavier with timbre; reed and flute: the tube and its
 * holes, the breath's specks at the mouth (fewer as timbre steadies it), the flute's embouchure at color; bell:
 * the bell and its rings (more as timbre lengthens them); drum: the head, its ripples; damp dims the ink */
static inline float pic_wrap(float x) { return x - fm_floorf(x); }
static void pic_cane(const uint8_t *p)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const uint32_t f = pic_f;
    int md = p[TP_E1] < NCANE ? p[TP_E1] : 0;
    float tb = (float)p[TP_E2] / 127.0f, co = (float)p[TP_E3] / 127.0f, cy = (float)(y0 + h / 2);
    float xl = (float)(x0 + 8), xr = (float)(x0 + w - 8), xp = xl + (0.1f + 0.8f * co) * (xr - xl);
    uint16_t ink = p[TP_E4] > 64 ? K_DIM : K_NOW;
    uint32_t r = 77u ^ (f / 2);
    pen_t pn = {0};
    if (md <= 1) {                                   /* a string between its nut and its bridge */
        float a = (float)h * 0.3f * fm_sin_turns((float)f * 0.09f) * (md ? 0.25f : 0.3f + 0.7f * tb) * pic_lvl;
        ui_r(x0 + 2, (int32_t)cy - 8, 6, HRC(16, 2, CK_DIM));
        ui_r(x0 + w - 8, (int32_t)cy - 8, 6, HRC(16, 2, CK_DIM));
        pen_to(&pn, xl, cy, ink);
        if (md == 0) {
            pen_to(&pn, xp, cy - a, ink);
        } else {
            for (int k = 1; k <= 16; k++) {           /* the bowed string's swing, a lens */
                float t = (float)k / 16.0f;
                pen_to(&pn, xl + t * (xr - xl), cy - a * fm_sin_turns(t * 0.5f), ink);
            }
            ui_r((int32_t)xp - 2 - (int32_t)(tb * 3.0f), y0 + 4, 4 + (int32_t)(tb * 6.0f), HRC(h - 8, 3, CK_DIM));
        }
        pen_to(&pn, xr, cy, ink);
    } else if (md <= 3) {                            /* a tube, its holes; the breath at its mouth */
        int32_t th = md == 2 ? 26 : 16, tx = x0 + 34, tw = w - 40;
        cv_frame(tx, (int32_t)cy - th / 2, tw, th, th / 2, ink, K_BG);
        for (int k = 0; k < 6; k++)
            cv_dotf((float)(tx + tw / 3 + k * (tw * 2 / 3 - 12) / 5), cy, md == 2 ? 3.0f : 2.2f, ink);
        if (md == 2) {                               /* the reed's mouthpiece */
            pen_to(&pn, (float)tx, cy - 9.0f, ink);
            pen_to(&pn, (float)(tx - 16), cy - 3.0f, ink);
            pen_to(&pn, (float)(tx - 16), cy + 3.0f, ink);
            pen_to(&pn, (float)tx, cy + 9.0f, ink);
        } else {                                     /* the embouchure, at color's place along the head */
            ui_r(tx + 6 + (int32_t)(co * 16.0f), (int32_t)cy - 4, 8, HRC(8, 4, CK_DIM));
        }
        for (int k = 0; k < 4 + (int)((1.0f - tb) * 20.0f); k++) {
            r = r * 1664525u + 1013904223u;
            ui_r(x0 + 2 + (int32_t)((r >> 8) % 26u), (int32_t)cy - 10 + (int32_t)((r >> 20) % 20u), 2, HRC(2, 0, CK_DIM));
        }
    } else if (md == 4) {                            /* the bell, its clapper swinging, its rings */
        float bx = (float)(x0 + w / 2), sw = 3.0f * fm_sin_turns((float)f * 0.05f);
        for (int s = -1; s <= 1; s += 2) {
            pen_up(&pn);
            for (int k = 0; k <= 20; k++) {
                float t = (float)k / 20.0f, half = 8.0f + 26.0f * t * t * t + 6.0f * t;
                pen_to(&pn, bx + (float)s * half, (float)(y0 + 10) + t * (float)(h - 26), ink);
            }
        }
        cv_line(x0 + w / 2 - 40, y0 + h - 16, x0 + w / 2 + 40, y0 + h - 16, ink);
        cv_dotf(bx + sw, (float)(y0 + h - 10), 3.5f, K_DIM);
        for (int k = 0; k < 1 + (int)(tb * 4.0f); k++) {
            float rr = 46.0f + (float)((int)(f * 2u + (uint32_t)k * 9u) % 36);
            ui_r((int32_t)(bx + rr), y0 + h / 2 - 4, 1, HRC(8, 0, CK_FAINT));
            ui_r((int32_t)(bx - rr), y0 + h / 2 - 4, 1, HRC(8, 0, CK_FAINT));
        }
    } else {                                         /* the drum: its head, the ripples a strike sends */
        float dx = (float)(x0 + w / 2), dy = (float)(y0 + 26), ex = 60.0f, ey = 12.0f, g = (float)(f % 24u) / 24.0f;
        pen_oval_n(dx, dy, ex, ey, (32u << 16) | (uint32_t)ink);
        cv_line((int32_t)(dx - ex), (int32_t)dy, (int32_t)(dx - ex + 6), y0 + h - 6, ink);
        cv_line((int32_t)(dx + ex), (int32_t)dy, (int32_t)(dx + ex - 6), y0 + h - 6, ink);
        cv_line((int32_t)(dx - ex + 6), y0 + h - 6, (int32_t)(dx + ex - 6), y0 + h - 6, ink);
        pen_oval_n(dx, dy, g * ex, g * ey, (24u << 16) | (uint32_t)(co > 0.5f ? K_DIM : K_FAINT));
    }
}
/* voile: the voice's spectrum: its formants as peaks over the note's harmonics (vosim: timbre's and color's;
 * vowel and choir: the vowel's along timbre, color moving them; whisper: two, sharper with timbre, apart by
 * color), the breath as specks under them */
static void pic_voile(const uint8_t *p)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const uint32_t f = pic_f;
    int md = p[TP_E1] < NVOILE ? p[TP_E1] : 0, np = md == 0 || md == 3 ? 2 : md == 1 ? 3 : 5;
    float tb = (float)p[TP_E2] / 127.0f, co = (float)p[TP_E3] / 127.0f, cx[5], wd, base = (float)(y0 + h - 4);
    uint32_t r = 31u ^ (f / 3);
    pen_t pn = {0};
    if (md == 0) {
        cx[0] = tb;
        cx[1] = co;
    } else if (md == 3) {
        cx[0] = 0.3f;
        cx[1] = fm_clampf(0.3f + (co - 0.5f) * 0.9f, 0.02f, 0.98f);
    } else {
        float sh = 0.8f + 0.4f * co;
        for (int k = 0; k < np; k++)
            cx[k] = fm_minf((0.08f + 0.19f * (float)k + 0.08f * fm_sin_turns(tb * 0.8f + (float)k * 0.31f)) * sh, 0.97f);
    }
    wd = md == 3 ? 0.012f + (1.0f - tb) * 0.05f : 0.035f;
    if (md != 3)
        for (int32_t x = 6; x < w; x += 12)          /* the harmonics */
            ui_r(x0 + x, y0 + 30, 1, HRC(h - 34, 0, CK_PANEL2));
    for (int32_t x = 0; x <= w; x += 2) {
        float t = (float)x / (float)w, y = 0.0f;
        for (int k = 0; k < np; k++) {
            float d = (t - cx[k]) / wd;
            y += fm_expf(-d * d) / (1.0f + 0.5f * (float)k);
        }
        pen_to(&pn, (float)(x0 + x), base - fm_minf(y, 1.2f) * (float)(h - 14), K_NOW);
    }
    for (int k = 0; k < p[TP_E4] / 3; k++) {
        r = r * 1664525u + 1013904223u;
        ui_r(x0 + (int32_t)((r >> 8) % (uint32_t)w), y0 + h - 4 - (int32_t)((r >> 20) % 24u), 2, HRC(2, 0, CK_DIM));
    }
}
/* the sample engine: the sample's waveform (each column its lowest and highest), the region that plays bright,
 * the rest faint, the loop's ends marked; its name, root and the mode above */
#if FM1B_SD
#include "cards/cards.h"                             /* (a card sample's entry, its outline, its copies to come) */
static int smp_preparing(int idx) { return idx >= smp_factory() ? cse_preparing(idx - smp_factory()) : 0; }   /* (1 + percent) */
static void prep_s(char *b, int prep) { s_cat(num_s((uint32_t)(prep - 1), bpe_cat(b, S_PREPARING)), "%"); }
#else
static int smp_preparing(int idx) { (void)idx; return 0; }
static void prep_s(char *b, int prep) { (void)b; (void)prep; }
#endif
#if FM1B_SD
static int lc_num(int v);                            /* (lcard.c: a sample's card number, a factory sound's too) */
static int smp_has_outline(int idx)                  /* a card sample's outline there (its picture past its start) */
{
    const smp_t *sm = smp_get(idx);
    if (!sm || !SMP_CARD(sm))
        return 0;
    const cs_ent_t *e = (const cs_ent_t *)(const void *)sm->adp2;
    const cs_mips_t *m = (const cs_mips_t *)smp_card_mips_of(lc_num(idx));
    if (m && m->hseq == e->seq && cs_mips_outline(m))
        return 1;
    return e->head_n < sm->n && lcard_outline(lc_num(idx)) != 0 ? 1 + (int)lcard_outline_done() : 0;
}
#else
static int smp_has_outline(int idx) { (void)idx; return 0; }
#endif
#define SLV_W 224                                    /* (the three sample pictures' width: 8 px each side for Slices' marks) */
static int8_t smp_col_lo[SLV_W], smp_col_hi[SLV_W];
static int smp_col_for = -1;
static uint32_t smp_col_bank;
static void smp_columns(int idx, const smp_t *sm, int vw, int vx)   /* SLV_W columns from vx, of vw for the whole sample
                                                  * (3,584 at most: in 32 bits), kept till others are asked for */
{
    smp_cache_t c;
    const int key = idx | vw << 7 | vx << 19;
    uint32_t gen = smp_gen;
#if FM1B_SD
    /* (a card sample: what its start in flash holds; past it, the outline kept with its copies (CS_OL_N columns, made
     * as they were), or silence while they are made: the file is not read, a long one's every frame would hold the
     * main loop up, and the card's streams with it) */
    const int32_t top = SMP_CARD(sm) ? (int32_t)((const cs_ent_t *)(const void *)sm->adp2)->head_n : (int32_t)sm->n;
    const int8_t *ol = 0;
    if (SMP_CARD(sm)) {                          /* (a factory sound on the card too, 2026-12-09) */
        const cs_mips_t *m = (const cs_mips_t *)smp_card_mips_of(lc_num(idx));
        if (m && m->hseq == ((const cs_ent_t *)(const void *)sm->adp2)->seq)
            ol = cs_mips_outline(m);
        else if (((const cs_ent_t *)(const void *)sm->adp2)->head_n < sm->n)
            ol = lcard_outline(lc_num(idx));   /* (its copies not in the flash: the outline from the card) */
    }
    const float olk = (float)CS_OL_N / (float)sm->n;
    gen ^= ol ? 0x80000000u ^ lcard_outline_done() << 20 : 0u;   /* (its outline come since, or more of it: drawn again) */
#else
    const int32_t top = (int32_t)sm->n;
#endif
    if (key == smp_col_for && gen == smp_col_bank)
        return;
    smp_col_for = key;
    smp_col_bank = gen;
    smp_cache_reset(&c);
    const float fpx = (float)sm->n / (float)vw;      /* (frames a column: in 32 bits, a long card sample zoomed in
                                                  * overflowed) */
    for (int x = 0; x < SLV_W; x++) {
        int32_t i0 = (int32_t)((float)(vx + x) * fpx), i1 = (int32_t)((float)(vx + x + 1) * fpx);
        i0 = i0 < (int32_t)sm->n ? i0 : (int32_t)sm->n - 1;
        i1 = i1 < (int32_t)sm->n ? i1 : (int32_t)sm->n;
        const int32_t i1w = i1;                  /* (the column's end before the start in flash clamps it) */
        float lo = 0.0f, hi = 0.0f;
        if (i1 > top)
            i1 = top;
        for (int32_t i = i0; i < top && (i < i1 || i == i0); i++) {
            float v = smp_one(&c, sm, i);
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
#if FM1B_SD
        if (ol && i1w > top) {                   /* (past the start: the outline's columns this one covers) */
            const int32_t a = i0 > top ? i0 : top;
            int c0 = (int)((float)a * olk), c1 = (int)((float)(i1w > a + 1 ? i1w - 1 : a) * olk);
            c0 = c0 < CS_OL_N ? c0 : CS_OL_N - 1;
            c1 = c1 < CS_OL_N ? c1 : CS_OL_N - 1;
            for (int q = c0; q <= c1; q++) {
                const float l = (float)ol[2 * q] * (1.0f / 128.0f), h = (float)ol[2 * q + 1] * (1.0f / 128.0f);
                lo = l < lo ? l : lo;
                hi = h > hi ? h : hi;
            }
        }
#endif
        smp_col_lo[x] = (int8_t)(lo * 127.0f);
        smp_col_hi[x] = (int8_t)(hi * 127.0f);
    }
}
/* what an empty sample's picture says: a moved factory sample (a break since 0.7, the rest on the FM-1 since 0.8:
 * the installer puts them in the bank) is installed from the samples page */
#if LOOM_CARD
static void prep_s(char *b, int prep);
static int lc_num(int v);
#endif
static const char *smp_missing(int idx, char *b)
{
#if LOOM_CARD
    if (idx >= smp_factory() && cse_loading(idx - smp_factory()))
        return "loading";
    {                                            /* (its packed copy being made: it plays once that is in use) */
        const int j = lc_num(idx);
        if (j >= 0 && j < CS_NSLOT && cse_ent(j) && !cse_ready(j) && plat_sd_state() == 1) {
            const int pr = cse_preparing(j);
            b[0] = 0;
            prep_s(b, pr ? pr : 1);
            return b;
        }
    }
    if (lcard_fact_loading(idx))                 /* (its file on the card, loading in the background) */
        return "loading";
    if (plat_sd_state() != 1)
        return TXT(S_NO_CARD_IN_THE_FM_1);
    return idx >= smp_factory() ? TXT(S_PUT_WAVS_IN_SAMPLES_ON_THE_CARD)
                                : GET_SOUNDS;   /* (our installer copies them to the card) */
#endif
    return idx >= smp_factory() ? TXT(S_LOAD_A_SAMPLE_ON_THE_SAMPLES_PAGE)
         : idx >= SMP_BREAK && idx < SMP_BREAK + SMP_NBREAK ? TXT(S_ADD_THE_BREAKS_ON_THE_SAMPLES_PAGE)
         : GET_SOUNDS;
}
static __attribute__((noinline)) void smp_col(int32_t x0, int32_t x, int32_t cy, int32_t wh, uint16_t c)
{                                                /* (the waveform's column x, in color c) */
    int32_t yl = cy - smp_col_hi[x] * (wh / 2 - 1) / 127, yh = cy - smp_col_lo[x] * (wh / 2 - 1) / 127;
    cv_rect(x0 + x, yl, 1, yh - yl + 1, c);
}
static __attribute__((noinline)) void smp_none(int32_t xm, int32_t cy, int idx)   /* (the three sample pictures') */
{
    ui_t(xm, cy - 16, smp_name(idx), FSPEC(FT_S, AL_C, CK_DIM));
    char mb[TXT_MAX];
    const char *m = smp_missing(idx, mb);            /* (large type without its faces: the widest reaches the edges) */
    ui_t(xm, cy + 4, m, FSPEC(ui_tw(FT_XS, m) > 2 * (xm - 4) ? FT_LXS : FT_XS, AL_C, CK_DIM));
}
static void pic_sample(const uint8_t *p)
{
    const int32_t x0 = 8, y0 = 24, w = SLV_W, h = PIC_H;
    int idx = smp_index(p), mode = p[TP_E4] % NSM;
    const smp_t *sm = smp_get(idx);
    int32_t wy = y0 + 20 + LARGE, wh = h - 22, cy = wy + wh / 2;
    char t[40], *e;
    NAMES(MODE_ARROW, NSM, "one-shot", "loop", "reverse", "back and forth");
    if (!sm) {
        smp_none(x0 + w / 2, cy, idx);
        return;
    }
    e = s_cat(t, sm->name);
    e = bpe_cat(e, S_ROOT);
    e = note_name(sm->root, e);
    {   /* (the mode at the right; while a card sample's copies for high notes are made, that instead) */
        const int prep = smp_preparing(idx);
        char pr[16];
        if (prep)                                /* "preparing 40%" */
            prep_s(pr, prep);
        const char *r = prep ? pr : nm_at(MODE_ARROW, mode);
        const int32_t rw = ui_tw(FT_XS, r);
        ui_tf(x0, y0 + 2, t, FWCAP(FT_XS, w - (rw > 66 ? rw + 4 : 70), CK_TEXT, 0));
        ui_t(x0 + w, y0 + 2, r, FSPEC(FT_XS, AL_R, CK_DIM));
    }
    smp_columns(idx, sm, SLV_W, 0);
    {
        float n = (float)sm->n, s0 = (float)p[TP_E2] * (1.0f / 127.0f), s1;
        int32_t xa, xb, la = -1, lb = -1;
        s0 = (s0 > 0.99f ? 0.99f : s0) * n;
        s1 = s0 + (n - s0) * (float)p[TP_E3] * (1.0f / 127.0f);
        if (s1 < s0 + 32.0f)
            s1 = s0 + 32.0f;
        xa = (int32_t)(s0 * (float)w / n);
        xb = (int32_t)(s1 * (float)w / n);
        if ((mode == SM_LOOP || mode == SM_PINGPONG) && sm->le > sm->ls && (float)sm->ls >= s0 && (float)sm->le <= s1) {
            la = (int32_t)((float)sm->ls * (float)w / n);
            lb = (int32_t)((float)sm->le * (float)w / n);
        }
        if ((mode == SM_LOOP || mode == SM_PINGPONG) && (p[TP_X1] || p[TP_X2])) {   /* the loop page's (synth.c smp_prep) */
            float ls = s0 + (s1 - s0 - 32.0f) * (float)p[TP_X1] * (1.0f / 127.0f), le;
            if (p[TP_X2])
                le = ls + (s1 - ls) * (float)p[TP_X2] * (1.0f / 127.0f);
            else if (sm->le > sm->ls && (float)sm->ls >= ls && (float)sm->le <= s1)
                le = (float)sm->le;
            else
                le = s1;
            if (le < ls + 32.0f)
                le = ls + 32.0f;
            la = (int32_t)(ls * (float)w / n);
            lb = (int32_t)(le * (float)w / n);
        }
        ui_hline(x0, cy, w);
        if (xb > xa)
            ui_r(x0 + xa, wy, xb - xa, HRC(wh, 0, CK_TINT));
        for (int32_t x = 0; x < w; x++) {
            smp_col(x0, x, cy, wh, x >= xa && x < xb ? K_NOW : K_FAINT);
        }
        if (la >= 0) {
            ui_r(x0 + la, wy, 1, HRC(wh, 0, CK_TEXT));
            ui_r(x0 + lb - 1, wy, 1, HRC(wh, 0, CK_TEXT));
        }
        if (mode == SM_REVERSE)                      /* where it starts: the region's end */
            ui_r(x0 + xb - 3, wy, 6, HRC(6, 3, CK_TEXT));
        else
            ui_r(x0 + xa - 3 < x0 ? x0 : x0 + xa - 3, wy, 6, HRC(6, 3, CK_TEXT));
    }
}

/* tulle: the sample's waveform (faint), where its grains come from tinted (the position, spray's width about it) and
 * bright, a grain's length marked under the position; above, the sample's name and the grains: how many a second, how
 * long, and the scan's arrow when it moves */
#define TL_SHOWN 16                                  /* grains drawn at most (four notes of four) */
static int32_t tl_gpos[TL_SHOWN];                    /* the grains sounding, as draw_engine read them */
static uint8_t tl_glvl[TL_SHOWN];
static int tl_ng;
/* lace: the thing that rings, by its material (a bar on its cords, the marimba's over its tube, a wood block, a church
 * bell on its headstock and wheel, a wine glass, a plate with sand on it, a string, a gong on its frame), shaking as it
 * sounds (pic_lvl), and what sets it ringing at the struck place (position): a mallet that falls as a note strikes (its
 * head soft and fuzzy or small and hard by hardness), a breath of noise, a bow sawing. bright: sparks off the struck
 * place as it sounds, more and longer; damp: a felt pad pressed on it, wider */
static void pic_lace(const uint8_t *p)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const uint32_t f = pic_f;
    int m = p[TP_E1] < NLACE ? p[TP_E1] : NLACE - 1, ex = p[TP_X1] % 3;
    float lv = pic_lvl, pos = 0.03f + 0.47f * (float)p[TP_E4] / 127.0f, cx = (float)(x0 + w / 2);
    float cy = (float)(y0 + h / 2), sh = lv * fm_sin_turns((float)f * 0.37f), sx = cx, sy = cy, k8 = (float)h / 88.0f;
    float br = (float)p[TP_E2] / 127.0f, dp = (float)p[TP_E3] / 127.0f, hd = (float)p[TP_X4] / 127.0f, dx = cx, dy = cy;
    uint16_t ink = K_NOW;
    pen_t a = {0}, b = {0};
    if (m == 0 || m == 1 || m == 6) {            /* a bar (its first mode: the ends up, the middle down) */
        float len = m == 6 ? 64.0f : 150.0f, t = m == 6 ? 22.0f : 11.0f, l = cx - len * 0.5f, top = cy - (m == 1 ? 14.0f * k8 : 4.0f);
        if (m == 1)                              /* (the marimba's tube) */
            ui_fr((int32_t)cx - 9, (int32_t)(top + t + 4.0f), 18, HFR(y0 + h - 4 - (int32_t)(top + t + 4.0f), 6, CK_DIM, CK_BG));
        for (int k = 0; k <= 20; k++) {
            float u = (float)k / 20.0f, d = (m == 6 ? 1.5f : 5.0f) * sh * fm_sin_turns(u + 0.25f);
            pen_to(&a, l + u * len, top + d, ink);
            pen_to(&b, l + u * len, top + t + d, ink);
        }
        cv_line((int32_t)l, (int32_t)(top + 5.0f * sh), (int32_t)l, (int32_t)(top + t + 5.0f * sh), ink);
        cv_line((int32_t)(l + len), (int32_t)(top + 5.0f * sh), (int32_t)(l + len), (int32_t)(top + t + 5.0f * sh), ink);
        if (m == 6)                              /* (the block's slit, its base) */
            ui_r((int32_t)l + 8, (int32_t)(top + t * 0.5f), (int32_t)len - 16, HRC(2, 0, CK_DIM)),
            ui_hline((int32_t)l - 10, (int32_t)(top + t + 3.0f), (int32_t)len + 20);
        else
            for (int k = 0; k < 2; k++)          /* (the cords at its nodes) */
                cv_dotf(l + len * (k ? 0.776f : 0.224f), top + t + 3.0f, 2.0f, K_DIM);
        sx = l + pos * len;
        sy = top;
        dx = l + len * 0.88f;
        dy = top + 5.0f * sh;
    } else if (m == 2) {                         /* a church bell: squat, hung from its headstock on a beam, its wheel
                                                  * beside, swinging on the pivot */
        float tp = (float)y0 + 12.0f * k8, ht = (float)h - 20.0f * k8, sw = 5.0f * sh;
        ui_r((int32_t)cx - 50, y0 + 3, 100, HRC(4, 0, CK_DIM));                       /* the beam */
        ui_r((int32_t)cx - 12, (int32_t)tp - 6, 24, HRC(6, 2, CK_DIM));          /* the headstock */
        pen_oval(cx + 34.0f, (float)y0 + 5.0f + 9.0f * k8, 9.0f * k8, 9.0f * k8, K_FAINT);   /* the wheel */
        for (int k = 0; k <= 8; k++)             /* (its crown, rounded) */
            pen_to(&a, cx - 20.0f + 5.0f * (float)k, tp - 5.0f * k8 * fm_sin_turns(0.0625f * (float)k), ink);
        pen_up(&a);
        for (int k = 0; k <= 16; k++) {          /* (its waist, then the flare to the lip) */
            float t = (float)k / 16.0f, t2 = t * t, hw = 20.0f + 6.0f * t + 15.0f * t2 * t2 * t, x = cx + sw * t;
            pen_to(&a, x - hw, tp + t * ht, ink);
            pen_to(&b, x + hw, tp + t * ht, ink);
        }
        cv_line((int32_t)(cx + sw - 41.0f), (int32_t)(tp + ht), (int32_t)(cx + sw + 41.0f), (int32_t)(tp + ht), ink);
        cv_line((int32_t)(cx + sw - 38.0f), (int32_t)(tp + ht - 4.0f), (int32_t)(cx + sw + 38.0f), (int32_t)(tp + ht - 4.0f),
                K_DIM);                                                         /* (its sound bow) */
        sx = cx + sw + 39.0f - 22.0f * pos;
        sy = tp + ht - 8.0f;
        dx = cx + sw - 30.0f;
        dy = tp + ht - 8.0f;
    } else if (m == 3) {                         /* a wine glass: its rim an ellipse breathing in and out (its mode) */
        float rim = (float)y0 + 14.0f * k8, rx = 26.0f + 3.0f * sh, bh = 36.0f * k8;
        pen_oval(cx, rim, rx, 4.0f - 1.5f * sh, ink);
        for (int k = 0; k <= 14; k++) {
            float u = (float)k / 14.0f, hw = rx * fm_sqrtf(fm_maxf(1.0f - u * u, 0.0f)) * (1.0f - 0.1f * u);
            pen_to(&a, cx - hw, rim + u * bh, ink);
            pen_to(&b, cx + hw, rim + u * bh, ink);
        }
        cv_line((int32_t)cx, (int32_t)(rim + bh), (int32_t)cx, y0 + h - 8, ink);
        pen_oval(cx, (float)(y0 + h - 7), 16.0f, 2.5f, ink);
        sx = cx + rx * (1.0f - 2.0f * pos);
        sy = rim;
        dx = cx - rx * 0.6f;
        dy = rim + bh * 0.5f;
    } else if (m == 4) {                         /* a plate seen from above, sand gathering on its nodal lines */
        float pl = cx - 70.0f, pt = (float)y0 + 12.0f, pw = 140.0f, ph = (float)h - 26.0f;
        int na = 1 + (int)(pos * 6.0f), nb = na + 2;
        cv_frame((int32_t)pl, (int32_t)(pt + sh), (int32_t)pw, (int32_t)ph, 3, ink, K_BG);
        for (int gx = 1; gx < 36; gx++)
            for (int gy = 1; gy < 14; gy++) {
                float u = (float)gx / 36.0f, v = (float)gy / 14.0f;
                float z = fm_sin_turns(0.5f * (float)na * u) * fm_sin_turns(0.5f * (float)nb * v) -
                          fm_sin_turns(0.5f * (float)nb * u) * fm_sin_turns(0.5f * (float)na * v);
                if (fm_fabsf(z) < 0.12f + 0.1f * lv)
                    ui_r((int32_t)(pl + u * pw), (int32_t)(pt + sh + v * ph), 1, HRC(1, 0, lv > 0.1f ? CK_NOW : CK_DIM));
            }
        sx = pl + pw * pos;
        sy = pt;
        dx = pl + pw * 0.85f;
        dy = pt + sh;
    } else if (m == 5) {                         /* a string between its pegs, its first two modes */
        float l = cx - 80.0f, len = 160.0f, sy0 = cy + 10.0f;
        ui_r((int32_t)l - 6, (int32_t)sy0 - 8, 6, HRC(16, 2, CK_DIM));
        ui_r((int32_t)(l + len), (int32_t)sy0 - 8, 6, HRC(16, 2, CK_DIM));
        for (int k = 0; k <= 24; k++) {
            float u = (float)k / 24.0f;
            pen_to(&a, l + u * len, sy0 + 9.0f * sh * fm_sin_turns(0.5f * u) +
                                    3.0f * lv * fm_sin_turns(u) * fm_sin_turns((float)f * 0.21f), ink);
        }
        sx = l + pos * len;
        sy = sy0;
        dx = l + len * 0.92f;
        dy = sy0;
    } else if (m == 8) {                         /* a singing bowl on its cushion, its rim breathing (its pairs beat) */
        float rim = cy - 10.0f * k8, rx = 40.0f + 3.0f * sh, bh = 26.0f * k8;
        pen_oval(cx, rim, rx, 5.0f - 2.0f * sh, ink);
        for (int k = 0; k <= 14; k++) {
            float u = (float)k / 14.0f, hw = rx * fm_sqrtf(fm_maxf(1.0f - u * u * 0.85f, 0.0f));
            pen_to(&a, cx - hw, rim + u * bh, ink);
            pen_to(&b, cx + hw, rim + u * bh, ink);
        }
        cv_line((int32_t)(cx - 15.0f), (int32_t)(rim + bh), (int32_t)(cx + 15.0f), (int32_t)(rim + bh), ink);
        ui_r((int32_t)cx - 30, (int32_t)(rim + bh + 1.0f), 60, HRC((int32_t)(8.0f * k8) + 2, 4, CK_DIM));   /* its cushion */
        sx = cx + rx * (1.0f - 2.0f * pos);
        sy = rim;
        dx = cx - rx * 0.5f;
        dy = rim + bh * 0.6f;
    } else {                                     /* a gong on its frame, its rim trembling */
        float gy = cy + 6.0f * k8, r = 28.0f * k8;
        ui_r((int32_t)cx - 52, y0 + 4, 104, HRC(2, 0, CK_DIM));
        ui_r((int32_t)cx - 52, y0 + 4, 2, HRC(h - 6, 0, CK_DIM));
        ui_r((int32_t)cx + 50, y0 + 4, 2, HRC(h - 6, 0, CK_DIM));
        cv_line((int32_t)cx - 16, y0 + 6, (int32_t)cx - 8, (int32_t)(gy - r), K_DIM);   /* (the cords) */
        cv_line((int32_t)cx + 16, y0 + 6, (int32_t)cx + 8, (int32_t)(gy - r), K_DIM);
        for (int k = 0; k <= 32; k++) {
            float t = (float)k / 32.0f, rr = r + 2.0f * sh * fm_sin_turns(3.0f * t + (float)f * 0.05f);
            pen_to(&a, cx + rr * fm_sin_turns(t + 0.25f), gy + rr * fm_sin_turns(t), ink);
        }
        pen_oval(cx, gy, 7.0f * k8, 7.0f * k8, ink);
        pen_oval(cx, gy, (18.0f + 2.0f * lv) * k8, (18.0f + 2.0f * lv) * k8, K_FAINT);
        sx = cx - r * (1.0f - 2.0f * pos) * 0.9f;
        sy = gy;
        dx = cx + r * 0.5f;
        dy = gy + r * 0.6f;
    }
    if (dp > 0.08f)                              /* damp: a felt pad on it */
        ui_r((int32_t)(dx - 2.0f - 7.0f * dp), (int32_t)dy - 3, (int32_t)(4.0f + 14.0f * dp), HRC(6, 3, CK_DIM));
    if (lv > 0.05f)                              /* bright: sparks off the struck place */
        for (int k = 0; k < 2 + (int)(br * 6.0f); k++) {
            float an = 0.55f + 0.4f * ((float)k / 7.0f) + 0.03f * fm_sin_turns((float)f * 0.13f + (float)k),
                  r0 = 6.0f, r1 = 6.0f + (4.0f + 12.0f * br) * lv;
            cv_line((int32_t)(sx + r0 * fm_sin_turns(an + 0.25f)), (int32_t)(sy - r0 * fm_sin_turns(an)),
                    (int32_t)(sx + r1 * fm_sin_turns(an + 0.25f)), (int32_t)(sy - r1 * fm_sin_turns(an)), K_FAINT);
        }
    if (ex == 0) {                               /* the mallet: down on the strike, lifting as it rings; its head soft
                                                  * and fuzzy, or small and hard */
        float lift = (1.0f - lv) * 14.0f * k8, hr = 3.0f + 3.0f * (1.0f - hd), hy = sy - 3.0f - hr - lift;
        cv_linef(sx + 26.0f, sy - 30.0f * k8 - lift * 0.5f, sx + 2.0f, hy, K_DIM, 2.0f);
        cv_dotf(sx, hy, hr, K_NOW);
        if (hd < 0.6f)                           /* (yarn) */
            for (int k = 0; k < 10; k++) {
                float t = (float)k / 10.0f, fz = hr + 1.0f + (0.6f - hd) * 3.0f * (0.5f + 0.5f * fm_sin_turns(t * 3.0f + (float)f * 0.05f));
                ui_r((int32_t)(sx + fz * fm_sin_turns(t + 0.25f)), (int32_t)(hy + fz * fm_sin_turns(t)), 1, HRC(1, 0, CK_DIM));
            }
    } else if (ex == 1) {                        /* a breath: specks drifting in */
        for (int k = 0; k < 10; k++) {
            float t = (float)k / 10.0f + (float)f * 0.02f;
            t -= fm_floorf(t);
            cv_dotf(sx - 34.0f + 30.0f * t, sy - 12.0f + 8.0f * t + 3.0f * fm_sin_turns(t * 2.0f + (float)k * 0.3f),
                    1.2f, lv > 0.1f ? K_NOW : K_DIM);
        }
    } else {                                     /* the bow, sawing across the struck place */
        float o = (8.0f + 18.0f * lv) * fm_sin_turns((float)f * 0.03f);
        cv_line((int32_t)(sx - 40.0f + o), (int32_t)sy - 3, (int32_t)(sx + 40.0f + o), (int32_t)sy - 3, K_NOW);
        cv_line((int32_t)(sx - 40.0f + o), (int32_t)sy - 8, (int32_t)(sx + 40.0f + o), (int32_t)sy - 6, K_DIM);
        ui_r((int32_t)(sx + 36.0f + o), (int32_t)sy - 9, 7, HRC(7, 2, CK_DIM));
    }
}
/* tartan: the chord as an aurora (after Chordism's): over a few twinkling stars on the background, each voice a curtain of
 * light in the track's ink, hanging at its place in the field, its foot higher for a higher note,
 * as tall and bright as its level (the morphs: the relative levels read first), drifting as the sound plays (pic_f: at
 * rest in silence), more by sway; the chord's name above */
static void tt_curtain(float cx, float half, float foot0, float level, uint16_t ink, float t, float seed, int32_t ytop)
{
    if (level <= 0.01f)
        return;
    for (int32_t x = ((int32_t)(cx - half) + 1) & ~1; x <= (int32_t)(cx + half); x += 2) {   /* (two pixels a column) */
        float u = ((float)x - cx) / half, env, sway;
        int32_t foot, hgt, a0;
        if (x < 0 || x >= 239 || u <= -1.0f || u >= 1.0f)
            continue;
        env = 1.0f - u * u;
        sway = fm_sin_turns((float)x * 0.011f + t * 0.21f + seed) * 0.5f + fm_sin_turns((float)x * 0.031f - t * 0.37f + seed * 2.0f) * 0.5f;
        foot = (int32_t)(foot0 + 5.0f * sway);
        hgt = (int32_t)(level * env * (42.0f + 30.0f * (0.5f + 0.5f * fm_sin_turns((float)x * 0.02f + t * 0.13f + seed * 3.0f))));
        if (foot - hgt < ytop)
            hgt = foot - ytop;
        a0 = (int32_t)(255.0f * fm_minf(1.2f * env, 1.0f) * (0.6f + 0.4f * level));
        for (int32_t y = 0; y <= hgt; y++) {     /* bright at the foot, fading upward (the square of the way up) */
            int32_t k = hgt - y, a = a0 * k / (hgt + 1) * k / (hgt + 1);
            cv_blend(x, foot - y, ink, (uint32_t)a);
            cv_blend(x + 1, foot - y, ink, (uint32_t)a);
        }
        cv_blend(x, foot, K_TEXT, (uint32_t)(80.0f * env * level));   /* (the bright hem) */
        cv_blend(x + 1, foot, K_TEXT, (uint32_t)(80.0f * env * level));
    }
}
static void pic_tartan(const uint8_t *p)
{
    const int32_t x0 = 0, y0 = 24, w = 240, h = PIC_H;
    const uint32_t f = pic_f;
    float semis[4], lvl[4], pan[4], top = 12.0f, t = (float)f * (0.03f + 0.05f * (float)p[TP_KSUB] / 127.0f);
    float life = 0.35f + 0.65f * pic_lvl;
    const uint16_t ink[4] = {K_NOW, K_NOW, K_NOW, K_NOW};   /* (the track's own ink, every voice: its place, height and
                                                      * brightness tell them apart) */
    tartan_voices(p, semis, lvl, pan);
    for (uint32_t i = 0; i < 22u; i++) {         /* the stars, a few twinkling */
        uint32_t r = (i + 7u) * 2654435761u, a = 60u + (r >> 25);
        if ((r >> 12 & 3u) == 0)
            a = (uint32_t)((float)a * (0.55f + 0.45f * fm_sin_turns((float)f * 0.011f + (float)(r & 255u) * 0.01f)));
        cv_blend((int32_t)(r % 240u), y0 + (int32_t)((r >> 8) % (uint32_t)(h / 2)), K_TEXT, a);
    }
    for (int k = 0; k < 4; k++)
        top = fm_maxf(top, semis[k]);
    for (int k = 0; k < 4; k++) {
        float cx = (float)(x0 + 18) + pan[k] * (float)(w - 36), foot = (float)(y0 + h - 8) - semis[k] / top * (float)(h / 3);
        tt_curtain(cx, 40.0f, foot, lvl[k] * life, ink[k], t, (float)k * 0.37f, y0 + 2);
    }
}
static void pic_tulle(const uint8_t *p)
{
    const int32_t x0 = 8, y0 = 24, w = SLV_W, h = PIC_H;
    int idx = smp_index(p);
    const smp_t *sm = smp_get(idx);
    int32_t wy = y0 + 20 + LARGE, wh = h - 30, cy = wy + wh / 2;
    char t[40], *e;
    if (!sm) {
        smp_none(x0 + w / 2, cy, idx);
        return;
    }
    {
        int ms = (int)(10.0f * fm_exp2f((float)p[TP_X1] * (5.643856f / 127.0f)) + 0.5f);
        int gs = (int)(2.0f * fm_exp2f((float)p[TP_X2] * (4.906891f / 127.0f)) + 0.5f);
        e = s_cat(t, sm->name);
        ui_tf(x0, y0 + 2, t, FWCAP(FT_XS, w - 90, CK_TEXT, 0));
        e = bpe_cat(num_i(gs, t), S_GRAINS_S);
        s_cat(num_i(ms, e), T(_ms));
        ui_t(x0 + w, y0 + 2, t, FSPEC(FT_XS, AL_R, CK_DIM));
    }
    smp_columns(idx, sm, SLV_W, 0);
    {
        float n = (float)sm->n, pos = (float)p[TP_E2] * (1.0f / 127.0f), spr = (float)p[TP_E3] * (0.5f / 127.0f);
        float ms = 10.0f * fm_exp2f((float)p[TP_X1] * (5.643856f / 127.0f));
        int32_t xp = (int32_t)(pos * (float)w), xa = (int32_t)((pos - spr) * (float)w), xb = (int32_t)((pos + spr) * (float)w);
        int32_t gw = (int32_t)(ms * 0.001f * (float)sm->rate * (float)w / n);
        xa = xa < 0 ? 0 : xa;
        xb = xb > w - 1 ? w - 1 : xb;
        if (xb > xa)
            ui_r(x0 + xa, wy, xb - xa + 1, HRC(wh, 0, CK_TINT));
        ui_hline(x0, cy, w);
        for (int32_t x = 0; x < w; x++) {
            smp_col(x0, x, cy, wh, x >= xa && x <= xb ? K_NOW : K_FAINT);
        }
        ui_r(x0 + xp - 3 < x0 ? x0 : x0 + xp - 3, wy, 6, HRC(6, 3, CK_TEXT));
        for (int k = 0; k < tl_ng; k++) {            /* each grain sounding: a line where it reads, as tall as it is
                                                      * loud (its window rising and falling) */
            int32_t gx = (int32_t)((float)tl_gpos[k] * (float)w / n), gh = 4 + tl_glvl[k] * (wh - 4) / 255;
            if (gx >= 0 && gx < w) {
                ui_r(x0 + gx - 1, cy - gh / 2, 3, HRC(gh, 0, CK_TEXT));
                ui_r(x0 + gx - 3, cy - gh / 2 - 3, 7, HRC(7, 3, CK_TEXT));   /* (its head: easy to follow) */
            }
        }
        gw = gw < 2 ? 2 : gw > w - xp ? w - xp : gw;
        ui_r(x0 + xp, wy + wh + 3, gw, HRC(2, 0, CK_TEXT));  /* a grain's length */
        if (p[TP_E4])                                 /* the scan moves on: an arrow after the position */
            ui_t(x0 + xp + 12 > x0 + w - 6 ? x0 + w - 6 : x0 + xp + 12, wy + wh + 1, ">", FSPEC(FT_LXS, AL_C, CK_DIM));
    }
}
/* the slice engine: the loop's waveform cut by its slice lines (where it plays them: smp_cut_at), each slice's gated
 * part drawn and what the gate leaves out faint; what plays tinted and bright (its own start and end: an edit since
 * moves neither), a line where it plays; a dot on slice 1 (the root's). Above: the loop's name and bars (or its own
 * speed), the count or the slice playing. The Slices page's: the slice selected shaded, its start a line with a dot, and
 * of x2 .. x16 the part around it, an arrow at a side where there is more; above, "edited" (the track has its own
 * points) and "5 of 11". Its view moves by quarters of the picture, so the start moves in it as it is turned and few
 * turns decode another part */
typedef struct {
    const smp_t *sm;
    smp_pts_t pt;
    int idx, ns, from, sel, sl;                      /* the slice selected, the one playing (its start is in it), -1 none */
    int32_t vw, vx, px, a, b;                        /* the whole sample's columns, the first one shown; in the picture:
                                                      * the position (-1: none in it), what plays (b 0: nothing) */
    int16_t cx[SMP_NCUT + 1u];                       /* each cut's column in the picture, the end's too */
} slv_t;
static int32_t slv_col(const slv_t *v, int32_t at)   /* sample at's column: a cut's, where it is one */
{
    for (int k = 0; k <= v->ns; k++)
        if ((int32_t)smp_cut_at(v->pt, v->sm->n, v->ns, k) == at)
            return v->cx[k];
    return (int32_t)((float)at * (float)v->vw / (float)v->sm->n) - v->vx;
}
static uint32_t slv_make(slv_t *v, const uint8_t *p, int trk)   /* what the picture shows: all of it is in the hash */
{
    const int page = ui.page == P_SUB, e2 = page ? SL_CUSTOM : p[TP_E2];
    uint32_t h;
    synth_slice_t q;
    h = (uint32_t)(v->idx = smp_index(page ? proj.trk[trk].par : p));   /* (the page's: the knob's, as its edits are
                                                  * for; one that is missing has a name too) */
    v->sm = smp_get(v->idx);
    if (!v->sm)
        return h;
    v->pt.n = 0;
    v->from = CUTS_EVEN;
    if (e2 == SL_CUSTOM)
        v->pt = engine_cuts_pts(trk, v->sm, &v->from);
    v->ns = sl_slices(v->pt, e2);                /* (read once, the last cut the picture's end: whatever a bank sent
                                                  * meanwhile does to the others, the columns stay within) */
    v->sel = v->sl = v->px = -1;
    v->a = v->b = v->vx = 0;
    v->vw = SLV_W;
    if (page && cuts_smp(trk)) {
        v->sel = ui.sl_k < v->ns ? ui.sl_k : v->ns - 1;
        v->vw <<= ui.sl_zoom;
        v->vx = clampi((int)smp_cut_at(v->pt, (uint32_t)v->vw, v->ns, v->sel) - SLV_W * 3 / 8, 0, v->vw - SLV_W) /
                (SLV_W / 4) * (SLV_W / 4);
    }
    for (int k = 0; k < v->ns; k++)
        h = hash_u(h, (uint32_t)(v->cx[k] = (int16_t)((int32_t)smp_cut_at(v->pt, (uint32_t)v->vw, v->ns, k) - v->vx)));
    v->cx[v->ns] = (int16_t)(v->vw - v->vx);
    if (engine_slice_at(trk, &q) && q.smp == v->idx) {
        while (v->sl + 1 < v->ns && (int32_t)smp_cut_at(v->pt, v->sm->n, v->ns, v->sl + 1) <= q.a)
            v->sl++;
        v->a = slv_col(v, q.a);
        v->b = slv_col(v, q.b);
        v->px = (int32_t)((float)q.pos * (float)v->vw / (float)v->sm->n) - v->vx;
        if (v->px >= SLV_W || v->px < 0)
            v->px = -1;
        if (v->a >= SLV_W || v->b <= 0)          /* (out of the picture: it is not drawn again for it) */
            v->a = v->b = 0;
    }
    h = hash_u(hash_u(h, (uint32_t)v->px), (uint32_t)v->a << 16 ^ (uint32_t)v->b);
    h = hash_u(h, (uint32_t)(v->sel + 1) | (uint32_t)(page ? 0 : v->sl + 1) << 8 | (uint32_t)v->ns << 16 |
                      (uint32_t)v->from << 24 | (uint32_t)page << 28);
    return hash_u(hash_u(h, (uint32_t)v->vx << 16 | (uint32_t)v->vw), (uint32_t)smp_gen);
}
static void slv_tint(int32_t x0, int32_t y, int32_t h, int32_t a, int32_t b, uint16_t c)   /* columns a .. b - 1 in it */
{
    a = a < 0 ? 0 : a;
    b = b > SLV_W ? SLV_W : b;
    if (b > a)
        cv_rect(x0 + a, y, b - a, h, c);
}
static void pic_slice(const uint8_t *p, const slv_t *v)
{
    const int32_t x0 = 8, y0 = 24, h = PIC_H;
    const int page = ui.page == P_SUB;
    const smp_t *sm = v->sm;
    const int16_t *cx = v->cx;
    const int32_t w = SLV_W;
    int32_t wy = y0 + 20 + LARGE, wh = h - 22, cy = wy + wh / 2, sx = 0;
    int32_t gate = (p[TP_E4] > 127 ? 127 : p[TP_E4]) * 1000 / 127;
    char t[40], *e;
    if (gate < 20)
        gate = 20;                                   /* (as the engine: 2 % at least) */
    if (!sm) {
        smp_none(x0 + w / 2, cy, v->idx);
        return;
    }
    e = s_cat(t, sm->name);
    const int prep = smp_preparing(v->idx);
    if (page) {
        if (v->from == CUTS_TRK)
            bpe_cat(e, S_EDITED);
    } else if (prep) {                               /* (its copies being made: its picture comes with them) */
        prep_s(s_cat(e, ", "), prep);
    } else if (sm->bars) {
        e = s_num(e, ", ", sm->bars);
        e = s_cat(e, sm->bars > 1 ? T(_bars) : T(_bar));
    }
    ui_tf(x0, y0 + 2, t, FWCAP(FT_XS, w - 76, CK_TEXT, 0));
    if (page ? v->sel >= 0 : v->sl >= 0) {
        e = s_num(t, page ? "" : T(slice_), (uint32_t)(page ? v->sel : v->sl) + 1u);
        s_num(e, T(_of_), (uint32_t)v->ns);
    } else {
        bpe_cat(num_s((uint32_t)v->ns, t), S_SLICES);
    }
    ui_t(x0 + w, y0 + 2, t, FSPEC(FT_XS, AL_R, page || v->sl >= 0 ? CK_TEXT : CK_DIM));
    smp_columns(v->idx, sm, v->vw, v->vx);
    if (v->sel < 0)
        sx = cx[0];
    else {
        slv_tint(x0, wy, wh, cx[v->sel], cx[v->sel + 1], K_PANEL2);
        sx = cx[v->sel];
    }
    slv_tint(x0, wy, wh, v->a, v->b, K_TINT);
    ui_hline(x0, cy, w);
    for (int32_t x = 0, k = 0; x < w; x++) {
        while (x >= cx[k + 1])                       /* (k < ns: cx[ns] is w or more) */
            k++;
        int on = x >= v->a && x < v->b;
        int32_t a = on ? v->a : cx[k], b = on ? v->b : cx[k + 1], in = x >= a && (x - a) * 1000 < gate * (b - a);   /* (before slice 1: none) */
        smp_col(x0, x, cy, wh, !in ? K_FAINT : on ? K_NOW : K_DIM);
    }
    for (int k = cx[0] <= 0; k < v->ns; k++)         /* the cuts: a gap through the wave, a tick above and below */
        if (cx[k] >= 0 && cx[k] < w) {
            ui_r(x0 + cx[k], wy, 1, HRC(wh, 0, CK_BG));
            ui_r(x0 + cx[k], wy, 1, HRC(3, 0, CK_LINE));
            ui_r(x0 + cx[k], wy + wh - 3, 1, HRC(3, 0, CK_LINE));
        }
    if (v->sel >= 0)
        ui_r(x0 + sx, wy, 1, HRC(wh, 0, CK_TEXT));
    if (v->px >= 0)
        ui_r(x0 + v->px, wy, 1, HRC(wh, 0, CK_TEXT));
    ui_r(x0 + clampi(sx - 3, 0, w - 6), wy, 6, HRC(6, 3, CK_TEXT));   /* slice 1; the page's: the one selected */
    for (int32_t j = 0; j < 4; j++) {                /* more to its left, to its right */
        if (v->vx > 0)
            ui_r(x0 - 8 + j, cy - j, 1, HRC(2 * j + 1, 0, CK_DIM));
        if (v->vx < v->vw - w)
            ui_r(x0 + w + 7 - j, cy - j, 1, HRC(2 * j + 1, 0, CK_DIM));
    }
}

/* the drumline: eleven pads, each key's model, the shown one ringed, hits flashing */
static uint8_t pad_lvl[NDRUM];                       /* each pad's flash as draw_engine last eased it */
static uint32_t pad_a(int k) { return pad_lvl[k] >= 200u ? 16u : pad_lvl[k] * 16u / 200u; }   /* its ink, of 16 */
static uint32_t pad_ms[NDRUM];                       /* when it was last hit (0: never) */
static int pad_hit(int k) { return pad_ms[k] && plat_ms() - pad_ms[k] < 70u; }   /* just now: its key's flash */
/* the selected kit's hits, once a frame (leds): the flashes ease out by 0.6 a millisecond (10 a frame at 60 frames a
 * second), however often this runs */
static void drum_fade(void)
{
    static uint32_t fade_ms, fade_acc;
    uint32_t now = plat_ms(), el = now - fade_ms, d;
    fade_ms = now;
    fade_acc += (el > 1000u ? 1000u : el) * 3u;
    d = fade_acc / 5u;
    fade_acc %= 5u;
    for (int k = 0; k < NDRUM; k++) {
        uint32_t v = eng_drum_hit[k];
        if (v > pad_lvl[k])                          /* (a hit since the last frame) */
            pad_ms[k] = now | 1u;
        eng_drum_hit[k] = (uint8_t)(v > d ? v - d : 0u);
        pad_lvl[k] = eng_drum_hit[k];                /* (what the pads draw: the engine may hit again meanwhile) */
    }
}
static void pic_drumline(const uint8_t *p, int silent)
{
    const int32_t x0 = 0, y0 = 28, w = 240, h = MAIN_H - 34;
    const int32_t pw = (w + 4) / 6, ph = (h + 4) / 2;   /* (4 px between the pads, none at the sides) */
    for (int k = 0; k < DL_NSOUND; k++) {
        int32_t x = x0 + (k % 6) * (w + 4) / 6, y = y0 + (k / 6) * ph;
        if (silent) {                                /* a silent kit: the pads faint and bare, under kit_silent_veil */
            cv_rect(x, y, pw - 4, ph - 4, col_mix(K_PANEL, K_BG, 10));
            continue;
        }
        uint32_t a = pad_a(k);                       /* the flash fades (a retrigger brightens it: no dark frame
                                                      * between two hits); the text dark on a pad lit past half */
        uint16_t base = k == ui.dsound ? K_PANEL2 : K_PANEL;
        NAMES(PAD_NAME, NDM, "kick", "snare", "hat", "clap", "shakr", "tamb", "strng", "cong", "tom", "fm",
                             "smpl", "xkick", "xsnr", "xhat", "xclap", "xtom", "xrim", "xfm",
                             "xnois", "clang", "sophi", "9kick", "9snr", "9tom", "9rim", "9clap",
                             "9hat", "9opn", "9ride", "9crsh");
        NAMES(PAD4_NAME, NDM, "kick", "snr", "hat", "clap", "shk", "tmb", "strg", "cga", "tom", "fm",
                              "smp", "xkck", "xsnr", "xhat", "xclp", "xtom", "xrim", "xfm",
                              "xnoi", "clng", "soph", "9kck", "9snr", "9tom", "9rim", "9clp",
                              "9hat", "9opn", "9rid", "9crs");   /* (large type: four letters at most) */
        const char *nm = nm_at(LARGE ? PAD4_NAME : PAD_NAME, p[TP_DRUM(k, DP_MODEL)] % NDM);
        char t[4];
        cv_round(x, y, pw - 4, ph - 4, 4, col_mix(base, K_NOW, a));
        if (k == ui.dsound)
            cv_frame(x, y, pw - 4, ph - 4, 4, K_SEL, col_mix(K_PANEL2, K_NOW, a));
        if (LARGE) {                                 /* large type: the name alone, the pads in the black keys' order */
            const felucca_font_t *pf = &FONT_XS;     /* (its letters 1 px closer, else 15 px, 2 px left each side) */
            loom_track = text_w(pf, nm) > pw - 9;
            if (text_w(pf, nm) > pw - 9)
                pf = &LFONT_S, loom_track = 0;
            text_c(x + (pw - 4) / 2, cap_y(y, ph - 4, pf), pf, nm, a >= 8u ? K_BG : K_TEXT);
            loom_track = 0;
            continue;
        }
        {
            int32_t tw = ui_tw(FT_XS, nm);
            text_fit(tw <= pw - 8 ? x + (pw - 4 - tw) / 2 : x + 3, y + (ph - 4) / 2 - 6, &FONT_XS, nm, pw - 8,
                     a >= 8u ? K_BG : K_TEXT);
        }
        num_s((uint32_t)k + 1u, t);
        ui_t(x + 3, y, t, FSPEC(FT_XS, AL_L, a >= 8u ? CK_BG : CK_FAINT));
    }
}
static void pic_clock(int trk)                       /* (the clock eases out: its speed follows the sound up at once and
                                                      * down over ~half a second, so a picture slows to rest, not stops) */
{
    static uint32_t last;
    static float ft, spd;
    static int shown = -1;
    float q = (float)ui_peak[trk] * (1.0f / 16383.5f);   /* (meters_take's) */
    if (trk != shown) {                              /* another track: its own level and speed, not the last one's fade */
        shown = trk;
        pic_lvl = 0.0f;
        spd = q > 0.005f ? 1.0f : 0.0f;
    }
    pic_lvl = fm_maxf(fm_minf(q * 2.0f, 1.0f), pic_lvl * 0.86f);
    if (pic_lvl < 0.01f)
        pic_lvl = 0.0f;
    spd += ((pic_lvl > 0.0f ? 1.0f : 0.0f) - spd) * (pic_lvl > 0.0f ? 0.5f : 0.06f);
    if (spd < 0.02f && pic_lvl <= 0.0f)
        spd = 0.0f;
    ft += spd * (float)(ui.frame - last);
    if (ft >= 16777216.0f)                           /* (a float counts whole frames exactly to 2^24) */
        ft -= 16777216.0f;
    pic_f = (uint32_t)ft;
    last = ui.frame;
}
/* a track's parameters as they sound now: its own, a lock's or a motion's value over each (engine_live): what the
 * pages' pictures draw, so a recorded motion moves them as it plays back (one buffer: one track at a time) */
static const uint8_t *par_now(int trk)
{
    static uint8_t now[NTP];
    const uint8_t *par = proj.trk[trk].par;
    for (int i = 0; i < NTP; i++) {
        int lv = engine_live(trk, i);
        now[i] = lv >= 0 ? (uint8_t)lv : par[i];
    }
    for (int k = 0; mv.of == trk && k < 2; k++)  /* MOD VIEW: a mod envelope's knob where it sounds (the scan's frame) */
        if (mv.mp[k] >= 0 && mv.mp[k] < NTP) {
            const tp_info_t *in = tp_info_par(mv.mp[k], par);
            now[mv.mp[k]] = (uint8_t)clampi(now[mv.mp[k]] + f_floor(mv.moff[k] + 0.5f), in->lo, in->hi);
        }
    return now;
}
/* the MIDI engine: a MIDI port in the middle, lit as a note goes out; its eight knobs' values as thin bars either
 * side, four and four, each with its CC under it, the page's four bright */
static void pic_midi(const uint8_t *p, int second, int hit)
{
    const int32_t x0 = 8, y0 = 30;
    static const int8_t PIN[5][2] = {{-13, 0}, {-9, -9}, {0, -13}, {9, -9}, {13, 0}};   /* DIN-5, 180 degrees */
    int32_t cx = 120, cy = y0 + 30;
    char t[8];
    for (int k = 0; k < 8; k++) {
        int v = p[k < 4 ? TP_E1 + k : TP_X1 + k - 4], hb = 1 + v * 55 / 127, on = (k >= 4) == (second != 0);
        int32_t x = k < 4 ? x0 + k * 24 : 2 * cx - 4 - x0 - (7 - k) * 24;   /* (the right four: the left's mirror) */
        ui_r(x, y0, 4, HRC(56, 2, CK_LINE));
        ui_r(x, y0 + 56 - hb, 4, HRC(hb, 2, on ? CK_NOW : CK_FAINT));
        num_s(p[midi_cc_par(k)] % NMIDI_CC, t);
        ui_t(x + 2, y0 + 62, t, FSPEC(FT_XS, AL_C, on ? CK_TEXT : CK_DIM));
    }
    cv_box(cx - 25, cy - 25, WHR(50, 50, 25), hit > 40 ? K_NOW : K_LINE);
    cv_box(cx - 21, cy - 21, WHR(42, 42, 21), hit > 40 ? K_NOW : K_BG);
    ui_r(cx - 3, cy + 18, 6, HRC(5, 1, hit > 40 ? CK_BG : CK_LINE));   /* the key */
    for (int i = 0; i < 5; i++)
        ui_r(cx + PIN[i][0] - 2, cy + PIN[i][1] - 2, 5, HRC(5, 2, hit > 40 ? CK_BG : CK_TEXT));
}
/* a silent kit (three kits sound at once): over its faint pads (pic_drumline PIC_VEILED), a box saying why */
static void kit_silent_veil(void)
{
    const int32_t x0 = 0, y0 = 28, w = 240, h = MAIN_H - 34;
    int32_t bw = w - 40, bh = LARGE ? 64 : 46, bx = x0 + (w - bw) / 2, by = y0 + (h - bh) / 2;
    ui_fr(bx, by, bw, HFR(bh, 6, CK_REC, CK_PANEL2));
    ui_t(bx + bw / 2, by + (LARGE ? 8 : 6), T(SILENT), FSPEC(FT_B, AL_C, CK_REC));
    ui_tb(bx + bw / 2, by + (LARGE ? 36 : 26), S_ONLY_3_KITS_PLAY, FSPEC(FT_S, AL_C, CK_TEXT));
}
static void draw_engine(int trk)
{
    int eg = proj.trk[trk].par[TP_ENGINE] % NENGINE;
    const uint8_t *p = par_now(trk);
    slv_t slv;
    uint32_t h;
    if (!main_r0)                                    /* (its clock moves once a frame, not once a strip) */
        pic_clock(trk);
    h = hash_tag2(0xE0u, (uint32_t)trk | (uint32_t)eg << 4 | (uint32_t)ui.dsound << 8 |
                                          (eg == EG_SAMPLE || eg == EG_SLICE || eg == EG_TULLE ? 0u : (pic_f / 2) << 12));
    h = hash_bytes(hash_u(h, (uint32_t)(pic_lvl * 32.0f)), p + TP_E1, 4);
    switch (eg) {
#if LOOM_CARD
    case EG_MULTI: {                                 /* (its regions coming in, the keys it sounds, the keys' octave) */
        uint32_t on[4];
        for (int r = 0; r < MS_NREG; r++)
            h = hash_u(h, (uint32_t)synth_ms[r].inst | (synth_ms[r].e ? 0x100u : 0u) | (uint32_t)synth_ms[r].lokey << 9);
        engine_trk_notes(trk, on);
        for (int i = 0; i < 4; i++)
            h = hash_u(h, on[i]);
        h = hash_u(h, (uint32_t)ui.oct + 8u);
        break;
    }
#endif
    case EG_ACID:                                    /* (its picture draws its filter page too) */
        h = hash_u(h, (uint32_t)p[TP_CUT] | (uint32_t)p[TP_RES] << 8 | (uint32_t)p[TP_FENV] << 16 | (uint32_t)p[TP_D] << 24);
        break;
    case EG_MIDI:                                    /* (the second page's values, the eight CCs, which page; port hit) */
        if (!main_r0)
            eng_midi_hit[trk] = (uint8_t)(eng_midi_hit[trk] > 20 ? eng_midi_hit[trk] - 20 : 0);
        h = hash_u(h, eng_midi_hit[trk] > 40);
        for (int k = 0; k < 8; k++)
            h = hash_u(h, (uint32_t)p[k < 4 ? TP_E1 + k : TP_X1 + k - 4] | (uint32_t)p[midi_cc_par(k)] << 8 |
                              (uint32_t)ui.page << 16);
        break;
    case EG_SAMPLE:
    case EG_SLICE:
    case EG_TULLE: {                                 /* (the bank, outline, sample length, card copy progress, per-mode state) */
        const int si = smp_index(p);
        const smp_t *sw = smp_get(si);
        h = hash_u(hash_u(h, (uint32_t)smp_user_count() << 16 ^ smp_user_bytes() ^ (uint32_t)smp_has_outline(si) << 20),
                   sw ? sw->n : 0u);
        if (eg == EG_TULLE) {
            h = hash_u(h, (uint32_t)p[TP_X1] | (uint32_t)p[TP_X2] << 8);
            tl_ng = engine_tulle_grains(trk, tl_gpos, tl_glvl, TL_SHOWN);
            for (int k = 0; k < tl_ng; k++)
                h = hash_u(h, (uint32_t)tl_gpos[k] >> 6 | (uint32_t)(tl_glvl[k] >> 4) << 24);
        } else {
            h = hash_u(h, (uint32_t)smp_preparing(si));
            h = hash_u(h, eg == EG_SAMPLE ? (uint32_t)p[TP_X1] | (uint32_t)p[TP_X2] << 8 | (uint32_t)ui.page << 16
                                          : slv_make(&slv, p, trk));
        }
        break;
    }
    case EG_DRUMLINE:                                /* (the flashes: drum_fade) */
        for (int k = 0; k < DL_NSOUND; k++)
            h = hash_u(h, p[TP_DRUM(k, DP_MODEL)] | pad_a(k) << 8);
        h = hash_u(h, eng_kit_silent >> trk & 1u);
        break;
    case EG_JACQUARD: h = hash_u(h, smp_gen); break;  /* (a user table's bank) */
    case EG_TARTAN:                                  /* (its Morph page and second page are drawn too, the conductor's
                                                      * chord) */
        h = hash_bytes(h, p + TP_KSYNC, 4);
        h = hash_u(hash_u(h, seq.brain_chord), (uint32_t)seq.brain_key | (uint32_t)seq.brain_scale << 8);
        /* fall through */
    case EG_LACE:
        h = hash_bytes(h, p + TP_X1, 4);
        break;
    case EG_KNIT:                                    /* (osc 2 and which page: Engine and Osc 2 share the picture) */
        h = hash_u(hash_u(h, (uint32_t)p[TP_X1] | (uint32_t)p[TP_X2] << 8 | (uint32_t)p[TP_O2FINE] << 16 |
                                 (uint32_t)p[TP_O2WAVE] << 24), (uint32_t)p[TP_O2SHAPE] | (uint32_t)(ui.page == P_OSC2) << 8);
        break;
    default: break;
    }
    h = hash_s(h, proj.trk[trk].name);
    if (!begin_main(h))
        return;
    const int32_t nx = ui_t(2, 2, nm_at(EG_NAME, eg), FSPEC(FT_B, AL_L, CK_TEXT));
    {
        char t[24], *e;
        const char *sub = 0;
        const int32_t sx = nx + 10;
        if (eg == EG_KNIT) {                         /* the page's oscillator: osc 1, or osc 2's tuning */
            int st = clampi((int)p[TP_X1] - 64, -24, 24), ct = (int)p[TP_O2FINE] - 64;
            if (ui.page != P_OSC2)
                s_cat(t, T(osc_1));
            else if (!p[TP_X2])
                bpe_cat(t, S_OSC_2_IS_OFF);
            else {
                e = s_cat(t, T(osc_2_));
                if (st)
                    e = s_cat(num_i(st, s_cat(e, st > 0 ? "+" : "")), T(_st));
                else
                    e = bpe_cat(e, S_IN_UNISON);
                if (ct)
                    s_cat(num_i(ct, s_cat(e, ct > 0 ? ", +" : ", ")), T(_ct));
            }
            sub = t;
        } else if (eg == EG_TARTAN) {                /* its chord */
            sub = nm_at(tp_info(TP_E1, EG_TARTAN)->names, p[TP_E1] % TT_NCHORD);
        } else if (eg == EG_LACE) {                  /* what sets it ringing */
            NAMES(LACE_HOW, 3, "struck", "blown", "bowed");
            sub = nm_at(LACE_HOW, p[TP_X1] % 3);
        } else if (eg == EG_MIDI) {                  /* where its notes and CCs go */
            bpe_cat_num(t, S_CHANNEL, (uint32_t)trk + 1u);
            sub = t;
        }
        if (sub)
            ui_t(sx, 6, sub, FSPEC(FT_S, AL_L, CK_DIM));
    }
    {
        char nm[NAME_LEN + 1];
        for (int i = 0; i < NAME_LEN; i++)
            nm[i] = proj.trk[trk].name[i];
        nm[NAME_LEN] = 0;
        if (nm[0])
            ui_t(239, 3, nm, FSPEC(FT_S, AL_R, CK_DIM));
    }
    switch (eg) {
    case EG_JACQUARD: pic_wave(p); break;
    case EG_RAYON: pic_rayon(p); break;
    case EG_BELLOWS: pic_organ(p); break;
    case EG_SAMPLE: pic_sample(p); break;
    case EG_SLICE: pic_slice(p, &slv); break;
    case EG_TULLE: pic_tulle(p); break;
    case EG_CANE: pic_cane(p); break;
    case EG_LACE: pic_lace(p); break;
    case EG_TARTAN: pic_tartan(p); break;
    case EG_VOILE: pic_voile(p); break;
    case EG_KNIT: pic_knit(p, ui.page == P_OSC2); break;
    case EG_MIDI: pic_midi(p, ui.page == P_SUB, eng_midi_hit[trk]); break;
    case EG_ACID: pic_acid(p); break;
#if LOOM_CARD
    case EG_MULTI: pic_multi(p, trk); break;
#endif
    default:                                         /* the kit: the pads fill the band */
    {
        int silent = eng_kit_silent >> trk & 1u;     /* a fourth kit: no drum unit for it (engine.c NDL) */
        pic_drumline(p, silent);
        if (silent)
            kit_silent_veil();
    }
        break;
    }
}

/* the aux tracks' pages */
/* the conductor's chips at cy, their numbers at ty: how each track follows (26 px, 4 between them) */
static void brain_chips(int src, int32_t cy, int32_t ty)
{
    for (int i = 0; i < NTRK; i++) {
        int32_t x = i * 61 / 2;
        int m = proj.trk[i].par[TP_BRAIN] % NBM;
        char t[12];
        num_s((uint32_t)i + 1u, t);
        if (src == i + 1) {                          /* the FOLLOW track: the chords come from it */
            cv_box(x, cy, WHR(26, 22, 5), trk_ink(i));
            ui_t(x + 13, ty, t, FSPEC(FT_B, AL_C, CK_BG));
            continue;
        }
        if (m == BM_DIATONIC || m == BM_HARMONY)
            ui_r(x, cy, 26, HRC(22, 5, CK_TEXT));
        else
            ui_fr(x, cy, 26, HFR(22, 5, m == BM_TRANSPOSE || m == BM_DEGREE ? CK_TEXT : CK_LINE, CK_BG));
        if (m >= BM_HARMONY)                         /* the harmony modes: a bar under the number */
            ui_r(x + 8, cy + 18, 10, HRC(2, 0, m == BM_HARMONY ? CK_BG : CK_TEXT));
        ui_t(x + 13, ty, t, FSPEC(FT_B, AL_C, m == BM_DIATONIC || m == BM_HARMONY ? CK_BG : m ? CK_TEXT : CK_FAINT));
    }
}
static void brain_tones(int32_t xr, int32_t y, uint32_t chord)   /* the active chord: the tones harmony plays */
{
    char cb[24], *q = cb;
    *q = 0;
    for (int i = 0; i < SN; i++) {
        int v = (int)(chord >> (8 * i) & 0xFFu);
        if (!v)
            continue;
        if (q != cb)
            q = s_cat(q, " ");
        q = s_cat(q, nm_at(NOTE_NAME, v % 12));
    }
    ui_t(xr, y, cb, FSPEC(FT_XS, AL_R, CK_FAINT));
}
/* a page's title (FONT_B) and the line that says what it does: today under it; large type, right-aligned on the title's
 * line when it fits there (else under it). Returns the y under them */
static int32_t title_sub(const char *title, const char *sub, uint16_t sc)
{
    int32_t tw = ui_t(1, LY(4, cap_y(0, 26, &FONT_B)), title, FSPEC(FT_B, AL_L, CK_TEXT));
    if (!LARGE) {
        cv_text(1, 24, F_CAP, sub, sc);
        return 40;
    }
    if (tw + 10 + ui_tw(FT_LXS, sub) <= 238) {
        text_r(239, cap_y(0, 26, F_CAP), F_CAP, sub, sc);
        return 28;
    }
    cv_text(1, 25, F_CAP, sub, sc);
    return 40;
}
#define title_sub_b(title, at, sc) title_sub(title, TXT(at), sc)
static void draw_brain(void)
{
    const uint8_t *p = proj.trk[AUX_BRAIN].par;
    int key = seq.brain_key % 12, sc = seq.brain_scale % NBS, deg = (int8_t)seq.brain_deg, src = p[TP_E1] % 9u;
    uint32_t chord = seq.brain_chord;
    uint32_t h = hash_u(hash_tag2(0xB0u, (uint32_t)key | (uint32_t)sc << 4 |
                                          (uint32_t)(deg + 64) << 8 | (uint32_t)src << 16 | (uint32_t)ui.page << 20 |
                                          (uint32_t)p[TP_E4] << 26), chord);
    char t[48], *e;
    int named = 0;                                   /* (the headline names the chord) */
    for (int i = 0; i < NTRK; i++)
        h = hash_u(h, proj.trk[i].par[TP_BRAIN] | (uint32_t)is_drum(i) << 4);
    if (!begin_main(h))
        return;
    {                                                /* the headline: the chord when it has a name ("Am7", then
                                                      * "in C major" smaller), else, or on the scene's home triad, the
                                                      * key and scale */
        uint8_t nt[SN];
        int n = 0, root = 0, sh;
        for (int i = 0; i < SN; i++)
            if (chord >> (8 * i) & 0xFFu)
                nt[n++] = (uint8_t)(chord >> (8 * i));
        sh = brain_headline_shape(nt, n, &root);
        named = sh;
        e = sh ? s_cat(s_cat(t, nm_at(NOTE_NAME, root)), nm_at(CH_SUF, sh - 1)) : t;
        if (sh) {
            const int32_t x = ui_t(1, LY(4, 0), t, LARGE ? FCAP(FT_B, AL_L, CK_TEXT, 26) : FSPEC(FT_L, AL_L, CK_TEXT));
            s_cat(s_cat2(s_cat(t, T(in_)), nm_at(NOTE_NAME, key), " "), nm_at(BS_NAME, sc));
            ui_t(x + 8, LY(14, 8), t, LARGE ? FSPEC(FT_LS, AL_L, CK_DIM) : FSPEC(FT_LXS, AL_L, CK_DIM));
        } else {
            s_cat(s_cat2(e, nm_at(NOTE_NAME, key), " "), nm_at(BS_NAME, sc));
            ui_t(1, LY(4, 0), t, LARGE ? FCAP(FT_B, AL_L, CK_TEXT, 26) : FSPEC(FT_L, AL_L, CK_TEXT));
        }
    }
    if (!LARGE && src) {
        s_cat(bpe_cat(t, S_CHORDS_FROM), nm_at(TRACK_NAME, src - 1));
        ui_t(239, 6, t, FSPEC(FT_LXS, AL_R, CK_DIM));
    }
    if (ui.page == P_PLAY) {
        ui_tb(1, LY(44, 28), S_PRESS_BLACK_KEYS_1_TO_8_TO_ROUTE_TRACKS, FSPEC(FT_LXS, AL_L, CK_DIM));
    } else if (ui.page == P_SUB) {
        if (!src) {
            ui_tb(1, LY(34, 29), S_WITH_FOLLOW_OFF_THE_CONDUCTOR_S, FSPEC(FT_LXS, AL_L, CK_DIM));
            ui_tb(1, LY(48, 41), S_OWN_KEYS_AND_STEPS_SET_THE_CHORDS, FSPEC(FT_LXS, AL_L, CK_DIM));
        } else if (is_drum(src - 1)) {
            bpe_cat(s_cat(t, nm_at(TRACK_NAME, src - 1)), S_IS_A_KIT_SO_IT_HAS_NO_NOTES);
            ui_t(1, LY(40, 29), t, FSPEC(FT_LXS, AL_L, CK_REC));
        } else {
            bpe_cat(s_cat(t, nm_at(TRACK_NAME, src - 1)), S_S_NOTES_SET_THE_CHORD);
            ui_t(1, LY(34, 29), t, FSPEC(FT_LXS, AL_L, CK_DIM));
            ui_tb(1, LY(48, 41), S_CHORDS_OR_BASS_IT_FOLLOWS_NOTHING, FSPEC(FT_LXS, AL_L, CK_DIM));
        }
    } else {
        int32_t r = 239, ky = LARGE ? 30 : src ? 20 : 6;
        e = bpe_cat(t, S_DEGREE);
        if (deg > 0)
            e = s_cat(e, "+");
        num_i(deg, e);
        ui_t(LY(1, 239), LY(44, 0), t,
             LARGE ? FCAP(FT_B, AL_R, deg ? CK_NOW : CK_DIM, 26) : FSPEC(FT_B, AL_L, deg ? CK_NOW : CK_DIM));
        if (p[TP_E4]) {
            const char *ln = nm_at(LINK_NAME, p[TP_E4] % 9);
            ui_t(r, ky, ln, FSPEC(FT_XS, AL_R, CK_DIM));
            r -= ui_tw(FT_XS, ln) + 4;
            ui_tb(r, ky, S_HEARD_ON, FSPEC(FT_XS, AL_R, CK_FAINT));
            r -= ui_tw(FT_XS, T(heard_on)) + 8;
        }
        if (chord && !(LARGE && named))              /* the active chord: the tones harmony plays (large type: the
                                                      * headline's name alone, no room for both) */
            brain_tones(LARGE ? r : 239, LY(44, 30), chord);
    }
    if (!LARGE || ui.page != P_SUB) {
        const uint16_t cap = src && !LARGE ? S_TRACKS_THAT_FOLLOW_THE_SOURCE_IN_COLOR
                                                                   : S_TRACKS_THAT_FOLLOW;
        ui_tb(1, !LARGE ? 70 : ui.page == P_PLAY ? 42 : 36, cap, FSPEC(FT_LXS, AL_L, CK_DIM));
    }
    {
        const int32_t cy = !LARGE ? 86 : ui.page == P_PLAY || ui.page == P_SUB ? 58 : 52;
        brain_chips(src, cy, LY(90, cap_y(cy, 22, &FONT_B)));
    }
}
/* Throws: the octave once, as both octaves throw the same: each key named, its two lights the drums' (the lower
 * octave's keys) and the melodic tracks' (the upper's) (#86) */
static void punch_lights(int32_t cx, int32_t y, int32_t w, int d, int m, uint32_t off)
{
    ui_r(cx - w - 1, y, w, HRC(6, 2, d ? CK_NOW : off));
    ui_r(cx + 1, y, w, HRC(6, 2, m ? CK_NOW : off));
}
static void draw_punch(void)
{
    enum { WP = 34 };                                /* the white keys' pitch */
    const int32_t ky = LY(38, 31), wh = LY(50, 34), bh = LY(30, 21);   /* the keys' top, their heights (large type: a
                                                      * band of 82 px, the names small) */
    const uint32_t dm = eng_punch_drum, mm = eng_punch_mel;
    const int both = (ui.px_mode & (PXB_ON | PXB_HELD)) != 0;
    const uint16_t ivory = col_mix(K_TEXT, K_BG, 3), down = col_mix(K_TEXT, K_BG, 9);   /* (a key that throws: darker, its
                                                      * lights clear on it) */
    if (!begin_main(hash_tag2(0xD0u, dm ^ (mm << 12) ^ (uint32_t)both << 31)))
        return;
    punch_lights(9, LY(6, 3), 8, 1, both, CK_LINE);        /* which light is whose (white 16: a key throws at both) */
    ui_t(23, LY(1, 0), T(drums), FSPEC(FT_LXS, AL_L, CK_DIM));
    punch_lights(231, LY(6, 3), 8, both, 1, CK_LINE);
    ui_tb(217, LY(1, 0), S_MELODIC_2, FSPEC(FT_LXS, AL_R, CK_DIM));
    {                                                /* the top key's: a throw at both groups, on or off */
        const int32_t w = LY(44, 54), h = LY(16, 14), x = 121 - w / 2;
        if (both)
            ui_r(x, 0, w, HRC(h, 4, CK_NOW));
        else
            ui_fr(x, 0, w, HFR(h, 4, CK_LINE, CK_BG));
        ui_t(x + w / 2, cap_y(0, h, &FONT_XS), T(BOTH), FSPEC(FT_LXS, AL_C, both ? CK_BG : CK_DIM));
    }
    for (int b = 0; b < 2; b++)                      /* the white keys, then the black over them */
        for (int k = 0; k < 12; k++) {
            int w = 0;
            while (WHITE_K[w] < k)
                w++;
            if ((WHITE_K[w] != k) != b)
                continue;
            const int fx = punch_of_key(k) & 15, d = dm >> fx & 1u, m = mm >> fx & 1u;
            const char *n = nm_at(PUNCH_NAME, fx);
            const uint32_t c = d || m ? CK_TEXT : CK_DIM;
            if (b) {
                const int32_t cx = 1 + w * WP;
                ui_r(cx - 11, ky - 1, 22, HRC(bh + 1, 3, CK_BG));
                ui_fr(cx - 10, ky - 1, 20, HFR(bh, 3, d || m ? CK_TEXT : CK_LINE, d || m ? CK_LINE : CK_BG));
                punch_lights(cx, ky + bh - LY(11, 9), 6, d, m, d || m ? CK_BG : CK_LINE);
                ui_t(cx, ky - LY(16, 17), n, FSPEC(FT_LXS, AL_C, c));
            } else {
                const int32_t cx = 1 + w * WP + WP / 2;
                cv_round(cx - 16, ky, 32, wh, 3, d || m ? down : ivory);
                punch_lights(cx, ky + wh - LY(11, 9), 11, d, m, d || m ? CK_BG : CK_DIM);
                ui_t(cx + (w == 1 ? -2 : w == 2 ? 2 : w == 6 ? -3 : 0), ky + wh, n, FSPEC(FT_LXS, AL_C, c));   /* ("stutter"
                                                      * and "repeat", as wide as their keys: a gap between;
                                                      * "jumble": off the screen's edge) */
            }
        }
}
static void draw_play(int trk)
{
    const uint8_t *p = par_now(trk);
    uint32_t h = hash_tag2(0x9Au, (uint32_t)trk | (uint32_t)p[TP_VMODE] << 4 | (uint32_t)p[TP_ENGINE] << 16 |
                                      (uint32_t)eng_voices << 24);
    char t[40];
    if (!begin_main(h))
        return;
    uint16_t sub = p[TP_ENGINE] == EG_ACID ? S_ONE_VOICE_HELD_NOTES_SLIDE : p[TP_VMODE] % 4 == VM_POLY ? (p[TP_ENGINE] == EG_TARTAN ? S_ONE_CHORD_AT_A_TIME_WITH_A_TAIL : p[TP_ENGINE] == EG_MULTI ? S_UP_TO_10_NOTES_AT_ONCE : S_UP_TO_6_NOTES_AT_ONCE)
                 : p[TP_VMODE] % 4 == VM_MONO ? S_ONE_VOICE_EVERY_KEY_RESTARTS_IT
                 : p[TP_VMODE] % 4 == VM_RETRIG ? S_ONE_VOICE_EACH_NOTE_FROM_SILENCE : S_ONE_VOICE_HELD_KEYS_GLIDE;
    const int32_t ty = title_sub_b(nm_at(tp_info_par(TP_VMODE, p)->names, p[TP_VMODE] % 4), sub, K_DIM);
    for (int v = 0; v < NVOICE; v++)                 /* (the sixteen across the band) */
        ui_r(v * 76 / 5, ty + 8, 12, HRC(12, 3, v < eng_voices ? CK_NOW : CK_LINE));
    bpe_cat_num(t, S_VOICES_SOUNDING, (uint32_t)eng_voices);
    ui_t(1, ty + 28, t, FSPEC(FT_XS, AL_L, CK_DIM));
}
/* Play 2: the track's volume alone, a wedge of sixteen bars lit up to it (as the knob turns, or motion moves it) */
static void draw_volume(int trk)
{
    int v = par_now(trk)[TP_VOLUME], lit = (v * 16 + 63) / 127;
    uint32_t h = hash_tag2(0x0Du, (uint32_t)trk | (uint32_t)v << 4);
    int32_t top, base;
    if (!begin_main(h))
        return;
    top = title_sub_b(T(volume), S_THIS_SOUND_S_LEVEL_BEFORE_MIX, K_DIM) + 8;
    base = MAIN_H - 10;
    for (int i = 0; i < 16; i++) {                   /* (each bar taller: louder to the right) */
        int32_t bh = 6 + (base - top - 6) * i / 15;
        ui_r(i * 229 / 15, base - bh, 11, HRC(bh, 3, i < lit ? CK_NOW : CK_LINE));
    }
}
/* a MIDI track's Play 2: the sound's octave, five places, the one now lit */
static void draw_play2(int trk)
{
    static const uint16_t WHAT[5] = {S_TWO_OCTAVES_DOWN_SUB, S_AN_OCTAVE_DOWN_BASS, S_AS_PLAYED, S_AN_OCTAVE_UP, S_TWO_OCTAVES_UP};
    int o = proj.trk[trk].par[TP_OCT] % 5;
    uint32_t h = hash_tag2(0x0Cu, (uint32_t)trk | (uint32_t)o << 4);
    if (!begin_main(h))
        return;
    title_sub_b(T(octave), WHAT[o], K_DIM);
    for (int i = 0; i < 5; i++) {
        int x = i * 99 / 2;
        ui_r(x, 52, 42, HRC(24, 5, i == o ? CK_NOW : CK_LINE));
        ui_t(x + 21, 57, nm_at(OCT_N, i), FSPEC(FT_XS, AL_C, i == o ? CK_BG : CK_DIM));
    }
}
/* orbit's Sub page: the FM index from the note's start over two seconds (fall, floor), and how keyscale lowers it
 * up the keyboard (a second, fainter curve: two octaves up) */
static void draw_rayon_fall(int trk)
{
    const uint8_t *p = par_now(trk);
    int fl = p[TP_X1], fo = p[TP_X2], ks = p[TP_X3];
    uint32_t h = hash_tag2(0x0Fu, (uint32_t)trk | (uint32_t)fl << 4 | (uint32_t)fo << 12 |
                                                    (uint32_t)ks << 20);
    float tau = 0.02f * fm_exp2f((float)fl * (7.64f / 127.0f)), floor_ = (float)fo / 127.0f;
    float hi = fm_exp2f(-2.0f * (float)ks / 127.0f);
    const int32_t x0 = 0, y0 = 40, w = 240, hh = LY(60, 41);
    pen_t pa = {0}, pb = {0};
    if (!begin_main(h))
        return;
    ui_tb(1, 6, fl ? S_THE_BRIGHTNESS_FALLS : S_THE_BRIGHTNESS_HOLDS, FSPEC(FT_B, AL_L, CK_TEXT));
    ui_tb(1, 24, fl ? S_FROM_THE_NOTE_S_START_OVER_TWO_SECONDS : S_TURN_FM_DECAY_UP_TO_MAKE_IT_FALL, FSPEC(FT_LXS, AL_L, CK_DIM));
    ui_hline(x0, y0 + hh, w);
    for (int i = 0; i <= w; i++) {
        float t = 2.0f * (float)i / (float)w, e = fl ? floor_ + (1.0f - floor_) * fm_expf(-t / tau) : 1.0f;
        pen_to(&pb, (float)(x0 + i), (float)(y0 + hh) - e * hi * (float)hh, K_FAINT);
        pen_to(&pa, (float)(x0 + i), (float)(y0 + hh) - e * (float)hh, K_NOW);
    }
}
/* knit's wave at phase fr (0..1), as pic_knit draws it: osc 1's (its wave knob: saw .. square .. pulse), or osc 2's
 * (osc2: its own wave, O2W_*) */
static float knit_y(float fr, const uint8_t *p, int osc2)
{
    int w = osc2 ? p[TP_O2WAVE] % NO2W : O2W_SAME;
    float wv = (float)p[w == O2W_SAME ? TP_E1 : TP_O2SHAPE] / 127.0f;
    float mix = wv < 0.5f ? wv * 2.0f : 1.0f, pw = wv < 0.5f ? 0.5f : 0.5f - (wv - 0.5f) * 0.8f;
    if (w == O2W_TRI)
        return fr < 0.5f ? 4.0f * fr - 1.0f : 3.0f - 4.0f * fr;
    if (w == O2W_SINE)
        return fm_sin_turns(fr);
    return (1.0f - 2.0f * fr) + ((fr < pw ? 1.0f : -1.0f) - (1.0f - 2.0f * fr)) * mix;
}
/* knit's Levels page (P_SUB): its layers stacked, each as tall as its level: the wave (faint: the first page's), osc 2
 * at its interval (its own wave), the sub an octave down, the noise */
static void draw_knit_x(int trk)
{
    const uint8_t *p = par_now(trk);
    int st = clampi((int)p[TP_X1] - 64, -24, 24);
    uint32_t h = hash_tag2(0xA4u, (uint32_t)trk | (uint32_t)p[TP_X1] << 4 | (uint32_t)p[TP_X2] << 12 |
                                                    (uint32_t)p[TP_X3] << 20);
    float ratio = fm_exp2f((float)st * (1.0f / 12.0f)), lv[4] = {1.0f, (float)p[TP_X2] / 127.0f, (float)p[TP_X3] / 127.0f,
                                                                   (float)p[TP_X4] / 127.0f};
    NAMES(OSC_ROW, 4, "wave", "osc 2", "sub", "noise");
    uint32_t r = 12345u;
    char t[24];
    h = hash_u(h, p[TP_X4]);
    h = hash_u(h, (uint32_t)p[TP_E1] | (uint32_t)p[TP_O2WAVE] << 8 | (uint32_t)p[TP_O2SHAPE] << 16);
    if (!begin_main(h))
        return;
    for (int l = 0; l < 4; l++) {
        pen_t pn = {0};
        float cy = (float)MY(14 + l * 26), amp = (float)MY(10) * lv[l];   /* (large type: the rows closer) */
        ui_t(1, (int32_t)cy - LY(6, 7), nm_at(OSC_ROW, l), FSPEC(FT_LXS, AL_L, lv[l] > 0.0f ? CK_DIM : CK_FAINT));
        for (int32_t x = 0; x <= 192; x++) {
            float ph = (float)x / 192.0f * 3.0f * (l == 1 ? ratio : l == 2 ? 0.5f : 1.0f), fr = ph - fm_floorf(ph), y;
            if (l == 2)
                y = fm_sin_turns(ph);
            else if (l == 3)
                r = r * 1664525u + 1013904223u, y = (float)(int32_t)r * (1.0f / 2147483648.0f);
            else
                y = knit_y(fr, p, l == 1);
            pen_to(&pn, (float)(48 + x), cy - y * amp, l == 0 ? K_FAINT : K_NOW);
        }
    }
    if (st)
        num_i(st, bpe_cat(t, st > 0 ? S_OSC_2 : S_OSC_2_2)), s_cat(t + s_len(t), T(_st));
    else
        bpe_cat(t, S_OSC_2_IN_UNISON);
    ui_t(239, LY(100, 71), t, FSPEC(FT_LXS, AL_R, CK_DIM));
}
/* knit's Mod page (P_KMOD): osc 2 (bright) over osc 1 (faint), two of osc 1's cycles, synced (starting again with
 * each of osc 1's) or free; with a sweep, osc 2 at the filter envelope's top too (faint); under them two cycles of the
 * sub's wave (its type) */
static void draw_knit_mod(int trk)
{
    const uint8_t *p = par_now(trk);
    int st = clampi((int)p[TP_X1] - 64, -24, 24), sync = p[TP_KSYNC] != 0, sw = p[TP_KSWEEP], cr = p[TP_KCROSS];
    int sub = p[TP_KSUB] % NKS;
    uint32_t h = hash_tag2(0xA8u, (uint32_t)trk | (uint32_t)p[TP_X1] << 4 | (uint32_t)sync << 12 |
                                                    (uint32_t)sw << 13 | (uint32_t)cr << 20);
    float ratio = fm_exp2f((float)st * (1.0f / 12.0f)), top = ratio * fm_exp2f((float)sw * (1.0f / 12.0f));
    float cy = (float)MY(32), amp = (float)MY(20), sy = (float)MY(84), samp = (float)MY(10);
    pen_t a = {0}, b = {0}, c = {0}, d = {0};
    char t[48], *e;
    h = hash_u(hash_u(h, (uint32_t)sub | (uint32_t)p[TP_E1] << 4 | (uint32_t)p[TP_O2WAVE] << 12),
               (uint32_t)p[TP_O2SHAPE]);
    if (!begin_main(h))
        return;
    ui_t(1, (int32_t)cy - LY(6, 7), T(osc_2), FSPEC(FT_LXS, AL_L, CK_DIM));
    ui_t(1, (int32_t)sy - LY(6, 7), T(sub), FSPEC(FT_LXS, AL_L, CK_DIM));
    for (int32_t x = 0; x <= 192; x++) {
        float ph = (float)x / 96.0f, fr = ph - fm_floorf(ph);   /* (osc 1: two cycles) */
        float q = sync ? fr * ratio : ph * ratio, q2 = sync ? fr * top : ph * top;
        pen_to(&a, (float)(48 + x), cy - knit_y(fr, p, 0) * amp, K_FAINT);
        if (sw)
            pen_to(&c, (float)(48 + x), cy - knit_y(q2 - fm_floorf(q2), p, 1) * amp, K_FAINT);
        pen_to(&b, (float)(48 + x), cy - knit_y(q - fm_floorf(q), p, 1) * amp, K_NOW);
        {   /* the sub: two of its own cycles (its name says how far down) */
            float s = ph, sf = s - fm_floorf(s);
            float y = sub == KS_SINE ? fm_sin_turns(s) : sf < (sub == KS_LOW_PULSE ? 0.25f : 0.5f) ? 1.0f : -1.0f;
            pen_to(&d, (float)(48 + x), sy - y * samp, K_NOW);
        }
    }
    e = s_cat(t, sync ? T(synced) : T(free));
    if (sw)
        e = s_cat(num_i(sw, bpe_cat(e, S_SWEEP)), T(_st));
    if (cr)
        num_i((cr * 100 + 64) / 128, bpe_cat(e, S_CROSS));
    ui_t(239, LY(56, 44), t, FSPEC(FT_LXS, AL_R, CK_DIM));
}
/* rayon's Ops page (P_KMOD): its four operators as boxes, each with its ratio, the modulators (dim) above what they
 * move, the carriers (bright) on the bottom row into the output line, op 4's feedback a loop when it is up; ops 3 and 4
 * faint when off */
static void draw_rayon_ops(int trk)
{
    /* per mode (RO_*): op 1..4's column and row (0 top .. 3 bottom), what modulates each (bit j: op j + 1), the
     * carriers */
    static const uint8_t POS[NRO][4][2] = {{{1, 3}, {1, 2}, {2, 3}, {2, 2}}, {{1, 3}, {1, 2}, {1, 1}, {1, 0}},
                                           {{0, 3}, {0, 2}, {2, 3}, {2, 2}}};
    static const uint8_t MOD[NRO][4] = {{0x2, 0, 0, 0}, {0x2, 0x4, 0x8, 0}, {0x2, 0, 0x8, 0}};
    static const uint8_t CAR[NRO] = {0x1, 0x1, 0x5};
    const uint8_t *p = par_now(trk);
    int ro = p[TP_ROPS] % NRO, fb = p[TP_RFB];
    uint32_t h = hash_tag2(0xA9u, (uint32_t)trk | (uint32_t)ro << 4 | (uint32_t)p[TP_RRATIO] << 8 |
                                                    (uint32_t)(fb > 0) << 16 | (uint32_t)p[TP_E2] << 20);
    int32_t bw = 40, bh = 16, rs = LY(20, 18), cs = LY(60, 44), ox = LY(50, 0), oy = LY(8, 6), bx[4], by[4];
    char rt[4][12], num[16], unit[6], cap[48];
    if (!begin_main(h))
        return;
    s_cat(rt[0], "1");
    tp_text(TP_E2, p[TP_E2], EG_RAYON, num, unit);
    s_cat(rt[1], num);
    tp_text(TP_RRATIO, p[TP_RRATIO], EG_RAYON, num, unit);
    s_cat(rt[2], num);
    s_cat(rt[3], num);
    for (int k = 0; k < 4; k++)
        bx[k] = ox + POS[ro][k][0] * cs, by[k] = oy + POS[ro][k][1] * rs;
    for (int d = 0; d < 4; d++)
        for (int s = 0; s < 4; s++)
            if (MOD[ro][d] >> s & 1u)
                cv_linef((float)(bx[s] + bw / 2), (float)(by[s] + bh), (float)(bx[d] + bw / 2), (float)by[d], K_DIM, 1.2f);
    {
        int32_t lo = 9999, hi = 0, yo = oy + 3 * rs + bh + 5;
        for (int k = 0; k < 4; k++)
            if (CAR[ro] >> k & 1u) {
                ui_r(bx[k] + bw / 2, by[k] + bh, 1, HRC(yo - by[k] - bh, 0, CK_DIM));
                lo = bx[k] + bw / 2 < lo ? bx[k] + bw / 2 : lo;
                hi = bx[k] + bw / 2 > hi ? bx[k] + bw / 2 : hi;
            }
        ui_r(lo, yo, hi - lo + 1, HRC(1, 0, CK_DIM));
    }
    if (ro && fb) {                                  /* op 4's feedback: a loop on its right */
        int32_t fx = bx[3] + bw, fy = by[3] + bh / 2;
        ui_r(fx, fy, 6, HRC(1, 0, CK_DIM));
        ui_r(fx + 6, by[3] - 4, 1, HRC(fy - by[3] + 5, 0, CK_DIM));
        ui_r(bx[3] + bw / 2, by[3] - 4, fx + 6 - bx[3] - bw / 2, HRC(1, 0, CK_DIM));
        ui_r(bx[3] + bw / 2, by[3] - 4, 1, HRC(4, 0, CK_DIM));
    }
    for (int k = 0; k < 4; k++) {
        int car = CAR[ro] >> k & 1u, off = !ro && k >= 2;
        if (off)
            continue;
        ui_r(bx[k], by[k], bw, HRC(bh, 3, car ? CK_NOW : CK_PANEL2));
        ui_t(bx[k] + bw / 2, by[k] + (bh - 12) / 2, rt[k], FSPEC(FT_LXS, AL_C, car ? CK_BG : CK_DIM));
    }
    bpe_cat(cap, ro == RO_OFF ? S_OPS_1_AND_2_ONLY : ro == RO_STACK ? S_N_3_AND_4_MODULATE_THE_PAIR : S_TWO_PAIRS_SIDE_BY_SIDE);
    ui_t(239, LY(100, 2), cap, FSPEC(FT_LXS, AL_R, CK_DIM));
}
/* tulle's Grain page (P_KMOD): a grain's window as its shape makes it (synth.c tl_win: its peak from the middle toward
 * its start), and the share of the grains played backwards: arrows, forward and back, as many of each */
static void draw_tulle_grain(int trk)
{
    const uint8_t *p = par_now(trk);
    int sh = p[TP_KSYNC], rv = p[TP_KSWEEP];
    uint32_t h = hash_tag2(0xAAu, (uint32_t)trk | (uint32_t)sh << 4 | (uint32_t)rv << 12);
    float att = 0.5f - 0.47f * (float)sh / 127.0f, x0 = 0.0f, w = 240.0f, base = (float)MY(70), hh = (float)MY(56);
    pen_t pn = {0};
    char t[32];
    if (!begin_main(h))
        return;
    ui_hline((int32_t)x0, (int32_t)base, (int32_t)w);
    for (int i = 0; i <= 240; i++) {
        float ph = (float)i / 240.0f, u = ph < att ? 0.5f * ph / att : 0.5f + 0.5f * (ph - att) / (1.0f - att);
        float v = 4.0f * u * (1.0f - u);
        pen_to(&pn, x0 + (float)i, base - v * v * hh, K_NOW);
    }
    {   /* ten grains as arrows: the backward ones by the knob's share */
        int back = (rv * 10 + 63) / 127;
        for (int k = 0; k < 10; k++)
            ui_t(12 + k * 24, LY(80, 54), k < 10 - back ? ">" : "<", FSPEC(FT_LXS, AL_C, k < 10 - back ? CK_DIM : CK_NOW));
    }
    bpe_cat(num_i((rv * 100 + 63) / 127, bpe_cat(t, sh < 20 ? S_SMOOTH : sh < 90 ? S_SHARP : S_PLUCKED)), S_REVERSE);
    ui_t(239, LY(100, 71), t, FSPEC(FT_LXS, AL_R, CK_DIM));
}
/* acid's Sub page: its drive (TP_X1 amount, TP_X2 off / soft / rat; bass303.c drive_block) on two cycles of a sine,
 * the input faint and what comes out bright, each scaled to the picture's height (the shape, not the level) */
static __attribute__((noinline)) void draw_acid_x(void)
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    int ty = p[TP_X2] % 3;
    float d = (float)p[TP_X1] / 127.0f, g = ty == 1 ? fm_exp2f(d * 24.0f * 0.166096405f) : 1.0f + d * 40.0f;
    float cy = (float)MY(54), amp = (float)MY(34), y[193], top = 0.0f;
    uint32_t h = hash_tag2(0xA7u, (uint32_t)trk | (uint32_t)p[TP_X1] << 4 | (uint32_t)ty << 12 |
                                                    (uint32_t)p[TP_X3] << 16);
    pen_t a = {0}, b = {0};
    char t[32];
    if (!begin_main(h))
        return;
    for (int x = 0; x <= 192; x++) {                 /* the curve, then its height to scale it to the picture */
        float v = fm_sin_turns((float)x / 96.0f), u = v * g;
        if (ty == 1)
            u = fm_tanhf(u + 0.15f) - 0.14888503f;   /* soft: tanh, a little asymmetric */
        else if (ty == 2) {
            float x2 = u * u, sq = fm_rsqrtf(1.0f + x2 * x2);
            u *= sq * fm_rsqrtf(sq);                 /* rat: x / (1 + x^4)^(1/4) */
        } else
            u = v;
        y[x] = u;
        top = fm_maxf(top, fm_fabsf(u));
    }
    ui_hline(48, (int32_t)cy, 192);
    for (int x = 0; x <= 192; x++) {
        pen_to(&a, (float)(48 + x), cy - fm_sin_turns((float)x / 96.0f) * amp, K_FAINT);
        pen_to(&b, (float)(48 + x), cy - y[x] / (top > 0.0f ? top : 1.0f) * amp, ty && d > 0.0f ? K_NOW : K_DIM);
    }
    ui_t(1, MY(20), T(in), FSPEC(FT_LXS, AL_L, CK_FAINT));
    ui_t(1, MY(34), T(out), FSPEC(FT_LXS, AL_L, ty && d > 0.0f ? CK_NOW : CK_DIM));
    if (!ty || d <= 0.0f)
        bpe_cat(t, S_DRIVE_OFF);
    else
        num_i((int32_t)(d * 100.0f + 0.5f), s_cat2(s_cat(t, T(drive_)), ty == 1 ? T(soft) : T(rat), " ")), s_cat(t + s_len(t), " %");
    ui_t(1, LY(100, 71), t, FSPEC(FT_LXS, AL_L, CK_DIM));
    ui_tb(239, LY(100, 71), S_SHAPER_SHARPENS_THE_SQUARE, FSPEC(FT_LXS, AL_R, CK_FAINT));
}
/* the Sub page: the engine's second page of knobs (TP_X1..X4): knit's Levels (its layers), rayon's fall, acid's
 * drive */
static void draw_sub(int trk)
{
    int eg = proj.trk[trk].par[TP_ENGINE];
    if (eg == EG_RAYON)
        draw_rayon_fall(trk);
    else if (eg == EG_ACID)
        draw_acid_x();
    else if (eg == EG_SAMPLE || eg == EG_SLICE || eg == EG_MIDI || eg == EG_TULLE || eg == EG_LACE || eg == EG_TARTAN ||
             eg == EG_MULTI)
        draw_engine(trk);                           /* (the sample's Loop page: the waveform, its loop marked; Slices; MIDI's
                                                  * knobs 5..8: its eight bars) */
    else
        draw_knit_x(trk);
}
/* a drum key's own envelope: its lag (flat), the attack's rise, the hold, the decay's fall (or, off, the level
 * held to the right edge: the sound's own length rules), the key's colour under it */
static __attribute__((noinline)) void env_paint(const float *px, const float *py, int n, float base)
{
    pen_t pn = {0};
    for (int i = 1; i < n; i++)                      /* under the curve, the track's colour thinned */
        for (int32_t xi = f_floor(px[i - 1] + 0.5f); xi < f_floor(px[i] + 0.5f); xi++) {
            float u = px[i] > px[i - 1] ? (xi - px[i - 1]) / (px[i] - px[i - 1]) : 0.0f;
            int32_t yt = f_floor(py[i - 1] + (py[i] - py[i - 1]) * u + 1.5f);
            if (yt < (int32_t)base)
                ui_r(xi, yt, 1, HRC((int32_t)base - yt, 0, CK_TINT));
        }
    for (int i = 0; i < n; i++)
        pen_to(&pn, px[i], py[i], K_NOW);
}
static __attribute__((noinline)) void draw_key_env(void)
{
    int trk = sel_trk(), key = ui.dsound % DL_NSOUND;
    const uint8_t *p = par_now(trk) + TP_DRUM(key, 0);
    uint32_t h = hash_tag2(0xE8u, (uint32_t)trk | (uint32_t)key << 4 | (uint32_t)p[DP_ATTACK] << 8 |
                                          (uint32_t)p[DP_HOLD] << 16 | (uint32_t)p[DP_DECAY] << 24);
    const int32_t foot = PLOT_Y + PLOT_H;
    float x0 = 0.0f, w = 240.0f, base = (float)foot, hh = base - (float)PLOT_Y, x = x0, px[48], py[48];
    int n = 0, open = p[DP_DECAY] >= 127;
    char t[48];
    h = hash_u(h, p[DP_LAG] | (uint32_t)p[DP_MODEL] << 8);
    if (!begin_main(h))
        return;
    ui_hline(0, foot, 240);
    px[n] = x, py[n++] = base;
    x += (float)p[DP_LAG] * 23.0f / 127.0f;          /* the lag */
    px[n] = x, py[n++] = base;
    {
        float a = p[DP_ATTACK] ? 2.0f + (float)p[DP_ATTACK] * 48.0f / 127.0f : 0.0f;
        for (int i = 1; i <= 8; i++)
            px[n] = x + a * (float)i / 8.0f, py[n++] = base - hh * (float)i / 8.0f;
        x += a;
    }
    x += (float)p[DP_HOLD] * 41.0f / 127.0f;         /* the hold */
    px[n] = x, py[n++] = base - hh;
    if (open) {
        const float d = x0 + w - x;              /* (none of its own: the drum's, fading as it does) */
        for (int i = 1; i <= 24; i++) {
            float u = (float)i / 24.0f;
            px[n] = x + d * u, py[n++] = base - hh * ease_exp(u);
        }
    } else {
        float d = 6.0f + (float)p[DP_DECAY] * 113.0f / 127.0f;
        for (int i = 1; i <= 24; i++) {
            float u = (float)i / 24.0f;
            px[n] = x + d * u, py[n++] = base - hh * ease_exp(u);
        }
    }
    env_paint(px, py, n, base);
    bpe_cat(s_cat(t, nm_at(DL_SOUND_NAME, key)), open ? S_AMP_ENV_OWN_LEN : S_AMP_ENV);
    ui_tf(1, foot + 3, t, FWCAP(FT_LXS, 238, CK_DIM, 0));
}
/* a filter's response in dB at x px from its cutoff (an octave every 22 px): a resonant two-pole section,
 * squared for the 24 dB types; hp mirrors it, bp is its band-pass with the peak at unity */
static float filt_db(float dx, float q, int hp, int bp, int steep)
{
    float wn = fm_exp2f(dx / 22.0f), m2;
    if (hp)
        wn = 1.0f / wn;
    m2 = (1.0f - wn * wn) * (1.0f - wn * wn) + wn * wn / (q * q);   /* 1 / |H|^2 */
    if (bp)
        m2 = m2 * q * q / (wn * wn > 1e-6f ? wn * wn : 1e-6f);
    return -3.0103f * fm_log2f(m2 > 1e-6f ? m2 : 1e-6f) * (steep ? 2.0f : 1.0f);
}
/* the y of db on a filter picture: 0 dB sits 22 px under the top, -48 dB at the bottom; a peak eases into the top
 * rather than running into it (a resonant 24 dB filter reaches +30 dB: cut off flat, it would look square) */
static float filt_y(float db, int32_t y0, int32_t hh)
{
    float s = (float)(hh - 22) / 48.0f;
    if (db > 0.0f)
        return (float)y0 + 22.0f - 22.0f * (1.0f - fm_exp2f(-db * s * (1.0f / 22.0f) * 1.4427f));
    return (float)y0 + 22.0f - db * s;
}
static __attribute__((noinline)) void filt_paint(int32_t x0, int32_t y0, int32_t w, int32_t hh, int32_t fc,
                                                 float q, int hp, int bp, int steep, float reach, int draw_env_line)
{
    float ys[241];
    pen_t pn = {0}, pe = {0};
    for (int32_t x = 0; x <= w; x++) {
        float y = filt_y(filt_db((float)(x0 + x - fc), q, hp, bp, steep), y0, hh);
        ys[x] = y < (float)y0 ? (float)y0 : y > (float)(y0 + hh) ? (float)(y0 + hh) : y;
    }
    for (int32_t x = 0; x < w; x++) {
        int32_t yt = f_floor(ys[x] + 1.5f);
        if (yt < y0 + hh)
            ui_r(x0 + x, yt, 1, HRC(y0 + hh - yt, 0, CK_TINT));
    }
    if (draw_env_line)
        for (int32_t x = 0; x <= w; x++) {
            float z = filt_y(filt_db((float)(x0 + x - fc) - reach, q, hp, bp, steep), y0, hh);
            z = z < (float)y0 ? (float)y0 : z > (float)(y0 + hh) ? (float)(y0 + hh) : z;
            pen_to(&pe, (float)(x0 + x), z, K_DIM);
        }
    for (int32_t x = 0; x <= w; x++)
        pen_to(&pn, (float)(x0 + x), ys[x], K_NOW);
}
/* a drum's filter envelope goes somewhere: its own, or the amp envelope's it follows (off: the drum's own length, flat) */
static int fenv_moves(const uint8_t *par, int key)
{
    const uint8_t *q = par + TP_DFE(key, 0), *p = par + TP_DRUM(key, 0);
    return q[DFE_A] || q[DFE_D] < 127 || p[DP_ATTACK] || p[DP_DECAY] < 127;
}
/* the Filter Env page on a kit: where the key's envelope takes its cutoff, up or down from the middle line, over time */
static void draw_key_fenv(int trk)
{
    int key = ui.dsound % DL_NSOUND;
    const uint8_t *par = par_now(trk), *p = par + TP_DRUM(key, 0), *q = par + TP_DFE(key, 0);
    const int own = q[DFE_D] < 127, off = p[DP_FTYPE] % NDF == DF_OFF, amt = (int)p[DP_FENV] - 64, flat = !fenv_moves(par, key);
    uint32_t h = hash_tag2(0xEAu, (uint32_t)trk | (uint32_t)key << 4 | (uint32_t)q[DFE_A] << 8 | (uint32_t)q[DFE_D] << 16 |
                                          (uint32_t)p[DP_FENV] << 24);
    float x0 = 0.0f, w = 240.0f, mid = (float)(PLOT_Y + PLOT_H / 2), hh = (float)(PLOT_H / 2 - 2) * (float)amt / 64.0f, x = x0, px[48], py[48], a, hd, d;
    int n = 0;
    char t[56];
    h = hash_u(h, (uint32_t)p[DP_ATTACK] | (uint32_t)p[DP_HOLD] << 8 | (uint32_t)p[DP_DECAY] << 16 | (uint32_t)off << 24);
    if (!begin_main(h))
        return;
    ui_hline(0, (int32_t)mid, 240);
    a = (float)(q[DFE_A] ? q[DFE_A] : own ? 0 : p[DP_ATTACK]);
    a = a > 0.0f ? 2.0f + a * 69.0f / 127.0f : 0.0f;
    hd = own ? 0.0f : (float)p[DP_HOLD] * 41.0f / 127.0f;
    d = flat || (!own && p[DP_DECAY] >= 127) ? 0.0f : 6.0f + (float)(own ? q[DFE_D] : p[DP_DECAY]) * 113.0f / 127.0f;
    px[n] = x, py[n++] = mid;
    for (int i = 1; i <= 8; i++)
        px[n] = x + a * (float)i / 8.0f, py[n++] = mid - hh * (float)i / 8.0f;
    x += a + hd;
    px[n] = x, py[n++] = mid - hh;
    for (int i = 1; d > 0.0f && i <= 24; i++) {
        float u = (float)i / 24.0f;
        px[n] = x + d * u, py[n++] = mid - hh * ease_exp(u);
    }
    px[n] = x0 + w, py[n] = py[n - 1], n++;
    if (amt && !off)
        env_paint(px, py, n, mid);
    else
        ui_r(0, (int32_t)mid, 240, HRC(2, 0, CK_DIM));
    bpe_cat(s_cat(t, nm_at(DL_SOUND_NAME, key)), off ? S_NO_FILTER : !amt ? S_TURN_ENV : flat ? S_TURN_DECAY : amt > 0 ? S_OPENS : S_CLOSES);
    ui_tf(1, PLOT_Y + PLOT_H + 3, t, FWCAP(FT_LXS, 238, CK_DIM, 0));
}
/* a drum key's own filter: its response at the cutoff (bright), at where the envelope takes the cutoff
 * (faint), the cutoff's mark; off: a flat line */
static void draw_key_filter(int trk)
{
    int key = ui.dsound % DL_NSOUND;
    const uint8_t *p = par_now(trk) + TP_DRUM(key, 0);
    int ft = p[DP_FTYPE] % NDF;
    uint32_t h = hash_tag2(0xF2u, (uint32_t)trk | (uint32_t)key << 4 | (uint32_t)ft << 8 |
                                          (uint32_t)p[DP_CUT] << 12 | (uint32_t)p[DP_RES] << 20);
    const int32_t x0 = 0, y0 = PLOT_Y, w = 240, hh = PLOT_H, fc = x0 + 10 + p[DP_CUT] * (w - 20) / 127;
    char t[48];
    h = hash_u(h, p[DP_FENV] | (uint32_t)p[DP_DRIVE] << 8);
    if (!begin_main(h))
        return;
    ui_hline(x0, y0 + hh, w);
    if (ft == DF_OFF) {
        ui_r(x0, y0 + 22, w, HRC(2, 0, CK_DIM));
        bpe_cat(s_cat(t, nm_at(DL_SOUND_NAME, key)), S_NO_FILTER_PRESS_PRESET_TO_ADD_ONE);
        ui_tf(1, y0 + hh + 3, t, FWCAP(FT_LXS, w, CK_DIM, 0));
        return;
    }
    filt_paint(x0, y0, w, hh, fc, 0.7f + (float)p[DP_RES] * 6.0f / 127.0f, ft == DF_HP, ft == DF_BP, 0,
               ((float)p[DP_FENV] - 64.0f) * (6.0f / 64.0f) * 22.0f, p[DP_FENV] != 64);
    ui_r(fc, y0, 1, HRC(hh, 0, CK_FAINT));
    {
        char *e = s_cat2(s_cat(t, nm_at(DL_SOUND_NAME, key)), ": ", nm_at(tp_info_par(TP_DRUM(key, DP_FTYPE), proj.trk[trk].par)->names, ft));
        if (p[DP_DRIVE])
            e = bpe_cat(e, S_DRIVEN);
        if (p[DP_FENV] != 64)
            bpe_cat(e, !fenv_moves(par_now(trk), key) ? S_ENV_SHIFTS_IT
                       : p[DP_FENV] > 64 ? S_ITS_ENV_OPENS_IT : S_ITS_ENV_CLOSES_IT);
    }
    ui_tf(1, y0 + hh + 3, t, FWCAP(FT_LXS, w, CK_DIM, 0));
}
static __attribute__((noinline)) void draw_env(int which)                      /* 0 the amp's, 1 the filter's, 2 + e mod envelope e */
{
    int trk = sel_trk(), filter = which == 1, b = which == 0 ? TP_A : filter ? TP_FA : TP_ME(which - 2, ME_A);
    const uint8_t *p = par_now(trk);
    char cap[40], num[12], unit[6];
    uint32_t h = hash_tag2(0xE7u, (uint32_t)trk | (uint32_t)which << 4 | (uint32_t)p[b] << 8 |
                                          (uint32_t)p[b + 1] << 16 | (uint32_t)p[b + 2] << 24);
    const int32_t foot = PLOT_Y + PLOT_H;
    float x0 = 0.0f, w = 240.0f, base = (float)foot, hh = base - (float)PLOT_Y, x = x0, a, d, r, s;
    float px[64], py[64], dy;
    int n = 0, st;
    h = hash_u(h, p[b + 3]);
    if (which >= 2) {                                /* a mod envelope's: "to cutoff, +50 %, loop" */
        const int e = which - 2;
        h = hash_u(h, p[TP_ME(e, ME_TGT)] | (uint32_t)p[TP_ME(e, ME_AMT)] << 8 | (uint32_t)p[TP_ME(e, ME_LOOP)] << 16);
        tp_text_par(TP_ME(e, ME_TGT), p[TP_ME(e, ME_TGT)], p, num, unit);
        if (!p[TP_ME(e, ME_TGT)])
            bpe_cat(cap, S_PRESS_SEL_TO_CHOOSE_A_TARGET);
        else {
            char *c = s_cat2(s_cat(cap, T(to_)), num, ", ");
            tp_text_par(TP_ME(e, ME_AMT), p[TP_ME(e, ME_AMT)], p, num, unit);
            c = s_cat2(c, num, unit);
            if (p[TP_ME(e, ME_LOOP)])
                s_cat(c, ", loop");
        }
    } else
        bpe_cat(cap, filter ? S_FILTER_ENVELOPE : S_AMP_ENVELOPE);
    if (is_acid(trk) && !which) {                   /* the 303's: over 3 s, the filter's opening (its attack's rise,
                                                      * its decay), an accented note's dimmer, the held note's level */
        const float ta = 0.3f * fm_exp2f(p[TP_A] * (13.28771238f / 127.0f)), td = 200.0f * fm_exp2f(p[TP_D] * (3.321928095f / 127.0f));
        const float tc = 30.0f + p[TP_S] * (2970.0f / 127.0f), tl = 30.0f + p[TP_R] * (2970.0f / 127.0f);
        pen_t pa = {0}, pc = {0}, pl = {0};
        if (!begin_main(hash_u(h, 0xAC1Du)))
            return;
        ui_hline(0, foot, 240);
        for (int32_t xi = 0; xi <= 240; xi++) {
            float ms = (float)xi * (3000.0f / 240.0f);
            float rise = 1.0f - fm_expf(-ms / ta), fl = rise * fm_expf(-ms / td), ac = fm_expf(-ms / tc);
            pen_to(&pl, x0 + (float)xi, base - hh * 0.9f * fm_expf(-ms / tl), K_LINE);
            pen_to(&pc, x0 + (float)xi, base - hh * ac * (1.0f - fm_expf(-ms / 15.0f)), K_DIM);
            if (xi)
                ui_r((int32_t)x0 + xi, (int32_t)(base - hh * fl + 1.5f), 1, HRC((int32_t)(hh * fl), 0, CK_TINT));
            pen_to(&pa, x0 + (float)xi, base - hh * fl, K_NOW);
        }
        ui_tb(1, foot + 3, S_BRIGHT_FILTER_DIM_ACCENT_LINE_LEVEL, FSPEC(FT_LXS, AL_L, CK_DIM));
        return;
    }
    st = mv.of != trk ? 0 : which >= 2 ? mv.mst[which - 2] : filter ? mv.fst : mv.ast;   /* MOD VIEW: the newest note's
                                                      * stage and level, a dot (a mod envelope's too) */
    dy = base - hh * fm_clampf(which >= 2 ? mv.mlv[which - 2] : filter ? mv.flv : mv.alv, 0.0f, 1.0f);
    /* the shape as points: each stage a curve (attack easing in, decay and release falling exponentially) */
    {
        a = 4.0f + p[b] * 70.0f / 127.0f;
        d = 4.0f + p[b + 1] * 70.0f / 127.0f;
        r = 4.0f + p[b + 3] * 70.0f / 127.0f;
        s = p[b + 2] / 127.0f;
        px[n] = x, py[n++] = base;
        for (int i = 1; i <= 12; i++) {
            float t = i / 12.0f;
            px[n] = x + a * t, py[n++] = base - hh * (1.0f - (1.0f - t) * (1.0f - t));
        }
        x += a;
        for (int i = 1; i <= 16; i++) {
            float t = i / 16.0f;
            px[n] = x + d * t, py[n++] = base - hh * (s + (1.0f - s) * ease_exp(t));
        }
        x += d;
        x = x0 + w - r;                              /* the sustain, then the release */
        px[n] = x, py[n++] = base - hh * s;
        for (int i = 1; i <= 16; i++) {
            float t = i / 16.0f;
            px[n] = x + r * t, py[n++] = base - hh * s * ease_exp(t);
        }
    }
    mv_dot = -1;
    mv_sus = st == 3 ? (mv_sus ? mv_sus : plat_ms() | 1u) : 0;
    if (st) {                                        /* the dot where its stage's curve is at its level (sustain: the
                                                      * decay's end; a release from above the sustain: its start),
                                                      * between the curve's points, so it glides rather than steps */
        int i = st == 4 ? 30 : st == 1 ? 1 : 13, e = st == 4 ? 45 : st == 1 ? 12 : 28;
        float sg = st == 1 ? -1.0f : 1.0f, g;        /* (the attack rises: its y falls) */
        while (i < e && (py[i] - dy) * sg < 0.0f)
            i++;
        g = py[i] - py[i - 1];
        mv_dot = (int32_t)(px[i] - (px[i] - px[i - 1]) * (g != 0.0f ? fm_maxf((py[i] - dy) / g, 0.0f) : 0.0f) + 0.5f);
        if (st == 3)                                 /* sustain: along its line over 7 s, then it waits at the end */
            mv_dot = (int32_t)(px[28] + (px[29] - px[28]) * fm_minf((float)(int32_t)(plat_ms() - mv_sus) * (1.0f / 7000.0f), 1.0f) + 0.5f);
        dy = (float)(int32_t)(dy + 0.5f);
        h = hash_u(h, (uint32_t)st | (uint32_t)dy << 4 | (uint32_t)mv_dot << 16);
    }
    if (!begin_main(h))
        return;
    ui_hline(0, foot, 240);
    env_paint(px, py, n, base);
    if (st)
        ui_r(mv_dot - 2, (int32_t)dy - 2, 5, HRC(5, 2, CK_NOW));   /* (a bead on the line, its colour) */
    ui_t(1, foot + 3, cap, FSPEC(FT_LXS, AL_L, CK_DIM));
}
static void draw_filter(int trk)
{
    const uint8_t *p = par_now(trk);
    int ft = p[TP_FTYPE] % NFT, cut = p[TP_CUT], res = p[TP_RES], dyn = ft == FT_DYNAMIC;
    uint32_t h = hash_tag2(0xF1u, (uint32_t)trk | (uint32_t)ft << 4 | (uint32_t)cut << 8 | (uint32_t)res << 16 |
                                          (uint32_t)p[TP_KTRK] << 24);
    const int32_t x0 = 0, y0 = PLOT_Y, w = 240, hh = PLOT_H;
    int32_t fc = x0 + 10 + cut * (w - 20) / 127, py = -1, fm = fc;
    if (is_drum(trk) && ui.page == P_FILTER) {       /* a kit's Filter page: the key's own */
        draw_key_filter(trk);
        return;
    }
    if (mv.of == trk)                                /* MOD VIEW: the curve at the cutoff as it sounds (the line: the knob) */
        fm = x0 + 10 + f_floor(fm_clampf((float)cut + mv.cut, 0.0f, 127.0f) * (float)(w - 20) * (1.0f / 127.0f));
    mv_fc = fm;
    if (fm != fc)
        h = hash_u(h, (uint32_t)fm);
    if (!begin_main(h))
        return;
    ui_hline(x0, y0 + hh, w);
    if (is_drum(trk) && !dyn) {                      /* the kit's bus filter, switched off */
        ui_r(x0, y0 + 22, w, HRC(2, 0, CK_DIM));
        ui_tb(1, y0 + hh + 3, S_NO_KIT_FILTER_PRESS_PRESET_TO_ADD_ONE, FSPEC(FT_LXS, AL_L, CK_DIM));
        return;
    }
    if (dyn) {                                       /* low cut .. hi cut: the band that passes */
        int32_t lo = x0 + p[TP_CUT] * (w - 20) / 127, hi = x0 + 20 + p[TP_KTRK] * (w - 20) / 127;
        ui_r(lo, y0 + 10, hi > lo ? hi - lo : 2, HRC(hh - 10, 4, CK_NOW_T));
        ui_r(lo, y0 + 10, 2, HRC(hh - 10, 0, CK_NOW));
        ui_r(hi, y0 + 10, 2, HRC(hh - 10, 0, CK_NOW));
        ui_tb(1, y0 + hh + 3, S_KIT_FILTER_LOW_CUT_COMPRESSION_DRIVE_HI, FSPEC(FT_LXS, AL_L, CK_DIM));
        return;
    }
    (void)py;
    filt_paint(x0, y0, w, hh, fm, 0.7f + (float)res * 6.0f / 127.0f, ft == FT_HP12, ft == FT_BP12,
               ft == FT_LP24 || ft == FT_LADDER, 0.0f, 0);
    ui_r(fc, y0, 1, HRC(hh, 0, CK_FAINT));
    ui_t(1, y0 + hh + 3, nm_at(tp_info_par(TP_FTYPE, p)->names, ft), FSPEC(FT_LXS, AL_L, CK_DIM));
    ui_tb(239, y0 + hh + 3, is_acid(trk) ? S_EMPTY_5 : p[TP_KTRK] ? S_KEY_TRACKING_ON : S_EMPTY_5, FSPEC(FT_LXS, AL_R, CK_DIM));
}
static float pic_atan(float x)                       /* atan x, x >= 0 (a picture's: about 0.001 rad) */
{
    int inv = x > 1.0f;
    float y, x2;
    if (inv)
        x = 1.0f / x;
    x2 = x * x;
    y = x * (0.99997726f + x2 * (-0.33262347f + x2 * (0.19354346f + x2 * (-0.11643287f + x2 * (0.05265332f - x2 * 0.01172120f)))));
    return inv ? 1.57079633f - y : y;
}
/* a slot page (Insert 1: a track's slot 1, Insert 2: its slot 2; FX 1 / 2: the effect track's; Master FX the
 * master's): its effect (the reverb with its type), what it does, where it is, and a picture of it, from its knobs as
 * its effect names them: the dirt and the color their curves (synth.c slot_picture: the transfer, a crushed or
 * ring-modulated wave, the tilt's response, the dry dimmed behind); tremolo each side's level over two of its cycles
 * (the left bright, the right faint: apart by pan); the phaser, univibe and autowah their response; chorus and juno
 * their two taps' delays crossing; the delay its repeats; rumble its ducked tail; rat its clip; lofi its steps; the
 * reverb rings spreading. An effect without its memory says so (slot_memo) */
/* "memory full, so it's silent": a slot page's effect without its memory (set by a project, a preset, a lock or MIDI
 * where none was free; "": it has it) */
static void slot_memo(char *t, int pg)
{
    int st, q = slot_page(pg, &st);
    *t = 0;
    if (!(st < 0 ? engine_master_room() : is_fx(st) ? engine_fx_room(st - AUX_FX1) : engine_slot_room(st, q)))
        bpe_cat(t, S_MEMORY_FULL_SO_IT_S_SILENT);
}
static void draw_slot(int pg)
{
    _Static_assert(sizeof ABOUT_OFF / sizeof ABOUT_OFF[0] == NEF, "ABOUT_OFF matches NEF");
    uint8_t mp[NTP];
    int trk, q;
    const uint8_t *p = slot_vals(pg, mp, &trk, &q);
    const int mst = trk < 0, drum = !mst && is_drum(trk), send = !mst && is_fx(trk);
    if (!mst)                                        /* (MOD VIEW: at the values the MOD lanes play) */
        p = mod_shown(trk, p, mp, NTP);
    const int pe = TP_SLOT[q][SL_EF], ef = p[pe] < NEF ? p[pe] : EF_OFF;
    const float k0 = (float)p[TP_SLOT[q][SL_K1]] / 127.0f, k1 = (float)p[TP_SLOT[q][SL_K2]] / 127.0f;
    const float k2 = (float)p[TP_SLOT[q][SL_K3]] / 127.0f, mix = (float)p[TP_SLOT[q][SL_MIX]] / 127.0f;
    uint32_t h = hash_tag2(0xC4u + (uint32_t)q,
                        (uint32_t)(trk + 1) | (uint32_t)ef << 5 | (uint32_t)drum << 10);
    int32_t x0 = 140, y0 = LY(8, 4), w = 100, hh = LY(96, 56), cy = y0 + hh / 2;   /* (large type: above the line that
                                                      * says what it does) */
    char t[64];
    for (int j = SL_K1; j <= SL_X1; j++)
        h = hash_u(h, p[TP_SLOT[q][j]]);
    h = hash_u(h, (uint32_t)mst | (uint32_t)send << 1 | (uint32_t)(send || mst ? 0 : ui.last_inst) << 4);
    slot_memo(t, pg);
    h = hash_s(h, t);
    if (!begin_main(h))
        return;
    const int nomem = t[0] != 0;
    if (nomem && !LARGE)                             /* (no memory: not playing) */
        ui_wrap(1, 74, t, FWCAP(FT_XS, 132, CK_TEXT, 0));
    s_cat(t, nm_at(EF_N, ef));
    t[0] = (char)(t[0] - 32);                        /* (its name a title: "Reverb") */
    ui_t(1, 4, t, FSPEC(FT_L, AL_L, CK_TEXT));
    if (nomem && LARGE)                              /* (large type: the line at the foot, across the band, is what it
                                                      * does or this note; where it is, small above it) */
        ui_tb(1, 62, S_MEMORY_FULL_SO_IT_S_SILENT, FSPEC(FT_XS, AL_L, CK_TEXT));
    else if (ef != EF_REVERB)
    {
        bpe_cat(t, ABOUT_OFF[ef]);
        if (LARGE)
            ui_t(1, 62, t, FSPEC(FT_XS, AL_L, CK_DIM));
        else
            ui_wrap(1, 38, t, FWCAP(FT_XS, x0 - 5, CK_DIM, 0));   /* (clear of the picture: two lines, #113) */
    }
    else {                                           /* "Reverb · hall": its type under its name */
        ui_r(0, 36 + FONT_B.h / 2, 4, HRC(4, 2, CK_DIM));
        ui_t(8, 36, nm_at(RV_NAME, p[TP_SLOT[q][SL_X1]] % NRV), FSPEC(FT_B, AL_L, CK_TEXT));
    }
    if (mst)
        bpe_cat(t, S_ON_THE_WHOLE_MIX);
    else if (send)
        bpe_cat(t, trk == AUX_FX1 ? S_SEND_I : S_SEND_II);
    else
        bpe_cat(s_cat(bpe_cat(t, drum && !q ? S_ON_ALL_OF : S_AFTER), nm_at(TRACK_NAME, trk)), q ? S_S_INSERT_1 : drum ? S_S_KEYS : S_S_FILTER);
    if (LARGE || !nomem)                             /* where it is: always at the foot (no memory: that note's place) */
        ui_t(1, LY(88, ef == EF_REVERB && !nomem ? 64 : 42), t, FSPEC(FT_LXS, AL_L, CK_DIM));
    if (efx_is_char(ef) || ef == EF_OFF) {           /* the curve, the dry one faint behind */
        const int pt = ef == EF_TILT || ef == EF_CRUSH || ef == EF_RING || ef == EF_SAMPLER;
        float ys[101];
        pen_t pd = {0}, pn = {0};
        int32_t i;
        ui_hline(x0, cy, w);
        if (!pt)
            ui_r(x0 + w / 2, y0, 1, HRC(hh, 0, CK_LINE));
        for (i = 0; i <= w; i++) {
            float u = pt ? (float)i / (float)w : (float)i * 2.0f / (float)w - 1.0f;
            float y = fm_clampf(slot_picture(p, q, -1, u), -1.2f, 1.2f);
            ys[i] = (float)cy - y * (float)(hh / 2 - 6) / 1.2f;
            if (ef != EF_OFF) {
                float d = fm_clampf(slot_picture(p, q, 0, u), -1.2f, 1.2f);
                pen_to(&pd, (float)(x0 + i), (float)cy - d * (float)(hh / 2 - 6) / 1.2f, K_FAINT);
            }
        }
        for (i = 0; i < w; i++) {                /* between the curve and the axis, the track's colour thinned */
            int32_t yt = f_floor(ys[i] + 0.5f);
            if (yt < cy)
                ui_r(x0 + i, yt, 1, HRC(cy - yt, 0, CK_TINT));
            else if (yt > cy)
                ui_r(x0 + i, cy + 1, 1, HRC(yt - cy, 0, CK_TINT));
        }
        for (i = 0; i <= w; i++)
            pen_to(&pn, (float)(x0 + i), ys[i], ef == EF_OFF ? K_DIM : K_NOW);
    } else if (ef == EF_TREMOLO) {
        float d = k1 * 0.5f, pn = k2 * 0.5f;
        pen_t pl = {0}, pr = {0};
        ui_hline(x0, y0 + hh - 4, w);
        for (int32_t i = 0; i <= w; i++) {
            float ph = 2.0f * (float)i / (float)w;
            float gl = 1.0f - d - d * fm_sin_turns(ph), gr = 1.0f - d - d * fm_sin_turns(ph + pn);
            pen_to(&pr, (float)(x0 + i), (float)(y0 + hh - 4) - gr * (float)(hh - 12), K_FAINT);
            pen_to(&pl, (float)(x0 + i), (float)(y0 + hh - 4) - gl * (float)(hh - 12), K_NOW);
        }
    } else if (ef == EF_PHASER || ef == EF_UNIVIBE || ef == EF_AUTOWAH) {   /* the response, 20 Hz .. 20 kHz: the
                                                      * sweep's middle bright, its ends faint */
        static const float UV[4] = {1.0f, 0.068f, 0.032f, 3.19f};
        const float fq = ef == EF_PHASER ? 100.0f * fm_exp2f(k0 * 5.64f) : 0.0f;   /* (the send's: dsp/efx.c) */
        ui_hline(x0, y0 + hh - 4, w);
        for (int c = 0; c < 3; c++) {
            pen_t pn = {0};
            float u = c == 0 ? 0.5f : c == 1 ? 0.0f : 1.0f;   /* (where in the sweep) */
            float fc = ef == EF_PHASER ? fq * fm_exp2f(k1 * 3.0f * (2.0f * u - 1.0f))
                     : ef == EF_UNIVIBE ? 220.0f * fm_exp2f(k1 * 3.2f * u * u) : 180.0f * fm_exp2f(4.3f * u);
            for (int32_t i = 0; i <= w; i++) {
                float f = 20.0f * fm_exp2f((float)i / (float)w * 9.97f), m;
                if (ef == EF_AUTOWAH) {
                    float r = f / fc, kq = 2.0f - 1.9f * k1, a = 1.0f - r * r;
                    m = fm_minf(fm_rsqrtf(a * a + kq * kq * r * r) * 0.35f, 1.0f);
                } else {
                    float ph = 0.0f, wet = ef == EF_PHASER ? 0.5f : 0.5f + 0.5f * k2;
                    for (int st = 0; st < 4; st++)
                        ph -= 2.0f * pic_atan(f / (fc * (ef == EF_PHASER ? 1.0f : UV[st])));
                    {
                        float re = 1.0f - wet + wet * fm_cosf(ph), im = wet * fm_sinf(ph);
                        m = fm_sqrtf(re * re + im * im);
                    }
                }
                pen_to(&pn, (float)(x0 + i), (float)(y0 + hh - 4) - m * (float)(hh - 12), c ? K_FAINT : K_NOW);
            }
        }
    } else if (ef == EF_CHORUS || ef == EF_JUNO) {   /* its two taps' delays over two cycles, crossing */
        float dm = ef == EF_JUNO ? (p[TP_SLOT[q][SL_K1]] % 3 == 2 ? 0.15f : 0.9f) : 0.1f + 0.9f * k1;
        pen_t pl = {0}, pr = {0};
        ui_hline(x0, cy, w);
        for (int32_t i = 0; i <= w; i++) {
            float ph = 2.0f * (float)i / (float)w, tri = 4.0f * fm_fabsf(ph - fm_floorf(ph + 0.5f)) - 1.0f;
            pen_to(&pr, (float)(x0 + i), (float)cy + tri * dm * (float)(hh / 2 - 8), K_FAINT);
            pen_to(&pl, (float)(x0 + i), (float)cy - tri * dm * (float)(hh / 2 - 8), K_NOW);
        }
    } else if (ef == EF_DELAY) {                     /* the note, then its repeats at its time, each lower by repeats */
        const int dv = fx_delay_div(p[TP_SLOT[q][SL_K1]]);
        float fb = fx_delay_fb(p[TP_SLOT[q][SL_K2]]), lv = 1.0f;
        int32_t gap = (int32_t)(160.0f / (float)FX_DL_NOTE[dv] * (FX_DL_MARK[dv] == 'T' ? 0.667f : FX_DL_MARK[dv] ? 1.5f : 1.0f)) + 3;
        ui_hline(x0, y0 + hh - 4, w);
        for (int32_t x = 0; x <= w && lv > 0.02f; x += gap) {
            int32_t bh = (int32_t)(lv * (float)(hh - 12));
            ui_r(x0 + x, y0 + hh - 4 - bh, 3, HRC(bh, 0, x ? CK_NOW : CK_DIM));
            lv = (x ? lv : mix) * (x ? fm_minf(fb, 0.97f) : 1.0f);
        }
    } else if (ef == EF_RUMBLE) {                    /* the hit, then the low tail rising as the duck lets go and fading
                                                      * by its decay (2 s across), its waves slower lower */
        float rt = 0.4f * fm_exp2f(k0 * 4.3f), cyc = 3.0f + 9.0f * k1;
        pen_t pt = {0}, pb = {0};
        ui_hline(x0, cy, w);
        ui_r(x0, y0 + 4, 3, HRC(hh - 8, 0, CK_DIM));
        for (int32_t i = 4; i <= w; i++) {
            float tt = 2.0f * (float)(i - 4) / (float)(w - 4), du = fm_minf(tt * 8.0f, 1.0f);
            float a = mix * du * du * fm_exp2f(-9.966f * tt / rt) * (float)(hh / 2 - 6), wv = fm_sin_turns(tt * cyc);
            pen_to(&pt, (float)(x0 + i), (float)cy - a * wv, K_NOW);
            pen_to(&pb, (float)(x0 + i), (float)cy + a * wv * 0.6f, K_FAINT);
        }
    } else if (ef == EF_GATE) {                      /* its 16 steps, each its open part as high as it lets through */
        uint8_t lv[16];
        efx_gate_levels(p[TP_SLOT[q][SL_K1]], p[TP_SLOT[q][SL_X1]], lv);
        for (int32_t i = 0; i < 16; i++) {
            const float hi = (float)(hh - 8);
            const int32_t sh = (int32_t)((1.0f - mix) * hi), op = (int32_t)((1.0f - mix + mix * (float)lv[i] / 255.0f) * hi);
            ui_r(x0 + 2 + i * 6, y0 + hh - 4 - sh, 5, HRC(sh + 1, 0, CK_LINE));
            ui_r(x0 + 2 + i * 6, y0 + hh - 4 - op, 1 + (int32_t)(k2 * 4.0f + 0.5f), HRC(op, 0, i & 3 ? CK_DIM : CK_NOW));
        }
    } else if (ef == EF_LOFI) {                      /* a sine held in steps, the rate's */
        const int32_t st = 4 + (int32_t)((1.0f - k0) * 12.0f);
        for (int32_t x = 0; x < w; x += st)
            ui_r(x0 + x, cy - (int32_t)(fm_sin_turns((float)x / (float)w) * (float)(hh / 2 - 8)), st, HRC(3, 0, CK_NOW));
    } else if (ef == EF_REVERB) {                    /* rings spreading out, fainter as they go, wider by its size */
        for (int k = 0; k < 6; k++) {
            float rr = 8.0f + (float)k * (4.0f + 4.0f * k0);
            pen_oval_n((float)(x0 + w / 2), (float)cy, rr, rr * 0.5f, (48u << 16) | (uint32_t)(k & 1 ? K_DIM : K_NOW));
        }
    } else if (ef == EF_RAT) {                       /* the clip's curve at its gain, the dry line faint */
        float g = 1.0f + 60.0f * k0, top;
        pen_t pd = {0}, pn = {0};
        {
            float a2 = g * g, sq = fm_rsqrtf(1.0f + a2 * a2);
            top = g * sq * fm_rsqrtf(sq);
        }
        ui_hline(x0, cy, w);
        ui_r(x0 + w / 2, y0, 1, HRC(hh, 0, CK_LINE));
        for (int32_t i = 0; i <= w; i++) {
            float x = (float)i * 2.0f / (float)w - 1.0f, u = g * x, a2 = u * u, sq = fm_rsqrtf(1.0f + a2 * a2);
            pen_to(&pd, (float)(x0 + i), (float)cy - x * (float)(hh / 2 - 6), K_FAINT);
            pen_to(&pn, (float)(x0 + i), (float)cy - u * sq * fm_rsqrtf(sq) / top * (float)(hh / 2 - 6), K_NOW);
        }
    }
}
static void draw_sends(void)                         /* the instrument's two sends (a kit's: the key's), named with
                                                      * the effects on them */
{
    int trk = inst_trk(), key = ui.dsound % DL_NSOUND, drum = is_drum(trk);
    const uint8_t *p = par_now(trk), *sv = drum ? p + TP_DRUM(key, DP_SEND1) : p + TP_SEND1;
    uint32_t h = hash_tag2(0x5Eu, (uint32_t)trk | (uint32_t)sv[0] << 4 | (uint32_t)sv[1] << 12 |
                                          (uint32_t)p[TP_LEVEL] << 28);
    char t[32];
    h = hash_u(h, (uint32_t)fx_ef(AUX_FX1) | (uint32_t)fx_ef(AUX_FX2) << 5 | (uint32_t)fx_mode(AUX_FX1) << 10 |
                      (uint32_t)fx_mode(AUX_FX2) << 14 | (uint32_t)(drum ? key + 1 : 0) << 18);
    if (!begin_main(h))
        return;
    bpe_cat(s_cat(t, drum ? nm_at(DL_SOUND_NAME, key) : nm_at(TRACK_NAME, trk)), S_SENDS_TO);
    ui_t(1, 4, t, FSPEC(FT_B, AL_L, CK_TEXT));
    for (int i = 0; i < 2; i++) {
        int32_t y = LY(40, 28) + i * LY(32, 27);
        int32_t bx = LY(80, 0), by = y + LY(3, 19), bw = LY(160, 240), bh = LY(8, 6), v = sv[i] * bw / 127;
        ui_t(1, y - 2, i == 0 ? T(FX_1) : T(FX_2), FSPEC(FT_S, AL_L, CK_TEXT));
        ui_t(LY(1, 239), y + LY(11, 0), fx_label(AUX_FX1 + i), FSPEC(FT_XS, LARGE ? AL_R : AL_L, CK_DIM));
        ui_r(bx, by, bw, HRC(bh, bh / 2, CK_LINE));
        if (v > 0)
            ui_r(bx, by, v < bh ? bh : v, HRC(bh, bh / 2, CK_NOW));
    }
    if (!LARGE && MAIN_H - 17 >= 96)                 /* (the effects are shared: a tester looked for them here,
                                                      * 2026-12-04; where there is room under FX 2) */
        ui_tb(1, MAIN_H - 17, S_SET_UP_FX_I_AND_FX_II_ON_GLO, FSPEC(FT_XS, AL_L, CK_DIM));
}
/* a pump's record (the track LFO's and the shared LFO's pages): how far it ducked (0..1) over the last 240 frame
 * pairs, the newest at the right, a line hanging from the top (no duck) and a dot at now; key: whose (a track, NTRK the
 * shared LFO), a new one starting flat */
static void duck_trace(int key, float v, int32_t x0, int32_t top, int32_t w, int32_t span)
{
    static uint8_t rec[240];
    static uint32_t at;
    static int16_t who = -1;
    const uint32_t now = ui.frame / 2u;
    uint32_t n = now - at;
    uint8_t q = (uint8_t)(v <= 0.0f ? 0 : v >= 1.0f ? 255 : (int)(v * 255.0f));
    pen_t pn = {0};
    if (key != who || n > 8u) {                      /* (or the page was away: how far it ducked then is not known) */
        who = (int16_t)key;
        memset(rec, 0, sizeof rec);
        n = 1;
    }
    at = now;
    if (n) {
        for (int32_t x = 0; x < w; x++)
            rec[x] = x + (int32_t)n < w ? rec[x + n] : q;
    }
    ui_hline(x0, top, w);
    for (int32_t x = 0; x < w; x++)
        pen_to(&pn, (float)(x0 + x), (float)top + (float)rec[x] * (float)span * (1.0f / 255.0f), K_NOW);
    ui_r(x0 + w - 6, top + rec[w - 1] * span / 255 - 3, 6, HRC(6, 3, CK_TEXT));
}
/* an LFO shape at phase ph (0..1), -1..1: 0 sine, 1 saw (falling), 2 exponential, 3 square, 4 blip, 5 ramp (rising) */
static float lfo_shape_v(int shape, float ph)
{
    switch (shape) {
    case 1: return 1.0f - 2.0f * ph;
    case 2: return 2.0f * fm_exp2f(-8.0f * ph) - 1.0f;
    case 3: return ph < 0.5f ? 1.0f : -1.0f;
    case 4: return ph < 0.08f ? 1.0f : -1.0f;
    case 5: return 2.0f * ph - 1.0f;
    default: return fm_sin_turns(ph);
    }
}
static float lfo_scroll;                            /* (the host's checks: the LFO page's curve, cycles gone by) */
static void draw_lfo(int trk)
{
    const uint8_t *p = par_now(trk);
    int lt = p[TP_LTYPE] % NLT, sh = p[TP_LX2];
    uint32_t h = hash_tag2(0x1Fu, (uint32_t)trk | (uint32_t)lt << 4 | (uint32_t)p[TP_LAMT] << 8 |
                                          (uint32_t)sh << 16 | (lt ? ui.frame / 2 : 0u) << 24);
    const int32_t x0 = 0, y0 = PLOT_Y, w = 240, hh = PLOT_H, cy = y0 + hh / 2, amp = 6 + p[TP_LAMT] * (hh / 2 - 8) / 127;
    if (!begin_main(h))
        return;
    ui_hline(x0, cy, w);
    if (lt == LT_OFF)
        ui_tb(120, 40, S_LFO_OFF, FSPEC(FT_S, AL_C, CK_DIM));
    if (lt == LT_PUMP) {                          /* a pump: a record of its duck, scrolling (duck_trace) */
        duck_trace(trk, engine_duck_now(trk), x0, y0 + 6, w, hh - 12);
        ui_tb(1, y0 + hh + 3, S_PUMPS_THIS_TRACKS_VOLUME, FSPEC(FT_LXS, AL_L, CK_DIM));
        return;
    }
    {
        pen_t pn = {0};
        /* the curve slides left as fast as the LFO runs (RATE, TEMPO): a cycle is 128 px wide (drift, a new value a
         * cycle: 24), narrower from 2 Hz on, never under 24 nor faster than 256 px a second (it would flicker) */
        static float ph0;
        static uint32_t at;
        const float hz = efx_lfo_hz(p[TP_LSPEED], seq.bpm), wmax = lt == LT_DRIFT ? 24.0f : 128.0f,
                    cyc = fm_clampf(256.0f / hz, 24.0f, wmax);
        const uint32_t ms = plat_ms(), dt = ms - at;
        at = ms;
        ph0 += fm_minf(hz, 256.0f / cyc) * (float)(dt < 100u ? dt : 100u) * 0.001f;
        if (ph0 >= 1024.0f)
            ph0 -= 1024.0f;
        lfo_scroll = ph0;
        for (int32_t x = 0; lt && x <= w; x++) {
            const float u = ph0 + (float)x / cyc;        /* in cycles */
            const uint32_t k = (uint32_t)u, h0 = (k * 2654435761u) >> 8, h1 = ((k + 1u) * 2654435761u) >> 8;
            const float s0 = (float)(h0 & 1023u) / 511.5f - 1.0f, s1 = (float)(h1 & 1023u) / 511.5f - 1.0f;
            float t = u - (float)k, v;                   /* v: -1..1 */
            if (lt == LT_DRIFT)                          /* a random value a cycle, slewed between */
                v = s0 + (s1 - s0) * t * t * (3.0f - 2.0f * t);
            else if (lt == LT_WAVE && sh == 4)           /* random: a held value a cycle, stepped */
                v = s0;
            else                                         /* their shapes (synth.c lfo_wave_value, lfo_wave_trem) */
                v = lfo_shape_v(lt == LT_WAVE ? (sh & 3) == 1 ? 0 : (sh & 3) == 0 ? 3 : (sh & 3) == 2 ? 5 : 1 : sh, t);
            pen_to(&pn, (float)(x0 + x), (float)cy - v * (float)amp, K_NOW);
        }
    }
    if (lt == LT_WAVE || lt == LT_DRIFT) {
        char t[48], num[16], unit[6], *e = s_cat(t, T(to_));
        const int mod = p[TP_LDEST] & 3;
        if (!is_midi(trk) && mod != LD_AMP)      /* ("to filter cutoff", "to pitch"; a MIDI track's: "to cc 74, free") */
            e = s_cat2(e, mod == LD_SYNTH ? nm_at(EG_NAME, p[TP_ENGINE] % NENGINE) : mod == LD_ENV ? T(envelope) : T(filter), " ");
        else if (!is_midi(trk) && p[TP_LX] > 2)      /* ("to insert 1, delay time") */
            e = s_cat(e, p[TP_LX] < 6 ? "insert 1, " : "insert 2, ");
        tp_text_par(TP_LX, p[TP_LX], p, num, unit);
        e = s_cat(e, num);
        if (is_midi(trk) ? p[TP_LDEST] : p[TP_LDEST] >= LD_FREE)
            s_cat(e, ", free");
        ui_t(1, y0 + hh + 3, t, FSPEC(FT_LXS, AL_L, CK_DIM));
    } else if (lt)
        ui_t(1, y0 + hh + 3, nm_at(tp_info_par(TP_LTYPE, p)->names, lt), FSPEC(FT_LXS, AL_L, CK_DIM));
}
#define BLACK_KEY(n) ((0x54Au >> ((n) % 12)) & 1)          /* C# D# F# G# A#: a black key's semitones */
/* Shared 27-key keyboard (Players, Pool picker, Step chord): m_hi bright, m_ink track ink, m_dot marker under key;
 * cfg = (trk & 15) | (mode << 4) where mode 0=players, 1=pool, 2=chord. */
static __attribute__((noinline)) void draw_kbd(uint32_t m_hi, uint32_t m_ink, uint32_t m_dot,
                                               int32_t y0, int32_t wh, int32_t bh, uint32_t cfg)
{
    const int base = KEY_BASE + ui.oct * 12, trk = (int)(cfg & 15u), mode = (int)(cfg >> 4);
    const int32_t ww = 15;
    const uint16_t ink = trk_ink(trk);
    int32_t wx[27];
    int wi = 0;
    for (int k = 0; k < 27; k++)
        wx[k] = BLACK_KEY(base + k) ? wi * ww - 6 : wi++ * ww;
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < 27; k++) {
            const int blk = BLACK_KEY(base + k);
            if (blk != pass)
                continue;
            const uint32_t bit = 1u << k;
            const int hi = (m_hi & bit) != 0, in = (m_ink & bit) != 0;
            const uint16_t c = hi ? K_TEXT : in ? ink : blk ? K_BG : K_PANEL2;
            if (blk) {
                cv_round(wx[k], y0, 11, bh, 2, c);
                if (!hi && (mode == 1 || !in))
                    cv_frame(wx[k], y0, 11, bh, 2, K_LINE, c);
            } else
                cv_round(wx[k], y0, ww - 1, wh, 2, c);
            if (m_dot & bit) {
                if (mode == 0)
                    cv_box(wx[k] + (blk ? 3 : 4), blk ? y0 + bh + 3 : y0 + wh + 3, WHR(5, 4, 2), ink);
                else
                    ui_r(wx[k] + (blk ? 3 : 4), y0 + wh + 3, 5, HRC(3, 0, CK_NOW));
            }
        }
}
static __attribute__((noinline)) uint32_t step_chord_hash(uint32_t h)
{
    for (int i = 0; i < NKEYS; i++)
        h = hash_u(h, ui.kmode[i] == KM_STEPCHORD ? (uint32_t)ui.knote[i] + 1u : 0u);
    return h;
}
static __attribute__((noinline)) void step_chord_draw(const char *pfx, uint32_t num, const char *sub,
                                                      uint32_t m_ink, uint32_t m_dot, uint32_t cfg)
{
    char t[16];
    uint32_t m_hi = 0;
    const int base = KEY_BASE + ui.oct * 12;
    s_num(t, pfx, num);
    ui_tb(ui_t(1, 4, t, FSPEC(FT_B, AL_L, CK_REC)) + 8, 4, S_SEQ_TO_EXIT, FSPEC(FT_XS, AL_L, CK_DIM));
    ui_tf(1, 24, sub, FWCAP(FT_S, 238, CK_TEXT, 0));
    for (int i = 0; i < NKEYS; i++)
        if (ui.kmode[i] == KM_STEPCHORD) {
            const int k = ui.knote[i] - base;
            if ((unsigned)k < 27u)
                m_hi |= 1u << k;
        }
    draw_kbd(m_hi, m_ink, m_dot, 48, 44, 27, cfg);
}
static uint32_t play_m[4];                           /* this frame's held pitches of the selected track */
#ifdef PLAT_HOST
static char play_line[64];                           /* last formatted Players line, for the simulator */
static uint32_t play_hi;                             /* bright keys last passed to the keyboard */
#endif
static void play_notes_take(void)
{
    int trk = sel_trk();
    play_m[0] = play_m[1] = play_m[2] = play_m[3] = 0;
    if (trk >= NTRK || is_drum(trk))
        return;
    engine_trk_held(trk, play_m);
}
/* a kit's Players page: the key shown's player, and a bar of it: its hits bright, the player's less */
static __attribute__((noinline)) void draw_kit_players(int trk)
{
    const int snd = ui.dsound % NDRUM, cs = LARGE ? 10 : 13, lane = drum_len_plays(drum_len(pats.lane, trk, cur_pat(trk), snd), tpat(trk));
    uint32_t hit = 0, add = 0;
    int f = 0, to, n;
    kp_t e;
    kp_get(pats.lane, trk, snd, &e);
    pat_loop(tpat(trk), &f, &to);
    if (lane)
        f = 0, to = lane;
    n = to - f < 16 ? to - f : 16;
    if (e.type == KP_FILL) {                         /* (the bar it plays in, by itself) */
        const int b = (int)seq_bar_six(&pats), m = meter_beat(meter_of(pats.song.meter));
        n = b < 16 ? b : 16;
        for (int i = 0; i < n; i++)
            add |= (uint32_t)(fill_at(&e, snd, fill_len(&e, m, b), n - i, 100) > 0) << i;
    } else {
#define KHIT(q) (kit_has(pst(tpat(trk), f + (q)), snd + 1) || eu_step(trk, f + (q)))
        int any = 0;
        for (int i = 0; i < to - f && !(any && i >= n); i++)
            if (KHIT(i))
                any = 1, hit |= i < 16 ? 1u << i : 0;
        for (int i = 0; any && e.type == KP_GHOST && i < n; i++)
            add |= (uint32_t)ghost_ok(&e, i, hit >> i & 1, KHIT((i + to - f - 1) % (to - f)), KHIT((i + 1) % (to - f))) << i;
        add = kp_share(add, snd, e.amount, e.where == GW_ALL);
#undef KHIT
    }
    if (!begin_main(hash_u(hash_u(hash_tag2(0x4Bu, (uint32_t)trk | (uint32_t)snd << 8 | (uint32_t)n << 16 | (uint32_t)LARGE << 24), hit | add << 16),
                           e.type | (uint32_t)e.level << 8)))
        return;
    /* the player, and whose it is beside it, dimmer (as the kit and its key on Steps) */
    const int ty = LY(4, cap_y(0, 26, &FONT_B)), tx = ui_t(1, ty, nm_at(KP_NAME, e.type), FSPEC(FT_B, AL_L, CK_TEXT));
    ui_t(tx + 8, ty, nm_at(DL_SOUND_NAME, snd), FSPEC(FT_B, AL_L, CK_DIM));
    cv_text(1, LY(24, 25), F_CAP, TXT(e.type == KP_GHOST ? S_QUIET_HITS_BETWEEN_ITS_OWN : e.type == KP_FILL ? S_EXTRA_HITS_BEFORE_A_BAR_LINE : S_TURN_PLAYER_FOR_GHOST_OR_FILL), K_DIM);
    for (int i = 0; i < n; i++)
        ui_r(1 + i * (cs + 2), LY(64, 52), cs, HRC(cs, LARGE ? 2 : 3, hit >> i & 1u ? CK_TEXT : add >> i & 1u ? CK_DIM : CK_PANEL));
}
static void draw_players(int trk)
{
    if (is_drum(trk)) {
        draw_kit_players(trk);
        return;
    }
    int pl = pl_type(trk);
    const player_t *pr = &seq.player[trk < NTRK ? trk : 0];
    uint32_t h = hash_tag2(0x9Cu, (uint32_t)trk | (uint32_t)pl << 4 | (uint32_t)pr->nheld << 8 |
                                          (uint32_t)pr->nchord << 12 | (uint32_t)pr->arp_note << 16 | (uint32_t)pr->chord[0] << 24);
    char t[64], *e;
    uint8_t nt[16];
    int nn = 0, nall = 0, off_lo = 0, off_hi = 0;
    uint32_t m_hi = 0;
    const int base = KEY_BASE + ui.oct * 12;
    for (int i = 0; i < 16; i++)
        h = hash_u(h, pr->held[i]);
    h = hash_bytes(h, pr->chord, SN * 2);
    for (int i = 0; i < 4; i++) {
        h = hash_u(h, pr->phys[i]);
        h = hash_u(h, play_m[i] << 16 | play_m[i] >> 16);   /* (turned: note 63's top bit twice left h as it was) */
    }
    h = hash_u(h, (uint32_t)ui.oct + 8u | (uint32_t)proj.trk[trk].par[TP_P3] << 8 | (uint32_t)LARGE << 16 |
                      (uint32_t)arp_chords(trk) << 17);   /* (strum's chord knob, the arp's KEYS: their lines) */
    if (!begin_main(h))
        return;
    int32_t ty = title_sub_b(nm_at(tp_info_par(TP_PLAYER, proj.trk[trk].par)->names, pl),
                             pl == PL_OFF ? S_KEYS_PLAY_NORMALLY : pl == PL_ARP ? arp_chords(trk) ? S_EACH_KEY_ADDS_ITS_CHORD_S_NOTES : S_HELD_NOTES_PLAY_ONE_AFTER_ANOTHER
                             : pl == PL_STRUM ? S_ONE_KEY_STRUMS_THE_CHORD_SEVERAL_SET_IT
                             : pl == PL_RAND ? S_PLAYS_NOTES_FROM_THE_POOL_AT_RANDOM : pl == PL_ECHO ? S_EACH_NOTE_REPEATS_AS_IT_FADES
                             : pl == PL_HARM ? seq_one_voice(&seq, trk) ? S_SET_NOTES_MODE_TO_POLY : S_ADDS_NOTES_OF_THE_SCALE
                             : S_EACH_NOTE_HOLDS_UNTIL_THE_NEXT, K_DIM);
    const int dial = pl == PL_STRUM ? proj.trk[trk].par[TP_P3] : CH_HELD;   /* (KNOB 4's shape: no held chord shown) */
    for (int n = 0; n < 128; n++)
        if (play_m[n >> 5] >> (n & 31) & 1u) {
            nall++;
            if (nn < 16)
                nt[nn++] = (uint8_t)n;
            if ((unsigned)(n - base) < 27u)
                m_hi |= 1u << (n - base);
            else
                off_lo |= n < base, off_hi |= n >= base + 27;
        }
    if (nn > 0) {
        e = s_cat(t, is_midi(trk) ? T(Sent_) : T(Held_));
        if (nn == 1) {
            note_name(nt[0], e);
        } else {
            if (nn == nall) {
                char *n0 = e;
                e = chord_name(nt, nn, e);
                if (e > n0 && e[-1] == ' ')
                    e[-1] = 0;                       /* single space before the first pitch */
            }
            chord_notes(t, nt, nn, nall, LARGE ? FT_XS : FT_S, 216, 64);
        }
    } else if (dial > CH_HELD && dial < NCHORD) {
        e = bpe_cat(t, pl == PL_STRUM ? S_CHORD : S_HELD);
        e = bpe_cat(s_cat(e, nm_at(CHORD_N, dial)), dial < CH_FIXED ? S_IN_THE_SCALE_ON_ANY_KEY
                                         : dial == CH_COND ? S_THE_CONDUCTORS_CHORD : S_ON_ANY_KEY);
    } else if (pl == PL_STRUM) {
        int nc = pr->nchord < SN * 2 ? pr->nchord : SN * 2;
        e = bpe_cat(t, S_CHORD);
        chord_name(pr->chord, nc, e);
        chord_notes(t, pr->chord, nc, nc, LARGE ? FT_XS : FT_S, 216, 64);
    } else {
        e = bpe_cat(t, S_HELD);
        for (int i = 0; i < pr->nheld && i < 8; i++) {
            if (i)
                e = s_cat(e, " ");
            e = note_name(pr->held[i], e);
        }
        if (!pr->nheld)
            e = s_cat(e, "-");
    }
#ifdef PLAT_HOST
    memcpy(play_line, t, sizeof play_line);
    play_line[63] = 0;
    play_hi = m_hi;
#endif
    ui_tf(1, LY(48, ty), t, FWCAP(LARGE ? FT_XS : FT_S, 216, CK_TEXT, 0));
    {   /* the keys as they are under the hands (F3 .. G5 at this octave) */
        const int32_t y0 = LY(64, ty + 21), wh = LY(44, MAIN_H - ty - 29), bh = LY(27, (MAIN_H - ty - 29) * 3 / 5);
        uint32_t m_ink = 0, m_dot = 0;
        for (int i = 0; i < pr->nheld && i < 16; i++)
            if ((unsigned)(pr->held[i] - base) < 27u)
                m_ink |= 1u << (pr->held[i] - base);
        for (int k = 0; k < 27; k++) {
            const int n = base + k;
            if (n < 128 && (pr->phys[n >> 5] >> (n & 31) & 1u))
                m_ink |= 1u << k;
        }
        if (pl == PL_STRUM && dial == CH_HELD)
            for (int i = 0; i < pr->nchord && i < SN * 2; i++)
                if ((unsigned)(pr->chord[i] - base) < 27u)
                    m_dot |= 1u << (pr->chord[i] - base);
        draw_kbd(m_hi, m_ink, m_dot, y0, wh, bh, (uint32_t)trk);
        for (int i = 0; i < pr->nheld && i < 16; i++)
            if (pr->held[i] < base || pr->held[i] >= base + 27)
                off_lo |= pr->held[i] < base, off_hi |= pr->held[i] >= base + 27;
        if (off_lo)                              /* (held keys past the keyboard: at the line's right, clear of it) */
            cv_text(220, LY(48, ty), &FONT_XS, "<", trk_ink(trk));
        if (off_hi)
            cv_text(231, LY(48, ty), &FONT_XS, ">", trk_ink(trk));
    }
}
/* the pitch classes a random track may use at present (the pool picker's dots): its follow mode's notes */
static int rand_in_scale(int t, int pc)
{
    int mode = proj.trk[t].par[TP_BRAIN] % NBM;
    if (!((seq.brain_route >> t) & 1u) || mode == BM_NO)
        return 0;
    if (mode >= BM_HARMONY && seq.brain_chord) {
        for (int i = 0; i < SN; i++) {
            int n = (int)(seq.brain_chord >> (8 * i)) & 0xFF;
            if (n && n % 12 == pc)
                return 1;
        }
        return 0;
    }
    return (BRAIN_SCALE[seq.brain_scale % NBS] >> (((pc - seq.brain_key) % 12 + 12) % 12)) & 1u;
}
/* the random pool picker (chord mode on a PL_RAND track): the keys toggle pitch classes of the current
 * pattern's pool; a dot under a key marks the notes the track's follow mode allows */
static void draw_step_pool(int trk)
{
    int pat = ui.chord_pat % NPATT;
    uint16_t pool = lane_pool_get(pats.lane, trk, pat);
    uint32_t h = step_chord_hash(hash_u(hash_tag2(0xC4u,
                                        (uint32_t)trk | (uint32_t)pat << 4 | (uint32_t)ui.oct << 12), pool));
    char t[48], *e;
    h = hash_u(hash_u(h, seq.brain_chord), (uint32_t)seq.brain_key | (uint32_t)seq.brain_scale << 8 |
                                                  (uint32_t)seq.brain_route << 16);
    if (!begin_main(h))
        return;
    e = bpe_cat(t, S_NOTES);
    if (!pool)
        e = s_cat(e, T(all));
    else {
        int any = 0;
        for (int i = 0; i < 12; i++)
            if (pool >> i & 1u) {
                if (any)
                    e = s_cat(e, " ");
                e = note_name(60 + i, e);
                any = 1;
            }
    }
    {
        const int base = KEY_BASE + ui.oct * 12;
        uint32_t m_ink = 0, m_dot = 0;
        for (int k = 0; k < 27; k++) {
            const int pc = (base + k) % 12;
            if (pool >> pc & 1u)
                m_ink |= 1u << k;
            if (rand_in_scale(trk, pc))
                m_dot |= 1u << k;
        }
        step_chord_draw(T(POOL_P), (uint32_t)pat + 1u, t, m_ink, m_dot, (uint32_t)trk | (1u << 4));
    }
}
/* chord mode (a step held, SEQ tapped), on Steps: the keys are a keyboard (Players') writing the held step's chord
 * instead of playing it. Shown in red (K_REC), as every lock is: the step's own notes lit in the track's ink, a key
 * still down bright, so the chord being built is always legible, not "in limbo" */
static void draw_step_chord(int trk)
{
    int first = 0;
    const step_t *st;
    uint32_t h;
    int s;
    for (int i = 0; i < 16; i++)
        if (ui.chord_held >> i & 1u) {
            first = i;
            break;
        }
    s = (ui.chord_anchor & ~15) + first;
    st = pst(&pats.pat[is_seqt(trk) ? trk : 0][ui.chord_pat % NPATT], s);   /* (only read: chord_step takes a page) */
    h = step_chord_hash(hash_bytes(hash_tag2(0xC2u, (uint32_t)trk | (uint32_t)s << 5 | (uint32_t)ui.oct << 13),
                                   st->note, SN));
    char t[48], *e;
    uint8_t nt[SN];
    int any = 0;
    if (!begin_main(h))
        return;
    for (int i = 0; i < SN; i++)
        if (st->note[i])
            nt[any++] = st->note[i];
    e = chord_name(nt, any, bpe_cat(t, S_CHORD));
    any = 0;
    for (int i = 0; i < SN; i++)
        if (st->note[i]) {
            if (any)
                e = s_cat(e, " ");
            e = note_name(st->note[i], e);
            any = 1;
        }
    if (!any)
        e = s_cat(e, "-");
    {
        const int base = KEY_BASE + ui.oct * 12;
        uint32_t m_ink = 0;
        for (int i = 0; i < SN; i++)
            if ((unsigned)(st->note[i] - base) < 27u)
                m_ink |= 1u << (st->note[i] - base);
        step_chord_draw(T(STEP_), (uint32_t)s + 1u, t, m_ink, 0u, (uint32_t)trk | (2u << 4));
    }
}
/* the Mix page: a strip a track, its meter (after the fader, eng_peak) and its fader on one scale in dB, +6 at the
 * top, -48 at the foot, a line at 0 dB. The meter falls 24 dB a second; its peak holds a second, then falls too.
 * The conductor and the throws make no sound: their name alone */
#define MIX_TOP 6
#define MIX_H 80
#define MIX_DB_HI 6.0f
#define MIX_DB_LO (-48.0f)
static int32_t mix_y(float db)                   /* a level in dB: its height in the well, 0 .. MIX_H */
{
    db = db > MIX_DB_HI ? MIX_DB_HI : db < MIX_DB_LO ? MIX_DB_LO : db;
    return (int32_t)((db - MIX_DB_LO) * (float)MIX_H / (MIX_DB_HI - MIX_DB_LO) + 0.5f);
}
static float lin_db(float g) { return g > 1e-6f ? fm_log2f(g) * 6.0206f : -120.0f; }
static int lev_now(int t)                             /* a track's level now (a lock's, a motion's; an FX track's return) */
{
    const int p = is_fx(t) ? TP_CMIX : TP_LEVEL, lv = engine_live(t, p);
    return lv >= 0 ? lv : proj.trk[t].par[p];
}
static float mix_db[NALLTRK];                        /* the meters now, dB */
static void draw_mix(int sel)
{
    static float m_hold[NALLTRK];
    float *const m_db = mix_db;
    static uint32_t m_hold_ms[NALLTRK], m_last;
    NAMES(SHORT_NM, NALLTRK, "1", "2", "3", "4", "5", "6", "7", "8", "CO", "TH", "F1", "F2", "WV");
    static const int8_t COL[NALLTRK] = {0, 1, 2, 3, 4, 5, 6, 7, -1, -1, 8, 9, -1};   /* the strips' places (the conductor and the
                                                                              * throws make no sound: none) */
    uint32_t now = plat_ms(), dt = now - m_last;
    uint32_t h = hash_bytes(hash_u(hash_tag2(0x3Cu, (uint32_t)sel | (uint32_t)seq.mute << 4),
                                   ui.solo | (uint32_t)ui.solo_lat << 16), proj.mixm, NTRK);
    float fall = (float)(dt > 1000u ? 1000u : dt) * 0.024f;
    m_last = now;
    for (int t = 0; t < NALLTRK; t++) {          /* the engine's loudest since the last look, then the fall */
        float db = lin_db((float)ui_peak[t] * (1.0f / 16383.5f));   /* (meters_take's) */
        if (t < NTRK && (seq.mute >> t & 1u) && ui_ghost[t] && lev_now(t))   /* a muted track's steps: a meter in grey
                                                      * all the same (at its fader, less for a softer step), an empty
                                                      * track's none, nor a kit's sound muted alone (#142) */
            db = fm_maxf(db, lin_db(tp_level_gain(lev_now(t)) * (float)ui_ghost[t] * (1.0f / 127.0f)) - 6.0f);
        if (dt > 250u)                           /* (back on the page: what piled up meanwhile is old) */
            m_db[t] = m_hold[t] = MIX_DB_LO - 1.0f;
        m_db[t] = fm_maxf(db, m_db[t] - fall);
        if (db >= m_hold[t]) {
            m_hold[t] = db;
            m_hold_ms[t] = now;
        } else if (now - m_hold_ms[t] > 1000u) {
            m_hold[t] -= fall;
        }
        h = hash_u(h, (uint32_t)mix_y(m_db[t]) | (uint32_t)mix_y(m_hold[t]) << 8 |
                      (uint32_t)lev_now(t) << 16);
    }
    if (!begin_main(h))
        return;
    int32_t y0 = MIX_TOP + MIX_H;                /* the wells' foot */
    static const int8_t MARK[3] = {0, -12, -24};
    NAMES(MARK_NM, 3, "0", "-12", "-24");
    for (int i = 0; i < 3; i++)                  /* the scale, at the right */
        ui_t(239, y0 - mix_y((float)MARK[i]) - 4, nm_at(MARK_NM, i), FSPEC(FT_XS, AL_R, CK_FAINT));
    for (int t = 0; t < NALLTRK; t++) {
        if (COL[t] < 0)
            continue;
        int32_t x = 2 + COL[t] * 19 + (COL[t] >= 8 ? 14 : 0);
        int muted = t < NSEQT && (seq.mute >> t & 1u), sound = t < NTRK || is_fx(t);
        uint16_t ink = muted ? K_FAINT : trk_ink(t);      /* (muted: its steps, grey) */
        /* the mixer's (audio) state in the number's place, centred on the column: a crossed speaker muted (grey out
         * of a solo), "W" wet only (in its ink); else the number */
        const int out = t < NTRK && ui.solo && !(ui.solo >> t & 1u), in = t < NTRK && (ui.solo >> t & 1u);
        const int amute = out || (t < NTRK && proj.mixm[t] == MIX_MUTE && !in);
        if (amute) {
            const uint16_t c = out ? K_FAINT : t == sel ? K_TEXT : K_DIM;
            const int32_t gx = x + 7 - 5, gy = 98;      /* (10 wide: the cone 4, a gap, the cross 5; 7 tall, on the
                                                         * digits' middle: their caps 97 .. 105) */
            cv_box(gx, gy + 2, WHR(2, 3, 0), c);
            cv_box(gx + 2, gy + 1, WHR(1, 5, 0), c);
            cv_box(gx + 3, gy, WHR(1, 7, 0), c);
            for (int i = 0; i < 5; i++) {
                cv_box(gx + 5 + i, gy + 1 + i, WHR(1, 1, 0), c);
                cv_box(gx + 9 - i, gy + 1 + i, WHR(1, 1, 0), c);
            }
        } else if (t < NTRK && proj.mixm[t] == MIX_WET)
            text_c(x + 7, 94, &FONT_XS, "W", trk_ink(t));
        else
            ui_t(x + 7, 94, nm_at(SHORT_NM, t), FSPEC(FT_XS, AL_C, t == sel ? CK_TEXT : muted || !sound ? CK_FAINT : CK_DIM));
        if (muted)                               /* the scene's (note) mute: a dim row and a bar */
            ui_r(x + 2, 104, 10, HRC(2, 0, CK_FAINT));
        if (t == sel)
            ui_fr(x - 2, MIX_TOP - 2, 18, HFR(MIX_H + 4, 4, CK_SEL, CK_BG));
        if (!sound)
            continue;
        int32_t lv = mix_y(m_db[t]), pk = mix_y(m_hold[t]);
        int v = lev_now(t);
        int32_t fy = v ? mix_y(lin_db(tp_level_gain(v))) : 0;
        ui_r(x, MIX_TOP, 14, HRC(MIX_H, 3, CK_PANEL));
        for (int i = 0; i < 3; i++)              /* 0, -12, -24 dB */
            ui_r(x + (i ? 4 : 0), y0 - mix_y((float)MARK[i]), i ? 6 : 14, HRC(1, 0, CK_PANEL2));
        if (lv > 0)
            cv_round(x + 3, y0 - lv, 8, lv, 2, ink);
        if (pk > 1)
            cv_box(x + 3, y0 - pk, WHR(8, 1, 0), ink);
        ui_r(x - 1, y0 - fy - 2, 16, HRC(4, 1, amute ? CK_FAINT : t == sel ? CK_SEL : CK_DIM));   /* the fader (dim: muted) */
        ui_r(x + 1, y0 - fy, 12, HRC(1, 0, CK_BG));
    }
    if (ui.solo)
        ui_t(239, 104, ui.solo_lat ? T(SOLO) : T(solo), FSPEC(FT_XS, AL_R, ui.solo_lat ? CK_SEL : CK_TEXT));
}
static __attribute__((noinline)) void master_col(int32_t cx, int val, int pv, uint32_t ck)
{
    const int32_t y0 = PLOT_Y, hh = PLOT_H, v = val * (hh - 10) / 127;
    ui_r(cx, y0, 30, HRC(hh, 4, CK_PANEL));
    ui_r(cx, y0 + hh - v, 30, HRC(v, 4, ck));
    if (pv > 0)
        ui_r(cx + 4, y0 + 2, 22, HRC(pv < hh - 4 ? pv : hh - 4, 3, CK_NOW_M));
}
static void draw_master(void)
{
    int pg = ui.page == P_MASTER ? 0 : 2;
    uint8_t ms[NMS];
    const uint8_t *m = mod_shown(MODT_MST, proj.master, ms, NMS);   /* (MOD VIEW: as the MOD lanes play them) */
    const int32_t x0 = 0, y0 = PLOT_Y, hh = PLOT_H;
    int32_t w = 240, cy = y0 + hh / 2;
    int pv = pg == 2 ? (int)(eng_pump_db * (float)(hh - 10) / 24.0f)   /* the pump's duck, now (pixels) */
                     : (int)(eng_clip * (float)(hh - 10));   /* how deep CLIP is clipping, now (its ceiling: all) */
    uint32_t h = hash_u(hash_bytes(hash_tag2(0x3Au, (uint32_t)pg), m, NMS), (uint32_t)pv);
    if (!begin_main(h))
        return;
    if (pg == 0)
        w = 182;                                     /* (CLIP, KNOB 4, its column on the right) */
    ui_hline(x0, cy, w);
    if (pg == 0) {
        pen_t pn = {0};
        master_col(202, m[MS_CLIP], pv, CK_NOW);     /* CLIP: drive up from bottom, clip depth hanging from top */
        ui_tb(202 + 15, y0 + hh + 3, m[MS_CLIP] ? S_DRIVE : S_DRIVE_OFF, FSPEC(FT_LXS, AL_C, CK_DIM));
        for (int32_t x = 0; x <= w; x++) {           /* the three bands, eased into each other */
            float u = (float)x / (float)w * 3.0f - 0.5f, g0, g1, t, b;
            int i = u < 0.0f ? 0 : u >= 2.0f ? 2 : (int)u;
            static const uint8_t BAND[3] = {MS_EQ_LO, MS_EQ_MID, MS_EQ_HI};
            t = u - (float)i;
            t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            t = t * t * (3.0f - 2.0f * t);
            g0 = (float)m[BAND[i]];
            g1 = (float)m[BAND[i < 2 ? i + 1 : 2]];
            b = g0 + (g1 - g0) * t;
            pen_to(&pn, (float)(x0 + x), (float)cy - (b - 64.0f) * (float)(hh / 2 - 6) / 64.0f, K_NOW);
        }
        ui_tb(1, y0 + hh + 3, S_N_64_KEEPS_A_BAND_FLAT, FSPEC(FT_LXS, AL_L, CK_DIM));
    } else {
        for (int i = 0; i < 4; i++) {
            int32_t x = x0 + i * 60;
            master_col(x + 15, m[MS_PERC + i], i == 3 ? pv : 0, i == 2 ? CK_NOW_M : CK_NOW);
            ui_t(x + 30, y0 + hh + 3, nm_at(MS_NAME, MS_PERC + i), FSPEC(FT_LXS, AL_C, CK_DIM));
        }
    }
}
/* Master Filter: each filter's response (fx.c master_filter_db), 20 Hz .. 20 kHz across, +12 .. -24 dB down; the
 * drums', the melodic group's and the mix's, one above the other, their knobs' values beside */
static void draw_mfilt(void)
{
    uint8_t ms[NMS];
    const uint8_t *m = mod_shown(MODT_MST, proj.master, ms, NMS);   /* (MOD VIEW: as the MOD lanes play them) */
    uint32_t h = hash_tag2(0x3Bu, (uint32_t)m[MS_DFILT] | (uint32_t)m[MS_MELF] << 8 |
                                                     (uint32_t)m[MS_MFILT] << 16 | (uint32_t)m[MS_FRES] << 24);
    const int32_t x0 = 0, w = 240, y0 = LY(10, 2), gap = 4;
    const int32_t ph = (MAIN_H - y0 - 2 * gap - 11) / 3;
    if (!begin_main(h))
        return;
    for (int j = 0; j < 3; j++) {
        const int v = m[j == 0 ? MS_DFILT : j == 1 ? MS_MELF : MS_MFILT], r = m[MS_FRES];
        const int32_t top = y0 + j * (ph + gap), zero = top + ph / 3;   /* (0 dB a third down: +12 above, -24 below) */
        const int on = master_filter_hz(v) != 0.0f;
        pen_t pn = {0};
        char t[16];
        ui_r(x0, top, w, HRC(ph, 4, CK_PANEL));
        ui_hline(x0 + 4, zero, w - 8);
        for (int32_t x = 0; x <= w - 8; x += 2) {
            float hz = 20.0f * fm_exp2f((float)x * (9.9657843f / (float)(w - 8))), db = master_filter_db(v, r, hz);
            db = db > 12.0f ? 12.0f : db < -24.0f ? -24.0f : db;
            pen_to(&pn, (float)(x0 + 4 + x), (float)zero - db * ((float)ph / 36.0f), on ? K_NOW : K_DIM);
        }
        mfilt_text(v, t);
        {   /* (the names over the curve, on the panel's ground) */
            const char *nm = nm_at(MFILT_NAME, j * 3);
            const int32_t ty = top + ph - 2 - FONT_XS.h, tw = ui_tw(FT_XS, t);
            ui_r(x0 + 6, ty, ui_tw(FT_XS, nm) + 4, HRC(FONT_XS.h, 0, CK_PANEL));
            ui_r(x0 + w - 10 - tw, ty, tw + 4, HRC(FONT_XS.h, 0, CK_PANEL));
            ui_t(x0 + 8, ty, nm, FSPEC(FT_XS, AL_L, CK_DIM));
            ui_t(x0 + w - 8, ty, t, FSPEC(FT_XS, AL_R, on ? CK_TEXT : CK_DIM));
        }
    }
}
static const felucca_font_t *setup_f;                /* setup_row's face (0: FONT_S) */
static void setup_row(int32_t y, const char *name, const char *val)
{
    const felucca_font_t *f = setup_f ? setup_f : &FONT_S;
    cv_text(1, y, f, name, K_DIM);
    text_r(239, y, f, val, K_TEXT);
}
#define setup_row_b(y, at, val) setup_row(y, TXT(at), val)
/* the shared LFO: its shape across a cycle, a dot where it is now; the tracks it moves, lit */
static void draw_nofx(void)                         /* FX on the conductor or WEAVE: they play the other tracks */
{
    char t[40];
    if (!begin_main(hash_tag2(0x7F1u, (uint32_t)sel_trk())))
        return;
    const int32_t up = LY(0, 27);
    ui_t(120, 30 - up / 2, (bpe_cat(s_cat(t, nm_at(TRACK_NAME, sel_trk())), S_TAKES_NO_EFFECTS), t), FSPEC(FT_B, AL_C, CK_TEXT));
    ui_tb(120, 56 - up / 2, S_SET_EFFECTS_ON_T1_TO_T8, FSPEC(FT_S_CAP, AL_C, CK_DIM));
}
static void draw_glfo(void)
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    int sh = g[TP_LTYPE] % (NGS + 1), now = (int)(engine_glfo_now() * (float)LY(24, 18)), route = (int)glfo_route();
    uint32_t h = hash_tag2(0x6F0u, (uint32_t)sh | (uint32_t)route << 4 | (uint32_t)g[TP_LDEST] << 12 |
                                           (uint32_t)(now + 32) << 16 | (uint32_t)g[TP_LAMT] << 24);
    h = hash_u(h, g[TP_P1] | (uint32_t)proj.tempo_x10 << 8);
    if (sh - 1 == GS_PUMP)                       /* (its record scrolls) */
        h = hash_u(h, ui.frame / 2);
    const int32_t x0 = 0, w = 230, up = LY(0, 27), cy = 40 - up * 2 / 3;   /* (large type: the rows up) */
    pen_t pn = {0};
    char t[24];
    if (!begin_main(h))
        return;
    if (!sh) {
        ui_tb(120, 24 - up / 2, S_THE_SHARED_LFO_IS_OFF, FSPEC(FT_B, AL_C, CK_TEXT));
        ui_tb(120, 50 - up / 2, S_TURN_KNOB_1_TO_CHOOSE_A_SHAPE, FSPEC(FT_S_CAP, AL_C, CK_DIM));
    } else if (sh - 1 == GS_PUMP) {              /* a pump: a record of its duck, scrolling (duck_trace) */
        duck_trace(NTRK, -engine_glfo_now(), x0, cy - (24 - up / 4), w, (24 - up / 4) * 2);
        ui_tb(1, 72 - up, S_DUCKS_THE_VOLUME, FSPEC(FT_LXS, AL_L, CK_DIM));
        {
            int ks = g[TP_P1];
            char kt[24];
            if (ks >= 1 && ks <= NDRUM)
                s_cat2(kt, TXT(S_KITS), nm_at(DL_SOUND_NAME, ks - 1));
            else
                bpe_cat(s_cat(kt, TXT(S_KITS)), S_ALL_SOUNDS);
            ui_t(239, 72 - up, kt, FSPEC(FT_LXS, AL_R, CK_DIM));
        }
    } else {
        ui_hline(x0, cy, w);
        for (int i = 0; i <= 52; i++) {           /* (the random shape: a few steps, as it holds a value a cycle) */
            float ph = (float)i / 52.0f, v;
            switch (sh - 1) {
            case GS_TRI: v = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;
            case GS_UP: v = 2.0f * ph - 1.0f; break;
            case GS_DOWN: v = 1.0f - 2.0f * ph; break;
            case GS_SQUARE: v = ph < 0.5f ? 1.0f : -1.0f; break;
            case GS_RANDOM: v = (float)((i / 13 * 5 + 3) % 7 - 3) / 3.0f; break;
            default: v = fm_sin_turns(ph); break;
            }
            pen_to(&pn, (float)x0 + ph * (float)w, (float)cy - v * (float)(24 - up / 4), K_NOW);
        }
        ui_r(x0 + w + 4, cy - now - 3, 6, HRC(6, 3, CK_TEXT));   /* (where it is now, at the right) */
        s_cat2(t, T(moves_), nm_at(GLFO_DEST, g[TP_LDEST] % NGD));
        ui_t(1, 72 - up, t, FSPEC(FT_LXS, AL_L, CK_DIM));
        {                                         /* (on a kit: the sound it moves) */
            int ks = g[TP_P1];
            char kt[24];
            s_cat2(kt, TXT(S_KITS), ks >= 1 && ks <= NDRUM ? nm_at(DL_SOUND_NAME, ks - 1) : T(all_sounds));
            ui_t(239, 72 - up, kt, FSPEC(FT_LXS, AL_R, CK_DIM));
        }
    }
    for (int i = 0; i < NTRK; i++) {             /* the tracks it moves: black keys 1-8 */
        int32_t x = i * 61 / 2, on = route >> i & 1;
        cv_box(x, 90 - up, WHR(26, 16, 4), on ? trk_ink(i) : K_PANEL);
        ui_t(x + 13, 92 - up, nm_at(TRACK_NAME, i), FSPEC(FT_LXS, AL_C, on ? CK_BG : CK_DIM));
    }
}
/* Voices (GLO, after LFO): the notes sounding of the most at once (16, fewer while the guard holds them), in the
 * card build the card's voices of CS_CARD_BUDGET (a dot a stereo voice: a mono one half, a fast one more), and the
 * notes cut for new ones by what was full: a track's six, all sixteen, the card */
#if FM1B_SD
static __attribute__((noinline)) void voices_dots(int32_t y, const char *t, int n, int cap, int cur)
{
    const int32_t d = 12, dy = y + LY(23, 24);
    ui_t(1, y, t, FSPEC(FT_XS, AL_L, CK_DIM));
    for (int v = 0; v < n; v++)
        if (v < cap)
            ui_r(v * 76 / 5, dy, d, HRC(d, 3, v < cur ? CK_NOW : CK_LINE));
        else
            ui_fr(v * 76 / 5, dy, d, HFR(d, 3, CK_LINE, CK_BG));
}
static void draw_voices(void)
{
    char t[64], *e;
    const int cch = (int)(synth_card_load() + 0.5f);
    const uint32_t c0 = synth_notes_cut[SC_TRACK], c1 = synth_notes_cut[SC_ALL], c2 = synth_notes_cut[SC_CARD],
                   c3 = synth_notes_cut[SC_RING];
    uint32_t h = hash_tag2(0x7C1Eu ^ (uint32_t)eng_voices << 8 ^ (uint32_t)eng_voices_max << 16 ^
                                            (uint32_t)cch << 24, c0 | c1 << 11 | c2 << 22 ^ c3 << 5);
    if (!begin_main(h))
        return;
    const int32_t ty = LARGE ? title_sub(T(voices), "", K_DIM) : (ui_t(1, 4, T(voices), FSPEC(FT_B, AL_L, CK_TEXT)), 27),
                  rh = LY(38, 40);
    s_num(bpe_cat_num(t, S_ALL_TRACKS_2, (uint32_t)eng_voices), T(_of_), (uint32_t)eng_voices_max);
    voices_dots(ty, t, NVOICE, eng_voices_max, eng_voices);
    e = s_cat(s_num(t, "card: ", (uint32_t)(cch / 2)), cch & 1 ? ".5" : "");
    s_num(e, T(_of_), (uint32_t)(synth_card_budget * 0.5f));
    voices_dots(ty + rh, t, CS_CARD_BUDGET / 2, ((int)synth_card_budget + 1) / 2, (cch + 1) / 2);
    e = s_num(bpe_cat_num(t, S_NOTES_CUT_TRACK, c0), ", all ", c1);
    bpe_cat_num(bpe_cat_num(e, S_CARD, c2), S_RINGS, c3);
    ui_t(1, ty + 2 * rh, t, FSPEC(FT_XS, AL_L, CK_DIM));
}
#endif
static uint32_t status_peak;                          /* the highest peak shown since the screen reader said it (ui.c) */
static void draw_status(void)
{
    char t[24], *e;
    if (!LOOM_DEBUGPG)                               /* (a release has no Debug page: diag.h) */
        return;
    uint32_t cpu = plat_cpu_pct(), peak = plat_cpu_peak_pct(), xr = plat_xruns();
    if (peak > status_peak)
        status_peak = peak;
    uint32_t h = hash_tag2(0x57Au, cpu | peak << 8 | (uint32_t)eng_voices << 16 | (uint32_t)eng_voices_max << 24);
    h = hash_u(h, xr ^ eng_guard_count << 8 ^ (uint32_t)engine_core2_state() << 28 ^ (uint32_t)CYMBALS_OK() << 31);
    if (!begin_main(h))
        return;
    if (LARGE)                                       /* (large type: the debug build's seven rows at 12 px) */
        setup_f = &LFONT_XS;
    e = num_s(cpu, t);
    e = bpe_cat(e, S_PEAK);
    e = num_s(peak, e);
    s_cat(e, "%");
    setup_row_b(LY(2, 1), S_AUDIO_LOAD, t);
    e = num_s((uint32_t)eng_voices, t);
    e = s_cat(e, T(_of_));
    e = num_s((uint32_t)eng_voices_max, e);
    setup_row(LY(18, 14), T(voices), t);
    setup_row_b(LY(34, 27), S_SECOND_CORE, nm_at(CORE2_NAME, engine_core2_state() & 3));
    if (LARGE) {                                     /* (large type: the guard and the dropouts one row) */
        s_num_s(s_num_s(t, eng_guard_count, " / "), xr, "");
        setup_row_b(40, S_GUARD_TRIPS_DROPOUTS, t);
    } else {
        num_s(eng_guard_count, t);
        setup_row_b(50, S_GUARD_TRIPS, t);
        num_s(xr, t);
        setup_row_b(66, S_DROPOUTS, t);
    }
    setup_row_b(LY(82, 53), S_VERSION, APP_VERSION);
    setup_row_b(LY(98, 66), S_N_909_CYMBALS, CYMBALS_OK() ? T(installed) : T(missing));
    setup_f = 0;   /* (the resource region: the
                                                                                     * installer writes them) */
}

/* the page's ink: that of the track its header names; the project's own color (theme->aux, as COND, THROW and MOD) on a
 * page of the whole project (Song, Throws, GLO's but Mix, whose knobs are the track's): the same on every track (#114) */
static uint16_t page_ink(void) { return page_proj() ? theme->aux : trk_ink(page_trk(ui.page)); }
static void ink_follow(void)                         /* another track: its ink, every band drawn again */
{
    int trk = sel_trk();
    const int big = loom_type(large_type());                  /* (gfx_loom.c) */
    const bands_t *b = ui.page == P_GRID ? &COMPACT_BANDS[is_drum(trk) ? (big ? 2 : 3) : big] :
                       &BANDS[!big ? 0 : steps_page(ui.page) && is_seqt(trk) && trk != AUX_WEAVE ? 2 : 1];
    theme = THEME_OF_PROJ();
    if (k_th == theme && k_now == page_ink() && band == b)
        return;
    if (k_th != theme || band != b)                  /* another theme or type: the whole screen, the gaps between the
                                                      * bands too */
        lcd_fill(0, 0, 240, 240, K_BG);
    band = b;
    large_on = (uint8_t)big;
    k_th = theme;
    k_now = page_ink();
    k_tint = ink_mix(k_now, theme->tint);
    k_mid = ink_mix(k_now, theme->mid);
    for (uint32_t i = 0; i < sizeof ui.sig / sizeof ui.sig[0]; i++)
        ui.sig[i] ^= 0x5A5A5A5Au;
}
/* ARP's Weave page: what is woven into the track and how, in words with their names, and its first bar three
 * ways: its own steps, the other pattern's, and what plays woven (each step in the ink of the pattern it came from) */
static void weave_row(int32_t y, const char *label, uint16_t lc, const tpat_t *p, const tpat_t *a,
                      const tpat_t *b, int ka, int kb, int rule, uint16_t ca, uint16_t cb, int bar)
{
    cv_text(1, y - LARGE, LARGE ? F_CAP : &FONT_XS, label, lc);   /* (large type: the label small, as the cells) */
    for (int j = 0; j < 16; j++) {               /* the bar shown (OCT): steps bar * 16 .., a shorter pattern round again */
        int32_t x = 49 + j * 12;
        int i = bar * 16 + j;
        step_t w;
        const step_t *st = &w, *own = pst(a, i % (tp_len(a) ? tp_len(a) : 1));
        uint16_t c;
        if (p)
            st = pst(p, i % (tp_len(p) ? tp_len(p) : 1));
        else
            weave_step(&pats, a, ka, b, kb, rule, (uint32_t)i, &w);
        c = step_empty(st) ? K_PANEL : p ? (p == a ? ca : cb) : memcmp(&w, own, sizeof w) ? cb : ca;
        cv_box(x, y + 1, WHR(10, 10, 2), c);
        if (j % 4 == 0 && step_empty(st))
            ui_r(x + 4, y + 9, 1, HRC(2, 0, CK_LINE));     /* (the beats, where nothing is) */
    }
}
static void draw_weave(int trk)
{
    int f = wv_from(trk), r = wv_rule(trk);
    uint32_t h = hash_tag2(0x57u, (uint32_t)trk | (uint32_t)f << 4 | (uint32_t)wv_pat(trk) << 8 |
                                          (uint32_t)r << 12 | (uint32_t)cur_pat(trk) << 16 |
                                          (uint32_t)((seq.wv_live | seq.wv_rec) >> trk & 1u) << 24 |
                                          (uint32_t)wv_cued(trk) << 25 | (uint32_t)ui.bar << 26);
    char t[56], an[12], bn[12], *e;
    if (f) {
        const tpat_t *a = tpat(trk), *b = &pats.pat[f - 1][wv_pat(trk)];
        h = hash_pat(hash_pat(h, a), b);
        for (int i = 0; i < tp_len(a) || i < tp_len(b); i++)   /* (and their steps: one written here, an undo) */
            h = hash_bytes(hash_bytes(h, (const uint8_t *)pst(a, i), sizeof(step_t)), (const uint8_t *)pst(b, i), sizeof(step_t));
    }
    if (!begin_main(h))
        return;
    if (!f) {
        s_cat2(bpe_cat(t, S_NOTHING_WOVEN_INTO), nm_at(TRACK_NAME, trk), T(_yet));
        ui_t(120, LY(40, 26), t, FSPEC(ui_tw(FT_B, t) <= 228 ? FT_B : FT_LB, AL_C, CK_TEXT));   /* ("COND ...": a size down;
                                                       * the keys' hints below, at the foot) */
        return;
    }
    trk_pat(an, trk, cur_pat(trk));   /* "T2 P1", "T1 P3" */
    trk_pat(bn, f - 1, wv_pat(trk));
    s_cat(bpe_cat(s_cat(t, bn), S_WOVEN_INTO), an);   /* "T1 P3 woven into T2 P1": T2 changes, T1 plays as it was */
    if (!LARGE)                                      /* (large type: the header and the knobs say it) */
        ui_t(1, 2, t, FSPEC(FT_B, AL_L, CK_TEXT));
    e = s_cat2(t, T(by_), nm_at(WEAVE_NAME, r));
    e = s_cat(e, ": ");
    if (r == WV_BARS || r == WV_STEPS) {             /* in words, with their names */
        e = s_cat(bpe_cat(e, r == WV_BARS ? S_A_BAR_OF : S_A_STEP_OF), an);
        s_cat(bpe_cat(e, S_THEN), bn);
    } else
        bpe_cat(s_cat(bpe_cat(s_cat(e, r == WV_RHYTHM ? an : bn), S_S_RHYTHM), r == WV_RHYTHM ? bn : an), S_S_PITCH);
    ui_tf(1, LY(26, 2), t, FWCAP(FT_LXS, 238, CK_NOW, 0));   /* (large type: an explanation's size) */
    {
        const tpat_t *a = tpat(trk), *b = &pats.pat[f - 1][wv_pat(trk)];
        uint16_t ca = trk_ink(trk), cb = f - 1 == trk || trk_ink(f - 1) == ca ? K_TEXT : trk_ink(f - 1);
        int ka = wv_kind(trk), kb = wv_kind(f - 1), la = tp_len(a) > tp_len(b) ? tp_len(a) : tp_len(b);
        int nb = (la + 15) / 16, bar = ui.bar < nb ? ui.bar : nb - 1;
        /* (large type: the rows 12 apart in the shorter band, the status line under them) */
        weave_row(LY(44, 20), an, K_DIM, a, a, b, ka, kb, r, ca, cb, bar);
        weave_row(LY(58, 33), bn, K_DIM, b, a, b, ka, kb, r, ca, cb, bar);
        ui_hline(49, LY(73, 46), 190);
        weave_row(LY(77, 49), T(plays), K_TEXT, 0, a, b, ka, kb, r, ca, cb, bar);
        if (nb > 1) {                                /* more than a bar: which one, OCT for the others */
            char bt[16];
            s_num(s_num(bt, T(bar_), (uint32_t)bar + 1u), T(_of_), (uint32_t)nb);
            ui_t(239, LY(98, 64), bt, FSPEC(FT_LXS, AL_R, CK_DIM));
        }
    }
    if (!wv_cued(trk))
        bpe_cat(s_cat2(t, "on: ", nm_at(TRACK_NAME, trk)), S_PLAYS_WOVEN);
    else if ((seq.wv_live | seq.wv_rec) >> trk & 1u)
        bpe_cat(t, S_WEAVING_NOW);
    else
        bpe_cat_num(t, S_PRESS_WEAVE_S_WHITE_KEY, (uint32_t)trk + 1u);   /* (short: "bar 2 of 4" beside it) */
    ui_tf(1, LY(98, 64), t, FWCAP(FT_LXS, LY(238, 171), !wv_cued(trk) || (seq.wv_live | seq.wv_rec) >> trk & 1u ? CK_NOW : CK_DIM, 0));
}
/* the WEAVE track's page: the ten tracks it weaves (white keys 1-10), each with its weave, lit while it weaves */
static void draw_weave_play(void)
{
    uint32_t on = (uint32_t)(seq.wv_live | seq.wv_rec | seq.wv_always);
    uint32_t h = hash_tag2(0x5Au, on | (uint32_t)proj.trk[AUX_WEAVE].par[TP_E1] << 16);
    int any = 0;
    for (int t = 0; t < NSEQT; t++)
        h = hash_u(h, (uint32_t)wv_from(t) | (uint32_t)wv_pat(t) << 8 | (uint32_t)wv_rule(t) << 12);
    if (!begin_main(h))
        return;
    for (int t = 0; t < NSEQT; t++) {
        /* (large type: the cells 32 high, the name at 15 px and what it weaves with under it; the rule on ARP's Weave) */
        int32_t x = (t % 5) * 49, y = LY(2 + (t / 5) * 48, (t / 5) * 34);
        int f = wv_from(t), lit = on >> t & 1u;
        char wt[16];
        ui_r(x, y, 44, HRC(LY(46, 32), 5, lit ? CK_NOW : f ? CK_PANEL2 : CK_PANEL));
        ui_t(x + 22, LY(y + 3, y + 1), nm_at(TRACK_NAME, t),
             FSPEC(t < NTRK ? FT_LS : FT_LXS, AL_C, lit ? CK_BG : f ? CK_TEXT : CK_FAINT));
        if (f) {                                 /* "+T1 P3" (its own: "+P3"), the rule */
            if (t == f - 1)
                s_num(wt, "+P", (uint32_t)wv_pat(t) + 1u);
            else
                trk_pat(s_cat(wt, "+"), f - 1, wv_pat(t));
            ui_t(x + 22, LY(y + 18, y + 17), wt, FSPEC(FT_LXS, AL_C, lit ? CK_BG : CK_DIM));
            if (!LARGE)
                ui_t(x + 22, y + 29, nm_at(WEAVE_NAME, wv_rule(t)), FSPEC(FT_XS, AL_C, lit ? CK_BG : CK_DIM));
            any = 1;
        } else
            ui_t(x + 22, LY(y + 22, y + 16), "-", FSPEC(FT_LXS, AL_C, CK_FAINT));
    }
    ui_tb(1, LY(99, 66), !any ? S_NO_WEAVES_YET_SET_ONE_UP_ON_A_TRACK_S_ARP : proj.trk[AUX_WEAVE].par[TP_E1] ? S_TAP_A_KEY_TO_WEAVE_AGAIN_TO_STOP : S_HOLD_A_KEY_TO_WEAVE_ITS_TRACK, FSPEC(FT_LXS, AL_L, CK_DIM));
}
/* the MOD page: the lane picked as it plays over the pattern's steps (a glide's line, a step's stairs; its values dots,
 * the held step outlined, the keys' 16 steps shaded, the playhead), its name and kind above, the pattern below */
static void mod_curve(const lane_t *L, const uint8_t *val, int len, int v0, int16_t *out)   /* each step's value as it plays (-1 none) */
{
    int last = -1, lv = v0;
    for (int s = 0, q; s < len; s++) {
        if (val[s] != LOCK_NONE) {
            out[s] = (int16_t)(lv = val[s]);
            last = s;
            continue;
        }
        for (q = s + 1; q < len && val[q] == LOCK_NONE; q++)
            ;
        if (!lane_glide(L) || q >= len)              /* a step lane, or past the last value: held (none before) */
            out[s] = (int16_t)(last >= 0 ? lv : -1);
        else if (last < 0)                           /* moving to the first value, from where the target is */
            out[s] = (int16_t)(v0 + (int)((float)(val[q] - v0) * lane_curve(lane_shape(L), (float)s / (float)q)));
        else
            out[s] = (int16_t)(lv + (int)((float)(val[q] - lv) * lane_curve(lane_shape(L), (float)(s - last) /
                                                                                   (float)(q - last))));
    }
}
/* a moving lane's value at p (steps, a step's centre at its index: between them, in its shape; mod_curve's) */
static float mod_curve_at(const lane_t *L, const uint8_t *val, int len, int v0, float p)
{
    int a, q, la;
    float va;
    if (p < 0.0f)
        p = 0.0f;
    a = (int)p;
    for (la = a; la >= 0 && val[la] == LOCK_NONE; la--)
        ;
    for (q = a + 1; q < len && val[q] == LOCK_NONE; q++)
        ;
    va = la >= 0 ? (float)val[la] : (float)v0;
    if (q >= len)                                    /* (past the last value: held) */
        return va;
    if (la < 0)
        la = 0;
    return va + ((float)val[q] - va) * lane_curve(lane_shape(L), (p - (float)la) / (float)(q - la));
}
/* the pattern's length in bars ("32 bars", "1 bar"), else beats ("3 beats"), else sixteenths */
static void mod_len_text(int six, char *t)
{
    const char *u = six % 16 ? six % 4 ? T(_sixteenth) : T(_beat) : T(_bar);
    const int n = six % 16 ? six % 4 ? six : six / 4 : six / 16;
    s_cat2(num_s((uint32_t)n, t), u, n == 1 ? "" : "s");
}
/* the grid under a lane: lines at the bars (a bar a step or longer: every 4 bars), ticks at the beats (at the bars),
 * each at the step nearest; ticks only where they are 2 steps apart or more (a bar a step: every step) */
static void mod_grid(int len, int six, int32_t gx, int32_t gw, int32_t gy, int32_t gh)
{
    const int big = six >= 8;                        /* (a step half a bar or more: ticks the bars, lines every 4) */
    const int lu = big ? 64 : 16, tu = big ? 16 : 4;  /* sixteenths a line, a tick */
    for (int u = 1; u * tu < len * six; u++) {
        const int st = (u * tu + six / 2) / six, line = !(u * tu % lu);
        const int32_t x = gx + gw * st / len;
        if (st <= 0 || st >= len)
            continue;
        if (line)
            ui_r(x, gy - 3, 1, HRC(gh + 6, 0, CK_FAINT));
        else if (big || tu >= 2 * six)               /* (a beat's tick 2 steps apart at least; a bar's each) */
            ui_r(x, gy + gh + 1, 1, HRC(3, 0, CK_DIM));
    }
}
static __attribute__((noinline)) void draw_mod(void)
{
    uint8_t ix[NMODL];
    const int pt = mod_pat_now(), n = mod_lanes_now(ix), l = mod_lane_now();
    const modpat_t *mp = &pats.mod[pt];
    const int len = md_len(mp) < 1 ? 1 : md_len(mp) > MOD_STEPS ? MOD_STEPS : md_len(mp), pos = playing() && seq.mod_pat == pt ? seq.mod_pos : -1;
    const int six = mod_scale_six(mp->scale);
    const lane_t *L = l >= 0 ? &pats.lane[l] : 0;
    const int tg = L ? lane_mod_tgt(L) : 0, v0 = L ? mod_val(tg, L->param) : 0;
    const int32_t gx = 0, gw = 240, gy = LY(20, 18), fy = MAIN_H - F_CAP->h - 1, gh = fy - gy - 7;
    uint32_t h = hash_u(hash_tag2(0x4Du, (uint32_t)pt | (uint32_t)(l + 1) << 4 | (uint32_t)ui.bar << 12),
                        (uint32_t)len | (uint32_t)(pos + 1) << 16);
    int16_t cv[MOD_STEPS];
    uint8_t mv[MOD_STEPS];                           /* (the lane's values, its pages' lanes together) */
    char t[40];
    for (int i = 0; i < MOD_STEPS; i++)
        mv[i] = L ? (uint8_t)mval(l, i) : LOCK_NONE;
    h = hash_u(h, (uint32_t)ui.held | (uint32_t)n << 16 | (uint32_t)v0 << 20 | (uint32_t)mp->scale << 28);
    h = hash_u(h, (uint32_t)ui.mod_tap | (uint32_t)ui.mod_tap_l << 8);
    h = hash_u(h, (uint32_t)pats.scene_mod[cur_scene()] | (uint32_t)(L ? L->pat : 0) << 8 | (uint32_t)ui.mod_learn << 16 |
                      (uint32_t)ui.mod_lane << 24);
    for (int i = 0; L && i < MOD_STEPS; i += 4)
        h = hash_u(h, (uint32_t)mv[i] | (uint32_t)mv[i + 1] << 8 | (uint32_t)mv[i + 2] << 16 | (uint32_t)mv[i + 3] << 24);
    if (!begin_main(h))
        return;
    if (mod_none()) {                                /* the scene plays none: what to do */
        ui_tb(120, LY(34, 16), LARGE ? S_NO_MOD_PATTERN_HERE : S_NO_MOD_PATTERN_IN_THIS_SCENE, FSPEC(FT_B_LS, AL_C, CK_TEXT));
        ui_tb(120, LY(58, 44), S_TURN_KNOB_1_TO_CHOOSE_ONE, FSPEC(FT_S_CAP, AL_C, CK_DIM));
        ui_tb(120, LY(74, 60), S_FOR_THIS_SCENE, FSPEC(FT_S_CAP, AL_C, CK_DIM));
        return;
    }
    if (!L) {
        bpe_cat_num(t, S_NO_LANES_ON_P, (uint32_t)pt + 1u);
        ui_t(120, LY(34, 16), t, FSPEC(FT_B, AL_C, CK_TEXT));
        ui_tb(120, LY(58, 44), ui.mod_learn ? S_TURN_THE_KNOB_YOU_WANT_TO_MOVE : S_PRESS_SEL_TO_ADD_ONE, FSPEC(FT_S_CAP, AL_C, CK_DIM));
        if (!ui.mod_learn)
            ui_tb(120, LY(74, 60), S_OR_LEARN_ONE_FROM_A_KNOB, FSPEC(FT_S_CAP, AL_C, CK_DIM));
        return;
    }
    const uint16_t ink = tg < NTRK ? trk_ink(tg) : theme->aux;   /* (a track's color; the master's, FX 1's and 2's: the project's) */
    {                                                /* its name, which lane of how many; glide or step, the length */
        char *e;
        mod_tgt_name(tg, L->param, t);
        cv_text(gx + 1, 0, LARGE ? &LFONT_S : &FONT_S, t, ink);
        e = num_s((uint32_t)ui.mod_lane % NMODL + 1u, t);
        e = s_cat2(s_num_s(s_cat(e, "/"), (uint32_t)n, " "), nm_at(LANE_SHAPE_NAME, lane_shape(L)), ", ");
        mod_len_text(len * six, e);
        ui_t(gx + gw - 1, LY(2, 0), t, FSPEC(FT_LXS, AL_R, CK_DIM));
    }
    mod_grid(len, six, gx, gw, gy, gh);
    if (len > 16) {                                  /* the keys' 16 steps: a bar under the curve */
        int b0 = ui.bar * 16 < len ? ui.bar * 16 : 0, b1 = b0 + 16 < len ? b0 + 16 : len;
        ui_r(gx + gw * b0 / len, gy + gh + 5, gw * b1 / len - gw * b0 / len, HRC(2, 0, CK_DIM));
    }
    mod_curve(L, mv, len, v0, cv);
    {
        const int lo = mod_lo(tg, L->param), hi = mod_hi(tg, L->param), span = hi > lo ? hi - lo : 1;
        float px = -1.0f, py = 0.0f;
        for (int s = 0; s < len; s++) {
            const float x = (float)gx + ((float)s + 0.5f) * (float)gw / (float)len;
            const float y = (float)(gy + gh) - (float)(clampi(cv[s], lo, hi) - lo) * (float)gh / (float)span;
            if (cv[s] < 0) {
                px = -1.0f;
                continue;
            }
            if (px >= 0.0f) {
                if (lane_glide(L)) {                 /* its shape: a point every 2 pixels */
                    float qx = px, qy = py;
                    for (float sx = px + 2.0f; qx < x; sx += 2.0f) {
                        const float ex = sx < x ? sx : x, p = (ex - (float)gx) * (float)len / (float)gw - 0.5f;
                        const float ey = ex < x ? (float)(gy + gh) - (fm_clampf(mod_curve_at(L, mv, len, v0, p), (float)lo,
                                                                                (float)hi) - (float)lo) * (float)gh /
                                                                       (float)span
                                                : y;
                        cv_linef(qx, qy, ex, ey, ink, 1.6f);
                        qx = ex;
                        qy = ey;
                    }
                } else {                             /* stairs: along, then up or down at the step */
                    cv_linef(px, py, x - (float)gw / (float)len * 0.5f, py, ink, 1.6f);
                    cv_linef(x - (float)gw / (float)len * 0.5f, py, x - (float)gw / (float)len * 0.5f, y, ink, 1.6f);
                    cv_linef(x - (float)gw / (float)len * 0.5f, y, x, y, ink, 1.6f);
                }
            }
            px = x;
            py = y;
            if (s == len - 1)
                cv_linef(x, y, (float)(gx + gw), y, ink, 1.6f);
        }
        for (int s = 0; s < len; s++) {              /* the values: dots; the held step outlined */
            const int32_t x0 = gx + gw * s / len, x1 = gx + gw * (s + 1) / len;
            if (s / 16 == ui.bar && (ui.held ? ui.held >> (s % 16) & 1u : s == mod_tap_step(l)))
                ui_fr(x0, gy - 3, x1 - x0 > 3 ? x1 - x0 : 3, HFR(gh + 6, 1, CK_SEL, CK_BG));
            if (mv[s] != LOCK_NONE)
                cv_dotf((float)gx + ((float)s + 0.5f) * (float)gw / (float)len,
                        (float)(gy + gh) - (float)(clampi(mv[s], lo, hi) - lo) * (float)gh / (float)span,
                        len > 32 ? 1.6f : 2.4f, K_TEXT);
        }
    }
    if (pos >= 0 && pos < len)                       /* the playhead */
        ui_r(gx + gw * pos / len + gw / len / 2, gy - 3, 2, HRC(gh + 6, 0, CK_TEXT));
    {                                                /* the pattern: its steps, a step's sixteenths; its bars */
        char *e = num_s((uint32_t)len, t);
        e = bpe_cat(e, len == 1 ? S_STEP : S_STEPS);
        if (mp->scale == TS_1 || mp->scale == TS_2 || mp->scale == TS_4 || mp->scale == TS_16)   /* "a beat each" */
            bpe_cat(e, mp->scale == TS_1 ? S_A_SIXTEENTH_EACH : mp->scale == TS_2 ? S_AN_EIGHTH_EACH : mp->scale == TS_4 ? S_A_BEAT_EACH : S_A_BAR_EACH);
        else
            bpe_cat(s_cat(e, nm_at(TS_NAME, mp->scale % NTS)), S_SIXTEENTHS_EACH);
        ui_t(gx + 1, fy, t, FSPEC(FT_LXS, AL_L, CK_DIM));
        for (int b = 0; b < (len + 15) / 16; b++)
            ui_r(gx + gw + 3 - 4 * 12 + b * 12, fy + 3, 9, HRC(7, 2, b == ui.bar ? CK_TEXT : pos >= 0 && pos / 16 == b ? CK_NOW : CK_LINE));
    }
}
static void draw_main(int trk);
static uint8_t grid_labels_valid;
static void draw_page(void)
{
    if (ui.page != P_GRID || ui.card || lst.open
#if LOOM_CARD
        || cfb.on
#endif
    )
        grid_labels_valid = 0;
    if (ui.card) {
        draw_card();
        return;
    }
#if LOOM_CARD
    if (cfb.on) {
        draw_fb();
        return;
    }
#endif
    if (lst.open) {
        draw_list();
        return;
    }
    {
        const int trk = sel_trk();
        main_drawn = 0;                              /* the first strip decides; the rest, if it drew */
        for (main_r0 = 0; main_r0 < MAIN_H; main_r0 += CV_ROWS) {
            draw_main(trk);
            if (!main_drawn)
                break;
            main_blit();
        }
        main_r0 = 0;
    }
}
/* the Euclid page: how many hits over how many steps, what it does, and the steps of one round, its hits lit */
static __attribute__((noinline)) void draw_euclid(int trk)
{
    const int n = is_seqt(trk) && !is_aux(trk) ? eu_len(trk) : 0, k0 = n ? eu_get(trk, EU_PULSES) : 0, k = k0 < n ? k0 : n;
    const int r = n ? eu_get(trk, EU_ROT) % n : 0, cs = LARGE ? 10 : 13, rows = (n + 15) / 16 > 4 ? 4 : (n + 15) / 16;
    const uint32_t h = hash_u(hash_u(hash_tag2(0x45u, (uint32_t)trk | (uint32_t)ui.dsound << 8 | (uint32_t)n << 16),
                                     (uint32_t)k | (uint32_t)r << 8), (uint32_t)cur_pat(trk));
    char t[48];
    if (!begin_main(h))
        return;
    if (!n) {
        bpe_cat(t, S_EUCLID_WORKS_ON_T1_TO_T8);
        ui_wrap(1, LY(20, 10), t, FWCAP(FT_XS_LS, 238, CK_DIM, 0));
        return;
    }
    t[0] = 0;
    if (k)
        s_cat(num_s((uint32_t)n, s_cat(num_s((uint32_t)k, t), T(_of_))), "");
    else
        s_cat(t, T(Off));
    ui_t(1, LY(8, 2), t, FSPEC(FT_L, AL_L, CK_TEXT));
    if (!LARGE) {
        bpe_cat(t, k ? S_SPREADS_PULSES_ACROSS_YOUR_PATTERN : S_TURN_PULSES_TO_ADD_HITS);
        ui_wrap(1, 40, t, FWCAP(FT_XS, 238, CK_DIM, 0));
    }
    for (int i = 0; i < rows * 16 && i < n; i++)
        ui_r(1 + (i % 16) * (cs + 2), LY(64, 38) + (i / 16) * (cs + 2), cs,
             HRC(cs, LARGE ? 2 : 3, eu_hit(k, n, r, i) ? CK_TEXT : CK_PANEL));
}
enum { GRID_DRUM_CW = 12, GRID_NOTE_CW = 13, GRID_Y = 21, GRID_COLS = 16, GRID_DRUM_ROW_H = 12,
       GRID_GROUP = 4, GRID_KEY_X = 2, GRID_KEY_W = 25, GRID_BLACK_W = 13,
       GRID_DRUM_LEFT = 240 - GRID_COLS * GRID_DRUM_CW - (GRID_COLS / GRID_GROUP - 1) };

static int grid_column_x(int left, int width, int col)
{
    return left + col * width + col / GRID_GROUP;
}
static int key_note(int k);

typedef struct {
    uint8_t onset : 4, tail : 4;
} grid_note_cell_t;
_Static_assert(GRID_NOTE_CW < 16 && sizeof(grid_note_cell_t) == 1, "both widths fit in one byte");

/* A pitch sustains until the longest currently active note on it ends.
 * Walk the preceding lap too, so the first displayed step gets its tails. */
static void grid_notes(const tpat_t *tp, int first, int low,
                       grid_note_cell_t cells[GRID_PITCHES][GRID_COLS],
                       uint16_t *above, uint16_t *below)
{
    const int len = tp_len(tp), loop = len * 100;
    const int last = first + GRID_COLS < len ? first + GRID_COLS : len;
    if (first >= last)
        return;
    uint16_t ends[GRID_PITCHES] = {0};
    for (int s = first - len; s < last; s++) {
        const int time = s * 100;
        const int shown = s >= first;
        const int col = s - first;
        if (shown) {
            for (int pitch = 0; pitch < GRID_PITCHES; pitch++) {
                if (ends[pitch] > time) {
                    const int units = ends[pitch] - time;
                    cells[pitch][col].tail = (uint8_t)(units >= 100 ? GRID_NOTE_CW : (units * GRID_NOTE_CW + 99) / 100);
                }
            }
        }
        const step_t *st = pst(tp, s < 0 ? s + len : s);
        if (!st->note[0])
            continue;
        const int duration = st->len ? step_len_q(st->len) * 25 : tp->nlen;
        const int end = time + (duration < loop ? duration : loop);
        const int onset = ((GRID_NOTE_CW - 1) * clampi(duration, 50, 100) + 50) / 100;
        for (int n = 0; n < SN && st->note[n]; n++) {
            const int pitch = st->note[n] - low;
            if ((unsigned)pitch < GRID_PITCHES) {
                if (end > (int)ends[pitch])
                    ends[pitch] = (uint16_t)end;
                if (shown)
                    cells[pitch][col].onset = (uint8_t)onset;
            } else if (shown) {
                if (pitch < 0)
                    *below |= (uint16_t)(1u << col);
                else
                    *above |= (uint16_t)(1u << col);
            }
        }
    }
}

/* Paint a small one-bit glyph, least significant bit first in each row. */
static __attribute__((noinline)) void grid_glyph(int x, int y, int width, uint32_t bits, uint16_t ink)
{
    for (; bits; y++)
        for (int col = 0; col < width; col++, bits >>= 1)
            if (bits & 1u)
                cv_rect(x + col, y, 1, 1, ink);
}

/* Small chevrons share a column with the lock dot without covering a pitch cell. */
static void grid_chevron(int x, int y, int up, uint16_t color)
{
    const uint32_t tip = 4u, arms = 10u << 5, ends = 17u;
    grid_glyph(x, y, 5, up ? tip | arms | (ends << 10) : ends | arms | (tip << 10), color);
}

/* Mark sound locks in their cells and other parameter locks above the column. */
static uint16_t grid_drum_locks(int trk, int pt, int first, int len, const uint16_t *ends, uint16_t *cell_locks)
{
    uint16_t columns = 0;
    for (int k = 0; k < NLANE; k++) {
        const lane_t *l = &pats.lane[k];
        if (!lane_on(l, first) || l->trk != trk || l->pat != pt || lane_is_note(l->param))
            continue;
        const int key = tp_dkey(l->param);
        for (int i = 0; i < GRID_COLS && first + i < len; i++) {
            if (l->val[LV(first + i)] == LOCK_NONE)
                continue;
            const uint16_t bit = (uint16_t)(1u << i);
            if (key >= 0 && key < NDRUM && first + i < ends[key])
                cell_locks[key] |= bit;
            else
                columns |= bit;
        }
    }
    return columns;
}

static char grid_hit_symbol(const hit_t *hit)
{
    const unsigned first = SC_OF(hit->comp), second = SC_OF(hit->comp2);
    const int count = !!hit->cond + !!first + !!second;
    if (count > 1)
        return '+';
    if (hit->cond == COND_NFILL)
        return 'f';
    if (hit->cond)
        return hit->cond >= COND_LAST ? 'L' : hit->cond >= COND_FILL ? 'F' : '%';
    return txt0(nm_at(COMP_GLYPH, (first ? first : second) % NSC));
}

typedef struct {
    union {
        struct {
            uint32_t attack[GRID_COLS];
            char symbol[NDRUM][GRID_COLS];
            uint16_t cell_locks[NDRUM], ends[NDRUM], euclid[NDRUM];
            int16_t pos[NDRUM];
        };
        struct {
            grid_note_cell_t cells[GRID_PITCHES][GRID_COLS];
            uint32_t dim_rows;
            uint16_t above, below;
            uint8_t selected_above, selected_below;
        };
    };
    uint32_t selected_rows;
    uint16_t locks, step_modifiers;
    uint8_t freeplay;
    uint8_t rec_col;  /* the recording cursor's column + 1 (0 when hidden) */
    char name[NAME_LEN + 2], summary[48];
} grid_frame_t;

static __attribute__((noinline)) void grid_prepare_drum(grid_frame_t *f, int trk, int first, int play)
{
    const tpat_t *tp = tpat(trk);
    const int pt = cur_pat(trk), len = tp_len(tp);
    const int eu = lfind(trk, pt, LANE_EUC, 0);
    int loop_start, loop_end;
    pat_loop(tp, &loop_start, &loop_end);
    f->selected_rows = 1u << (ui.dsound % NDRUM);
    for (int i = 0; i < GRID_COLS && first + i < len; i++) {
        const step_t *st = pst(tp, first + i);
        hit_t hit;
        hit_of_step(st, &hit);
        f->attack[i] = kit_mask(st);
        if (!hit_plain(&hit))
            f->step_modifiers |= (uint16_t)(1u << i);
    }
    for (int row = 0; row < NDRUM; row++) {
        const int ln = lfind(trk, pt, (int)(LANE_HIT0 + (unsigned)row), first);
        if (ln >= 0) {
            for (int i = 0; i < GRID_COLS && first + i < len; i++) {
                const unsigned entry = pats.lane[ln].val[LV(first + i)];
                if ((f->attack[i] >> row & 1u) && entry < NHIT)
                    f->symbol[row][i] = grid_hit_symbol(&pats.hit[entry]);
            }
        }
        const int own = drum_len_plays(drum_len(pats.lane, trk, pt, row), tp);
        f->ends[row] = (uint16_t)(own ? own : len);
        f->pos[row] = (int16_t)(own && play >= 0 && !seq.t[trk].wv_on ? (int)(seq.t[trk].nstep % (uint32_t)own) : play);
        if (eu >= 0)
            for (int i = 0; i < GRID_COLS && first + i < loop_end; i++)
                if ((first + i >= f->ends[row] || !(f->attack[i] >> row & 1u)) &&
                    eu_step_at(&pats.lane[eu], row, loop_start, loop_end, first + i))
                    f->euclid[row] |= (uint16_t)(1u << i);
    }
    f->locks = grid_drum_locks(trk, pt, first, len, f->ends, f->cell_locks);
}

/* The highlighted rows are shared by the empty steps in the bar. If any uses Random,
 * only the register note is common to both Random and chord entry. */
static int grid_entry_notes(int trk, int pt, const tpat_t *tp, int first, const uint8_t **notes)
{
    if (ui.freeplay || ui.chordmode || recording())
        return 0;
    if (ui.nrem == 1)
        return remembered_step_notes(PL_OFF, notes);
    int player = step_player_from_lock(trk, LOCK_NONE);
    const int lane = lfind(trk, pt, TP_PLAYER, first);
    if (lane >= 0)
        for (int s = first; s < first + GRID_COLS; s++) {
            if (!step_empty(pst(tp, s)))
                continue;
            player = step_player_from_lock(trk, pats.lane[lane].val[LV(s)]);
            if (player == PL_RAND)
                break;
        }
    return remembered_step_notes(player, notes);
}

static __attribute__((noinline)) void grid_prepare_melody(grid_frame_t *f, int trk, int first, int low)
{
    const uint8_t *notes = 0;
    const int pt = cur_pat(trk);
    const tpat_t *tp = tpat(trk);
    const int count = grid_entry_notes(trk, pt, tp, first, &notes);
    const int len = tp_len(tp);
    for (int i = 0; i < count; i++) {
        const int pitch = notes[i] - low;
        if (pitch < 0)
            f->selected_below = 1;
        else if (pitch >= GRID_PITCHES)
            f->selected_above = 1;
        else
            f->selected_rows |= 1u << pitch;
    }
    if (ui.freeplay) {
        f->freeplay = 1;
        const uint32_t now = plat_ms();
        for (int k = 0; k < NKEYS; k++) {
            if (!(ui.keys >> k & 1u) || ui.kmode[k] != KM_PLAY)
                continue;
            const int pitch = ui.knote[k] - low;
            if (pitch < 0)
                f->selected_below = 1;
            else if (pitch >= GRID_PITCHES)
                f->selected_above = 1;
            else if (now - ui.key_t[k] < 240)
                f->selected_rows |= 1u << pitch;
            else
                f->dim_rows |= 1u << pitch;
        }
    }
    grid_notes(tp, first, low, f->cells, &f->above, &f->below);
    for (int i = 0; i < GRID_COLS && first + i < len; i++)
        f->locks |= (uint16_t)((unsigned)step_has_lock(pats.lane, trk, pt, first + i) << i);
}

/* Packed 3 × 5 octave digits, read left to right a row at a time. */
static void grid_octave_digit(int octave, int top, int height)
{
    static const uint16_t DIGIT[10] = {0x7b6f, 0x749a, 0x73e7, 0x79e7, 0x49ed,
                                       0x79cf, 0x7bcf, 0x2527, 0x7bef, 0x79ef};
    const int spare = height - 5;
    if (spare < 0)
        return;
    const int x = GRID_KEY_X + GRID_KEY_W - 5, y = top + spare / 2 + (spare > 0);
    grid_glyph(x, y, 3, DIGIT[octave], K_BG);
}

/* A one-pixel bevel: keep the pixels under any cut corners. */
static __attribute__((noinline)) void grid_cut_rect(int x, int y, int w, int h,
                                                  uint16_t ink, int cut_left, int cut_right)
{
    if (w < 2 || !(cut_left || cut_right)) {
        cv_rect(x, y, w, h, ink);
        return;
    }
    const int edge_x = x + cut_left, edge_w = w - cut_left - cut_right;
    cv_rect(x, y + 1, w, h - 2, ink);
    cv_rect(edge_x, y, edge_w, 1, ink);
    cv_rect(edge_x, y + h - 1, edge_w, 1, ink);
}

static __attribute__((noinline)) void grid_paint(const grid_frame_t *f, int trk, int drum, int first,
                                                int low, int len, int play, int loop, int crop_x)
{
    const int rows = drum ? NDRUM : GRID_PITCHES;
    const int white = LARGE ? 5 : 6, dark = LARGE ? 4 : 5;
    const int key_low = key_note(0), key_high = key_note(NKEYS - 1);
    const int cw = drum ? GRID_DRUM_CW : GRID_NOTE_CW;
    const uint16_t live_tail = col_mix(K_NOW_M, K_NOW, 8);
    const int left = 240 - GRID_COLS * cw - (GRID_COLS / GRID_GROUP - 1) - crop_x;
    const int end_y = GRID_Y + (drum ? NDRUM * GRID_DRUM_ROW_H : 2 * (7 * white + 5 * dark) + (BLACK_KEY(low) ? dark : white));
    if (!crop_x) {
        if (!main_r0) {
            if (drum)
                ui_t(1, 0, f->name, FSPEC(FT_LXS, AL_L, CK_TEXT));
            else
                seq_caption(f->name, f->summary, 1);
            seq_bars(len, play >= 0 ? play / GRID_COLS : -1, loop, trk);
        }
        for (int i = 0; i < GRID_COLS; i++) {
            const int x = grid_column_x(left, cw, i);
            if (!drum && (f->above >> i & 1u))
                grid_chevron(x + 1, GRID_Y - 4, 1, K_TEXT);
            if (!drum && (f->below >> i & 1u))
                grid_chevron(x + 1, end_y + 1, 0, K_TEXT);
            const int locked = f->locks >> i & 1u, modified = f->step_modifiers >> i & 1u;
            if (modified)
                ui_r(x + (locked ? 1 : 4), GRID_Y - 4, 4, HRC(4, 2, CK_TEXT));
            if (locked)
                ui_r(x + (drum ? modified ? 6 : 4 : 7), GRID_Y - 4, 4, HRC(4, 2, CK_REC));
        }
    }
    int y = GRID_Y;
    for (int row = 0; row < rows; row++) {
        const int pitch = drum ? row : rows - 1 - row, note = low + pitch;
        const int black = !drum && BLACK_KEY(note);
        const int rh = drum ? GRID_DRUM_ROW_H : black ? dark : white;
        const int cell_h = rh - 1;
        const int selected = f->selected_rows >> pitch & 1u, dim = !drum && (f->dim_rows >> pitch & 1u);
        const uint32_t row_ink = selected ? (f->freeplay ? CK_NOW_T : CK_TINT) :
            dim ? CK_TINT : drum || black ? CK_PANEL : CK_PANEL2;
        if (drum && !crop_x) {
            if (selected)
                cv_rect(0, y, left - 2, cell_h, K_TINT);
            /* On 12-pixel drum rows, the native font's baseline is at y + 9. */
            const int ly = y - 3;
#ifndef GFX_AUDIT
            if (ly + LFONT_XS.h > main_r0 && ly < main_r0 + CV_ROWS)
#endif
                cv_text(4, ly, &LFONT_XS, nm_at(DL_SOUND_NAME, pitch), selected ? K_SEL : K_TEXT);
        } else if (!drum) {
            const uint16_t ink = selected ? K_NOW : dim ? K_NOW_M : black ? K_PANEL :
                note >= key_low && note <= key_high ? K_DIM : K_FAINT;
            if (black) {
                cv_rect(GRID_KEY_X, y - 1, GRID_BLACK_W - 1, rh + 1, ink);
                cv_rect(GRID_KEY_X + GRID_BLACK_W - 1, y - 1, 1, rh + 1, K_BG);
                if ((!row || row + 1 == rows) && !selected && !dim) {
                    const int edge = row ? y + rh - 1 : y - 1;
                    cv_rect(GRID_KEY_X, edge, GRID_BLACK_W - 1, 1, col_mix(K_PANEL, K_PANEL2, 8));
                }
            } else {
                const int above = row && BLACK_KEY(note + 1) ? (dark + 1) / 2 : 0;
                const int below = row + 1 < rows && BLACK_KEY(note - 1) ? dark / 2 : 0;
                cv_rect(GRID_KEY_X, y, GRID_BLACK_W, cell_h, ink);
                cv_rect(GRID_KEY_X + GRID_BLACK_W, y - above, GRID_KEY_W - GRID_BLACK_W, cell_h + above + below, ink);
                if (note >= 12 && note % 12 == 0)
                    grid_octave_digit(note / 12 - 1, y - above, cell_h + above + below);
            }
        }
        const int columns = clampi((drum ? f->ends[pitch] : len) - first, 0, GRID_COLS);
        for (int i = 0; i < columns; i++) {
            const int x = grid_column_x(left, cw, i);
            const int now = (drum ? f->pos[pitch] : play) == first + i;
            const int hit = drum && (f->attack[i] >> pitch & 1u);
            const uint32_t ink = hit ? now ? CK_NOW : CK_TEXT : drum && now ? CK_NOW_T : row_ink;
            grid_cut_rect(x, y, cw - 1, cell_h, ui_col(ink), 1, 1);
            if (drum) {
                const int locked = f->cell_locks[pitch] >> i & 1u;
                const char symbol = f->symbol[pitch][i];
                if (symbol) {
                    const char text[2] = {symbol, 0};
                    text_c(x + (locked ? 4 : cw / 2), y + (locked ? 2 : 0), &COMPACT_FONT, text, K_BG);
                }
                if (locked)
                    cv_rect(x + cw - 5, y + 1, 3, 3, K_REC);
            } else {
                const int tail = f->cells[pitch][i].tail, onset = f->cells[pitch][i].onset;
                const int joined = i + 1 < GRID_COLS && f->cells[pitch][i + 1].tail;
                const int gap = 1 + ((i + 1) % GRID_GROUP == 0);
                if (tail) {
                    const int w = joined ? GRID_NOTE_CW - 1 + gap :
                        tail < GRID_NOTE_CW ? tail : GRID_NOTE_CW - 1;
                    grid_cut_rect(x, y, w, cell_h, now ? live_tail : K_NOW_M, 0, !joined);
                    if (now && joined)
                        cv_rect(x + GRID_NOTE_CW - 1, y, gap, cell_h, K_NOW_M);
                } else if (joined) {
                    cv_rect(x + GRID_NOTE_CW - 1, y, gap, cell_h, K_NOW_M);
                }
                if (onset)
                    grid_cut_rect(x, y, onset, cell_h, now ? K_NOW : K_TEXT, 1, !joined || onset < GRID_NOTE_CW - 1);
            }
        }
        if (drum)
            for (uint32_t hits = f->euclid[pitch]; hits; hits &= hits - 1u) {
                const int i = __builtin_ctz(hits);
                const int x = grid_column_x(left, cw, i);
                const uint32_t bg = i >= columns ? CK_BG : f->pos[pitch] == first + i ? CK_NOW_T : row_ink;
                ui_fr(x + 3, y + 4, 5, HFR(5, 1, CK_TEXT, bg));
            }
        y += rh;
    }
    for (int i = 0; i < GRID_COLS; i++) {
        const int recording = f->rec_col == i + 1, held = ui.held >> i & 1u;
        const int playhead = !drum && play == first + i;
        if (recording || held || playhead) {
            const int x = grid_column_x(left, cw, i), height = end_y - GRID_Y - 1;
            const uint16_t ink = recording ? K_REC : playhead ? K_NOW : K_SEL;
            cv_rect(x, GRID_Y, 1, height, ink);
            cv_rect(x + cw - 2, GRID_Y, 1, height, ink);
            cv_rect(x + 1, GRID_Y, cw - 3, 1, ink);
            cv_rect(x + 1, GRID_Y + height - 1, cw - 3, 1, ink);
        }
    }
    if (!drum && f->selected_above)
        grid_chevron(4, GRID_Y - 4, 1, K_NOW_T);
    if (!drum && f->selected_below)
        grid_chevron(4, end_y + 1, 0, K_NOW_T);
}

static void draw_grid(int trk)
{
    const int drum = is_drum(trk), first = step_shown(0), low = drum ? 0 : grid_low_note(trk);
    const int len = tp_len(tpat(trk)), play = playing() ? eng_step[trk] : -1, loop = bar_loop(trk);
    static grid_frame_t f;
#ifndef GFX_AUDIT
    static uint32_t last_hash;
#endif
    static uint8_t keep_labels;
    uint32_t h = 0;
    if (!main_r0) {
#ifndef GFX_AUDIT
        const uint32_t selected = f.selected_rows;
#endif
        memset(&f, 0, sizeof f);
        steps_head(trk, f.name, f.summary);
        if (drum)
            grid_prepare_drum(&f, trk, first, play);
        else
            grid_prepare_melody(&f, trk, first, low);
        const int rec = ui.rec_armed ? ui.cursor : seq.rec_wait && (ui.frame / 8 & 1u) ? 0 : -1;
        if (rec >= first && rec < first + GRID_COLS)
            f.rec_col = (uint8_t)(rec - first + 1);

        h = hash_tag(0x47524944u);   /* "GRID", the main-band cache tag. */
        h = hash_u(h, (uint32_t)trk | (uint32_t)drum << 4 | (uint32_t)low << 5 | (uint32_t)first << 12);
        h = hash_u(h, (uint32_t)(play + 1) | (uint32_t)(loop + 1) << 9 | (uint32_t)len << 14);
        h = hash_u(h, ui.held | (uint32_t)(uint8_t)ui.oct << 16);
        h = hash_bytes(h, (const uint8_t *)&f, (int)sizeof f);
        keep_labels = 0;
#ifndef GFX_AUDIT
        keep_labels = drum && grid_labels_valid && ui.sig[1] &&
                      ui.sig[1] == last_hash && f.selected_rows == selected;
#endif
    }
    if (main_r0 && keep_labels) {
        /* The first strip refreshes the top. The LCD keeps the names below it. */
        const int rows = clampi(MAIN_H - main_r0, 0, CV_ROWS);
        cv_begin(240 - GRID_DRUM_LEFT, (uint32_t)rows, K_BG);
        cv_oy = -main_r0;
        grid_paint(&f, trk, drum, first, low, len, play, loop, GRID_DRUM_LEFT);
    } else if (begin_main(h)) {
        grid_paint(&f, trk, drum, first, low, len, play, loop, 0);
        if (!main_r0) {
#ifndef GFX_AUDIT
            last_hash = h;
#endif
            grid_labels_valid = (uint8_t)drum;
        }
    }
}

static void draw_main(int trk)
{
    switch (ui.page) {
    case P_ARRANGE: draw_arrange(trk); break;
    case P_SONG: draw_song(); break;
    case P_EUC: draw_euclid(trk); break;
    case P_STEPS: case P_BAR: case P_GRID:
        if (ui.chordmode && is_seqt(trk) && !is_drum(trk))
            if (ui.chord_pool)
                draw_step_pool(trk);
            else
                draw_step_chord(trk);
        else if (ui.page == P_GRID && proj.trk_sel < NTRK && !pat_none(trk))
            draw_grid(trk);
        else
            draw_steps();
        break;
    case P_CHARACTER: case P_INSERT: case P_FX1: case P_FX2: draw_slot(ui.page); break;
    case P_SENDS: draw_sends(); break;
    case P_ENGINE: case P_PLAY: case P_PLAY2: case P_SUB: case P_OSC2: case P_KMOD: case P_ENV: case P_ENV2: case P_KITF:
    case P_MENV1: case P_MENV2:
    case P_FILTER: case P_LFO: case P_LFO2: case P_PLAYERS: case P_PLAYERS2: case P_PLAYERS3:
        if (trk == AUX_BRAIN)
            draw_brain();
        else if (trk == AUX_WEAVE)
            draw_weave_play();
        else if (is_aux(trk))
            draw_slot(trk == AUX_FX1 ? P_FX1 : P_FX2);
        else if (ui.page == P_ENGINE || ui.page == P_OSC2 || (is_drum(trk) && (ui.page == P_PLAY || ui.page == P_SUB)))
            draw_engine(trk);
        else if (ui.page == P_KMOD && is_rayon(trk))
            draw_rayon_ops(trk);
        else if (ui.page == P_KMOD && is_tulle(trk))
            draw_tulle_grain(trk);
        else if (ui.page == P_KMOD && is_tartan(trk))
            draw_engine(trk);                       /* (its morphs: the chord's levels and places, the Engine page's) */
        else if (ui.page == P_KMOD)
            draw_knit_mod(trk);
        else if (ui.page == P_PLAY)
            draw_play(trk);
        else if (ui.page == P_PLAY2 && is_drum(trk))
            draw_sends();
        else if (ui.page == P_PLAY2 && is_midi(trk))
            draw_play2(trk);
        else if (ui.page == P_PLAY2)
            draw_volume(trk);
        else if (ui.page == P_SUB)
            draw_sub(trk);
        else if (ui.page == P_ENV && is_drum(trk))
            draw_key_env();
        else if (ui.page == P_ENV2 && is_drum(trk))
            draw_key_fenv(trk);
        else if (ui.page == P_ENV || ui.page == P_ENV2 || ui.page == P_MENV1 || ui.page == P_MENV2)
            draw_env(ui.page == P_ENV ? 0 : ui.page == P_ENV2 ? 1 : 2 + ui.page - P_MENV1);
        else if (ui.page == P_FILTER || ui.page == P_KITF)
            draw_filter(trk);
        else if (ui.page == P_LFO || ui.page == P_LFO2)
            draw_lfo(trk);
        else
            draw_players(trk);
        break;
    case P_MIX: draw_mix(trk); break;
    case P_THROWS: draw_punch(); break;
    case P_WEAVE: draw_weave(trk); break;
    case P_NOFX: draw_nofx(); break;
    case P_MOD: draw_mod(); break;
    case P_MASTER: case P_MASTER3: draw_master(); break;
    case P_MFILT: draw_mfilt(); break;
    case P_MASTER2: draw_slot(P_MASTER2); break;
    case P_GLFO: draw_glfo(); break;
#if FM1B_SD
    case P_VOICES: draw_voices(); break;
#endif
    default: draw_status(); break;
    }
}

/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8's input: the panel's buttons, keys and encoders, what they do on each page, and the screen reader.
 * Part of the unity build, after pages.c; the host simulator includes it too. The gestures are the OP-XY
 * notebook's, with HOME as shift and a held step as "what is on it":
 *
 *   HOME   Arrange (again: Song); held: HOME + key = punch-in fx, + step + white key = a component (black
 *          key = its value), + REC undo, + PLAY redo, + SELECT tempo, + K1 fine tempo, + PRESETS scene,
 *          + white key on Arrange = the scene at the end of track 1's pattern, + black key on Mix = mute
 *   SEQ    Steps (page 2 Bar)      EDIT Engine (Play; a drum key's pages)   ENV Envelope (filter envelope)
 *   FX     Filter (Sends)          LFO  LFO (LFO 2)        ARP  Players (its page 2, hold)
 *   GLO    Mix, Master, Setup, Status
 *   PLAY   start (from the top: every track's step 1) / stop; REC + PLAY = live recording (stopped: waits for the
 *          first key; playing: keeps REC on)
 *   REC    held while playing: records while held; stopped: a tap arms step record
 *   SAVE   save (held + white key: a slot, or a user preset on the sound pages)
 *   SELECT the button's pages     ALGORITHM the track      PRESETS the page's item     K1-K4 the page's four */

static void speak(void);
static void step_rec_start(void);
static void sp_msg(const char *a, const char *b, uint32_t flags);
static uint8_t sp_said;
static uint32_t sp_in_t;

static void say_as(const char *a, const char *b, uint32_t flags)
{
    char ta[TXT_MAX], tb[TXT_MAX];
    uint32_t i;
    a = txt(a, ta), b = txt(b, tb);
    sp_msg(a, b, flags);
    for (i = 0; i < sizeof ui.msg[0] - 1u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < sizeof ui.msg[1] - 1u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    upcase(ui.msg[0]);
    upcase(ui.msg[1]);
    ui.msg_until = plat_ms() + 1300u;
    ui.msg_no = 0;
    {
        static const uint16_t DONE[] = {S_SAVED, S_CLEARED, S_COPIED, S_PASTED, S_ROTATED, S_DUPLICATED, S_RECORDED, S_LOCKS_CLEARED, S_STEP_CLEARED, S_STEPS_CLEARED, S_NEW_PROJECT, S_LOADED, S_SCRAMBLED, S_RESET, S_INSERTED, S_DELETED, S_PRESET_SAVED, S_ALL_NOTES_OFF, S_REMOVED, S_WOVEN};
        const char *m = ui.msg[0];
        ui.msg_kind = AL_INFO;
        if (m[0] == 'U' && m[1] == 'N' && m[2] == 'D' && m[3] == 'O')
            ui.msg_kind = AL_UNDO;
        else if (m[0] == 'R' && m[1] == 'E' && m[2] == 'D' && m[3] == 'O')
            ui.msg_kind = AL_REDO;
        else
            for (uint32_t k = 0; k < sizeof DONE / sizeof DONE[0]; k++)
                if (bpe_has_prefix(m, DONE[k])) {
                    ui.msg_kind = AL_DONE;
                    break;
                }
        ui.undo_tip = 0;
        if (ui.msg_kind != AL_UNDO && ui.msg_kind != AL_REDO) {   /* an edit undo takes back: the footer says how,
                                                      * a while */
            static const uint16_t UNDOABLE[] = {S_CLEARED, S_PASTED, S_ROTATED, S_DUPLICATED, S_DOUBLED, S_REMOVED, S_SCRAMBLED, S_RESET, S_DELETED, S_INSERTED, S_SHIFTED, S_WOVEN};
            for (uint32_t k = 0; k < sizeof UNDOABLE / sizeof UNDOABLE[0]; k++)
                if (bpe_has_prefix(m, UNDOABLE[k])) {
                    ui.undo_tip = plat_ms() + 3500u;
                    break;
                }
        }
    }
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (!LARGE && 8 + text_w(&FONT_B, ui.msg[0]) + 8 + text_w(&FONT_B, ui.msg[1]) > 232) {   /* (large type: the
                                                     * header's own check, pages.c hdr_cut) */
        printf("  FAIL message too wide for the header: %s %s\n", ui.msg[0], ui.msg[1]);
        msg_too_wide++;
    }
#endif
}
static void say(const char *a, const char *b) { say_as(a, b, ANN_NOW); }
static void say_no(const char *a, const char *b)
{
    say_as(a, b, ANN_NOW | ANN_KEEP);
    ui.msg_no = 1;
    ui.msg_until = plat_ms() + 2000u;
}
/* the pool's strings said, by their places (_b), with a text (_s) */
static __attribute__((noinline)) void say_bb_(uint32_t ab) { say(TXT(ab & 0xFFFFu), TXT(ab >> 16)); }
static __attribute__((noinline)) void say_no_bb_(uint32_t ab) { say_no(TXT(ab & 0xFFFFu), TXT(ab >> 16)); }
#define say_bb(a, b) say_bb_((uint32_t)(uint16_t)(a) | ((uint32_t)(uint16_t)(b) << 16))
#define say_no_bb(a, b) say_no_bb_((uint32_t)(uint16_t)(a) | ((uint32_t)(uint16_t)(b) << 16))
#define say_b(a) say(TXT(a), 0)
#define say_no_b(a) say_no(TXT(a), 0)
#define say_bs(a, b) say(TXT(a), b)
#define say_no_bs(a, b) say_no(TXT(a), b)
#define say_sb(a, b) say(a, TXT(b))
#define say_no_sb(a, b) say_no(a, TXT(b))
static void say_not_saved(void)                 /* "flash error 7": the number says why (project.c store_err) */
{
    char t[24];
    bpe_cat_num(t, S_FLASH_ERROR, (uint32_t)project_store_err());
    say_no_bs(S_NOT_SAVED_2, t);
}
void ui_say(const char *a, const char *b) { say(a, b); }
const char *ui_page_name(void) { return page_name_of(ui.page, sel_trk()); }   /* (the header's: a kit's Key, Sends ...) */

#define SONG_REP_DEF 4                           /* a song's first slot: four bars */
static void mark_dirty(void)
{
    ui.dirty = 1;
    ui.act_t = plat_ms();
}
#if FM1B_USB_HOST
static int save_project(int slot);
/* USB PORT, CARD changed: saved at once, stopped (the port changes now, and the FM-1 is often turned off or its cable
 * swapped next: the autosave's 3 s after the list closes lost it, 2026-12-12). AUTOSAVE off: with the user's own SAVE */
static void port_saved(void)
{
    mark_dirty();
    if (seq.playing || (proj.rsv[2] & AUTOSAVE_OFF) || proj_slot >= NPROJ)
        return;
    save_project(proj_slot);
}
#endif
int ui_dirty(void) { return ui.dirty; }
int ui_asking(void) { return ui.ask; }

static uint8_t accel_off;
#ifdef PLAT_HOST
#define ACCEL_OFF (accel_off || plat_host_exact)  /* the simulator's "spin": exactly the steps given */
#else
#define ACCEL_OFF accel_off
#endif
static int32_t accel(int role, int32_t s)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a || ACCEL_OFF)
        return s;
    if (a > 1)
        dt /= a;
    m = dt < 15u ? 6u : dt < 30u ? 4u : dt < 60u ? 2u : 1u;
    return s * (int32_t)m;
}
static void touch(int k)
{
    ui.touched = (int8_t)k;
    ui.touch_until = plat_ms() + 900u;
}
static int ordinal(const uint8_t *t, int n, int k)
{
    for (int i = 0; i < n; i++)
        if (t[i] == k)
            return i;
    return -1;
}
static int key_note(int k) { return KEY_BASE + k + ui.oct * 12; }
/* a drum track's keys: the 11 keys on the black keys, spread over the white keys too (a key is note 1..11,
 * as the steps hold it) */
static int key_sound(int k)
{
    int b = ordinal(BLACK_K, 11, k);
    if (b >= 0)
        return b + 1;
    return ordinal(WHITE_K, 16, k) % DL_NSOUND + 1;
}

/* ---------------------------------------------------- the engine glue --- */
static void apply_brain(void)
{
    const uint8_t *p = proj.trk[AUX_BRAIN].par;
    uint16_t route = 0;
    seq.brain_src = p[TP_E1] % 9u;
    seq.brain_key = p[TP_E2] % 12u;
    seq.brain_scale = p[TP_E3] % NBS;
    seq.brain_link = p[TP_E4] % 9u;
    for (int t = 0; t < NTRK; t++)
        if (proj.trk[t].par[TP_BRAIN] % NBM && t + 1 != seq.brain_src)
            route |= (uint16_t)(1u << t);
    seq.brain_route = route;
    pats.scene[cur_scene()].brain_key = seq.brain_key;
    pats.scene[cur_scene()].brain_scale = seq.brain_scale;
}
static void apply_aux(int trk)                   /* (an FX track's values reach its send by engine_set) */
{
    if (trk == AUX_BRAIN)
        apply_brain();
}
static void undo_keep(void);
static void undo_sound(int trk);
static void undo_sounds(int first, int n);
static void undo_master(void);
static void undo_arr(void);
static void bar_loop_follow(void);               /* LOOP BAR goes with the bar on screen */
static void cc_in_drain(void);                    /* midicc.c: MIDI in's CCs, Program Changes, scene notes */
static void cc_out_param(int trk, int p);         /* midicc.c: a parameter changed (sent when by hand, CC OUT on) */
static void cc_out_master(int m);
static void cc_out_scene(int n);                  /* midicc.c: the scene playing changed */
static void cc_out_mutes(void);                   /* midicc.c: a track's mute changed: its CC 9 */
static void kits_check(void)                      /* three kits sound at once (engine.c NDL): one gone silent, however
                                                  * (the engine list, a preset, a kit, a load), is said */
{
    static uint8_t seen;
    uint8_t m = eng_kit_silent, n = (uint8_t)(m & ~seen);
    seen = m;
    for (int t = 0; t < NTRK; t++)
        if (n >> t & 1u) {
            char a[16];
            bpe_cat(s_cat(a, nm_at(TRACK_NAME, t)), S_SILENT);
            say_no_sb(a, S_ONLY_3_KITS_PLAY);
            break;
        }
}
static uint8_t cc_hand;                           /* (midicc.c's: knob() and list_change() running) */
static void sound_reset(uint8_t *par, int engine)   /* the engine's defaults; MIDI OUT stays (routing, not sound) */
{
    int out = par[TP_CHAN], kn = par[TP_ENGINE] == EG_DRUMLINE && engine == EG_DRUMLINE ? par[TP_KNOTE] : 0;
    sound_default(par, engine);
    par[TP_CHAN] = (uint8_t)out;
    par[TP_KNOTE] = (uint8_t)kn;                  /* (a kit's FIRST NOTE: routing too, kept on a kit) */
}
static void mod_learned(int tg, int p);
static void mod_step_tap(int w);
static void mod_clear_held(void);
static __attribute__((noinline)) void tp_keep_names(int trk, const uint8_t *qs, int n, int p, int v, int all_eng)
{
    uint8_t *par = proj.trk[trk].par;
    const char *was[8];
    for (int i = 0; i < n; i++)
        was[i] = TXT(tp_info_par(qs ? qs[i] : TP_P1 + i, par)->name);
    par[p] = (uint8_t)v;
    if (all_eng)
        engine_set(trk, p, v);
    for (int i = 0; i < n; i++) {
        const int q = qs ? qs[i] : TP_P1 + i;
        const tp_info_t *in = tp_info_par(q, par);
        const int rst = !s_eq(was[i], TXT(in->name)) || par[q] < in->lo || par[q] > in->hi;
        if (rst)
            par[q] = in->def;
        if (all_eng || rst)
            engine_set(trk, q, par[q]);
    }
}
/* the track named for the sample or instrument picked for its engine's sample knob (#132), a file without its folders and
 * its extension */
static __attribute__((noinline)) void name_from(int trk, int p, const char *nm)
{
    char *const o = proj.trk[trk].name;
    const char *b = nm, *dot = 0;
    int n = 0;
    if (is_aux(trk) || is_drum(trk) || p != TP_E1)
        return;
    for (; *nm; nm++)
        if (*nm == '/')
            b = nm + 1, dot = 0;
        else if (*nm == '.')
            dot = nm;
    for (; n < NAME_LEN - 1 && b[n] && b + n != dot; n++)
        o[n] = b[n];
    for (; n < NAME_LEN; n++)
        o[n] = 0;
    mark_dirty();
}
static void set_tp(int trk, int p, int v)
{
    uint8_t *par = proj.trk[trk].par;
    int was_rand;
    if (p < 0 || p >= NTP)
        return;
    if (ui.mod_learn && cc_hand)                 /* the MOD track's LEARN: this knob */
        mod_learned(trk, p);
    if (!is_aux(trk)) {
        const tp_info_t *in = tp_info_par(p, par);
        v = clampi(v, in->lo, in->hi);
    } else
        v = clampi(v, 0, 127);
    if (par[p] == v)
        return;
    undo_sound(trk);
    was_rand = !is_aux(trk) && !is_drum(trk) && par[TP_PLAYER] % NPL == PL_RAND;
    if (p == TP_LTYPE && !is_aux(trk)) {         /* another LFO type: keep knobs with the same name, default the rest */
        static const uint8_t LQ[5] = {TP_LSPEED, TP_LAMT, TP_LDEST, TP_LX, TP_LX2};
        const int sh = tp_lfo_base(par, TP_LX2, v);   /* (a shape stays the same shape) */
        tp_keep_names(trk, LQ, 5, p, v, 1);
        par[TP_LX2] = (uint8_t)sh;
        engine_set(trk, TP_LX2, sh);
        mark_dirty();
        return;
    }
    if (p == TP_PLAYER && !is_aux(trk) && !is_drum(trk))   /* another player: keep matching-name knobs */
    {
        tp_keep_names(trk, 0, 8, p, v, 0);
        par[TP_RUP] = 0;                         /* (random's oct up, the arp's hits) */
        engine_set(trk, TP_RUP, 0);
    }
    if (p == TP_RUP && !is_aux(trk) && par[TP_PLAYER] == PL_ARP)
        arp_steps_set(trk, arp_steps(trk));      /* (hits of this firmware's: said so) */
    par[p] = (uint8_t)v;
    if (is_drum(trk) && tp_is_dkey(p) && (p - TP_DRUM0) % DP_N == DP_MODEL) {   /* another model on a key: its
                                                                                * own knobs from its defaults */
        int key = (p - TP_DRUM0) / DP_N;
        engine_set(trk, p, v);
        for (int k = 0; k < 4; k++) {
            par[TP_DRUM(key, DP_K1 + k)] = DM_DEFAULT[v % NDM][k];
            engine_set(trk, TP_DRUM(key, DP_K1 + k), par[TP_DRUM(key, DP_K1 + k)]);
            par[TP_DRUMX(key, k)] = DM_DEFAULT2[v % NDM][k];   /* (knobs 5..8: a model's with eight; else 0) */
            engine_set(trk, TP_DRUMX(key, k), par[TP_DRUMX(key, k)]);
        }
        if (v % NDM >= DM_909CH && v % NDM <= DM_909CRASH && !CYMBALS_OK())
            say_no_bs(S_NO_SAMPLES, GET_SOUNDS);   /* (the 909 cymbals: the installer writes them beside it) */
        mark_dirty();
        return;
    }
    if (p == TP_ENGINE && !is_aux(trk)) {
        sound_reset(par, v);
        memset(proj.trk[trk].name, 0, NAME_LEN);
        engine_set_all(trk);
        {                                        /* a kit has a page more under ENV: off it, back to the first */
            int g = page_group(ui.page);
            if (grp_index(ui.page) < 0)
                ui.page = (uint8_t)grp_page(g, 0);
        }
    } else
        engine_set(trk, p, v);
    if (p == TP_E1 && !is_aux(trk)) {
        const int kd = tp_info_par(p, par)->kind;
        if (kd == PK_SAMPLE && smp_get(v))       /* (a file still coming in: named where it was picked) */
            name_from(trk, p, smp_name(v));
#if LOOM_CARD
        else if (kd == PK_INST && v)
            name_from(trk, p, ms_inst_name(v));
#endif
    }
    if (p == TP_PLAYER && !is_aux(trk) && !is_drum(trk) && v == PL_RAND) {
        for (int q = TP_P1; q <= TP_AP4; q++) {   /* a new random track makes a phrase at once */
            par[q] = (uint8_t)tp_player_default(q, PL_RAND);
            engine_set(trk, q, par[q]);
        }
    }
    if (p == TP_LDEST && !is_aux(trk) && par[TP_LX] > tp_info_par(TP_LX, par)->hi) {   /* another module: a control
                                                  * past its last (the synth's extras, #52) from its first */
        par[TP_LX] = 0;
        engine_set(trk, TP_LX, 0);
    }
    if (p == TP_O2WAVE && !is_aux(trk) && o2w_shaped(v)) {          /* knit's osc 2: its shape where the wave sits */
        par[TP_O2SHAPE] = (uint8_t)o2_shape_default(v);
        engine_set(trk, TP_O2SHAPE, par[TP_O2SHAPE]);
    }
    if (was_rand && (is_drum(trk) || par[TP_PLAYER] % NPL != PL_RAND)) {
        unsigned keep = 0;
        if (!is_drum(trk))
            for (int k = 0; k < NLANE; k++) {
                const lane_t *l = &pats.lane[k];
                if (!l->used || l->trk != trk || l->param != TP_PLAYER || l->pat >= NPATT)
                    continue;
                for (int i = 0; i < PAGE_STEPS; i++)
                    if (l->val[i] == PL_RAND) {
                        keep |= 1u << l->pat;
                        break;
                    }
            }
        lane_pool_free(pats.lane, trk, keep);
    }
    if (is_aux(trk))
        apply_aux(trk);
    if (p == TP_BRAIN)
        apply_brain();
    cc_out_param(trk, p);
    mark_dirty();
}
static void set_tempo_x10(int x10)
{
    x10 = clampi(x10, 400, 2200);
    proj.tempo_x10 = (uint16_t)x10;
    engine_tempo(x10);
    mark_dirty();
}
static void set_groove_type(int g)
{
    proj.groove = (uint8_t)clampi(g, 0, NGROOVE - 1);
    engine_groove(proj.groove);
    mark_dirty();
}
/* Arrange: the key of a kit track's black key held (its white keys 1-11 then mute its sounds), -1 none */
static int kit_mute_hold(void)
{
    for (int i = 0; i < NKEYS; i++)
        if (ui.kmode[i] == KM_MUTE && (ui.keys >> i & 1u) && is_drum(ui.knote[i] & 0x7F))
            return i;
    return -1;
}
static void kit_sound_mute(int trk, int snd)     /* kit track trk's sound muted or back in the scene playing */
{
    int k = kit_slot(trk);
    uint16_t m;
    if (k < 0) {
        say_no_bb(S_NO_SOUND_MUTES, S_ONLY_ON_THE_FIRST_FOUR_KITS);
        return;
    }
    m = (uint16_t)(seq.kmute[k] ^ (1u << snd));
    seq.kmute[k] = m;
    pats.scene[cur_scene()].kmute[k] = m;
    mark_dirty();
    say_bs(m >> snd & 1u ? S_MUTED : S_UNMUTED, nm_at(DL_SOUND_NAME, snd));
}
static void set_mute(int trk, int on)            /* a track's note mute, in the scene playing (Arrange, CC 9) */
{
    uint16_t m;
    m = seq.mute;
    if (on)
        m |= (uint16_t)(1u << trk);
    else
        m &= (uint16_t)~(1u << trk);
    seq.mute = m;
    pats.scene[cur_scene()].mute = m;
    mark_dirty();
}
/* the Mix page's audio mutes (proj.mixm, mixk: the project's, never the scenes'): a track's channel on, muted (its dry
 * and its sends off: FX 1 and 2 ring out what they have) or wet only (its dry off, its sends on); a kit's keys one by
 * one. The notes play on (the scenes' mutes, Arrange's, stop them). Into the engine every frame (mix_send), a solo's
 * others muted there */
static int mix_keys(int t) { return proj.mixk[t][0] | proj.mixk[t][1] << 8; }
static void mix_send(void)
{
    for (int t = 0; t < NTRK; t++) {
        int st = proj.mixm[t] % 3u;
        if (ui.solo)                             /* (a solo: the others muted; one soloed is heard, wet only kept) */
            st = !(ui.solo >> t & 1u) ? MIX_MUTE : st == MIX_MUTE ? MIX_ON : st;
        engine_amix(t, st, mix_keys(t));
    }
}
static void mix_say(int t)
{
    say_bs(proj.mixm[t] == MIX_MUTE ? S_MUTED : proj.mixm[t] == MIX_WET ? S_WET_ONLY : S_UNMUTED, nm_at(TRACK_NAME, t));
}
static void solo_end(void);
static void mix_put(int t, int st)
{
    if (ui.solo_lat) {                           /* a mute changed: a double tap's solo ends first */
        ui.solo_lat = 0;
        solo_end();
    }
    proj.mixm[t] = (uint8_t)st;
    mark_dirty();
}
static int glo_mutes(void) { return (ui.btn >> B_GLO & 1u) && ui.page != P_MIX; }   /* GLO held off Mix: its mutes */
static void mix_sound(int t, int snd)            /* a kit's key muted at the mixer, or back */
{
    const int m = mix_keys(t) ^ 1 << snd;
    proj.mixk[t][0] = (uint8_t)m;
    proj.mixk[t][1] = (uint8_t)(m >> 8);
    mark_dirty();
    say_bs(m >> snd & 1 ? S_MUTED : S_UNMUTED, nm_at(DL_SOUND_NAME, snd));
}
/* Mix: the key of a kit's black key held (its white keys 1-11 then its keys' audio), -1 none */
static int mix_kit_hold(void)
{
    for (int i = 0; i < NKEYS; i++)
        if (ui.kmode[i] == KM_SOLO && (ui.keys >> i & 1u) && (ui.knote[i] & 0x7F) < NTRK && is_drum(ui.knote[i] & 0x7F))
            return i;
    return -1;
}
/* a preset is the sound (its sends too); the track's level and pan stay its own */
static void load_preset(int trk, int k)
{
    uint8_t *par = proj.trk[trk].par;
    undo_sound(trk);
    preset_sound(par, k);                        /* (knit's Osc 2 page too) */
    {                                            /* (the name's string ends at its 0: nothing read past it) */
        char b[TXT_MAX];
        const char *n = txt(preset_nm(k), b);
        int i = 0;
        for (; i < NAME_LEN && n[i]; i++)
            proj.trk[trk].name[i] = n[i];
        for (; i < NAME_LEN; i++)
            proj.trk[trk].name[i] = 0;
    }
    engine_sound_new(trk);                       /* (its next notes afresh: no last sound ringing under them) */
    engine_set_all(trk);
    mark_dirty();
}
static int presets_all(void) { return NPRESETS + NUSER_PRESETS; }
static const char *preset_name(int i, char *t)
{
    if (i < NPRESETS)
        return preset_nm(i);
    {
        int u = i - NPRESETS;
        char *e = s_num(t, "U", (uint32_t)u + 1u);
        if (user_name[u][0]) {
            e = s_cat(e, " ");
            for (int k = 0; k < NAME_LEN && user_name[u][k]; k++)
                *e++ = user_name[u][k];
            *e = 0;
        }
        return t;
    }
}
static int preset_engine(int i)                  /* a preset's engine (a user slot never saved: -1) */
{
    if (i < NPRESETS)
        return preset_eng(i);
    i -= NPRESETS;
    return user_name[i][0] ? user_engine[i] : -1;
}
static int name_is(const char *a, const char *b) /* two preset names (NAME_LEN, maybe unterminated) */
{
    char t[TXT_MAX];
    a = txt(a, t);
    for (int i = 0; i < NAME_LEN; i++) {
        if (a[i] != b[i])
            return 0;
        if (!a[i])
            return 1;
    }
    return 1;
}
static int preset_apply(int trk, int i);
/* PRESETS: the next sound of the track's own engine (its factory presets, then the user presets saved from it);
 * the message says what it is for and where: "PAD 3/16 MUSLIN PAD" (a user preset: "PRESET 17/18") */
static void preset_step(int trk, int d)
{
    int eng = proj.trk[trk].par[TP_ENGINE], n = 0, at = -1, i, to, all, last = ui.preset_i;
    char a[16], b[24];
    /* where it is: the preset picked last while the track still has its name (a user preset keeps the name of the
     * factory sound it came from: by name alone it is that sound, and its neighbours came next), else the first of
     * that name */
    if (last >= presets_all() || preset_engine(last) != eng ||
        !name_is(last < NPRESETS ? preset_nm(last) : user_name[last - NPRESETS], proj.trk[trk].name))
        last = -1;
    for (i = 0; i < presets_all(); i++)
        if (preset_engine(i) == eng) {
            if (last >= 0 ? i == last : at < 0 && i < NPRESETS && name_is(preset_nm(i), proj.trk[trk].name))
                at = n;
            n++;
        }
    if (!n) {
        say_no_bb(S_NO_PRESETS, S_FOR_THIS_ENGINE);
        return;
    }
    all = n;
    to = at < 0 ? (d > 0 ? 0 : n - 1) : ((at + d) % n + n) % n;
    for (i = 0, n = 0; i < presets_all(); i++)
        if (preset_engine(i) == eng && n++ == to)
            break;
    preset_apply(trk, i);
    ui.preset_i = (uint16_t)i;
    ui.pick_preset = (uint16_t)(i < NPRESETS ? i : 0);
    s_num(s_num(s_cat(a, i < NPRESETS ? nm_at(RL_NAME, preset_role(i) % NRL) : T(PRESET)), " ", (uint32_t)to + 1u), "/", (uint32_t)all);
    say(a, preset_name(i, b));
}
static void preset_apply_u(int trk, const user_preset_t *up)   /* a user preset's sound on track trk */
{
    undo_sound(trk);
    memcpy(proj.trk[trk].par, up->par, NTP_SOUND);
    proj.trk[trk].par[TP_ENGINE] = up->engine;
    for (int k = 0; k < PS_N - NTP_SOUND; k++)   /* (the sound past par[0..NTP_SOUND): its fields in PS_X's order) */
        proj.trk[trk].par[PS_X[k]] = (&up->o2fine)[k];
    memcpy(proj.trk[trk].name, up->name, NAME_LEN);
    engine_sound_new(trk);
    engine_set_all(trk);
    mark_dirty();
}
static int preset_apply(int trk, int i)
{
    user_preset_t up;                            /* (a user preset read from the flash: project.c user_preset_get) */
    if (i < NPRESETS) {
        load_preset(trk, i);
        return 1;
    }
    if (user_preset_get(i - NPRESETS, &up))
        return 0;
    preset_apply_u(trk, &up);
#if LOOM_CARD
    lcard_bring(i - NPRESETS, trk);               /* (its card samples, in this project's slots) */
    engine_set_all(trk);
#endif
    return 1;
}

/* ------------------------------------------------------------- undo --- */
#define UNDO_RUN_MS 1000u
#define UNDO_REC_MS 3000u
static void swap_bytes(void *a, void *b, size_t n)
{
    uint8_t *x = a, *y = b;
    while (n--) {
        uint8_t c = *x;
        *x++ = *y;
        *y++ = c;
    }
}
static int undo_run(int kind, int trk, int n, int pt, uint32_t ms)   /* 1: the stage there goes on (kept as it is) */
{
    uint32_t now = plat_ms();
    const int moved = smv.on;                    /* (steps moved or turned: their stage is theirs alone) */
    mv_end();
    if (!moved && undo.valid && !undo.redo && undo.kind == kind && undo.trk == trk && undo.n == n && undo.pt == pt && now - undo.t < ms) {
        undo.t = now;
        return 1;
    }
    for (int q = 0; q < NQUART; q++)
        pat_held[q] = 0;                         /* (the last stage's pages of steps 64..255 free again) */
    undo.kind = (uint8_t)kind;
    undo.trk = (uint8_t)trk;
    undo.n = (uint8_t)n;
    undo.pt = (uint8_t)pt;
    undo.valid = 1;
    undo.redo = 0;
    undo.t = now;
    return 0;
}
static int lanes_get(int trk, int pt, lane_t *out, int max)   /* a pattern's lanes: how many (-1: more than max) */
{
    int n = 0;
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && (pats.lane[k].pat == pt || pats.lane[k].param == LANE_KPL)) {      /* (a kit's
                                                      * players are the track's: kept with any of its patterns) */
            if (n < max)
                out[n] = pats.lane[k];
            n++;
        }
    return n > max ? -1 : n;
}
static void lanes_set(int trk, int pt, const lane_t *src, int n)   /* a pattern's lanes become these */
{
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && (pats.lane[k].pat == pt || pats.lane[k].param == LANE_KPL)) {
            int keep = 0;
            for (int i = 0; i < n; i++)
                keep |= src[i].param == pats.lane[k].param && lane_page(&src[i]) == lane_page(&pats.lane[k]);
            if (!keep)
                lclear(k);
        }
    for (int i = 0; i < n; i++) {
        int k = lalloc(trk, src[i].param == LANE_KPL ? (int)KP_PAT : pt, src[i].param, lane_page(&src[i]) * PAGE_STEPS);
        if (k >= 0)
            memcpy(pats.lane[k].val, src[i].val, PAGE_STEPS);
    }
}
static void undo_pat(int trk, int pt, uint32_t ms)
{
    if (!is_seqt(trk) || undo_run(U_PAT, trk, 0, pt, ms))
        return;
    const tpat_t *tp = &pats.pat[trk][pt];
    undo.u.p.pat = *tp;
    undo.u.p.pat.pg[0] = (uint8_t)pat_has(tp, 0);
    for (int i = 0; i < PAGE_STEPS; i++)
        undo.u.p.st[i] = *pst(tp, i);
    for (int q = 1; q < NQUART; q++)              /* steps 64..255: a copy of each page in a page of the pool */
        if (tp->pg[q]) {
            int g = pat_hold(&pats, q);
            if (g < 0) {                          /* (no page free: no undo for this edit) */
                undo.valid = 0;
                for (int j = 0; j < NQUART; j++)
                    pat_held[j] = 0;
                return;
            }
            pats.page[g] = pats.page[tp->pg[q] - 1];
        }
    undo.nl = (uint8_t)lanes_get(trk, pt, undo.u.p.lane, UNDO_LANES);   /* (-1 = 255: the locks stay out of it) */
}
static void undo_keep(void)
{
    undo_pat(sel_trk(), cur_pat(sel_trk()), UNDO_RUN_MS);
}
static void undo_sounds(int first, int n)         /* tracks first.. (n of them) before a change to their sound */
{
    if (seq.rec || seq.rec_wait || undo_run(U_SOUND, first, n, 0, UNDO_RUN_MS))
        return;
    undo.nl = 0;
    for (int i = 0; i < n; i++)
        undo.u.s[i] = proj.trk[first + i];
}
static void undo_sound(int trk) { undo_sounds(trk, 1); }
static void undo_cuts(int trk, int k, int move)   /* before a change to a track's points: a run of moves of slice k is
                                                   * one, each other change its own (a take keeps its undo, as above) */
{
    if (seq.rec || seq.rec_wait || undo_run(U_CUTS, trk, move, k, move ? UNDO_RUN_MS : 0))
        return;
    engine_cuts_get(trk, &undo.u.sc.cut);
}
static int undo_cuts_swap(void)                   /* the stage's points with the track's: 0, -1 no lane (said) */
{
    cuts_t now;
    engine_cuts_get(undo.trk, &now);
    if (engine_cuts_set(undo.trk, &undo.u.sc.cut)) {
        say_no_b(S_NO_LANE_LEFT);
        return -1;
    }
    undo.u.sc.cut = now;
    ui.sl_last = 0;                              /* (Slices: a key held is its own slice's again, by these points) */
    return 0;
}
/* an edit of slice k (from 0) of the points in effect on slice track trk with its knob's sample (cuts_smp), stored as
 * the track's own (sample.h CE_*: cuts_edit; CE_CLEAR its own gone; CE_RESET slice k's start where the points the first
 * edit copies have it: the sample's own, or 8 even slices): CE_OK, or why nothing changed */
static int cuts_change(int trk, int what, int k, int d)
{
    const smp_t *sm = cuts_smp(trk);
    cuts_t c;
    int why;
    if (!sm)
        return CE_NOSMP;
    if (what == CE_CLEAR) {
        engine_cuts_get(trk, &c);
        if (!c.v[0])
            return CE_SAME;
        c.v[0] = 0;
    } else {
        int from;
        smp_pts_t pt = engine_cuts_pts(trk, sm, &from);
        memset(c.v, 0xFF, sizeof c.v);           /* (a track's whole: slice 1's start is in the last place) */
        if (pt.n)
            memcpy(c.v, pt.p, from == CUTS_TRK ? sizeof c.v : 2u * pt.n);
        c.v[0] = (uint8_t)pt.n;
        if (!pt.n)                               /* (8 even ones, too short for some samples: cuts_edit then says so) */
            cuts_edit(&c, CE_START, 0, SL_NONE, sm->n);
        if (what == CE_RESET) {
            const smp_pts_t org = smp_pts(sm, 0, smp_from(sm, 0)), now = smp_pts(0, c.v, CUTS_TRK);
            const int n = c.v[0];
            int at;
            if (k && sl_slices(org, SL_CUSTOM) != n)
                return CE_COUNT;
            at = (int)smp_cut_at(org, 65536u, n, k);
            d = at - (int)smp_cut_at(now, 65536u, n, k);
            why = cuts_edit(&c, CE_MOVE, k, d, sm->n);
            if ((int)smp_cut_at(now, 65536u, n, k) != at)
                return CE_ROOM;
        } else
            why = cuts_edit(&c, what, k, d, sm->n);
        if (why != CE_OK)
            return why;
        c.v[1] = smp_check(sm);
    }
    if (!engine_cuts_room(trk))
        return CE_LANES;
    undo_cuts(trk, k, what == CE_MOVE);
    engine_cuts_set(trk, &c);
    mark_dirty();
    return CE_OK;
}
static void undo_master(void)
{
    if (undo_run(U_MASTER, 0, 0, 0, UNDO_RUN_MS))
        return;
    memcpy(undo.u.master, proj.master, NMS);
}
static void undo_arr(void)                        /* before a change to the song, the scenes or the weave */
{
    if (undo_run(U_ARR, 0, 0, 0, UNDO_RUN_MS))
        return;
    undo.u.a.song = pats.song;
    memcpy(undo.u.a.scene, pats.scene, sizeof pats.scene);
    memcpy(undo.u.a.weave, pats.weave, sizeof pats.weave);
}
/* ---- the Slices page (pages.c slices_on) */
static void sl_select(int k)                      /* the slice selected (a key's: ui.sl_last after it) */
{
    ui.sl_k = (uint8_t)k;
    ui.sl_new = ui.sl_last = ui.sl_fixed = 0;
}
static void sl_step(int d)                        /* KNOB 1, PRESETS: the next or the one before, to the first and last */
{
    sl_t v;
    if (sl_now(&v))
        sl_select(clampi(v.k + d, 0, v.n - 1));
}
static void sl_fixed(void)                        /* (once, till another slice is selected) */
{
    if (!ui.sl_fixed)
        say_no_bb(S_SLICE_1_CAN_T_MOVE, S_AT_32_SLICES);
    ui.sl_fixed = 1;
}
/* an edit of the slice selected (cuts_change): the new count, or why nothing changed, said; 0: nothing to show (a move's
 * end too) */
static int sl_edit(int what, int d)
{
    const int trk = sel_trk(), key = ui.sl_last;
    char t[16];
    sl_t v;
    int why;
    v.k = v.n = 0;
    if (sl_now(&v) && !v.pt.n && v.s->n < SL_NONE * SMP_CUT_MIN && what < CE_START)
        why = CE_SHORT;                          /* (a sample too short for the 8 even ones it would copy) */
    else
        why = cuts_change(trk, what, v.k, d);
    switch (why) {
    case CE_OK:
        if (what == CE_MOVE || what == CE_RESET)
            return 1;
        ui.sl_last = 0;
        if (what == CE_ADD || what == CE_REMOVE) {
            sl_select(v.k + (what == CE_ADD ? 1 : -1));
            ui.sl_last = (uint8_t)key;           /* (a key held goes on from the one selected) */
        }
        sl_now(&v);
        bpe_cat(num_s((uint32_t)v.n, t), S_SLICES_2);
        say(t, 0);
        return 1;
    case CE_SAME:
        if (what == CE_CLEAR)
            say_no_b(S_NOTHING_TO_RESET);
        return what == CE_RESET;
    case CE_FIRST:
        if (what == CE_REMOVE)
            say_no_bb(S_CAN_T_MERGE, S_SLICE_1);
        else
            sl_fixed();
        break;
    case CE_MIN: say_no_bb(S_CAN_T_MERGE, S_NEED_2_SLICES); break;
    case CE_MAX: say_no_bb(S_NO_ROOM, v.n < (int)SMP_NCUT ? S_RESET_SLICE_1_FIRST : S_N_32_SLICES_IS_THE_LIMIT); break;
    case CE_SHORT:
        if (what == CE_ADD && (v.pt.n || v.s->n >= SL_NONE * SMP_CUT_MIN))
            say_no_bb(S_SLICE_TOO_SHORT, S_TO_SPLIT);
        else if (what != CE_START && v.s->n >= 4u * SMP_CUT_MIN)
            say_no_bb(S_TOO_SHORT, S_SET_EVEN_SLICES_TO_4);
        else
            say_no_b(S_SAMPLE_TOO_SHORT);
        break;
    case CE_NOSMP:
        say_no_b(smp_get(smp_index(proj.trk[trk].par)) ? S_SAMPLE_TOO_SHORT : S_NO_SAMPLE);   /* (smp_missing's words,
                                                  * too long for the header, are in the picture) */
        break;
    case CE_LANES: say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST); break;
    default: say_no_bb(S_CAN_T_RESET, why == CE_COUNT ? S_COUNT_CHANGED : S_SLICES_IN_THE_WAY); break;
    }
    return 0;
}
/* after the input: the page gone (SLICES, another engine or track: not another page in its place), Engine is shown; a
 * key pressed here selects the slice it played, once it has played (engine_key_heard) */
static int sl_key_slice(int k)                    /* 0: not yet */
{
    const int note = engine_key_heard(ui.knote[k]);
    sl_t v;
    if (note < 0)
        return 0;
    sl_select(sl_now(&v) ? (note - (int)v.s->root + 128 * v.n) % v.n : ui.sl_k);   /* (as slc_find) */
    ui.sl_last = (uint8_t)(k + 1);
    return 1;
}
static void sl_tick(void)
{
    const int on = sl_page();
    if (ui.sl_on && !on && ui.page == P_SUB)
        ui.page = P_ENGINE;
    ui.sl_on = (uint8_t)on;
    if (!on)
        ui.sl_new = ui.sl_last = 0;
    else if (ui.sl_new)
        sl_key_slice(ui.sl_new - 1);
}
/* a slice's key held and OCT+ or OCT- pressed (OCT's own job when it is let go doesn't follow): the last key pressed of
 * those held; its slice, or where the last edit with it left the selection. 0: OCT as ever */
static int sl_oct(int d)
{
    int k = -1;
    if (!sl_page() || lst.open || ui.ask || (ui.rec_armed && !playing()) ||
        (ui.btn & (1u << B_HOME | 1u << B_SAVE | 1u << B_SEQ | 1u << (d > 0 ? B_OCTDN : B_OCTUP))))
        return 0;
    for (int i = 0; i < NKEYS; i++)
        if ((ui.keys & ui.sl_keys) >> i & 1u && (k < 0 || (int32_t)(ui.key_t[i] - ui.key_t[k]) >= 0))
            k = i;
    if (k < 0)
        return 0;
    if (ui.sl_last == k + 1 || sl_key_slice(k))
        sl_edit(d > 0 ? CE_ADD : CE_REMOVE, 0);
    return 1;
}
static void sl_knob(int k, int32_t e)
{
    sl_t v;
    const int d = e > 0 ? 1 : -1;
    if (k == 0)
        sl_step(d);
    else if (k == 3) {
        if (sl_now(&v))
            ui.sl_zoom = (uint8_t)clampi(ui.sl_zoom + d, 0, SL_ZOOM);
    } else                                       /* START: 1/128 of what the picture shows; FINE: 1/65536 of the sample */
        sl_edit(CE_MOVE, (int)e * (k == 1 ? 512 >> ui.sl_zoom : 1));
}
static int sl_reset(int k)                        /* HOME + a knob: 0 (why is said) or 1 (its value to be) */
{
    if (k == 0)
        sl_select(0);
    else if (k == 3)
        ui.sl_zoom = 0;
    else
        return sl_edit(CE_RESET, 0);
    return 1;
}
static void weave_apply(int t);
static __attribute__((noinline)) void do_undo(int redo)
{
    char t[24];
    if (!undo.valid || (redo && !undo.redo) || (!redo && undo.redo)) {
        say_no_b(redo ? S_NOTHING_TO_REDO : S_NOTHING_TO_UNDO);
        return;
    }
    switch (undo.kind) {
    case U_PAT: {
        tpat_t *tp = &pats.pat[undo.trk][undo.pt], tmp = *tp;
        int had = pat_has(tp, 0);
        for (unsigned k = 0; k < TPAT_SET; k++)    /* (the settings, the pattern keeping its pages) */
            ((uint8_t *)tp)[k] = ((const uint8_t *)&undo.u.p.pat)[k];
        tp->lstart = tmp.lstart;                   /* (LOOP BAR is no edit: as it is now) */
        tp->lend = tmp.lend;
        for (int i = 0; i < PAGE_STEPS; i++) {     /* the steps swapped */
            step_t st = *pst(tp, i);
            if (undo.u.p.pat.pg[0])
                *pstw(tp, i) = undo.u.p.st[i];
            undo.u.p.st[i] = st;
        }
        if (!undo.u.p.pat.pg[0])
            tp->pg[0] = 0;
        for (int q = 1; q < NQUART; q++) {         /* steps 64..255: the held pages and the pattern's swap places */
            uint8_t g = tp->pg[q];
            tp->pg[q] = pat_held[q];
            pat_held[q] = g;
        }
        undo.u.p.pat = tmp;
        undo.u.p.pat.pg[0] = (uint8_t)had;
        if (undo.nl != 0xFFu) {
            lane_t cur[UNDO_LANES];
            int cn = lanes_get(undo.trk, undo.pt, cur, UNDO_LANES);
            if (cn >= 0) {
                lanes_set(undo.trk, undo.pt, undo.u.p.lane, undo.nl);
                memcpy(undo.u.p.lane, cur, (size_t)cn * sizeof cur[0]);
                undo.nl = (uint8_t)cn;
            }
        }
        trk_pat(t, undo.trk, undo.pt);
        break;
    }
    case U_CUTS:
        if (undo_cuts_swap())
            return;
        bpe_cat(s_cat(t, nm_at(TRACK_NAME, undo.trk)), S_SLICES);
        break;
    case U_SOUND:
        if (undo.nl && undo_cuts_swap())         /* (PASTE SOUND: no lane for its points, its sound stays too) */
            return;
        for (int i = 0; i < undo.n; i++) {
            int tr = undo.trk + i;
            swap_bytes(&proj.trk[tr], &undo.u.s[i], sizeof proj.trk[0]);
            engine_set_all(tr);
            if (is_aux(tr))
                apply_aux(tr);
            weave_apply(tr);                     /* (its weave is in what came back) */
        }
        apply_brain();
        if (grp_index(ui.page) < 0)              /* (a kit has a page more under ENV: off it, back to the first) */
            ui.page = (uint8_t)grp_page(page_group(ui.page), 0);
        if (undo.n > 1)
            s_cat2(s_cat(t, nm_at(TRACK_NAME, undo.trk)), T(_to_), nm_at(TRACK_NAME, undo.trk + undo.n - 1));
        else
            s_cat2(t, nm_at(TRACK_NAME, undo.trk), T(_sound));
        break;
    case U_MASTER:
        swap_bytes(proj.master, undo.u.master, NMS);
        for (int m = 0; m < NMS; m++)
            engine_master(m, proj.master[m]);
        s_cat(t, T(master));
        break;
    default: {
        scene_t live = pats.scene[cur_scene()];
        const int met = pats.song.meter;
        swap_bytes(&pats.song, &undo.u.a.song, sizeof pats.song);
        if (pats.song.meter != met) {                /* (its patterns' lengths with it; WEAVE's are in the undo) */
            lens_t l;
            lens_get(&pats, &l);
            meter_fit(&pats, &l, met, pats.song.meter, 0);
        }
        swap_bytes(pats.scene, undo.u.a.scene, sizeof pats.scene);
        swap_bytes(pats.weave, undo.u.a.weave, sizeof pats.weave);
        {                                        /* the scene playing keeps its patterns and mutes: they are live */
            scene_t *c = &pats.scene[cur_scene()];
            memcpy(c->pat, live.pat, sizeof c->pat);
            c->mute = live.mute;
            c->used = 1;
            c->brain_key = live.brain_key;
            c->brain_scale = live.brain_scale;
            c->brain_deg = live.brain_deg;
            seq.wv_ppat = c->weave;
        }
        if (ui.name_slot > pats.song.len)
            ui.name_slot = pats.song.len;
        for (int tr = 0; tr < NSEQT; tr++)
            weave_apply(tr);
        bpe_cat(t, S_SONG_AND_SCENES);
        break;
    }
    }
    smv.on = 0;
    undo.redo = (uint8_t)!redo;
    undo.t = 0;
    mark_dirty();
    say(redo ? T(REDO) : T(UNDO), t);
}

/* -------------------------------------------------------- transport --- */
#define PLAY_TWICE_MS 400u
/* the count-in: REC's knobs; 0, 1 or 2 bars, or CIN_NOTE: the transport waits for the first note, which lands on step 1 */
static int count_in(void) { return (proj.rsv[0] & 15u) < NCIN ? proj.rsv[0] & 15 : 0; }   /* (the high nibble: the slot, PROJ_TAG) */
static void rec_begin(void)                      /* a take: one undo for it (and the punches close after it) */
{
    undo_pat(sel_trk(), cur_pat(sel_trk()), UNDO_REC_MS);
    seq_rec(&seq, !playing() && count_in() == CIN_NOTE ? 2 : 1);
}
static void rec_end(void)
{
    undo.t = plat_ms();
    seq_rec(&seq, 0);
}
static void rec_off(void)
{
    ui.rec_latched = 0;
    ui.rec_held = 0;
    if (seq.rec || seq.rec_wait)
        rec_end();
}
static void play_press(void)
{
    uint32_t now = plat_ms();
    int twice = now - ui.play_t < PLAY_TWICE_MS, rec_down = ui.btn >> B_REC & 1u;
    ui.play_t = now;
    if (playing()) {
        if (rec_down) {                          /* REC + PLAY while playing: recording stays on */
            ui.rec_latched = 1;
            ui.btn_used |= 1u << B_REC;
            rec_begin();
            say_bb(S_RECORDING, S_PRESS_REC_TO_STOP);
            return;
        }
        engine_transport(0);
        rec_off();
        return;
    }
    if (ui.page == P_SONG && (ui.btn >> B_SEQ & 1u) && !rec_down) {   /* SEQ + PLAY on Song: loop the change into the
                                                                       * slot picked */
        char t[24];
        int k;
        ui.btn_used |= 1u << B_SEQ;
        if (!pats.song.len) {
            say_no_bb(S_NO_SONG, S_PRESS_A_WHITE_KEY);
            return;
        }
        k = ui.name_slot < pats.song.len ? ui.name_slot : 0;
        seq_loop_change(&seq, k, loop_lead);
        bpe_cat_num(num_s((uint32_t)loop_lead, t), S_BARS_INTO_S, (uint32_t)pats.song.slot[k].scene % NSCENE + 1u);
        say_bs(S_LOOPING, t);
        return;
    }
    if (ui.page == P_SONG) {
        if (!pats.song.len) {
            say_no_bb(S_NO_SONG, S_PRESS_A_WHITE_KEY);
            return;
        }
        int from = ui.name_slot < pats.song.len ? ui.name_slot : 0;   /* from the slot picked (SLOT), else the first */
        seq.song_on = 1;
        seq.song_pos = (uint8_t)from;
        seq.song_rep = 0;
        engine_scene(pats.song.slot[from].scene % NSCENE, 0);
    } else if (!twice)
        seq.song_on = 0;
    if (rec_down || ui.rec_armed) {              /* REC + PLAY stopped, or REC tapped, then PLAY: live recording from
                                                  * step 1, at once */
        if (rec_down)
            ui.btn_used |= 1u << B_REC;
        ui.rec_armed = 0;
        ui.rec_latched = 1;
        seq.count_in = (uint8_t)(count_in() == CIN_NOTE ? 0 : count_in());
        rec_begin();
        if (count_in() == CIN_NOTE)
            say_bb(S_RECORDING, S_PLAY_A_NOTE_TO_START);
        else
            say_bb(seq.count_in ? S_COUNT_IN_2 : S_RECORDING, seq.count_in ? S_THEN_RECORDING : S_PRESS_REC_TO_STOP);
        engine_transport(3);
        return;
    }
    if ((ui.btn >> B_SEQ & 1u) && steps_page(ui.page) && is_seqt(sel_trk()) && ui.bar && !seq.rec && !seq.rec_wait) {
        char t[8];                               /* SEQ + PLAY: from the bar on screen (each track where it would be) */
        ui.btn_used |= 1u << B_SEQ;
        seq_start_at(&seq, sel_trk(), ui.bar * 16);
        num_s((uint32_t)ui.bar + 1u, t);
        say_bs(S_PLAY_FROM_BAR, t);
        return;
    }
    engine_transport(3);                         /* from a stop, always from the top: every track's step 1 */
}
#define REC_TAP_MS 400u                          /* REC held longer (to see its knobs): not a tap */
static void rec_tap(void)                        /* REC released, unused, while stopped */
{
    if (plat_ms() - ui.btn_t[B_REC] >= REC_TAP_MS)
        return;
    if (playing() || mod_sel())                  /* (the MOD track: no step record; REC held while playing writes) */
        return;
    ui.rec_armed = (uint8_t)!ui.rec_armed;
    if (ui.rec_armed) {
        step_rec_start();
        say_bb(S_STEP_RECORD, S_PLAY_TO_ADD_NOTES);
    } else
        say_b(S_RECORD_OFF);
}
static void rec_down(void)                       /* REC pressed while playing: recording (a tap latches it, held it
                                                  * records until the release) */
{
    if (!playing())
        return;
    if (ui.rec_latched) {                        /* latched: a press turns it off */
        rec_off();
        say_b(S_RECORD_OFF);
        ui.btn_used |= 1u << B_REC;
        return;
    }
    ui.rec_held = 1;
    rec_begin();
    ui.btn_used |= 1u << B_REC;
}
static void rec_up(void)
{
    if (ui.rec_held && !ui.rec_latched) {
        if (plat_ms() - ui.btn_t[B_REC] < REC_TAP_MS) {   /* a tap: recording stays on until REC again (#56) */
            ui.rec_latched = 1;
            say_bb(S_RECORDING, S_PRESS_REC_TO_STOP);
        } else
            rec_end();
    }
    ui.rec_held = 0;
}
/* REC held: the knobs are the record settings (turning one means the release does nothing else) */
static uint8_t rec_cin_auto;                     /* CLICK onto count only raised COUNT from off to 1 bar during this hold */
static void rec_knob(int k, int32_t e)
{
    int trk = sel_trk();
    ui.btn_used |= 1u << B_REC;
    if (k == 0) {
        int m = proj.metronome < SEQ_NMETRO ? proj.metronome : SEQ_METRO_REC;
        proj.metronome = METRO_AT[clampi((int)METRO_POS[m] + e, 0, SEQ_NMETRO - 1)];
        engine_metronome(proj.metronome);
        if (proj.metronome == SEQ_METRO_COUNT && !count_in()) {
            proj.rsv[0] = (uint8_t)((proj.rsv[0] & 0xF0u) | 1u);
            rec_cin_auto = 1;
        } else if (proj.metronome != SEQ_METRO_COUNT && rec_cin_auto) {
            proj.rsv[0] &= 0xF0u;
            rec_cin_auto = 0;
        }
    } else if (k == 1) {
        rec_cin_auto = 0;
        proj.rsv[0] = (uint8_t)((proj.rsv[0] & 0xF0u) | (uint32_t)clampi(count_in() + e, 0, NCIN - 1));
    } else if (k == 2) {
        if (!is_seqt(trk))
            return;
        tpat(trk)->quant = (uint8_t)clampi(tpat(trk)->quant + e, 0, 100);
    } else {
        rec_mode_set(clampi(rec_mode() + (e > 0 ? 1 : -1), 0, 3));
    }
    mark_dirty();
}

/* ------------------------------------------------------------ steps --- */
static void step_say(int s, int on)
{
    char t[24];
    s_num(t, T(step_), (uint32_t)s + 1u);
    s_cat(t + s_len(t), on ? T(_on) : T(_off));
    if (ann_on()) {
        ann_say(t, 0, ANN_NOW);
        sp_said = 1;
    }
}
static void step_fresh_if_empty(step_t *st)      /* a step with no notes left forgets its length, nudge and comps */
{
    if (step_empty(st)) {
        memset(st, 0, sizeof *st);
        st->vel = 100;
    }
}
static void drum_len_put(int n);
static void eu_put(int trk, int f, int v);
static void step_toggle(int i)
{
    int trk = sel_trk(), s = step_shown(i);
    step_t *st = pstw(tpat(trk), s);
    if (!is_seqt(trk))
        return;
    undo_keep();
    if (is_drum(trk)) {
        if (step_empty(st))                      /* (a step added back starts fresh: no length or comps of the one removed) */
            memset(st, 0, sizeof *st);
        kit_toggle(st, ui.dsound + 1);
        if (!kit_has(st, ui.dsound + 1))
            hit_sound_off(trk, cur_pat(trk), s, ui.dsound % NDRUM);
        step_fresh_if_empty(st);
        step_say(s, kit_has(st, ui.dsound + 1));
    } else if (step_empty(st)) {
        uint8_t one = 0, two[2];
        if (trk == AUX_PUNCH) {
            if (!ui.rem_fx) {
                say_no_bb(S_NO_EFFECT_YET, S_CHOOSE_ONE_ON_EDIT_FIRST);
                return;
            }
            one = ui.rem_fx;
        } else if (!is_aux(trk) && step_player(trk, cur_pat(trk), s) == PL_RAND)
            one = ui.nrem ? ui.rem[0] : 60;      /* (a random slot's note only sets its register: the pitch is drawn) */
        two[0] = one;
        two[1] = (uint8_t)(((one - 1) ^ PX_MEL) + 1);   /* (the throw at both groups: white 16 on Throws) */
        if (one)
            step_set_notes(st, two, trk == AUX_PUNCH && ui.px_mode & PXB_ON ? 2 : 1, 100);
        else
            step_set_notes(st, ui.rem, ui.nrem ? ui.nrem : 1, 100);
        step_say(s, 1);
    } else {
        memset(st, 0, sizeof *st);
        st->vel = 100;
        step_say(s, 0);
    }
    if (s >= tp_len(tpat(trk)))
        tp_len_set(tpat(trk), (s + 1));
    if (s >= shown_len(trk))                     /* (past a drum's own length: longer too) */
        drum_len_put(s + 1);
    mark_dirty();
}
static void step_length_to(int j)
{
    int trk = sel_trk(), s = step_shown(ui.held_first), e = step_shown(j);
    step_t *st = pstw(tpat(trk), s);
    char t[24];
    if (e <= s)
        return;
    if (step_empty(st)) {                        /* an empty one: added, from here to there */
        step_toggle(ui.held_first);
        if (step_empty(st))
            return;                              /* (THROW with no effect yet: said) */
    }
    undo_keep();
    st->len = (uint8_t)step_len_code((e - s + 1) * 4);
    ui.held_used = 1;
    s_num_s(t, (uint32_t)(e - s + 1), T(_steps));
    say_bs(S_LENGTH, t);
    mark_dirty();
}
/* a jump's value turned: in the order to 1, 5 .. 61 (values 0..3, 10..21; only the beats the pattern has), then
 * forward, back, fwd/back, stay, align, random (4..9) */
static int jump_turn(int v, int d, int len)
{
    enum { NB = NSTEP / 4 };                     /* the knob: the beats 1..64 (those the pattern has), then the moves */
    int beats = (len + 3) / 4, pos = v < 4 ? v : v >= 10 ? v - 6 : NB + v - 4, n = pos;
    do
        n += d;
    while (n >= beats && n < NB && n >= 0 && n <= NB + 5);
    if (n < 0 || n > NB + 5)
        return v;
    return n < 4 ? n : n < NB ? n + 6 : n - NB + 4;
}
/* a step held + ARP: its tricks on the knobs, on every step held: KNOB 1 / 3 the first / second trick (none, then
 * SC_*), KNOB 2 / 4 its value (0..8 = 1..9, 9 = random; the skips: their cycle 1..9 or random, in each of their
 * three modes). The interrupt reads comp then cval as two bytes: the kind goes off before its value changes and on
 * after, so it never pairs a kind with another's value */
/* a chance turned by e: always, 1 %, 5 .. 95 % by 5, 99 %, the A:B cycles, FILL, LAST, NOT FILL (a held step's KNOB 3, a trick's chance) */
static int cond_step(int c, int e)
{
    for (; e; e += e < 0 ? 1 : -1) {             /* (a chance moves to the next 5 %, 1 and 99 the ends) */
        if (e > 0)
            c = c >= COND_AB ? c + 1 : c >= 99 ? COND_AB : c >= 95 ? 99 : c ? c / 5 * 5 + 5 : 1;
        else
            c = c > COND_AB ? c - 1 : c == COND_AB ? 99 : c > 5 ? (c - 1) / 5 * 5 : c > 1 ? 1 : 0;
        if (c >= COND_END)
            return COND_END - 1;
    }
    return c;
}
/* a trick's chance c as an entry of the project's (pats.tcond, #75): 0 always, 1..NTCOND the entry holding c (a free
 * one taken, the ones no trick points at freed first when none is free), -1 none left */
static int tc_index(int c)
{
    if (!c)
        return 0;
    for (int i = 0; i < NTCOND; i++)
        if (pats.tcond[i] == c)
            return i + 1;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < NTCOND; i++)
            if (!pats.tcond[i]) {
                pats.tcond[i] = (uint8_t)c;
                return i + 1;
            }
        uint32_t used = 0;
        hits_gc();                               /* (the kits' settings no lane points at: theirs go first) */
        if (undo.valid && undo.kind == U_PAT)    /* (undoing brings these back) */
            for (int k = 0; k < PAGE_STEPS; k++)
                used |= 1u << TC_OF(undo.u.p.st[k].comp) | 1u << TC_OF(undo.u.p.st[k].comp2);
        for (int p = 0; p < NPAGE; p++)
            for (int s = 0; s < PAGE_STEPS; s++)
                used |= 1u << TC_OF(pats.page[p].st[s].comp) | 1u << TC_OF(pats.page[p].st[s].comp2);
        for (int h = 0; h < NHIT; h++)
            used |= 1u << TC_OF(pats.hit[h].comp) | 1u << TC_OF(pats.hit[h].comp2);
        for (int i = 0; i < NTCOND; i++)
            if (!(used >> (i + 1) & 1u))
                pats.tcond[i] = 0;
    }
    return -1;
}
static void hit_said(int r)                      /* hit_put's refusal, said */
{
    if (r == HIT_NO_LANE)
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
    else if (r == HIT_NO_ROOM)
        say_no_bb(S_NO_ROOM, S_TOO_MANY_DIFFERENT_HITS);
}
/* (on a kit step with the sound shown: that sound's tricks, its own; a step without it keeps its own) */
static void trick_knob(int k, int32_t e)
{
    int trk = sel_trk(), d = e > 0 ? 1 : -1, r = HIT_OK;
    undo_keep();
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u) {
            int sh = step_shown(i), mine = hit_edits(trk, sh);
            step_t *st = pstw(tpat(trk), sh);
            hit_t h;
            uint8_t *kind, *val;
            int c;
            if (is_drum(trk) && !mine && !step_empty(st))
                continue;
            if (mine)
                hit_get(trk, cur_pat(trk), sh, ui.dsound % NDRUM, &h);
            kind = mine ? (k < 2 ? &h.comp : &h.comp2) : k < 2 ? &st->comp : &st->comp2;
            val = mine ? (k < 2 ? &h.cval : &h.cval2) : k < 2 ? &st->cval : &st->cval2;
            c = (int)SC_OF(*kind);
            const uint8_t tc = (uint8_t)(*kind & ~31u);   /* (its chance stays with it: none, none) */
            if (ui.trickpg == 2) {               /* the chance page: KNOB 2 / 4 the trick's chance, as a step's */
                if (!(k & 1) || !c)
                    continue;
                const int now = TC_OF(*kind) ? pats.tcond[TC_OF(*kind) - 1] : 0, nc = cond_step(now, d);
                if (nc == now)
                    continue;
                const int ix = tc_index(nc);
                if (ix < 0) {
                    say_no_bb(S_NO_ROOM, S_7_TRICK_CHANCES_IN_USE);
                    continue;
                }
                *kind = (uint8_t)(c | ix << 5);
            } else if (!(k & 1)) {
                int n = clampi(c + d, SC_NONE, NSC - 1);
                if (n == c)
                    continue;
                *kind = SC_NONE;
                *val = n ? SC_DEFAULT[n] : 0;
                *kind = (uint8_t)(n ? n | tc : SC_NONE);
            } else if (sc_is_skip(c)) {         /* the cycle and its mode as one turn: 1..9, random, in each mode */
                int pos = clampi((int)SK_MODE(*val) * 10 + (int)SK_N(*val) + d, 0, 29);
                uint8_t v = SK_VAL((uint32_t)(pos % 10), (uint32_t)(pos / 10));
                *kind = SC_NONE;
                *val = v;
                *kind = (uint8_t)(c | tc);
            } else if (c == SC_JUMP) {           /* the beats the pattern has (to 1, 5 ..), then the moves */
                int v = jump_turn(*val, d, tp_len(tpat(trk)));
                *kind = SC_NONE;
                *val = (uint8_t)v;
                *kind = (uint8_t)(c | tc);
            } else if (c) {
                uint8_t v = (uint8_t)clampi(*val + d, 0, 9);
                *kind = SC_NONE;
                *val = v;
                *kind = (uint8_t)(c | tc);
            } else
                continue;
            if (mine && r == HIT_OK)
                r = hit_put(trk, cur_pat(trk), sh, ui.dsound % NDRUM, &h);
        }
    ui.held_used = 1;
    touch(k);
    hit_said(r);
    mark_dirty();
}
/* KNOB 4 on a held kit step: the pitch of the sound shown (ui.dsound), semitones from its key's pitch (apart from the
 * key's own pitch and its locks). With other sounds on the step its own (a LANE_TUNE0 lane, only while it differs
 * from the step's), alone (or not on the step) the step's (LANE_TUNE), as KNOB 1's velocity (kit_vel) */
static void kit_pitch(int trk, int s, int e)
{
    step_t *st = pstw(tpat(trk), s);
    int snd = ui.dsound % NDRUM, pt = cur_pat(trk), on = lfind(trk, pt, (int)(LANE_TUNE0 + (unsigned)snd), s);
    int ln = lfind(trk, pt, LANE_TUNE, s), step = ln >= 0 && pats.lane[ln].val[LV(s)] != LOCK_NONE ?
                                                                   pats.lane[ln].val[LV(s)] : TUNE_0;
    int own = on >= 0 ? pats.lane[on].val[LV(s)] : LOCK_NONE, v = clampi((own != LOCK_NONE ? own : step) + e,
                                                                      TUNE_0 - TUNE_MAX, TUNE_0 + TUNE_MAX);
    int alone = !kit_has(st, snd + 1) || __builtin_popcount(kit_mask(st)) < 2;
    if (on >= 0 && (alone || v == step)) {
        pats.lane[on].val[LV(s)] = LOCK_NONE;
        lane_drop_empty(on);
    }
    if (!alone && v == step)
        return;
    if (alone ? ln < 0 && v != TUNE_0 && (ln = lalloc(trk, pt, LANE_TUNE, s)) < 0 :
                on < 0 && (on = lalloc(trk, pt, (int)(LANE_TUNE0 + (unsigned)snd), s)) < 0) {
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
        return;
    }
    if (alone && ln >= 0)
        pats.lane[ln].val[LV(s)] = (uint8_t)(v == TUNE_0 ? LOCK_NONE : v);
    else if (!alone)
        pats.lane[on].val[LV(s)] = (uint8_t)v;
}
static int step_shift(step_t *st, int d)         /* its notes d semitones on: 1; 0: one would leave MIDI's range, none moves */
{
    uint8_t nt[SNOTES];
    const int n = step_notes(st, nt);
    for (int i = 0; i < n; i++) {
        const int v = nt[i] + d;
        if (v < 1 || v > 127)
            return 0;
        nt[i] = (uint8_t)v;
    }
    return step_put(st, nt, n);
}
/* KNOB 4 on a held step: its pitch. A synth step's notes move together by semitones (a chord keeps its shape, and
 * stops at the keyboard's ends); a kit's, the sound shown's (kit_pitch) */
static void step_pitch(int trk, int s, int e)
{
    step_t *st = pstw(tpat(trk), s);
    if (is_drum(trk)) {
        kit_pitch(trk, s, e);
        return;
    }
    if (trk == AUX_PUNCH) {                       /* a throw: the next effect of the same group (drums or melodic), a click each */
        for (int i = 0; i < SN; i++)
            if (st->note[i]) {
                const int fx = st->note[i] - 1;
                st->note[i] = (uint8_t)((fx & PX_MEL) + clampi((fx & 15) + (e > 0 ? 1 : -1), 0, NPUNCH - 1) + 1);
            }
        return;
    }
    step_shift(st, e);
}
/* KNOB 1 on a held kit step: the velocity of the sound shown (ui.dsound). With other sounds on the step its own (a
 * LANE_VEL0 lane, only while it differs from the step's), alone (or not on the step) the step's */
static void kit_vel(int trk, int s, int e)
{
    step_t *st = pstw(tpat(trk), s);
    int snd = ui.dsound % NDRUM, pt = cur_pat(trk), ln = lfind(trk, pt, (int)(LANE_VEL0 + (unsigned)snd), s);
    int own = ln >= 0 ? pats.lane[ln].val[LV(s)] : LOCK_NONE, v;
    if (!kit_has(st, snd + 1) || __builtin_popcount(kit_mask(st)) < 2) {
        st->vel = (uint8_t)clampi((own != LOCK_NONE ? own : st->vel) + e, 1, 127);
        if (ln >= 0)
            pats.lane[ln].val[LV(s)] = LOCK_NONE;
        return;
    }
    v = clampi((own != LOCK_NONE ? own : st->vel) + e, 1, 127);
    if (v == st->vel) {
        if (ln >= 0)
            pats.lane[ln].val[LV(s)] = LOCK_NONE;
        return;
    }
    if (ln < 0)
        ln = lalloc(trk, pt, (int)(LANE_VEL0 + (unsigned)snd), s);
    if (ln < 0) {
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
        return;
    }
    pats.lane[ln].val[LV(s)] = (uint8_t)v;
}
static void step_knob(int k, int32_t e)          /* k 4: its nudge (its second page) */
{
    int trk = sel_trk(), r = HIT_OK;
    undo_keep();
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u) {
            step_t *st = pstw(tpat(trk), step_shown(i));
            if (k == 0 && is_drum(trk))
                kit_vel(trk, step_shown(i), (int)e);
            else if (k == 0)
                st->vel = (uint8_t)clampi(st->vel + e, 1, 127);
            else if (k == 4)
                st->nudge = (int8_t)clampi(st->nudge + e, -12, 12);
            else if (k == 1)
                st->len = (uint8_t)clampi(st->len + e, 0, step_len_code(tp_len(tpat(trk)) * 4));   /* (the pattern's
                                                                                                * length at most) */
            else if (k == 2) {                   /* the chance: a kit's sound shown's own (hit_edits) */
                int sh = step_shown(i), mine = hit_edits(trk, sh), c;
                hit_t h;
                if (is_drum(trk) && !mine && !step_empty(st))
                    continue;
                if (mine)
                    hit_get(trk, cur_pat(trk), sh, ui.dsound % NDRUM, &h);
                c = cond_step(mine ? h.cond : st->cond, (int)e);
                if (!mine)
                    st->cond = (uint8_t)c;
                else if (r == HIT_OK) {
                    h.cond = (uint8_t)c;
                    r = hit_put(trk, cur_pat(trk), sh, ui.dsound % NDRUM, &h);
                }
            } else
                step_pitch(trk, step_shown(i), (int)e);
        }
    ui.held_used = 1;
    if (k < 4)
        touch(k);
    hit_said(r);
    mark_dirty();
}
/* ---- steps moved (OCT-/OCT+ with a step held) and pasted (PASTE STEP): added to what is there, never over it ---- */
static int step_val_put(int trk, int pt, unsigned param, int s, int v)   /* 0: no lane free */
{
    int k = v == LOCK_NONE ? lfind(trk, pt, (int)param, s) : lalloc(trk, pt, (int)param, s);
    if (k < 0)
        return v == LOCK_NONE;
    pats.lane[k].val[LV(s)] = (uint8_t)v;
    if (v == LOCK_NONE)
        lane_drop_empty(k);
    return 1;
}
static step_t snap_step(int s)                       /* step s as the undo's stage has it */
{
    const int q = s / PAGE_STEPS;
    return !q ? undo.u.p.st[s] : pat_held[q] ? pats.page[pat_held[q] - 1].st[s % PAGE_STEPS] : STEP_NONE;
}
/* step s's lanes all off (snd 0xFF), or a kit's sound's alone (its velocity, pitch and settings, its key's locks) */
static void step_vals_off(int trk, int pt, int s, int snd)
{
    for (int k = 0; k < NLANE; k++) {
        lane_t *l = &pats.lane[k];
        const unsigned p = l->param;
        if (l->trk == trk && l->pat == pt && lane_on(l, s) && !lane_is_pool(p) &&
            (snd == 0xFF || p == LANE_VEL0 + (unsigned)snd || p == LANE_TUNE0 + (unsigned)snd ||
             p == LANE_HIT0 + (unsigned)snd || tp_dkey((int)p) == snd)) {
            l->val[LV(s)] = LOCK_NONE;
            lane_drop_empty(k);
        }
    }
}
static void step_back(int trk, int pt, int s)        /* step s as it was before the move (the undo's stage) */
{
    const step_t was = snap_step(s);
    step_vals_off(trk, pt, s, 0xFF);
    if (pat_has(&pats.pat[trk][pt], s) || !step_empty(&was))
        *pstw(&pats.pat[trk][pt], s) = was;
    for (int k = 0; k < undo.nl; k++) {
        const lane_t *l = &undo.u.p.lane[k];
        if (lane_on(l, s) && !lane_is_pool(l->param) && l->val[LV(s)] != LOCK_NONE)
            step_val_put(trk, pt, l->param, s, l->val[LV(s)]);
    }
}
static void step_wipe(int trk, int pt, int s)       /* step s empty, its lanes off */
{
    step_t *st = pstw(&pats.pat[trk][pt], s);
    step_vals_off(trk, pt, s, 0xFF);
    memset(st, 0, sizeof *st);
    st->vel = 100;
}
/* the locks of step as (lanes L, track at, pattern ap) onto step s where it has none (snd: a kit's key's alone, 0xFF
 * all): 0 a lock found no lane free */
static int step_locks_add(int trk, int pt, int s, const lane_t *L, int n, int at, int ap, int as, int snd)
{
    int ok = 1;
    for (int k = 0; k < n; k++) {
        const unsigned p = L[k].param;
        if (L[k].trk == at && L[k].pat == ap && lane_on(&L[k], as) && L[k].val[LV(as)] != LOCK_NONE && !lane_is_note(p) &&
            (snd == 0xFF || tp_dkey((int)p) == snd) && lane_val(pats.lane, NLANE, trk, pt, p, s) == LOCK_NONE)
            ok &= step_val_put(trk, pt, p, s, L[k].val[LV(as)]);
    }
    return ok;
}
enum { ADD_OK, ADD_FULL, ADD_LANES };
/* step `a` (its lanes in L, track at, pattern ap, step as) added to step s: the notes not there yet, and the locks where
 * it has none. A step with notes keeps its own velocity, length, nudge, chance and tricks; an empty one gets a's. A
 * kit's: the sound snd (0xFF: all of them), each with its own velocity, pitch, chance and tricks */
static int step_add(int trk, int pt, int s, const step_t *a, const lane_t *L, int n, int at, int ap, int as, int snd)
{
    step_t *b = pstw(&pats.pat[trk][pt], s);
    int r = ADD_OK, whole = snd == 0xFF || kit_mask(a) == 1u << snd;
    if (!is_drum(trk)) {
        if (step_empty(b))
            *b = *a;
        else {
            uint8_t nt[SNOTES];
            const int nn = step_notes(a, nt);
            for (int i = 0; i < nn; i++)
                if (step_add_note(b, nt[i], step_most(trk)) < 0)
                    r = ADD_FULL;
        }
    } else if (step_empty(a)) {
        if (step_empty(b))
            *b = *a;                                 /* (its jump) */
    } else
        for (uint32_t m = kit_mask(a) & (whole ? KIT_ALL : 1u << snd); m; m &= m - 1u) {
            const unsigned k = (unsigned)__builtin_ctz(m);
            int v = lane_val(L, n, at, ap, LANE_VEL0 + k, as), tu = lane_val(L, n, at, ap, LANE_TUNE0 + k, as);
            const int hi = lane_val(L, n, at, ap, LANE_HIT0 + k, as), t0 = lane_val(pats.lane, NLANE, trk, pt, LANE_TUNE, s);
            hit_t h;
            if (kit_has(b, (int)k + 1))
                continue;                            /* (the same sound is there: it stays) */
            if (v == LOCK_NONE)
                v = a->vel;
            if (tu == LOCK_NONE)
                tu = lane_val(L, n, at, ap, LANE_TUNE, as);
            if (tu == TUNE_0)
                tu = LOCK_NONE;
            if (hi < NHIT && !hit_plain(&pats.hit[hi]))
                h = pats.hit[hi];
            else
                hit_of_step(a, &h);
            step_vals_off(trk, pt, s, (int)k);
            if (step_empty(b)) {
                step_t c = *a;
                kit_set(&c, 1u << k);
                c.vel = (uint8_t)v;
                c.cond = h.cond, c.comp = h.comp, c.cval = h.cval, c.comp2 = h.comp2, c.cval2 = h.cval2;
                *b = c;
                if (!step_val_put(trk, pt, LANE_TUNE, s, tu))
                    r = ADD_LANES;
                continue;
            }
            kit_add(b, (int)k + 1);
            if (!step_val_put(trk, pt, LANE_VEL0 + k, s, v == b->vel ? LOCK_NONE : v) ||
                !step_val_put(trk, pt, LANE_TUNE0 + k, s, tu == t0 ? LOCK_NONE : tu == LOCK_NONE ? TUNE_0 : tu) ||
                hit_put(trk, pt, s, (int)k, &h) != HIT_OK)
                r = ADD_LANES;
        }
    if (!step_locks_add(trk, pt, s, L, n, at, ap, as, whole ? 0xFF : snd))
        r = ADD_LANES;
    return r;
}
static void drum_len_put(int n)                      /* the drum shown's own length (0: the pattern's) */
{
    if (!step_val_put(sel_trk(), cur_pat(sel_trk()), LANE_DLEN, ui.dsound % NDRUM, n > 0 && n <= DLEN_MAX ? n : LOCK_NONE))
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
}
static void drum_len_turn(int e)                     /* 1 .. the pattern's length, then PAT */
{
    const int own = shown_own(sel_trk()), top = tp_len(tpat(sel_trk())) + 1, n = clampi((own ? own : top) + e, 1, top);
    undo_keep();
    drum_len_put(n == top ? 0 : n);
    mark_dirty();
}
static int mv_len(void) { return smv.snd == 0xFF ? tp_len(tpat(sel_trk())) : shown_len(sel_trk()); }   /* (a drum's own) */
static int mv_n(void) { return smv.rot ? mv_len() : 16; }
static int mv_is(int i) { return smv.rot || (smv.set >> i & 1u); }
static int mv_at(int i, int d)                       /* where step i of them is, d steps on: round the pattern's ends */
{
    const int n0 = mv_len();
    const int n = !smv.rot && smv.base + 16 - __builtin_clz((uint32_t)smv.set << 16 | 1u) > n0 ? NSTEP : n0;
    return ((smv.base + i + d) % n + n) % n;         /* (held past the pattern's end: round all 256) */
}
/* the steps put d on from where they were: the pattern as it was there and here, then added there */
static int mv_put(int d)
{
    const int trk = sel_trk(), pt = cur_pat(trk), same = !smv.copy || (smv.strk == trk && smv.spt == pt);
    int r = ADD_OK;
    for (int i = 0; i < mv_n(); i++)
        if (mv_is(i)) {
            step_back(trk, pt, mv_at(i, 0));
            step_back(trk, pt, mv_at(i, smv.d));
        }
    smv.d = (int16_t)d;
    if (!smv.copy && d)
        for (int i = 0; i < mv_n(); i++)
            if (mv_is(i)) {
                const int s = mv_at(i, 0);
                step_t *st = pstw(tpat(trk), s);
                if (smv.snd != 0xFF && kit_mask(st) != 1u << smv.snd) {
                    if (kit_has(st, smv.snd + 1))
                        kit_toggle(st, smv.snd + 1);
                    step_vals_off(trk, pt, s, smv.snd);
                    continue;
                }
                step_wipe(trk, pt, s);
            }
    if (smv.copy || d)
        for (int i = 0; i < mv_n(); i++)
            if (mv_is(i)) {
                const int from = smv.copy ? smv.src : mv_at(i, 0);
                const step_t a = same ? snap_step(from) : *pst(&pats.pat[smv.strk][smv.spt], from);
                const int q = step_add(trk, pt, mv_at(i, d), &a, same ? undo.u.p.lane : pats.lane, same ? undo.nl : NLANE,
                                       same ? trk : smv.strk, same ? pt : smv.spt, from, smv.snd);
                r = q > r ? q : r;
            }
    mark_dirty();
    return r;
}
static void mv_said(int r, const char *did, const char *what)
{
    if (r == ADD_FULL)
        say_no_bb(S_STEP_FULL, S_SOME_NOTES_LEFT_OUT);
    else if (r == ADD_LANES)
        say_no_bb(S_LOCKS_FULL, S_SOME_LOCKS_LEFT_OUT);
    else
        say(did, what);
}
static int mv_begin(int copy, int snd)               /* the pattern kept as it is (its undo): 0 it can't be */
{
    undo.valid = 0;                                  /* (a stage of its own, whatever was edited a moment ago) */
    undo_keep();
    if (!undo.valid || undo.nl == 0xFFu)
        return 0;
    smv.copy = (uint8_t)copy;
    smv.rot = 0;
    smv.snd = (uint8_t)snd;
    smv.base = (uint8_t)(ui.bar * 16);
    smv.first = ui.held_first;
    smv.set = ui.held;
    smv.src = clip_from, smv.strk = clip_trk, smv.spt = clip_pat;
    smv.d = 0;
    smv.on = 1;
    return 1;
}
static void step_move(int d)                         /* a step held + OCT-/OCT+: it, and any held with it, a step on */
{
    const int trk = sel_trk();
    char t[12];
    int r, s;
    ui.held_used = 1;
    if (!smv.on || smv.rot) {
        const int snd = is_drum(trk) && !step_empty(pst(tpat(trk), step_shown(ui.held_first))) ? ui.dsound % NDRUM : 0xFF;
        int any = 0;
        for (int i = 0; i < 16; i++)
            if (ui.held >> i & 1u) {
                const step_t *st = pst(tpat(trk), step_shown(i));
                any |= snd != 0xFF ? kit_has(st, snd + 1) : !step_empty(st) || st->comp || st->comp2 ||
                                                             step_has_lock(pats.lane, trk, cur_pat(trk), step_shown(i));
            }
        if (!any) {
            if (snd != 0xFF)
                say_no_bs(S_NOT_ON_THIS_STEP, nm_at(DL_SOUND_NAME, snd));
            else
                say_no_b(S_NOTHING_TO_MOVE);
            return;
        }
        if (!mv_begin(0, snd)) {
            say_no_bb(S_CAN_T_MOVE, undo.valid ? S_CLEAR_LOCKS_FIRST : S_NO_ROOM);
            return;
        }
    }
    if (!smv.keys)
        smv.keys = ui.held;
    r = mv_put(smv.d + d);
    s = mv_at(smv.first, smv.d);
    ui.bar = (uint8_t)(s / 16);                      /* the bar it is on now, and it the step held there */
    ui.bar_cut = 0xFF;
    ui.held = 0;
    for (int i = 0; i < 16; i++)
        if ((smv.set >> i & 1u) && mv_at(i, smv.d) / 16 == ui.bar)
            ui.held |= (uint16_t)(1u << mv_at(i, smv.d) % 16);
    ui.held_first = (uint8_t)(s % 16);
    ui.len_key = 0;
    ui.touched = -1;
    s_num(t, T(step_), (uint32_t)s + 1u);
    mv_said(r, T(MOVED), t);
}
/* Euclid's hits turned with the steps (ROTATE, the Bar page's rotate knob): every entry of the pattern's, or a kit's
 * sound alone (snd 0..), d steps, round its length (its own, else the pattern's loop) */
static void eu_rotate(int trk, int d, int snd)
{
    const int pt = cur_pat(trk), ne = is_drum(trk) ? NDRUM : 1;
    int f, e;
    pat_loop(tpat(trk), &f, &e);
    for (int k = 0; k < ne; k++) {
        const int pu = lane_val(pats.lane, NLANE, trk, pt, LANE_EUC, EU_AT(k) + EU_PULSES);
        int own = lane_val(pats.lane, NLANE, trk, pt, LANE_EUC, EU_AT(k) + EU_LEN), r, n;
        if ((snd != 0xFF && k != snd) || pu == LOCK_NONE || !pu)
            continue;
        r = lane_val(pats.lane, NLANE, trk, pt, LANE_EUC, EU_AT(k) + EU_ROT);
        n = own != LOCK_NONE && own ? own : e - f;
        r = n > 0 ? (((r == LOCK_NONE ? 0 : r) + d) % n + n) % n : 0;
        step_val_put(trk, pt, LANE_EUC, EU_AT(k) + EU_ROT, r ? r : LOCK_NONE);
    }
}
/* the pattern (snd 0xFF), or a kit's sound alone, d steps along from where the turning started: back at 0 it is as it
 * was. One undo */
static void pat_rotate(int d, int snd)
{
    if (rot_k != rot_key())
        rot_k = rot_key(), rot_c = 0, smv.on = 0;
    if (!rot_now()) {
        if (!mv_begin(0, snd)) {
            say_no_bb(S_CAN_T_MOVE, S_CLEAR_LOCKS_FIRST);
            return;
        }
        smv.rot = 1;
        smv.base = 0;
    }
    mv_put((smv.d + d) % mv_len());
    eu_rotate(sel_trk(), d, snd);
}
/* the LFO's start (TP_LDEST: on each note, or free) or its target (TP_LX: E places on in lfo_target_at's list, over
 * those the track has) turned from *mod (TP_LDEST's value) and *lx (TP_LX's), to their new ones */
static void lfo_turn(const uint8_t *par, int p, int32_t e, int *mod, int *lx)
{
    const int midi = par[TP_ENGINE] == EG_MIDI, ld = *mod;
    int m, x, at = 0, d = e > 0 ? 1 : -1;
    if (p == TP_LDEST) {
        *mod = midi ? e > 0 : (ld & 3) | (e > 0 ? LD_FREE : 0);
        return;
    }
    for (int i = 0; i < NLFO_TARGET; i++) {      /* (its place, there still or not) */
        lfo_target_at(par, i, &m, &x);
        if (x == *lx && (midi || m == (ld & 3)))
            at = i;
    }
    for (int i = at + d; e && i >= 0 && i < NLFO_TARGET; i += d)
        if (lfo_target_at(par, i, &m, &x)) {
            *lx = x;
            if (!midi)
                *mod = m | (ld & LD_FREE);
            e -= d;
        }
}
static void lfo_put(int trk, int mod, int lx)
{
    set_tp(trk, TP_LDEST, mod);                  /* (first: the control's range is its module's) */
    set_tp(trk, TP_LX, lx);
}
/* Wave and Drift store Start and the Target module in the same byte. */
static int step_lock_clear(int trk, int pt, int p, int s, int ln, int type)
{
    uint8_t *v = &pats.lane[ln].val[LV(s)];
    const int before = *v;
    if (before == LOCK_NONE)
        return 0;
    if ((p == TP_LX || p == TP_LDEST) && !is_midi(trk) && tp_lfo_aims(type)) {
        const int base = tp_lfo_base(proj.trk[trk].par, TP_LDEST, type);
        if (p == TP_LDEST && step_lock_value(trk, pt, TP_LX, s) != LOCK_NONE) {
            *v = (uint8_t)((before & 3) | (base & LD_FREE));
            return *v != before;
        }
        if (p == TP_LX) {
            const int lm = lfind(trk, pt, TP_LDEST, s);
            uint8_t *m = lm >= 0 ? &pats.lane[lm].val[LV(s)] : 0;
            if (m && *m != LOCK_NONE)            /* (its Start stays only where it differs from the track's) */
                *m = (*m ^ base) & LD_FREE ? (uint8_t)((*m & LD_FREE) | (base & 3)) : LOCK_NONE;
            if (m)
                lane_drop_empty(lm);
        }
    }
    *v = LOCK_NONE;
    return 1;
}

/* step s's own player settings off */
static void step_player_off(int trk, int pt, int s)
{
    for (int k = 0; k < NLANE; k++) {
        lane_t *l = &pats.lane[k];
        if (l->trk == trk && l->pat == pt && lane_on(l, s) && l->val[LV(s)] != LOCK_NONE && tp_is_player_control(l->param)) {
            l->val[LV(s)] = LOCK_NONE;
            lane_drop_empty(k);
        }
    }
}
static void lock_knob(int k, int32_t e)
{
    int trk = sel_trk(), pt = cur_pat(trk), pg = ui.lockpg - 1, step = step_shown(ui.held_first), ln;
    const uint8_t *par = proj.trk[trk].par;
    const int players = pl_lock_page(), player = players ? pl_type(trk) : par[TP_PLAYER];
    const int lfo = step_lfo_page(pg), type = lfo ? step_lfo_type(trk, pt, step) : LT_OFF;
    const int p = lfo ? lfo_page_param(pg, k, type) : tp_page_param(pg, k, trk);
    if (p < 0)
        return;
    const int base = lfo && p != TP_LTYPE ? tp_lfo_base(par, p, type)
                   : tp_is_player_control(p) ? tp_player_base(par, p, player) : par[p];
    uint8_t *pp = lock_par;
    memcpy(pp, par, NTP);
    pp[TP_PLAYER] = (uint8_t)player;
    if (lfo)
        step_lfo_context(pp, trk, pt, step);
    if (p == TP_O2SHAPE) {
        pp[TP_O2WAVE] = (uint8_t)step_o2_wave(trk, pt, step);
        if (!o2w_shaped(pp[TP_O2WAVE]))
            return;
    }
    const tp_info_t *in = tp_info_par(p, pp);
    if (!knob_param_visible(in))
        return;
    const int choice = pk_is_choice(in->kind);
    const int aim = tp_lfo_aims(type) && (p == TP_LX || p == TP_LDEST);
    ln = lfind(trk, pt, p, step_shown(0));   /* (the steps held: the bar shown's, one page) */
    if (ln < 0 && choice && !aim && e < 0 && base <= in->lo)
        return;
    undo_keep();
    if (ln < 0)
        ln = lalloc(trk, pt, p, step_shown(0));
    if (ln < 0) {
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
        return;
    }
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u) {
            int s = step_shown(i), v = pats.lane[ln].val[LV(s)], unlocked = v == LOCK_NONE;
            /* The same knob can control a different setting on steps with a different LFO. */
            if (lfo && p != TP_LTYPE && s != step && step_lfo_type(trk, pt, s) != type)
                continue;
            if (players && tp_is_player_control(p) && step_player(trk, pt, s) != player)
                continue;
            if (choice && !aim && unlocked && e < 0 && base <= in->lo)
                continue;
            if (choice && !aim && v == in->lo && e == -1) {
                step_lock_clear(trk, pt, p, s, ln, type);
                continue;
            }
            if (is_drum(trk) && !steps_page(ui.page)) {   /* (a kit's EDIT pages: the key shown put on the step) */
                step_t *st = pstw(tpat(trk), s);
                if (!kit_has(st, ui.dsound + 1)) {
                    if (step_empty(st))
                        memset(st, 0, sizeof *st);
                    kit_toggle(st, ui.dsound + 1);
                }
            }
            if (p == TP_O2SHAPE) {
                const int wave = s == step ? pp[TP_O2WAVE] : step_o2_wave(trk, pt, s);
                if (!o2w_shaped(wave))
                    continue;
                if (v == LOCK_NONE)
                    v = o2_shape_base(par, wave);
            }
            if (v == LOCK_NONE)
                v = base;
            if (p == TP_PLAYER) {                  /* (to or from the echo or the harmony: another's settings mean nothing there) */
                const int to = clampi(v + e, in->lo, in->hi);
                if (to != v && (to >= PL_ECHO || v >= PL_ECHO))
                    step_player_off(trk, pt, s);
            }
            if (p == TP_AP1 && player == PL_ARP && v < ARP_GATE_LO)
                v = ARP_GATE_LO;
            if (aim) {                             /* (the LFO's target: its module's lock with it) */
                int lm = p == TP_LDEST ? ln : lfind(trk, pt, TP_LDEST, step_shown(0));
                int m = step_lfo_dest(trk, pt, s, type), x = v, was = m;
                lfo_turn(par, p, e, &m, &x);
                if (!unlocked && e == -1 && m == was && (p == TP_LDEST || x == v)) {
                    step_lock_clear(trk, pt, p, s, ln, type);
                    continue;
                }
                if (lm < 0 && m != was && (lm = lalloc(trk, pt, TP_LDEST, step_shown(0))) < 0) {
                    lane_drop_empty(ln);
                    say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
                    return;
                }
                if (lm >= 0)
                    pats.lane[lm].val[LV(s)] = (uint8_t)m;
                if (p == TP_LX)
                    pats.lane[ln].val[LV(s)] = (uint8_t)x;
                continue;
            }
            pats.lane[ln].val[LV(s)] = (uint8_t)clampi(v + e, in->lo, in->hi);
        }
    lane_drop_empty(ln);
    ui.held_used = 1;
    touch(k);
    mark_dirty();
}
static void step_clear_locks_held(void)
{
    int trk = sel_trk(), pt = cur_pat(trk);
    undo_keep();
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u)
            step_clear_locks(pats.lane, trk, pt, step_shown(i));
    ui.held_used = 1;
    say_b(S_LOCKS_CLEARED);
    mark_dirty();
}
static void step_clear_held(void)                /* a held step's list, CLEAR STEP: every held step's notes and locks */
{
    int trk = sel_trk(), pt = cur_pat(trk), n = 0;
    undo_keep();
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u) {
            step_wipe(trk, pt, step_shown(i));
            n++;
        }
    ui.held_used = 1;
    say_b(n > 1 ? S_STEPS_CLEARED : S_STEP_CLEARED);
    mark_dirty();
}
/* step record: the cursor starts after the pattern's last written step (step 1 if it is empty or full) */
static void step_rec_start(void)
{
    int trk = sel_trk(), last = -1;
    const tpat_t *tp;
    ui.cursor = 0;
    ui.srec_down = 0;
    ui.srec_span = 0;
    if (!is_seqt(trk))
        return;
    tp = tpat(trk);
    for (int i = 0; i < tp_len(tp); i++)
        if (!step_empty(pst(tp, i)))
            last = i;
    if (last >= 0 && last < tp_len(tp) - 1)
        ui.cursor = (uint8_t)(last + 1);
    ui.bar = (uint8_t)(ui.cursor / 16);
}
/* a key while step record is armed: the first of a chord replaces the cursor step (a drum track adds its sound),
 * the others held with it join the same step; v is what the step holds (a note, a sound, an effect + 1, a
 * segment + 1) */
static void step_rec_key(int v)
{
    int trk = sel_trk();
    step_t *st;
    if (!is_seqt(trk) || v <= 0 || v > 255)
        return;
    if (ui.cursor >= tp_len(tpat(trk)))
        ui.cursor = 0;
    if (!ui.srec_down) {
        ui.srec_span = !is_aux(trk) && !is_drum(trk);
        ui.srec_origin = ui.cursor;
        ui.srec_trk = (uint8_t)trk;
        ui.srec_pat = (uint8_t)cur_pat(trk);
    }
    st = pstw(tpat(trk), ui.srec_span && ui.srec_trk == trk && ui.srec_pat == cur_pat(trk) ? ui.srec_origin : ui.cursor);
    undo_keep();
    if (!ui.srec_down && !is_drum(trk)) {
        memset(st, 0, sizeof *st);                    /* (the step's components and locks go with it: a new note) */
        st->vel = 100;
    }
    if (is_drum(trk)) {
        if (kit_add(st, v))                           /* (a sound new on the step: none of an old one's settings) */
            hit_sound_off(trk, cur_pat(trk), ui.cursor, v - 1);
        if (!st->vel)
            st->vel = 100;
    } else {
        step_add_note(st, v, step_most(trk));
        if (!st->vel)
            st->vel = 100;
    }
    ui.srec_down++;
    mark_dirty();
}
static void step_rec_move(int d)                  /* the cursor a step on (a rest, or the chord written) or back */
{
    int trk = sel_trk(), len;
    char t[16];
    if (!is_seqt(trk))
        return;
    len = tp_len(tpat(trk)) ? tp_len(tpat(trk)) : 1;
    ui.srec_span = 0;
    ui.cursor = (uint8_t)((ui.cursor + d + len) % len);
    ui.bar = (uint8_t)(ui.cursor / 16);
    if (ann_on()) {
        s_num(t, T(step_), (uint32_t)ui.cursor + 1u);
        ann_later(t, 0, 150u, plat_ms());
    }
}
static int step_rec_tie(int trk)
{
    unsigned span = ui.srec_span, len = tp_len(tpat(trk));
    char t[16];
    if (!ui.srec_down || !span || !len || ui.srec_trk != trk || ui.srec_pat != cur_pat(trk) ||
        ui.cursor != (ui.srec_origin + span - 1) % len)
        return 0;
    if (span < len) {
        undo_keep();
        pstw(tpat(trk), ui.srec_origin)->len = (uint8_t)step_len_code((int)++span * 4);
        step_rec_move(1);
        ui.srec_span = (uint16_t)span;
        mark_dirty();
    }
    s_num_s(t, span, T(_steps));
    say(T(TIE), t);
    return 1;
}
static void step_rec_clear(void)                  /* REC held + OCT: the cursor's step emptied (a kit's: its sounds' own settings too) */
{
    int trk = sel_trk();
    step_t *st = pstw(tpat(trk), ui.cursor);
    undo_keep();
    if (is_drum(trk))
        for (int k = 0; k < NDRUM; k++)
            if (kit_has(st, k + 1))
                hit_sound_off(trk, cur_pat(trk), ui.cursor, k);
    memset(st, 0, sizeof *st);
    st->vel = 100;
    mark_dirty();
}
static void step_rec_key_up(void)
{
    if (ui.srec_down && !--ui.srec_down)
        step_rec_move(1);
}
static int chord_uses_pool(int trk)
{
    return !is_aux(trk) && step_player(trk, ui.chord_pat, ui.chord_anchor) == PL_RAND;
}
/* chord mode (a step held, SEQ tapped to turn it on): the keys write the chord onto chord_held's steps instead
 * of playing or picking a step (a drum track already toggles its sounds with the held step's black keys: this
 * is melodic tracks only) - on, even past the step's own release, until SEQ turns it off. A fresh group of keys
 * (none of this chord's still down) replaces the notes the steps held (not their length, tricks, nudge or
 * locks: this edits an existing step, unlike step record's brand-new one); held together, they all land on it */
static void step_chord_key(int v)
{
    int trk = sel_trk();
    if (!is_seqt(trk) || is_drum(trk) || v <= 0 || v > 127)
        return;
    undo_pat(trk, ui.chord_pat % NPATT, UNDO_RUN_MS);
    for (int i = 0; i < 16; i++)
        if (ui.chord_held >> i & 1u) {
            step_t *st = chord_step(trk, i);
            if (!ui.chord_down)
                st->notes = 0;
            if (!st->vel)
                st->vel = 100;
            step_add_note(st, v, step_most(trk));
        }
    ui.chord_down++;
    ui.held_used = 1;
    mark_dirty();
}
static void step_chord_key_up(void)
{
    if (ui.chord_down)
        ui.chord_down--;
}

/* the random pool picker's key: a pitch class of the current pattern's pool (pattern.h LANE_POOL) */
static void pool_toggle(int trk, int pat, int pc)
{
    uint16_t m;
    if (!is_seqt(trk) || is_drum(trk))
        return;
    m = lane_pool_get(pats.lane, trk, pat) ^ (uint16_t)(1u << pc);
    undo_pat(trk, pat, UNDO_RUN_MS);
    if (lane_pool_set(pats.lane, trk, pat, m) < 0)
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
    else
        mark_dirty();
}

/* ------------------------------------------------------------- keys --- */
static void chord_add(int note)
{
    for (int i = 0; i < ui.nchord; i++)
        if (ui.chord[i] == note)
            return;
    if (ui.nchord < SNOTES)
        ui.chord[ui.nchord++] = (uint8_t)note;
}
static void chord_remember(int note)   /* the key's note into the chord down, and the chord is what a step writes next */
{
    chord_add(note);
    for (int i = 0; i < ui.nchord; i++)
        ui.rem[i] = ui.chord[i];
    ui.nrem = ui.nchord;
}
static void chord_del(int note)
{
    for (int i = 0; i < ui.nchord; i++)
        if (ui.chord[i] == note) {
            for (int j = i; j + 1 < ui.nchord; j++)
                ui.chord[j] = ui.chord[j + 1];
            ui.nchord--;
            return;
        }
}
/* the throws on the keys (Throws, the THROW track): the lower octave the drums', the upper the melodic tracks'. White
 * 16 throws at both: held, for the throws under the hand (one held already gets the other group too); tapped, until it
 * is tapped again. ui.px_held: the keys down, as their throws' bits */
static uint32_t px_both(uint32_t m) { return ui.px_mode & (PXB_ON | PXB_HELD) ? m | (m & 0xFFFu) << 16 | m >> 16 : m; }
static void punch_sync(uint32_t was)             /* the keys' throws from WAS to what is held now (a latched one stays) */
{
    const uint32_t now = px_both(ui.px_held), d = (was ^ now) & ~ui.punch_latched;
    for (int fx = 0; fx < 32; fx++)
        if (d >> fx & 1u)
            engine_punch(fx, now >> fx & 1u, -1);
}
static void punch_fx(int fx, int on);
static void punch_key(int k, int on)
{
    const uint32_t was = px_both(ui.px_held);
    if (k == PXB_KEY) {
        if (on) {
            ui.px_mode = (uint8_t)((ui.px_mode & PXB_ON) | PXB_HELD | (ui.px_held ? PXB_USED : 0));
            ui.px_ms = plat_ms();
        } else {
            if (!(ui.px_mode & PXB_USED) && plat_ms() - ui.px_ms < 400u) {
                ui.px_mode ^= PXB_ON;
                say(T(BOTH_GROUPS), ui.px_mode & PXB_ON ? T(on) : T(off));
            }
            ui.px_mode &= PXB_ON;
        }
        punch_sync(was);
        return;
    }
    punch_fx(punch_of_key(k), on);
}
static void punch_fx(int fx, int on)             /* a throw's key, or its note from MIDI in (midicc.c): down or up */
{
    const uint32_t was = px_both(ui.px_held);
    if (fx < 0)
        return;
    if (!on) {
        ui.px_held &= ~(1u << fx);
        punch_sync(was);
        return;
    }
    ui.rem_fx = (uint8_t)(fx + 1);
    ui.px_mode |= ui.px_mode & PXB_HELD ? PXB_USED : 0;
    if (proj.trk[AUX_PUNCH].par[TP_E1]) {            /* latch: a press starts it, the next ends it (both groups': one of
                                                      * them off yet, both on) */
        const uint32_t m = px_both(1u << fx), off = (ui.punch_latched & m) == m;
        for (int i = 0; i < 32; i++)
            if (m >> i & 1u && (ui.punch_latched >> i & 1u) == off)
                engine_punch(i, !off, -1);
        ui.punch_latched = off ? ui.punch_latched & ~m : ui.punch_latched | m;
        return;
    }
    ui.px_held |= 1u << fx;
    punch_sync(was);
}
/* a song slot inserted at (added) or deleted from AT while the song plays: the slot playing keeps playing (a deleted
 * one: the slot now in its place comes at the bar line, for all its bars; bar_end stays put while song_rep > 1) */
static void song_edited(int at, int added)
{
    const song_t *sg = &pats.song;
    if (!seq.song_on || !playing())
        return;
    if (seq.cl_on && (added ? at <= seq.cl_slot : at < seq.cl_slot))   /* (a loop of a change: the same slot's) */
        seq.cl_slot = (uint8_t)(seq.cl_slot + (added ? 1 : -1));
    if (added ? at <= seq.song_pos : at < seq.song_pos)
        seq.song_pos = (uint8_t)(seq.song_pos + (added ? 1 : -1));
    else if (!added && at == seq.song_pos && at < sg->len)
        seq.song_rep = (uint8_t)((sg->slot[at].rep ? sg->slot[at].rep : 1) + 1);
}
/* a scene: stopped, at once; playing, cued (SCENE_BAR / SCENE_END; the scene playing while another waits:
 * the cue is off) */
static void scene_go(int n, int when)
{
    int cur = cur_scene();
    char t[16];
    if (!pats.scene[n].used) {
        undo_arr();
        pats.scene[n] = pats.scene[cur];
        pats.scene[n].used = 1;
        pats.scene_mod[n] = 0;                   /* (a new scene's MOD: none, "-") */
        mark_dirty();
        s_num(t, "S", (uint32_t)n + 1u);
        say_bs(S_NEW_SCENE, t);
    }
    engine_scene(n, playing() ? when : SCENE_NOW);
    proj.scene = (uint8_t)n;
}
static int scene_when(void)                      /* SWITCH SCENES AT (PRESETS too: #54) */
{
    return SCENE_AT[scene_at()];
}
static int scene_aim(void) { return seq.cue < NSCENE ? seq.cue : cur_scene(); }   /* the knob steps from the cue */
static int scene_next(int d)                     /* PRESETS (HOME held anywhere, Arrange alone): the next scene in use
                                                  * from the cue, round; it makes none (a white key does: #28) */
{
    int n = scene_aim();
    for (int i = 0; i < NSCENE; i++) {
        n = ((n + d) % NSCENE + NSCENE) % NSCENE;
        if (pats.scene[n].used)
            break;
    }
    return n;
}
static void scene_key(int k, int w, int when)    /* a white key on Arrange; again while its scene waits: now */
{
    char t[8];
    ui.kmode[k] = KM_SCENE;
    ui.knote[k] = (uint8_t)w;
    ui.scene_from = (uint8_t)cur_scene();        /* (a long hold asks to clear it: scene_hold) */
    ui.scene_made = (uint8_t)!pats.scene[w].used;
    if (playing() && seq.cue == w && w != cur_scene())
        when = SCENE_NOW;
    else if (playing() && w != cur_scene()) {
        s_num(t, "S", (uint32_t)w + 1u);
        { char wb[TXT_MAX]; sp_msg(t, txt(TXT(scene_at_name(when)), wb), 0); }
    }
    scene_go(w, when);
}
/* a scene's key held to clear it: what its press did is taken back first, so the scene playing stays while LOOM-8
 * asks (a cue withdrawn; a scene the press made, a copy, empty again and the one before it back). 1: nothing to ask */
static int scene_hold(int w)
{
    int from = ui.scene_from;
    char t[8];
    if (seq.cue == w)
        engine_scene(cur_scene(), SCENE_BAR);    /* (the scene playing again: the cue is off) */
    if (!ui.scene_made)
        return 0;
    if (cur_scene() == w && from < NSCENE && from != w) {
        engine_scene(from, SCENE_NOW);           /* (a copy of it: nothing changes to the ear) */
        proj.scene = (uint8_t)from;
    }
    pats.scene[w].used = 0;
    s_num(t, "S", (uint32_t)w + 1u);
    say(T(EMPTY), t);
    return 1;
}
static void track_select(int t)
{
    const int was_mod = mod_sel(), was_thr = proj.trk_sel == AUX_PUNCH, on_edit = page_group(ui.page) == G_EDIT;
    if (t != AUX_MOD)
        t = (t % NALLTRK + NALLTRK) % NALLTRK;
    if (t == proj.trk_sel)
        return;
    engine_keys_off(sel_trk());
    ui.sl_keys = 0;
    ui.nchord = 0;
    ui.held = 0;
    ui.trickpg = 0;
    ui.lockpg = 0;
    ui.chordmode = 0;
    proj.trk_sel = (uint8_t)t;
    if (!is_aux(t))
        ui.last_inst = (uint8_t)t;
    if (t == AUX_MOD)                            /* LEARN stays armed off the MOD track (a knob on another track's page,
                                                  * #105); back on it with none turned, it ends */
        ui.mod_learn = 0;
    if (t == AUX_MOD) {                          /* the MOD track: its page (Arrange, Song and GLO's stay) */
        int b = PAGE_BTN[page_group(ui.page)].btn;
        if (b != B_HOME && b != B_GLO && ui.page != P_MOD) {
            ui.mod_from = ui.page;
            ui.page = P_MOD;
        }
    } else {                                     /* a track with fewer pages: back to the button's first */
        int g;
        if (was_mod && ui.page == P_MOD)         /* off the MOD track: the page it was reached from (#54: LFO, past
                                                  * MOD with ALGORITHM, came out on Steps) */
            ui.page = ui.mod_from > P_SONG && ui.mod_from != P_MOD ? ui.mod_from : P_STEPS;
        if ((ui.page == P_THROWS || ui.page == P_NOFX) && ui.alg_from)   /* the last track had no such page: the one turned from (#129) */
            ui.page = ui.alg_from;
        else if (was_thr && ui.page == P_THROWS && ui.thr_edit)   /* off the THROW track: EDIT's pages again */
            ui.page = P_ENGINE;
        ui.alg_from = 0;
        if (t == AUX_PUNCH)
            ui.thr_edit = (uint8_t)on_edit;
        g = page_group(ui.page);
        if (grp_index(ui.page) < 0) {
            const uint8_t pg = (uint8_t)grp_page(g, 0);
            if (pg == P_THROWS || pg == P_NOFX)
                ui.alg_from = ui.page;
            ui.page = pg;
        }
    }
    ui.touched = -1;
    if (ui.bar != ui.bar_cut)                    /* the bar shown inside the new track's pattern: past its end, a tap
                                                 * wrote a step there and made it longer, unasked (a tester's T2 grew
                                                 * to 32 from T1's bar 2, 2026-12-04). The bar chosen is kept, so a
                                                 * longer track further on shows it again (bar 2 of T3 and T5, past a
                                                 * 16-step T4); moved on the shorter one, the bar moved there counts */
        ui.bar_want = ui.bar;
    ui.bar_cut = 0xFF;
    ui.bar = ui.bar_want;
    if (is_seqt(t) && ui.bar * 16 >= tp_len(tpat(t)))
        ui.bar = ui.bar_cut = (uint8_t)((tp_len(tpat(t)) - 1) / 16);
    if (ui.rec_armed)
        step_rec_start();
    if (ui.dsound >= DL_NSOUND)
        ui.dsound = 0;
}
/* ALGORITHM (and PRESETS on Mix) through the tracks the page has: Mix its strips (T1-T8, FX 1, FX 2), every other
 * page the tracks that play (T1-T8, the conductor, the throws, the weave) */
static void track_step(int e)
{
    static const uint8_t MIXT[10] = {0, 1, 2, 3, 4, 5, 6, 7, AUX_FX1, AUX_FX2};
    static const uint8_t SEQT[12] = {0, 1, 2, 3, 4, 5, 6, 7, AUX_BRAIN, AUX_PUNCH, AUX_WEAVE, AUX_MOD};
    const uint8_t *L = ui.page == P_MIX ? MIXT : SEQT;
    int N = ui.page == P_MIX ? 10 : 12, cur = mod_sel() && ui.page != P_MIX ? AUX_MOD : sel_trk(), i, d = e > 0 ? 1 : -1,
        n = e > 0 ? e : -e;
    if (ui.page == P_MOD && mod_sel()) {         /* the MOD page: ALGORITHM through its lanes, then on to the tracks */
        uint8_t ix[NMODL];
        int nl = mod_lanes_now(ix), at = ui.mod_lane < nl ? ui.mod_lane : nl - 1;
        if (nl && at + d >= 0 && at + d < nl) {
            char t[24], a[8];
            ui.mod_lane = (uint8_t)(at + d);
            mod_tgt_name(lane_mod_tgt(&pats.lane[ix[ui.mod_lane]]), pats.lane[ix[ui.mod_lane]].param, t);
            s_num(a, T(LANE_), (uint32_t)ui.mod_lane + 1u);
            say(a, t);
            return;
        }
    }
    for (i = 0; i < N && L[i] != cur; i++)
        ;
    if (i == N) {                                /* (not in the list: from where it would sit) */
        for (i = 0; i < N && L[i] < cur; i++)
            ;
        if (d > 0)
            n--;
    }
    i = ((i + d * n) % N + N) % N;
    if (L[i] == AUX_WEAVE && ui.page == P_ARRANGE)   /* (Arrange has no WEAVE row: past it) */
        i = ((i + d) % N + N) % N;
    if (L[i] == AUX_MOD && page_group(ui.page) == G_GLO)   /* (nor GLO's pages anything of MOD's: its keys play T1 there) */
        i = ((i + d) % N + N) % N;
    if (L[i] == AUX_MOD)
        ui.mod_lane = (uint8_t)(d > 0 ? 0 : NMODL - 1);   /* (its first lane from below, its last from above) */
    track_select(L[i]);
}
static void solo_begin(int trk) { ui.solo |= (uint16_t)(1u << trk); }   /* a track joins the solo (Mix: the others
                                                  * muted at the mixer while it lasts, mix_send) */
static void solo_end(void)
{
    ui.solo_lat = 0;
    ui.solo = 0;
}
/* the keys as a keyboard for the selected track (the play pages; Steps with SEQ held or while recording): they
 * play it and set what a step press writes; step record writes the cursor step */
static void weave_key(int k, int on);           /* (below: the weave) */
/* a sound page's own button held on its pages (EDIT on Engine...): the keys play, and ALGORITHM turns EDIT's engine */
static int page_btn_held(int b)
{
    return (ui.btn >> b & 1u) && PAGE_BTN[page_group(ui.page)].btn == b;
}
static int tk_take(int k, int trk, int note);   /* (below: the keys on time) */
static uint8_t pad_key;      /* key_down's press is a MIDI pad's (pads_in): a step, in free play too */
static int free_keys(void)   /* free play on Steps, SEQ not held and not recording: the keys a keyboard */
{
    return ui.freeplay && !pad_key && ui.page == P_STEPS && !is_aux(sel_trk()) && !(ui.btn >> B_SEQ & 1u) && !ui.rec_armed &&
           !seq.rec && !seq.rec_wait;
}
static void keyboard_down(int k)
{
    int trk = sel_trk(), b = ordinal(BLACK_K, 11, k), srec = ui.rec_armed && !playing();
    if (trk == AUX_BRAIN) {
        ui.kmode[k] = KM_BRAIN;
        ui.knote[k] = (uint8_t)key_note(k);
        engine_brain_key(key_note(k), 1);
        chord_remember(key_note(k));
        if (srec)
            step_rec_key(key_note(k));
        return;
    }
    if (trk == AUX_WEAVE) {                      /* the WEAVE track: white keys 1-10 weave T1-T8, COND, THROW */
        ui.kmode[k] = KM_WEAVE;
        weave_key(k, 1);
        return;
    }
    if (trk == AUX_PUNCH) {
        ui.kmode[k] = KM_PUNCH;
        punch_key(k, 1);
        if (srec) {                              /* (both groups': the other's too, on the step the keys write; white 16
                                                  * pressed after them, theirs) */
            const uint32_t m = px_both(k == PXB_KEY ? ui.px_held : punch_of_key(k) >= 0 ? 1u << punch_of_key(k) : 0);
            int down = ui.srec_down + (k != PXB_KEY);
            for (int i = 0; i < 32; i++)
                if (m >> i & 1u)
                    step_rec_key(i + 1);
            if (m)
                ui.srec_down = (uint8_t)down;    /* (the keys down, not the throws) */
        }
        return;
    }
    if (is_aux(trk))
        trk = inst_trk();                        /* FX tracks: the keys audition the instrument selected last */
    if (b >= 0 && is_drum(trk) && (ui.btn >> B_SEQ & 1u) && !srec && !seq.rec && !seq.rec_wait && !steps_page(ui.page)) {
        ui.kmode[k] = KM_IDLE;                   /* a kit's page, SEQ held: a black key picks the key it edits without a
                                                  * sound (as on Steps; alone it picks and plays it, playing too) */
        ui.btn_used |= 1u << B_SEQ;              /* (SEQ's release then stays on this page) */
        ui.dsound = (uint8_t)(key_sound(k) - 1);
        say(T(KEY), nm_at(DL_SOUND_NAME, ui.dsound));
        return;
    }
    {
        int note = is_drum(trk) ? key_sound(k) : key_note(k);
        ui.kmode[k] = KM_PLAY;
        ui.knote[k] = (uint8_t)note;
        if (!tk_take(k, trk, note))              /* (the tick played it at its press: app_tick) */
            engine_key(trk, note, 1, 127);
        chord_add(note);
        if (is_drum(trk)) {                      /* a drum key: its sound is the one shown (Steps with SEQ held; a
                                                  * black key on the sound pages picks the key the knobs edit) */
            if ((steps_page(ui.page) || b >= 0) && ui.dsound != note - 1) {   /* (a black key on a kit's page picks
                                                  * the key it edits and plays it, playing too: as on Steps, 2026-12-04) */
                ui.dsound = (uint8_t)(note - 1);
                if (!steps_page(ui.page) || !playing())
                    say(T(KEY), nm_at(DL_SOUND_NAME, ui.dsound));
            }
        } else if (!is_aux(sel_trk())) {
            chord_remember(note);
            if (ui.page == P_EUC && eu_get(trk, EU_PULSES))   /* (Euclid's note: the key played on its page) */
                eu_put(trk, EU_NOTE, note);
        }
        if (srec && !is_aux(sel_trk()))
            step_rec_key(note);
        else if (sl_page() && !lst.open && !(ui.btn >> B_SEQ & 1u)) {   /* Slices: its slice is selected (sl_tick) */
            ui.sl_keys |= 1u << k;
            ui.sl_new = (uint8_t)(k + 1);
        }
    }
}
/* PAT LEN: HOME uses raw detents throughout; the ordinary (accelerated) turn keeps bar snapping above 64. */
static int len_turn(int n, int e, int clicks)
{
    if (home_held())
        return clampi(n + clicks, 1, NSTEP);
    const int b = (int)seq_bar_six(&pats);
    for (; e > 0; e--)
        n += n >= 64 ? b - n % b : 1;
    for (; e < 0; e++)
        n -= n > 64 ? (n % b ? n % b : b) : 1;
    return clampi(n, 1, NSTEP);
}
/* the last bar OCT reaches: the first four bars always, else one past the pattern's (to write one more), 16 at most */
static int bar_last(void)
{
    if (!is_seqt(sel_trk()))
        return NBAR - 1;                         /* (the WEAVE track: 64 steps) */
    int n = (tp_len(tpat(sel_trk())) + 15) / 16;
    return n < NBAR ? NBAR - 1 : n < NSTEP / 16 ? n : NSTEP / 16 - 1;
}
static __attribute__((noinline)) void ask_b(int16_t off, void (*yes)(void))
{
    bpe_cat_n(ui.ask_q, off, sizeof ui.ask_q);
    ui.ask = 1;
    ui.ask_yes = yes;
    ui.ask_no = 0;
    ui.msg_until = plat_ms();
}
static void ask_end(int yes);
static void act_clear_scene(void);
static void act_save_slot(int slot);
static void weave_set(int t, int from, int pat, int rule);   /* (below: the weave) */
static void pattern_octave(int t, int d);          /* (below) */
/* ---- the keys on time: the 1 kHz tick (app_tick, the timer interrupt, nested in the render) reads them and plays a
 * key's note the moment it goes down, so a late render (the main loop waiting for it: a busy scene) never delays the
 * keys' sound or where live recording puts them (seq_key, in the render, takes the note as it drains it). The main loop
 * says a frame ahead what each key would play (tk_route: key_plays, key_down's order and conditions); it reads the keys
 * as the tick saw them (tk_keys), so it finds each press already played (tk_on) and does the rest (the chord, the
 * display, the reader). A press it routes elsewhere after all has its note taken back (tk_settle: tk_miss, which the
 * host's scenarios keep at 0). Step record while stopped stays the main loop's (a tap must never be missed there). */
#define TK_PACK(t, n) ((uint16_t)(((unsigned)(t) << 8 | (unsigned)(n)) + 1u))
static volatile uint16_t tk_route[NKEYS];   /* (main loop -> tick) what each key's press plays now, packed; 0 none */
static volatile uint16_t tk_on[NKEYS];      /* (tick -> main loop) what the tick played at the key's last press; 0 none */
static volatile uint32_t tk_keys;           /* (tick -> main loop) the keys down, as the tick last read them */
static uint32_t tk_mine;                    /* (main loop) the keys held whose note the tick plays (KM_PLAY's) */
static uint32_t tk_miss, tk_fast;           /* (host) presses the tick played wrongly / played at once */
static int key_plays(int k, int *tr, int *nt);
void app_tick(void)
{
    static uint32_t was;
    uint32_t now = plat_keys(), ch = now ^ was;
    was = now;
    for (int k = 0; ch; k++, ch >>= 1) {
        uint16_t r;
        if (!(ch & 1u))
            continue;
        if (now >> k & 1u) {                     /* down: its note now, if it plays one */
            r = tk_route[k];
            tk_on[k] = r;
            if (r)
                engine_key((r - 1u) >> 8, (r - 1u) & 0xFFu, 1, 127);
        } else if ((r = tk_on[k]) != 0)          /* up: what it played, off */
            engine_key((r - 1u) >> 8, (r - 1u) & 0xFFu, 0, 0);
    }
    tk_keys = now;                               /* (after: the main loop never sees a press the tick has not) */
}
/* keyboard_down's own note: the tick's if it played exactly this one (the main loop then sends nothing) */
static int tk_take(int k, int trk, int note)
{
    if (tk_on[k] != TK_PACK(trk, note))
        return 0;
    tk_mine |= 1u << k;
    tk_fast++;
    return 1;
}
/* after key_down: a note the tick played that the press did not turn out to play, taken back */
static void tk_settle(int k)
{
    uint16_t r = tk_on[k];
    if (!r || (tk_mine >> k & 1u))
        return;
    tk_on[k] = 0;                                /* (its release then sends nothing) */
    engine_key((r - 1u) >> 8, (r - 1u) & 0xFFu, 0, 0);
    tk_miss++;
}
/* every key's prediction, for the tick (the main loop, after its input) */
static void tk_predict(void)
{
    for (int k = 0; k < NKEYS; k++) {
        int t, n;
        tk_route[k] = key_plays(k, &t, &n) ? TK_PACK(t, n) : 0;
    }
}
/* Mix's keys, on Mix or with GLO held: 1 when k is one of them (FX 1 and 2's on Mix alone; the track
 * is picked on Mix with GLO up) */
static int mix_key(int k, int b, int w)
{
    static const uint8_t T[11] = {0, 1, 2, 3, 4, 5, 6, 7, AUX_FX1, AUX_FX2, 0xFF};
    const int on_mix = ui.page == P_MIX, kh = mix_kit_hold();
    if (b >= 0) {
        if (T[b] == 0xFF || (!on_mix && T[b] >= NTRK))
            return on_mix;
        ui.kmode[k] = KM_SOLO;                   /* a tap mutes its audio, a hold solos it (holds()); FX 1 and 2:
                                                  * picked only (no mute) */
        ui.knote[k] = T[b];
        if (on_mix && !(T[b] < NTRK && (ui.btn >> B_GLO & 1u)))   /* (GLO held: the knobs stay on their track) */
            track_select(T[b]);
        if (T[b] < NTRK && home_held()) {         /* HOME held: its solo on or off (it stays: SOLO; several: together) */
            ui.kmode[k] = KM_IDLE;
            ui.btn_used |= 1u << B_HOME;          /* (HOME's own release: nothing) */
            ui.solo ^= (uint16_t)(1u << T[b]);
            ui.solo_lat = ui.solo;
            if (ui.solo >> T[b] & 1u)
                say(T(SOLO), nm_at(TRACK_NAME, T[b]));
            else
                say_b(S_SOLO_OFF);
            return 1;
        }
        if (T[b] < NTRK && (ui.btn >> B_SEL & 1u)) {   /* SEL held: wet only (again: on), at once */
            ui.kmode[k] = KM_IDLE;
            ui.solo_tap_trk = 0xFF;
            mix_put(T[b], proj.mixm[T[b]] == MIX_WET ? MIX_ON : MIX_WET);
            mix_say(T[b]);
        }
        return 1;
    }
    if (w >= 0 && kh >= 0) {                     /* a kit's black key held: white keys 1-11 its keys' audio */
        const int t = ui.knote[kh] & 0x7F;
        ui.knote[kh] |= 0x80;                    /* (its release then leaves the track as it is, and no solo) */
        if ((ui.solo & ~ui.solo_lat) >> t & 1u)
            ui.solo &= (uint16_t)~(1u << t);
        if (w < NDRUM)
            mix_sound(t, w);
        return 1;
    }
    return 0;
}
static __attribute__((noinline)) void toggle_mute(int b)
{
    set_mute(b, !(seq.mute >> b & 1u));
    const uint16_t verb = seq.mute >> b & 1u ? S_MUTED : S_UNMUTED;
    if (b == MOD_BIT)
        say_bb(verb, S_MOD);
    else
        say_bs(verb, nm_at(TRACK_NAME, b));
}
static __attribute__((noinline)) void mix_toggle_mute(int b)
{
    mix_put(b, proj.mixm[b] == MIX_ON ? MIX_MUTE : MIX_ON);
    mix_say(b);
}
static __attribute__((noinline)) void step_hold_add(int k, int w)
{
    ui.kmode[k] = KM_STEP;
    ui.touched = -1;
    if (!ui.held) {
        ui.held_first = (uint8_t)w;
        ui.held_used = 0;
        ui.held_multi = 0;
    } else
        ui.held_multi = 1;
    ui.held |= (uint16_t)(1u << w);
}
static __attribute__((noinline)) void held_first_fix(void)
{
    for (int i = 0; ui.held && i < 16; i++)
        if (ui.held >> i & 1u) {
            ui.held_first = (uint8_t)i;
            break;
        }
}
static void key_down(int k)
{
    int trk = sel_trk(), w = ordinal(WHITE_K, 16, k), b = ordinal(BLACK_K, 11, k), p = ui.page;
    ui.kmode[k] = KM_NONE;
    ui.sl_keys &= ~(1u << k);
    ui.key_t[k] = plat_ms();
    if (ui.sel_steps && w >= 0) {
        if (ui.sel_lock_pat != PAT_NONE && (ui.sel_steps >> w & 1u)) {
            ui.sel_released &= (uint16_t)~(1u << w);
            ui.kmode[k] = KM_STEP;
        }
        return;
    }
    if (ui.ask) {
        if (ui.ask_yes == act_clear_scene && w >= 0)   /* CLEAR SCENE?: a scene's key (that one again too) is no */
            ask_end(0);
        return;
    }
    if (ui.btn >> B_SAVE & 1u) {
        ui.kmode[k] = KM_SAVE;
        ui.knote[k] = (uint8_t)(w < 0 ? 255 : w);
        return;
    }
    if (ui.btn >> B_GLO & 1u) {                  /* GLO held: Mix's keys from any page, the page and the track kept (#71);
                                                  * the others nothing: no sound, no step */
        mix_key(k, b, w);
        return;
    }
    if (lst.open) {                              /* (the keys play under a list: a preset auditioned as it is picked) */
        keyboard_down(k);
        return;
    }
    if (home_held()) {                           /* (HOME shifts the knobs and buttons, not the keys; on Mix, HOME +
                                                  * a black key solos: mix_key) */
        if (p == P_MIX && b >= 0)
            mix_key(k, b, w);
        return;
    }
    if (p == P_GLFO && w >= 0 && w < NDRUM + 1) {   /* the shared LFO on a kit: white keys 1-11 its sound, 12 every one */
        set_tp(AUX_BRAIN, TP_P1, w == NDRUM ? 0 : w + 1);
        say_bs(S_KIT_SOUND, w == NDRUM ? T(all) : nm_at(DL_SOUND_NAME, w));
        return;
    }
    if (p == P_GLFO && b >= 0 && b < NTRK) {     /* the shared LFO: black keys 1-8 the tracks it moves */
        int q = b < 4 ? TP_LX : TP_LX2, bit = 1 << (b & 3);
        uint8_t v = proj.trk[AUX_BRAIN].par[q];
        set_tp(AUX_BRAIN, q, (v & 15) ^ bit);
        say_bs(proj.trk[AUX_BRAIN].par[q] & bit ? S_LFO_ON : S_LFO_OFF_2, nm_at(TRACK_NAME, b));
        return;
    }
    if (p == P_ARRANGE || p == P_SONG) {
        if (w >= 0) {
            if (p == P_SONG) {
                song_t *sg = &pats.song;
                int at = ui.name_slot < sg->len ? ui.name_slot + 1 : sg->len;   /* after the slot picked (or at the end) */
                if (sg->len >= NSONG) {
                    say_no_bb(S_SONG_FULL, S_N_64_SLOTS_AT_MOST);
                    return;
                }
                undo_arr();
                for (int i = sg->len; i > at; i--)
                    sg->slot[i] = sg->slot[i - 1];
                sg->slot[at].scene = (uint8_t)(ui.scene_pg * 16 + w);
                sg->slot[at].rep = at ? sg->slot[at - 1].rep : SONG_REP_DEF;   /* the slot before's bars (the first: 4) */
                sg->slot[at].rise = 0;
                slot_tail_set(&sg->slot[at], 0);
                sg->len++;
                song_edited(at, 1);
                ui.name_slot = (uint8_t)at;              /* the knobs on the slot just added: its bars next */
                mark_dirty();
                {
                    char t[16];
                    s_num(t, "S", (uint32_t)sg->slot[at].scene + 1u);
                    say_bs(S_INSERTED, t);
                }
                return;
            }
            {
                int kh = kit_mute_hold();
                if (p == P_ARRANGE && kh >= 0) {   /* a kit's black key held: white keys 1-11 its sounds' mutes */
                    ui.knote[kh] |= 0x80;            /* (its release then leaves the track as it is) */
                    if (w < NDRUM)
                        kit_sound_mute(ui.knote[kh] & 0x7F, w);
                    return;
                }
            }
            scene_key(k, ui.scene_pg * 16 + w, scene_when());
        } else if (b >= 0 && b < NSEQT) {
            ui.kmode[k] = KM_MUTE;
            ui.knote[k] = (uint8_t)b;
            if (!is_drum(b))                        /* a kit: muted when let go, unless its sounds were (kit_mute_hold) */
                toggle_mute(b);
        } else if (b == MOD_BIT && p == P_ARRANGE)   /* black key 11: the MOD track (its lanes freeze where they are) */
            toggle_mute(MOD_BIT);
        return;
    }
    if (p == P_MOD) {                            /* the MOD page: white keys its steps (held: KNOB 4 their value) */
        if (w >= 0)
            step_hold_add(k, w);
        return;
    }
    if (steps_page(p) && trk == AUX_WEAVE) {      /* WEAVE's steps: a tap adds the tracks last woven, again clears;
                                                  * held: black keys 1-10 its tracks, a later white key its end */
        wvpat_t *wp = &pats.weave[pats.scene[cur_scene()].weave % NPATT];
        if (w >= 0 && ui.wv_step >= WV_NSTEP) {
            ui.kmode[k] = KM_STEP;
            ui.wv_step = (uint8_t)(ui.bar % NBAR * 16 + w);
            ui.held_used = 0;
        } else if (w >= 0) {
            int s = ui.bar % NBAR * 16 + w, l = s - ui.wv_step + 1;
            ui.kmode[k] = KM_IDLE;
            if (l > 0) {
                undo_arr();
                wp->st[ui.wv_step].len = (uint8_t)(l > WV_NSTEP ? WV_NSTEP : l);
                ui.held_used = 1;
                mark_dirty();
            }
        } else if (b >= 0 && b < NSEQT && ui.wv_step < WV_NSTEP) {
            wv_step_t *st = &wp->st[ui.wv_step];
            uint32_t m = wv_mask(st) ^ 1u << b;
            undo_arr();
            ui.kmode[k] = KM_IDLE;
            st->m1 = (uint8_t)(m >> 8);
            st->m0 = (uint8_t)m;
            if (!st->len)
                st->len = 4;
            ui.held_used = 1;
            say_sb(nm_at(TRACK_NAME, b), m >> b & 1u ? S_ADDED_TO_STEP : S_REMOVED_FROM_STEP);
            mark_dirty();
        }
        return;
    }
    if (steps_page(p)) {                         /* Steps and Bar */
        if (!is_seqt(trk))
            return;
        if (free_keys()) {                       /* free play: a keyboard (SEQ held: as without it, below) */
            keyboard_down(k);
            return;
        }
        if (pat_none(trk) && (w >= 0 || (ui.btn >> B_SEQ & 1u) || ui.rec_armed || seq.rec)) {   /* "-": no steps to write */
            ui.kmode[k] = KM_IDLE;
            say_no_bb(S_NO_PATTERN, S_TURN_KNOB_1);
            return;
        }
        if (p == P_STEPS && ui.chordmode && !is_drum(trk)) {   /* chord mode: a key writes the chord */
            int note = key_note(k);
            ui.kmode[k] = KM_STEPCHORD;
            ui.knote[k] = (uint8_t)note;
            engine_key(trk, note, 1, 127);
            if (ui.chord_pool)
                pool_toggle(trk, ui.chord_pat % NPATT, note % 12);
            else
                step_chord_key(note);
            return;
        }
        if (b >= 0 && is_drum(trk) && !ui.held && (ui.btn >> B_SEQ & 1u) && !ui.rec_armed && !seq.rec && !seq.rec_wait) {
            ui.kmode[k] = KM_IDLE;               /* a kit, SEQ held: a black key picks its sound without a sound (the
                                                  * keys' other way round: below, a black key alone plays it) */
            ui.dsound = (uint8_t)b;
            say(T(SOUND), nm_at(DL_SOUND_NAME, ui.dsound));
            return;
        }
        if ((ui.btn >> B_SEQ & 1u) || ui.rec_armed || seq.rec || seq.rec_wait) {   /* a keyboard: SEQ held, recording */
            keyboard_down(k);
            return;
        }
        if (w >= 0) {
            ui.kmode[k] = KM_STEP;
            ui.touched = -1;
            if (ui.held && smv.keys) {            /* (steps moved: their keys are elsewhere) */
                ui.kmode[k] = KM_IDLE;
                return;
            }
            smv.keys = 0;
            if (ui.held) {                       /* another step: held with the others (an edit now is on them
                                                  * all). A quick tap on a later key can set the first's length. */
                int alone = !(ui.held & (ui.held - 1u));
                ui.len_key = (uint8_t)(alone && !ui.len_key && w > ui.held_first ? w + 1 : 0);
                if (ui.len_key)
                    ui.held_used = 0;            /* (what is edited from here decides it) */
                ui.held |= (uint16_t)(1u << w);
                ui.held_multi = 1;
                return;
            }
            ui.held = (uint16_t)(1u << w);
            ui.held_first = (uint8_t)w;
            ui.held_used = 0;
            ui.held_multi = 0;
            ui.held_pg = 0;
            ui.len_key = 0;
            return;
        }
        if (b >= 0 && ui.held && is_drum(trk)) {   /* the sound on the held steps, or off them (as on the first) */
            int on = !kit_has(pst(tpat(trk), step_shown(ui.held_first)), b + 1);
            undo_keep();
            for (int i = 0; i < 16; i++)
                if (ui.held >> i & 1u) {
                    step_t *st = pstw(tpat(trk), step_shown(i));
                    if (kit_has(st, b + 1) != on) {
                        kit_toggle(st, b + 1);
                        if (!on)
                            hit_sound_off(trk, cur_pat(trk), step_shown(i), b);
                    }
                }
            ui.kmode[k] = KM_STEPSOUND;
            ui.held_used = 1;
            say_sb(nm_at(DL_SOUND_NAME, b), ui.held & (ui.held - 1u) ? (on ? S_ADDED_TO_STEPS : S_REMOVED_FROM_STEPS) : on ? S_ADDED_TO_STEP : S_REMOVED_FROM_STEP);
            mark_dirty();
            return;
        }
        if (b >= 0 && is_drum(trk) && !ui.held) {   /* a drum track: pick and hear the sound, playing too (a tester
                                                  * couldn't preview while it played, 2026-12-04; SEQ held: a pick
                                                  * alone, above) */
            ui.kmode[k] = KM_SOUND;
            ui.dsound = (uint8_t)b;
            ui.knote[k] = (uint8_t)(b + 1);
            engine_key(trk, b + 1, 1, 127);
            return;
        }
        ui.kmode[k] = KM_IDLE;                   /* (the other tracks' black keys: nothing, ALGORITHM picks a track) */
        return;
    }
    if (p == P_MIX) {
        if (mix_key(k, b, w))
            return;
        keyboard_down(k);                        /* (the white keys play: the keys play wherever a page gives them no
                                                  * job of their own) */
        return;
    }
    if (p == P_WEAVE) {                          /* ARP's Weave: black keys the track woven in (again: none), white its pattern */
        ui.kmode[k] = KM_IDLE;
        if (b >= 0 && b < NSEQT)
            weave_set(trk, wv_from(trk) == b + 1 ? 0 : b + 1, -1, -1);
        else if (w >= 0 && w < NPATT)
            weave_set(trk, wv_from(trk) ? -1 : trk + 1, w, -1);
        else
            return;
        if (wv_from(trk)) {
            char t[24];
            trk_pat(t, wv_from(trk) - 1, wv_pat(trk));
            say_bs(S_WOVEN_IN, t);
        } else
            say_bs(S_WEAVE_OFF, nm_at(TRACK_NAME, trk));
        return;
    }
    if (p == P_THROWS && trk != AUX_PUNCH) {     /* the throws' page: the keys fire them (punch_key; the THROW track's
                                                  * keys, below, write steps too) */
        ui.kmode[k] = KM_PUNCH;
        punch_key(k, 1);
        return;
    }
    if (p >= P_MASTER) {                         /* (the master pages, Setup: the keys play) */
        keyboard_down(k);
        return;
    }
    if (trk == AUX_BRAIN && (p == P_PLAY || p == P_SUB) && b >= 0) {   /* Routing and Follow: black keys 1-8 choose tracks
                                                  * (the white keys play the conductor's chords, as on its first page) */
        if (b >= NTRK)
            return;
        ui.kmode[k] = KM_ROUTE;
        if (p == P_PLAY) {                       /* Routing: those that follow */
            set_tp(b, TP_BRAIN, proj.trk[b].par[TP_BRAIN] ? 0 : 1);
            say_sb(nm_at(TRACK_NAME, b), proj.trk[b].par[TP_BRAIN] ? S_FOLLOWS_CONDUCTOR : S_NOT_FOLLOWING);
        } else {                                 /* Follow: the one the chords come from (again: off) */
            int src = proj.trk[AUX_BRAIN].par[TP_E1] % 9u == (unsigned)b + 1u ? 0 : b + 1;
            set_tp(AUX_BRAIN, TP_E1, src);
            say_bs(S_FOLLOW, src ? nm_at(TRACK_NAME, b) : T(off));
        }
        return;
    }
    if (w >= 0 && kit_edit_steps()) {             /* a kit's EDIT pages: the key shown on the bar's steps. A tap toggles
                                                  * it (at the release, as on Steps); held, the knobs lock this page's
                                                  * knobs on the step (lock_knob: the key put on it if it has not) */
        step_hold_add(k, w);
        ui.len_key = 0;
        ui.lockpg = (uint8_t)(ui.page + 1);
        ui.trickpg = 0;
        return;
    }
    keyboard_down(k);
}
/* what key_down(k) would play now: 1, the track and the note, when the press goes to keyboard_down's own note (KM_PLAY).
 * key_down's order and conditions, nothing else (no side effects): the tick plays it at once (app_tick). Keep in step
 * with key_down and keyboard_down: the host counts a press predicted wrongly (tk_miss) and the scenarios expect none */
static int key_sounds(int k, int *tr, int *nt)   /* (step record too, whose notes are the main loop's; the glow: leds) */
{
    int trk = sel_trk(), w = ordinal(WHITE_K, 16, k), b = ordinal(BLACK_K, 11, k), p = ui.page;
    const int recording = (ui.btn >> B_SEQ & 1u) || ui.rec_armed || seq.rec || seq.rec_wait;
    if ((ui.sel_steps && w >= 0) || ui.ask || (ui.btn & (1u << B_SAVE | 1u << B_GLO)))   /* (GLO held: Mix's mutes, silent) */
        return 0;
    if (!lst.open) {
        if (home_held())
            return 0;
        if (p == P_GLFO && ((w >= 0 && w < NDRUM + 1) || (b >= 0 && b < NTRK)))
            return 0;
        if (p == P_ARRANGE || p == P_SONG || p == P_MOD || p == P_WEAVE || p == P_THROWS)
            return 0;
        if (steps_page(p) && trk == AUX_WEAVE)
            return 0;
        if (steps_page(p) && is_seqt(trk) && free_keys()) {
            /* (free play: keyboard_down's) */
        } else if (steps_page(p)) {
            if (!is_seqt(trk) || (p == P_STEPS && ui.chordmode && !is_drum(trk)) || !recording)
                return 0;
            if (b >= 0 && is_drum(trk) && (ui.btn >> B_SEQ & 1u) && !ui.held && !ui.rec_armed && !seq.rec &&
                !seq.rec_wait)
                return 0;                        /* (a kit, SEQ held: a black key picks its sound, silent: key_down) */
        } else if (p == P_MIX) {
            if (b >= 0 || (w >= 0 && mix_kit_hold() >= 0))
                return 0;
        } else if (p < P_MASTER) {
            if (trk == AUX_BRAIN && (p == P_PLAY || p == P_SUB))
                return 0;
            if (w >= 0 && kit_edit_steps())
                return 0;
        }
    }
    /* keyboard_down */
    if (trk == AUX_BRAIN || trk == AUX_WEAVE || trk == AUX_PUNCH)
        return 0;
    if (is_aux(trk))
        trk = inst_trk();
    if (b >= 0 && is_drum(trk) && (ui.btn >> B_SEQ & 1u) && !seq.rec && !seq.rec_wait && !steps_page(ui.page))
        return 0;                                /* (a kit's page, SEQ held: a black key picks, silent: keyboard_down) */
    *tr = trk;
    *nt = is_drum(trk) ? key_sound(k) : key_note(k);
    return 1;
}
static int key_plays(int k, int *tr, int *nt)
{
    return !(ui.rec_armed && !playing()) && key_sounds(k, tr, nt);   /* (step record: the main loop's) */
}
static void step_keys_up(uint16_t steps)
{
    ui.held &= (uint16_t)~steps;
    if (!ui.held) {
        smv.on &= smv.rot;
        ui.lockpg = ui.trickpg = 0;
        lst.open = 0;
    } else
        held_first_fix();
    ui.touched = -1;
}

static void step_sel_begin(uint16_t keys)
{
    ui.sel_steps = keys;
    ui.sel_lock_trk = (uint8_t)sel_trk();
    ui.sel_lock_pat = (uint8_t)cur_pat(sel_trk());
    ui.sel_lock_bar = ui.bar;
    ui.held_used = 1;
    ui.len_key = 0;
}

static void step_sel_end(void)
{
    if (ui.sel_released) {
        if (smv.keys) {                           /* the selected steps have moved away from their keys */
            smv.keys &= (uint16_t)~ui.sel_released;
            if (!smv.keys)
                step_keys_up(ui.held);
        } else
            step_keys_up(ui.sel_released);
    }
    ui.sel_steps = ui.sel_released = 0;
    lst.step_sel = 0;
}

static int step_sel_matches(void)
{
    const int trk = sel_trk();
    return trk == ui.sel_lock_trk && cur_pat(trk) == ui.sel_lock_pat && ui.bar == ui.sel_lock_bar && !pat_none(trk);
}

static void step_selection_discard(uint16_t keys)
{
    for (int i = 0; i < 16; i++)
        if ((keys >> i & 1u) && ui.kmode[WHITE_K[i]] == KM_STEP)
            ui.kmode[WHITE_K[i]] = KM_NONE;          /* the key's eventual release belongs to the old selection */
    smv.keys = 0;
    step_keys_up(ui.held);
}

static void step_sel_cancel(void)
{
    step_selection_discard(ui.sel_steps);
    if (lst.step_sel)
        step_sel_end();
    else {
        ui.sel_lock_pat = PAT_NONE;               /* keep consuming the gesture until SEL is released */
        ui.btn_used |= 1u << B_SEL;
    }
}

static void key_up(int k)
{
    int trk = sel_trk(), m = ui.kmode[k];
    ui.kmode[k] = KM_NONE;
    switch (m) {
    case KM_MUTE: {                               /* a kit track's black key on Arrange: its mute, if no sound was */
        int b = ui.knote[k] & 0x7F;
        if (!(ui.knote[k] & 0x80) && b < NSEQT && is_drum(b))
            toggle_mute(b);
        break;
    }
    case KM_PLAY:
        if (tk_mine >> k & 1u)                   /* (the tick sent its off at the release: app_tick) */
            tk_mine &= ~(1u << k);
        else
            engine_key(is_aux(trk) ? inst_trk() : trk, ui.knote[k], 0, 0);
        chord_del(ui.knote[k]);
        if (ui.rec_armed && !playing())
            step_rec_key_up();
        break;
    case KM_STEPCHORD:
        engine_key(trk, ui.knote[k], 0, 0);
        if (!ui.chord_pool)
            step_chord_key_up();
        break;
    case KM_STEP: {
        int w = ordinal(WHITE_K, 16, k);
        if (w < 0)
            break;
        if (ui.sel_steps >> w & 1u) {
            ui.sel_released |= (uint16_t)(1u << w);
            if (!lst.step_sel)
                ui.btn_used |= 1u << B_SEL;
            break;
        }
        if (ui.page == P_MOD) {                  /* the MOD page's step let go: a tap a value, or none */
            if (!ui.held_used && !ui.held_multi && plat_ms() - ui.key_t[k] < STEP_TAP_MS)
                mod_step_tap(w);
            ui.held &= (uint16_t)~(1u << w);
            held_first_fix();
            ui.touched = -1;
            break;
        }
        if (sel_trk() == AUX_WEAVE) {            /* WEAVE's step let go: a tap adds or clears */
            wvpat_t *wp = &pats.weave[pats.scene[cur_scene()].weave % NPATT];
            int s = ui.bar % NBAR * 16 + w;
            if (s == ui.wv_step && !ui.held_used && plat_ms() - ui.key_t[k] < STEP_TAP_MS) {
                wv_step_t *st = &wp->st[s];
                uint32_t m;
                undo_arr();
                m = wv_mask(st) ? 0u : (ui.wv_last ? ui.wv_last : 1u);
                st->m1 = (uint8_t)(m >> 8);
                st->m0 = (uint8_t)m;
                st->len = m ? 4 : 0;
                mark_dirty();
            }
            if (s == ui.wv_step)
                ui.wv_step = 0xFF;
            break;
        }
        if (smv.keys) {                           /* a step moved: its key is not where it is now */
            smv.keys &= (uint16_t)~(1u << w);
            if (!smv.keys) {
                ui.held = 0;
                ui.lockpg = ui.trickpg = 0;
                lst.open = 0;
                ui.touched = -1;
                smv.on &= smv.rot;               /* (ROTATE's goes on) */
            }
            break;
        }
        if (ui.len_key && (w == ui.len_key - 1 || w == ui.held_first)) {
            if (step_length_pending())
                step_length_to(ui.len_key - 1);
            ui.held_used = 1;
            ui.len_key = 0;
        }
        if (!ui.held_used && !ui.held_multi && plat_ms() - ui.key_t[k] < STEP_TAP_MS)
            step_toggle(w);                      /* a tap; a longer hold only looked at the step */
        step_keys_up((uint16_t)(1u << w));         /* chord mode stays on after the step's own release */
        break;
    }
    case KM_WEAVE:
        weave_key(k, 0);
        break;
    case KM_PUNCH:
        punch_key(k, 0);
        if (ui.rec_armed && !playing() && trk == AUX_PUNCH && !home_held() && k != PXB_KEY)
            step_rec_key_up();
        break;
    case KM_BRAIN:
        engine_brain_key(ui.knote[k], 0);
        chord_del(ui.knote[k]);
        if (ui.rec_armed && !playing())
            step_rec_key_up();
        break;
    case KM_SOUND:
        engine_key(trk, ui.knote[k], 0, 0);
        break;
    case KM_SOLO: {                               /* Mix: a track's black key (the mixer's: audio): a press mutes it,
                                                  * or ends a solo (HOME + black key solos: mix_key) */
        int b = ui.knote[k];
        if (b >= NTRK)                            /* (FX 1 and 2, or a kit's keys were muted while it was held) */
            break;
        if (ui.solo) {
            solo_end();
            say_b(S_SOLO_OFF);
        } else
            mix_toggle_mute(b);
        break;
    }
    default:
        break;
    }
}

/* --------------------------------------------------------- buttons --- */
static void list_open(void);
static lens_t met_lens;                          /* TIME SIGNATURE: every pattern's length as the list opened, and */
static uint8_t met_from = 0xFF;                  /* the signature then (0xFF: not changed since) */
#if LOOM_CARD
static void fb_enter(void);
static void fb_back(void);
#endif
static void bt_audio_set(int on);
static void bt_midi_set(int on);
static void list_sel(void);
static void list_back(void);
static int save_project(int slot);
static void save_user_preset(int slot);
static void page_button(int b)
{
    if (mod_sel() && (b == B_SEQ || b == B_EDIT)) {   /* the MOD track: its one page (no sound to edit); leaving it
                                                       * with ALGORITHM, the button's page */
        ui.mod_from = b == B_EDIT ? P_ENGINE : P_STEPS;
        ui.page = P_MOD;
        ui.touched = -1;
        ui.held = 0;
        return;
    }
    if (b == B_SEQ && ui.page == P_STEPS && !ui.held && is_seqt(sel_trk()) && !is_aux(sel_trk())) {
        ui.freeplay = (uint8_t)!ui.freeplay;     /* free play: the keys play, the steps stay shown (SEQ blinks) */
        say_bb(S_FREE_PLAY, ui.freeplay ? S_ON_2 : S_OFF);
        return;
    }
    if (mod_sel() && (b == B_ENV || b == B_FX || b == B_LFO || b == B_ARP))
        track_select(ui.last_inst);              /* (as the conductor's: the track played last) */
    if (b != B_GLO && is_fx(sel_trk()) && !mod_sel())   /* (FX 1 and FX 2 are Mix's strips: elsewhere the instrument
                                                       * again) */
        track_select(ui.last_inst);
    if (is_aux(sel_trk()) && (b == B_ENV || b == B_LFO || (b == B_ARP && sel_trk() == AUX_WEAVE)))
        track_select(ui.last_inst);              /* (the conductor, the throws, WEAVE have no such page: the track
                                                  * played last, as Mix's FX strips do; each track's weave is its ARP's) */
    if (b == B_ENV && is_midi(sel_trk()))
        say_no_bb(S_NO_ENVELOPE, S_ON_A_MIDI_TRACK);
    for (uint32_t i = 0; i < NPAGE_BTN; i++)
        if (PAGE_BTN[i].btn == b) {
            const int on = page_group(ui.page) == (int)i, last = ui.pg_last[i & 7u];
            ui.alg_from = 0;                         /* (Throws, if it comes, by hand: ALGORITHM stays on it) */
            if (sel_trk() == AUX_PUNCH)
                ui.thr_edit = b == B_EDIT;
            if (b != B_HOME && !on && last && page_group(last) == (int)i && grp_index(last) >= 0) {
                ui.page = (uint8_t)last;             /* the button's page last turned to, if the track has it; on one of
                                                      * its pages, its first. HOME: always Arrange, then Song */
            } else {
                ui.page = (uint8_t)(b == B_HOME && ui.page == P_ARRANGE ? P_SONG : grp_page((int)i, 0));
                if (on)
                    ui.pg_last[i & 7u] = ui.page;
            }
            ui.touched = -1;
            ui.held = 0;
            ui.trickpg = 0;
            ui.lockpg = 0;
            ui.chordmode = 0;
            return;
        }
}
static void page_turn(int d)
{
    if (ui.trickpg)                              /* (its tricks: one page) */
        return;
    if (step_held()) {                           /* a step held: its other page of knobs */
        ui.held_pg ^= 1;
        ui.held_used = 1;
        ui.touched = -1;
        return;
    }
    int g = page_group(ui.page), n = group_n(g), i = grp_index(ui.page);
    ui.alg_from = 0;
    ui.page = (uint8_t)grp_page(g, ((i < 0 ? 0 : i + d) % n + n) % n);
    if (g < 8)
        ui.pg_last[g] = ui.page;
    ui.touched = -1;
}
static void button_down(int b)
{
    if (b == B_PLAY)
        play_press();
}
static void button_up(int b)
{
    if (lst.open && b == PAGE_BTN[page_group(ui.page)].btn && b != B_HOME) {
        ui.ask = 0;
        lst.open = 0;
        return;
    }
    if (b != B_HOME && b != B_SEL && b != B_SAVE && b != B_REC && b != B_PLAY && b != B_OCTDN && b != B_OCTUP) {
        ui.ask = 0;
        lst.open = 0;
        page_button(b);
        return;
    }
    switch (b) {
    case B_REC:
        rec_tap();
        break;
    case B_SEL:
        if (ui.ask)
            ask_end(1);
#if LOOM_CARD
        else if (cfb.on)
            fb_enter();
#endif
        else if (lst.open)
            list_sel();
        else if (ui.page == P_MOD && ui.held)    /* the MOD page, steps held: their values gone */
            mod_clear_held();
        else
            list_open();
        break;
    case B_HOME:
        if (ui.ask)
            ask_end(0);
#if LOOM_CARD
        else if (cfb.on)
            fb_back();
#endif
        else if (lst.open)
            list_back();
        else
            page_button(B_HOME);
        break;
    case B_SAVE:
        if (lst.open && lst.bt && !ui.ask && lst.n && lst.row[lst.sel].id == A_BT_DEV) {   /* (a device: connect) */
            list_sel();
            break;
        }
        if (proj_slot >= NPROJ)                  /* no slot yet: the one SAVE TO shows (asked if it holds another) */
            act_save_slot(ui.pick_save % NPROJ);
        else if (save_project(proj_slot) == 0)
            say_b(S_SAVED);
        break;
    case B_OCTDN: case B_OCTUP: {
        if (lst.step_sel)
            break;
        int d = b == B_OCTUP ? 1 : -1;
        char t[12];
        if (!(ui.chordmode && ui.page == P_STEPS)) {   /* chord mode: fall through to keyboard octave */
            if (ui.held && steps_page(ui.page) && is_seqt(sel_trk())) {   /* a step held: to the step before or after */
                if (!ui.sel_steps)
                    step_move(d);
                break;
            }
            if (ui.rec_armed && !playing() && is_seqt(sel_trk())) {
                int clr = ui.btn >> B_REC & 1u;
                if (clr) {
                    ui.btn_used |= 1u << B_REC;
                    if (d < 0)
                        step_rec_move(-1);
                    s_num(t, T(step_), (uint32_t)ui.cursor + 1u);
                    step_rec_clear();
                    if (d > 0)
                        step_rec_move(1);
                    say_bs(S_CLEARED, t);
                    break;
                }
                if (d > 0 && step_rec_tie(sel_trk()))
                    break;
                step_rec_move(d);
                num_s((uint32_t)ui.cursor + 1u, t);
                say(d > 0 ? T(SKIP) : T(BACK), t);
                break;
            }
            if (steps_page(ui.page) && (ui.btn >> B_SEQ & 1u) && !home_held()) {
                pattern_octave(sel_trk(), d);       /* SEQ held: the pattern's notes an octave down or up */
                break;
            }
            if ((ui.page == P_ARRANGE || ui.page == P_SONG) && !home_held()) {   /* white keys' scenes: 1-16, 17-32 */
                ui.scene_pg = (uint8_t)(d > 0);
                say_bb(S_SCENES_2, ui.scene_pg ? S_N_17_TO_32 : S_N_1_TO_16);
                break;
            }
            if ((steps_page(ui.page) && !(ui.btn >> B_SEQ & 1u) && !ui.freeplay) || (ui.page == P_WEAVE && wv_from(sel_trk())) ||
                ui.page == P_MOD) {
                ui.bar_cut = 0xFF;
                ui.bar = (uint8_t)clampi(ui.bar + d, 0, ui.page == P_MOD ? (md_len(&pats.mod[mod_pat_now()]) - 1) / 16 :
                                       ui.page == P_WEAVE ? NBAR - 1 : bar_last());
                if (steps_page(ui.page))
                    bar_loop_follow();
                num_s((uint32_t)ui.bar + 1u, t);
                say(T(BAR), t);
                break;
            }
        }
        ui.oct = (int8_t)clampi(ui.oct + d, -4, 4);
        t[0] = ui.oct < 0 ? '-' : '+';
        t[1] = (char)('0' + (ui.oct < 0 ? -ui.oct : ui.oct));
        t[2] = 0;
        say_bs(S_OCTAVE, t);
        break;
    }
    default:
        break;
    }
}
#define CARD_MS 900u
#define KEY_LONG_MS 900u
static void holds(void)
{
    uint32_t now = plat_ms();
    for (int b = 0; b < NB; b++)
        if (ui.btn == 1u << b && !ui.keys && b != B_HOME && !(ui.btn_used >> b & 1u) &&
            now - ui.btn_t[b] >= CARD_MS) {
            ui.card = (uint8_t)(b + 1);
            ui.btn_used |= 1u << b;
        }
    if (home_held() && now - ui.btn_t[B_HOME] >= CARD_MS)
        ui.btn_used |= 1u << B_HOME;
    for (int k = 0; k < NKEYS; k++)
        if ((ui.keys >> k & 1u) && ui.kmode[k] == KM_SCENE && now - ui.key_t[k] >= KEY_LONG_MS) {
            char q[32];
            ui.kmode[k] = KM_NONE;
            if (scene_hold(ui.knote[k]))
                continue;
            ui.ask_arg = ui.knote[k];
            bpe_cat_num(q, S_CLEAR_SCENE, (uint32_t)ui.ask_arg + 1u);
            s_cat(q + s_len(q), "?");
            {
                uint32_t i;
                for (i = 0; i < sizeof ui.ask_q - 1u && q[i]; i++)
                    ui.ask_q[i] = q[i];
                ui.ask_q[i] = 0;
            }
            ui.ask = 1;
            ui.ask_yes = act_clear_scene;
            ui.ask_no = 0;
            ui.msg_until = now;
        }
}

/* -------------------------------------------------------------- knobs --- */
static int cued_pat(int trk);
static void pattern_pick(int trk, int p);
static void pattern_step(int trk, int d);
static void arrange_knob(int k, int32_t e)
{
    int trk = sel_trk();
    if (mod_sel() && k >= 2) {                   /* the MOD track: KNOB 4 its pattern in this scene (none: "-") */
        int m = clampi(pats.scene_mod[cur_scene()] + (e > 0 ? 1 : -1), 0, NPATT);
        if (k == 3 && m != pats.scene_mod[cur_scene()]) {
            pats.scene_mod[cur_scene()] = (uint8_t)m;
            if (m)
                ui.mod_pat = (uint8_t)(m - 1);
            mark_dirty();
        }
        return;
    }
    if (k == 0)
        set_tempo_x10((int)proj.tempo_x10 + (home_held() ? (int)e : (int)e * 10));
    else if (k == 1)
        set_groove_type(proj.groove + (int)e);
    else if (k == 2) {
        if (!is_seqt(trk))
            return;
        undo_keep();
        tpat(trk)->groove = (int8_t)clampi(tpat(trk)->groove + e, -99, 99);
        mark_dirty();
    } else if (is_seqt(trk))                     /* the selected track's pattern in this scene (ALGORITHM picks the track) */
        pattern_step(trk, e > 0 ? 1 : -1);
}
static void song_knob(int k, int32_t e)
{
    song_t *sg = &pats.song;
    int cur = ui.name_slot <= sg->len ? ui.name_slot : sg->len;
    if (k == 0) {
        ui.name_slot = (uint8_t)clampi(cur + e, 0, sg->len);
        return;
    }
    if (k == 3) {
        undo_arr();
        sg->loop = (uint8_t)(e > 0);
        mark_dirty();
        return;
    }
    if (cur >= sg->len)
        return;
    undo_arr();
    if (k == 1)
        sg->slot[cur].scene = (uint8_t)clampi(sg->slot[cur].scene + e, 0, NSCENE - 1);
    else
        sg->slot[cur].rep = (uint8_t)clampi(sg->slot[cur].rep + e, 1, SONG_BARS);
    mark_dirty();
}
static int cued_pat(int trk)                     /* the pattern cued to come next, or the one playing */
{
    return playing() && seq.pcue[trk] < NPATT ? seq.pcue[trk] : cur_pat(trk);
}
/* the track's pattern in this scene d on (Arrange's KNOB 4, Steps' KNOB 1); below P1 on tracks 1..8 "-": none, the track
 * stopped from the next bar, and out of it that pattern from step 1 */
static __attribute__((noinline)) void pattern_step(int trk, int d)
{
    uint8_t *sp = &pats.scene[cur_scene()].pat[trk];
    const int now = pat_none(trk) ? -1 : cued_pat(trk), to = clampi(now + d, trk < NTRK ? -1 : 0, NPATT - 1);
    if (to == now)
        return;
    if (to >= 0 && now >= 0) {
        pattern_pick(trk, to);
        return;
    }
    undo_arr();
    *sp = (uint8_t)(to < 0 ? PAT_NONE : to);
    seq.pcue[trk] = 0xFF;
    if (to >= 0 && to != cur_pat(trk))
        seq_cue_pattern(&seq, trk, to);
    ui.bar = 0;
    {
        char pn[4] = {'P', (char)('1' + (to < 0 ? 0 : to)), 0, 0};
        say_bs(S_PATTERN, to < 0 ? T(none) : pn);
    }
    mark_dirty();
}
static void pattern_pick(int trk, int p)
{
    p = clampi(p, 0, NPATT - 1);
    if (p == cued_pat(trk))
        return;
    pats.scene[cur_scene()].pat[trk] = (uint8_t)p;
    if (playing() && p == cur_pat(trk))
        seq.pcue[trk] = 0xFF;                    /* back to the one playing: nothing to cue */
    else
        seq_cue_pattern(&seq, trk, p);
    ui.bar = 0;
    mark_dirty();
}
/* the pattern's notes N semitones up or down: a kit's (its sounds) and THROW's (effects) not, and nothing when a note
 * would leave MIDI's range. 1: moved. ms: the undo's run (0: a stage of its own) */
static int pattern_shift(int t, int n, uint32_t ms)
{
    int pt = cur_pat(t);
    tpat_t *tp;
    if (!is_seqt(t) || is_drum(t) || t == AUX_PUNCH) {
        say_no_bb(n % 12 ? S_NO_TRANSPOSE : S_NO_OCTAVES, is_drum(t) ? S_ON_A_KIT : S_ON_THIS_TRACK);
        return 0;
    }
    tp = &pats.pat[t][pt];
    for (int s = 0; s < NSTEP; s++) {
        step_t a = *pst(tp, s);
        if (!step_shift(&a, n)) {
            say_no_bb(S_OUT_OF_RANGE, n > 0 ? S_A_NOTE_IS_TOO_HIGH : S_A_NOTE_IS_TOO_LOW);
            return 0;
        }
    }
    undo_pat(t, pt, ms);
    for (int s = 0; s < NSTEP; s++)
        if (!step_empty(pst(tp, s)))
            step_shift(pstw(tp, s), n);
    mark_dirty();
    return 1;
}
/* the pattern's notes an octave up (d 1) or down (-1): one undo */
static void pattern_octave(int t, int d)
{
    char a[16];
    if (!pattern_shift(t, 12 * d, 0))
        return;
    trk_pat(a, t, cur_pat(t));
    say_bs(d > 0 ? S_OCTAVE_UP : S_OCTAVE_DOWN, a);
}
static void steps_knob(int k, int32_t e, int32_t clicks)
{
    int trk = sel_trk();
    tpat_t *tp = tpat(trk);
    if (trk == AUX_WEAVE) {                      /* WEAVE: KNOB 1 the scene's pattern, KNOB 2 its length (held: the step's) */
        scene_t *sc = &pats.scene[cur_scene()];
        wvpat_t *wp = &pats.weave[sc->weave % NPATT];
        int d = e > 0 ? 1 : -1;
        undo_arr();
        if (k == 0) {
            sc->weave = (uint8_t)clampi(sc->weave % NPATT + d, 0, NPATT - 1);
            seq.wv_ppat = sc->weave;
        } else if (k == 1 && ui.wv_step < WV_NSTEP && wv_mask(&wp->st[ui.wv_step])) {
            wp->st[ui.wv_step].len = (uint8_t)clampi(wp->st[ui.wv_step].len + d, 1, wp->len);
            ui.held_used = 1;
        } else if (k == 1)
            wp->len = (uint8_t)clampi(wp->len + d * (int)seq_bar_six(&pats), (int)seq_bar_six(&pats),
                                      WV_NSTEP - WV_NSTEP % (int)seq_bar_six(&pats));
        mark_dirty();
        return;
    }
    if (!is_seqt(trk))
        return;
    if (k == 0) {
        pattern_step(trk, (int)e);
        return;
    }
    if (pat_none(trk))                           /* (no pattern: nothing else to set) */
        return;
    undo_keep();
    if (k == 1) {
        tp_len_set(tp, len_turn(tp_len(tp), e, clicks));
        if (ui.bar * 16 >= tp_len(tp))
            ui.bar = (uint8_t)((tp_len(tp) - 1) / 16);
    } else if (k == 2)
        tp->scale = (uint8_t)(clampi((int)TP_SC(tp) + e, 0, NTS - 1) | (int)TP_DIR(tp) << 4);
    else                                         /* the play direction (#76; GROOVE is Feel's KNOB 1) */
        tp->scale = (uint8_t)(TP_SC(tp) | (uint32_t)clampi((int)TP_DIR(tp) + (e > 0 ? 1 : -1), 0, NDIR - 1) << 4);
    mark_dirty();
}
/* the Euclid page's knobs: PULSES (0 off, up to the length), LENGTH (0: the pattern's loop, else its own 1..EU_MAX),
 * ROTATE (round the length), VELOCITY; of the key shown (a kit) or the track, on the pattern shown. One undo a turn */
static void eu_put(int trk, int f, int v)
{
    if (!step_val_put(trk, cur_pat(trk), LANE_EUC, f == EU_NOTE ? EU_NOTE : EU_AT(eu_entry(trk)) + f, v ? v : LOCK_NONE))
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
}
/* a kit's Players page: KNOB 1 the key shown's player, 2..4 its settings (e 0: back to new) */
static void kp_knob(int k, int32_t e)
{
    const int trk = sel_trk(), snd = ui.dsound % NDRUM, n = (int)e;
    kp_t p, d;
    int f = KP_TYPE;
    kp_get(pats.lane, trk, snd, &p);
    kp_get(pats.lane, NALLTRK, snd, &d);             /* (no lane: as new) */
#define KP_TURN(x, top) (p.x = (uint8_t)(n ? clampi(p.x + n, 0, top) : d.x))
    if (k == 0)
        KP_TURN(type, NKP - 1);
    else if (p.type == KP_GHOST) {
        f = k == 1 ? KP_AMOUNT : KP_LEVEL;
        if (k == 1) KP_TURN(amount, 20); else if (k == 2) KP_TURN(level, 19); else KP_TURN(where, NGW - 1);
    } else if (p.type == KP_FILL) {
        f = k == 3 ? KP_DENSITY : KP_EVERY;
        if (k == 1) KP_TURN(every, NKF - 1); else if (k == 2) KP_TURN(len, 3); else KP_TURN(density, 20);
    } else
        return;
#undef KP_TURN
    undo_keep();
    if (!step_val_put(trk, KP_PAT, LANE_KPL, KP_AT(snd) + f, kp_byte(&p, f) == KP_OFF && f == KP_TYPE ? LOCK_NONE : kp_byte(&p, f)))
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
    mark_dirty();
}
static void eu_knob(int k, int32_t e)
{
    const int trk = sel_trk();
    int n, v;
    if (!is_seqt(trk) || is_aux(trk))
        return;
    undo_keep();
    n = eu_len(trk);
    if (k == 0)
        eu_put(trk, EU_PULSES, clampi((eu_get(trk, EU_PULSES) < n ? eu_get(trk, EU_PULSES) : n) + (int)e, 0, n));
    else if (k == 1) {
        eu_put(trk, EU_LEN, clampi(eu_get(trk, EU_LEN) + (int)e, 0, EU_MAX));   /* (the pulses and the turn
                                                  * kept as they are: eu_hit holds them to the length, so turning
                                                  * through a short one loses nothing) */
    } else if (k == 2 && n > 0)
        eu_put(trk, EU_ROT, ((eu_get(trk, EU_ROT) + (int)e) % n + n) % n);
    else if (k == 3) {
        v = clampi((eu_get(trk, EU_VEL) ? eu_get(trk, EU_VEL) : 100) + (int)e, 1, 127);
        eu_put(trk, EU_VEL, v == 100 ? 0 : v);
    }
    mark_dirty();
}
static void bar_knob(int k, int32_t e)
{
    int trk = sel_trk();
    tpat_t *tp = tpat(trk);
    if (!is_seqt(trk))
        return;
    if (k == 2 && !lst.open) {
        pat_rotate(e, rot_snd());
        return;
    }
    undo_keep();
    if (k == 0)
        tp->groove = (int8_t)clampi(tp->groove + e, -99, 99);
    else {
        uint8_t *f = k == 1 ? &tp->nlen : k == 2 ? &tp->quant : &tp->shape;
        *f = (uint8_t)clampi(*f + e, 0, 100);
    }
    mark_dirty();
}
static void glfo_knob(int k, int32_t e)          /* the shared LFO's knobs (synth.h: the conductor's LFO slots) */
{
    static const uint8_t P[4] = {TP_LTYPE, TP_LSPEED, TP_LAMT, TP_LDEST};
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    const int pump = g[TP_LTYPE] == 1 + GS_PUMP;  /* (a pump: source, depth, release) */
    const uint8_t hi[4] = {NGS, pump ? DUCK_KICK : 127, 127, pump ? 127 : NGD - 1};
    int d = k == 1 || k == 2 || (pump && k == 3) ? (int)e : (e > 0 ? 1 : -1);   /* (e: knob() accelerated it) */
    if (k < 0 || k > 3)
        return;
    if (pump && k == 1)
        d = e > 0 ? 1 : -1;
    if (k == 0 && (g[TP_LTYPE] + d == 1 + GS_PUMP || pump)) {   /* into a pump, or out: the knobs' values for it */
        set_tp(AUX_BRAIN, TP_LTYPE, clampi(g[TP_LTYPE] + d, 0, NGS));
        if (g[TP_LTYPE] == 1 + GS_PUMP) {
            set_tp(AUX_BRAIN, TP_LSPEED, DUCK_KICK);
            set_tp(AUX_BRAIN, TP_LAMT, 64);
            set_tp(AUX_BRAIN, TP_LDEST, 76);
        } else if (pump) {
            set_tp(AUX_BRAIN, TP_LSPEED, 4);
            set_tp(AUX_BRAIN, TP_LAMT, 64);
            set_tp(AUX_BRAIN, TP_LDEST, GD_CUT);
        }
        return;
    }
    set_tp(AUX_BRAIN, P[k], clampi(g[P[k]] + d, 0, hi[k]));
}
/* a master value set by hand: its undo step, the engine, its CC (fx.h MS_*) */
static void master_to(int m, int v)
{
    if (ui.mod_learn && cc_hand)                 /* the MOD track's LEARN: this knob */
        mod_learned(MODT_MST, m);
    if (v == proj.master[m])
        return;                                  /* (a knob past its end: no undo step, no CC) */
    undo_master();
    proj.master[m] = (uint8_t)v;
    engine_master(m, v);
    cc_out_master(m);
    mark_dirty();
}
/* the centre catch (the master filters, a pan, a pitch about its middle): a knob turned through its centre c (or onto
 * it) stops there, off, and holds for the next CATCH_N detents within CATCH_MS of each other (a sweep through the
 * middle rests at off; a value set from MIDI lands as sent). A turn that lands well past the middle, more than
 * CATCH_FAR, goes there (a big turn meant for the other side; one that only starts at the centre is never held unless
 * it landed there). v the value, nv the turn's */
#define CATCH_N 2
#define CATCH_MS 400u
#define CATCH_FAR 16
static uint32_t cat_t;
static int centre_catch(int k, int v, int nv, int c)
{
    const uint32_t now = plat_ms();
    if (ui.cat_k != k + 1 || now - cat_t > CATCH_MS)
        ui.cat_k = 0;                            /* (another knob, or a pause: let go) */
    cat_t = now;
    if (v == c && ui.cat_k && ui.cat_n) {        /* (held: a detent spent) */
        ui.cat_n--;
        return c;
    }
    if (v != c && (nv - c) * (v - c) <= 0 && nv - c <= CATCH_FAR && c - nv <= CATCH_FAR) {   /* (through or onto
                                                  * the centre, not far past: there) */
        ui.cat_k = (uint8_t)(k + 1);
        ui.cat_n = CATCH_N;
        return c;
    }
    ui.cat_k = 0;
    return nv;
}
/* a track's parameter that is centred (a pan, a pitch about its middle: its default 64, bipolar): the catch's */
static int tp_centred(int trk, int p)
{
    const tp_info_t *in = tp_info_par(p, proj.trk[trk].par);
    return in && in->def == 64 && in->lo < 64 && in->hi > 64 &&
           (in->kind == PK_BIP || in->kind == PK_BIPST || in->kind == PK_CENT);
}
static void master_knob(int k, int32_t e)
{
    int m = mst_m(ui.page, k), v = clampi(proj.master[m] + e, 0, master_max(m));
    if (mfilt_k(m) >= 0)                         /* (the three filters: off in the middle) */
        v = centre_catch(k, proj.master[m], v, MS_FILT_OFF);
    master_to(m, v);
}
/* a slot page's value j (synth.h SL_*) set: the track's, or the master's (pages.c MS_SLOT) */
static void slot_put(int pg, int j, int v)
{
    int trk, q = slot_page(pg, &trk);
    if (trk < 0)
        master_to(MS_SLOT[j], v);
    else
        set_tp(trk, TP_SLOT[q][j], v);
}
/* the reverb's knobs and damp at its type's defaults (the plate's, the SPU modes', lush's and shimmer's) */
static void rv_defaults(int pg, int md)
{
    static const uint8_t RVD[3][4] = {{100, 40, 44, 72}, {127, 64, 64, 0}, {64, 64, 56, 48}};
    static const uint8_t J[4] = {SL_K1, SL_K2, SL_K3, SL_X2};
    const uint8_t *d = RVD[md == RV_PLATE ? 0 : rv_lush(md) ? 2 : 1];
    for (int i = 0; i < 4; i++)
        slot_put(pg, J[i], d[i]);
}
/* another effect in a slot (its list: ef; PRESETS: d, the next of the catalog that finds its memory there, slot_fits;
 * off needs none; the catalog's first and last stop it, no wrapping round): its knobs and extras at the effect's
 * defaults, its mix kept (a track's or the master's at 0: at its default, so it is heard) */
static __attribute__((noinline)) void slot_effect(int pg, int ef, int d)
{
    uint8_t mp[NTP];
    int trk, q;
    const uint8_t *par = slot_vals(pg, mp, &trk, &q);
    const uint8_t was = cc_hand;
    if (d) {
        int at = 0;
        while (at < NEF - 1 && EFX_ORDER[at] != par[TP_SLOT[q][SL_EF]])
            at++;
        do {
            at += d;
            if (at < 0 || at >= NEF)             /* (past the first or the last: it stays) */
                return;
            ef = EFX_ORDER[at];
        } while (!slot_fits(pg, ef, EFX[ef].xdef[0]));
    }
    if (ef == par[TP_SLOT[q][SL_EF]])            /* (the one in use: as it is) */
        return;
    cc_hand = 1;                                 /* (by hand: their CCs out, as a knob's) */
    slot_put(pg, SL_EF, ef);
    for (int j = 0; j < 3; j++)
        slot_put(pg, SL_K1 + j, EFX[ef].def[j]);
    for (int j = 0; j < 4; j++)
        slot_put(pg, SL_X1 + j, EFX[ef].xdef[j]);
    /* (the reverb: lush S at its defaults, the catalog's: the user's choice 2026-11-27) */
    if (trk < 0)
        par = slot_vals(pg, mp, &trk, &q);
    if (!par[TP_SLOT[q][SL_MIX]] && ef && (trk < 0 || !is_fx(trk)))
        slot_put(pg, SL_MIX, 127);
    cc_hand = was;
    {                                                /* "3/19 fold": where it is in the list (#113), as a kit's */
        char t[24], *e = t;
        int at = 0;
        while (at < NEF - 1 && EFX_ORDER[at] != ef)
            at++;
        if (ef != EF_OFF) {
            e = num_s((uint32_t)at, e);
            *e++ = '/';
            e = num_s(NEF - 1u, e);
            *e++ = ' ';
        }
        s_cat(e, nm_at(EF_N, ef));
        say_bs(S_EFFECT, t);
    }
}
/* a slot page's value j turned by e: in its range; a list's (juno's mode, the reverb's type), a synced rate's and the
 * delay's time (a division of the tempo, 13 d + 6: fx.h) a step a click; the reverb's type at its defaults */
/* a delay's time turned up past what it can play: said (the user's wording: capped, and what to do). Memory: no run
 * for its time even with its own blocks counted free (engine_fits: else it grows at the next block); the tempo: too
 * slow for the longest line (a faster tempo shortens it) */
static void dl_cap_say(int trk, int q, int time, int fine)
{
    const int send = trk < 0 ? 2 : trk >= NTRK ? 1 : 0;
    const float bpm = seq_tempo(&seq);
    const int need = efx_delay_blocks(time, fine, bpm, 0, send);
    const int32_t len = engine_fits(trk, q, need) ? 0 : engine_delay_len(trk, q);
    const int h = fx_delay_halves(time, fine, bpm, len), ht = fx_delay_halves(time, fine, bpm, 0);
    char t[24];
    if (!h)
        return;
    dl_name(bpe_cat(t, S_CAPPED_AT), fx_delay_div(time), h);
    say_no_sb(t, h > ht ? S_REMOVE_AN_FX : S_RAISE_TEMPO);   /* (short: 'CAPPED AT 1/64T' leaves
                                                                  * little room) */
}
static void slot_turn(int pg, int j, int32_t e)
{
    uint8_t mp[NTP];
    int trk, q, v, n, d = e > 0 ? 1 : -1;
    const uint8_t *par = slot_vals(pg, mp, &trk, &q);
    const int p = TP_SLOT[q][j], ef = par[TP_SLOT[q][SL_EF]];
    const tp_info_t *in = tp_info_par(trk >= 0 && is_fx(trk) && j == SL_MIX ? TP_LEVEL : p, par);   /* (a send's
                                                  * return: a level) */
    v = par[p];
    if (txt0(TXT(in->name)) == '-')                   /* (no such knob) */
        return;
    if ((j == SL_K1 && ef == EF_DELAY) || (j == SL_K2 && ef == EF_GATE)) {
        n = fx_delay_at(fx_delay_div(v) + d);
    } else
        n = in->hi < 16 || (in->kind == PK_HZ_SYNC && (v < 8 || v + e < 8)) ? v + d : v + (int)e;
    n = clampi(n, in->lo, in->hi);
    if (j == SL_X1 && ef == EF_REVERB) {         /* the types in their row's order (RV_ORDER: lush S first, the plate
                                                  * last), not their numbers' */
        int at = 0;
        while (at < NRV && RV_ORDER[at] != v)
            at++;
        n = at + d < 0 || at + d >= NRV ? v : RV_ORDER[at + d];
    }
    {   /* a reverb type with no memory there: passed, and said (the user could not find lush: the delays held the
         * memory, and the row stepped past it without a word) */
        int passed = -1, at = 0;
        while (j == SL_X1 && ef == EF_REVERB && at < NRV && RV_ORDER[at] != n)
            at++;
        while (j == SL_X1 && ef == EF_REVERB && n != v && !slot_fits(pg, EF_REVERB, n)) {
            if (passed < 0)
                passed = n;
            if ((at += d) < 0 || at >= NRV || (n = RV_ORDER[at]) < 0) {
                say_no_bs(S_NO_MEMORY_2, nm_at(RV_NAME, passed));   /* (nothing further fits: the first one passed) */
                return;
            }
        }
        if (passed >= 0)
            say_no_bs(S_NO_MEMORY_2, nm_at(RV_NAME, passed));
    }
    if (j == SL_X2 && ef == EF_PHASER && n > 0 && v == 0 && !slot_fits(pg, EF_PHASER, n)) {
        say_no_bs(S_NO_MEMORY_2, n == 1 ? T(jet) : T(deep));   /* (jet and deep take a block of the pool) */
        return;
    }
    if (n == v)
        return;
    slot_put(pg, j, n);
    if (j == SL_K1 && ef == EF_DELAY && n > v)
        dl_cap_say(trk, q, n, par[TP_SLOT[q][SL_X1]]);
    if (j == SL_X1 && ef == EF_REVERB)
        rv_defaults(pg, n);
    else if (seq.rec && playing() && trk == sel_trk() && !is_aux(trk))   /* (recorded as it turns) */
        seq_rec_knob(&seq, trk, p, n);
}
static void setup_knob(int k, int32_t e)
{
    if (k == 0)
        proj.lights = (uint8_t)clampi(proj.lights + e, 0, 3);
    else if (k == 1)
        seq.clock = proj.clock = CLOCK_AT[clampi(CLOCK_POS[proj.clock % SEQ_NCLK] + (e > 0 ? 1 : -1), 0, SEQ_NCLK - 1)];
    else if (k == 2)
        seq.send_notes = proj.send_notes = (uint8_t)(e > 0);
    else
        theme_step(e > 0 ? 1 : -1);              /* the theme */
    mark_dirty();
}
static void debug_knob(int k, int32_t e)         /* Debug: KNOB 1 the cores */
{
    if (!LOOM_DEBUGPG)
        return;
    if (k)
        return;
    proj.one_core = (uint8_t)(e > 0);
    plat_cpu2_set(!proj.one_core);
    mark_dirty();
}
/* the conductor's KEY or SCALE knob at rest: its scale heard once, up an octave from the key, on HEAR's track (SETTINGS >
 * PLAYING's AUDITION says when, as for a sample). Another turn, a key, PLAY or leaving COND ends it */
#define SCALE_REST_MS 200u                       /* the knob's rest before it */
#define SCALE_NOTE_MS 170u                       /* a note */
static struct { uint8_t on, trk, base, note; int8_t semi; uint32_t t; } scl;
static void scale_stop(void)
{
    if (scl.note)
        engine_scale_key(scl.trk, scl.note, 0);
    scl.note = scl.on = 0;
}
static void scale_soon(void)
{
    const uint8_t *p = proj.trk[AUX_BRAIN].par;
    const int link = p[TP_E4] % 9;
    scale_stop();
    if (!link || is_drum(link - 1))
        return;
    scl.on = 1;
    scl.trk = (uint8_t)(link - 1);
    scl.base = (uint8_t)(60 + p[TP_E2] % 12);
    scl.semi = -1;
    scl.t = plat_ms() + SCALE_REST_MS;
}
static void scale_tick(void)
{
    if (!scl.on)
        return;
    if (ui.keys || audition() <= playing() || sel_trk() != AUX_BRAIN) {
        scale_stop();
        return;
    }
    if ((int32_t)(plat_ms() - scl.t) < 0)
        return;
    if (scl.note)
        engine_scale_key(scl.trk, scl.note, 0);
    scl.note = 0;
    do
        scl.semi++;
    while (scl.semi < 12 && !(BRAIN_SCALE[proj.trk[AUX_BRAIN].par[TP_E3] % NBS] >> scl.semi & 1u));
    if (scl.semi > 12) {                         /* (the octave was the last) */
        scl.on = 0;
        return;
    }
    scl.note = (uint8_t)(scl.base + scl.semi);
    engine_scale_key(scl.trk, scl.note, 1);
    scl.t += SCALE_NOTE_MS;
}
static void aux_knob(int trk, int k, int32_t e)
{
    const uint8_t *par = proj.trk[trk].par;
    int p = tp_page_param(ui.page, k, trk), hi = 127;
    if (p < 0)
        return;
    if (trk == AUX_BRAIN)
        hi = p == TP_E2 ? 11 : p == TP_E3 ? NBS - 1 : p == TP_BSNAP ? 1 : 8;   /* key, scale, snap; link and FOLLOW: off, T1-T8 */
    else if (trk == AUX_PUNCH || trk == AUX_WEAVE)
        hi = 1;
    const int was = par[p];
    set_tp(trk, p, clampi(par[p] + e, 0, hi));
    if (trk == AUX_BRAIN && (p == TP_E2 || p == TP_E3) && par[p] != was)
        scale_soon();
}
/* ---------------------------------------------------------- the MOD track --- */
static int mod_row_lane(void)                    /* the SEL list's row picked: which of the pattern's lanes */
{
    int i = 0;
    for (int r = 0; r < lst.sel; r++)
        i += lst.row[r].id == A_MOD_LANE;
    return i;
}
static void mod_edited(void)                     /* a lane's values or kind, the pattern's length or scale changed */
{
    seq.mod_edit = 1;                            /* (the engine plans the lanes again from where they are) */
    mark_dirty();
}
static void mod_set_shape(int l, int sh)         /* lane l (a pool index): its shape (LS_*) */
{
    char t[24], n[TXT_MAX];
    if (sh < 0 || sh >= NLS || lane_shape(&pats.lane[l]) == sh)
        return;
    pats.lane[l].pat = (uint8_t)((pats.lane[l].pat & ~(LANE_GLIDE | LANE_SHAPE)) | lane_shape_bits(sh));
    mod_tgt_name(lane_mod_tgt(&pats.lane[l]), pats.lane[l].param, t);
    s_cat(n, nm_at(LANE_SHAPE_NAME, sh));
    say(upcase(n), t);
    mod_edited();
}
/* lane l (a pool index) to target (tg, p): its steps and values kept, clamped to the target's range; the old target
 * let go (its knob's value back). 0: the pattern has a lane on it already */
static int mod_retarget(int l, int tg, int p)
{
    char t[24];
    const int lo = mod_lo(tg, p), hi = mod_hi(tg, p);
    if (mod_lane_retarget(pats.lane, l, tg, p) < 0)
        return 0;
    for (int q = 0; q < NQUART; q++) {           /* (every page's lane of it) */
        const int j = mlpg(l, q * PAGE_STEPS);
        for (int i = 0; j >= 0 && i < PAGE_STEPS; i++)
            if (pats.lane[j].val[i] != LOCK_NONE)
                pats.lane[j].val[i] = (uint8_t)clampi(pats.lane[j].val[i], lo, hi);
    }
    mod_edited();
    mod_tgt_name(tg, p, t);
    say_bs(S_TARGET, t);
    return 1;
}
/* target tg's first knob on its pages [from, from + np) (of pl) a lane can take that no lane of the pattern has: its
 * parameter, -1 none */
static int mod_free_knob(int tg, const uint8_t *pl, int from, int np)
{
    for (int q = from; q < from + np; q++)
        for (int k = 0; k < 4; k++) {
            const int p = mod_page_param(tg, pl[q], k);
            if (mod_target_ok(tg, p) && mod_lane_find(pats.lane, mod_pat_now(), tg, p) < 0)
                return p;
        }
    return -1;
}
/* the lane picked's TRACK, PAGE or KNOB (A_MOD_TTRK ..) moved d (+-1): the next track (its first page's first knob
 * free), page (its first knob free) or knob on the page there, skipping what has no knob a lane can take or a lane
 * already */
static void mod_retarget_step(int a, int d)
{
    const int l = mod_lane_now();
    uint8_t pl[24];
    int tg, pi = 0, pg, k, n, p = -1;
    if (l < 0)
        return;
    tg = lane_mod_tgt(&pats.lane[l]);
    k = mod_locate(tg, pats.lane[l].param, &pi, &pg);
    n = mod_pages(tg, pl);
    if (a == A_MOD_TTRK) {
        const int at = mod_tgt_place(tg);
        for (int j = 1; j < NTRK + 3 && p < 0; j++) {
            tg = mod_tgt_at((at + j * d + 2 * (NTRK + 3)) % (NTRK + 3));
            p = mod_free_knob(tg, pl, 0, mod_pages(tg, pl));
        }
    } else if (a == A_MOD_TPG) {
        for (int j = 1; j < n && p < 0; j++)
            p = mod_free_knob(tg, pl, (pi + j * d + 2 * n) % n, 1);
    } else if (k >= 0)
        for (int j = 1; j < 4 && p < 0; j++) {
            const int q = mod_page_param(tg, pl[pi], (k + j * d + 8) & 3);
            if (mod_target_ok(tg, q) && mod_lane_find(pats.lane, mod_pat_now(), tg, q) < 0)
                p = q;
        }
    if (p >= 0)
        mod_retarget(l, tg, p);
}
/* nudge one step st of MOD lane l by e (allocating its page lane if needed); 0 if pool full */
static int mod_step_nudge(int l, int st, int32_t e)
{
    const lane_t *L = &pats.lane[l];
    const int tg = lane_mod_tgt(L), p = L->param, hi = mod_hi(tg, p);
    const int j = mlpgw(l, st);
    int v;
    if (j < 0) {
        say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
        return 0;
    }
    v = pats.lane[j].val[LV(st)] == LOCK_NONE ? mod_val(tg, p) : pats.lane[j].val[LV(st)];
    pats.lane[j].val[LV(st)] = (uint8_t)clampi(v + (hi < 16 ? (e > 0 ? 1 : -1) : (int)e), mod_lo(tg, p), hi);
    return 1;
}
/* a lane's target set by hand (KNOB 4 on its page): the knob's own value (its CC, its undo), the MOD lane letting go
 * until its next value (the engine's seq_mod_hand); REC held while playing: written on the step playing */
static void mod_knob(int k, int32_t e, int32_t clicks)
{
    const int l = mod_lane_now(), pt = mod_pat_now();
    modpat_t *mp = &pats.mod[pt];
    if (ui.held) {                               /* a step held: KNOB 4 its value (none yet: from the knob's) */
        if (k != 3 || l < 0)
            return;
        for (int i = 0; i < 16; i++)
            if ((ui.held >> i & 1u) && !mod_step_nudge(l, step_shown(i), e))
                break;
        ui.held_used = 1;
        mod_edited();
        return;
    }
    if (mod_none() && k)                         /* (the scene plays none: KNOB 1 picks one) */
        return;
    switch (k) {
    case 0: {                                    /* the scene's MOD pattern: none ("-"), P1..P8 (in at the bar) */
        int m = clampi(pats.scene_mod[cur_scene()] + (e > 0 ? 1 : -1), 0, NPATT);
        if (m == pats.scene_mod[cur_scene()])
            return;
        pats.scene_mod[cur_scene()] = (uint8_t)m;
        if (m)
            ui.mod_pat = (uint8_t)(m - 1);
        ui.mod_lane = 0;
        ui.bar = 0;
        break;
    }
    case 1:
        md_len_set(mp, len_turn(md_len(mp), e, clicks));
        if (ui.bar * 16 >= md_len(mp))
            ui.bar = (uint8_t)((md_len(mp) - 1) / 16);
        seq.mod_edit = 1;
        break;
    case 2:
        mp->scale = (uint8_t)clampi(mp->scale + (e > 0 ? 1 : -1), TS_1, NTS - 1);
        seq.mod_edit = 1;
        break;
    default: {                                   /* the lane's value on the step last tapped; REC while playing:
                                                  * the target's own knob, its moves written into the lane */
        lane_t *L;
        int tg, p, hi, n, st;
        if (l < 0)
            return;
        if (!(seq.rec && playing())) {           /* (setting a value, not playing the parameter) */
            if ((st = mod_tap_step(l)) < 0) {
                say_no_bb(S_HOLD_A_STEP, S_OR_TAP_ONE_FIRST);
                return;
            }
            if (mod_step_nudge(l, st, e))
                mod_edited();
            return;
        }
        L = &pats.lane[l];
        tg = lane_mod_tgt(L);
        p = L->param;
        hi = mod_hi(tg, p);
        n = seq_mod_value(&seq, tg, p);          /* (from the value playing: the knob takes over from there) */
        n = clampi((n >= 0 ? n : mod_val(tg, p)) + (hi < 16 ? (e > 0 ? 1 : -1) : (int)e), mod_lo(tg, p), hi);
        if (tg == MODT_MST)
            master_to(p, n);
        else
            set_tp(tg, p, n);
        if (seq.rec && playing() && seq.mod_pat == pt && mlpgw(l, seq.mod_pos) >= 0) {   /* REC:
                                                  * written as it turns */
            pats.lane[mlpgw(l, seq.mod_pos)].val[LV(seq.mod_pos)] = (uint8_t)n;
            seq.mod_edit = 1;
        } else
            return;
        break;
    }
    }
    mark_dirty();
}
/* a step tapped: a value (the target's now), again: none */
static void mod_step_tap(int w)
{
    const int l = mod_lane_now(), st = ui.bar * 16 + w;
    char a[16], t[32];
    lane_t *L;
    if (l < 0) {
        say_no_bb(S_NO_LANE, S_PRESS_SEL_TO_ADD_ONE_2);
        return;
    }
    if (st >= md_len(&pats.mod[mod_pat_now()]))
        return;
    L = &pats.lane[l];
    ui.mod_tap = (uint16_t)(st + 1);             /* (KNOB 4 sets its value from here: mod_knob) */
    ui.mod_tap_l = (uint8_t)(l + 1);
    s_num(a, T(STEP_), (uint32_t)st + 1u);
    if (mval(l, st) != LOCK_NONE) {
        pats.lane[mlpg(l, st)].val[LV(st)] = LOCK_NONE;
        say_sb(a, S_VALUE_CLEARED);
    } else {
        knob_t kv0;
        const int j = mlpgw(l, st);
        if (j < 0) {
            say_no_bb(S_NO_LANE_LEFT, S_CLEAR_LOCKS_FIRST);
            return;
        }
        memset(&kv0, 0, sizeof kv0);
        pats.lane[j].val[LV(st)] = (uint8_t)mod_val(lane_mod_tgt(L), L->param);
        mod_knob_v(&kv0, lane_mod_tgt(L), L->param, pats.lane[j].val[LV(st)]);
        s_cat2(s_cat(t, kv0.name ? kv0.name : ""), " ", kv0.val);
        say(a, t);
    }
    mod_edited();
}
static void mod_clear_held(void)                 /* SEL with steps held: their values gone */
{
    const int l = mod_lane_now();
    if (l < 0)
        return;
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u && mval(l, step_shown(i)) != LOCK_NONE)
            pats.lane[mlpg(l, step_shown(i))].val[LV(step_shown(i))] = LOCK_NONE;
    ui.held_used = 1;
    mod_edited();
    say_bb(S_CLEARED, S_STEP_VALUES);
}
static void mod_select_lane(int l)               /* lane l (a pool index) the one picked */
{
    uint8_t ix[NMODL];
    const int n = mod_lanes_now(ix);
    for (int i = 0; i < n; i++)
        if (ix[i] == l)
            ui.mod_lane = (uint8_t)i;
}
/* a lane on the pattern edited for target (tg, p): ADD LANE's, or LEARN's; 1 = added */
static int mod_add(int tg, int p)
{
    const int l = mod_lane_add(pats.lane, mod_pat_now(), tg, p, LS_SMOOTH);   /* (a new lane: smooth) */
    char t[24];
    if (l == -2) {
        say_no_bb(S_EIGHT_LANES, S_THE_MOST_PER_PATTERN);
        return 0;
    }
    if (l < 0) {
        say_no_bb(S_LANES_FULL, S_N_96_LOCKS_AND_LANES_AT_MOST);
        return 0;
    }
    mod_select_lane(l);
    mod_tgt_name(tg, p, t);
    say_bs(S_LANE_ADDED, t);
    mark_dirty();
    return 1;
}
static int mod_retarget(int l, int tg, int p);
static void mod_learned(int tg, int p)           /* LEARN armed, a knob turned by hand: its target a lane (or the lane
                                                  * picked's), the MOD page */
{
    const int re = ui.mod_learn == 2, l = mod_lane_now();
    ui.mod_learn = 0;
    if (!mod_target_ok(tg, p))
        return;
    if (re ? l >= 0 && (mod_retarget(l, tg, p) || (say_no_bb(S_ALREADY_A_LANE, S_ON_THAT_KNOB), 0)) : mod_add(tg, p)) {   /* (back to the Lanes page, the lane picked) */
        uint8_t keep = ui.mod_lane;
        track_select(AUX_MOD);
        ui.page = P_MOD;
        ui.held = 0;
        ui.mod_lane = keep;
    }
}
/* SEL held, a knob turned: that knob's automation (its motion and locks) cleared, from the pattern, or from the steps
 * held (the lock editor's knob) */
static void knob_clear(int k)
{
    int trk = sel_trk(), pt, p, ln, n = 0;
    const uint16_t held = ui.held;
    if (!is_seqt(trk))
        return;
    pt = cur_pat(trk);
    if (ui.sel_steps) {
        if (ui.sel_lock_pat == PAT_NONE || !ui.lockpg)
            return;
        if (!step_sel_matches()) {
            step_sel_cancel();
            return;
        }
    }
    const int page = held && ui.lockpg ? ui.lockpg - 1 : ui.page;
    const int st = step_shown(ui.held_first);
    const int lfo = held && step_lfo_page(page);
    const int type = lfo ? step_lfo_type(trk, pt, st) : proj.trk[trk].par[TP_LTYPE];
    const int players = held && ui.lockpg && pl_lock_page();
    const int player = players ? step_player(trk, pt, st) : proj.trk[trk].par[TP_PLAYER];
    p = lfo ? lfo_page_param(page, k, type) : tp_page_param(page, k, trk);
    if (p < 0)
        return;
    const uint8_t *par = proj.trk[trk].par;
    if (lfo || players || (held && p == TP_O2SHAPE)) {
        uint8_t *pp = lock_par;
        memcpy(pp, par, NTP);
        if (lfo)
            step_lfo_context(pp, trk, pt, st);
        else if (players)
            pp[TP_PLAYER] = (uint8_t)player;
        else
            pp[TP_O2WAVE] = (uint8_t)step_o2_wave(trk, pt, st);
        par = pp;
    }
    const tp_info_t *in = tp_info_par(p, par);
    if (!knob_param_visible(in))
        return;
    const char *name = TXT(in->name);
    const int lfo_control = p >= TP_LSPEED && p <= TP_LX2;
    const int player_control = tp_is_player_control(p), osc_shape = p == TP_O2SHAPE;
    ln = lfind(trk, pt, p, step_shown(0));
    for (int q = 0; q < NQUART && ln < 0 && !held; q++)
        ln = lfind(trk, pt, p, q * PAGE_STEPS);   /* (none held: the lane on any page) */
    if (ln < 0) {
        say_no_bs(S_NO_AUTOMATION, name);
        return;
    }
    undo_keep();
    if (held) {
        for (int i = 0; i < 16; i++)
            if (held >> i & 1u) {
                const int s = step_shown(i);
                if (lfo_control && step_lfo_type(trk, pt, s) != type)
                    continue;
                if (player_control && step_player(trk, pt, s) != player)
                    continue;
                if (osc_shape && !o2w_shaped(step_o2_wave(trk, pt, s)))
                    continue;
                n += step_lock_clear(trk, pt, p, s, ln, type);
            }
        lane_drop_empty(ln);
        ui.held_used = 1;
    } else {
        for (int start = 0; start < PAT_STEPS; start += PAGE_STEPS) {
            ln = lfind(trk, pt, p, start);
            if (ln < 0)
                continue;
            if (lfo_control || player_control || osc_shape) {
                int keep = 0;
                for (int s = start; s < start + PAGE_STEPS; s++) {
                    uint8_t *v = &pats.lane[ln].val[LV(s)];
                    if (*v == LOCK_NONE)
                        continue;
                    const int local = lfo_control ? step_lfo_type(trk, pt, s) : LT_OFF;
                    const int matches = lfo_control ? tp_lfo_same_control(p, par[TP_ENGINE], type, local) :
                                        player_control ? step_player(trk, pt, s) == player :
                                        o2w_shaped(step_o2_wave(trk, pt, s));
                    if (matches)
                        n += step_lock_clear(trk, pt, p, s, ln, local);
                    keep |= *v != LOCK_NONE;
                }
                if (keep)
                    continue;
            } else
                n = 1;
            lclear(ln);
        }
    }
    mark_dirty();
    say_bs(n ? S_CLEARED : S_NOTHING_TO_CLEAR, name);
}
/* AUDITION (SETTINGS > PLAYING): the sample a turn stops on is heard as it is, HEAR_MS after the last turn, whatever
 * the track's settings (engine.c aud_mix). The card build streams its file, in the browser and under the knob, before
 * any is taken or loaded */
#define HEAR_MS 150u
#define HEAR_KNOB_MS 8000u                        /* a card file under the knob plays this long at most (the browser's, and
                                                    * the bank's samples: to their end) */
static struct {
    uint8_t soon;                                 /* one to come (it plays: aud.on) */
#if LOOM_CARD
    uint8_t knob;                                 /* under the knob (not the browser's) */
    int8_t ring, nb;                              /* the blocks lent */
#endif
    uint32_t pos;                                 /* its place on the sample knob (the card build's: card_turn) */
    uint32_t t;
} hear LOOM_CR;
static __attribute__((noinline)) void hear_stop(void)
{
#if LOOM_CARD
    const uint32_t f = plat_lock();
    if (aud.on == AUD_FILL)
        aud.on = AUD_DONE;
    if (aud.on == AUD_PLAY)
        aud.on = AUD_FADE;
    plat_unlock(f);
#else
    if (aud.on)                                   /* (its end meanwhile: the next block ends it again) */
        aud.on = AUD_FADE;
#endif
    hear.soon = 0;
}
static __attribute__((noinline)) void hear_soon(uint32_t pos, int knob)
{
    hear_stop();
    hear.soon = 1;                                /* (hear_tick drops it: off; or when stopped, and playing) */
#if LOOM_CARD
    hear.knob = (uint8_t)knob;
#else
    (void)knob;
#endif
    hear.pos = pos;
    hear.t = plat_ms();
}
#if LOOM_CARD
static void lc_path(char *path, int i);          /* (lcard.c: factory sample i's file) */
/* hear.pos's file, a factory sample's or the list's, opened and streamed: its source in the first block lent, its ring
 * in the rest */
static __attribute__((noinline)) void hear_file(void)
{
    clib_rec_t r;
    char path[sizeof CS_SAMPLES + CLIB_PATH];
    if (plat_sd_state() != 1)
        return;
    if (hear.pos < (uint32_t)smp_factory())
        lc_path(path, (int)hear.pos);
    else {
        if (clib_get(hear.pos - (uint32_t)smp_factory(), &r))
            return;
        memcpy(path, CS_SAMPLES "/", sizeof CS_SAMPLES);
        memcpy(path + sizeof CS_SAMPLES, r.path, CLIB_PATH);
    }
    uint32_t f = plat_lock();
    for (hear.nb = 9; (hear.ring = (int8_t)synth_cs_lend(SY, hear.nb)) < 0 && hear.nb == 9;)
        hear.nb = 5;                             /* (the effects hold the rest: a ring half as long) */
    plat_unlock(f);
    if (hear.ring < 0)
        return;
    cs_src_t *const s = (cs_src_t *)(void *)efx_pool[hear.ring];
    const uint32_t bytes = (uint32_t)(hear.nb - 1) * sizeof efx_pool[0];
    const int rc = cs_open(path, s, 0);
    f = plat_lock();
    if (rc) {
        synth_cs_unlend(hear.ring, hear.nb);
        plat_unlock(f);
        return;
    }
    cs_start(&aud_st, s, 0, 0, 0, 0, s->frames, 0, 0);
    aud_st.ring = efx_pool[hear.ring + 1];
    aud_st.cap = cs_cap_of(s, bytes);
    if (s->fmt == CS_DD4)
        cs_tiles(&aud_st)->b.gen = aud_st.gen - 1u;
    aud.pos = 0;
    aud.fr = 0.0f;
    aud.inc = (float)s->rate * (1.0f / CS_SR);
    aud_st.fps = (float)s->rate;
    aud.on = AUD_FILL;
    plat_unlock(f);
}
#else
static inline void hear_file(void)                 /* the bank's sample */
{
    aud.smp = (uint8_t)hear.pos;
    aud.pos = 0;
    aud.fr = 0.0f;
    aud.on = AUD_PLAY;                             /* (last: it plays from here) */
}
#endif
static void hear_tick(void)
{
    const uint32_t ms = plat_ms() - hear.t;
#if LOOM_CARD
    if (aud.on == AUD_DONE) {                    /* (ended, or faded out) */
        const uint32_t f = plat_lock();          /* (its ring back) */
        cs_stop(&aud_st);
        aud_st.ring = 0;
        aud_st.cap = 0;
        synth_cs_unlend(hear.ring, hear.nb);
        aud.on = AUD_OFF;
        plat_unlock(f);
    }
#endif
    if (!hear.soon && !aud.on)
        return;
    if (ui.keys || audition() <= playing())   /* (a key played, PLAY: their turn) */
        hear_stop();
#if LOOM_CARD
    if (aud.on && ((hear.knob && ms > HEAR_KNOB_MS) || plat_sd_state() != 1 ||
                   (aud.on == AUD_FILL && ms > 1000u + HEAR_MS)))
        hear_stop();
#endif
    if (hear.soon && ms >= HEAR_MS && !aud.on) {
        hear.soon = 0;
        hear_file();
    }
}
#if LOOM_CARD
/* the sample knob in the card build: through the factory samples, then the card's files by name (clib.c). A file is
 * shown while the knob turns and taken into one of the project's slots once it rests (card_pick_tick) */
#define CARD_PICK_MS 800u                         /* (a take holds the streams up ~0.6 s: only where the knob
                                                    * really stops, not each file it passes) */
static struct { uint8_t on, trk, inst; uint16_t p; uint32_t pos, t; char name[SMP_NAME]; } cpick;
/* the multisample engine's instrument knob: the .sfz files in the folder of the one it plays (none: the browser's last
 * folder, else the list's first), by name, then none below the first; the file shown while the knob turns, taken
 * (read, its regions loaded) once it rests. Any folder through SEL's browser */
static int inst_dir_is(uint32_t pos, const char *dir)   /* list place pos (from 1) in folder dir ("" or "a/b/") */
{
    char d[FB_NAME * 2];
    return pos >= 1u && pos <= ms_count() && !ms_dir_of(pos - 1u, d, sizeof d) && s_eq(d, dir);
}
static void inst_turn(int trk, int p, int32_t e)
{
    int32_t pos = (int32_t)(cpick.on && cpick.inst && cpick.trk == trk && cpick.p == p ? cpick.pos
                                                                                      : ms_pos(proj.trk[trk].par[p]));
    char dir[FB_NAME * 2];
    if (pos > 0 && ms_dir_of((uint32_t)pos - 1u, dir, sizeof dir))
        dir[0] = 0;
    for (const int32_t s = e < 0 ? -1 : 1; e; e -= s) {
        if (pos == 0) {                            /* (none: the first in the browser's last folder, or the list's) */
            if (s < 0)
                break;
            uint32_t rp[8];
            uint8_t rf[8];
            const int n = cfb.sfz && cfb.dir[0] ? ms_rows(cfb.dir, rp, rf, 8) : 0;
            pos = 1;
            for (int r = 0; r < n; r++)
                if (!rf[r]) {
                    pos = (int32_t)rp[r] + 1;
                    break;
                }
            if (pos > (int32_t)ms_count())
                pos = 0;
            if (pos && ms_dir_of((uint32_t)pos - 1u, dir, sizeof dir))
                dir[0] = 0;
            continue;
        }
        int32_t q = pos + s;                       /* (the next file of this folder: its subfolders' files skipped) */
        for (int k = 0; k < 256 && q >= 1 && q <= (int32_t)ms_count() && !inst_dir_is((uint32_t)q, dir); k++)
            q += s;
        if (q >= 1 && q <= (int32_t)ms_count() && inst_dir_is((uint32_t)q, dir))
            pos = q;
        else if (s < 0)
            pos = 0;                               /* (below the folder's first: none) */
        else
            break;
    }
    cpick.on = 0;
    if (pos == 0) {
        set_tp(trk, p, 0);
        return;
    }
    if (ms_list_name((uint32_t)pos - 1u, cpick.name))
        return;
    cpick.on = cpick.inst = 1;
    cpick.trk = (uint8_t)trk;
    cpick.p = (uint16_t)p;
    cpick.pos = (uint32_t)pos;
    cpick.t = plat_ms();
}
static void card_turn(int trk, int p, int32_t e)
{
    const int32_t n = smp_factory() + (int32_t)clib_count();
    int32_t pos = (int32_t)(cpick.on && cpick.trk == trk && cpick.p == p ? cpick.pos : lcard_pos(proj.trk[trk].par[p]));
    const int32_t was = pos;                       /* (at the end already: not heard again) */
    for (const int32_t s = e < 0 ? -1 : 1; e; e -= s) {   /* (a step at a time, over factory samples not on the card) */
        int32_t q = pos + s;
        while (q >= 0 && q < smp_factory() && !lcard_fact_have(q))
            q += s;
        if (q < 0 || q >= n)
            break;
        pos = q;
    }
    cpick.on = 0;
    if (pos < smp_factory()) {
        set_tp(trk, p, pos);
        if (pos != was)
            hear_soon((uint32_t)pos, 1);
        return;
    }
    if (clib_name((uint32_t)pos - smp_factory(), cpick.name))
        return;
    cpick.on = 1;
    cpick.inst = 0;
    cpick.trk = (uint8_t)trk;
    cpick.p = (uint16_t)p;
    cpick.pos = (uint32_t)pos;
    cpick.t = plat_ms();
    if (pos != was)
        hear_soon((uint32_t)pos, 1);
}
/* the card's files browser (pages.c cfb, draw_fb): opened by SEL on a sample knob's row of the SEL list */
static uint8_t cfb_page;                           /* (the page it was opened on: another closes it) */
static void fb_pick_pos(uint32_t pos)              /* the row of the file at list place pos, picked (none: the first) */
{
    cfb.sel = (int16_t)(cfb.up && cfb.n > 1 ? 1 : 0);
    for (int r = cfb.up; r < cfb.n; r++)
        if (!cfb.fold[r] && cfb.pos[r] == pos)
            cfb.sel = (int16_t)r;
    fb_scroll();
}
static void fb_open(int trk, int p)
{
    clib_rec_t r;
    int32_t at = -1;
    if (plat_sd_state() != 1) {
        say_no_bb(S_NO_CARD, S_PUT_THE_M_CARD_IN);
        return;
    }
    cfb.trk = (uint8_t)trk;
    cfb.p = (uint16_t)p;
    cfb.dir[0] = 0;
    cfb.sfz = tp_info_par(p, proj.trk[trk].par)->kind == PK_INST;   /* (an instrument knob: the .sfz files) */
    if (cfb.sfz) {                                 /* (the instrument in use: its folder open, it picked) */
        const uint32_t q = ms_pos(proj.trk[trk].par[p]);
        if (q && !ms_dir_of(q - 1u, cfb.dir, sizeof cfb.dir))
            at = (int32_t)q - 1;
    } else {                                       /* (the file in use: its folder open, it picked) */
        const int v = proj.trk[trk].par[p];
        const int i = v >= smp_factory() ? clib_pos(v - smp_factory()) : -1;
        if (i >= 0 && !clib_get((uint32_t)i, &r)) {
            uint32_t n = 0, e = 0;
            while (r.path[n]) {
                if (r.path[n] == '/')
                    e = n + 1u;
                n++;
            }
            if (e < sizeof cfb.dir) {
                memcpy(cfb.dir, r.path, e);
                cfb.dir[e] = 0;
            }
            at = i;
        }
    }
    fb_load();
    if (!cfb.n && cfb.dir[0]) {                    /* (its folder gone: the samples folder) */
        cfb.dir[0] = 0;
        fb_load();
    }
    if (!cfb.n) {
        if (cfb.sfz)
            say_no_bb(S_NO_INSTRUMENTS, S_SFZ_IN_SAMPLES);
        else
            say_no_bb(S_NO_SAMPLES, S_WAVS_GO_IN_SAMPLES);
        return;
    }
    fb_pick_pos(at < 0 ? 0xFFFFFFFFu : (uint32_t)at);
    cfb_page = ui.page;
    cfb.on = 1;
}
static void fb_hear(void)                          /* the row picked, if it is a sample (an instrument: many files) */
{
    hear_stop();
    if (!cfb.sfz && cfb.sel >= cfb.up && cfb.sel < cfb.n && !cfb.fold[cfb.sel])
        hear_soon(cfb.pos[cfb.sel] + (uint32_t)smp_factory(), 0);
}
static void fb_move(int d)
{
    const int was = cfb.sel;
    cfb.sel = (int16_t)clampi(cfb.sel + d, 0, cfb.n > 0 ? cfb.n - 1 : 0);
    fb_scroll();
    if (cfb.sel != was)                            /* (turned on past the list's end: what plays plays on) */
        fb_hear();
}
static void fb_up(void)                            /* up a folder, the one left picked */
{
    char was[FB_NAME], t[FB_NAME];
    uint32_t n = 0, a;
    hear_stop();
    while (cfb.dir[n])
        n++;
    if (!n)
        return;
    a = n - 1u;                                    /* (its "/") */
    while (a && cfb.dir[a - 1u] != '/')
        a--;
    was[0] = 0;
    s_cat(was, fb_dir_name());
    cfb.dir[a] = 0;
    fb_load();
    cfb.sel = 0;
    for (int r = cfb.up; r < cfb.n; r++)
        if (cfb.fold[r]) {
            fb_row_name(r, t, sizeof t);
            if (s_eq(t, was)) {
                cfb.sel = (int16_t)r;
                break;
            }
        }
    fb_scroll();
}
static void fb_enter(void)
{
    const int r = cfb.sel;
    if (r >= cfb.n)
        return;
    if (cfb.up && r == 0) {
        fb_up();
        return;
    }
    if (cfb.fold[r]) {
        char t[CLIB_PATH];
        uint32_t n = 0, k = 0;
        fb_row_name(r, t, sizeof t);
        while (cfb.dir[n])
            n++;
        while (t[k])
            k++;
        if (n + k + 2u > sizeof cfb.dir) {
            say_no_bb(S_TOO_DEEP, S_A_SHORTER_FOLDER_NAME);
            return;
        }
        memcpy(cfb.dir + n, t, k);
        cfb.dir[n + k] = '/';
        cfb.dir[n + k + 1u] = 0;
        fb_load();
        cfb.sel = (int16_t)(cfb.n > 1 ? 1 : 0);
        fb_scroll();
        fb_hear();                                 /* (its first file, if the folder starts with one) */
        return;
    }
    if (cfb.sfz) {                                 /* an instrument: read, its regions loaded in the background */
        const int v = ms_take(cfb.pos[r], cfb.trk);
        if (v < 0)
            say_no_bs(v == -12 ? S_NO_INSTRUMENT_LEFT : v == -20 ? S_NO_REGIONS_LEFT : S_CAN_T_READ, cfb.full);
        else
            set_tp(cfb.trk, cfb.p, v), name_from(cfb.trk, cfb.p, cfb.full);
        cfb.usev = -1;                             /* (the row in use looked up again: a new file often keeps the
                                                    * instrument's value) */
        return;
    }
    {                                              /* a file: taken for the knob (loaded in the background) */
        const int v = lcard_take(cfb.pos[r]);
        if (v < 0)
            say_no_bs(v == -12 ? S_NO_SLOT_LEFT : v == -8 ? S_FLASH_FULL : S_CAN_T_READ, cfb.full);
        else
            set_tp(cfb.trk, cfb.p, v), name_from(cfb.trk, cfb.p, cfb.full);
        cfb.usev = -1;                             /* (... a slot's value kept for its new file too) */
    }
}
static void fb_done(void)                          /* the browser shut: the lists' files it kept open closed */
{
    cfb.on = 0;
    hear_stop();
    clib_rows_done();
    ms_list_done();
}
static void fb_back(void)
{
    if (cfb.dir[0])
        fb_up();
    else
        fb_done();                                 /* (the SEL list again) */
}
const char *card_pick_name(int trk, int p) { return cpick.on && cpick.trk == trk && cpick.p == p ? cpick.name : 0; }
static void card_pick_tick(void)
{
    if (!cpick.on || plat_ms() - cpick.t < CARD_PICK_MS)
        return;
    cpick.on = 0;
    if (cpick.inst) {                              /* (an instrument: its .sfz read, its regions loading) */
        const int v = ms_take(cpick.pos - 1u, cpick.trk);
        if (v < 0)
            say_no_bs(v == -12 ? S_NO_INSTRUMENT_LEFT : v == -20 ? S_NO_REGIONS_LEFT : S_CAN_T_READ, cpick.name);
        else
            set_tp(cpick.trk, cpick.p, v), name_from(cpick.trk, cpick.p, cpick.name);
        return;
    }
    const int v = lcard_take(cpick.pos - smp_factory());
    if (v < 0)
        say_no_bs(v == -12 ? S_NO_SLOT_LEFT : v == -8 ? S_FLASH_FULL : S_CAN_T_READ, cpick.name);
    else
        set_tp(cpick.trk, cpick.p, v), name_from(cpick.trk, cpick.p, cpick.name);
}
#endif
/* a track's parameter turned by e: its value then (the centre catch on a centred one) */
/* a sample knob turned by e: a step a slot, past the empty ones (the breaks not added, user slots with nothing: issue
 * 67), staying on the last one there. A sound that has an empty one keeps it (its name and what to do are shown) */
static __attribute__((noinline)) int smp_turn(int v, int32_t e)
{
    const int d = e > 0 ? 1 : -1, m = smp_slots();
    for (int32_t s = e > 0 ? e : -e; s > 0; s--) {
        int n = v + d;
        while (n >= 0 && n < m && (!smp_get(n) || smp_dup(n)))   /* (a slot a factory place shows: there once) */
            n += d;
        if (n < 0 || n >= m)
            break;
        v = n;
    }
    return v;
}
static int smp_there(int v)                      /* a random sample: v if it is there, else the next one there (up, then
                                                  * down: issue 67) */
{
    if (smp_get(v) && !smp_dup(v))
        return v;
    const int n = smp_turn(v, 1);
    return n != v ? n : smp_turn(v, -1);
}
static int tp_turn(int trk, int p, int k, int32_t e)
{
    const int v = proj.trk[trk].par[p], nv = v + (int)e;
    if (tp_info_par(p, proj.trk[trk].par)->kind == PK_SAMPLE) {
        const int n = smp_turn(v, e);
        if (n != v)                              /* (at the end already: not heard again) */
            hear_soon((uint32_t)n, 1);           /* (a held step's: its key is down, so hear_tick lets it go) */
        return n;
    }
    return tp_centred(trk, p) ? centre_catch(k, v, nv, 64) : nv;
}
/* HOME held, a knob turned: that knob back to its default, said ("melodic", "off"): a track's parameter tp_info's (a
 * pan its centre), an effect's knob the effect's own, its mix the slot's when picked (a send's return its level's),
 * a master value a new project's (the filters: off). 0: not such a knob (Arrange's KNOB 1, the tempo's tenths; Song,
 * the steps, Setup, the lists ...): the knob as without HOME */
static __attribute__((noinline)) int knob_reset(int k)
{
    int trk = sel_trk(), pg = ui.page, p;
    knob_t kk[4];
    if (sl_page()) {
        if (!sl_reset(k))
            return 1;
    } else if (kp_page(trk, pg))
        kp_knob(k, 0);
    else if (slot_pg(pg) >= 0 || (pg == P_ENGINE && is_fx(trk))) {   /* a slot's three knobs and its mix */
        uint8_t mp[NTP];
        int st, q, v;
        const int sp = slot_pg(pg) >= 0 ? pg : fx_pg(trk), j = k == 3 ? SL_MIX : SL_K1 + k;
        const uint8_t *par = slot_vals(sp, mp, &st, &q);
        const int ef = par[TP_SLOT[q][SL_EF]];
        if (j != SL_MIX && txt0(TXT(tp_info_par(TP_SLOT[q][j], par)->name)) == '-')
            return 1;                            /* (no such knob) */
        v = j != SL_MIX ? EFX[ef].def[k] : st < 0 ? project_master_def(MS_CMIX)
                                         : is_fx(st) ? tp_info_par(TP_LEVEL, par)->def : 127;   /* (100 %, as a
                                                                  * new track's: insert 1 went to 79 %, #112) */
        slot_put(sp, j, v);
    } else if (pg == P_MASTER || pg == P_MFILT || pg == P_MASTER3 || (pg == P_THROWS && k > 0)) {
        const int m = mst_m(pg, k);
        master_to(m, project_master_def(m));
    } else if (pg == P_SENDS || (pg >= P_ENGINE && pg <= P_MIX && pg != P_THROWS && pg != P_WEAVE &&
                                 (!is_aux(trk) || pg == P_MIX))) {   /* a track's parameter (as knob_do finds it) */
        if (pg == P_SENDS)
            trk = inst_trk();
        if (pg == P_PLAYERS3 && k == 3 && !is_aux(trk) && pl_type(trk) == PL_ARP) {
            undo_sound(trk);
            arp_steps_set(trk, ARP_STEPS);
            mark_dirty();
        }
        p = tp_page_param(pg, k, trk);
        if (p < 0 && !(pg == P_PLAYERS3 && k == 3))
            return 1;
        if (p < 0) {                             /* (the arp's STEPS: said below) */
        } else if (!is_aux(trk) && !is_midi(trk) && (p == TP_LX || p == TP_LDEST) && lfo_aims(proj.trk[trk].par)) {
            const int o = proj.trk[trk].par[TP_LDEST];   /* (the target: the cutoff; the start: on each note) */
            lfo_put(trk, p == TP_LX ? LD_FILTER | (o & LD_FREE) : o & 3, p == TP_LX ? 0 : proj.trk[trk].par[TP_LX]);
        } else
            set_tp(trk, p, tp_info_par(p, proj.trk[trk].par)->def);
    } else
        return 0;
    memset(kk, 0, sizeof kk);
    page_knobs(kk);
    say(kk[k].name ? kk[k].name : T(RESET), kk[k].val);
    return 1;
}
static void knob_do(int k, int32_t e)
{
    int trk = sel_trk(), p;
    const int32_t one = e;
    e = accel(EN_K1 + k, e);
    touch(k);
    if (home_held())                             /* (HOME as shift: its release opens no page) */
        ui.btn_used |= 1u << B_HOME;
    if ((ui.btn >> B_SEL & 1u) && !lst.open && !ui.ask && (ui.page != P_MOD || ui.sel_steps)) {   /* SEL held: the knob's automation
                                                                                * cleared */
        knob_clear(k);
        return;
    }
    if (home_held() && !lst.open && !ui.ask && !ui.lockpg && !ui.trickpg && !(steps_page(ui.page) && ui.held) &&
        knob_reset(k))                           /* HOME held: the knob's default (not a held step's: SEL clears) */
        return;
    if (rec_settings()) {
        rec_knob(k, e);
        return;
    }
    if (ui.lockpg) {
        lock_knob(k, e);
        return;
    }
    if (ui.trickpg) {
        trick_knob(k, e);
        return;
    }
    if (steps_page(ui.page) && ui.held) {
        if (!ui.held_pg)
            step_knob(k, k == 3 && sel_trk() == AUX_PUNCH ? one : e);
        else if (!k)
            step_knob(4, one);                   /* (a tick a click, however fast) */
        return;
    }
    if (ui.page == P_MOD) {
        mod_knob(k, e, one);
        return;
    }
    if (sl_page()) {
        sl_knob(k, e);
        return;
    }
    if (slot_pg(ui.page) >= 0 || (ui.page == P_ENGINE && is_fx(trk))) {   /* a slot's knobs: its three, its mix */
        slot_turn(slot_pg(ui.page) >= 0 ? ui.page : fx_pg(trk), k == 3 ? SL_MIX : SL_K1 + k, e);
        return;
    }
    if (kp_page(trk, ui.page) && !drum_held()) {
        kp_knob(k, k == 0 ? (e > 0) - (e < 0) : e);
        return;
    }
    if (k == 1 && drum_held()) {                 /* a kit's black key held: its length */
        drum_len_turn((int)e);
        return;
    }
    switch (ui.page) {
    case P_ARRANGE: arrange_knob(k, e); return;
    case P_SONG:    song_knob(k, e); return;
    case P_STEPS:   steps_knob(k, e, one); return;
    case P_BAR:     bar_knob(k, e); return;
    case P_EUC:     eu_knob(k, e); return;
    case P_MASTER: case P_MFILT: case P_MASTER3: master_knob(k, e); return;
    case P_SETUP:   setup_knob(k, e); return;
    case P_STATUS:  debug_knob(k, e); return;
    case P_GLFO:    glfo_knob(k, e); return;
    case P_VOICES:  return;
    case P_THROWS:
        if (k == 0)
            set_tp(AUX_PUNCH, TP_E1, clampi(proj.trk[AUX_PUNCH].par[TP_E1] + (e > 0 ? 1 : -1), 0, 1));
        else
            master_knob(k, e);
        return;
    case P_WEAVE:
        weave_set(trk, k == 0 ? clampi(wv_from(trk) + (e > 0 ? 1 : -1), 0, NSEQT) : -1,
                  k == 1 ? clampi(wv_pat(trk) + (e > 0 ? 1 : -1), 0, NPATT - 1) : -1,
                  k == 2 ? clampi(wv_rule(trk) + (e > 0 ? 1 : -1), 0, NWV - 1) : -1);
        if (k == 3 && wv_from(trk)) {            /* PLAYS: always, or only on the WEAVE track */
            proj.trk[trk].rsv[3] = (uint8_t)((proj.trk[trk].rsv[3] & ~1u) | (e > 0));
            weave_set(trk, -1, -1, -1);          /* (applied, marked unsaved) */
        }
        return;
    default:
        break;
    }
    if (ui.page == P_SENDS)
        trk = inst_trk();
    else if (is_aux(trk) && ui.page != P_MIX) {
        aux_knob(trk, k, e);
        return;
    }
    if (ui.page == P_PLAY2 && k == 0 && grp_knob(trk)) {   /* GROUP: drums or melodic (trk_drums) */
        const int d = e > 0;
        if (d != trk_drums(trk)) {
            proj.trk[trk].rsv[3] = (uint8_t)((proj.trk[trk].rsv[3] & ~(3u << GRP_SHIFT)) | (d ? 1u : 2u) << GRP_SHIFT);
            say_bb(S_GROUP, d ? S_DRUMS_2 : S_MELODIC_2);
            mark_dirty();
        }
        return;
    }
    if (ui.page == P_PLAYERS3 && k == 1 && pl_type(trk) == PL_ARP) {   /* the arp's KEYS: notes or chords */
        if ((e > 0) != arp_chords(trk)) {
            proj.trk[trk].rsv[3] ^= ARP_CHORDS;
            say_bb(S_KEYS, e > 0 ? S_CHORDS : S_NOTES_2);
            mark_dirty();
        }
        return;
    }
    if (ui.page == P_PLAYERS3 && k >= 2 && pl_type(trk) == PL_ARP) {   /* its HITS over its STEPS */
        const int n = arp_steps(trk), h = proj.trk[trk].par[TP_RUP], m = clampi(n + (int)e, 2, ARP_STEPS);
        if (k == 3) {
            if (m != n) {
                undo_sound(trk);
                arp_steps_set(trk, m);
                mark_dirty();
            }
            return;
        }
        e = clampi((h < n ? h : n) + (int)e, 0, n) - h;   /* (hits past the steps play them all: down from there) */
    }
    p = tp_page_param(ui.page, k, trk);
    if (p < 0)
        return;
#if LOOM_CARD
    if (!is_aux(trk)) {
        const int kd = tp_info_par(p, proj.trk[trk].par)->kind;
        if (kd == PK_SAMPLE || kd == PK_INST) {
            (kd == PK_SAMPLE ? card_turn : inst_turn)(trk, p, e);
            return;
        }
    }
#endif
    if (!is_aux(trk) && (p == TP_LX || p == TP_LDEST) && lfo_aims(proj.trk[trk].par)) {
        int m = proj.trk[trk].par[TP_LDEST], x = proj.trk[trk].par[TP_LX];
        lfo_turn(proj.trk[trk].par, p, e, &m, &x);
        lfo_put(trk, m, x);
        if (p == TP_LX && seq.rec && playing() && !is_aux(sel_trk()))
            seq_rec_knob(&seq, trk, TP_LDEST, proj.trk[trk].par[TP_LDEST]);
    } else
        set_tp(trk, p, tp_turn(trk, p, k, e));
    if (seq.rec && playing() && !is_aux(sel_trk()))
        seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
}
static void knob(int k, int32_t e)               /* a knob turned by hand: what it changes goes out as its CC */
{
    uint8_t was = cc_hand;
    int tg, p = seq.mod_own && !home_held() && !(ui.btn >> B_SEL & 1u) ? knob_target(k, &tg) : -1, v;
    if (p >= 0 && (v = seq_mod_value(&seq, tg, p)) >= 0) {   /* a MOD lane holds it: the knob takes over from the
                                                  * value playing (its own value, turned, what MOD gives back to) */
        if (tg == MODT_MST)
            proj.master[p % NMS] = (uint8_t)v;
        else
            proj.trk[tg % NALLTRK].par[p % NTP] = (uint8_t)v;
    }
    cc_hand = 1;
    knob_do(k, e);
    cc_hand = was;
}
static void kit_step(int trk, int d);
static void presets(int32_t e)
{
    int trk = sel_trk(), d = e > 0 ? 1 : -1;
    if (lst.open)                                /* a list: SEL runs a row, never a turn (one click of PRESETS ran
                                                  * COPY TO EMPTY) */
        return;
    if (sl_page()) {
        sl_step(d);
        return;
    }
    switch (ui.page) {
    case P_ARRANGE:
        scene_go(scene_next(d), scene_when());
        break;
    case P_SONG:
        song_knob(0, d);
        break;
    case P_EUC:                                  /* a kit: the key whose Euclid the page shows */
        if (is_drum(trk)) {
            ui.dsound = (uint8_t)((ui.dsound + d + DL_NSOUND) % DL_NSOUND);
            say(T(SOUND), nm_at(DL_SOUND_NAME, ui.dsound));
        }
        break;
    case P_STEPS: case P_BAR:
        if (is_drum(trk) && ui.held && kit_mask(pst(tpat(trk), step_shown(ui.held_first)))) {
            uint32_t m = kit_mask(pst(tpat(trk), step_shown(ui.held_first)));   /* a step held: its sounds in turn
                                                                                  * (the knobs reach the one shown) */
            int n = ui.dsound % NDRUM;
            do
                n = (n + d + NDRUM) % NDRUM;
            while (!(m >> n & 1u));
            ui.dsound = (uint8_t)n;
            ui.held_used = 1;
            say(T(SOUND), nm_at(DL_SOUND_NAME, ui.dsound));
        } else if (is_drum(trk)) {
            ui.dsound = (uint8_t)((ui.dsound + d + DL_NSOUND) % DL_NSOUND);
            say(T(SOUND), nm_at(DL_SOUND_NAME, ui.dsound));
        } else if ((ui.btn >> B_SEQ & 1u) && !is_aux(trk))   /* SEQ held (the keys a keyboard): the track's sound */
            preset_step(trk, d);
        else if (is_seqt(trk))
            pattern_pick(trk, cur_pat(trk) + d);
        break;
    case P_MIX:
        track_step(d);
        break;
    case P_FX1: case P_FX2: case P_MASTER2: case P_CHARACTER: case P_INSERT:   /* a slot's effect: the catalog in
                                                  * its groups, the next at its defaults */
        slot_effect(ui.page, 0, d);
        break;
    case P_FILTER: case P_KITF:                  /* the filter type (a kit: the key's; Kit Filter: the bus on / off) */
        if (!is_aux(trk)) {
            const uint8_t *par = proj.trk[trk].par;
            int q = ftype_param(trk, ui.page), n = tp_info_par(q, par)->hi + 1;
            if (is_drum(trk) && q == TP_FTYPE) {
                set_tp(trk, TP_FTYPE, par[TP_FTYPE] == FT_DYNAMIC ? FT_LP24 : FT_DYNAMIC);
                say_bb(S_KIT_FILTER, par[TP_FTYPE] == FT_DYNAMIC ? S_ON_2 : S_OFF);
                break;
            }
            set_tp(trk, q, (par[q] + d + n) % n);
            say_bs(S_FILTER, nm_at(tp_info_par(q, par)->names, par[q] % n));
        }
        break;
    case P_THROWS: case P_WEAVE:
        break;
    case P_MOD: {                                /* the lane picked: its next shape (round: step, linear, ease in,
                                                  * ease out, smooth) */
        const int l = mod_lane_now();
        if (l < 0)
            say_no_bb(S_NO_LANE, mod_none() ? S_TURN_KNOB_1_FOR_A_PATTERN : S_PRESS_SEL_TO_ADD_ONE_2);
        else
            mod_set_shape(l, (lane_shape(&pats.lane[l]) + (d < 0 ? NLS - 1 : 1)) % NLS);
        break;
    }
    default:
        if (is_fx(trk))
            slot_effect(fx_pg(trk), 0, d);
        else if (is_drum(trk) && ui.page >= P_ENGINE && ui.page <= P_PLAYERS3)
            kit_step(trk, d);                    /* (a kit: the next kit, as the other engines' presets, #102; the
                                                  * black keys pick its sound) */
        else if (!is_aux(trk) && ui.page >= P_ENGINE && ui.page <= P_PLAYERS3)
            preset_step(trk, d);
        break;
    }
}

/* ------------------------------------------------------------- lists --- */
static void ask(const char *q, void (*yes)(void))
{
    uint32_t i;
    for (i = 0; i < sizeof ui.ask_q - 1u && q[i]; i++)
        ui.ask_q[i] = q[i];
    ui.ask_q[i] = 0;
    ui.ask = 1;
    ui.ask_yes = yes;
    ui.ask_no = 0;
    ui.msg_until = plat_ms();
}
static void ask_end(int yes)
{
    void (*f)(void) = ui.ask_yes, (*n)(void) = ui.ask_no;
    ui.ask = 0;
    ui.ask_yes = 0;
    ui.ask_no = 0;
    if (yes) {
        lst.open = 0;
        if (f)
            f();
    } else if (n)
        n();
}
/* each button's list (GLO's Setup its own) opens on the row used last: the row itself, found again by what it is
 * (rows come and go: PASTE after a COPY), until the FM-1 is switched off */
static struct { const char *name; uint8_t kind, id, ok; } lst_mem[NPAGE_BTN + 1];
static uint8_t held_act;                          /* a held step's list: the action run last (not a REMOVE row: those
                                                   * name the step's own notes); 0: none yet */
static const char *list_sec;                    /* the reader: the section it named last (said again on entering
                                                 * another) */
static int list_key(void)                         /* -1: not kept (a held step's list, a submenu, a Bluetooth list) */
{
    if (lst.bt || lst.sub || (steps_page(ui.page) && ui.held && is_seqt(sel_trk())))
        return -1;
    return page_group(ui.page);
}
static void list_mark(void)
{
    int k = list_key();
    if (k < 0 || !lst.n)
        return;
    lst_mem[k].name = lst.row[lst.sel].name;
    lst_mem[k].kind = lst.row[lst.sel].kind;
    lst_mem[k].id = lst.row[lst.sel].id;
    lst_mem[k].ok = 1;
}
static int list_pickable(int r) { return lst.row[r].kind != LK_NOTE && lst.row[r].kind != LK_HEAD; }
static void list_first(void)                      /* the first row that can be picked */
{
    for (int r = 0; r < lst.n; r++)
        if (list_pickable(r)) {
            lst.sel = (uint8_t)r;
            return;
        }
}
static void list_scroll(int open);
static void list_enter(int sm)                    /* SEL on a submenu's row: it opens, on its first row */
{
    lst.sub = (uint8_t)sm;
    lst.sel = lst.top = 0;
    list_sec = 0;
    list_build();
    list_first();
    list_scroll(1);
}
/* HOME in a list: up one (a device list to BLUETOOTH, a submenu to the list it came from, on its row); at the top,
 * the list closes */
static void list_back(void)
{
    const int bt_was = lst.bt, sub_was = lst.sub;
    if (bt_was)
        lst.bt = 0;
    else if (sub_was)
        lst.sub = (uint8_t)sm_parent(sub_was);
    else {
        lst.open = 0;
        return;
    }
    lst.sel = lst.top = 0;
    list_sec = 0;
    list_build();
    list_first();
    for (int r = 0; r < lst.n; r++)
        if (bt_was ? lst.row[r].kind == LK_ACTION && lst.row[r].id == (bt_was == 1 ? A_BT_ADEV : A_BT_DEVICE)
                   : sub_was == SM_LFOT ? lst.row[r].kind == LK_KNOB && lst.row[r].id == (P_LFO << 2 | 3)
                                        : lst.row[r].kind == LK_MENU && lst.row[r].id == sub_was) {
            lst.sel = (uint8_t)r;
            break;
        }
    list_scroll(1);
}
/* the engines in the picker's order, midi always last: an engine is saved by its number (a new one goes last in
 * synth.h's enum), its place in the picker is here (a new one before midi) */
static const uint8_t EG_ORDER[NENGINE] = {EG_KNIT, EG_RAYON, EG_JACQUARD, EG_BELLOWS, EG_TARTAN, EG_CANE,
                                          EG_LACE, EG_VOILE, EG_SAMPLE, EG_SLICE, EG_TULLE, EG_MULTI, EG_DRUMLINE,
                                          EG_ACID, EG_MIDI};
#define EG_MULTI_AT 11                           /* multi's place in it */
static int eg_step(int e, int d)
{
    int i = 0;
    while (i < NENGINE - 1 && EG_ORDER[i] != e)
        i++;
    i = clampi(i + d, 0, NENGINE - 1);
#if !LOOM_CARD
    if (EG_ORDER[i] == EG_MULTI)                 /* (multi: the card build's) */
        i = clampi(i + (d < 0 ? -1 : 1), 0, NENGINE - 1);
#endif
    return EG_ORDER[i];
}
static void say_engine(int eg)                   /* "ENGINE 3/14 jacquard": where it is in the picker (#204), as an effect's */
{
    char t[24];
    int i = 0;
    while (i < NENGINE - 1 && EG_ORDER[i] != eg)
        i++;
#if LOOM_CARD
    i++;
#else
    i += i < EG_MULTI_AT;                        /* (multi, the card build's, is not counted) */
#endif
    s_num_s(s_cat(num_s((uint32_t)i, t), "/"), NENGINE - !LOOM_CARD, " ");
    s_cat(t + s_len(t), nm_at(EG_NAME, eg));
    say_bs(S_ENGINE, t);
}
static void list_open(void)
{
    met_from = 0xFF;
    int a = -1, k;
    if (steps_page(ui.page) && ui.held && pat_none(sel_trk()))
        step_selection_discard(smv.keys ? smv.keys : ui.held);
    lst.open = 1;
    lst.bt = 0;
    lst.sub = SM_TOP;
    if (steps_page(ui.page) && ui.held && is_seqt(sel_trk())) {
        lst.step_sel = 1;
        step_sel_begin(smv.keys ? smv.keys : ui.held);
    }
    lst.sel = lst.top = 0;
    list_sec = 0;
    ui.pick_engine = proj.trk[sel_trk()].par[TP_ENGINE] % NENGINE;
    if (PAGE_BTN[page_group(ui.page)].btn == B_GLO && proj_slot < NPROJ)   /* SAVE TO starts on the slot open */
        ui.pick_save = proj_slot;
    list_build();
    if (!lst.n) {
        lst.open = 0;
        say_no_bb(S_LIST, S_NOTHING_HERE);
        return;
    }
    k = list_key();
    if (k >= 0 && lst_mem[k].ok && lst_mem[k].id != A_EFFECT)   /* the row used last (a slot's effects: the one in use) */
        for (int r = 0; r < lst.n && a < 0; r++)
            if (lst.row[r].kind == lst_mem[k].kind && lst.row[r].id == lst_mem[k].id &&
                (lst.row[r].name == lst_mem[k].name || s_eq(lst.row[r].name, lst_mem[k].name)))
                a = r;
    if (k < 0 && !lst.bt && held_act)            /* a held step's list: the action used last (CLEAR STEP, ...) */
        for (int r = 0; r < lst.n && a < 0; r++)
            if (lst.row[r].kind == LK_ACTION && lst.row[r].id == held_act)
                a = r;
    for (int r = 0; r < lst.n && a < 0; r++)
        if (lst.row[r].id == A_EFFECT && lst.row[r].kind == LK_ACTION && lst.row[r].val[0] == 'i')
            a = r;
    if (a < 0)                                   /* or the first row (the actions first, the knobs after) */
        list_first();
    else
        lst.sel = (uint8_t)a;
    list_scroll(1);
}
static void list_move(int d)
{
    int s = lst.sel, t, dir = d > 0 ? 1 : -1;
    list_build();
    if (!lst.n)
        return;
    t = clampi(s + d, 0, lst.n - 1);
    while (t > 0 && t < lst.n - 1 && !list_pickable(t))   /* (a section's name, a Bluetooth list's first line: never
                                                         * picked) */
        t += dir;
    if (!list_pickable(t))
        t = s < lst.n ? s : lst.n - 1;
    for (int r = 0; r < lst.n && !list_pickable(t); r++)
        if (list_pickable(r))
            t = r;
    lst.sel = (uint8_t)t;
    list_scroll(0);
    list_mark();
}
static int list_follow_trk(void)
{
    char nb[TXT_MAX];
    const char *nm = txt(lst.row[lst.sel].name, nb);
    if (nm[0] == 'T' && nm[1] >= '1' && nm[1] <= '8' && nm[2] == ' ')
        return nm[1] - '1';
    return sel_trk();
}
static int list_cc_knob(void)                    /* A_MIDI_CC's row ("KNOB 3 CC"): its knob, 0..7 */
{
    char nb[TXT_MAX];
    return (txt(lst.row[lst.sel].name, nb)[5] - '1') & 7;
}
/* HOME + ALGORITHM on a SEL list row that holds a sound's or the master's value: its default, as a knob's (#99).
 * 0: not such a row (a choice, a setting: it turns as without HOME) */
static int list_reset(int id)
{
    int t = sel_trk(), q;
    switch (id) {
    case A_K1LEVEL: q = TP_K1CUT; break;
    case A_KSWTO: q = TP_KSWTO; break;
    case A_PLAYMODE: q = is_drum(t) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_MODE) : TP_SLGATED; break;
    case A_FTYPE: q = is_drum(t) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE) : ftype_param(t, ui.page); break;
    case A_ME_TGT1: case A_ME_SUS1: case A_ME_LOOP1: case A_ME_TGT2: case A_ME_SUS2: case A_ME_LOOP2:
        q = TP_ME((id - A_ME_TGT1) / 3, ME_ROW[(id - A_ME_TGT1) % 3]);
        break;
    case A_FX_HP: case A_FX_LP: case A_FX_SEND: {
        static const uint8_t FXQ[3] = {TP_FENV, TP_CUT, TP_SEND2};
        t = list_slot_pg() == P_FX2 ? AUX_FX2 : AUX_FX1;
        q = FXQ[id - A_FX_HP];
        break;
    }
    case A_KNOTE: q = TP_KNOTE; break;
    case A_MIDI_CC: q = midi_cc_par(list_cc_knob()); break;
    case A_FOLLOW: t = list_follow_trk(); q = TP_BRAIN; break;
    case A_PUMP_BY: case A_PUMP_REL: case A_PUMP_ACC: case A_LEVEL: {
        static const uint8_t MID[4] = {MS_PUMP_BY, MS_PUMP_REL, MS_PUMP_ACC, MS_LEVEL};
        master_to(MID[id - A_PUMP_BY], project_master_def(MID[id - A_PUMP_BY]));
        return 1;
    }
    default: return 0;
    }
    set_tp(t, q, tp_info_par(q, proj.trk[t].par)->def);
    return 1;
}
static void list_change_do(int32_t e)
{
    int d = e > 0 ? 1 : -1, id, trk = sel_trk();
    list_build();
    if (!lst.n || lst.row[lst.sel].off)          /* (a row not usable now: nothing to change) */
        return;
    id = lst.row[lst.sel].id;
    if (lst.row[lst.sel].kind == LK_KNOB) {
        uint8_t keep = ui.page;
        ui.page = (uint8_t)(id >> 2);
        if (home_held()) {                        /* HOME held: its default, as on the page's own knobs (#99) */
            ui.btn_used |= 1u << B_HOME;
            if (knob_reset(id & 3)) {
                ui.page = keep;
                ui.touched = -1;
                return;
            }
        }
        knob(id & 3, e);
        ui.page = keep;
        ui.touched = -1;
        return;
    }
    if (lst.row[lst.sel].kind != LK_PICK)
        return;
    if (home_held()) {                            /* HOME held: a value's default (#99) */
        ui.btn_used |= 1u << B_HOME;
        if (list_reset(id))
            return;
    }
    for (uint32_t i = 0; i < sizeof BIT_SET / sizeof BIT_SET[0]; i++)
        if (BIT_SET[i].id == id) {
            const bit_set_t *b = &BIT_SET[i];
            if ((d > 0) ^ b->inv)
                proj.rsv[b->rsv] |= b->bit;
            else
                proj.rsv[b->rsv] &= (uint8_t)~b->bit;
            if (id == A_LOOP_FREE)
                seq.loop_free = (uint8_t)((proj.rsv[2] & LOOP_FREE) != 0);
            mark_dirty();
            if (id == A_AUTOSAVE && !playing() && proj_slot < NPROJ)
                save_project(proj_slot);
            return;
        }
    {   /* simple uint8_t wrap/clamp pickers (flags: bit 0 = wrap, bit 1 = mark_dirty, bit 2 = mod n first) */
        static const struct { uint8_t *p; uint8_t id, n, flags; } UPICK[] = {
            {&ui.pick_clear,  A_CLEAR,       3,             4},
            {&ui.pick_paste,  A_PASTE,       2,             0},
            {&ui.sl_start,    A_SL_START,    4,             0},
            {&ui.pick_slot,   A_SAVE_PRESET, NUSER_PRESETS, 1},
            {&ui.pick_kslot,  A_SAVE_KIT,    NUSER_KITS,    1},
            {&ui.pick_save,   A_SAVE_TO,     NPROJ,         1},
            {&proj.usb_full,  A_USB_AUDIO,   3,             2},
        };
        if (id == A_KIT) {                        /* KIT: the kits, custom first when edited; heard when the knob
                                                   * rests (#78) */
            if (!kaud.on && !kaud.soon) {
                kaud.from = ui.pick_kit;
                kaud.cust = (uint8_t)(is_drum(trk) && kit_stored(trk) >= NKITS);
            }
            const int n = NKITS + kaud.cust, v = ui.pick_kit < n ? ui.pick_kit : 0;
            ui.pick_kit = (uint8_t)((v + d % n + n) % n);
            if (is_drum(trk) && audition()) {
                kaud.soon = 1;
                kaud.t = plat_ms();
            }
            return;
        }
        for (uint32_t i = 0; i < sizeof UPICK / sizeof UPICK[0]; i++)
            if (UPICK[i].id == id) {
                const uint8_t n = UPICK[i].n, fl = UPICK[i].flags;
                int v = *UPICK[i].p;
                if (fl & 4)
                    v = v < n ? v : (id == A_CLEAR ? v % n : 0);
                v = fl & 1 ? (v + d + n) % n : clampi(v + d, 0, n - 1);
                if ((fl & 2) && (id != A_USB_AUDIO || v != *UPICK[i].p))
                    mark_dirty();
                *UPICK[i].p = (uint8_t)v;
                return;
            }
    }
    switch (id) {
    case A_ENGINE: ui.pick_engine = (uint8_t)eg_step(ui.pick_engine, d); break;
    case A_ROTATE: case A_SHIFT: {               /* how far: never 0 (left / down past 1 goes to -1) */
        int8_t *v = id == A_ROTATE ? &ui.pick_rot : &ui.pick_shift;
        int m = id == A_ROTATE ? 16 : 24, n = pick_amount(*v) + d;
        if (n == 0)
            n = d;
        *v = (int8_t)clampi(n, -m, m);
        break;
    }
    case A_MOD_KIND: {                           /* the lane picked: its shape, the next (right) or the one before
                                                  * (left), stopping at the ends */
        const int l = mod_lane_now();
        if (l >= 0)
            mod_set_shape(l, clampi(lane_shape(&pats.lane[l]) + d, 0, NLS - 1));
        break;
    }
    case A_MOD_TTRK: case A_MOD_TPG: case A_MOD_TKNOB:   /* the lane picked to another target */
        mod_retarget_step(id, d);
        break;
    case A_MOD_TRK: case A_MOD_PG: {              /* another track (its first page), another page: its first knob a
                                                  * lane can take */
        uint8_t pl[24];
        int n, pg;
        if (id == A_MOD_TRK) {
            ui.mpick_t = (uint8_t)((ui.mpick_t + d + NTRK + 3) % (NTRK + 3));
            ui.mpick_p = 0;
        } else if ((n = mod_pages(mod_pick_tgt(), pl)) > 0)
            ui.mpick_p = (uint8_t)((ui.mpick_p % n + d + n) % n);
        for (ui.mpick_k = 0; ui.mpick_k < 3 && mod_pick_param(&pg) < 0; ui.mpick_k++)
            ;
        break;
    }
    case A_MOD_KNOB: {                           /* the page's next knob a lane can take */
        int pg;
        for (int i = 0; i < 4; i++) {
            ui.mpick_k = (uint8_t)((ui.mpick_k + d + 4) & 3);
            if (mod_pick_param(&pg) >= 0)
                break;
        }
        break;
    }
    case A_PRESET: ui.pick_preset = (uint16_t)((ui.pick_preset + d + NPRESETS) % (NPRESETS ? NPRESETS : 1)); break;
    case A_BT_AUDIO:
        if (bt.want != (uint8_t)(d > 0))
            bt_audio_set(d > 0);
        break;
    case A_BT_MIDI:
        if (bt.midi != (uint8_t)(d > 0))
            bt_midi_set(d > 0);
        break;
    case A_BT_FORGET: {
        int n = 0;
        while (n < 4 && BTA(known)(n, 0))
            n++;
        ui.pick_bt = (uint8_t)(n ? (ui.pick_bt + d + n) % n : 0);
        break;
    }
#if FM1B_USB_HOST
    case A_USB_HOST:                             /* USB PORT: the FM-1's setting, saved (every start the computer's
                                                  * first all the same: app.c drive_poll); standard: CARD the m-card */
        proj.rsv[9] = (uint8_t)(d > 0 ? proj.rsv[9] | USB_HOST_ON : proj.rsv[9] & ~(USB_HOST_ON | DRIVE_USB));
        port_saved();
        app_usb_port();
        break;
#endif
#if FM1B_USB_DRIVE
    case A_CARD:                                 /* CARD, with USB PORT host: the m-card (MIDI devices on the port) or
                                                  * a USB drive */
        proj.rsv[9] = (uint8_t)(d > 0 ? proj.rsv[9] | DRIVE_USB | USB_HOST_ON : proj.rsv[9] & ~DRIVE_USB);
        port_saved();
        app_usb_port();
        break;
#endif
    case A_COUNT_IN:
        proj.rsv[0] = (uint8_t)((proj.rsv[0] & 0xF0u) | (uint32_t)clampi(count_in() + d, 0, NCIN - 1));
        mark_dirty();
        break;
    case A_SYNC:                                 /* (rsv[9]'s high four bits: SYNC_MS's index, 0 auto) */
        proj.rsv[9] = (uint8_t)((proj.rsv[9] & (SYNC_AT - 1u)) | (uint32_t)clampi((int)(proj.rsv[9] / SYNC_AT) + d, 0, 15) * SYNC_AT);
        mark_dirty();
        break;
    case A_SCENE_AT: {
        const int k = clampi(scene_at() + d, 0, 3);
        proj.rsv[2] = (uint8_t)((proj.rsv[2] & ~SCENES_AT_END) | (k == 3 ? SCENES_AT_END : 0u));
        proj.rsv[3] = (uint8_t)((proj.rsv[3] & ~(SCENES_AT_2 | SCENES_AT_4)) | (k == 1 ? SCENES_AT_2 : k == 2 ? SCENES_AT_4 : 0u));
        mark_dirty();
        break;
    }
    case A_AUDITION:
        proj.rsv[9] = (uint8_t)((proj.rsv[9] & ~(AUD_ALWAYS | AUD_NEVER)) |
                                (uint32_t)((clampi(audition() + d, 0, 2) + 2) % 3) * AUD_ALWAYS);
        mark_dirty();
        break;
    case A_RISE: case A_TAIL: case A_CUT:        /* how the slot picked ends: ENDING, RISER TAIL, LENGTH */
        if (ui.name_slot < pats.song.len) {
            song_slot_t *sl = &pats.song.slot[ui.name_slot];
            undo_arr();
            if (id == A_RISE) {                  /* ENDING: a riser or a cut starts at its shortest */
                const int e = clampi(slot_ending(sl) + d, 0, NENDING - 1);
                if (e != slot_ending(sl)) {
                    sl->rise = e == END_RISER;
                    slot_tail_set(sl, e == END_CUT);
                }
            } else if (id == A_CUT) {            /* LENGTH: the riser's or the cut's */
                if (sl->rise)
                    sl->rise = (uint8_t)clampi(sl->rise + d, 1, NRISE - 1);
                else if (slot_tail(sl))
                    slot_tail_set(sl, clampi(slot_tail(sl) + d, 1, NCUT - 1));
            } else if (sl->rise)
                slot_tail_set(sl, clampi(slot_tail(sl) + d, 0, NTAIL - 1));
            mark_dirty();
        }
        break;
    case A_LOOP_LEAD:                            /* (2, 4, 8 bars; not saved) */
        loop_lead = (uint8_t)(d > 0 ? (loop_lead < 8 ? loop_lead * 2 : 8) : (loop_lead > 2 ? loop_lead / 2 : 2));
        break;
    case A_THEME:
        theme_step(d);
        mark_dirty();
        break;
    case A_LARGE_TYPE:                           /* ("on (reinstall)" while L's data is missing: drawn from B) */
        large_type_set(d > 0);
        mark_dirty();
        break;
    case A_PLAYMODE: {
        int kit = is_drum(trk), q = kit ? TP_DRUM(ui.dsound % DL_NSOUND, DP_MODE) : TP_SLGATED;
        set_tp(trk, q, clampi(proj.trk[trk].par[q] + d, 0, kit ? NPM - 1 : PM_GATED));
        break;
    }
    case A_FTYPE: {                              /* (a kit: the key's, KEY FILTER) */
        int q = is_drum(trk) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE) : ftype_param(trk, ui.page);
        set_tp(trk, q, clampi(proj.trk[trk].par[q] + d, 0, tp_info_par(q, proj.trk[trk].par)->hi));
        break;
    }
    case A_KIT_FILTER:                           /* the kit's bus: on (dynamic) / off */
        set_tp(trk, TP_FTYPE, d > 0 ? FT_DYNAMIC : FT_LP24);
        break;
    case A_ME_TGT1: case A_ME_SUS1: case A_ME_LOOP1: case A_ME_TGT2: case A_ME_SUS2: case A_ME_LOOP2: {
        const int mi = id - A_ME_TGT1, q = TP_ME(mi / 3, ME_ROW[mi % 3]);
        int v = proj.trk[trk].par[q];
        if (mi % 3 == 1)                         /* RELEASE: as a knob */
            v += (int)accel(EN_ALGO, e);
        else if (mi % 3 == 2)                    /* LOOP: on, off */
            v = d > 0;
        else                                     /* TARGET: the next the engine has (off at either end) */
            do
                v = clampi(v + d, 0, menv_targets());
            while (v && v < menv_targets() && !menv_target_ok(proj.trk[trk].par[TP_ENGINE], v - 1));
        if (mi % 3 == 0 && v && !menv_target_ok(proj.trk[trk].par[TP_ENGINE], v - 1))
            v = proj.trk[trk].par[q];              /* (none further that way) */
        set_tp(trk, q, v);
        break;
    }
    case A_SLOT_X1: case A_SLOT_X2: case A_SLOT_X3: case A_SLOT_X4:
        slot_turn(list_slot_pg(), SL_X1 + id - A_SLOT_X1, accel(EN_ALGO, e));
        break;
    case A_K1LEVEL:                              /* knit's osc 1 level (stored as how far down: TP_K1CUT) */
        set_tp(trk, TP_K1CUT, clampi(proj.trk[trk].par[TP_K1CUT] - (int)accel(EN_ALGO, e), 0, 127));
        break;
    case A_KSWTO:                                /* knit's sweep: osc 2's pitch / osc 1's width */
        set_tp(trk, TP_KSWTO, d > 0);
        break;
    case A_FX_HP: case A_FX_LP: case A_FX_SEND: {
        static const uint8_t FXQ[3] = {TP_FENV, TP_CUT, TP_SEND2};
        int ft = list_slot_pg() == P_FX2 ? AUX_FX2 : AUX_FX1, q = FXQ[id - A_FX_HP];
        set_tp(ft, q, proj.trk[ft].par[q] + (int)accel(EN_ALGO, e));
        break;
    }
    case A_MIDI_OUT:
        set_tp(trk, TP_CHAN, (proj.trk[trk].par[TP_CHAN] & ~1) | (d > 0));
        break;
    case A_KNOTE: {                              /* a kit's first MIDI note (synth.h TP_KNOTE): C1 = 0 stored */
        int o = clampi((int8_t)proj.trk[trk].par[TP_KNOTE] + (int)accel(EN_ALGO, e), KNOTE_LO, KNOTE_HI);
        set_tp(trk, TP_KNOTE, (uint8_t)(int8_t)o);
        break;
    }
    case A_MIDI_CH: {                            /* the track's channel, 1..16 (its own: stored as 0) */
        int v = proj.trk[trk].par[TP_CHAN], c = clampi(tp_midi_ch(proj.trk[trk].par, trk) + d, 0, 15);
        set_tp(trk, TP_CHAN, (v & 1) | (c == trk ? 0 : (c + 1) << 1));
        break;
    }
    case A_MIDI_CC: {                            /* a MIDI track's knob's CC, 0..119 ("KNOB 3 CC") */
        int p = midi_cc_par(list_cc_knob());
        set_tp(trk, p, clampi(proj.trk[trk].par[p] + (int)accel(EN_ALGO, e), 0, NMIDI_CC - 1));
        break;
    }
    case A_FOLLOW: {
        int t = list_follow_trk();
        set_tp(t, TP_BRAIN, (proj.trk[t].par[TP_BRAIN] % NBM + d + NBM) % NBM);
        break;
    }
    case A_PUMP_BY: case A_PUMP_REL: case A_PUMP_ACC: case A_LEVEL: {   /* the master out page's list */
        static const uint8_t MID[4] = {MS_PUMP_BY, MS_PUMP_REL, MS_PUMP_ACC, MS_LEVEL};
        int m = MID[id - A_PUMP_BY];
        int v = clampi(proj.master[m] + (m == MS_PUMP_REL || m == MS_LEVEL ? (int)accel(EN_ALGO, e) : d), 0,
                       master_max(m));
        if (v != proj.master[m]) {
            undo_master();
            proj.master[m] = (uint8_t)v;
            engine_master(m, v);
            cc_out_master(m);
            mark_dirty();
        }
        break;
    }
    case A_METER: {                              /* TIME SIGNATURE: the patterns of whole bars with it, each from its
                                                  * length as the list opened (one passed on the way changes nothing) */
        undo_arr();
        if (met_from == 0xFF) {
            met_from = pats.song.meter;
            lens_get(&pats, &met_lens);
        }
        pats.song.meter = (uint8_t)clampi(pats.song.meter + d, 0, NMETER - 1);
        meter_fit(&pats, &met_lens, met_from, pats.song.meter, 1);
        if (ui.bar)
            ui.bar = ui.bar_cut = 0;
        mark_dirty();
        break;
    }
    case A_CPU:                                  /* (saved at once when stopped: the next start reads it, project.c
                                                  * app_cpu_396) */
        if (DEBUG_BUILD && (d > 0) != ((proj.rsv[3] & CPU_396) != 0)) {   /* (a debug build's: releases
                                                  * run at 360 MHz) */
            proj.rsv[3] = (uint8_t)(d > 0 ? proj.rsv[3] | CPU_396 : proj.rsv[3] & ~CPU_396);
            mark_dirty();
            if (!playing() && proj_slot < NPROJ)
                save_project(proj_slot);
            say_bb(d > 0 ? S_CPU_396_MHZ : S_CPU_360_MHZ, (d > 0) == plat_cpu_396() ? S_IN_USE_NOW : S_AFTER_A_RESTART);
        }
        break;
    default: break;
    }
}
static void list_change(int32_t e)               /* a SEL list row changed by hand: its CC (if any) goes out too */
{
    uint8_t was = cc_hand;
    cc_hand = 1;
    list_change_do(e);                            /* (calls knob() for LK_KNOB rows: its own wrapper leaves cc_hand be) */
    cc_hand = was;
}
static void act_clear_notes(void)
{
    tpat_t *tp = tpat(sel_trk());
    undo_keep();
    pat_free(tp);                                  /* (its steps empty: no pages) */
    for (int k = 0; k < NLANE; k++)                /* (a kit's steps' notes: their tunes, their sounds' velocities) */
        if (pats.lane[k].used && pats.lane[k].trk == sel_trk() && pats.lane[k].pat == cur_pat(sel_trk()) &&
            lane_is_note(pats.lane[k].param) && pats.lane[k].param != LANE_EUC)   /* (Euclid's stays: not a step's;
                                                      * PULSES 0 turns it off) */
            lclear(k);
    mark_dirty();
}
static void act_clear_locks(void)
{
    undo_keep();
    pattern_clear_locks(pats.lane, sel_trk(), cur_pat(sel_trk()));
    mark_dirty();
}
/* a track's kind for PASTE: the synth tracks share one, a kit, each aux track its own (each reads a step's notes its way) */
static int pat_kind(int trk) { return is_drum(trk) ? NSEQT : trk < NTRK ? 0 : trk; }
/* copy pattern steps and lanes from (st, sp) to (dt, dp); returns 1 if any lane ran out of room */
__attribute__((noinline))
static int pat_copy_lanes(int st, int sp, int dt, int dp)
{
    int full = 0;
    if (pat_copy(&pats, &pats.pat[dt][dp], &pats.pat[st][sp]))
        pat_no_room = 1;
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == dt && pats.lane[k].pat == dp)
            lclear(k);
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == st && pats.lane[k].pat == sp) {
            int d = lalloc(dt, dp, pats.lane[k].param, lane_page(&pats.lane[k]) * PAGE_STEPS);
            if (d >= 0)
                memcpy(pats.lane[d].val, pats.lane[k].val, PAGE_STEPS);
            else
                full = 1;
        }
    return full;
}
/* PASTE: the pattern copied, its steps and its lanes (locks, motion, a kit's tunes) over this one's */
static void act_paste_pat(void)
{
    int trk = sel_trk(), pt = cur_pat(trk), full;
    if (clip_trk == trk && clip_pat == pt) {
        say_bb(S_PASTED, S_PATTERN_2);
        return;
    }
    if (pat_kind(clip_trk) != pat_kind(trk)) {
        say_no_bb(S_CAN_T_PASTE, is_drum(clip_trk) ? S_A_KIT_S_PATTERN : is_drum(trk) ? S_ON_A_KIT : S_ON_THIS_TRACK);
        return;
    }
    undo_keep();
    full = pat_copy_lanes(clip_trk, clip_pat, trk, pt);
    mark_dirty();
    if (full)
        say_no_bb(S_PASTED_LOCKS_FULL, S_SOME_LOCKS_LEFT_OUT);
    else
        say_bb(S_PASTED, S_PATTERN_2);
}
/* N steps of the copied pattern from FROM in place of this pattern's AT, with their locks; locks_only: the locks and
 * motion alone (not a kit's tunes: they are notes). Returns 0 when a lock found no lane free */
static int paste_steps(int trk, int pt, int at, int from, int n, int locks_only)
{
    int ok = 1;
    if (clip_trk == trk && clip_pat == pt && at == from)
        return 1;
    for (int i = 0; i < n && at + i < NSTEP && from + i < NSTEP; i++) {
        if (locks_only) {
            step_clear_locks(pats.lane, trk, pt, at + i);
            ok &= step_locks_add(trk, pt, at + i, pats.lane, NLANE, clip_trk, clip_pat, from + i, 0xFF);
        } else {
            const step_t a = *pst(&pats.pat[clip_trk][clip_pat], from + i);
            step_wipe(trk, pt, at + i);
            ok &= step_add(trk, pt, at + i, &a, pats.lane, NLANE, clip_trk, clip_pat, from + i, 0xFF) != ADD_LANES;
        }
    }
    return ok;
}
/* PASTE BAR (onto the bar shown, the pattern made long enough), PASTE STEP (onto each step held), PASTE LOCKS ONLY
 * (what was copied, its locks alone: a pattern's all of them) */
static void act_paste(int locks_only)
{
    int trk = sel_trk(), pt = cur_pat(trk), ok = 1;
    ui.held_used = 1;                            /* (a step held: its release writes nothing) */
    if (pat_kind(clip_trk) != pat_kind(trk)) {
        say_no_bb(S_CAN_T_PASTE, is_drum(clip_trk) ? S_A_KIT_S_STEPS : is_drum(trk) ? S_ON_A_KIT : S_ON_THIS_TRACK);
        return;
    }
    if (clip_kind == CK_STEP && !locks_only && mv_begin(1, 0xFF)) {   /* added to what is there; OCT-/OCT+ then
                                                  * moves what was pasted alone */
        mv_said(mv_put(0), T(PASTED), T(step));
        return;
    }
    undo_keep();
    if (clip_kind == CK_STEP) {                  /* (its locks alone; or a pattern with no undo: pasted as a bar is) */
        for (int i = 0; i < 16; i++)
            if (ui.held >> i & 1u)
                ok &= paste_steps(trk, pt, step_shown(i), clip_from, 1, locks_only);
        ui.held_used = 1;
    } else if (clip_kind == CK_BAR) {
        tpat_t *tp = tpat(trk);
        ok = paste_steps(trk, pt, ui.bar * 16, clip_from, 16, locks_only);
        if (!locks_only && tp_len(tp) < (ui.bar + 1) * 16)
            tp_len_set(tp, ((ui.bar + 1) * 16));
    } else
        ok = paste_steps(trk, pt, 0, 0, NSTEP, 1);
    mark_dirty();
    if (!ok)
        say_no_bb(S_PASTED_LOCKS_FULL, S_SOME_LOCKS_LEFT_OUT);
    else
        say_bb(S_PASTED, locks_only ? S_LOCKS : clip_kind == CK_BAR ? S_BAR_3 : S_STEP_2);
}
/* a track's weave into the sequencer (pages.c wv_*), and a change to it: -1 leaves a value as it is */
static void weave_apply(int t)
{
    if (t < 0 || t >= NSEQT)
        return;
    seq.wv_pat[t] = (uint8_t)wv_pat(t);
    seq.wv_rule[t] = (uint8_t)wv_rule(t);
    seq.wv_from[t] = (uint8_t)wv_from(t);
    if (wv_from(t) && !wv_cued(t))               /* PLAYS always: it weaves once set up */
        seq.wv_always |= (uint16_t)(1u << t);
    else
        seq.wv_always &= (uint16_t)~(1u << t);
}
/* the WEAVE track's keys: a white key 1-10 weaves its track while held, or (latch) on with a tap, off with the next */
static void weave_key(int k, int on)
{
    int w = ordinal(WHITE_K, 16, k);
    uint16_t m;
    if (w < 0 || w >= NSEQT)
        return;
    m = (uint16_t)(1u << w);
    if (on)
        ui.wv_last = m;                          /* (what a tapped WEAVE step takes) */
    if (proj.trk[AUX_WEAVE].par[TP_E1]) {
        if (on)
            ui.wv_latched ^= m;
    } else if (on)
        ui.wv_held |= m;
    else
        ui.wv_held &= (uint16_t)~m;
    seq.wv_live = (uint16_t)(ui.wv_held | ui.wv_latched);
    if (on && !wv_from(w))
        say_no_sb(nm_at(TRACK_NAME, w), S_SET_WEAVE_ON_THE_ARP_PAGE);
}
static void weave_set(int t, int from, int pat, int rule)
{
    if (t < 0 || t >= NSEQT)
        return;
    if (from >= 0)
        proj.trk[t].rsv[0] = (uint8_t)from;
    if (pat >= 0)
        proj.trk[t].rsv[1] = (uint8_t)pat;
    if (rule >= 0)
        proj.trk[t].rsv[2] = (uint8_t)rule;
    weave_apply(t);
    mark_dirty();
}
/* SEL on Weave: KEEP AS PATTERN, the weave written whole into the track's first empty pattern */
static void act_keep_weave(void)
{
    int trk = sel_trk(), f = wv_from(trk), to = pat_first_empty(trk);
    char t[8];
    if (!f)
        return;
    if (to < 0) {
        say_no_bb(S_NO_EMPTY_PATTERN, S_CLEAR_ONE_FIRST);
        return;
    }
    undo_pat(trk, to, UNDO_RUN_MS);
    pattern_woven(&pats, &pats.pat[trk][to], tpat(trk), wv_kind(trk), &pats.pat[f - 1][wv_pat(trk)], wv_kind(f - 1),
                  wv_rule(trk));   /* (straight into the empty pattern: neither of the two it weaves) */
    mark_dirty();
    s_num(t, "P", (uint32_t)to + 1u);
    say_bs(S_KEPT_AS, t);
}
/* COPY TO EMPTY: the pattern shown, with its locks, motion and loop, into the track's first empty pattern, which the
 * scene then plays (at the next bar while playing, as KNOB 1's pick): a variation to edit, the original kept. The
 * undo puts the scene back on the original */
static void act_copy_empty(void)
{
    int trk = sel_trk(), from = cur_pat(trk), to = pat_first_empty(trk), full;
    char t[8];
    if (to < 0) {
        say_no_bb(S_NO_EMPTY_PATTERN, S_CLEAR_ONE_FIRST);
        return;
    }
    undo_arr();
    full = pat_copy_lanes(trk, from, trk, to);
    pattern_pick(trk, to);
    s_num(t, "P", (uint32_t)to + 1u);
    if (full)
        say_no_bb(S_COPIED_LOCKS_FULL, S_SOME_LOCKS_LEFT_OUT);
    else
        say_bs(S_COPIED_TO, t);
}
/* CLEAR BAR: the bar shown, its notes and locks (the pattern keeps its length) */
static void act_clear_bar(void)
{
    int trk = sel_trk(), pt = cur_pat(trk), b = ui.bar % (NSTEP / 16);
    tpat_t *tp = tpat(trk);
    char t[8];
    undo_keep();
    for (int i = b * 16; i < b * 16 + 16 && pat_has(tp, i); i++) {
        memset(pstw(tp, i), 0, sizeof(step_t));
        pstw(tp, i)->vel = 100;
    }
    for (int k = 0; k < NLANE; k++)
        if (lane_on(&pats.lane[k], b * 16) && pats.lane[k].trk == trk && pats.lane[k].pat == pt &&
            !lane_is_pool(pats.lane[k].param))
            for (int i = b * 16; i < b * 16 + 16; i++)
                pats.lane[k].val[LV(i)] = LOCK_NONE;
    mark_dirty();
    s_num(t, T(bar_), (uint32_t)b + 1u);
    say_bs(S_CLEARED, t);
}
static void kit_pack(const uint8_t *par, const char *name, uint8_t *img);
static void kit_apply(int trk, const uint8_t *img, int dev);
/* PASTE SOUND: the track copied's sound onto this one, as a preset or a kit loads (the mix, players, MIDI OUT stay):
 * synth onto synth, kit onto kit, its slice points with it (none: this one's go). One undo for both */
static __attribute__((noinline)) void act_paste_sound(void)
{
    int trk = sel_trk(), src = snd_clip - 1;
    cuts_t c;
    char t[8];
    if (src < 0 || src >= NTRK || src == trk || is_drum(src) != is_drum(trk))
        return;
    engine_cuts_get(src, &c);
    if (c.v[0] && !engine_cuts_room(trk)) {
        say_no_b(S_NO_LANE_LEFT);
        return;
    }
    if (is_drum(trk)) {
        uint8_t img[KIT_LEN];
        kit_pack(proj.trk[src].par, proj.trk[src].name, img);
        kit_apply(trk, img, 0);
    } else {
        uint8_t *par = proj.trk[trk].par;
        undo_sound(trk);
        memcpy(par, proj.trk[src].par, NTP_SOUND);
        par[TP_O2FINE] = proj.trk[src].par[TP_O2FINE];
        par[TP_O2WAVE] = proj.trk[src].par[TP_O2WAVE];
        par[TP_O2SHAPE] = proj.trk[src].par[TP_O2SHAPE];
        for (int q = TP_KSYNC; q < NTP; q++)     /* (knit's Mod page, rayon's Ops page, knit's analog, slot 2, the
                                                    * low cut, the slots' knob 3, mix and extras) */
            par[q] = proj.trk[src].par[q];
        memcpy(proj.trk[trk].name, proj.trk[src].name, NAME_LEN);
        engine_set_all(trk);
        mark_dirty();
    }
    if (!(seq.rec || seq.rec_wait) && !undo.nl) { /* (the sound's stage: undo_sound's; a run's first points kept) */
        engine_cuts_get(trk, &undo.u.sc.cut);
        undo.nl = 1;
    }
    engine_cuts_set(trk, &c);
    s_num(t, "T", (uint32_t)src + 1u);
    say_bs(S_PASTED, t);
}
/* PASTE DRUM: a kit key's sound (its model, knobs, envelope, filter, sends) onto the key shown */
static void act_paste_key(void)
{
    int trk = sel_trk(), src = key_clip - 1, k = ui.dsound % DL_NSOUND, sk = key_clip_k % DL_NSOUND;
    uint8_t *par = proj.trk[trk].par;
    if (src < 0 || src >= NTRK || !is_drum(src) || !is_drum(trk) || (src == trk && sk == k))
        return;
    undo_sound(trk);
    memcpy(par + TP_DRUM(k, 0), proj.trk[src].par + TP_DRUM(sk, 0), DP_N);
    memcpy(par + TP_DRUMX(k, 0), proj.trk[src].par + TP_DRUMX(sk, 0), DPX_N);
    memcpy(par + TP_DFE(k, 0), proj.trk[src].par + TP_DFE(sk, 0), DFE_N);
    engine_set_all(trk);
    mark_dirty();
    say_bs(S_PASTED, nm_at(DL_SOUND_NAME, sk));
}
/* PASTE SCENE: the scene copied (its patterns, mutes, the conductor's key, the weave) onto the scene playing, heard at
 * the next bar while playing */
static void act_paste_scene(void)
{
    int n = cur_scene(), src = scene_clip - 1;
    char t[8];
    if (src < 0 || src >= NSCENE || src == n || !pats.scene[src].used)
        return;
    undo_arr();
    pats.scene[n] = pats.scene[src];
    pats.scene[n].used = 1;
    pats.scene_mod[n] = pats.scene_mod[src];
    engine_scene(n, playing() ? SCENE_BAR : SCENE_NOW);
    mark_dirty();
    s_num(t, "S", (uint32_t)src + 1u);
    say_bs(S_PASTED, t);
}
/* LOOP BAR: the track plays the bar on screen over and over, from the next bar line (at once while stopped); off: the
 * whole pattern again, where it would be by then. Not saved: a project opens with its patterns whole */
static void bar_loop_set(int trk, int on)
{
    const tpat_t *tp = tpat(trk);
    const int f = ui.bar * 16, len = tp_len(tp);
    if (on && len > 16 && f < len)
        seq_bar_go(&seq, trk, f, f, f + 16 < len ? f + 16 : 0);
    else
        seq_bar_go(&seq, trk, SEQ_GO_ON, 0, 0);
}
static void bar_loop_follow(void)                /* another bar on screen: the loop goes with it */
{
    if (is_seqt(sel_trk()) && bar_loop(sel_trk()) >= 0)
        bar_loop_set(sel_trk(), 1);
}
static void act_loop_bar(void)
{
    const int trk = sel_trk(), on = bar_loop(trk) != ui.bar;
    char t[8];
    if (tp_len(tpat(trk)) <= 16) {
        say_no_bb(S_ONE_BAR, S_IT_LOOPS_ALREADY);
        return;
    }
    bar_loop_set(trk, on);
    s_num(t, T(bar_), (uint32_t)ui.bar + 1u);
    say_bs(on ? S_LOOPING : S_LOOP_BAR, on ? t : T(off));
}
static void act_dup_bar(void)
{
    tpat_t *tp = tpat(sel_trk());
    int b = ui.bar;
    if (b >= NSTEP / 16 - 1) {
        say_no_bb(S_NO_ROOM, S_N_16_BARS_AT_MOST);
        return;
    }
    undo_keep();
    for (int i = 0; i < 16; i++)
        *pstw(tp, (b + 1) * 16 + i) = *pst(tp, b * 16 + i);
    if (tp_len(tp) < (b + 2) * 16)
        tp_len_set(tp, ((b + 2) * 16));
    ui.bar = (uint8_t)(b + 1);
    bar_loop_follow();
    mark_dirty();
    say_bb(S_DUPLICATED, S_BAR_3);
}
/* DELETE BAR: the bar shown taken out, the steps after it (and their locks) moved up a bar, the pattern a bar shorter;
 * from its end, its middle or its start; the last bar left is cleared instead (the user, 2026-12-04) */
__attribute__((noinline))
static void act_del_bar(void)
{
    int trk = sel_trk(), pt = cur_pat(trk), len, from, n, np = 0;
    tpat_t *tp = tpat(trk);
    uint16_t par[NLANE];                             /* (each parameter with a lane in the pattern, once) */
    char t[8];
    if (!is_seqt(trk))
        return;
    len = tp_len(tp);
    from = ui.bar * 16;
    if (len <= 16) {                                 /* (one bar: cleared, its notes and locks: the user wants it gone) */
        ui.bar = 0;
        act_clear_bar();
        return;
    }
    if (from >= len) {
        say_no_bb(S_NO_BAR_HERE, S_PAST_THE_PATTERN_S_END);
        return;
    }
    n = len - from < 16 ? len - from : 16;          /* (a last bar shorter than 16 steps: what it has) */
    undo_keep();
    for (int i = from; i < len; i++)
        if (i + n < len)
            *pstw(tp, i) = *pst(tp, i + n);
        else if (pat_has(tp, i))
            memset(pstw(tp, i), 0, sizeof(step_t));
    for (int k = 0; k < NLANE; k++) {
        const lane_t *l = &pats.lane[k];
        int seen = 0;
        if (!l->used || l->trk != trk || l->pat != pt || lane_is_pool(l->param))
            continue;
        for (int j = 0; j < np && !seen; j++)
            seen = par[j] == l->param;
        if (!seen)
            par[np++] = l->param;
    }
    for (int j = 0; j < np; j++)                     /* each parameter's values moved up the same, across its pages */
        for (int i = from; i < len; i++) {
            int s = i + n < len ? lfind(trk, pt, par[j], i + n) : -1, d;
            int v = s >= 0 ? pats.lane[s].val[LV(i + n)] : LOCK_NONE;
            d = v != LOCK_NONE ? lalloc(trk, pt, par[j], i) : lfind(trk, pt, par[j], i);
            if (d >= 0)
                pats.lane[d].val[LV(i)] = (uint8_t)v;
        }
    tp_len_set(tp, len - n);
    if (ui.bar * 16 >= len - n)
        ui.bar = (uint8_t)((len - n - 1) / 16);
    bar_loop_follow();
    mark_dirty();
    s_num(t, T(bar_), (uint32_t)from / 16u + 1u);
    say_bs(S_DELETED, t);
}
static void act_double(void)                     /* the pattern twice as long, played twice (its locks too) */
{
    int trk = sel_trk(), pt = cur_pat(trk);
    tpat_t *tp = tpat(trk);
    int n = tp_len(tp) < 1 ? 1 : tp_len(tp);
    if (n * 2 > NSTEP) {
        say_no_bb(S_NO_ROOM, S_N_256_STEPS_AT_MOST);
        return;
    }
    undo_keep();
    for (int i = 0; i < n; i++)
        *pstw(tp, n + i) = *pst(tp, i);
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == pt && !lane_is_pool(pats.lane[k].param))
            for (int i = 0; i < n; i++) {
                int d;
                if (lane_on(&pats.lane[k], i) && (d = lalloc(trk, pt, pats.lane[k].param, n + i)) >= 0)
                    pats.lane[d].val[LV(n + i)] = pats.lane[k].val[LV(i)];   /* (the lane of the copy's page) */
            }
    tp_len_set(tp, (n * 2));
    mark_dirty();
    {
        char t[16];
        s_num_s(t, (uint32_t)n * 2u, T(_steps));
        say_bs(S_DOUBLED, t);
    }
}
static __attribute__((noinline)) void act_scramble(void)   /* a random sound: the engine stays; a kit (RANDOMIZE KIT): its
                                                           * eleven sounds, each keeping its model */
{
    int trk = sel_trk();
    uint8_t *par = proj.trk[trk].par;
    static const uint8_t P[] = {TP_E1, TP_E2, TP_E3, TP_E4, TP_CUT, TP_RES, TP_A, TP_D, TP_S, TP_R, TP_FENV, TP_LAMT};
    uint32_t r = plat_ms() * 2654435761u + ui.frame;
    int n = (int)sizeof P;
    undo_sound(trk);
    if (is_drum(trk)) {
        for (int key = 0; key < DL_NSOUND; key++)
        for (int k = 0; k < dm_knobs(par[TP_DRUM(key, DP_MODEL)] % NDM); k++) {   /* (a model with eight: all of them) */
            int q = k < 4 ? TP_DRUM(key, DP_K1 + k) : TP_DRUMX(key, k - 4);
            const tp_info_t *in = tp_info_par(q, par);
            r = r * 1664525u + 1013904223u;
            par[q] = (uint8_t)(in->lo + (int)((r >> 8) % (uint32_t)(in->hi - in->lo + 1)));
            if (in->kind == PK_SAMPLE)
                par[q] = (uint8_t)smp_there(par[q]);
        }
        engine_set_all(trk);
        mark_dirty();
        return;
    }
    if (is_midi(trk)) {                          /* a MIDI track: its eight knobs (not their CCs), each sent */
        for (int k = 0; k < 8; k++) {
            int q = k < 4 ? TP_E1 + k : TP_X1 + k - 4;
            r = r * 1664525u + 1013904223u;
            par[q] = (uint8_t)((r >> 8) % 128u);
            engine_set(trk, q, par[q]);
        }
        mark_dirty();
        return;
    }
    for (int i = 0; i < n; i++) {
        const tp_info_t *in = tp_info_par(P[i], par);
        int span = (in->hi > 127 ? 127 : in->hi) - in->lo, v;   /* (the envelopes' long times by hand only) */
        r = r * 1664525u + 1013904223u;
        v = in->lo + (int)((r >> 8) % (uint32_t)(span + 1));
        if (P[i] == TP_A || P[i] == TP_S)
            v = in->lo + (v - in->lo) / 2 + (P[i] == TP_S ? span / 3 : 0);
        par[P[i]] = (uint8_t)clampi(v, in->lo, in->hi);
        if (in->kind == PK_SAMPLE)
            par[P[i]] = (uint8_t)smp_there(par[P[i]]);
    }
    memset(proj.trk[trk].name, 0, NAME_LEN);
    engine_set_all(trk);
    mark_dirty();
}
static void do_save_preset(void) { save_user_preset(ui.ask_arg); }
static void save_user_preset(int slot)
{
    int trk = sel_trk();
    char t[16];
    if (is_aux(trk))
        return;
    user_preset_t up;
    memset(&up, 0, sizeof up);
    up.engine = proj.trk[trk].par[TP_ENGINE];
    memcpy(up.par, proj.trk[trk].par, NTP_SOUND);
    for (int k = 0; k < PS_N - NTP_SOUND; k++)   /* (the sound past par[0..NTP_SOUND): PS_X's order) */
        (&up.o2fine)[k] = proj.trk[trk].par[PS_X[k]];
    memcpy(up.name, proj.trk[trk].name, NAME_LEN);
    if (!up.name[0])
        s_cat(up.name, nm_at(EG_NAME, proj.trk[trk].par[TP_ENGINE] % NENGINE));
    if (user_preset_set(slot, &up) != 0) {
        say_not_saved();
        return;
    }
#if LOOM_CARD
    lcard_keep(slot, trk);
#endif
    s_num(t, "U", (uint32_t)slot + 1u);
    say_bs(S_PRESET_SAVED, t);
}
static __attribute__((noinline)) void ask_num(int16_t off, int n1, void (*fn)(void))
{
    char q[32];
    s_num_s(bpe_cat(q, off), (uint32_t)n1, "?");
    ask(q, fn);
}
static void act_save_preset(int slot)
{
    ui.ask_arg = (uint8_t)slot;
    if (user_name[slot][0])
        ask_num(S_REPLACE_USER_PRESET, slot + 1, do_save_preset);
    else
        do_save_preset();
}
/* the kits: a kit is a name, the track's sound (par[0..NTP_SOUND)) and its keys (par[TP_DRUM0..TP_O2FINE)): app.h KIT_LEN.
 * Loading one keeps the track's mix, players and MIDI OUT */
static void slot_extras(uint8_t *par, int q)    /* slot q's extras at its effect's defaults */
{
    for (int j = SL_X1; j <= SL_X4; j++)
        par[TP_SLOT[q][j]] = tp_info_par(TP_SLOT[q][j], par)->def;
}
static const uint16_t KIT_SLOT[KIT_NSLOT] = {TP_ITYPE, TP_I1, TP_I2, TP_I3, TP_S1K3, TP_S2MIX};   /* (after its keys: the
                                                  * slots but par[0..NTP_SOUND)'s and the extras) */
static void kit_pack(const uint8_t *par, const char *name, uint8_t *img)
{
    char b[TXT_MAX];
    memset(img, 0, NAME_LEN);
    name = txt(name, b);
    for (int i = 0; i < NAME_LEN - 1 && name[i]; i++)
        img[i] = (uint8_t)name[i];
    memcpy(img + NAME_LEN, par, NTP_SOUND);
    memcpy(img + NAME_LEN + NTP_SOUND, par + TP_DRUM0, KIT_KEYS);
    for (int i = 0; i < KIT_NSLOT; i++)
        img[KIT_LEN16 + i] = par[KIT_SLOT[i]];
    memcpy(img + KIT_LEN17, par + TP_DFE0, DL_NSOUND * DFE_N);
}
/* the factory kits, from the default kit (Loom): the others tools/gen_kits.py's (kits.h GKIT_BITS: canonical Huffman
 * model, hdr, active knobs 1..nk, volume, optional pan/mode/decay when different from 64/0/127) */
static void kit_factory(int k, uint8_t *img)
{
    uint8_t par[NTP];
    sound_default(par, EG_DRUMLINE);
    if (k >= 1 && k <= NGKITS) {
        uint32_t pos = 0;
        for (int i = 0; i < k; i++)
            for (int key = 0; key < DL_NSOUND; key++) {
                const uint8_t model = (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_M_TAB);
                const uint8_t hdr = (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_H_TAB);
                const uint8_t nk = hdr & 15u;
                par[TP_DRUM(key, DP_MODEL)] = model;
                for (int j = 0; j < 8; j++) {
                    uint8_t v = j < nk ? (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB) : 0u;
                    par[j < 4 ? TP_DRUM(key, DP_K1 + j) : TP_DRUMX(key, j - 4)] = v;
                }
                par[TP_DRUM(key, DP_VOLUME)] = (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB);
                par[TP_DRUM(key, DP_PAN)] = hdr & 16u ? (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB) : 64u;
                par[TP_DRUM(key, DP_MODE)] = hdr & 32u ? (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB) : 0u;
                par[TP_DRUM(key, DP_DECAY)] = hdr & 64u ? (uint8_t)huf_get(GKIT_BITS, &pos, GKIT_V_TAB) : 127u;
            }
    }
    kit_pack(par, kit_name(k), img);
}
static uint8_t kit_stored(int trk)                  /* the stored kit the track's kit is, by its sounds (the name aside):
                                                  * a factory kit, then the user's; NKITS: none, custom */
{
    uint8_t own[KIT_LEN], img[KIT_LEN];
    kit_pack(proj.trk[trk].par, "", own);
    for (int k = 0; k < NKITS; k++) {
        if (k < NFKITS)
            kit_factory(k, img);
        else if (kit_load(k - NFKITS, img) < 0)
            continue;
        if (!memcmp(img + NAME_LEN, own + NAME_LEN, KIT_LEN - NAME_LEN))
            return (uint8_t)k;
    }
    return NKITS;
}
/* KIT's audition (#78): a turn on the KIT row loads the kit it rests on, HEAR_MS after (kit_tick), so it's heard on
 * the running pattern; the first load of a visit is one undo step, the later ones none (kit_quiet). SEL keeps the kit;
 * leaving the row any other way (HOME, another row, another track) undoes it: the kit there was. AUDITION off: none */
static void kit_apply(int trk, const uint8_t *img, int dev)
{
    uint8_t *par = proj.trk[trk].par;
    if (!(kit_quiet & 1u)) {
        undo.t = plat_ms() - UNDO_RUN_MS;         /* (a step of its own, not run on from a knob turned just before:
                                                   * custom is this step's kit) */
        undo_sound(trk);
    }
    memcpy(par, img + NAME_LEN, NTP_SOUND);
    par[TP_ENGINE] = EG_DRUMLINE;
    memcpy(par + TP_DRUM0, img + NAME_LEN + NTP_SOUND, KIT_KEYS);
    for (int i = 0; i < KIT_NSLOT; i++)
        par[KIT_SLOT[i]] = img[KIT_LEN16 + i];
    memcpy(par + TP_DFE0, img + KIT_LEN17, DL_NSOUND * DFE_N);
    slot_extras(par, 0);                         /* (not kept: their effects' own) */
    slot_extras(par, 1);
    keys_fix(par, dev);                          /* (dev: a user kit saved by a development build) */
    memcpy(proj.trk[trk].name, img, NAME_LEN);
    proj.trk[trk].name[NAME_LEN - 1] = 0;
    engine_set_all(trk);
    mark_dirty();
}
static __attribute__((noinline)) void act_kit(int k)
{
    uint8_t img[KIT_LEN];
    char t[24];
    int trk = sel_trk();
    if (!is_drum(trk))
        return;
    int dev = 0;
    if (k < NFKITS)
        kit_factory(k, img);
    else if ((dev = kit_load(k - NFKITS, img)) < 0) {
        kit_label(k, t);
        say_no_bs(S_NO_KIT, t);
        return;
    }
    kit_apply(trk, img, dev);
#if LOOM_CARD
    if (k >= NFKITS) {
        lcard_bring(NUSER_PRESETS + k - NFKITS, trk);
        engine_set_all(trk);
    }
#endif
    if (!(kit_quiet & 2u)) {                   /* (2: PRESETS's kit_step says it, with its place) */
        kit_label(k, t);
        say(T(KIT), t);
    }
}
/* PRESETS on a kit's sound pages (#102): the next kit there is (the factory kits, then the user's saved ones), loaded
 * at once as a preset is; a run of turns is one undo step. Where it is: the kit picked last if the track still has
 * its name, else the first of that name, else the kit its sounds are; edited (custom): from the first */
static uint32_t kit_step_t;
static void kit_kname(int k, char *t)
{
    if (k < NFKITS)
        s_cat(t, kit_name(k));
    else {
        int i = 0;
        for (; i < NAME_LEN - 1 && user_kit_name[k - NFKITS][i]; i++)
            t[i] = user_kit_name[k - NFKITS][i];
        t[i] = 0;
    }
}
static void kit_step(int trk, int d)
{
    char t[24], a[16];
    int at = -1, n = 0, to, k, all;
    if (ui.pick_kit < NKITS) {
        kit_kname(ui.pick_kit, t);
        if (name_is(t, proj.trk[trk].name))
            at = ui.pick_kit;
    }
    for (k = 0; k < NKITS && at < 0; k++)
        if (k < NFKITS || user_kit_name[k - NFKITS][0]) {
            kit_kname(k, t);
            if (name_is(t, proj.trk[trk].name))
                at = k;
        }
    if (at < 0 && (k = kit_stored(trk)) < NKITS) /* (no name of one: the kit its sounds are) */
        at = k;
    for (k = 0; k < NKITS; k++)                  /* (the kits there are; at: its place among them) */
        if (k < NFKITS || user_kit_name[k - NFKITS][0]) {
            if (k == at)
                at = -2 - n;
            n++;
        }
    all = n;
    to = at <= -2 ? ((-2 - at + d) % all + all) % all : (d > 0 ? 0 : all - 1);
    for (k = 0, n = 0; k < NKITS; k++)
        if ((k < NFKITS || user_kit_name[k - NFKITS][0]) && n++ == to)
            break;
    kit_quiet = (uint8_t)(2u | (plat_ms() - kit_step_t < UNDO_RUN_MS && undo.valid && undo.kind == U_SOUND &&
                                undo.trk == trk));
    act_kit(k);
    kit_quiet = 0;
    kit_step_t = plat_ms();
    ui.pick_kit = (uint8_t)k;
    kit_label(k, t);
    s_num(s_num(a, T(KIT_), (uint32_t)to + 1u), "/", (uint32_t)all);
    say(a, t);
}
static void kit_custom(void)                      /* custom back (the visit's undo step: the kit as it was), the step kept */
{
    const int t = kaud.trk;
    if (kaud.on && undo.valid && !undo.redo && undo.kind == U_SOUND && undo.trk == t) {
        proj.trk[t] = undo.u.s[0];
        engine_set_all(t);
        mark_dirty();
    }
    say(T(KIT), T(custom));
}
static int kaud_here(void)                        /* the KIT row of the list, on the track a kit was heard on */
{
    return lst.open && lst.n && lst.row[lst.sel].id == A_KIT && (!kaud.on || sel_trk() == kaud.trk);
}
static __attribute__((noinline)) void kit_tick(void)
{
    if (!kaud.soon && !kaud.on)
        return;
    if (!kaud_here()) {                           /* left without SEL: the kit there was (its undo step, if still ours) */
        if (kaud.on && undo.valid && !undo.redo && undo.kind == U_SOUND && undo.trk == kaud.trk)
            do_undo(0);
        ui.pick_kit = kaud.from;                  /* (the row where it was) */
        kaud.on = kaud.soon = 0;
        return;
    }
    if (kaud.soon && plat_ms() - kaud.t >= HEAR_MS) {
        kaud.soon = 0;
        if (ui.pick_kit >= NKITS) {               /* (custom: before any load, it's what plays) */
            if (kaud.on)
                kit_custom();
            return;
        }
        kit_quiet = kaud.on;
        kaud.trk = (uint8_t)sel_trk();
        act_kit(ui.pick_kit % NKITS);
        kit_quiet = 0;
        kaud.on = 1;
    }
}
static void do_save_kit(void)
{
    uint8_t img[KIT_LEN];
    char nm[NAME_LEN], t[24];
    int trk = sel_trk(), slot = ui.ask_arg % NUSER_KITS;
    memcpy(nm, proj.trk[trk].name, NAME_LEN);
    nm[NAME_LEN - 1] = 0;
    if (!nm[0])
        s_num(nm, T(kit_), (uint32_t)slot + 1u);
    kit_pack(proj.trk[trk].par, nm, img);
    if (kit_save(slot, img) != 0) {
        say_not_saved();
        return;
    }
#if LOOM_CARD
    lcard_keep(NUSER_PRESETS + slot, trk);
#endif
    s_num(t, "K", (uint32_t)slot + 1u);
    say_bs(S_KIT_SAVED, t);
}
static void act_save_kit(int slot)
{
    if (!is_drum(sel_trk()))
        return;
    ui.ask_arg = (uint8_t)slot;
    if (user_kit_name[slot][0])
        ask_num(S_REPLACE_KIT_K, slot + 1, do_save_kit);
    else {
        lst.open = 0;
        do_save_kit();
    }
}
static void do_clear_song(void)
{
    undo_arr();
    {
        const uint8_t m = pats.song.meter;       /* (the project's time signature stays) */
        memset(&pats.song, 0, sizeof pats.song);
        pats.song.meter = m;
        pats.song.ends = SONG_ENDS;
    }
    ui.name_slot = 0;
    mark_dirty();
    say_bb(S_CLEARED, S_SONG);
}
/* clear a scene; the one playing hands over to the nearest other scene (below first) at once, or, the only one,
 * starts again plain: pattern 1 on every track, nothing muted */
static void act_clear_scene(void)
{
    int n = ui.ask_arg % NSCENE, to = -1;
    char t[16];
    undo_arr();
    if (seq.cue == n)
        engine_scene(cur_scene(), SCENE_BAR);    /* (cued: the cue is off) */
    if (n == cur_scene()) {
        if (ui.scene_from < NSCENE && ui.scene_from != n && pats.scene[ui.scene_from].used)
            to = ui.scene_from;                  /* (its key pressed and held: back to the scene before it) */
        for (int d = 1; d < NSCENE && to < 0; d++)
            if (n - d >= 0 && pats.scene[n - d].used)
                to = n - d;
            else if (n + d < NSCENE && pats.scene[n + d].used)
                to = n + d;
        if (to < 0) {
            memset(pats.scene[n].pat, 0, sizeof pats.scene[n].pat);   /* (the brain's key stays) */
            pats.scene[n].mute = 0;
            pats.scene[n].weave = 0;
            pats.scene_mod[n] = 0;
            to = n;
        } else {
            pats.scene[n].used = 0;
            pats.scene_mod[n] = 0;
        }
        engine_scene(to, SCENE_NOW);
        proj.scene = (uint8_t)to;
    } else {
        pats.scene[n].used = 0;
        pats.scene_mod[n] = 0;
    }
    mark_dirty();
    s_num(t, "S", (uint32_t)n + 1u);
    say(T(CLEARED), t);
}
static void act_clear_scene_ask(void)
{
    ui.ask_arg = (uint8_t)cur_scene();
    ui.scene_from = 0xFF;
    ask_num(S_CLEAR_SCENE, cur_scene() + 1, act_clear_scene);
}
static int save_project(int slot)
{
    int rc;
    if (playing() && slot != proj_slot) {
        say_no_bb(S_STOP_FIRST, S_TO_SWITCH_PROJECTS);
        return -1;
    }
    if (seq.rec || seq.rec_wait) {    /* a recording writes the patterns while they are packed: the copy would not match its CRC */
        say_no_bb(S_STOP_RECORDING, S_TO_SAVE);
        return -1;
    }
    rc = project_save(slot);
    if (rc != 0) {
        say_not_saved();
        return rc;
    }
    proj_slot = (uint8_t)slot;
    ui.dirty = 0;
    return 0;
}
static void do_save_slot(void)
{
    char t[16];
    if (save_project(ui.ask_arg) == 0) {
        s_num(t, T(slot_), (uint32_t)ui.ask_arg + 1u);
        say(T(SAVED), t);
    }
}
static void say_card_needed(void) { say_no_bb(S_CARD_NEEDED, S_RESTART_WITH_IT_IN); }
static void act_save_slot(int slot)
{
    if (project_away(slot)) {                    /* (the card build: on the card, which is out) */
        say_card_needed();
        return;
    }
    ui.ask_arg = (uint8_t)slot;
    if (project_exists(slot) && slot != proj_slot)
        ask_num(S_REPLACE_PROJECT, slot + 1, do_save_slot);
    else
        do_save_slot();
}
static void after_load(void)
{
    bt_keep(bt.want);                            /* (Bluetooth stays as it is, whichever project) */
    project_apply();
    apply_brain();
    for (int t = 0; t < NSEQT; t++)
        weave_apply(t);
    engine_tempo(proj.tempo_x10);
    engine_groove(proj.groove);
    undo.valid = 0;
    smv.on = 0;                                  /* (another project: nothing moved, ROTATE's count 0) */
    rot_c = 0;
    for (int q = 0; q < NQUART; q++)
        pat_held[q] = 0;
    ui.held = 0;
    ui.trickpg = 0;
    ui.lockpg = 0;
    ui.chordmode = 0;
    ui.bar = 0;
}
#if LOOM_CARD
/* a project just opened (or the FM-1 started) whose slice starts are not in the flash yet: the header says so until they
 * are. PLAY works meanwhile, but a slice's first hits then start late, from the card (fm1-base cstore.c cse_tick) */
static uint8_t prep_on = 1;                      /* (1 just opened, 2 followed since) */
static void prep_tick(void)
{
    const uint32_t now = plat_ms();
    const int shown = now < ui.msg_until, ours = shown && bpe_has_prefix(ui.msg[0], S_PREPARING_SAMPLES);
    static uint32_t busy_t;                      /* (when some were last to come: a file just loaded has its slice starts
                                                  * looked at up to 250 ms later) */
    if (!prep_on)
        return;
    if (cse_slices_due() || cse_loading(-1) || prep_on == 1) {
        busy_t = now;
        prep_on = 2;
    }
    if (shown && !ours)                          /* (the message before it, "LOADED slot 7", its time first) */
        return;
    if (playing() || now - busy_t > 600u) {
        prep_on = 0;
        if (ours)
            ui.msg_until = now;
    } else if (ours) {
        if (ui.msg_until - now < 300u)
            ui.msg_until = now + 1300u;              /* (not every pass: the header is drawn again at each change) */
    } else if (cse_slices_due())
        say_b(S_PREPARING_SAMPLES);
}
#endif
static void do_load_proj(void)
{
    int slot = ui.ask_arg % NPROJ;
    char t[16];
    engine_transport(0);
    engine_panic();
    project_device_get();                        /* (Setup's settings and the theme are the FM-1's, not the project's:
                                                  * they stay, and the touch below keeps them in the slot that opens
                                                  * at power-on) */
    if (project_load(slot) != 0) {
        project_device_put();
        say_no_bb(proj_slot >= NPROJ ? S_OLD_FORMAT : S_EMPTY_SLOT, S_DEFAULTS_LOADED);
    } else {
        project_device_put();
        s_num(t, T(slot_), (uint32_t)slot + 1u);
        say_bs(S_LOADED, t);
        project_touch(slot);                     /* (the slot loaded last opens at power-on) */
    }
    if (proj_slot < NPROJ)                       /* (an older format's project: project_load left no slot) */
        proj_slot = (uint8_t)slot;
    after_load();
#if LOOM_CARD
    lcard_project(slot);                          /* (its card samples' starts into the flash, the others' freed) */
    prep_on = 1;
#endif
    ui.dirty = 0;
}
#if FM1B_MAPPS
/* RECORD SAMPLE: the Sampler (app/sampler: m-apps' apps/sampler, a pre-release that m-apps' own takes the place of) opened for
 * a sample knob in this project's colors, and what it saved put there (fm1-base lib/mapp.h). The project is kept on the
 * card (project_leave), the FM-1 restarts into the Sampler and back;
 * where the sample goes is in the URL it gives back: loom8://sample?track=7&sound=0&knob=65&engine=10 (sound: a kit's
 * drum; knob: the parameter, by its number in this build; engine: the track's then, checked). The file is in the list by
 * then, and taken as the browser takes one (fb_enter), once nothing else loads */
static struct { uint8_t on, trk; uint16_t p, pos; } sback;
static const char SAMPLER_APP[] = "SAMPLER";
static const char SAMPLER_URL[] = "loom8://sample?track=";
static uint32_t url_num(const char *s, const char *name)   /* "name=N" in s: N (0: none) */
{
    for (; *s; s++) {
        uint32_t k = 0, v = 0;
        while (name[k] && s[k] == name[k])
            k++;
        if (!name[k]) {
            for (s += k; *s >= '0' && *s <= '9' && v < 100000u; s++)
                v = v * 10u + (uint32_t)(*s - '0');
            return v;
        }
    }
    return 0;
}
static char *hex4_s(uint32_t v, char *e)
{
    for (int k = 12; k >= 0; k -= 4)
        *e++ = "0123456789abcdef"[v >> k & 15u];
    *e++ = ' ';
    return e;
}
static void sampler_open(void)
{
    char url[MAPP_BACK], tag[8], look[9 * 5], what[TXT_MAX], *e;
    const int trk = sel_trk(), p = tp_page_param(P_ENGINE, 0, trk);
    if (p < 0 || is_aux(trk))
        return;
    engine_transport(0);
    engine_panic();
    if (project_leave(ui.dirty)) {                 /* (the project as it is, back after the restart: project.c) */
        say_not_saved();
        return;
    }
    e = s_cat(num_s((uint32_t)trk + 1u, s_cat(url, SAMPLER_URL)), "&sound=");
    e = s_cat(num_s(is_drum(trk) ? ui.dsound % DL_NSOUND : 0u, e), "&knob=");
    e = s_cat(num_s((uint32_t)p, e), "&engine=");
    num_s(proj.trk[trk].par[TP_ENGINE], e);
    num_s((uint32_t)trk + 1u, s_cat(tag, "T"));
    const uint16_t colours[9] = {K_BG, K_PANEL, K_PANEL2, K_LINE, K_FAINT, K_DIM, K_TEXT, K_REC, trk_ink(trk)};
    e = look;                                      /* (the sampler in this project's theme: base/docs/MAPPS.md) */
    for (int k = 0; k < 9; k++)
        e = hex4_s(colours[k], e);
    e[-1] = 0;
    const mapp_call_t call = {.from = APP_NAME, .tag = tag, .page = "EDIT", .look = look, .back = url,
        .what = txt(is_drum(trk) ? nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND) : nm_at(EG_NAME, proj.trk[trk].par[TP_ENGINE] % NENGINE), what)};
    if (mapp_call(SAMPLER_APP, &call) < 0) {
        project_away_drop();
        say_no_bb(S_NO_SAMPLER, S_PUT_THE_SAMPLER_ON_THE_CARD);
    }
}
static void act_rec_sample(void)
{
    if (plat_sd_state() != 1 || !mapp_there(SAMPLER_APP))
        say_no_bb(plat_sd_state() != 1 ? S_NO_CARD : S_NO_SAMPLER,
                  plat_sd_state() != 1 ? S_PUT_THE_M_CARD_IN : S_PUT_THE_SAMPLER_ON_THE_CARD);
#if FM1B_USB_DRIVE
    else if (plat_drive() == PLAT_DRIVE_USB)       /* (the sampler needs the USB port and the m-card) */
        say_no_bb(S_NO_SAMPLER, S_SET_CARD_TO_M_CARD);
#endif
    else if (cse_loading(-1))
        say_no_bb(S_WAIT, S_A_SAMPLE_IS_LOADING);
    else if (seq.rec || seq.rec_wait)
        say_no_bb(S_STOP_RECORDING, S_TO_SAVE);
    else {
        lst.open = 0;
        sampler_open();
    }
}
static void sampler_back(void)                     /* at the start, the card read: the sampler's answer, if there is one */
{
    mapp_reply_t r;
    const int got = plat_sd_state() == 1 ? mapp_reply(SAMPLER_APP, &r) : MAPP_NONE;
    if (got == MAPP_NONE)
        return;
    const uint32_t trk = url_num(r.back, "track=") - 1u, p = url_num(r.back, "knob="), k = url_num(r.back, "sound=");
    if (memcmp(r.back, SAMPLER_URL, sizeof SAMPLER_URL - 1u) || trk >= NTRK || p >= NTP)
        return;                                    /* (another firmware's) */
    track_select((int)trk);
    ui.dsound = (uint8_t)(k % DL_NSOUND);
    ui.page = P_ENGINE;
    if (got == MAPP_SILENT)
        say_no_bb(S_SAMPLER, S_IT_DIDN_T_START);
    if (!s_eq(r.result, T(saved)) || memcmp(r.file, CS_SAMPLES "/", sizeof CS_SAMPLES))
        return;
    const char *const file = r.file + sizeof CS_SAMPLES;
    const int at = clib_find(file);
    if (at < 0) {
        say_no_bs(S_CAN_T_READ, file);
        return;
    }
    if (url_num(r.back, "engine=") != proj.trk[trk].par[TP_ENGINE] || tp_info_par((int)p, proj.trk[trk].par)->kind != PK_SAMPLE) {
        say(file, "in /samples");                  /* (the track is another sound's now: the file is there to pick) */
        return;
    }
    sback.on = 1;
    sback.trk = (uint8_t)trk;
    sback.p = (uint16_t)p;
    sback.pos = (uint16_t)at;
}
static void sampler_take(void)                     /* (ui_frame) */
{
    char nm[CLIB_PATH];
    if (!sback.on || cse_loading(-1))
        return;
    sback.on = 0;
    if (clib_name(sback.pos, nm))
        nm[0] = 0;
    const int v = lcard_take(sback.pos);
    if (v < 0) {
        say_no_bs(v == -12 ? S_NO_SLOT_LEFT : v == -8 ? S_FLASH_FULL : S_CAN_T_READ, nm);
        return;
    }
    set_tp(sback.trk, sback.p, v);
    name_from(sback.trk, sback.p, nm);
    say(T(SAMPLE), nm);
}
#endif
static uint32_t proj_seed = 1;
static void do_random_sounds(void)               /* HOME's RANDOMIZE PRESETS: T2-T8 a new band, the patterns kept */
{
    undo_sounds(1, NTRK - 1);
    project_random_sounds(plat_ms() * 2654435761u ^ proj_seed++);
    for (int t = 1; t < NTRK; t++)
        engine_set_all(t);
    mark_dirty();
    say_bb(S_RANDOMIZED, S_T2_TO_T8);
}
static void new_proj(int slot)                   /* slot < 0: the first free one (none free: SAVE TO picks one) */
{
    engine_transport(0);
    engine_panic();
    project_defaults();
    project_random_sounds(plat_ms() * 2654435761u ^ proj_seed++);   /* a band of its own each time */
    after_load();
#if LOOM_CARD
    lcard_project(-1);                            /* (no card samples: their starts freed) */
#endif
    ui.dirty = 1;
    proj_slot = PROJ_NOSLOT;
    if (slot >= 0 && slot < NPROJ)
        proj_slot = (uint8_t)slot;
    else
        for (int s = NPROJ - 1; s >= 0; s--)
            if (!project_exists(s) && !project_away(s))
                proj_slot = (uint8_t)s;
    if (proj_slot < NPROJ) {
        char t[16];
        s_num(t, T(slot_), (uint32_t)proj_slot + 1u);
        say_bs(S_NEW_PROJECT, t);
    } else
        say_bb(S_NEW_PROJECT, S_NO_FREE_SLOT);
}
static void do_new_proj(void) { new_proj(-1); }
static void do_new_proj_here(void) { new_proj(ui.ask_arg % NPROJ); }
/* REC on a saved project in GLO's list: deleted, asked first. The open one: the project saved last opens in its place
 * (none left: a new one in this slot) */
static void do_del_proj(void)
{
    const int slot = ui.ask_arg % NPROJ, open = slot == proj_slot;
    char t[12];
    if (open) {
        engine_transport(0);
        engine_panic();
    }
    s_num(t, T(project_), (uint32_t)slot + 1u);
    lst.open = 1;                                /* (the list stays) */
    if (project_delete(slot)) {
        say_no_bs(S_NOT_DELETED, t);
        return;
    }
    if (open) {
        const int next = project_last_slot();
        if (project_exists(next)) {
            ui.ask_arg = (uint8_t)next;
            do_load_proj();
        } else
            new_proj(slot);
    }
    say_bs(S_DELETED, t);
    ui.undo_tip = 0;                             /* (undo has edits, not projects) */
}
static void act_del_proj(int slot)
{
    if (playing() || seq.rec || seq.rec_wait) {
        say_no_bb(S_STOP_FIRST, S_TO_DELETE);
        return;
    }
#if LOOM_CARD
    if (!lproj_card()) {                         /* (the open one, the card out: its copy there would come back) */
        say_card_needed();
        return;
    }
#endif
    ui.ask_arg = (uint8_t)slot;
    ask_num(S_DELETE_PROJECT, slot + 1, do_del_proj);
}
/* GLO's list: a slot's row. The open one: nothing; an empty one: a new project there, asked; a saved one: loaded,
 * asked first when the open project has unsaved changes */
static void act_project(int slot)
{
    if (slot == proj_slot)
        return;
    if (project_away(slot)) {
        say_card_needed();
        return;
    }
    ui.ask_arg = (uint8_t)slot;
    if (!project_exists(slot))
        ask_num(S_NEW_PROJECT_IN_PROJ, slot + 1, do_new_proj_here);
    else if (ui.dirty)
        ask_b(S_LOSE_UNSAVED_CHANGES, do_load_proj);
    else {
        do_load_proj();
        lst.open = 0;                            /* (the other song: back to its page, as after the question) */
    }
}
static void act_remove_note(int note)
{
    const int trk = sel_trk(), pt = cur_pat(trk), kit = is_drum(trk);
    tpat_t *tp = tpat(trk);
    undo_keep();
    for (int i = 0; i < 16; i++) {
        if (!(ui.held >> i & 1u))
            continue;
        const int step = step_shown(i);
        const step_t *st = pst(tp, step);
        uint8_t nt[SNOTES];
        int j = kit ? 0 : step_notes(st, nt);
        while (j > 0 && nt[j - 1] != note)
            j--;
        if (kit ? !kit_has(st, note) : !j)
            continue;
        step_t *edit = pstw(tp, step);
        if (kit) {
            kit_toggle(edit, note);
            hit_sound_off(trk, pt, step, note - 1);
        } else
            step_toggle_note(edit, note);
        step_fresh_if_empty(edit);
    }
    ui.held_used = 1;
    mark_dirty();
    if (kit)
        say_bs(S_REMOVED, nm_at(DL_SOUND_NAME, note - 1));
    else
        say_b(S_REMOVED);
}
/* ---- Bluetooth (bt.c): audio on or off, the lists' rows, and every frame what changed */
static void bt_audio_set(int on)                 /* GLO's BT AUDIO: on connects the last device */
{
    bt_keep(on);
    mark_dirty();
    BTA(on)(on);
    if (on && BTA(known)(0, 0) && !bt_linking(BTA(state)()) && BTA(state)() != PLAT_BTA_STREAMING) {
        bt.cur = 0;
        BTA(reconnect)(0);
    }
}
static void bt_midi_set(int on)                  /* GLO's BT MIDI: off ends its links and stops advertising (the audio
                                                  * goes on: the radio stays up for it) */
{
    bt.midi = (uint8_t)(on != 0);
    bt_keep(bt.want);
    mark_dirty();
    if (!on && lst.bt == 2)
        lst.open = 0;
    plat_ble_enable(on);
}
static void bt_list(int which)                   /* GLO's AUDIO DEVICE or MIDI DEVICE, SEL: its list */
{
    if (which == 2 && plat_ble_linked() && !btdev_busy()) {   /* (one Bluetooth MIDI link at a time) */
        say_no_bb(S_NO_DEVICE, S_COMPUTER_CONNECTED);
        return;
    }
    lst.bt = (uint8_t)which;
    lst.sel = lst.top = 0;
    ui.pick_bt = 0;
    bt.t0 = plat_ms();
    list_build();                                /* (on the first row past the note) */
}
static void do_bt_forget(void)
{
    int i = ui.ask_arg;
    char nm[17];
    if (!BTA(known)(i, nm))
        return;
    if (i == bt.cur && BTA(state)() != PLAT_BTA_OFF)
        BTA(hangup)();                           /* (the device forgotten plays no more) */
    BTA(forget)(i);
    bt.cur = (uint8_t)(i < bt.cur ? bt.cur - 1 : i == bt.cur ? 0 : bt.cur);
    say_bs(S_FORGOTTEN, nm);
    lst.open = 1;                                /* (the answer closed it: the devices again, looked for, #156) */
    bt.list = 0;
    bt_list(1);
}
static void bt_row(void)                         /* a device's row, SEL (or SAVE): connect it */
{
    int j = 0;
    while (lst.row[lst.sel].name != bt_nm[j])
        if (++j == BT_ROWS)
            return;
    if (lst.bt == 2) {
        btdev_choose(j);
        if (btdev_save() == BTDEV_CONNECTING)
            say_bs(S_CONNECTING_3, btdev_name());
        else
            say_no_bb(S_NO_DEVICE, S_SEARCH_AGAIN);
        return;
    }
    bt_keep(1);
    mark_dirty();
    BTA(on)(1);
    if (bt_ix[j] & 0x80) {
        bt.cur = (uint8_t)(bt_ix[j] & 0x7F);
        BTA(reconnect)(bt.cur);
    } else {
        bt.cur = 0;                              /* (a new one becomes the last one) */
        BTA(pick)(bt_ix[j]);
    }
    say_bs(S_CONNECTING_3, bt_nm[j]);
}
static void bt_poll(void)
{
    int st, pk, up, ev;
    if (!lst.open)
        lst.bt = 0;
    up = lst.open ? lst.bt : 0;
    if (bt.boot && plat_ble_state() == BLE_READY) {   /* power-on: the last device again, if audio was on */
        bt.boot = 0;
        if (bt.want) {
            BTA(on)(1);
            if (BTA(known)(0, 0)) {
                bt.cur = 0;
                BTA(reconnect)(0);
            }
        }
        if (!bt.midi)                            /* Bluetooth MIDI was off: off again (fm1-base starts it at every
                                                  * power-on; the radio stays up for the audio) */
            plat_ble_enable(0);
    }
    if (up == 1 && bt.list != 1) {               /* the audio list opened: look (not while a device is linked) */
        BTA(on)(1);
        st = BTA(state)();
        if (!bt_linking(st) && st != PLAT_BTA_STREAMING)
            BTA(scan)(1);
    } else if (up != 1 && bt.list == 1) {        /* and closed: stop looking; off again if it was off */
        if (BTA(state)() == PLAT_BTA_SCANNING)
            BTA(scan)(0);
        if (!bt.want)
            BTA(on)(0);
    }
    bt.list = (uint8_t)up;
    st = BTA(state)();
    if (st != bt.was) {
        char nm[17];
        if (!BTA(known)(bt.cur, nm))
            nm[0] = 0;
        if (st == PLAT_BTA_STREAMING)
            say_bs(S_BT_AUDIO, nm);
        else if (st == PLAT_BTA_REFUSED)
            say_no_bb(S_BT_AUDIO, S_REFUSED);
        else if (st == PLAT_BTA_FAILED && (bt_linking(bt.was) || bt.was == PLAT_BTA_STREAMING))
            say_no_bb(S_BT_AUDIO, bt.was == PLAT_BTA_STREAMING ? S_CONNECTION_LOST : S_NO_ANSWER);
        bt.was = (uint8_t)st;
    }
    btdev_page(up == 2);                         /* the MIDI devices: looked for while their list is up */
    while ((ev = btdev_event()) != BTDEV_NONE)
        if (ev == BTDEV_CONNECTED)
            say_bs(S_CONNECTED_2, btdev_name());
        else if (ev == BTDEV_NO_ANSWER || ev == BTDEV_LOST)
            say_no(btdev_word(ev), btdev_name());
    if (up == 2 && plat_ble_linked() && !btdev_busy()) {   /* a computer connected meanwhile: no devices */
        lst.open = 0;
        say_no_bb(S_NO_DEVICE, S_COMPUTER_CONNECTED);
    }
    pk = BT_PASSKEY();
    if (pk != bt.pin) {                          /* the pairing code, said digit by digit (the header shows it) */
        bt.pin = pk;
        if (pk >= 0) {
            char t[12];
            for (int i = 5, v = pk; i >= 0; i--, v /= 10)
                t[2 * i] = (char)('0' + v % 10), t[2 * i + 1] = ' ';
            t[11] = 0;
            sp_msg("PIN", t, ANN_NOW);
        }
    }
}

/* Song slot insert / duplicate / delete (returns 1 if list should close) */
static int song_slot_edit(int a)
{
    song_t *sg = &pats.song;
    int cur = ui.name_slot <= sg->len ? ui.name_slot : sg->len;
    if (a != A_INSERT_SLOT && cur >= sg->len) {
        say_no_b(S_NO_SLOT_HERE);
        return 0;
    }
    if (a != A_DELETE_SLOT && sg->len >= NSONG) {
        say_no_bb(S_SONG_FULL, S_N_64_SLOTS_AT_MOST);
        return 0;
    }
    undo_arr();
    if (a == A_DELETE_SLOT) {
        for (int i = cur; i + 1 < sg->len; i++)
            sg->slot[i] = sg->slot[i + 1];
        sg->len--;
        song_edited(cur, 0);
    } else {
        int at = a == A_DUP_SLOT ? cur + 1 : cur;
        for (int i = sg->len; i > at; i--)
            sg->slot[i] = sg->slot[i - 1];
        if (a == A_DUP_SLOT)
            sg->slot[at] = sg->slot[cur];
        else {
            sg->slot[at].scene = (uint8_t)cur_scene();
            sg->slot[at].rep = cur ? sg->slot[cur - 1].rep : SONG_REP_DEF;
            sg->slot[at].rise = 0;
            slot_tail_set(&sg->slot[at], 0);
        }
        sg->len++;
        song_edited(at, 1);
        ui.name_slot = (uint8_t)at;
    }
    mark_dirty();
    say_bb(a == A_DUP_SLOT ? S_DUPLICATED : a == A_INSERT_SLOT ? S_INSERTED : S_DELETED,
           a == A_INSERT_SLOT ? S_THIS_SCENE : S_SLOT);
    return 1;
}
static void action_run(int a)
{
    if (pick_sets(a))                            /* (ALGORITHM sets them) */
        return;
    if (a >= A_PROJ1 && a <= A_PROJ_LAST) {
        act_project(a - A_PROJ1);
        return;
    }
    const int trk = sel_trk();
    switch (a) {
    case A_MOD_REMOVE: case A_MOD_CLEAR: {       /* the lane picked: gone, or its values */
        const int l = mod_lane_now();
        char t[24];
        if (l < 0)
            break;
        mod_tgt_name(lane_mod_tgt(&pats.lane[l]), pats.lane[l].param, t);
        mod_lane_drop(pats.lane, l, a == A_MOD_CLEAR);   /* (every page's lane of it) */
        if (a == A_MOD_REMOVE && ui.mod_lane)
            ui.mod_lane--;
        mod_edited();
        say_bs(a == A_MOD_REMOVE ? S_REMOVED : S_CLEARED, t);
        break;
    }
    case A_MOD_LANE: {                           /* SEL on a lane's row: that lane picked (its REMOVE and CLEAR) */
        uint8_t ix[NMODL];
        char t[24], w[8];
        const int i = mod_row_lane(), n = mod_lanes_now(ix);
        if (i >= n)
            break;
        ui.mod_lane = (uint8_t)i;
        mod_tgt_name(lane_mod_tgt(&pats.lane[ix[i]]), pats.lane[ix[i]].param, t);
        s_num(w, T(LANE_), (uint32_t)i + 1u);
        say(w, t);
        return;                                  /* (the list stays: this lane's actions under its name) */
    }
    case A_MOD_ADD: {
        int pg, p = mod_pick_param(&pg);
        if (p < 0)
            say_no_bb(S_NO_KNOB, S_CHOOSE_A_PAGE_AND_A_KNOB);
        else
            mod_add(mod_pick_tgt(), p);
        break;
    }
    case A_GO_FX1: case A_GO_FX2:                /* Sends: FX 1's or FX 2's page, GLO's */
        lst.open = 0;
        ui.page = ui.pg_last[G_GLO] = (uint8_t)(a == A_GO_FX1 ? P_FX1 : P_FX2);
        ui.touched = -1;
        break;
    case A_MOD_LEARN: case A_MOD_TLEARN:          /* the next knob turned by hand: a new lane's target, or the
                                                  * lane picked's */
        ui.mod_learn = a == A_MOD_LEARN ? 1 : 2;
        say_bb(S_LEARN, S_TURN_A_KNOB_ON_ANY_PAGE);
        break;
    case A_CLEAR_NOTES:
        if (trk == AUX_WEAVE) {                  /* WEAVE: the scene's weave pattern, empty */
            wvpat_t *wp = &pats.weave[pats.scene[cur_scene()].weave % NPATT];
            undo_arr();
            memset(wp->st, 0, sizeof wp->st);
            mark_dirty();
            say_bb(S_CLEARED, S_WEAVES);
            break;
        }
        act_clear_notes();
        say_bb(S_CLEARED, S_NOTES_2);
        break;
    case A_CLEAR_LOCKS: act_clear_locks(); say_bb(S_CLEARED, S_LOCKS); break;
    case A_CLEAR_SOUND: {                        /* a kit: the key shown off every step of the pattern, its settings
                                                  * and pitch on them with it */
        const int snd = ui.dsound % NDRUM;
        tpat_t *tp = tpat(trk);
        int n = 0;
        if (!is_drum(trk))
            break;
        undo_keep();
        for (int s = 0; s < tp_len(tp); s++) {
            if (!kit_has(pst(tp, s), snd + 1))
                continue;
            step_t *st = pstw(tp, s);
            kit_toggle(st, snd + 1);
            hit_sound_off(trk, cur_pat(trk), s, snd);
            step_fresh_if_empty(st);
            n++;
        }
        if (n)
            mark_dirty();
        say_bs(n ? S_CLEARED : S_NOTHING_TO_CLEAR, nm_at(DL_SOUND_NAME, snd % DL_NSOUND));
        break;
    }
    case A_CLEAR_BOTH: act_clear_notes(); act_clear_locks(); say_bb(S_CLEARED, S_NOTES_AND_LOCKS); break;
    case A_COPY_PAT: case A_COPY_BAR: case A_COPY_STEP:
        clip_trk = (uint8_t)trk;
        clip_pat = (uint8_t)cur_pat(trk);
        clip_kind = a == A_COPY_PAT ? CK_PAT : a == A_COPY_BAR ? CK_BAR : CK_STEP;
        clip_from = (uint8_t)(a == A_COPY_BAR ? ui.bar * 16 : a == A_COPY_STEP ? step_shown(ui.held_first) : 0);
        clip_ok = 1;
        ui.held_used = 1;
        say_bb(S_COPIED, a == A_COPY_PAT ? S_PATTERN_2 : a == A_COPY_BAR ? S_BAR_3 : S_STEP_2);
        break;
    case A_PASTE_PAT: act_paste_pat(); break;
    case A_SL_ADD: case A_SL_REMOVE: sl_edit(a == A_SL_ADD ? CE_ADD : CE_REMOVE, 0); break;
#if FM1B_MAPPS
    case A_REC_SAMPLE: act_rec_sample(); return;
#endif
    case A_SL_START: case A_SL_SAMPLE: sl_edit(a == A_SL_START ? CE_START : CE_CLEAR, 4 << ui.sl_start); break;
    case A_CLEAR_STEP_LOCKS: step_clear_locks_held(); break;
    case A_CLEAR_STEP: step_clear_held(); break;
    case A_PASTE_BAR: case A_PASTE_STEP: case A_PASTE_LOCKS: act_paste(a == A_PASTE_LOCKS); break;
    case A_WEAVE: act_keep_weave(); break;
    case A_CLEAR:
        action_run(ui.pick_clear % 3u == 0 ? A_CLEAR_NOTES : ui.pick_clear % 3u == 1 ? A_CLEAR_LOCKS : A_CLEAR_BOTH);
        return;
    case A_ROTATE: {                             /* (its steps one undo) */
        int r = pick_amount(ui.pick_rot);
        char t[12];
        mv_end();                                /* (a stage of its own) */
        pat_rotate(r, 0xFF);
        s_num(t, r < 0 ? T(left_) : T(right_), (uint32_t)(r < 0 ? -r : r));
        say_bs(S_ROTATED, t);
        break;
    }
    case A_SHIFT: {
        int v = pick_amount(ui.pick_shift);
        char t[12];
        if (pattern_shift(trk, v, 0)) {
            s_num(t, v < 0 ? "-" : "+", (uint32_t)(v < 0 ? -v : v));
            say_bs(S_SHIFTED, t);
        }
        break;
    }
    case A_PASTE:
        if (ui.pick_paste & 1u)
            act_paste(1);
        else if (clip_kind == CK_BAR)
            act_paste(0);
        else
            act_paste_pat();
        break;
    case A_COPY_EMPTY: act_copy_empty(); break;
    case A_COPY_SOUND: snd_clip = (uint8_t)(trk + 1); say_bb(S_COPIED, is_drum(trk) ? S_KIT_2 : S_SOUND_2); break;
    case A_PASTE_SOUND: act_paste_sound(); break;
    case A_COPY_KEY:
        key_clip = (uint8_t)(trk + 1);
        key_clip_k = (uint8_t)(ui.dsound % DL_NSOUND);
        say_bs(S_COPIED, nm_at(DL_SOUND_NAME, key_clip_k));
        break;
    case A_PASTE_KEY: act_paste_key(); break;
    case A_COPY_SCENE: {
        char t[8];
        scene_clip = (uint8_t)(cur_scene() + 1);
        s_num(t, "S", (uint32_t)scene_clip);
        say_bs(S_COPIED, t);
        break;
    }
    case A_PASTE_SCENE: act_paste_scene(); break;
    case A_DUP_SLOT: case A_INSERT_SLOT: case A_DELETE_SLOT:
        if (!song_slot_edit(a))
            return;
        break;
    case A_CLEAR_BAR: act_clear_bar(); break;
    case A_DUP_BAR: act_dup_bar(); break;
    case A_DEL_BAR: act_del_bar(); break;
    case A_LOOP_BAR: act_loop_bar(); break;
    case A_DOUBLE: act_double(); break;
    case A_ENGINE: {                             /* another engine: its first sound */
        int f = preset_first(ui.pick_engine);
        set_tp(trk, TP_ENGINE, ui.pick_engine);
        if (f >= 0) {
            preset_apply(trk, f);
            ui.preset_i = (uint16_t)f;
        } else                                   /* (multi: no presets, its sound a file on the card: its knobs' own
                                                  * defaults, no instrument) */
            for (int q = TP_E1; q <= TP_E4; q++)
                set_tp(trk, q, tp_info(q, ui.pick_engine)->def);
        if (ui.pick_engine == EG_SLICE)          /* its notes pick slices: the conductor's chords would move them */
            set_tp(trk, TP_BRAIN, 0);
        say_engine(ui.pick_engine % NENGINE);
        break;
    }
    case A_EFFECT: {                             /* a slot list's effect: its row's (no memory there: refused) */
        int ef = 0;
        while (ef < NEF - 1 && lst.row[lst.sel].name != nm_at(EF_N, ef))
            ef++;
        if (lst.row[lst.sel].val[0] == 'n') {
            say_no_bs(S_NO_MEMORY_2, nm_at(EF_N, ef));
            return;
        }
        slot_effect(list_slot_pg(), ef, 0);
        break;
    }
    case A_PRESET:
        if (NPRESETS) {
            load_preset(trk, ui.pick_preset % NPRESETS);
            ui.preset_i = ui.pick_preset;
            say_bs(S_PRESET_3, preset_nm(ui.pick_preset % NPRESETS));
        }
        break;
    case A_SCRAMBLE: act_scramble(); say_b(S_SCRAMBLED); break;
    case A_SAVE_PRESET: act_save_preset(ui.pick_slot % NUSER_PRESETS); return;
    case A_KIT:                                  /* (heard already: kept as it is; else loaded now; custom: back) */
        if (ui.pick_kit >= NKITS) {
            if (kaud.on && kaud.soon)
                kit_custom();
        } else if (!kaud.on || kaud.soon) {
            kit_quiet = kaud.on;
            act_kit(ui.pick_kit % NKITS);
            kit_quiet = 0;
        }
        kaud.on = kaud.soon = 0;
        break;
    case A_SAVE_KIT: act_save_kit(ui.pick_kslot % NUSER_KITS); return;
    case A_INIT:
        undo_sound(trk);
        sound_reset(proj.trk[trk].par, proj.trk[trk].par[TP_ENGINE]);
        memset(proj.trk[trk].name, 0, NAME_LEN);
        engine_set_all(trk);
        mark_dirty();
        say(T(RESET), nm_at(EG_NAME, proj.trk[trk].par[TP_ENGINE] % NENGINE));
        break;
    case A_REMOVE_NOTE: act_remove_note(lst.row[lst.sel].remove.note); break;
    case A_CLEAR_SONG: ask_b(S_CLEAR_THE_SONG, do_clear_song); return;
    case A_PLAY_SONG:                            /* (from the top: slot 1) */
        ui.page = P_SONG;
        ui.name_slot = 0;
        if (playing())
            engine_transport(0);
        play_press();
        break;
    case A_NEW_PROJ: ask_b(S_NEW_PROJECT_2, do_new_proj); return;
    case A_RANDOM_SOUNDS: ask_b(S_NEW_SOUNDS_ON_T2_TO_T8, do_random_sounds); return;
    case A_SAVE_TO: act_save_slot(ui.pick_save % NPROJ); break;
    case A_CLEAR_SCENE: act_clear_scene_ask(); return;
    case A_PANIC: engine_panic(); say_b(S_ALL_NOTES_OFF); break;
    case A_BT_ADEV: bt_list(1); return;
    case A_BT_DEVICE:
        if (!bt.midi) {
            say_no_bb(S_BT_MIDI_OFF, S_TURN_IT_ON_FIRST);
            return;
        }
        bt_list(2);
        return;
    case A_BT_DEV: bt_row(); break;
    case A_BT_LOOK:
        if (bt_linking(BTA(state)()) || BTA(state)() == PLAT_BTA_STREAMING)
            BTA(hangup)();                       /* (looking ends the link: the radio does one or the other) */
        BTA(on)(1);
        BTA(scan)(1);
        say_bb(S_LOOKING_2, S_FOR_AUDIO_DEVICES);
        return;
    case A_BT_FORGET: {
        char q[32], nm[17];
        if (!BTA(known)(ui.pick_bt, nm))
            return;
        ui.ask_arg = ui.pick_bt;
        s_cat2(bpe_cat(q, S_FORGET), nm, "?");
        ask(q, do_bt_forget);
        return;
    }
    case A_BT_DISCONNECT:
        if (btdev_save() == BTDEV_LET_GO)
            say_bs(S_DISCONNECTED, btdev_name());
        break;
    default: break;
    }
    lst.open = 0;
}
static void list_sel(void)
{
    const int trk = sel_trk();
    if (lst.step_sel && !step_sel_matches()) {
        step_sel_cancel();
        return;
    }
    list_build();
    if (!lst.n)
        return;
#if LOOM_CARD
    if (lst.row[lst.sel].kind == LK_KNOB) {          /* a sample knob's row: the card's files to pick from */
        const int pg = lst.row[lst.sel].id >> 2, k = lst.row[lst.sel].id & 3;
        const int p = tp_page_param(pg, k, trk);
        if (p >= 0 && !is_aux(trk) && (tp_info_par(p, proj.trk[trk].par)->kind == PK_SAMPLE ||
                                       tp_info_par(p, proj.trk[trk].par)->kind == PK_INST)) {
            fb_open(trk, p);
            return;
        }
    }
#endif
    if (lst.row[lst.sel].off) {                      /* (there, but not now: why) */
        say_no(lst.row[lst.sel].name, lst.row[lst.sel].val);
        return;
    }
    if (lst.row[lst.sel].kind == LK_MENU) {
        list_enter(lst.row[lst.sel].id);
        return;
    }
    if (lst.row[lst.sel].kind == LK_KNOB && lst.row[lst.sel].id == (P_LFO << 2 | 3) && lfo_aims(proj.trk[trk].par)) {
        list_enter(SM_LFOT);                         /* the LFO's TARGET: all of them, on the one in use */
        for (int r = 0; r < lst.n; r++)
            if (lst.row[r].val[0] == 'i')
                lst.sel = (uint8_t)r;
        list_scroll(1);
        return;
    }
    if (lst.sub == SM_LFOT) {                        /* one picked: the LFO moves it */
        const uint8_t *par = proj.trk[trk].par;
        int m, x, r = -1, nth = 0;
        for (int i = 0; i < lst.sel; i++)        /* (the row's place among them: two may have one name) */
            nth += lst.row[i].kind == LK_ACTION;
        for (int i = 0; i < NLFO_TARGET; i++)
            if (lfo_target_at(par, i, &m, &x) && !nth--) {
                r = i;
                break;
            }
        if (r >= 0)
            lfo_put(trk, is_midi(trk) ? par[TP_LDEST] : m | (par[TP_LDEST] & LD_FREE), x);
        list_back();
        return;
    }
    if (lst.row[lst.sel].two) {                      /* a switch: the other value (#155) */
        const int r = lst.sel, was = lst.row[r].two;
        list_change(was == 1 ? 1 : -1);
        list_build();
        if (lst.row[r].two == was)                   /* (a knob whose values run the other way) */
            list_change(was == 1 ? -1 : 1);
        return;
    }
    if (lst.row[lst.sel].kind == LK_KNOB || (lst.row[lst.sel].kind == LK_PICK && pick_sets(lst.row[lst.sel].id)))
        return;                                      /* (a setting or a knob: ALGORITHM changes it, HOME goes back: #140) */
    if (lst.row[lst.sel].kind == LK_ACTION && list_key() < 0 && !lst.bt && lst.row[lst.sel].id != A_REMOVE_NOTE)
        held_act = lst.row[lst.sel].id;
    if (lst.row[lst.sel].kind == LK_ACTION || lst.row[lst.sel].kind == LK_PICK)
        action_run(lst.row[lst.sel].id);
}

/* ------------------------------------------------------------- input --- */
static void save_key(int k)
{
    int w = ui.knote[k];
    if (w > 15)
        return;
    if (ui.page >= P_ENGINE && ui.page <= P_PLAYERS3 && ui.page != P_THROWS && !is_aux(sel_trk())) {
        act_save_preset(w);
        return;
    }
    if (w >= NPROJ) {
        say_no_bb(S_THREE_PROJECTS, S_USE_KEYS_1_TO_3);   /* (the card build: 16, a key each) */
        return;
    }
    act_save_slot(w);
}
static uint16_t pad_down, pad_up;                /* (midicc.c cc_step: the pads down, and let go since pads_in looked) */
/* the step keys held from MIDI in (midicc.c cc_step), as the white keys they stand for. A press counts only where the
 * white keys are steps and no button is held; a release always. One let go before it was seen still shows as a press here,
 * then a release the next time */
static uint32_t pads_in(uint32_t btn)
{
    static uint16_t in;                          /* the presses taken */
    const int rec = ui.rec_armed || seq.rec || seq.rec_wait;
    const int steps = !btn && !ui.ask && !lst.open &&
                      (ui.page == P_MOD || kit_edit_steps() ||
                       (steps_page(ui.page) && !rec && !ui.chordmode));
    uint32_t m = 0;
    if (!steps)
        pad_down &= in;
    in = pad_down;
    pad_down &= (uint16_t)~pad_up;
    pad_up = 0;
    for (int w = 0; w < 16; w++)
        if (in >> w & 1u)
            m |= 1u << WHITE_K[w];
    return m;
}
static void input(void)
{
    const uint32_t btn = plat_buttons(), pads = pads_in(btn), keys = tk_keys | pads;   /* (the keys as the tick saw
                                                  * them: app_tick) */
    uint32_t ch, i;
    int32_t e, ev[NE];
    if (ui.sel_steps && ui.sel_lock_pat != PAT_NONE && !step_sel_matches())
        step_sel_cancel();
    else if (lst.step_sel && !lst.open)
        step_sel_end();
    ch = btn ^ ui.btn;
    ui.btn = btn;
    if (ch || keys != ui.keys)
        sp_in_t = plat_ms();
    for (i = 0; i < NB; i++) {
        uint32_t m = 1u << i;
        int hold = i != B_PLAY;
        if (!(ch & m))
            continue;
        if (btn & m) {
            ui.any_btn = 1;
            ui.card = 0;
            ui.btn_used |= btn & ~m;
            ui.btn_used &= ~m;
            ui.btn_t[i] = plat_ms();
            if (i == B_SEL && ui.held && ui.lockpg && !lst.open && !ui.ask)
                step_sel_begin(smv.keys ? smv.keys : ui.held);
            if (i == B_HOME && ui.ask) {
                ask_end(0);
                ui.btn_used |= m;
                continue;
            }
            if ((i == B_REC || i == B_PLAY) && home_held() && !ui.ask) {
                do_undo(i == B_PLAY);
                ui.btn_used |= m | 1u << B_HOME;
                continue;
            }
            if (i == B_REC && list_proj() >= 0) {    /* PROJECTS: REC deletes the one chosen (asked: REC again is nothing) */
                if (!ui.ask)
                    act_del_proj(list_proj());
                ui.btn_used |= m;
                continue;
            }
            if (i == B_PLAY && (ui.btn >> B_SEL & 1u) && !ui.ask) {   /* SEL held + PLAY: every sound stops at once
                                                  * (the song plays on) */
                engine_panic();
                say_b(S_ALL_NOTES_OFF);
                ui.btn_used |= m | 1u << B_SEL;
                continue;
            }

            if (lst.step_sel && !ui.ask && (ui.sel_steps & ~ui.sel_released) &&
                (i == B_ARP || i == B_EDIT || i == B_ENV || i == B_FX || i == B_LFO)) {
                lst.open = 0;                    /* the step menu open, a step still held: to its locks or tricks */
                step_sel_end();
            }
            if (!lst.step_sel && ui.held && steps_page(ui.page) && i == B_ARP && is_seqt(sel_trk())) {   /* the held steps' tricks */
                ui.trickpg = 1;
                ui.lockpg = 0;
                ui.held_used = 1;
                ui.touched = -1;
                ui.btn_used |= m;
                continue;
            }
            if (!lst.step_sel && ui.held && steps_page(ui.page) && (i == B_EDIT || i == B_ENV || i == B_FX || i == B_LFO) &&
                !is_aux(sel_trk())) {
                const int trk = sel_trk();
                ui.trickpg = 0;
                ui.lockpg = (uint8_t)(1 + (i == B_EDIT ? P_ENGINE : i == B_ENV ? P_ENV
                                           : i == B_FX ? (is_drum(trk) ? P_SENDS : P_CHARACTER) : P_LFO));
                if (is_drum(trk)) {                 /* a kit's locks reach the key the step plays: the one shown
                                                     * if the step has it, else the step's first */
                    const step_t *st = pst(tpat(trk), step_shown(ui.held_first));
                    if (!kit_has(st, ui.dsound + 1) && kit_first(st))
                        ui.dsound = (uint8_t)(kit_first(st) - 1);
                }
                ui.held_used = 1;
                ui.touched = -1;
                ui.btn_used |= m;
                continue;
            }
            if (!lst.step_sel && ui.page == P_STEPS && i == B_SEQ && is_seqt(sel_trk()) && !is_drum(sel_trk()) &&
                (ui.held || ui.chordmode)) {   /* a tap toggles chord mode; on, it writes past the step's own
                                               * release too, until a tap turns it off again */
                const int trk = sel_trk();
                if (!ui.chordmode) {
                    ui.chord_held = ui.held;
                    ui.chord_anchor = (uint8_t)step_shown(ui.held_first);
                    ui.chord_pat = (uint8_t)cur_pat(trk);
                    ui.chord_pool = (uint8_t)chord_uses_pool(trk);
                }
                ui.chordmode = (uint8_t)!ui.chordmode;
                if (!ui.chordmode)
                    ui.chord_pool = 0;
                ui.chord_down = 0;
                say_bb(ui.chord_pool ? S_POOL : S_CHORD_2, ui.chordmode ? S_ON_2 : S_OFF);
                ui.held_used = 1;
                ui.touched = -1;
                ui.btn_used |= m;
                continue;
            }
            if ((i == B_OCTDN || i == B_OCTUP) && sl_oct(i == B_OCTUP ? 1 : -1)) {
                ui.btn_used |= m;
                continue;
            }
            if (i == B_REC)
                rec_cin_auto = 0;
            if (i == B_REC && playing() && !ui.ask) {
                rec_down();
                continue;
            }
            if (!hold)
                button_down((int)i);
        } else {
            if (i == B_SEL && ui.sel_steps && !lst.step_sel)
                step_sel_end();
            if (ui.card == i + 1u)
                ui.card = 0;
            if (i == B_REC)
                rec_cin_auto = 0;
            if (i == B_REC && ui.rec_held) {
                rec_up();
                continue;
            }
            if (hold && !(ui.btn_used & m))
                button_up((int)i);
        }
    }
    if ((btn & (1u << B_OCTDN | 1u << B_OCTUP)) == (1u << B_OCTDN | 1u << B_OCTUP))
        ui.btn_used |= 1u << B_OCTDN | 1u << B_OCTUP;
    if (lst.step_sel && !lst.open)
        step_sel_end();
    holds();
    ch = keys ^ ui.keys;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u) {
            if (keys >> i & 1u) {
                ui.card = 0;
                ui.btn_used |= btn;
                pad_key = (uint8_t)(pads >> i & 1u);
                key_down((int)i);
                if (!pad_key)                    /* (a pad's: no note of the tick's to take back) */
                    tk_settle((int)i);
                pad_key = 0;
            } else {
                if (ui.kmode[i] == KM_SAVE) {
                    ui.kmode[i] = KM_NONE;
                    save_key((int)i);
                } else
                    key_up((int)i);
            }
        }
    if (ui.lockpg == P_LFO2 + 1 && step_lfo_pages() == 1) {
        ui.lockpg = P_LFO + 1;
        ui.touched = -1;
    }
    for (i = 0; i < NE; i++)
        if ((ev[i] = plat_enc((int)i)) != 0) {
            sp_in_t = plat_ms();
            ui.card = 0;
            ui.btn_used |= btn;
        }
    if (btn || keys || ch)
        ui.act_t = plat_ms();
    if (ui.ask)
        return;
    if ((e = ev[EN_SELECT]) != 0 && !lst.open && (ui.trickpg || (pl_lock_page() && !is_drum(sel_trk())))) {
        /* held steps' ARP: tricks, their chances, then the steps' Players pages (locks: the player and its knobs), the
         * ones with knobs for the step's player; a kit's: tricks and chances */
        static const uint8_t RING[5] = {0, 0, P_PLAYERS + 1, P_PLAYERS2 + 1, P_PLAYERS3 + 1};
        const int trk = sel_trk(), nr = is_drum(trk) ? 2 : 5;
        int i = ui.trickpg ? ui.trickpg - 1 : ui.lockpg - 1 - P_PLAYERS + 2;
        for (int n = 0; n < nr; n++) {
            i = ((i + (e > 0 ? 1 : -1)) % nr + nr) % nr;
            if (i < 2)
                break;
            ui.lockpg = RING[i];                 /* (pl_type: the step's player decides which have knobs) */
            if (tp_page_param(RING[i] - 1, 0, trk) >= 0)
                break;
        }
        ui.lockpg = RING[i];
        ui.trickpg = (uint8_t)(i < 2 ? i + 1 : 0);
        ui.touched = -1;
        e = 0;
    }
    if (e && ui.lockpg && !lst.open) {           /* the lock editor: the module's other pages (the
                                                  * track's own); a list open over it keeps SELECT for its rows */
        const int page = ui.lockpg - 1;
        int g = page_group(page), f = PAGE_BTN[g].first, n = step_lfo_page(page) ? step_lfo_pages() : group_n(g), pg = page - f;
        if (PAGE_BTN[g].btn == B_FX) {           /* the track's own: Character, Insert and Sends */
            f = P_CHARACTER;
            n = 3;
            pg = ui.lockpg - 1 - f;
        }
        if (PAGE_BTN[g].btn == B_EDIT || PAGE_BTN[g].btn == B_ENV) {   /* EDIT's and ENV's in the track's own
                                                  * order and set (knit: Osc 2 second; acid: no Env 2)*/
            pg = grp_index(ui.lockpg - 1);
            pg = ((pg < 0 ? 0 : pg + (e > 0 ? 1 : -1)) % n + n) % n;
            ui.lockpg = (uint8_t)(grp_page(g, pg) + 1);
        } else {
            pg = ((pg + (e > 0 ? 1 : -1)) % n + n) % n;
            ui.lockpg = (uint8_t)(f + pg + 1);
        }
        e = 0;
    }
    if (e) {
        if (home_held())
            set_tempo_x10((int)proj.tempo_x10 + accel(EN_SELECT, e) * 10);
#if LOOM_CARD
        else if (cfb.on)
            fb_move((int)e);
#endif
        else if (lst.open)
            list_move(e);
        else
            page_turn(e > 0 ? 1 : -1);
    }
    if ((e = ev[EN_ALGO]) != 0) {
#if LOOM_CARD
        if (cfb.on)
            fb_move((int)e * FB_ROWS);             /* (a screen at a time) */
        else
#endif
        if (lst.open)
            list_change(e);
        else if (page_btn_held(B_EDIT) && !is_aux(sel_trk())) {   /* EDIT held: ALGORITHM picks the engine */
            const int trk = sel_trk();
            ui.pick_engine = (uint8_t)eg_step(proj.trk[trk].par[TP_ENGINE], e > 0 ? 1 : -1);
            if (ui.pick_engine != proj.trk[trk].par[TP_ENGINE])
                action_run(A_ENGINE);
        } else
            track_step((int)e);
    }
    if ((e = ev[EN_PRESET]) != 0 && !lst.step_sel) {
        if (home_held())
            scene_go(scene_next(e > 0 ? 1 : -1), scene_when());
        else
            presets(e);
    }
    for (i = 0; i < 4; i++)
        if ((e = ev[EN_K1 + i]) != 0) {
            if (lst.open && !ui.card)
                continue;
            knob((int)i, e);
        }
}

/* ------------------------------------------------------------- lights --- */
/* a kit with some of its sounds muted, not all (off: their bits): its black key flashes, dark a third of the time */
static int part_dark(int t, int off)
{
    const int all = (1 << NDRUM) - 1;
    return is_drum(t) && (off & all) && (off & all) != all && plat_ms() % 600u >= 400u;
}
#define BLACK_MASK 0x0252A52Au                   /* bits of BLACK_K[0..10] */
/* a kit's black key held on Arrange, Mix or with GLO: its sounds on white keys 1-11, lit unless off (muted), dark for
 * a moment as each plays (#88: on the white keys a glow and a flash look alike) */
static uint32_t kit_held_keys(uint32_t off)
{
    uint32_t m = 0;
    for (int i = 0; i < NDRUM; i++)
        if (!(off >> i & 1u) && !(playing() && pad_hit(i)))
            m |= 1u << WHITE_K[i];
    return m;
}
#define STEP_FLASH_MS 100u
static void leds(void)
{
    uint32_t b = 0, k = 0, dim = 0, mid = 0, i;
    int trk = sel_trk(), rec = recording(), mixk = ui.page == P_MIX;
    const int kh = ui.page == P_ARRANGE ? kit_mute_hold() : -1;
    const int mkh = mixk ? mix_kit_hold() : -1, gkh = mix_kit_hold();   /* (gkh: Mix's, or GLO held elsewhere) */
    eng_hit_trk = (int8_t)(kh >= 0 ? ui.knote[kh] & 0x7F : gkh >= 0 ? ui.knote[gkh] & 0x7F : proj.trk_sel);
    drum_fade();
    if (playing())
        b |= 1u << B_PLAY;
    if (rec)
        b |= 1u << B_REC;
    if (ui.dirty)
        b |= 1u << B_SAVE;
    b |= 1u << PAGE_BTN[page_group(ui.page)].btn;
    if (ui.freeplay && (plat_ms() / 250u & 1u))
        b &= ~(1u << B_SEQ);                     /* free play: SEQ blinks */
    if (proj.lights) {
        if ((steps_page(ui.page) || kit_edit_steps()) && is_seqt(trk)) {   /* (a kit's EDIT pages: its steps too) */
            const tpat_t *tp = tpat(trk);
            int ph = shown_pos(trk), slen = shown_len(trk);
            for (i = 0; i < 16; i++) {
                int s = ui.bar * 16 + (int)i;
                if ((steps_page(ui.page) ? step_on(pst(tp, s), trk) : kit_has(pst(tp, s), ui.dsound + 1)) && s < slen)
                    mid |= 1u << WHITE_K[i];
                else if (proj.lights == 3 && s < slen)   /* (night: the empty steps glow) */
                    dim |= 1u << WHITE_K[i];
                if (playing() && s == ph)
                    k |= 1u << WHITE_K[i];
            }
            for (i = 0; is_drum(trk) && i < NDRUM; i++) {   /* a kit's keys: the glow, dark when muted; a flash as each
                                                      * plays; the one shown lit, dark for its flash */
                const int slot = kit_slot(trk), hit = playing() && pad_hit((int)i);
                if (i == ui.dsound % NDRUM ? !hit : hit)
                    k |= 1u << BLACK_K[i];
                else if (!hit && !(slot >= 0 && slot < NKITM && seq.kmute[slot] >> i & 1u) && !(mix_keys(trk) >> i & 1))
                    dim |= 1u << BLACK_K[i];
            }
            k |= ui.keys;
        } else if (ui.page == P_MOD) {           /* the MOD page: the steps the lane picked has a value on, the playhead */
            const int l = mod_lane_now(), pt = mod_pat_now(), len = md_len(&pats.mod[pt]);
            for (i = 0; i < 16; i++) {
                int st = ui.bar * 16 + (int)i;
                if (l >= 0 && st < len && mval(l, st) != LOCK_NONE)
                    mid |= 1u << WHITE_K[i];
                if (playing() && seq.mod_pat == pt && st == seq.mod_pos)
                    k |= 1u << WHITE_K[i];
            }
            k |= ui.keys;
        } else if (ui.page == P_GLFO) {          /* the shared LFO: the tracks it moves, the kit sound (12: all) */
            int ks = proj.trk[AUX_BRAIN].par[TP_P1], kit = 0;   /* (the tracks and, with a kit among those it moves, its
                                                  * sounds to choose: the glow) */
            for (i = 0; i < NTRK; i++)
                if (glfo_route() >> i & 1u) {
                    k |= 1u << BLACK_K[i];
                    kit |= is_drum((int)i);
                } else
                    dim |= 1u << BLACK_K[i];
            for (i = 0; kit && i <= NDRUM; i++)
                if ((int)i == (ks >= 1 && ks <= NDRUM ? ks - 1 : NDRUM))
                    k |= 1u << WHITE_K[i];
                else
                    dim |= 1u << WHITE_K[i];
            k |= ui.keys;
        } else if (kh >= 0) {                    /* a kit's black key held on Arrange: its sounds in the scene */
            const int ks = kit_slot(ui.knote[kh] & 0x7F);
            k |= kit_held_keys(ks < 0 ? 0u : seq.kmute[ks]);
            k |= 1u << kh;
        } else if (ui.page == P_ARRANGE) {       /* the page of scenes on the white keys (scene_pg) */
            int f = ui.scene_pg * 16;
            for (i = 0; i < 16; i++)
                if (pats.scene[f + i].used)
                    dim |= 1u << WHITE_K[i];
            if (cur_scene() / 16 == ui.scene_pg)
                k |= 1u << WHITE_K[cur_scene() % 16];
            if (playing() && seq.cue < NSCENE && seq.cue / 16 == ui.scene_pg && seq.cue != cur_scene() &&
                (seq.step_tick & 3u) < 2u)
                k |= 1u << WHITE_K[seq.cue % 16];        /* the scene cued blinks on the beat */
            for (i = 0; i <= MOD_BIT; i++)           /* a track's black key: off muted, full the selected, mid the rest
                                                      * (11: the MOD track) */
                if (i < NTRK && kit_slot((int)i) >= 0 && part_dark((int)i, seq.kmute[kit_slot((int)i)]))
                    continue;
                else if (!(seq.mute >> i & 1u)) {
                    if (i == MOD_BIT ? mod_sel() : (int)i == trk && !mod_sel())
                        k |= 1u << BLACK_K[i];
                    else
                        mid |= 1u << BLACK_K[i];
                }
        } else if (mkh >= 0) {                   /* a kit's black key held on Mix: its keys heard */
            k |= kit_held_keys(mix_keys(ui.knote[mkh] & 0x7F)) | 1u << mkh;
        } else {
            if (!mixk && ui.page >= P_PLAYERS && ui.page <= P_PLAYERS3 && trk < NTRK && !is_drum(trk)) {
                const int base = KEY_BASE + ui.oct * 12;   /* Players: held pitches full, keys down the glow */
                for (i = 0; i < 27; i++) {
                    const int n = base + (int)i;
                    if (n < 128 && (play_m[n >> 5] >> (n & 31) & 1u))
                        k |= 1u << i;
                    else if (ui.keys >> i & 1u)
                        dim |= 1u << i;
                }
            } else
                k |= ui.keys;
            if (!mixk && trk == AUX_BRAIN) {     /* the conductor: degree root full, other octaves mid */
                int r = seq_brain_root(&seq);
                for (i = 0; i < 27; i++) {
                    int d = key_note((int)i) - r;
                    if (!d)
                        k |= 1u << i;
                    else if (d % 12 == 0)
                        mid |= 1u << i;
                }
                if (ui.page == P_PLAY || ui.page == P_SUB) {   /* its black keys choose tracks: those that follow it, or
                                                  * the one it follows, lit; the others that can, the glow */
                    k &= ~BLACK_MASK, mid &= ~BLACK_MASK;
                    for (i = 0; i < NTRK; i++)
                        if (ui.page == P_PLAY ? (int)(seq.brain_route >> i & 1u) : proj.trk[AUX_BRAIN].par[TP_E1] == i + 1u)
                            k |= 1u << BLACK_K[i];
                        else if (!is_drum((int)i) && !is_midi((int)i))
                            dim |= 1u << BLACK_K[i];
                    k |= ui.keys;
                }
            }
        }
        if (trk == AUX_WEAVE && !steps_page(ui.page) && ui.page != P_WEAVE)   /* its tracks' keys, the glow; lit weaving */
            for (i = 0; i < NSEQT; i++)
                if ((seq.wv_live | seq.wv_rec) >> i & 1u)
                    k |= 1u << WHITE_K[i];
                else
                    dim |= 1u << WHITE_K[i];
        if (ui.page == P_WEAVE) {                /* ARP's Weave: the tracks and the patterns to weave in, the one woven lit */
            k = mid = 0;
            for (i = 0; i < NSEQT; i++)
                if (wv_from(trk) == (int)i + 1)
                    k |= 1u << BLACK_K[i];
                else
                    dim |= 1u << BLACK_K[i];
            for (i = 0; i < NPATT; i++)
                if (wv_from(trk) && wv_pat(trk) == (int)i)
                    k |= 1u << WHITE_K[i];
                else
                    dim |= 1u << WHITE_K[i];
            k |= ui.keys;
        }
        if (glo_mutes() && plat_ms() - ui.btn_t[B_GLO] >= 250u) {   /* GLO held (not a tap): the mixer's mutes */
            k &= ~BLACK_MASK;
            mid &= ~BLACK_MASK;
            dim &= ~BLACK_MASK;
            mixk = 1;
            if (gkh >= 0) {                      /* a kit's held: its keys heard */
                k = mid = dim = 0;
                k |= kit_held_keys(mix_keys(ui.knote[gkh] & 0x7F));
            }
        }
        if (mixk && mkh < 0) {                   /* Mix's black keys: T1-T8 (and FX 1/2 on Mix) */
            static const uint8_t MT[10] = {0, 1, 2, 3, 4, 5, 6, 7, AUX_FX1, AUX_FX2};
            for (i = 0; i < (ui.page == P_MIX ? 10u : NTRK); i++) {
                const int st = MT[i] >= NTRK ? MIX_ON : eng_amix[MT[i]];   /* (as mix_send gave the engine) */
                if (MT[i] < NTRK && st != MIX_MUTE && part_dark(MT[i], mix_keys(MT[i])))
                    continue;
                if (st == MIX_WET)
                    dim |= 1u << BLACK_K[i];
                else if (st == MIX_ON && MT[i] == trk)
                    k |= 1u << BLACK_K[i];
                else if (st == MIX_ON)
                    mid |= 1u << BLACK_K[i];
            }
        }
        if (!glo_mutes() && (ui.page == P_THROWS || trk == AUX_PUNCH)) {   /* the throws in effect */
            for (i = 0; i < 24; i++) {
                int fx = punch_of_key((int)i);
                if (fx >= 0 && (fx < PX_MEL ? (eng_punch_drum >> fx & 1u) : (eng_punch_mel >> (fx - PX_MEL) & 1u)))
                    k |= 1u << i;
                else if (fx >= 0 && !steps_page(ui.page))   /* (a key that throws: the glow) */
                    dim |= 1u << i;
            }
            if (!steps_page(ui.page)) {          /* (the top key: both groups; lit while held, blinking while tapped on;
                                                  * on Steps it is step 16) */
                if (ui.px_mode & PXB_HELD || (ui.px_mode && (plat_ms() / 250u & 1u)))
                    k |= 1u << PXB_KEY;
                else
                    dim |= 1u << PXB_KEY;
            }
        }
        if (proj.lights == 3 && ui.page != P_ARRANGE && !(steps_page(ui.page) && is_drum(trk))) {
            /* night: the keys that play glow, to find them in the dark (one held that Players had glow: mid) */
            int t, n;
            mid |= dim & ui.keys;
            for (i = 0; i < 27; i++)
                if (key_sounds((int)i, &t, &n) || (ui.page == P_STEPS && ui.chordmode))
                    dim |= 1u << i;
        }
        if (ui.sel_steps) {                      /* the steps SEL works on flash, held or let go */
            uint32_t m = 0;
            for (i = 0; i < 16; i++)
                if (ui.held >> i & 1u)
                    m |= 1u << WHITE_K[i];
            k &= ~m, mid &= ~m, dim &= ~m;
            if (plat_ms() / STEP_FLASH_MS & 1u)
                k |= m;
        }
    }
    plat_dim_ns(proj.lights == 3 ? 1000u : 0u);   /* (night: many keys lit, so a fainter glow, and the notes stand out) */
    loom_lights(b, k, proj.lights & 1, (dim | mid) & ~k, rec);
    plat_lights_mid(0, mid & ~k);
}

/* ------------------------------------------------------ screen reader --- */
#define SP_IN_MS 400u
static struct {
    uint32_t page, trk, kh[4], lh, nh;
    int16_t tempo;
    int8_t playing;
    uint8_t started, step, scene;
} sp PLAT_POOL;
static char sp_buf[ANN_MAX + 1] PLAT_POOL;
static uint32_t sp_n;
static void sp_cat(const char *s)
{
    char t[TXT_MAX];
    s = txt(s, t);
    while (s && *s && sp_n < ANN_MAX)
        sp_buf[sp_n++] = *s++;
    sp_buf[sp_n] = 0;
}
#define sp_cat_b(at) sp_cat(TXT(at))
static __attribute__((noinline)) void sp_cat2(const char *a, const char *b) { sp_cat(a); sp_cat(b); }
static void sp_int(int v)
{
    char b[12];
    if (v < 0) {
        sp_cat_b(S_MINUS);
        v = -v;
    }
    num_s((uint32_t)v, b);
    sp_cat(b);
}
static void sp_clear(void) { sp_n = 0; sp_buf[0] = 0; }
static __attribute__((noinline)) void sp_bi(int16_t off, int v)
{
    sp_cat_b(off);
    sp_int(v);
}
static __attribute__((noinline)) void sp_of(int a, int b)
{
    sp_int(a);
    sp_cat(T(_of_));
    sp_int(b);
}
static __attribute__((noinline)) void sp_item(int *n, const char *s)
{
    if ((*n)++)
        sp_cat(", ");
    sp_cat(s);
}
static __attribute__((noinline)) void sp_item_i(int *n, int v)
{
    if ((*n)++)
        sp_cat(", ");
    sp_int(v);
}
static void sp_end(const char *s)
{
    while (sp_n && sp_buf[sp_n - 1] == ' ')
        sp_n--;
    sp_buf[sp_n] = 0;
    if (sp_n && sp_buf[sp_n - 1] != '.' && sp_buf[sp_n - 1] != '?' && sp_buf[sp_n - 1] != ':' && sp_buf[sp_n - 1] != ',')
        sp_cat(s);   /* (after a comma: a space, no stop: a help card's first line ending mid-sentence) */
    else if (sp_n)
        sp_cat(" ");
}
static void sp_text(const char *s)
{
    char t[TXT_MAX];
    for (s = txt(s, t); s && *s && sp_n < ANN_MAX; s++)
        if (*s == '>' || *s == '|')
            sp_cat(", ");
        else if (*s != ' ' || (sp_n && sp_buf[sp_n - 1] != ' '))
            sp_buf[sp_n++] = *s;
    while (sp_n && sp_buf[sp_n - 1] == ' ')
        sp_n--;
    sp_buf[sp_n] = 0;
}
static __attribute__((noinline)) void sp_row_name(int r)
{
    sp_text(lst.row[r].name);
}
static void sp_note(const char *s)
{
    int k = 1, ok = s[0] >= 'A' && s[0] <= 'G';
    if (ok && (s[1] == '#' || s[1] == 'b'))
        k = 2;
    for (int j = k; ok && s[j]; j++)
        ok = (s[j] >= '0' && s[j] <= '9') || (s[j] == '-' && j == k);
    if (!ok || !s[k]) {
        sp_text(s);
        return;
    }
    sp_buf[sp_n < ANN_MAX ? sp_n++ : sp_n] = s[0];
    sp_buf[sp_n] = 0;
    if (k == 2)
        sp_cat_b(s[1] == '#' ? S_SHARP_2 : S_FLAT);
    sp_cat2(TXT(s[k] == '-' ? S_MINUS_2 : S_EMPTY_8), s + k + (s[k] == '-'));
}
static void sp_msg(const char *a, const char *b, uint32_t flags)
{
    char t[100];
    uint32_t i, k = 0;
    if (!ann_on())
        return;
    for (i = 0; i < 48u && a && a[i]; i++)
        t[k++] = a[i];
    if (b && b[0] && k)
        t[k++] = ' ';
    for (i = 0; i < 48u && b && b[i]; i++)
        t[k++] = b[i];
    while (k && t[k - 1] == '.')
        k--;
    t[k] = 0;
    sp_n = 0;
    sp_text(t);
    ann_say(sp_buf, 0, flags);
    sp_said = 1;
}
static void sp_value(const knob_t *k)
{
    const char *v = k->val;
    if (s_eq(v, "-")) {
        sp_cat(T(none));
        return;
    }
    if (k->name && s_eq(k->name, T(pan))) {
        if (v[0] == 'C' && !v[1])
            sp_cat_b(S_CENTER);
        else if (v[0] == 'L' || v[0] == 'R') {
            sp_cat2(TXT(v[0] == 'L' ? S_LEFT : S_RIGHT), v + 1);
        } else
            sp_text(v);
        return;
    }
    sp_note(v);
}
static void sp_knob(const knob_t *k)
{
    sp_text(k->name);
    sp_cat(" ");
    sp_value(k);
    if (k->name == SL_NAME && k->max) {          /* "slice 5 of 11" */
        sp_cat(T(_of_));
        sp_int((int)k->max + 1);
    }
}
static void sp_parts(const char *s)
{
    while (*s) {
        uint32_t n = 0, c = ctl_len(s), colon = 0;
        while (s[n] && s[n] != '|')
            n++;
        for (uint32_t j = c; j < n; j++)
            colon |= s[j] == ':';
        if (c) {
            for (uint32_t a = 0, j = 0; j <= c; j++)
                if (j == c || (s[j] == '+' && !(j == 3 && s[0] == 'O'))) {
                    char w[12];
                    uint32_t m = j - a < sizeof w - 1u ? j - a : sizeof w - 1u;
                    for (uint32_t q = 0; q < m; q++)
                        w[q] = s[a + q];
                    w[m] = 0;
                    if (a)
                        sp_cat_b(S_AND);
                    sp_cat(s_eq(w, T(KEYS)) ? T(keys) : s_eq(w, T(WHITE)) ? T(white_keys) : s_eq(w, T(BLACK)) ? T(black_keys)
                           : s_eq(w, T(KNOBS)) ? T(knobs) : w);
                    a = j + 1;
                }
            if (!colon)
                sp_cat(":");
        }
        for (uint32_t j = c; j < n && sp_n < ANN_MAX; j++)
            sp_buf[sp_n++] = s[j];
        sp_buf[sp_n] = 0;
        sp_end(". ");
        s += n;
        if (*s == '|')
            s++;
    }
}
static __attribute__((noinline)) void sp_parts_b(int16_t off)
{
    char b[TXT_MAX];
    sp_parts(txt(TXT(off), b));
}
static void sp_page(void)
{
    int g = page_group(ui.page), n = group_n(g), d = grp_index(ui.page), any = 0;
    char t[80];
    knob_t k[4];
    pages_now(&n, &d);
    sp_cat(page_title());
    if (n > 1) {
        sp_cat_b(S_PAGE);
        sp_of(d + 1, n);
    } else
        sp_cat_b(S_PAGE_2);
    for (int i = 0; i < 2; i++) {                /* its tag; a slot's memory taken: who has it */
        if (i == 0)
            page_tag(t);
        else if (slot_pg(ui.page) >= 0)
            slot_memo(t, ui.page);
        else
            break;
        if (*t) {
            sp_cat(". ");
            sp_text(t);
        }
    }
    page_knobs(k);
    for (int i = 0; i < 4; i++)
        if (k[i].name) {
            sp_cat(any++ ? ", " : ": ");
            sp_knob(&k[i]);
        }
    if (sel_trk() == AUX_BRAIN && (ui.page == P_ENGINE || ui.page == P_PLAY || ui.page == P_SUB)) {
                                                     /* (as draw_brain: a named chord, else the key and scale, then the tones) */
        uint8_t nt[SN];
        int n = 0, root = 0, sh, i, key = seq.brain_key % 12, sc = seq.brain_scale % NBS;
        uint32_t chord = seq.brain_chord;
        for (i = 0; i < SN; i++)
            if (chord >> (8 * i) & 0xFFu)
                nt[n++] = (uint8_t)(chord >> (8 * i));
        sh = brain_headline_shape(nt, n, &root);
        sp_cat(". ");
        if (sh) {
            char nm[16];
            s_cat(s_cat(nm, nm_at(NOTE_NAME, root)), nm_at(CH_SUF, sh - 1));
            sp_cat2(nm, T(_in_));
        }
        sp_cat2(nm_at(NOTE_NAME, key), " ");
        sp_cat(nm_at(BS_NAME, sc));
        for (i = 0; i < n; i++)
            sp_cat2(i ? " " : ", ", nm_at(NOTE_NAME, nt[i] % 12));
    }
}
static void sp_state(void)
{
    sp_cat_b(playing() ? S_PLAYING : S_STOPPED);
    if (seq.rec || seq.rec_wait)
        sp_cat_b(S_RECORDING_2);
    if (ui.rec_armed)
        sp_cat_b(S_STEP_RECORD_2);
    sp_bi(S_TEMPO, (int)(proj.tempo_x10 / 10u));
    sp_bi(S_SCENE_3, cur_scene() + 1);
}
static void sp_main(void)
{
    int trk = sel_trk();
    if (ui.page == P_EUC && is_seqt(trk) && !is_aux(trk)) {   /* (as its page shows: how many over how many) */
        const int n = eu_len(trk), k = eu_get(trk, EU_PULSES) < n ? eu_get(trk, EU_PULSES) : n;
        if (is_drum(trk))
            sp_cat2(nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND), ": ");
        if (k) {
            sp_of(k, n);
            sp_cat_b(S_SPREAD_ACROSS_YOUR_PATTERN);
        } else
            sp_cat_b(S_OFF_TURN_PULSES_TO_ADD_HITS);
    } else if (kp_page(trk, ui.page)) {
        kp_t p;
        kp_get(pats.lane, trk, ui.dsound % NDRUM, &p);
        sp_cat2(nm_at(DL_SOUND_NAME, ui.dsound % DL_NSOUND), ": ");
        sp_cat(nm_at(KP_NAME, p.type));
    } else if (steps_page(ui.page) && pat_none(trk)) {  /* (as its page says: "No pattern", why, what to do) */
        sp_cat2(TXT(S_NO_PATTERN_DOT), nm_at(TRACK_NAME, trk));
        sp_cat_b(S_IS_STOPPED_IN_THIS_SCENE);
    } else if (steps_page(ui.page) && is_seqt(trk)) {
        const tpat_t *tp = tpat(trk);
        int n = 0;
        sp_cat_b(S_STEPS_ON);
        for (int s = 0; s < tp_len(tp); s++)
            if (step_on(pst(tp, s), trk) && n < 16)
                sp_item_i(&n, s + 1);
        if (!n)
            sp_cat(T(none));
    } else if (ui.page == P_MOD) {               /* the lane picked: which, glide or step, its values' steps */
        const int l = mod_lane_now();
        char t[24];
        int n = 0;
        if (l < 0) {
            sp_cat_b(mod_none() ? S_NO_MOD_PATTERN_IN_THIS_SCENE_KNOB_1_PICK : S_NO_LANES);
            return;
        }
        mod_tgt_name(lane_mod_tgt(&pats.lane[l]), pats.lane[l].param, t);
        sp_text(t);
        sp_cat2(", ", nm_at(LANE_SHAPE_NAME, lane_shape(&pats.lane[l])));
        sp_cat_b(S_VALUES_ON);
        for (int s = 0; s < md_len(&pats.mod[mod_pat_now()]); s++)
            if (n < 16 && mval(l, s) != LOCK_NONE)
                sp_item_i(&n, s + 1);
        if (!n)
            sp_cat(T(none));
    } else if (ui.page == P_MIX) {               /* the mixer's: muted, wet only, the solo */
        NAMES(MIXM_SAY, 3, "solo: ", "muted at the mixer: ", "wet only: ");
        for (int st = 0; st < 3; st++) {
            int n = 0;
            for (int t = 0; t < NTRK; t++)
                if (st ? proj.mixm[t] == st : ui.solo >> t & 1u)
                    sp_cat2(n++ ? ", " : nm_at(MIXM_SAY, st), nm_at(TRACK_NAME, t));
            if (n)
                sp_cat(". ");
        }
        for (int t = 0; t < NTRK; t++)           /* a kit's keys muted there */
            if (is_drum(t) && mix_keys(t)) {
                sp_cat2(nm_at(TRACK_NAME, t), TXT(S_KEYS_MUTED));
                for (int i = 0, n = 0; i < NDRUM; i++)
                    if (mix_keys(t) >> i & 1)
                        sp_item(&n, nm_at(DL_SOUND_NAME, i));
                sp_cat(". ");
            }
    } else if (ui.page == P_ARRANGE) {
        int n = 0;
        sp_cat_b(S_MUTED_2);
        for (int t = 0; t <= MOD_BIT; t++)
            if (seq.mute >> t & 1u)
                sp_item(&n, t == MOD_BIT ? T(MOD) : nm_at(TRACK_NAME, t));
        if (!n)
            sp_cat(T(none));
    } else if (ui.page >= P_PLAYERS && ui.page <= P_PLAYERS3 && trk < NTRK && !is_drum(trk)) {
        int n = 0;                               /* on request: the pitches held now, not every arp tick */
        if (is_midi(trk))
            sp_cat(T(sent_));
        for (int i = 0; i < 128; i++)
            if (play_m[i >> 5] >> (i & 31) & 1u) {
                char b[8];
                note_name(i, b);
                sp_item(&n, b);
            }
        if (!n)
            sp_cat(T(none));
    } else if (sl_page()) {
        sl_t v;
        if (sl_now(&v)) {
            sp_text(v.s->name);
            sp_cat_b(v.from == CUTS_TRK ? S_EDITED : S_EMPTY_5);
        } else if (!smp_get(smp_index(proj.trk[trk].par)))
            { char mb[TXT_MAX]; sp_text(smp_missing(smp_index(proj.trk[trk].par), mb)); }
    } else if (ui.page == P_ENGINE && !is_aux(trk)) {
        sp_cat2(TXT(S_ENGINE_2), nm_at(EG_NAME, proj.trk[trk].par[TP_ENGINE] % NENGINE));
#if FM1B_SD
    } else if (ui.page == P_VOICES) {           /* (draw_voices: its numbers) */
        static const uint16_t VO_OFF[4] = {S_NOTES_CUT_TRACK_2, S_ALL_2, S_CARD, S_RINGS};
        const int cch = (int)(synth_card_load() + 0.5f);
        sp_cat_b(S_ALL_TRACKS_3);
        sp_of(eng_voices, eng_voices_max);
        sp_bi(S_CARD, cch / 2);
        sp_bi(cch & 1 ? S_AND_A_HALF_OF : S_OF, (int)(synth_card_budget * 0.5f));
        for (int i = 0; i < 4; i++)
            sp_bi(VO_OFF[i], (int)synth_notes_cut[i]);
#endif
    } else if (LOOM_DEBUGPG && ui.page == P_STATUS) {
        sp_bi(S_AUDIO_LOAD_2, (int)plat_cpu_pct());
        sp_bi(S_PERCENT_VOICES, eng_voices);
        if (eng_voices_max < NVOICE) {           /* the rest of the page: the guard's limits, the peak since last said */
            sp_cat(T(_of_));
            sp_int(eng_voices_max);
        }
        sp_bi(S_PEAK_2, (int)status_peak);
        status_peak = 0;
        sp_bi(S_PERCENT_GUARD_TRIPS, (int)eng_guard_count);
        sp_bi(S_DROPOUTS_2, (int)plat_xruns());
    }
}
static int sp_list(void) { return lst.open && lst.n && !ui.card; }
#if LOOM_CARD
static void sp_fb_row(void)                       /* the card's files: the row, a folder said so, N of M */
{
    fb_names();
    sp_text(cfb.sel < cfb.up ? T(up_a_folder) : cfb.full);
    if (cfb.sel >= cfb.up && cfb.sel < cfb.n && cfb.fold[cfb.sel])
        sp_cat_b(S_FOLDER);
    if (fb_in_use(cfb.sel))
        sp_cat_b(S_PLAYING_2);
    sp_cat(", ");
    sp_of(cfb.sel + 1, cfb.n);
}
#endif
static void sp_row(void)
{
#if LOOM_CARD
    if (cfb.on) {
        sp_fb_row();
        return;
    }
#endif
    int i = lst.sel, n = 0, at = 0;
    const char *v = list_value(i), *sec = 0;
    for (int r = 0; r < lst.n; r++)              /* N of M: the rows, not the sections' names */
        if (lst.row[r].kind != LK_HEAD) {
            n++;
            at += r <= i;
        } else if (r < i)
            sec = lst.row[r].name;
    if (sec && sec != list_sec) {                /* a section entered: its name first */
        sp_text(sec);
        sp_end(". ");
    }
    list_sec = sec;
    if (lst.row[i].kind == LK_KNOB) {
        knob_t kb;
        memset(&kb, 0, sizeof kb);
        kb.name = lst.row[i].name;
        s_cat(kb.val, v);
        sp_knob(&kb);
#if LOOM_CARD
        if (row_opens(i))
            sp_cat_b(S_MENU);
#endif
    } else {
        sp_row_name(i);
        if (*v) {
            sp_cat(" ");
            sp_text(v);
        }
        if (lst.row[i].off)
            sp_cat_b(S_NOT_AVAILABLE);
        else if (row_opens(i))
            sp_cat_b(S_MENU);
        else if (lst.row[i].kind == LK_ACTION)
            sp_cat_b(S_ACTION);
    }
    if (lst.row[i].two && !lst.row[i].off)
        sp_cat_b(S_SWITCH);
    sp_cat(", ");
    sp_of(at, n);
}
static void sp_front(int all)
{
    sp_clear();
    if (ui.ask) {
        sp_text(ui.ask_q);
        sp_end(". ");
        sp_parts_b(S_SEL_YES_HOME_NO);
    } else if (ui.card) {
        int c = card_find(ui.card - 1);
        sp_cat2(nm_at(BTN_LABEL, (ui.card - 1) % NB), TXT(S_BUTTON));
        if (c >= 0) {
            char cbuf[CARD_BUF_MAX];
            const char *ct, *cl1, *cl2;
            card_unpack(c, cbuf, &ct, &cl1, &cl2);
            sp_end(". ");
            sp_cat(ct);
            sp_end(". ");
            sp_cat(cl1);
            if (cl2) {
                sp_end(". ");
                sp_cat(cl2);
            }
        }
#if LOOM_CARD
    } else if (cfb.on) {
        sp_cat_b(S_CARD_FILES);
        sp_text(cfb.dir[0] ? fb_dir_name() : T(samples));
        sp_end(". ");
        sp_fb_row();
        return;
#endif
    } else if (sp_list()) {
        sp_text(list_title());
        sp_cat_b(S_LIST_2);
        if (lst.bt && lst.row[0].kind == LK_NOTE) {   /* (what to do first) */
            sp_row_name(0);
            sp_end(". ");
            if (lst.sel == 0)
                return;
        }
        sp_row();
        return;
    } else {
        sp_page();
        if (all) {
            sp_end(". ");
            sp_state();
            sp_end(". ");
            sp_main();
        }
    }
    sp_end(".");
    while (sp_n && sp_buf[sp_n - 1] == ' ')
        sp_n--;
    sp_buf[sp_n] = 0;
}
static void sp_controls(void)
{
    char t[80];
    sp_clear();
    if (ui.ask || ui.card)
        return;
    page_footer(t);
    sp_parts(t);
    if (!sp_list()) {
        enc_line(t);
        sp_parts(t);
    }
    while (sp_n && sp_buf[sp_n - 1] == ' ')
        sp_n--;
    sp_buf[sp_n] = 0;
}
static uint32_t sp_page_sig(void)
{
    uint32_t h = hash_u(2166136261u, ui.page);
    h = hash_u(h, (uint32_t)sp_list() | (uint32_t)ui.card << 3 | (uint32_t)ui.ask << 8 | (uint32_t)ui.lockpg << 12 |
#if LOOM_CARD
                      (uint32_t)cfb.on << 2 |
#endif
                      (uint32_t)(ui.held != 0) << 16 | (uint32_t)(ui.trickpg != 0) << 17 | (uint32_t)lst.bt << 18);
    return ui.ask ? hash_s(h, ui.ask_q) : h;
}
static uint32_t sp_trk_sig(void) { return ui.page >= P_STEPS && ui.page <= P_MIX ? hash_u(2166136261u, (uint32_t)sel_trk()) : 0u; }
static uint32_t sp_hash(uint32_t h, const char *s)   /* by its letters: hash_s takes a packed text's place, and the same
                                                  * word from two tables would be said again */
{
    char t[TXT_MAX];
    return hash_s(h, txt(s, t));
}
static uint32_t sp_knob_sig(const knob_t *k)
{
    return k->name ? sp_hash(sp_hash(hash_u(2166136261u, k->name == SL_NAME ? (uint32_t)k->max : 0u), k->name), k->val) : 0u;
}
static uint32_t sp_row_sig(void)
{
#if LOOM_CARD
    if (cfb.on)
        return hash_s(hash_u(hash_u(2166136261u, 0x46u), (uint32_t)cfb.sel | (uint32_t)cfb.n << 16), cfb.dir);
#endif
    if (!sp_list())
        return 0;
    return sp_hash(sp_hash(hash_u(2166136261u, lst.sel), lst.row[lst.sel].name), list_value(lst.sel));
}
static uint32_t sp_note_sig(void)                /* a Bluetooth list's first line (it changes as the scan goes) */
{
    return lst.open && lst.bt && lst.n && lst.row[0].kind == LK_NOTE ? sp_hash(2166136261u, lst.row[0].name) : 0u;
}
static void sp_snap(void)
{
    knob_t k[4];
    page_knobs(k);
    for (int i = 0; i < 4; i++)
        sp.kh[i] = sp_knob_sig(&k[i]);
    if (lst.open)
        list_build();
    sp.lh = sp_row_sig();
    sp.nh = sp_note_sig();
    sp.page = sp_page_sig();
    sp.trk = sp_trk_sig();
    sp.tempo = (int16_t)(proj.tempo_x10 / 10u);
    sp.scene = (uint8_t)cur_scene();
}
static int sp_knobs_changed(int input)
{
    knob_t k[4];
    uint32_t now = plat_ms();
    const int sl = sl_page();                    /* (Slices: the slice, its start and the count however they change, an
                                                  * undo too, FINE's fraction as it is turned) */
    int any = 0;
    page_knobs(k);
    sp_clear();
    for (int i = 0; i < 4; i++) {
        uint32_t h = sp_knob_sig(&k[i]);
        if (h == sp.kh[i])
            continue;
        sp.kh[i] = h;
        if (!k[i].name || !((sl && i < 3 ? i < 2 : input) || (ui.touched == i && (int32_t)(ui.touch_until - now) > 0)))
            continue;
        if (any++)
            sp_cat(", ");
        sp_knob(&k[i]);
    }
    return any;
}
static __attribute__((noinline)) void speak(void)
{
    uint32_t now = plat_ms(), pg, tr;
    int where = ann_where(), said = sp_said, input = now - sp_in_t < SP_IN_MS;
    sp_said = 0;
    if (!ann_on()) {
        sp.started = 0;
        sp.step = 0;
        return;
    }
    if (!sp.started || where) {
        sp.started = 1;
        sp.playing = (int8_t)playing();
        sp_snap();
        sp_front(1);
        ann_say(sp_buf, 0, ANN_NOW);
        sp.step = 1;
        return;
    }
    if (sp.step) {
        sp_controls();
        sp.step = 0;
        if (sp_n)
            ann_say(sp_buf, 0, 0);
    }
    if (playing() != sp.playing) {
        sp.playing = (int8_t)playing();
        ann_say(playing() ? (seq.count_in ? "Play, count-in" : "Play") : "Stop", 0, said ? 0 : ANN_NOW);
    }
    if (cur_scene() != sp.scene) {
        sp.scene = (uint8_t)cur_scene();
        sp_n = 0;
        sp_bi(S_SCENE_4, sp.scene + 1);
        ann_say(sp_buf, 0, 0);
    }
    pg = sp_page_sig();
    tr = sp_trk_sig();
    if (said) {
        if (pg != sp.page && !ui.ask) {
            sp_front(0);
            ann_later(sp_buf, 0, 200u, now);
        } else if (pg == sp.page && tr == sp.trk && !ui.ask && !ui.card && !sp_list() && input && sp_knobs_changed(0))
            ann_later(sp_buf, 0, 120u, now);
        sp_snap();
        return;
    }
    if (pg != sp.page || tr != sp.trk) {
        int at_once = (ui.ask || ui.card) && pg != sp.page;
        sp_snap();
        sp_front(0);
        if (at_once)
            ann_say(sp_buf, 0, ANN_NOW);
        else
            ann_later(sp_buf, ANN_NOW, 200u, now);
        sp.step = 0;
        return;
    }
    if (ui.ask || ui.card)
        return;
    if (home_held()) {                           /* the tempo, else a knob HOME shifts (Arrange's fine tempo) */
        int tempo = (int)(proj.tempo_x10 / 10u), knobs = sp_knobs_changed(input);
        if (tempo != sp.tempo) {
            sp.tempo = (int16_t)tempo;
            sp_n = 0;
            sp_bi(S_TEMPO_2, tempo);
            ann_later(sp_buf, ANN_NOW, 120u, now);
        } else if (knobs)
            ann_later(sp_buf, ANN_NOW, 120u, now);
        return;
    }
    sp.tempo = (int16_t)(proj.tempo_x10 / 10u);
    if (sp_list()) {
        uint32_t h;
        list_build();
        uint32_t nh = sp_note_sig();
        h = sp_row_sig();
        if (h != sp.lh || nh != sp.nh) {         /* the row picked, and a Bluetooth list's first line as it changes */
            sp_clear();
            if (nh != sp.nh && nh) {
                sp_row_name(0);
                sp_end(". ");
            }
            if (h != sp.lh && lst.row[lst.sel].kind != LK_NOTE)
                sp_row();
            sp.lh = h;
            sp.nh = nh;
            ann_later(sp_buf, ANN_NOW, 120u, now);
        }
        return;
    }
    if (sp_knobs_changed(input))
        ann_later(sp_buf, ANN_NOW, 120u, now);
}

#ifdef PLAT_HOST
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void dump_rows(int sm, int depth)          /* (speak_dump: a list's rows, then its submenus' rows) */
{
    uint8_t sub[12];
    int n = 0;
    lst.sub = (uint8_t)sm;
    list_build();
    list_sec = 0;
    for (int r = 0; r < lst.n; r++) {
        if (lst.row[r].kind == LK_HEAD)
            continue;
        if (lst.row[r].kind == LK_MENU && n < 12)
            sub[n++] = lst.row[r].id;
        lst.sel = (uint8_t)r;
        sp_n = 0;
        sp_row();
        sp_print("ROW", sp_buf);
    }
    for (int i = 0; i < n && depth < 3; i++)
        dump_rows(sub[i], depth + 1);
}
static void speak_dump(void)
{
    static const char *const MSG[][2] = {
        {"SAVED", 0}, {"NOT SAVED", "flash error 7"}, {"UNDO", "T1 P1"}, {"REDO", "T1 P1"}, {"NOTHING TO UNDO", 0},
        {"NOTHING TO REDO", 0}, {"COUNT-IN", "then recording"}, {"RECORDING", "press REC to stop"}, {"RECORDING", "play a note to start"}, {"SOLO", "T1"}, {"PLAY FROM BAR", "2"},
        {"SOLO OFF", 0}, {"RECORDING", "play to start"},
        {"RECORD OFF", 0}, {"STEP RECORD", "play to add notes"},
        {"LENGTH", "to step 4"}, {"MOVED", "step 18"}, {"NOTHING TO MOVE", 0}, {"NOT ON THIS STEP", "snare"}, {"STEP FULL", "some notes left out"},
        {"CAN'T MOVE", "clear locks first"}, {"CAN'T MOVE", "NO ROOM"}, {"LOCKS FULL", "some locks left out"},
        {"NO LANE LEFT", "clear locks first"}, {"LOCKS CLEARED", 0}, {"NEW SCENE", "S3"}, {"MUTED", "T1"}, {"UNMUTED", "T1"},
        {"INSERTED", "S2"}, {"T3", 0}, {"SOUND", "snare"}, {"KEY", "snare"}, {"SCALE", "1/2"}, {"BAR", "2"}, {"CURSOR", "5"},
        {"OCTAVE", "+1"}, {"PRESET", "U3 knit"}, {"EFFECT", "delay"}, {"CLEARED", "notes"}, {"COPIED", "pattern"},
        {"PASTED", "pattern"}, {"WOVEN", "copied rhythm"}, {"ROTATED", "forward"}, {"DUPLICATED", "bar"}, {"NO ROOM", "four bars at most"},
        {"SCRAMBLED", 0}, {"PRESET SAVED", "U2"}, {"RESET", "knit"}, {"SONG FULL", "64 slots at most"}, {"NO SLOT HERE", 0},
        {"NO SONG", "press a white key"}, {"LOADED", "slot 2"}, {"EMPTY SLOT", "defaults loaded"}, {"OLD FORMAT", "defaults loaded"},
        {"NEW PROJECT", "unsaved"}, {"RANDOMIZED", "T2 to T8"}, {"SCENE IN USE", "choose another first"}, {"ALL NOTES OFF", 0},
        {"STOP FIRST", "to switch projects"}, {"THREE PROJECTS", "use keys 1 to 3"}, {"ENGINE", "jacquard"}, {"LIST", "nothing here"},
        {"DELETED", "slot"}, {"REMOVED", 0}, {"NO EFFECT YET", "choose one on EDIT first"}, {"NO SEGMENT YET", "choose one on EDIT first"},
        {"snare", "added to step"}, {"snare", "removed from step"}, {"T2", "follows conductor"}, {"T2", "not following"},
        {"BT AUDIO", "refused"}, {"BT AUDIO", "connection lost"}, {"BT AUDIO", "no answer"}, {"CONNECTING", "Speaker"},
        {"CONNECTED", 0}, {"NO ANSWER", 0}, {"CONNECTION LOST", 0}, {"DISCONNECTED", 0}, {"FORGOTTEN", "Speaker"},
        {"NO DEVICE", "computer connected"}, {"NO DEVICE", "search again"}, {"LOOKING", "for headphones or speakers"},
        {"PIN", "0 4 2 6 1 3"}, {"BT MIDI", "on"}, {"BT MIDI", "off"}, {"BT MIDI OFF", "turn it on first"}, {"looking for devices...", 0}, {"choose one and press SEL", 0},
        {"choose one and press SEL", 0}, {"none found. Turn on pairing", 0}, {"Press SEL to disconnect", 0},
        {"connecting...", 0}, {"looking for MIDI devices...", 0}, {"none found yet. Is it on?", 0}};
    static const char *const ASK[] = {"CLEAR SCENE 3?", "REPLACE USER PRESET 2?", "REPLACE PROJECT 2?", "REPLACE KIT K2?",
                                      "LOSE UNSAVED CHANGES?", "NEW PROJECT?", "CLEAR THE SONG?",
                                      "NEW SOUNDS ON T2 TO T8?", "FORGET Speaker?"};
    uint8_t keep_page = ui.page, keep_trk = proj.trk_sel, keep_lst = lst.open, keep_card = ui.card;
    knob_t k[4];
    char t[64];
    for (int trk = 0; trk < NALLTRK; trk += (trk == 1 ? NTRK - 1 : 1)) {
        proj.trk_sel = (uint8_t)trk;
        for (int p = 0; p < NPAGES; p++) {
            ui.page = (uint8_t)p;
            sp_front(0);
            sp_print("SCREEN", sp_buf);
            page_knobs(k);
            for (int i = 0; i < 4; i++) {
                if (!k[i].name)
                    continue;
                for (int d = -1; d <= 1; d += 2) {
                    accel_off = 1;
                    knob(i, d);
                    page_knobs(k);
                    sp_n = 0;
                    sp_knob(&k[i]);
                    sp_print("KNOB", sp_buf);
                    knob(i, -d);
                    accel_off = 0;
                }
            }
            lst.open = 1;
            dump_rows(SM_TOP, 0);
            lst.sub = SM_TOP;
            lst.open = 0;
            for (int b = 0; b < NB; b++)
                if (card_find(b) >= 0) {
                    ui.card = (uint8_t)(b + 1);
                    sp_front(0);
                    sp_print("CARD", sp_buf);
                }
            ui.card = 0;
        }
    }
    proj.trk_sel = keep_trk;
    ui.page = keep_page;
    for (uint32_t i = 0; i < sizeof MSG / sizeof MSG[0]; i++) {
        char *e = s_cat(t, MSG[i][0]);
        if (MSG[i][1])
            s_cat2(e, " ", MSG[i][1]);
        sp_n = 0;
        sp_text(t);
        sp_print("MSG", sp_buf);
    }
    for (uint32_t i = 0; i < sizeof ASK / sizeof ASK[0]; i++) {
        sp_n = 0;
        sp_text(ASK[i]);
        sp_end(". ");
        sp_parts_b(S_SEL_YES_HOME_NO);
        sp_print("ASK", sp_buf);
    }
    for (int c = 1; c < NSC; c++) {                  /* the components and every value */
        sp_n = 0;
        sp_text(TXT(COMP_NAME_OFF[c]));
        sp_cat_b(S_ON_THE_STEP);
        sp_print("MSG", sp_buf);
        for (int v = 0; v < 10; v++) {
            char vt[16];
            sp_n = 0;
            const char *val = comp_val_text(c, sc_is_skip(c) ? (int)SK_VAL((uint32_t)v, 0) : v, vt);
            const char *cn = TXT(COMP_NAME_OFF[c]);
            sp_text(cn);
            sp_cat(" ");
            sp_text(s_eq(val, cn) ? "any" : val);
            sp_print("MSG", sp_buf);
        }
    }
    for (int c = SC_SKIP_LOCK; c <= SC_SKIP; c++)
        for (int m = 1; m < 3; m++) {
            char vt[16];
            sp_n = 0;
            sp_text(TXT(COMP_NAME_OFF[c]));
            sp_cat(" ");
            sp_text(comp_val_text(c, (int)SK_VAL(3u, (uint32_t)m), vt));
            sp_print("MSG", sp_buf);
        }
    for (int i = 0; i < NPUNCH; i++) {
        sp_n = 0;
        sp_text(nm_at(PUNCH_NAME, i));
        sp_print("MSG", sp_buf);
    }
    sp_front(1);
    sp_print("WHERE", sp_buf);
    lst.open = keep_lst;
    ui.card = keep_card;
    ui.dirty = 0;
}
#endif

void ui_init(void)
{
    const bands_t *bd = ui.bd ? ui.bd : &BANDS[0];
    const uint8_t lg = ui.lg;
    memset(&ui, 0, sizeof ui);
    ui.th = &THEMES[THEME_BW];
    ui.bd = bd;
    ui.lg = lg;
    ui.bar_cut = 0xFF;
    memset(&lst, 0, sizeof lst);
    ui.touched = -1;
    ui.solo_tap_trk = 0xFF;
    bt.want = (uint8_t)((proj.rsv[2] & BT_AUDIO_ON) != 0);   /* (Bluetooth audio as it was: on, the last device) */
    bt.midi = (uint8_t)((proj.rsv[2] & BT_MIDI_OFF) == 0);   /* (Bluetooth MIDI as it was: on unless switched off) */
    bt.boot = 1;
    bt.pin = -1;
#if !FM1B_BT_AUDIO
    sb.on = 0;                                   /* (the stand-in's radio starts off, as the FM-1's at power-on) */
    sb.st = PLAT_BTA_OFF;
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    cards_audit();
#endif
    ui.page = P_STEPS;
    ui.rem[0] = 60;
    ui.nrem = 1;
    ui.wv_step = 0xFF;
    ui.act_t = plat_ms();
    for (int t = 0; t < NSEQT; t++)
        weave_apply(t);
    ui.scene_seen = 0xFF;
    ui.scene_from = 0xFF;
    ui.last_inst = (uint8_t)(is_aux(sel_trk()) ? 0 : sel_trk());
    apply_brain();
    engine_tempo(proj.tempo_x10);
    engine_groove(proj.groove);
#if FM1B_MAPPS
    sampler_back();
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (getenv("LOOM_THEME"))                        /* the host's screenshots in another theme */
        proj.rsv[1] = (uint8_t)(THEME_SET | (uint32_t)atoi(getenv("LOOM_THEME")) % NTHEMES);
    theme = THEME_OF_PROJ();
#endif
    lcd_fill(0, 0, 240, 240, K_BG);
}

/* autosave: a change is saved AUTOSAVE_MS after the last touch, when stopped and silent (a flash write cuts the
 * audio: no voice sounding, the output under -60 dB for about half a second, tails and echoes gone), not recording,
 * nothing asked or typed, and the project has a slot; quietly ("unsaved" goes) */
#define AUTOSAVE_MS 3000u
#define AUTOSAVE_QUIET 90u                       /* blocks of quiet (256 samples: about 0.5 s) */
static void autosave(void)
{
    if (!ui.dirty || (proj.rsv[2] & AUTOSAVE_OFF) || proj_slot >= NPROJ || playing() || seq.rec || seq.rec_wait || ui.ask || lst.open ||
        ui.btn || ui.keys || plat_ms() - ui.act_t < AUTOSAVE_MS || eng_voices || eng_quiet < AUTOSAVE_QUIET)
        return;
#if LOOM_CARD
    if (card_streaming())                        /* (the card build: not while a card sample sounds) */
        return;
#endif
    if (project_save(proj_slot) == 0)
        ui.dirty = 0;
    else
        ui.act_t = plat_ms();                    /* (a failed or held write: try again later) */
}
void ui_frame(void)
{
#if LOOM_CARD
    card_pick_tick();
#if LOOM_CARD
    if (cfb.on && (!lst.open || ui.page != cfb_page || plat_sd_state() != 1))
        fb_done();                                 /* (another page, the list closed, the card out) */
#endif
#endif
    input();
#if FM1B_MAPPS
    sampler_take();
#endif
#if LOOM_CARD
    prep_tick();
#endif
    hear_tick();
    scale_tick();
    kit_tick();
    sl_tick();
    tk_predict();
    bt_poll();
    if (ui.freeplay && (ui.page != P_STEPS || !is_seqt(sel_trk()) || is_aux(sel_trk())))
        ui.freeplay = 0;                         /* (free play lives on Steps: any way off it ends it) */
    if (ui.chordmode && (ui.page != P_STEPS || !is_seqt(sel_trk()) || is_drum(sel_trk()) ||
                         chord_uses_pool(sel_trk()) != ui.chord_pool)) {
        ui.chordmode = 0;                        /* (chord mode lives on a melodic track's Steps page only: any way off
                                                  * it, SELECT to Bar, an engine turned kit, ends it) */
        ui.chord_pool = 0;
    }
    if (playing() != ui.playing) {
        ui.playing = (uint8_t)playing();
        if (!ui.playing)
            rec_off();
    }
    cc_out_mutes();
    mix_send();
    kits_check();
    if (cur_scene() != ui.scene_seen) {
        if (ui.scene_seen != 0xFF)               /* not boot's first catch-up: no Program Change for that */
            cc_out_scene(cur_scene());            /* (MIDI: its Program Change, midicc.c) */
        ui.scene_seen = (uint8_t)cur_scene();
        ui.scene_pg = (uint8_t)(cur_scene() / 16);   /* (the keys follow the scene playing to its page) */
        proj.trk[AUX_BRAIN].par[TP_E2] = pats.scene[cur_scene()].brain_key % 12u;
        proj.trk[AUX_BRAIN].par[TP_E3] = pats.scene[cur_scene()].brain_scale % NBS;
        if (ui.bar * 16 >= tp_len(tpat(sel_trk())))
            ui.bar = 0;
    }
    eng_midi_trk = proj.rsv[3] & OTHER_CH_OFF ? 0xFFu : (uint8_t)inst_trk();   /* channels 12-16's track (none: OTHER
                                                 * CHANNELS ignore), for the interrupt's midi_in */
    cc_in_drain();                               /* MIDI in: the CC map, the scenes (midicc.c) */
    sl_tick();                                   /* (a Program Change may have taken the Slices page away) */
    if (seq.rec && playing() && steps_page(ui.page) && is_seqt(sel_trk()) && !ui.held &&
        eng_step[sel_trk()] / 16 != ui.bar) {    /* live recording: the bar shown follows the playhead (the user,
                                                  * 2026-12-04: a take that grows the pattern shows its new bars) */
        ui.bar = ui.bar_want = (uint8_t)(eng_step[sel_trk()] / 16);
        ui.bar_cut = 0xFF;
    }
    for (int t = 0; t < NTRK; t++) {             /* each synth track's group and its arp's KEYS and STEPS */
        seq.t[t].perc = (uint8_t)(proj.trk[t].rsv[3] >> GRP_SHIFT & 3u);
        seq.player[t].arp_chords = (uint8_t)arp_chords(t);
        seq.player[t].arp_steps = (uint8_t)arp_steps(t);
    }
    if (pat_no_room) {                           /* a step written with no page free (pattern.c pat_stw): it went nowhere */
        pat_no_room = 0;
        say_no_bb(S_NO_ROOM, S_THE_PATTERNS_ARE_FULL);
    }
    if (seq.crop_dirty) {                        /* a queued loop reached its bar line */
        seq.crop_dirty = 0;
        mark_dirty();
    }
    {
        const int rm = rec_mode();
        seq.rec_target = (uint8_t)(sel_trk() == AUX_BRAIN ? AUX_BRAIN : inst_trk());   /* where live recording writes */
        seq.rec_auto = (uint8_t)(rm == 0);
        seq.rec_replace = (uint8_t)(rm == 2);
        seq.rec_extend = (uint8_t)(rm == 3);
    }
    ink_follow();
    if (ui.wv_latched && !proj.trk[AUX_WEAVE].par[TP_E1]) {   /* latch off: the latched weaves end */
        ui.wv_latched = 0;
        seq.wv_live = ui.wv_held;
    }
    autosave();
    mod_take();                                  /* (MOD VIEW: the engine's values for this frame's pictures) */
    play_notes_take();                           /* selected track's held pitches, once a frame, for the screen */
    draw_header();
    draw_page();
    if (!(lst.open && !ui.card) && !(ui.card && LARGE)) {   /* (large type: a card over them too) */
        draw_tag();
        draw_knobs();
    }
    draw_footer();
    leds();
    speak();
    ann_tick(plat_ms());
    ui.frame++;
}

uint32_t ui_input_ms(void) { return sp_in_t; }
void ui_input_only(void)
{
    input();
    sl_tick();
    tk_predict();                                /* (what each key plays next: the tick's) */
}
void ui_redraw(void)                             /* every band drawn again at the next frame (their signatures forgotten) */
{
    for (uint32_t i = 0; i < sizeof ui.sig / sizeof ui.sig[0]; i++)
        ui.sig[i] = 0;
}

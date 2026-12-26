/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8's own exports for the browser build (app.h APP_WEB; base/web/emu/emu_web.c includes this at its end): the
 * WAV export page's worker (app/web/export) restores a backup, sends the sample bank as the backup page does (LOOM-8's
 * SysEx, F0 7D 46 4C: samples.c), opens a slot and plays its song or a scene to the end (render.c). */
#define WEB_EXPORT __attribute__((used, visibility("default")))

static uint8_t x_sx[1024];                       /* a SysEx frame from the page (F0 .. F7) */
WEB_EXPORT uint8_t *loom_x_buf(void) { return sim_img; }          /* a backup image goes straight where restore reads it */
WEB_EXPORT uint32_t loom_x_buf_max(void) { return sizeof sim_img; }
WEB_EXPORT int loom_x_restore(uint32_t n) { return n > sizeof sim_img ? 3 : sim_restore_image(n); }
WEB_EXPORT uint8_t *loom_x_sx_buf(void) { return x_sx; }
WEB_EXPORT int loom_x_sx(uint32_t n)             /* the frame in loom_x_sx_buf to the app, as USB hands it on */
{
    if (n < 2u || n > sizeof x_sx || x_sx[0] != 0xF0u || x_sx[n - 1u] != 0xF7u)
        return -1;
    return app_sysex(x_sx + 1, n - 2u);
}
WEB_EXPORT uint8_t *loom_x_out(void) { return hsx_out; }          /* the app's answers, F0 .. F7 frames */
WEB_EXPORT uint32_t loom_x_out_len(void) { return hsx_n; }
WEB_EXPORT void loom_x_out_clear(void) { hsx_n = hsx_lost = 0; }
WEB_EXPORT uint32_t loom_x_slot(int slot)        /* a slot's tempo_x10 | scenes << 16, 0 for an empty one */
{
    uint16_t tx;
    uint8_t ns;
    return project_slot_info(slot, &tx, &ns) ? (uint32_t)tx | (uint32_t)ns << 16 : 0u;
}
static void x_settle(void)                       /* a transport stopping or starting: let it land, then drop the
                                                  * audio made meanwhile (a render starts from its own first frame) */
{
    for (int k = 0; k < 1000 && (seq.playing || seq.req_stop || seq.req_start); k++)
        run_ms(1);
    ring_r = ring_w;
}
WEB_EXPORT int loom_x_open(int slot)             /* slot's song slots, -1 empty */
{
    int r = loom_render_open(slot);
    x_settle();
    return r;
}
WEB_EXPORT uint32_t loom_x_scenes(void) { return loom_render_scenes(); }
WEB_EXPORT int loom_x_start(int scene, int loops)   /* scene < 0: the song; its bars */
{
    x_settle();
    return loom_render_start(scene, loops);
}
/* the MIDI file's notes (render.c render_midi): loom_x_midi_song sets what to write and gives its bars; then for each
 * of its slots a track's notes, 12 bytes each at loom_x_midi_ev (at, len: u32, 384 a quarter; note, velocity) */
WEB_EXPORT int loom_x_midi_song(int scene, int loops) { return render_song(scene, loops); }
WEB_EXPORT int loom_x_midi_slots(void) { return pats.song.len; }
WEB_EXPORT uint32_t loom_x_midi_slot(int k)      /* slot k: its bars << 16, a bar's sixteenths << 8, a beat's (4: x/4, 2: x/8) */
{
    const song_slot_t *sl = &pats.song.slot[k % NSONG];
    return (uint32_t)(sl->rep ? sl->rep : 1) << 16 | seq_bar_six(&pats) << 8 |
           (uint32_t)meter_beat(meter_of(pats.song.meter));
}
WEB_EXPORT int loom_x_midi(int trk, int slot) { return render_midi(trk, slot); }
WEB_EXPORT const void *loom_x_midi_ev(void) { return rm_ev; }
WEB_EXPORT int loom_x_playing(void) { return loom_render_playing(); }

/* stems: the track taps (engine.c TRK_TAP, a pair a track here: tracks 1..8, each at its level, with its pan and
 * width, without the sends' effects and the master), read a render block at a time beside the master. loom_x_taps(1) before
 * loom_x_start: a project set to USB AUDIO stereo (no taps) goes to full, the same master level. loom_x_tap_block:
 * the block web_render just handed out (its APP_BLOCK frames, 2 * NTRK 16-bit channels each: track t's left and right,
 * as they went to the master, on 2t and 2t + 1),
 * or 0 when the page's reads are out of step with the blocks (read APP_BLOCK frames at a time, from x_settle on) */
WEB_EXPORT void loom_x_taps(int on)
{
    if (on && proj.usb_full == 2)
        proj.usb_full = 1;
}
WEB_EXPORT int16_t *loom_x_tap_block(void) { return ring_w == ring_r ? engine_tap_block() : 0; }
WEB_EXPORT uint32_t loom_x_tap_shape(void) { return APP_BLOCK | (uint32_t)(NTRK * TAP_W) << 16; }
static char x_nm[2 * NAME_LEN + 8];
WEB_EXPORT const char *loom_x_trk_name(int t)    /* track t's engine and sound, "knit round sub" ("" past the tracks) */
{
    int e, n = 0;
    x_nm[0] = 0;
    if (t < 0 || t >= NTRK)
        return x_nm;
    e = proj.trk[t].par[TP_ENGINE];
    for (const char *q = e < NENGINE ? EG_NAME[e] : ""; *q && n < NAME_LEN; q++)
        x_nm[n++] = *q;
    x_nm[n] = 0;
    if (strncmp(proj.trk[t].name, x_nm, NAME_LEN) == 0)   /* (a sound named for its engine: once) */
        return x_nm;
    if (proj.trk[t].name[0] && n)
        x_nm[n++] = ' ';
    for (int i = 0; i < NAME_LEN && proj.trk[t].name[i]; i++)
        x_nm[n++] = proj.trk[t].name[i];
    x_nm[n] = 0;
    return x_nm;
}

/* the presets page's level fit (app/web/presets/convert.js fitVolume, as tools/loom_presets.py level_fit): a preset as
 * saved (presets format fmt) in loom_x_pbuf, on track 2 (ui.c preset_apply_u), a two-octave chord at full velocity
 * (C3 E3 G3 C4 E4 G4, 1.2 s, then 0.5 s let go): the output's peak, a millionth of full scale; -1 not a preset */
static uint8_t x_pb[192];
WEB_EXPORT uint8_t *loom_x_pbuf(void) { return x_pb; }
static float x_drain(float pk)                   /* the ring's frames since the last look: their peak with pk */
{
    while (ring_r != ring_w) {
        const uint32_t i = (ring_r++ % RING) * 2u;
        const float l = ring[i] < 0.0f ? -ring[i] : ring[i], r = ring[i + 1] < 0.0f ? -ring[i + 1] : ring[i + 1];
        pk = l > pk ? l : pk;
        pk = r > pk ? r : pk;
    }
    return pk;
}
WEB_EXPORT int32_t loom_x_chord_peak(uint32_t fmt)
{
    static const uint8_t CH[6] = {48, 52, 55, 60, 64, 67};
    user_preset_t u;
    float pk = 0.0f;
    int k;
    if (user_preset_from(&u, x_pb, fmt))
        return -1;
    preset_apply_u(1, &u);
    for (k = 0; k < 300; k++) {
        run_ms(1);
        ring_r = ring_w;
    }
    for (k = 0; k < 6; k++)
        engine_key(1, CH[k], 1, 127);
    for (k = 0; k < 1200; k++) {
        run_ms(1);
        pk = x_drain(pk);
    }
    for (k = 0; k < 6; k++)
        engine_key(1, CH[k], 0, 0);
    for (k = 0; k < 500; k++) {
        run_ms(1);
        pk = x_drain(pk);
    }
    return (int32_t)(pk * 1000000.0f);
}

WEB_EXPORT int loom_x_nslot(void) { return NPROJ; }      /* project slots: 3, or the card build's 16 */
#if LOOM_CARD
/* the card's samples the project uses still loading (the export waits for them before it plays): a load under way, a
 * region of an instrument the project plays still to come (as ms_tick goes on to it), or a number the project uses
 * whose file is on the card with no start in flash yet (its table's sample, a factory row, the 909 cymbals) */
WEB_EXPORT int loom_x_card_busy(void)
{
    uint32_t used[(CS_NSLOT + 31) / 32];
    clib_rec_t r;
    FILINFO fi;
    if (plat_sd_state() != 1)
        return 0;
    if (cse_loading(-1) || ms_pend >= 0)
        return 1;
    for (int k = 0; k < MS_NREG; k++)
        if (synth_ms[k].inst && (ms_used_insts() >> synth_ms[k].inst & 1u) && !(ms_ok >> k & 1u) && ms_fail[k] < 3u)
            return 1;
    memset(used, 0, sizeof used);
    app_card_used(used);
    for (int j = 0; j < MS_J0; j++)
        if ((used[j >> 5] >> (j & 31) & 1u) && !cse_ent(j) &&
            (j < CS_NTAB ? !clib_tab_get(j, &r) && f_stat(r.path, &fi) == FR_OK : lcard_fact_have(j - CS_NTAB)))
            return 1;
    return 0;
}
#endif

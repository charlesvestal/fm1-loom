/* SPDX-License-Identifier: MPL-2.0 */
/* The tracks' own slice points (engine.h engine_cuts_*, pattern.h LANE_CUTS), after engine.c in the unity build; a file
 * of its own so that tests/host/cuts_stress.c runs it with a lock and threads of its own.
 *
 * Both cores' voices read a lane's values through synth_cuts as they start a slice (synth.c slc_find), so they change
 * only under plat_lock, while neither core renders:
 *   The first core's render is the audio interrupt. plat_lock keeps it out, and the main loop never runs inside one.
 *   The second core runs only the jobs engine_render hands it (c2_run), and engine_render waits for each before it
 *   returns: the effects' (and the voices' chained to it) and the voices' in render_sub (fx_done, c2_wait), the
 *   master's before the next stretch (mst_finish), the block's last master on the first core. So while the main loop
 *   runs, the second core has no job, and it gets none until the next interrupt.
 *   What was written here reaches it: plat_lock and plat_unlock are barriers to the compiler, and fm1_cpu1_run has a
 *   csync before the job's number, which the second core reads (and a csync after it) before it starts the job.
 * A render thus has one set of points from its start to its end. What sounds reads none: a voice keeps its slice's ends
 * till it starts another (synth.c slc_rest). */
static int cuts_lane(int trk) { return trk >= 0 && trk < NTRK ? lane_find(pats.lane, (int)LANE_CUTS + trk, 0, LANE_CUT, 0) : -1; }
smp_pts_t engine_cuts_pts(int trk, const smp_t *s, int *from)
{
    const uint8_t *v = trk >= 0 && trk < NTRK ? synth_cuts[trk] : 0;
    const int f = smp_from(s, v);
    if (from)
        *from = f;
    return smp_pts(s, v, f);
}
void engine_cuts_get(int trk, cuts_t *c)
{
    const int k = cuts_lane(trk);
    c->v[0] = 0;
    if (k >= 0)
        memcpy(c->v, pats.lane[k].val, sizeof c->v);
}
int engine_cuts_room(int trk)
{
    return cuts_lane(trk) >= 0 || (trk >= 0 && trk < NTRK && lane_count(pats.lane) < NLANE);
}
int engine_cuts_set(int trk, const cuts_t *c)
{
    const int on = c->v[0] != 0;
    int k = cuts_lane(trk);
    uint32_t f;
    _Static_assert(sizeof c->v == PAGE_STEPS, "a track's points fill a lane");
    if (k < 0) {
        if (!on)
            return 0;
        if (trk < 0 || trk >= NTRK || (k = lane_alloc(pats.lane, (int)LANE_CUTS + trk, 0, LANE_CUT, 0)) < 0)
            return -1;                                     /* (a new lane: nothing reads it till synth_cuts has it) */
    }
    f = plat_lock();
    if (on)
        memcpy(pats.lane[k].val, c->v, PAGE_STEPS);
    synth_cuts[trk] = on ? pats.lane[k].val : 0;
    plat_unlock(f);
    if (!on)
        lane_clear(pats.lane, k);                          /* (nothing reads it any more) */
    return 0;
}
void engine_cuts_refs(int on)
{
    const uint32_t f = plat_lock();                        /* (eight looks through the lanes: some 30 us, at a load) */
    for (int t = 0; t < NTRK; t++) {
        const int k = on ? cuts_lane(t) : -1;
        synth_cuts[t] = k >= 0 ? pats.lane[k].val : 0;
    }
    plat_unlock(f);
}

/* SPDX-License-Identifier: MPL-2.0 */
/* Host only. Drive the real FX/voice handoff at deterministic points instead
 * of sleeping or relying on thread timing. One master job follows each stretch. */
enum { HC_OFF, HC_MISSED, HC_EMPTY, HC_EARLY, HC_LATE, HC_FAILED };
static int hc_mode, hc_pending, hc_claimed, hc_waited, hc_seen;

static void hc_check(int ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "FAIL c2probe %d: %s\n", hc_mode, what);
        exit(2);
    }
}

static void hc_set(int mode)
{
    if (hc_mode) {
        hc_check(hc_seen > 0, "schedule was never reached");
        printf("c2probe %d: %d handoffs\n", hc_mode, hc_seen);
    }
    hc_check(mode >= HC_OFF && mode <= HC_FAILED, "unknown schedule");
    hc_mode = mode;
    hc_seen = 0;
}

/* Return true to defer the simulated FX job until the chosen point. */
static int hc_run(void (*fn)(uint32_t))
{
    if (fn == mst_job) {
        hc_check(!c2_chain && !fx_c2 && !hc_pending, "stale job after render_sub");
        if (hc_claimed) {
            hc_check(hc_waited == 1, "wrong wait count");
            if (hc_mode == HC_EMPTY)
                hc_check(ws_n == 0, "expected an empty queue");
            hc_seen++;
            hc_claimed = 0;
        }
    }
    if (fn != fx_job_timed)
        return 0;
    hc_waited = 0;
    hc_pending = 1;
    if (hc_mode <= HC_EMPTY)
        fx_job_timed(0x100u);                   /* read the slot before it was posted, busy still set */
    return 1;
}

static void hc_pickup(void)
{
    hc_pending = 0;
    hc_claimed = 1;
    if (hc_mode == HC_FAILED) {                 /* took the work but never rendered a sample */
        c2_chain = 0;
        c2_chained = 1;
        ws_a = ws_n;
    } else
        fx_job_timed(0x100u);
}

static int hc_busy(void)
{
    if (!hc_pending)
        return 0;
    if (hc_mode == HC_EMPTY)
        ws_n = 0;                              /* the host normally queues even idle voices */
    if (c2_chain && hc_mode >= HC_LATE)
        hc_pickup();                           /* after c2_late checked c2_chained, before ws_take0 */
    return 1;
}

static int hc_wait(void)
{
    if (hc_pending) {
        hc_check(hc_mode <= HC_EMPTY && c2_chain, "job missed its handoff");
        hc_pending = 0;
        hc_claimed = 1;
    }
    if (!hc_claimed)
        return 0;
    hc_check(++hc_waited == 1, "second wait on the same job");
    return hc_mode == HC_FAILED;
}

/* SPDX-License-Identifier: MPL-2.0 */
/* app/miditime.h: a steady stream of messages, the render reached late by a random time each block; how late each
 * message plays (its frame less when it came in) must be a block, within the grid. Prints "ok"; exits 1 on a failure */
#include <stdio.h>
#include <stdlib.h>
#include "miditime.h"
#define N 256u
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
static uint32_t rng = 1;
static uint32_t rnd(uint32_t n) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) % n; }
static void stream(uint32_t base, double every_ms, uint32_t late_us)
{
    static miditime_t m;
    const double per = 256.0 * 24e6 / 44100.0, ev = every_ms * 24000.0;
    double lo = 1e9, hi = -1e9, at = 1000.0;
    uint32_t sent = 0, got = 0;
    m = (miditime_t){0};
    for (uint32_t b = 0; b < 20000u; b++) {
        const double due = per * b, now = due + rnd(late_us + 1u) * 24.0;
        uint32_t e;
        mt_block(&m, base + (uint32_t)(uint64_t)now, N);
        while (at <= now && mt_room(&m)) {                 /* (what came in while the render was late too) */
            mt_put(&m, sent++ << 8 | 0x19u, 1, base + (uint32_t)(uint64_t)at, N);
            at += ev;
        }
        for (uint32_t done = 0; done < N; done++)
            while ((e = mt_take(&m, done)) != 0) {
                const double came = 1000.0 + ev * (e >> 8), ms = (due - came) / 24000.0 + done / 44.1;
                CHECK(e >> 8 == got && MT_SRC(e) == 1);         /* in order, none lost */
                got++;
                if (b > 2000u) {
                    lo = ms < lo ? ms : lo;
                    hi = ms > hi ? ms : hi;
                }
            }
    }
    printf("  every %.2f ms, the render up to %u us late: %.2f .. %.2f ms after it came in\n", every_ms, late_us, lo, hi);
    CHECK(sent - got <= MT_N && got > 1000u);
    CHECK(lo > 4.8 && hi < 5.95);        /* a block (5.8 ms), less the grid (0.73) and a late render's share of t0 */
}
int main(void)
{
    stream(0, 20.8333, 0);             /* a clock at 120 */
    stream(0xFFFF0000u, 20.8333, 400); /* the ticks' counter going round */
    stream(0, 7.3, 1500);
    stream(0, 0.96, 300);              /* the TRS jack's fastest notes */
    printf("ok miditime\n");
    return 0;
}

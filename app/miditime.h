/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* MIDI in, on time: a message from USB or the TRS jack plays a block after it came in, at the same place in the block,
 * so every one is as late as the next (5.8 ms). Played at the start of the block after it, each was 0 to 5.8 ms late:
 * a steady clock or a DAW's even notes came out uneven. engine.c's, in the render; the times are plat_ticks24's (24 MHz:
 * fm1.toml midi_stamp has the platform note when each came in). Tested by tests/host/miditime_test.c */
#pragma once
#include <stdint.h>

#define MT_N 24u                      /* messages waiting (the rest wait in the platform's queue, a block later) */
#define MT_GRID 32u                   /* places in the block, frames (0.7 ms): a chord's notes cut the block once */
typedef struct {
    uint32_t q[MT_N];                 /* the USB-MIDI packet, its first byte (the cable, the message's kind again) in its
                                       * place the frame it plays at, in MT_GRIDs (bits 0..4), and its port (5..7) */
    uint32_t n, t0;                   /* how many wait; when this block was due */
} miditime_t;

/* a block of n frames starts, now: t0 follows the blocks' own time, not how late the render got to this one. What
 * waited past the last block's end moves on into this one */
#define MT_AT(e) (((e) & 31u) * MT_GRID)
#define MT_SRC(e) ((e) >> 5 & 7u)
static inline void mt_block(miditime_t *m, uint32_t now, uint32_t n)
{
    const uint32_t per = n * 80000u / 147u, due = m->t0 + per;   /* (24 MHz / 44.1 kHz) */
    const int32_t late = (int32_t)(now - due);
    m->t0 = late < 0 || late > (int32_t)per ? now : due + (uint32_t)late / 256u;
    for (uint32_t i = 0; i < m->n; i++)
        m->q[i] -= MT_AT(m->q[i]) > n ? n / MT_GRID : m->q[i] & 31u;
}
static inline int mt_room(const miditime_t *m) { return m->n < MT_N; }
/* a message that came in at t, from src: its frame in this block (or past its end: the next one's), never before one
 * that came in earlier */
static inline void mt_put(miditime_t *m, uint32_t pkt, uint32_t src, uint32_t t, uint32_t n)
{
    const int32_t per = (int32_t)(n * 80000u / 147u);
    int32_t age = (int32_t)(m->t0 - t), at;
    age = age > per ? per : age < -per ? -per : age;
    at = ((int32_t)n - age * 147 / 80000) & ~(int32_t)(MT_GRID - 1u);
    if (m->n && at < (int32_t)MT_AT(m->q[m->n - 1u]))
        at = (int32_t)MT_AT(m->q[m->n - 1u]);
    m->q[m->n++] = (pkt & ~255u) | (src & 7u) << 5 | (uint32_t)at / MT_GRID;
}
/* the next message due at frame done or before (its first byte: MT_SRC), 0 none */
static inline uint32_t mt_take(miditime_t *m, uint32_t done)
{
    const uint32_t e = m->q[0];
    if (!m->n || MT_AT(e) > done)
        return 0;
    m->n--;
    for (uint32_t i = 0; i < m->n; i++)
        m->q[i] = m->q[i + 1u];
    return e;
}

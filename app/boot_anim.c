/* SPDX-License-Identifier: MPL-2.0 */
/* Drift's start animation: eight strings at rest, one in each track's ink, are plucked from left to right, drift, and
 * settle as the eight rows of DRIFT: what lies between the letters fades, what lies in them grows thick. A glint, and
 * "by mace" comes up under it. Included by app.c.
 * It runs over the screen's first frames (app_frame), the app already up: the start is not held up, the keys play, and
 * anything touched ends it at once (and does what it does). app_splash draws its first moment, the strings at rest,
 * which stand while the app starts. */
#define STING_Y 48                                      /* its band on the screen, drawn in strips */
#define STING_H 144
#define STING_TOP 40                                    /* the letters' first row's middle, in the band, and the rows' pitch */
#define STING_PITCH 8
#define STING_X 11                                      /* the letters' left edge: 218 px wide */
#define STING_BY 114                                    /* the maker's line */
#define STING_END 3000u                                 /* ms, the whole of it */
static uint8_t sting_on;                                /* 1 from the splash, 2 running */
static uint32_t sting_t0, sting_act;                       /* its start; ui_input_ms then (changed: something was touched) */

/* the letters' rows: the letters' left edges, then a row's pieces in each (from, to; 0, 0 none) */
static const uint8_t STING_LX[6] = {0, 51, 102, 123, 174, 225};
static const uint8_t STING_ROW[5][8][4] = {
    {{0, 34}, {0, 41}, {0, 14, 27, 44}, {0, 14, 30, 44}, {0, 14, 30, 44}, {0, 14, 27, 44}, {0, 41}, {0, 34}},
    {{0, 36}, {0, 42}, {0, 14, 29, 44}, {0, 42}, {0, 37}, {0, 14, 20, 36}, {0, 14, 25, 41}, {0, 14, 30, 46}},
    {{0, 14}, {0, 14}, {0, 14}, {0, 14}, {0, 14}, {0, 14}, {0, 14}, {0, 14}},
    {{0, 44}, {0, 44}, {0, 14}, {0, 37}, {0, 37}, {0, 14}, {0, 14}, {0, 14}},
    {{0, 44}, {0, 44}, {15, 29}, {15, 29}, {15, 29}, {15, 29}, {15, 29}, {15, 29}},
};
static int sting_ink(int32_t x, int i)                  /* column x of row i is in a letter */
{
    int l = 0;
    x -= STING_X;
    if (x < 0 || x >= 218)
        return 0;
    while (x >= STING_LX[l + 1])
        l++;
    x -= STING_LX[l];
    const uint8_t *r = STING_ROW[l][i];
    return (x >= r[0] && x < r[1]) || (x >= r[2] && x < r[3]);
}
static float sting_ease(float t, float from, float len) /* 0 before from, 1 after from + len, smooth between */
{
    t = (t - from) / len;
    return t <= 0.0f ? 0.0f : t >= 1.0f ? 1.0f : t * t * (3.0f - 2.0f * t);
}
static uint16_t sting_mix(uint16_t a, uint16_t b, float f)   /* f of b over a */
{
    const int32_t k = (int32_t)(f * 256.0f), ar = a >> 11, ag = a >> 5 & 63, ab = a & 31;
    return (uint16_t)((ar + (((b >> 11) - ar) * k >> 8)) << 11 | (ag + (((b >> 5 & 63) - ag) * k >> 8)) << 5 |
                      (ab + (((b & 31) - ab) * k >> 8)));
}

static void sting_draw(uint32_t ms)
{
    const theme_t *t = &THEMES[THEME_BW];            /* (at the splash the project, and its theme, is not read yet) */
    const float now = (float)ms, out = 1.0f - sting_ease(now, (float)STING_END - 250.0f, 230.0f), by = sting_ease(now, 1950.0f, 450.0f);
    for (int32_t r0 = 0; r0 < STING_H; r0 += CV_ROWS) {
        strip_begin(STING_H, r0, t->bg);
        for (int32_t x = 0; x < 240; x++) {
            const float fx = (float)x, pluck = sting_ease(now, fx * 1.6f, 420.0f);
            const float amp = pluck * (1.0f - sting_ease(now, 650.0f + fx * 1.6f, 750.0f));
            const float form = sting_ease(now, 1050.0f + fx * 2.2f, 380.0f);
            float glint = 1.0f - f_abs(now - 1900.0f - fx * 1.8f) * (1.0f / 90.0f);
            if (glint < 0.0f)
                glint = 0.0f;
            for (int i = 0; i < 8; i++) {
                const int in = sting_ink(x, i);
                const float a = (in ? 1.0f : 1.0f - form) * out, hw = in ? 0.8f + 2.4f * form : 0.8f;
                float y = (float)(STING_TOP + i * STING_PITCH);
                if (a <= 0.0f)
                    continue;
                if (amp > 0.0f)                      /* (two waves, each string's own, so they cross and part) */
                    y += amp * (22.0f * fm_sinf(fx * 0.021f - now * 0.0042f + (float)i * 0.75f) +
                                11.0f * fm_sinf(fx * 0.047f + now * 0.0031f - (float)i * 1.3f));
                if (y + hw + 1.0f < (float)r0 || y - hw - 1.0f >= (float)(r0 + CV_ROWS))
                    continue;
                const uint16_t c = sting_mix(sting_mix(t->panel2, t->ink[i], pluck), t->text, in ? glint * 0.85f : 0.0f);
                for (int32_t j = f_floor(y - hw); j <= f_floor(y + hw) + 1; j++) {
                    float cov = hw + 0.5f - f_abs((float)j - y);
                    if (cov > 0.0f)
                        cv_blend(x, j, c, (uint32_t)((cov > 1.0f ? 1.0f : cov) * a * 256.0f));
                }
            }
        }
        if (by > 0.0f)
            cv_text((240 - text_w(&FONT_S, T(by_mace))) / 2, STING_BY + (int32_t)((1.0f - by) * 8.0f + 0.5f), &FONT_S, T(by_mace),
                    sting_mix(t->bg, t->dim, by * out));
        cv_blit(0, (uint32_t)(STING_Y + r0));
    }
}

static void sting_start(void)                           /* from its first moment, at the next frame */
{
    lcd_fill(0, 0, 240, 240, THEMES[THEME_BW].bg);
    sting_draw(0);
    sting_on = 1;
}
static int sting_frame(void)                            /* a frame of it drawn in the app's place; 0: it is not running */
{
    const uint32_t now = plat_ms();
    if (!sting_on)
        return 0;
    if (sting_on == 1)
        sting_on = 2, sting_t0 = now, sting_act = ui_input_ms();
    ui_input_only();
    if (now - sting_t0 >= STING_END || ui_input_ms() != sting_act || seq.playing) {
        sting_on = 0;
        ui_redraw();
        return 0;
    }
    sting_draw(now - sting_t0);
    return 1;
}

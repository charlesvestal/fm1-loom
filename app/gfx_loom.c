/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal. Its text drawing (loom_glyph, loom_text_w, loom_text_box, loom_text's blending)
 * is fm1-base's device/gfx.c, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments, under MPL-2.0
 * as there (felucca-bsp#4) */
/* LOOM-8's drawing over fm1-base's canvas (base/device/gfx.c: cv_px, cv_begin, cv_rect, cv_blit, the palette):
 * its own fonts in a compact format (each glyph its ink box only, Huffman-coded: tools/gen_font.py, a third of
 * fm1-base's; large type's sizes are the biggest face shrunk as it is drawn), anti-aliased lines and dots, and on the host the layout audit (GFX_AUDIT). Included first by
 * app.c; from its end on, the app's FONT_*, cv_text, text_w, draw_text_box, cv_begin and cv_line are these (the
 * platform's own screens, compiled before the app, keep fm1-base's). */
typedef struct {               /* proportional, see tools/gen_font.py */
    uint8_t h;
    uint8_t pad;               /* bitmap starts this many pixels left of the pen */
    uint8_t first, last;
    uint8_t px, base;          /* the letters' size, the baseline's row: a scaled face (no data) is drawn from another
                                * by their sizes, on its own baseline (loom_src) */
    const uint8_t *adv;        /* advance per glyph */
    const uint8_t (*box)[4];   /* ink box per glyph: x (from FONT_PAD left of the pen), y, w, h */
    const uint16_t *off;       /* byte offset of each glyph's bits */
    const uint8_t *data;       /* three Huffman codes, then the glyphs (loom_alpha); 0: a scaled face, and L, whose data
                                * is in the resource region */
} loom_font_t;
#include "loom_font.h"

#if defined PLAT_HOST && !defined PLAT_WEB
#define GFX_AUDIT 1                                  /* the layout audit: LAYOUT lines on stdout (host.c counts them) */
#endif
#ifdef GFX_AUDIT
/* host only: the layout audit. Within one canvas, a label's ink must stay inside the canvas (and its band),
 * must not touch another label's ink, and must not cross the edge of a rounded box (wholly in or wholly out).
 * Findings print once each as "LAYOUT ..." with where the app is (gfx_audit_where, the host's). */
static const char *gfx_audit_where(void);
typedef struct { int32_t x0, y0, x1, y1; char s[24]; } ga_box_t;
static ga_box_t ga_txt[96], ga_rnd[160];
static uint32_t ga_ntxt, ga_nrnd, ga_seen[512], ga_nseen, ga_findings;
static int32_t ga_margin;                            /* LOOM_MARGIN=N (host.c): labels N px apart, and from boxes' edges */
/* a band drawn in strips (pages.c strip_begin): the band's rows in the canvas's coordinates (a label is clipped only past
 * them, not at a strip's edge), and quiet on every strip but the first, which sees each label's whole ink already */
static int32_t ga_lo, ga_hi;
static uint8_t ga_quiet;
static void ga_reset(void) { ga_ntxt = ga_nrnd = 0; }
static void ga_report(const char *what, const char *a, const char *b, int32_t x, int32_t y)
{
    uint32_t h = 2166136261u;
    const char *w = gfx_audit_where(), *q;
    if (ga_quiet)
        return;
    for (q = what; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    for (q = a; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    for (q = b; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    for (q = w; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    for (uint32_t i = 0; i < ga_nseen; i++)
        if (ga_seen[i] == h)
            return;
    if (ga_nseen < 512)
        ga_seen[ga_nseen++] = h;
    ga_findings++;
    printf("LAYOUT %s: \"%s\"%s%s%s at %d,%d (%s)\n", what, a, *b ? " / \"" : "", b, *b ? "\"" : "", (int)x, (int)y, w);
}
static void ga_text(const char *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int clipped)
{
    ga_box_t *t;
    uint32_t i;
    if (x1 < x0 || ga_quiet)
        return;                                      /* no ink (spaces) */
    if (clipped)
        ga_report("CLIPPED", s, "", x0, y0);
    else if (cv_w == 240u && (x0 < 2 || x1 > 237))   /* a full-width band: ink right at the glass's edge */
        ga_report("AT THE SCREEN EDGE", s, "", x0, y0);
    for (i = 0; i < ga_ntxt; i++) {
        ga_box_t *o = &ga_txt[i];
        if (x0 <= o->x1 && o->x0 <= x1 && y0 <= o->y1 && o->y0 <= y1)
        {
            if (!(x0 == o->x0 + 1 && y0 == o->y0 && x1 == o->x1 + 1 && !strncmp(s, o->s, sizeof o->s - 1u)))   /* (bold: twice, a pixel apart) */
                ga_report("OVERLAP", s, o->s, x0, y0);
        }
        else if (ga_margin && x0 <= o->x1 + ga_margin && o->x0 <= x1 + ga_margin && y0 <= o->y1 + ga_margin &&
                 o->y0 <= y1 + ga_margin)
            ga_report("TOO CLOSE", s, o->s, x0, y0);   /* (LOOM_MARGIN=N: closer than N px to another label) */
    }
    for (i = 0; i < ga_nrnd; i++) {
        ga_box_t *r = &ga_rnd[i];
        int inside = x0 >= r->x0 && x1 <= r->x1 && y0 >= r->y0 && y1 <= r->y1;
        int apart = x1 < r->x0 || x0 > r->x1 || y1 < r->y0 || y0 > r->y1;
        if (!inside && !apart)
            ga_report("CROSSES A BOX EDGE", s, "", x0, y0);
        else if (inside && (x0 < r->x0 + 1 || x1 > r->x1 - 1 || y0 < r->y0 + 1 || y1 > r->y1 - 1)
                 && (r->x1 - r->x0 > 16 || r->y1 - r->y0 > 16))   /* (a tiny chip may hug its label) */
        {
            char bx[40];
            snprintf(bx, sizeof bx, "ink %d..%d,%d..%d box %d..%d,%d..%d", (int)x0, (int)x1, (int)y0, (int)y1, (int)r->x0,
                     (int)r->x1, (int)r->y0, (int)r->y1);
            ga_report("TOUCHES A BOX EDGE", s, bx, x0, y0);
        }
    }
    if (ga_ntxt < 96) {
        t = &ga_txt[ga_ntxt++];
        t->x0 = x0, t->y0 = y0, t->x1 = x1, t->y1 = y1;
        for (i = 0; i < sizeof t->s - 1u && s[i]; i++)
            t->s[i] = s[i];
        t->s[i] = 0;
    }
}
static void gfx_audit_box(int32_t x, int32_t y, int32_t w, int32_t h)
{
    if (ga_nrnd < 160 && w > 0 && h > 0 && !ga_quiet) {
        ga_box_t *r = &ga_rnd[ga_nrnd++];
        r->x0 = x, r->y0 = y + cv_oy, r->x1 = x + w - 1, r->y1 = y + cv_oy + h - 1, r->s[0] = 0;
        for (uint32_t i = 0; i < ga_ntxt; i++) {     /* a box drawn after a label: over it, or (LOOM_MARGIN) close */
            const ga_box_t *t = &ga_txt[i];
            int inside = t->x0 >= r->x0 && t->x1 <= r->x1 && t->y0 >= r->y0 && t->y1 <= r->y1;
            int apart = t->x1 < r->x0 || t->x0 > r->x1 || t->y1 < r->y0 || t->y0 > r->y1;
            int near = t->x1 + ga_margin < r->x0 || t->x0 - ga_margin > r->x1 || t->y1 + ga_margin < r->y0 ||
                       t->y0 - ga_margin > r->y1;
            if (!inside && !apart)
                ga_report("BOX OVER A LABEL", t->s, "", t->x0, t->y0);
            else if (apart && !near && ga_margin && (r->x1 - r->x0 > 3 && r->y1 - r->y0 > 3))
                ga_report("TOO CLOSE TO A BOX", t->s, "", t->x0, t->y0);
        }
    }
}
#endif

static void loom_begin(uint32_t w, uint32_t h, uint16_t bg)   /* fm1-base's cv_begin, and a new canvas to audit */
{
    cv_begin(w, h, bg);
#ifdef GFX_AUDIT
    ga_lo = 0, ga_hi = (int32_t)cv_h, ga_quiet = 0;
    ga_reset();
#endif
}

/* colour c over the pixel at a/256 (anti-aliased drawing) */
static void cv_blend(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint32_t bg, r, g, b;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    if (a >= 256u) {
        cv_px[(uint32_t)y * cv_w + (uint32_t)x] = swap16(c);
        return;
    }
    bg = swap16(cv_px[(uint32_t)y * cv_w + (uint32_t)x]);
    r = ((c >> 11) * a + (bg >> 11) * (256u - a)) >> 8;
    g = ((c >> 5 & 63u) * a + (bg >> 5 & 63u) * (256u - a)) >> 8;
    b = ((c & 31u) * a + (bg & 31u) * (256u - a)) >> 8;
    cv_px[(uint32_t)y * cv_w + (uint32_t)x] = swap16((uint16_t)(r << 11 | g << 5 | b));
}

static int32_t f_floor(float v) { int32_t i = (int32_t)v; return v < (float)i ? i - 1 : i; }
static float f_abs(float v) { return v < 0.0f ? -v : v; }
static float f_sqrt1(float v)                   /* sqrt for v >= 1 (Newton, a few steps: line slopes) */
{
    float r = v < 2.0f ? 1.2f : v * 0.5f;
    for (int i = 0; i < 6; i++)
        r = 0.5f * (r + v / r);
    return r;
}

/* an anti-aliased line w pixels wide between sub-pixel points: along its long axis, each step lights the few
 * pixels across it by their distance from the line. The long axis is half-open: the line's own end (whichever way it
 * runs) is the next segment's first, so a polyline of short segments blends each pixel once. end_only: just that end
 * column (a polyline turning from one long axis to the other draws it: the next segment, walking the other axis, would
 * leave a notch there). Returns 1 if it walked y. */
static int cv_line_ex(float x0, float y0, float x1, float y1, uint16_t c, float w, int end_only)
{
    float dx = x1 - x0, dy = y1 - y0, hw = w * 0.5f;
    int steep = f_abs(dy) > f_abs(dx), back = 0;
    float k, cs, reach;
    int32_t a, e, from, to;
    if (steep) {                                 /* walk y: swap the axes */
        float t;
        t = x0, x0 = y0, y0 = t;
        t = x1, x1 = y1, y1 = t;
        t = dx, dx = dy, dy = t;
    }
    if (dx < 0.0f) {                             /* walk it forwards (its end is then the first column) */
        float t;
        t = x0, x0 = x1, x1 = t;
        t = y0, y0 = y1, y1 = t;
        dx = -dx, dy = -dy;
        back = 1;
    }
    k = dx > 1e-4f ? dy / dx : 0.0f;
    cs = 1.0f / f_sqrt1(1.0f + k * k);           /* across the line, per pixel of the short axis */
    reach = (hw + 1.0f) / cs;
    a = f_floor(x0 + 0.5f);
    e = f_floor(x1 + 0.5f);
    if (e == a)
        e = a + 1;
    from = back ? a + 1 : a;                     /* [start, end): the end column left out */
    to = back ? e : e - 1;
    if (end_only)
        from = to = back ? a : e;
    for (int32_t i = from; i <= to; i++) {
        float yc = y0 + ((float)i - x0) * k;
        int32_t j0 = f_floor(yc - reach), j1 = f_floor(yc + reach) + 1;
        for (int32_t j = j0; j <= j1; j++) {
            float cov = hw + 0.5f - f_abs((float)j - yc) * cs;
            if (cov <= 0.0f)
                continue;
            if (cov > 1.0f)
                cov = 1.0f;
            if (steep)
                cv_blend(j, i, c, (uint32_t)(cov * 256.0f));
            else
                cv_blend(i, j, c, (uint32_t)(cov * 256.0f));
        }
    }
    return steep;
}
static void cv_linef(float x0, float y0, float x1, float y1, uint16_t c, float w)
{
    cv_line_ex(x0, y0, x1, y1, c, w, 0);
}

/* a soft round dot of radius r at a sub-pixel point */
static void cv_dotf(float x, float y, float r, uint16_t c)
{
    int32_t x0 = f_floor(x - r - 1.0f), x1 = f_floor(x + r + 1.0f), y0 = f_floor(y - r - 1.0f), y1 = f_floor(y + r + 1.0f);
    for (int32_t j = y0; j <= y1; j++)
        for (int32_t i = x0; i <= x1; i++) {
            float ddx = (float)i - x, ddy = (float)j - y, d2 = ddx * ddx + ddy * ddy, cov;
            if (d2 > (r + 1.0f) * (r + 1.0f))
                continue;
            cov = r + 0.5f - (d2 > 1.0f ? f_sqrt1(d2) : d2);
            if (cov > 0.0f)
                cv_blend(i, j, c, cov >= 1.0f ? 256u : (uint32_t)(cov * 256.0f));
        }
}

/* the integer line: anti-aliased, a little over a pixel wide */
static void loom_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    cv_linef((float)x0, (float)y0, (float)x1, (float)y1, c, 1.5f);
}

/* glyph index of a character: lower case folds to upper case when the font
 * has none, anything missing (and C1 controls) draws as '?' */
static uint32_t loom_glyph(const loom_font_t *f, uint32_t ch)
{
    if (ch >= 'a' && ch <= 'z' && f->last < 'a')
        ch -= 32u;
    if (ch < f->first || ch > f->last || (ch >= 127u && ch < 160u))
        ch = '?';
    return ch - f->first;
}

/* the next alpha of a glyph (gen_font.py huff_face): t the code for the alpha before (the counts of
 * each length 1..12, then the alphas in code order), d the face's data, *bit the next bit's index */
static uint32_t loom_alpha(const uint8_t *t, const uint8_t *d, uint32_t *bit)
{
    uint32_t len, code = 0, first = 0, at = 0;
    for (len = 0; len < 12u; len++) {
        uint32_t n = t[len];
        code |= (uint32_t)(d[*bit >> 3] >> (7u - (*bit & 7u))) & 1u;
        ++*bit;
        if (code - first < n)
            return t[12u + at + code - first];
        at += n;
        first = (first + n) << 1;
        code <<= 1;
    }
    return 0;
}

static const uint8_t *loom_l;                        /* L's data in the resource region (app.c res_load), 0 when missing */
/* the face whose glyphs f draws: its own, or L's (L itself and the faces scaled from it); without L's data, B's
 * enlarged: the same sizes and nearly the same widths, so every screen keeps its layout */
static const loom_font_t *loom_src(const loom_font_t *f) { return f->data ? f : loom_l ? &LFONT_L : &LFONT_B; }

static int32_t loom_track;                           /* letters this much closer (a label a few pixels too wide: 1) */
static int32_t loom_adv(const loom_font_t *f, uint32_t ch)   /* a character's advance, scaled to the face's size */
{
    const loom_font_t *sf = loom_src(f);
    return (int32_t)((2u * sf->adv[loom_glyph(sf, ch)] * f->px + sf->px) / (2u * sf->px));
}

/* text in colour c, each pixel's coverage blended over what is already on the canvas (an
 * anti-aliased face on a coloured box gets no dark fringe); returns the end x.
 * A scaled face's pixel is the average of what lies under it in the face it is drawn from, each pixel there by the
 * share of it that does. The shares are whole numbers: with n the size drawn and d the size it is drawn from (1 and 1
 * when not scaled), a pixel there is n units wide, a pixel drawn d units, so the shares under a pixel drawn add up to
 * d x d (31 x 31 at most: 15 times that fits 16 bits). The rows come in order from the decoder, so two rows of sums
 * are all it keeps (128 bytes of stack) */
#define LOOM_GW 32                                   /* the widest glyph drawn (gen_font.py checks it) */
static int32_t loom_text(int32_t x, int32_t y, const loom_font_t *f, const char *s, uint16_t c)
{
    const loom_font_t *sf = loom_src(f);
    const uint8_t *data = sf->data ? sf->data : loom_l;
    const uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;
    const int32_t sized = f->px != sf->px, n = sized ? f->px : 1, d = sized ? sf->px : 1, dd = d * d;
    uint16_t row[LOOM_GW], sum[LOOM_GW];
#ifdef GFX_AUDIT
    const char *s0 = s;
    int32_t ix0 = 1 << 20, iy0 = 1 << 20, ix1 = -(1 << 20), iy1 = -(1 << 20), clip = 0, shown = 0;
#endif
    for (; *s; s++) {
        uint32_t gi = loom_glyph(sf, (uint8_t)*s), bit = (uint32_t)sf->off[gi] * 8u, a = 0;
        const uint8_t *bx = sf->box[gi];
        /* the ink box's left and top edges in units from the pen and the cell's top (a bias keeps them positive), and
         * the pixel drawn each is in */
        const int32_t ux = (bx[0] - sf->pad) * n + 64 * d, uy = (bx[1] - sf->base) * n + (f->base + 64) * d;
        const int32_t x0 = x + ux / d - 64, w = (ux % d + bx[2] * n + d - 1) / d;
        int32_t py = y + uy / d - 64 + cv_oy, rows = bx[3], left = 0, need = d - uy % d;   /* (left: units of the row
                                                      * decoded not yet used; need: those the row drawn still lacks) */
        for (; rows || left; py++, need = d) {
            int32_t gx;
#ifndef GFX_AUDIT
            if (py >= cv_y1)                         /* (below the strip: the rest is not drawn; the audit wants its ink) */
                break;
#endif
            for (gx = 0; gx < w; gx++)
                sum[gx] = 0;
            while (need && (rows || left)) {
                int32_t k;
                if (!left) {                         /* the next row, its pixels shared out across the row drawn */
                    int32_t in = d - ux % d, sx;
                    for (gx = 0; gx < w; gx++)
                        row[gx] = 0;
                    for (gx = 0, sx = 0; sx < bx[2]; sx++) {   /* (the code for the alpha before) */
                        int32_t m = n;
                        a = loom_alpha(data + 28u * (a == 0 ? 0u : a == 15u ? 1u : 2u), data, &bit);
                        while (m) {
                            k = m < in ? m : in;
                            row[gx] = (uint16_t)(row[gx] + a * (uint32_t)k);
                            m -= k, in -= k;
                            if (!in)
                                gx++, in = d;
                        }
                    }
                    rows--;
                    left = n;
                }
                k = left < need ? left : need;
                for (gx = 0; gx < w; gx++)
                    sum[gx] = (uint16_t)(sum[gx] + row[gx] * k);
                left -= k, need -= k;
            }
            for (gx = 0; gx < w; gx++) {
                int32_t px = x0 + gx;
                uint32_t v = sized ? (sum[gx] + (uint32_t)dd / 2u) / (uint32_t)dd : sum[gx];
#ifdef GFX_AUDIT
                if (v >= 4u) {                       /* ink that shows (the faintest edge pixels aside) */
                    if (px < ix0) ix0 = px;
                    if (px > ix1) ix1 = px;
                    if (py < iy0) iy0 = py;
                    if (py > iy1) iy1 = py;
                    if ((uint32_t)px >= cv_w || py < ga_lo || py >= ga_hi)
                        clip = 1;
                    else
                        shown = 1;
                }
#endif
                if (!v || (uint32_t)px >= cv_w || py < cv_y0 || py >= cv_y1)
                    continue;
                if (v == 15u) {
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16(c);
                } else {
                    uint32_t bg = swap16(cv_px[(uint32_t)py * cv_w + (uint32_t)px]);
                    uint32_t br = bg >> 11, bgg = (bg >> 5) & 63u, bb = bg & 31u;
                    uint32_t nr = (r * v + br * (15u - v)) / 15u, ng = (g * v + bgg * (15u - v)) / 15u,
                             nb = (b * v + bb * (15u - v)) / 15u;
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16((uint16_t)(nr << 11 | ng << 5 | nb));
                }
            }
        }
        x += loom_adv(f, (uint8_t)*s) - (s[1] ? loom_track : 0);
    }
#ifdef GFX_AUDIT
    if (shown)                                       /* (wholly outside: a list's hidden rows, not drawn) */
        ga_text(s0, ix0, iy0, ix1, iy1, clip);
#endif
    return x;
}

static int32_t loom_text_w(const loom_font_t *f, const char *s)
{
    int32_t w = 0;
    for (; *s; s++)
        w += loom_adv(f, (uint8_t)*s) - (s[1] ? loom_track : 0);
    return w;
}

/* one-shot: text in a box, cleared to black, blitted */
static void loom_text_box(uint32_t x, uint32_t y, uint32_t w, const loom_font_t *f, const char *s, uint16_t c, int align)
{
    int32_t tw = loom_text_w(f, s), tx = 0;
    loom_begin(w, f->h, C_BLACK);
    if (align == 1)
        tx = ((int32_t)w - tw) / 2;
    else if (align == 2)
        tx = (int32_t)w - tw;
    loom_text(tx, 0, f, s, c);
    cv_blit(x, y);
    lcd_sync();
}

/* fm1-base's own screens in LOOM-8's faces (base/device/sys_text.c, APP_SYS_TEXT): the body, a heading, the big
 * one (the panel's screens: the heading's face, as before) */
static const loom_font_t *const SYS_FACE[3] = {&LFONT_S, &LFONT_B, &LFONT_B};
static int32_t app_sys_h(int face) { return SYS_FACE[face]->h; }
static int32_t app_sys_w(int face, const char *s) { return loom_text_w(SYS_FACE[face], s); }
static void app_sys_text(int32_t x, int32_t y, int face, const char *s, uint16_t c) { loom_text(x, y, SYS_FACE[face], s, c); }

/* large type (Setup > SEL > LARGE TYPE): the roles' faces one size up or more, all drawn from the biggest face (L):
 * shrunk to 18 px for XS's labels and to 20 px for S's and B's, the values as it is (31 px). S and B are then
 * the same face. The hints keep the small face (LFONT_XS): they are hints. loom_type(1) switches
 * every FONT_* below at once */
static const loom_font_t LFONT_L18 = {19, 2, 32, 126, 18, 15, 0, 0, 0, 0}, LFONT_L20 = {20, 2, 32, 126, 20, 16, 0, 0, 0, 0};
static uint8_t lt_on;
static const loom_font_t *lt_f[4] = {&LFONT_XS, &LFONT_S, &LFONT_B, &LFONT_M};
static int loom_type(int large)                      /* -> large type on */
{
    lt_on = (uint8_t)(large != 0);
    lt_f[0] = lt_on ? &LFONT_L18 : &LFONT_XS;
    lt_f[1] = lt_on ? &LFONT_L20 : &LFONT_S;
    lt_f[2] = lt_on ? &LFONT_L20 : &LFONT_B;
    lt_f[3] = lt_on ? &LFONT_L : &LFONT_M;
    return lt_on;
}

/* from here on, the app draws with these */
#define felucca_font_t loom_font_t
#define FONT_XS (*lt_f[0])
#define FONT_S (*lt_f[1])
#define FONT_B (*lt_f[2])
#define FONT_M (*lt_f[3])
#define FONT_L LFONT_L
#define FONT_HINT LFONT_XS                           /* (the hints: small in large type too) */
#define cv_begin loom_begin
#define cv_line loom_line
#define cv_text loom_text
#define text_w loom_text_w
#define draw_text_box loom_text_box

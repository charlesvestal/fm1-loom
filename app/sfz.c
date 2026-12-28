/* SPDX-License-Identifier: MPL-2.0 */
/* An SFZ file's regions, read as a stream (sfz.h). No double, no libm: numbers parsed here. */
#include "sfz.h"
#define memcpy __builtin_memcpy                  /* (no libc headers on the FM-1's toolchain) */
#define memset __builtin_memset
#define memcmp __builtin_memcmp

static uint32_t sz_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
static void sz_left(char *d, const char *f)       /* the string at f moved down to d (d before f), with its 0 */
{
    while ((*d++ = *f++) != 0)
        ;
}
static int sz_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static int sz_word(char c)                       /* an opcode's letters */
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}
static int sz_eq(const char *a, uint32_t n, const char *b) { return sz_len(b) == n && !memcmp(a, b, n); }
/* index of k[0..kn) in NUL-separated, double-NUL-terminated tab, or -1 */
static int sz_find(const char *k, uint32_t kn, const char *tab)
{
    for (int i = 0; *tab; i++) {
        const uint32_t n = sz_len(tab);
        if (n == kn && !memcmp(k, tab, n))
            return i;
        tab += n + 1u;
    }
    return -1;
}

/* a number: [-+]digits[.digits] (no exponent: SFZ files don't use one) */
static float sz_num(const char *s)
{
    float v = 0.0f, f = 0.1f;
    int neg = 0;
    if (*s == '-' || *s == '+')
        neg = *s++ == '-';
    for (; *s >= '0' && *s <= '9'; s++)
        v = v * 10.0f + (float)(*s - '0');
    if (*s == '.')
        for (s++; *s >= '0' && *s <= '9'; s++, f *= 0.1f)
            v += (float)(*s - '0') * f;
    return neg ? -v : v;
}
static uint32_t sz_u32(const char *s)
{
    uint32_t v = 0;
    for (; *s >= '0' && *s <= '9'; s++)
        v = v * 10u + (uint32_t)(*s - '0');
    return v;
}
int sfz_note(const char *s)
{
    static const int8_t NOTE[7] = {9, 11, 0, 2, 4, 5, 7};   /* a .. g */
    char c = *s;
    if ((c >= '0' && c <= '9') || c == '-') {
        const int v = (int)sz_num(s);
        return v >= 0 && v <= 127 ? v : -1;
    }
    c |= 32;
    if (c < 'a' || c > 'g')
        return -1;
    int n = NOTE[c - 'a'];
    s++;
    if (*s == '#')
        n++, s++;
    else if (*s == 'b' && (s[1] == '-' || (s[1] >= '0' && s[1] <= '9')))
        n--, s++;
    if (!(*s == '-' || (*s >= '0' && *s <= '9')))
        return -1;
    n += ((int)sz_num(s) + 1) * 12;              /* (c4 = 60, c-1 = 0) */
    return n >= 0 && n <= 127 ? n : -1;
}
static uint8_t sz_key(const char *v, uint8_t old)
{
    const int k = sfz_note(v);
    return k < 0 ? old : (uint8_t)k;
}
static uint8_t sz_vel(const char *v)
{
    const int k = (int)sz_num(v);
    return (uint8_t)(k < 0 ? 0 : k > 127 ? 127 : k);
}

static void sz_defaults(sfz_region_t *r)
{
    memset(r, 0, sizeof *r);
    r->hikey = 127;
    r->lovel = 1;
    r->hivel = 127;
    r->root = 60;
    r->seq_len = r->seq_pos = 1;
    r->sw_last = -1;
    r->ls = r->le = SFZ_NO_LOOP;
    r->amp_a = r->amp_d = r->amp_s = r->amp_r = -1.0f;
    r->veltrack = 100.0f;
    r->amp = 100.0f;
    r->cutoff = -1.0f;
    r->fil_a = r->fil_d = r->fil_s = r->fil_r = -1.0f;
}

/* the region scope done: handed over if it has a sample */
static void sz_emit(sfz_t *p)
{
    const char *s = p->smp[1][0] ? p->smp[1] : p->smp[0];
    uint32_t k = 0, n;
    if (p->level != 3 || !s[0])
        return;
    /* the path: the file's folder, default_path, sample= (\ as /; a sample from the card's root kept as it is) */
    if (s[0] != '/') {
        n = sz_len(p->dir);
        memcpy(p->out, p->dir, n);
        k = n;
        for (const char *d = p->defpath; *d && k < SFZ_PATH - 1u; d++)
            p->out[k++] = *d == '\\' ? '/' : *d;
    }
    for (; *s && k < SFZ_PATH - 1u; s++)
        p->out[k++] = *s == '\\' ? '/' : *s;
    p->out[k] = 0;
    /* "a/./b" and "a/x/../b" made plain (FatFs takes neither from a path's middle) */
    for (uint32_t i = 0; p->out[i];) {
        char *o = p->out;
        if (o[i] == '.' && o[i + 1] == '/' && (i == 0 || o[i - 1] == '/')) {
            sz_left(o + i, o + i + 2);
            continue;
        }
        if (o[i] == '.' && o[i + 1] == '.' && o[i + 2] == '/' && i >= 2 && o[i - 1] == '/') {
            uint32_t b = i - 1;                  /* (the folder before it: its start) */
            while (b > 0 && o[b - 1] != '/')
                b--;
            sz_left(o + b, o + i + 3);
            i = b;
            continue;
        }
        i++;
    }
    /* Each child scope can replace either signed component independently. */
    p->sc[3].cents = (int16_t)(p->sc[3].cents + 100 * p->sc[3].transpose);
    p->regions++;
    if (p->cb)
        p->cb(p->u, &p->sc[3], p->out);
}

static void sz_header(sfz_t *p, const char *h, uint32_t n)
{
    static const char HDR[] = "global\0master\0group\0region\0control\0";
    int id, lv;
    if (p->level == 3)
        sz_emit(p);
    id = sz_find(h, n, HDR);
    lv = id >= 0 && id <= 3 ? id : -1;             /* (<control>, <curve>, <effect>, <midi>: their opcodes left alone,
                                                     * but control's default_path and sw_default) */
    p->level = (int8_t)(id == 4 ? -2 : lv < 0 ? -3 : lv);   /* (-3: a header of no use here, its
                                                     * opcodes skipped) */
    if (lv < 0)
        return;
    int up = lv - 1;                               /* (a scope starts as the nearest open one above it) */
    while (up >= 0 && !(p->open >> up & 1u))
        up--;
    if (up < 0)
        sz_defaults(&p->sc[lv]);
    else
        p->sc[lv] = p->sc[up];
    p->open = (uint8_t)((p->open & ((1u << lv) - 1u)) | 1u << lv);
    if (lv <= 2)
        p->smp[0][0] = 0;
    p->smp[1][0] = 0;
}

/* "name_onccN": name's length and N, or 0 */
static uint32_t sz_oncc(const char *k, uint32_t kn, int *cc)
{
    for (uint32_t i = 1; i + 5u < kn; i++)
        if (!memcmp(k + i, "_oncc", 5)) {
            int n = 0;
            for (uint32_t j = i + 5u; j < kn; j++) {
                if (k[j] < '0' || k[j] > '9')
                    return 0;
                n = n * 10 + (k[j] - '0');
            }
            if (n > 127 || i + 5u == kn)
                return 0;
            *cc = n;
            return i;
        }
    return 0;
}
static void sz_opcode(sfz_t *p, const char *k, uint32_t kn, const char *v)
{
    sfz_region_t *r;
    int cc = -1;
    uint32_t bn;
    if (kn > 6 && !memcmp(k, "set_cc", 6)) {       /* (a CC's value: any scope, from where it is said on) */
        const int n = (int)sz_u32(k + 6);
        if (n >= 0 && n < 128) {
            p->cc[n] = sz_vel(v);
            p->cc_set[n >> 3] |= (uint8_t)(1u << (n & 7));
        }
        return;
    }
    if (kn > 8 && !memcmp(k, "set_hdcc", 8)) {
        const int n = (int)sz_u32(k + 8);
        const float f = sz_num(v);
        if (n >= 0 && n < 128) {
            p->cc[n] = (uint8_t)(f <= 0.0f ? 0 : f >= 1.0f ? 127 : (int)(f * 127.0f + 0.5f));
            p->cc_set[n >> 3] |= (uint8_t)(1u << (n & 7));
        }
        return;
    }
    if (p->level == -3)                            /* (<curve>, <effect>, <midi> ...) */
        return;
    if (p->level == -2 || p->level == -1) {        /* <control> (or before any header) */
        if (sz_eq(k, kn, "default_path")) {
            uint32_t n = sz_len(v);
            if (n >= sizeof p->defpath)
                n = sizeof p->defpath - 1u;
            memcpy(p->defpath, v, n);
            p->defpath[n] = 0;
            return;
        }
        if (sz_eq(k, kn, "sw_default"))
            p->sw_default = (int8_t)sfz_note(v);
        if (p->level == -2)
            return;
        p->level = 0;                              /* (opcodes before any header: the global scope's) */
        p->open = 1u;
        sz_defaults(&p->sc[0]);
    }
    if (p->level < 0)
        return;
    r = &p->sc[p->level];
    if ((bn = sz_oncc(k, kn, &cc)) != 0 && cc != 1) {   /* (at the CC's value the file sets: its knob's default) */
        static const char CC_N[] =
            "cutoff\0volume\0amplitude\0ampeg_attack\0ampeg_decay\0ampeg_sustain\0ampeg_release\0pitch\0tune\0";
        const int id = sz_find(k, bn, CC_N);
        const int set = p->cc_set[cc >> 3] >> (cc & 7) & 1;
        const float d = sz_num(v) * (float)p->cc[cc] * (1.0f / 127.0f);
        switch (id) {
        case 0: r->cutoff = (r->cutoff < 0.0f ? 0.0f : r->cutoff) + (set ? d : sz_num(v)); break;
        case 1: r->volume += d; break;
        case 2: r->amp += d; break;
        case 3: r->amp_a = (r->amp_a < 0.0f ? 0.0f : r->amp_a) + d; break;
        case 4: r->amp_d = (r->amp_d < 0.0f ? 0.0f : r->amp_d) + d; break;
        case 5: r->amp_s = (r->amp_s < 0.0f ? 100.0f : r->amp_s) + d; break;
        case 6: r->amp_r = (r->amp_r < 0.0f ? 0.0f : r->amp_r) + d; break;
        case 7: case 8: r->cents = (int16_t)(r->cents + (int)d); break;
        default: break;
        }
        return;
    }
    {
#define SFO(f) ((uint8_t)__builtin_offsetof(sfz_region_t, f))
        _Static_assert(sizeof(sfz_region_t) <= 256u, "sfz_region_t offsets fit uint8_t");
        static const char FL_N[] =
            "volume\0ampeg_attack\0ampeg_decay\0ampeg_sustain\0ampeg_release\0"
            "cutoff\0resonance\0fil_keytrack\0fileg_attack\0fileg_decay\0fileg_sustain\0fileg_release\0fileg_depth\0"
            "pitchlfo_freq\0pitchlfo_depth\0pitchlfo_delay\0amplfo_freq\0amplfo_depth\0fillfo_freq\0fillfo_depth\0"
            "pan\0amp_veltrack\0amplitude\0amplitude_oncc1\0amplitude_cc1\0pitch_oncc1\0cutoff_oncc1\0cutoff_cc1\0";
        static const uint8_t FL_O[] = {
            SFO(volume), SFO(amp_a), SFO(amp_d), SFO(amp_s), SFO(amp_r),
            SFO(cutoff), SFO(res), SFO(fil_keytrack), SFO(fil_a), SFO(fil_d), SFO(fil_s), SFO(fil_r), SFO(fil_depth),
            SFO(plfo_hz), SFO(plfo_depth), SFO(plfo_delay), SFO(alfo_hz), SFO(alfo_depth), SFO(flfo_hz), SFO(flfo_depth),
            SFO(pan), SFO(veltrack), SFO(amp), SFO(cc1_amp), SFO(cc1_amp), SFO(cc1_pitch), SFO(cc1_cut), SFO(cc1_cut),
        };
#undef SFO
        const int fid = sz_find(k, kn, FL_N);
        if (fid >= 0) {
            const float fv = sz_num(v);
            memcpy((char *)r + FL_O[fid], &fv, sizeof fv);
            return;
        }
    }
    {
        static const char OP_N[] =
            "sample\0lokey\0hikey\0key\0pitch_keycenter\0lovel\0hivel\0tune\0pitch\0transpose\0"
            "offset\0loop_start\0loopstart\0loop_end\0loopend\0loop_mode\0loopmode\0trigger\0"
            "seq_length\0seq_position\0sw_last\0sw_default\0fil_type\0filtype\0";
        switch (sz_find(k, kn, OP_N)) {
        case 0: {
            char *d = p->smp[p->level >= 3 ? 1 : 0];
            uint32_t n = sz_len(v);
            if (n >= SFZ_SAMPLE)
                n = SFZ_SAMPLE - 1u;
            memcpy(d, v, n);
            d[n] = 0;
            break;
        }
        case 1: r->lokey = sz_key(v, r->lokey); break;
        case 2: r->hikey = sz_key(v, r->hikey); break;
        case 3: r->lokey = r->hikey = r->root = sz_key(v, r->root); break;
        case 4: r->root = sz_key(v, r->root); break;
        case 5: r->lovel = sz_vel(v); break;
        case 6: r->hivel = sz_vel(v); break;
        case 7: case 8: r->cents = (int16_t)(int)sz_num(v); break;
        case 9: r->transpose = (int16_t)(int)sz_num(v); break;
        case 10: r->offset = sz_u32(v); break;
        case 11: case 12: r->ls = sz_u32(v); break;
        case 13: case 14: r->le = sz_u32(v); break;
        case 15: case 16: {
            const int lm = sz_find(v, sz_len(v), "no_loop\0one_shot\0loop_continuous\0loop_sustain\0");
            if (lm >= 0)
                r->loop = (uint8_t)(SFZ_LOOP_NONE + lm);
            break;
        }
        case 17: {
            const int tr = sz_find(v, sz_len(v), "release\0release_key\0first\0legato\0");
            r->trigger = tr == 0 || tr == 1 ? SFZ_TRIG_RELEASE : tr == 2 ? SFZ_TRIG_FIRST
                       : tr == 3 ? SFZ_TRIG_LEGATO : SFZ_TRIG_ATTACK;
            break;
        }
        case 18: r->seq_len = sz_vel(v); break;
        case 19: r->seq_pos = sz_vel(v); break;
        case 20: r->sw_last = (int8_t)sfz_note(v); break;
        case 21: p->sw_default = (int8_t)sfz_note(v); break;
        case 22: case 23: {
            const char c0 = v[0] | 32;
            const int poles = (sz_len(v) > 4 && v[4] >= '1' && v[4] <= '6') ? v[4] - '0' : 2;
            r->fil = c0 == 'l' ? (poles >= 4 ? SFZ_FIL_LP24 : SFZ_FIL_LP12) : c0 == 'h' ? SFZ_FIL_HP
                   : c0 == 'b' ? SFZ_FIL_BP : r->fil;
            break;
        }
        default: break;
        }
    }
}

/* one line: headers and opcodes, in order. An opcode's value runs to the next "name=" or "<" or the line's end (a
 * sample's path may hold spaces), its spaces at the end left off */
static void sz_line(sfz_t *p, char *s)
{
    while (*s) {
        while (sz_space(*s))
            s++;
        if (!*s || *s == '#')
            return;
        if (*s == '<') {
            char *e = s + 1;
            while (*e && *e != '>')
                e++;
            if (!*e)
                return;
            sz_header(p, s + 1, (uint32_t)(e - s - 1));
            s = e + 1;
            continue;
        }
        char *k = s;
        while (sz_word(*s))
            s++;
        if (*s != '=' || s == k) {                 /* (not an opcode: the word skipped) */
            while (*s && !sz_space(*s) && *s != '<')
                s++;
            continue;
        }
        const uint32_t kn = (uint32_t)(s - k);
        char *v = ++s, *e = s;
        for (;;) {                                 /* the value's end: before " name=" or "<" */
            if (!*e || *e == '<')
                break;
            if (sz_space(*e)) {
                char *w = e;
                while (sz_space(*w))
                    w++;
                char *q = w;
                while (sz_word(*q))
                    q++;
                if (!*w || *w == '<' || (q > w && *q == '='))
                    break;
                e = w;
                continue;
            }
            e++;
        }
        char *t = e;
        while (t > v && sz_space(t[-1]))
            t--;
        const char save = *t;
        *t = 0;
        sz_opcode(p, k, kn, v);
        *t = save;
        s = e;
    }
}

void sfz_begin(sfz_t *p, const char *path, sfz_cb cb, void *u)
{
    uint32_t n = sz_len(path), d = n;
    memset(p, 0, sizeof *p);
    p->level = -1;
    p->sw_default = -1;
    p->cb = cb;
    p->u = u;
    while (d > 0 && path[d - 1] != '/')
        d--;
    if (d >= SFZ_PATH)
        d = 0;
    memcpy(p->dir, path, d);
    p->dir[d] = 0;
    sz_defaults(&p->sc[0]);
}

/* comments out of the line: // to its end, block comments (across lines too) */
static void sz_take(sfz_t *p)
{
    char *s = p->line, *o = p->line;
    p->line[p->nl] = 0;
    while (*s) {
        if (p->in_block) {
            if (s[0] == '*' && s[1] == '/') {
                p->in_block = 0;
                s += 2;
            } else
                s++;
            continue;
        }
        if (s[0] == '/' && s[1] == '/')
            break;
        if (s[0] == '/' && s[1] == '*') {
            p->in_block = 1;
            s += 2;
            *o++ = ' ';
            continue;
        }
        *o++ = *s++;
    }
    *o = 0;
    sz_line(p, p->line);
    p->nl = 0;
}

void sfz_feed(sfz_t *p, const char *b, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        const char c = b[i];
        if (c == '\n' || c == '\r') {
            sz_take(p);
            continue;
        }
        if (p->nl < SFZ_LINE - 1u)
            p->line[p->nl++] = c == '\t' ? ' ' : c;
    }
}

void sfz_end(sfz_t *p)
{
    sz_take(p);
    if (p->level == 3)
        sz_emit(p);
    p->level = -1;
}
#undef memcpy
#undef memset
#undef memcmp

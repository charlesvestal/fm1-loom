/* SPDX-License-Identifier: MIT */
/* The PlayStation's SPU reverb, for LOOM-8's reverb modes. Included by efx.c only (static code, no unit of
 * its own).
 *
 * Ported from schwung-psxverb (src/dsp/psxverb.c), Copyright (c) 2025 Charles Vestal, MIT License (the
 * licence text: LICENSING.md). The register sets are psx-spx's "SPU Reverb Examples" (the nine of them;
 * psxverb carries six), the formula psx-spx's "SPU Reverb Formula", as psxverb runs it:
 *
 *   [mLSAME] = (Lin + [dLSAME]*vWALL - [mLSAME-1])*vIIR + [mLSAME-1]       and the same for R, and the
 *   [mLDIFF] = (Lin + [dRDIFF]*vWALL - [mLDIFF-1])*vIIR + [mLDIFF-1]       crossed pair (R-to-L, L-to-R)
 *   Lout = vCOMB1*[mLCOMB1] + vCOMB2*[mLCOMB2] + vCOMB3*[mLCOMB3] + vCOMB4*[mLCOMB4]
 *   Lout -= vAPF1*[mLAPF1-dAPF1]; [mLAPF1] = Lout; Lout = Lout*vAPF1 + [mLAPF1-dAPF1]     (then APF2)
 *
 * at 22.05 kHz on an int16 work area written with saturation, every address relative to a base that moves
 * one sample a tick. The changes for LOOM-8:
 *   - the send is mono: one decimator (Lin = Rin), two interpolators;
 *   - the resampling is the SPU's own 39-tap half-band FIR (psx-spx, "Reverb Buffer Resampling"):
 *     psxverb's table has every side tap negative and its interpolator's second phase all zeros, which
 *     leaves every other output sample silent;
 *   - the addresses scale by "size": x1 is psxverb's (a register = one sample), x4 the console's (the
 *     registers count 8-byte units: 4 samples; psx-spx, DuckStation); the IIR's "-1" stays one sample;
 *   - "decay" is psxverb's: the wall feedback 0.5x .. x1 (the knob's middle) .. 0.99 / |vWALL| (at most
 *     x10), held within +-0.995; "damp" closes vIIR (the reflections' low-pass); "tone" is the plate's
 *     tilt on the return;
 *   - the work area is the slot's reverb line, its mode's own length (efx_rv_ring: the mode's largest address at x4
 *     and two more, so no two addresses alias; the chaos echo's 1FFFh x 4 = 32764 the longest): the addresses wrap
 *     at it (spu_at);
 *   - the input and output volumes (vLIN, vRIN 8000h = -1, the output -1) are folded into one gain a
 *     mode (SPU_GAIN), which evens the modes' levels out.
 * A mode change (fx_set) clears the work area from the interrupt, a slice a block, the return silent
 * meanwhile. */

/* psx-spx's register order: dAPF1 dAPF2 vIIR vCOMB1 vCOMB2 vCOMB3 vCOMB4 vWALL | vAPF1 vAPF2 mLSAME mRSAME
 * mLCOMB1 mRCOMB1 mLCOMB2 mRCOMB2 | dLSAME dRSAME mLDIFF mRDIFF mLCOMB3 mRCOMB3 mLCOMB4 mRCOMB4 |
 * dLDIFF dRDIFF mLAPF1 mRAPF1 mLAPF2 mRAPF2 (vLIN vRIN: 8000h in all of them, left out) */
enum { R_DAPF1, R_DAPF2, R_VIIR, R_VCOMB1, R_VCOMB2, R_VCOMB3, R_VCOMB4, R_VWALL, R_VAPF1, R_VAPF2,
       R_MLSAME, R_MRSAME, R_MLCOMB1, R_MRCOMB1, R_MLCOMB2, R_MRCOMB2, R_DLSAME, R_DRSAME, R_MLDIFF, R_MRDIFF,
       R_MLCOMB3, R_MRCOMB3, R_MLCOMB4, R_MRCOMB4, R_DLDIFF, R_DRDIFF, R_MLAPF1, R_MRAPF1, R_MLAPF2, R_MRAPF2, NREG };
static const uint16_t SPU_REG[NSPU - 1][NREG] = {
    {0x007D, 0x005B, 0x6D80, 0x54B8, 0xBED0, 0x0000, 0x0000, 0xBA80, 0x5800, 0x5300, 0x04D6, 0x0333, 0x03F0, 0x0227,
     0x0374, 0x01EF, 0x0334, 0x01B5, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x01B4, 0x0136,
     0x00B8, 0x005C},                                                               /* room        26C0h bytes */
    {0x0033, 0x0025, 0x70F0, 0x4FA8, 0xBCE0, 0x4410, 0xC0F0, 0x9C00, 0x5280, 0x4EC0, 0x03E4, 0x031B, 0x03A4, 0x02AF,
     0x0372, 0x0266, 0x031C, 0x025D, 0x025C, 0x018E, 0x022F, 0x0135, 0x01D2, 0x00B7, 0x018F, 0x00B5, 0x00B4, 0x0080,
     0x004C, 0x0026},                                                               /* studio S    1F40h */
    {0x00B1, 0x007F, 0x70F0, 0x4FA8, 0xBCE0, 0x4510, 0xBEF0, 0xB4C0, 0x5280, 0x4EC0, 0x0904, 0x076B, 0x0824, 0x065F,
     0x07A2, 0x0616, 0x076C, 0x05ED, 0x05EC, 0x042E, 0x050F, 0x0305, 0x0462, 0x02B7, 0x042F, 0x0265, 0x0264, 0x01B2,
     0x0100, 0x0080},                                                               /* studio M    4840h */
    {0x00E3, 0x00A9, 0x6F60, 0x4FA8, 0xBCE0, 0x4510, 0xBEF0, 0xA680, 0x5680, 0x52C0, 0x0DFB, 0x0B58, 0x0D09, 0x0A3C,
     0x0BD9, 0x0973, 0x0B59, 0x08DA, 0x08D9, 0x05E9, 0x07EC, 0x04B0, 0x06EF, 0x03D2, 0x05EA, 0x031D, 0x031C, 0x0238,
     0x0154, 0x00AA},                                                               /* studio L    6FE0h */
    {0x01A5, 0x0139, 0x6000, 0x5000, 0x4C00, 0xB800, 0xBC00, 0xC000, 0x6000, 0x5C00, 0x15BA, 0x11BB, 0x14C2, 0x10BD,
     0x11BC, 0x0DC1, 0x11C0, 0x0DC3, 0x0DC0, 0x09C1, 0x0BC4, 0x07C1, 0x0A00, 0x06CD, 0x09C2, 0x05C1, 0x05C0, 0x041A,
     0x0274, 0x013A},                                                               /* hall        ADE0h */
    {0x0017, 0x0013, 0x70F0, 0x4FA8, 0xBCE0, 0x4510, 0xBEF0, 0x8500, 0x5F80, 0x54C0, 0x0371, 0x02AF, 0x02E5, 0x01DF,
     0x02B0, 0x01D7, 0x0358, 0x026A, 0x01D6, 0x011E, 0x012D, 0x00B1, 0x011F, 0x0059, 0x01A0, 0x00E3, 0x0058, 0x0040,
     0x0028, 0x0014},                                                               /* half echo   3C00h */
    {0x033D, 0x0231, 0x7E00, 0x5000, 0xB400, 0xB000, 0x4C00, 0xB000, 0x6000, 0x5400, 0x1ED6, 0x1A31, 0x1D14, 0x183B,
     0x1BC2, 0x16B2, 0x1A32, 0x15EF, 0x15EE, 0x1055, 0x1334, 0x0F2D, 0x11F6, 0x0C5D, 0x1056, 0x0AE1, 0x0AE0, 0x07A2,
     0x0464, 0x0232},                                                               /* space echo  F6C0h */
    {0x0001, 0x0001, 0x7FFF, 0x7FFF, 0x0000, 0x0000, 0x0000, 0x8100, 0x0000, 0x0000, 0x1FFF, 0x0FFF, 0x1005, 0x0005,
     0x0000, 0x0000, 0x1005, 0x0005, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x1004, 0x1002,
     0x0004, 0x0002},                                                               /* chaos echo / one echo (vWALL 0) */
};
static inline const uint16_t *spu_reg(int mode) { return SPU_REG[mode >= NSPU ? NSPU - 2 : mode - 1]; }
_Static_assert(0x1FFF * 4 + 1 < FX_RV_LEN, "the SPU modes at x4 do not fit FX_RV_LEN");
static int32_t spu_top(int mode)              /* the mode's largest address at x4 (efx_rv_ring) */
{
    const uint16_t *R = spu_reg(mode);
    int32_t m = 0;
    for (int i = R_MLSAME; i < NREG; i++)
        m = R[i] > m ? R[i] : m;
    return m * 4;
}
/* the return's level a mode (the output volume, EVOL, a game's choice on the console): each mode's tail near
 * the plate's on a phrase (tests/host/fx_render.c), so a change of mode does not jump; the half echo and
 * the chaos echo feed back hardest */
static const float SPU_GAIN[NSPU] = {1.6f, 0.65f, 1.0f, 1.03f, 1.0f, 0.39f, 0.93f, 0.54f, 1.36f};
#define SPU_CLEAR 2048                /* samples of the work area cleared a block after a mode change */

/* the SPU's 39-tap half-band FIR (psx-spx), Q15: the centre 4000h and the odd taps either side of it */
static const float SPU_HB[10] = {0x2806 / 32768.0f, -0x0B90 / 32768.0f, 0x0534 / 32768.0f, -0x0268 / 32768.0f,
                                 0x010A / 32768.0f, -0x0067 / 32768.0f, 0x0023 / 32768.0f, -0x000A / 32768.0f,
                                 0x0002 / 32768.0f, -0x0001 / 32768.0f};

typedef efx_spu_t spu_t;                      /* (efx.h: its states) */
_Static_assert(NREG == EFX_SPU_NREG, "efx.h EFX_SPU_NREG: the SPU's registers");

/* the registers at a size (x1 .. x4) and the volumes at decay / damp */
static void spu_derive(spu_t *s, int mode, float size, float decay, float damp)
{
    static const uint8_t AT[20] = {R_DLSAME, R_MLSAME, R_DRSAME, R_MRSAME, R_DRDIFF, R_MLDIFF, R_DLDIFF, R_MRDIFF,
                                   R_MLCOMB1, R_MLCOMB2, R_MLCOMB3, R_MLCOMB4, R_MRCOMB1, R_MRCOMB2, R_MRCOMB3, R_MRCOMB4,
                                   R_MLAPF1, R_MRAPF1, R_MLAPF2, R_MRAPF2};
    const uint16_t *R = spu_reg(mode);
    float w = mode >= NSPU ? 0.0f : (float)(int16_t)R[R_VWALL] * (1.0f / 32768.0f), aw = fm_fabsf(w), mx, sc;
    int16_t *t = s->at;
    int i;
    for (i = 0; i < (int)sizeof AT; i++) {       /* (spu_ticks' order; a reflection's last sample, an allpass's delay) */
#define AT_SIZE(r) (int16_t)((float)R[r] * size + 0.5f)
        const int16_t p = AT_SIZE(AT[i]);
        if (i < 8 && (i & 1))
            *t++ = (int16_t)(p - 1);
        if (i >= 16)
            *t++ = (int16_t)(p - AT_SIZE(i < 18 ? R_DAPF1 : R_DAPF2));
        *t++ = p;
#undef AT_SIZE
    }
    mx = aw > 1e-5f ? fm_clampf(0.99f / aw, 0.5f, 10.0f) : 1.0f;        /* psxverb's v2_update_decay */
    sc = decay <= 0.5f ? 0.5f + decay : 1.0f + (decay - 0.5f) * 2.0f * (mx - 1.0f);
    s->vwall = fm_clampf(w * sc, -0.995f, 0.995f);
    s->viir = (float)(int16_t)R[R_VIIR] * (1.0f / 32768.0f) * (1.0f - 0.85f * damp);
    s->vapf1 = (float)(int16_t)R[R_VAPF1] * (1.0f / 32768.0f);
    s->vapf2 = (float)(int16_t)R[R_VAPF2] * (1.0f / 32768.0f);
    for (i = 0; i < 4; i++)
        s->vcomb[i] = (float)(int16_t)R[R_VCOMB1 + i] * (1.0f / 32768.0f);
}

static void spu_reset(spu_t *s, int mode)
{
    uint8_t *z = (uint8_t *)s;
    for (int i = 0; i < (int)sizeof *s; i++)
        z[i] = 0;
    s->mode = (uint8_t)mode;
    s->clear = FX_RV_LEN;
    s->quiet = FX_RV_LEN * 2;
}

/* an address (base + off, both 0 .. n - 1) on a ring of n (lush's too) */
static inline uint32_t spu_at(uint32_t n, uint32_t base, int32_t off)
{
    uint32_t i = base + (uint32_t)off;
    return i >= n ? i - n : i;
}
static inline float spu_rd(const int16_t *w, uint32_t n, uint32_t base, int32_t off)
{
    return (float)w[spu_at(n, base, off)] * (1.0f / 32768.0f);
}
static inline int32_t spu_wr(int16_t *w, uint32_t n, uint32_t base, int32_t off, float v)
{
    int32_t k = (int32_t)(v * 32768.0f);
    k = k > 32767 ? 32767 : k < -32768 ? -32768 : k;
    w[spu_at(n, base, off)] = (int16_t)k;
    return k;
}

/* The work area's own steps, 1/32768, from the send's decimation to the return's level: a power of two, so every sum
 * and product comes out the same, to the bit */
static inline float spu_get(const int16_t *p) { return (float)*p; }
static inline int32_t spu_put(int16_t *p, float v)
{
    int32_t k = (int32_t)v;
    k = k > 32767 ? 32767 : k < -32768 ? -32768 : k;
    *p = (int16_t)k;
    return k;
}
/* the places again where one has come to the ring's end, or the ring has gone round: each lies on the ring as it is, from
 * its base, so a tick has nothing to look at till the next one does. (As the ring goes round none lies past its base: each
 * comes out below 0 or at it) */
static __attribute__((noinline)) void spu_wrap(spu_t *s, uint32_t n)
{
    const int32_t b = s->base >= n ? 0 : (int32_t)s->base;
    int32_t most = b;
    s->base = (uint32_t)b;
    for (int i = 0; i < EFX_SPU_NAT; i++) {
        int32_t p = b + s->at[i];
        p = p >= (int32_t)n ? p - (int32_t)n : p < 0 ? p + (int32_t)n : p;
        s->at[i] = (int16_t)(p - b);
        most = p > most ? p : most;
    }
    s->left = (int32_t)n - most;
}
/* nt ticks at 22.05 kHz: x the decimated send (vLIN applied); the two outputs, before the interpolators. Counts the frames
 * since anything but zeros was written or came in (any) */
static __attribute__((noinline)) void spu_ticks(spu_t *s, int16_t *w, uint32_t n, const float *x, float *lo, float *ro,
                                                int nt, int any)
{
    const float vw = s->vwall, vi = s->viir;
    int32_t quiet = s->quiet;
    while (nt > 0) {
        int16_t *p = w + s->base;
        int c = nt < s->left ? nt : s->left;
        nt -= c, s->left -= c, s->base += (uint32_t)c;
        for (; c > 0; c--, p++) {
            const int16_t *a = s->at;
            const float in = *x++;
            float l, r;
            int32_t wrote = any;
#define RD(i) spu_get(p + a[i])
#define WR(i, v) (wrote |= spu_put(p + a[i], (v)))
            for (int k = 0; k < 4; k++, a += 3) {        /* the reflections: the wall's, its own last, the write */
                const float iir = RD(1);
                WR(2, (in + RD(0) * vw - iir) * vi + iir);
            }
            l = s->vcomb[0] * RD(0) + s->vcomb[1] * RD(1) + s->vcomb[2] * RD(2) + s->vcomb[3] * RD(3);
            r = s->vcomb[0] * RD(4) + s->vcomb[1] * RD(5) + s->vcomb[2] * RD(6) + s->vcomb[3] * RD(7);
            a += 8;
            for (int k = 0; k < 2; k++, a += 4) {        /* the allpasses, a side after the other: the read, the write */
                const float v = k ? s->vapf2 : s->vapf1;
                float d = RD(0);
                l -= v * d;
                WR(1, l);
                l = l * v + d;
                d = RD(2);
                r -= v * d;
                WR(3, r);
                r = r * v + d;
            }
#undef RD
#undef WR
            *lo++ = l;
            *ro++ = r;
            quiet = wrote ? 0 : quiet + 2;
        }
        if (s->left == 0)
            spu_wrap(s, n);
    }
    s->quiet = quiet;
}

/* the decimator: the send's m frames in, a tick each second one: the 39 taps over the last 39 of them (a row: the 38
 * before these, then these), in the area's steps, less (vLIN = 8000h: -1): -32768 in the taps */
static __attribute__((noinline)) void spu_decimate(spu_t *s, const float *x, int m, float *o)
{
    const float *z = s->in + 20 - s->phase;   /* (the first tick's centre, 19 frames back) */
    int j;
    for (j = 0; j < m; j++)
        s->in[38 + j] = x[j];
#define TAP(k) (-32768.0f * SPU_HB[k]) * (z[-1 - 2 * (k)] + z[1 + 2 * (k)])
    for (j = (m + s->phase) >> 1; j > 0; j--, z += 2)
        *o++ = -16384.0f * z[0] + TAP(0) + TAP(1) + TAP(2) + TAP(3) + TAP(4) + TAP(5) + TAP(6) + TAP(7) + TAP(8) + TAP(9);
#undef TAP
    LOOP_X2
    for (j = 0; j < 38; j++)
        s->in[j] = s->in[m + j];
}
/* an interpolator: the zero-stuffed 22.05 kHz side through the same FIR, x2: one output is the side taps'
 * sum (between two inputs), the next the input 10 ticks back (the centre tap, 0.5 x 2) */
static inline float spu_mid(const float *z)
{
#define TAP(k) (2.0f * SPU_HB[k]) * (z[k] + z[-1 - (k)])
    return TAP(0) + TAP(1) + TAP(2) + TAP(3) + TAP(4) + TAP(5) + TAP(6) + TAP(7) + TAP(8) + TAP(9);
#undef TAP
}

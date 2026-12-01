/* SPDX-License-Identifier: MPL-2.0 */
/* A track's slice points (dsp/sample.h cuts_t): each edit against the samples page's (cuts_vec.mjs's list, when node
 * made it), what is refused and why, the rules for valid points, the sample's check and which points play.
 *   cuts_test [VECTORS] */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sample.h"

static int fails;
static void check(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "  ok " : "FAIL ", what);
    fails += !ok;
}
static uint32_t seed = 7;
static uint32_t rnd(uint32_t n) { seed = seed * 1103515245u + 12345u; return (seed >> 8) % n; }
static int f_at(const cuts_t *c, int k) { return k ? c->v[2 * k] | c->v[2 * k + 1] << 8 : 0; }
static void put(cuts_t *c, const int *f, int n)
{
    memset(c, 0xFF, sizeof *c);
    c->v[0] = (uint8_t)n;
    c->v[1] = 0x5A;
    for (int k = 1; k < n; k++) {
        c->v[2 * k] = (uint8_t)f[k];
        c->v[2 * k + 1] = (uint8_t)(f[k] >> 8);
    }
}
static int valid(const cuts_t *c, uint32_t n)
{
    smp_pts_t p = {c->v, c->v[0]};
    return cuts_valid(p, n);
}
/* the rules written again, in 64 bits */
static int ref_valid(const int *f, int cnt, uint32_t n)
{
    if (cnt < 2 || cnt > 32 || f[0])
        return 0;
    for (int k = 0; k < cnt; k++) {
        long long a = (long long)f[k] * n / 65536, b = k + 1 < cnt ? (long long)f[k + 1] * n / 65536 : (long long)n;
        if (b - a < 64)
            return 0;
    }
    return 1;
}
static int parse(char *s, int *f)
{
    int n = 0;
    for (char *t = strtok(s, " \n"); t; t = strtok(0, " \n"))
        if (*t != '-' && n < 33)
            f[n++] = atoi(t);
    return n;
}
static void vectors(const char *path)
{
    static char line[2048];
    FILE *fp = fopen(path, "r");
    int n = 0, bad = 0, done[4] = {0};
    while (fp && fgets(line, sizeof line, fp)) {
        char op[8], *b1 = strchr(line, '|'), *b2 = b1 ? strchr(b1 + 1, '|') : 0;
        int k, d, f[33], g[33], nf, ng, w, why, ok;
        unsigned len;
        cuts_t c;
        if (!b2 || sscanf(line, "%7s %d %d %u", op, &k, &d, &len) != 4) {
            bad++;
            continue;
        }
        *b1 = *b2 = 0;
        nf = parse(b1 + 1, f);
        ng = parse(b2 + 1, g);
        put(&c, f, nf);
        w = !strcmp(op, "add") ? CE_ADD : !strcmp(op, "remove") ? CE_REMOVE : !strcmp(op, "move") ? CE_MOVE : CE_START;
        if (w == CE_MOVE && !k)                  /* (the page's slice 1 stays at 0, a track's moves: below) */
            continue;
        why = cuts_edit(&c, w, k, d, len);
        ok = (why == CE_OK) == (ng > 0);
        if (ok && ng) {
            ok = c.v[0] == ng;
            for (int i = 0; ok && i < ng; i++)
                ok = f_at(&c, i) == g[i];
            for (int i = 2 * ng; ok && i < (int)sizeof c.v; i++)
                ok = c.v[i] == 0xFF;
            done[w - CE_ADD]++;
        }
        if (!ok && bad++ < 5)
            printf("    %s %d %d, %u samples: why %d, %d points (%d)\n", op, k, d, len, why, c.v[0], ng);
        n++;
    }
    if (fp)
        fclose(fp);
    printf("    %d edits: %d adds, %d removes, %d moves, %d even\n", n, done[0], done[1], done[2], done[3]);
    check("each edit is the samples page's, the bytes past the last start 0xFF", !bad && n > 10000 && done[0] > 500 &&
          done[1] > 500 && done[2] > 500 && done[3] > 20);
}

int main(int argc, char **argv)
{
    cuts_t c, was;
    int f[33], ok, seen = 0, inval = 0;
    if (argc > 1)
        vectors(argv[1]);
    /* valid: against the rules in 64 bits, near the least length of a slice */
    for (ok = 1, seed = 1; ok && seen + inval < 400000;) {
        uint32_t n = 128u + rnd(rnd(2) ? 2000u : 409473u), min = 64u * 65536u / n;
        int cnt = 2 + (int)rnd(31), r;
        f[0] = 0;
        for (int k = 1; k < cnt; k++)
            f[k] = f[k - 1] + (int)(min + rnd(3) - (rnd(40) == 0)) + (int)(rnd(2) ? rnd(65536u / (uint32_t)cnt) : 0u);
        if (f[cnt - 1] > 65535)
            continue;
        put(&c, f, cnt);
        r = ref_valid(f, cnt, n);
        ok = valid(&c, n) == r;
        seen += r;
        inval += !r;
    }
    printf("    %d valid, %d not\n", seen, inval);
    check("valid points are step 1's, 128 to 409,600 samples", ok && seen > 1000 && inval > 1000);
    {   /* a set valid for some sample is valid for the longest (what loading checks: project.c) */
        for (ok = 1, seed = 2, seen = 0; ok && seen < 100000;) {
            uint32_t n = 128u + rnd(409473u);
            f[0] = 0;
            f[1] = (int)(64u * 65536u / n) + (int)rnd(3);
            f[2] = f[1] + (int)(64u * 65536u / n) + (int)rnd(3);
            if (f[2] > 65535 || !ref_valid(f, 3, n))
                continue;
            put(&c, f, 3);
            ok = valid(&c, SMP_NMAX);
            seen++;
        }
        check("points some sample can use are kept at load", ok);
        f[1] = 10, f[2] = 40000;
        put(&c, f, 3);
        ok = !valid(&c, SMP_NMAX);
        f[1] = 11;
        put(&c, f, 3);
        check("and 10 of 65,536 apart none can (11 can)", ok && valid(&c, SMP_NMAX));
        c.v[0] = 1;
        ok = !valid(&c, SMP_NMAX);
        c.v[0] = 33;
        ok &= !valid(&c, SMP_NMAX);
        c.v[0] = 255;
        ok &= !valid(&c, SMP_NMAX);
        c.v[0] = 0;
        check("a count of 0, 1, 33 or 255 is not valid", ok && !valid(&c, SMP_NMAX));
    }
    {   /* random edits stay valid, from the shortest sample to the longest; an edit refused says why */
        static const uint32_t N[] = {128, 129, 256, 300, 2048, 2080, 65536, 200001, 409600};
        int why[8] = {0};
        for (ok = 1, seed = 3; ok && seed && why[CE_OK] < 60000;) {
            uint32_t n = N[rnd(9)];
            f[0] = 0, f[1] = 32768;
            put(&c, f, 2);
            for (int i = 0; ok && i < 200; i++) {
                int w = CE_ADD + (int)rnd(4), k = (int)rnd(34) - 1, d = (int)rnd(20001) - 10000, r;
                if (w == CE_START)
                    d = rnd(6) ? (int)rnd(40) : 8;
                was = c;
                r = cuts_edit(&c, w, k, d, n);
                why[r & 7]++;
                if (r != CE_OK)
                    c = was;
                ok = valid(&c, n) && c.v[0] >= 2 && c.v[0] <= 32;
                if (!ok)
                    printf("    edit %d %d %d on %u samples: %d, %d points\n", w, k, d, (unsigned)n, r, c.v[0]);
            }
        }
        printf("    ok %d, same %d, first %d, two %d, 32 %d, short %d\n", why[CE_OK], why[CE_SAME], why[CE_FIRST],
               why[CE_MIN], why[CE_MAX], why[CE_SHORT]);
        check("random edits leave valid points", ok && why[CE_SAME] && why[CE_FIRST] && why[CE_MIN] && why[CE_MAX] &&
              why[CE_SHORT]);
    }
    f[0] = 0, f[1] = 32768;
    put(&c, f, 2);
    check("slice 1 is not removed", cuts_edit(&c, CE_REMOVE, 0, 0, 4096) == CE_FIRST);
    {   /* slice 1's start: in the last slice's place, so with 31 slices at most */
        smp_pts_t p = {c.v, 2};
        static const uint8_t own[4] = {0, 0, 0, 0x80};
        const smp_pts_t sp = {own, 2};
        ok = smp_cut_at(p, 4096, 2, 0) == 0 && cuts_edit(&c, CE_MOVE, 0, 1600, 4096) == CE_OK;
        check("slice 1's start moves", ok && smp_cut_at(p, 4096, 2, 0) == 100 && smp_cut_at(p, 4096, 2, 1) == 2048 && valid(&c, 4096));
        ok = cuts_edit(&c, CE_MOVE, 1, -65536, 4096) == CE_OK && smp_cut_at(p, 4096, 2, 1) >= 164 && smp_cut_at(p, 4096, 2, 1) < 167;
        check("slice 2's stops at it", ok && valid(&c, 4096));
        put(&c, f, 2);
        ok = cuts_edit(&c, CE_MOVE, 0, 65536, 4096) == CE_OK && smp_cut_at(p, 4096, 2, 0) <= 1984 && smp_cut_at(p, 4096, 2, 0) > 1980;
        check("and it stops at slice 2's", ok && valid(&c, 4096) && cuts_edit(&c, CE_MOVE, 0, 9, 4096) == CE_SAME);
        c.v[62] = 0, c.v[63] = 0x80;
        check("one at slice 2's start or past it is not valid", !valid(&c, 4096));
        put(&c, f, 2);
        cuts_edit(&c, CE_MOVE, 0, 1600, 4096);
        ok = cuts_edit(&c, CE_ADD, 0, 0, 4096) == CE_OK && smp_cut_at(p, 4096, 3, 0) == 100;
        p.n = c.v[0];
        ok &= smp_cut_at(p, 4096, 3, 1) == 1074 && cuts_edit(&c, CE_REMOVE, 1, 0, 4096) == CE_OK;
        p.n = c.v[0];
        check("a split and a removal keep it", ok && smp_cut_at(p, 4096, 2, 0) == 100 && smp_cut_at(p, 4096, 2, 1) == 2048);
        ok = cuts_edit(&c, CE_MOVE, 0, -65536, 4096) == CE_OK && smp_cut_at(p, 4096, 2, 0) == 0 && c.v[62] == 0xFF && c.v[63] == 0xFF;
        check("back at 0 it leaves its place free", ok);
        ok = cuts_edit(&c, CE_START, 0, 31, 65536) == CE_OK && cuts_edit(&c, CE_MOVE, 0, 500, 65536) == CE_OK;
        was = c;
        ok &= cuts_edit(&c, CE_ADD, 5, 0, 65536) == CE_MAX && !memcmp(&c, &was, sizeof c);
        check("moved, 31 slices are the most: a 32nd changes nothing", ok);
        ok = cuts_edit(&c, CE_MOVE, 0, -500, 65536) == CE_OK && cuts_edit(&c, CE_ADD, 30, 0, 65536) == CE_OK && c.v[0] == 32;
        p.n = 32;
        check("back at 0, 32 again, and it is fixed", ok && smp_cut_at(p, 65536, 32, 0) == 0 &&
              cuts_edit(&c, CE_MOVE, 0, 500, 65536) == CE_FIRST);
        put(&c, f, 2);
        cuts_edit(&c, CE_MOVE, 0, 1600, 4096);
        ok = cuts_edit(&c, CE_START, 0, 8, 4096) == CE_OK;
        p.n = 8;
        check("START FROM puts it at 0", ok && smp_cut_at(p, 4096, 8, 0) == 0);
        check("a sample's own is 0", smp_cut_at(sp, 4096, 2, 0) == 0 && cuts_valid(sp, 4096));
    }
    put(&c, f, 2);
    check("of two slices none is removed", cuts_edit(&c, CE_REMOVE, 1, 0, 4096) == CE_MIN);
    ok = cuts_edit(&c, CE_START, 0, 32, 4096) == CE_OK && c.v[0] == 32;
    check("32 slices is the most", ok && cuts_edit(&c, CE_ADD, 3, 0, 4096) == CE_MAX);
    put(&c, f, 2);
    ok = cuts_edit(&c, CE_ADD, 0, 0, 254) == CE_SHORT;
    put(&c, f, 2);
    check("a slice of 127 samples is too short to split, 128 is not", ok && cuts_edit(&c, CE_ADD, 0, 0, 256) == CE_OK &&
          c.v[0] == 3 && f_at(&c, 1) == 16384);
    put(&c, f, 2);
    ok = cuts_edit(&c, CE_MOVE, 1, 100000, 4096) == CE_OK && f_at(&c, 1) == 65536 - 1040;
    check("a move stops at its neighbor, and there it stays (the same)", ok && cuts_edit(&c, CE_MOVE, 1, 1, 4096) == CE_SAME);
    put(&c, f, 2);                               /* (its point at 32768; the ends 1040 from each side) */
    ok = cuts_edit(&c, CE_MOVE, 1, INT_MAX, 4096) == CE_OK && f_at(&c, 1) == 65536 - 1040;
    ok &= cuts_edit(&c, CE_MOVE, 1, INT_MAX, 4096) == CE_SAME;
    ok &= cuts_edit(&c, CE_MOVE, 1, INT_MIN, 4096) == CE_OK && f_at(&c, 1) == 1040;
    check("a move by the largest and the smallest int stops at its neighbors", ok &&
          cuts_edit(&c, CE_MOVE, 1, INT_MIN, 4096) == CE_SAME);
    {   /* where a point lands, without 64-bit multiplies */
        for (ok = 1, seed = 4, seen = 0; ok && seen < 200000; seen++) {
            uint32_t n = 128u + rnd(409473u);
            smp_pts_t p = {c.v, 3};
            f[0] = 0, f[1] = (int)rnd(65536), f[2] = (int)rnd(65536);
            put(&c, f, 3);
            ok = smp_cut_at(p, n, 3, 0) == 0 && smp_cut_at(p, n, 3, 1) == (uint32_t)((uint64_t)f[1] * n >> 16) &&
                 smp_cut_at(p, n, 3, 2) == (uint32_t)((uint64_t)f[2] * n >> 16) && smp_cut_at(p, n, 3, 3) == n;
        }
        check("slice 1 starts at 0 whatever its two bytes hold, the others at floor(f * n / 65536), the end n", ok);
    }
    {   /* the sample's check: each of its five parts, nothing else */
        smp_t a, b;
        uint8_t h;
        memset(&a, 0, sizeof a);
        strcpy(a.name, "classic");
        a.n = 40000, a.rate = 22050, a.root = 53, a.bars = 1;
        h = smp_check(&a);
        check("the sample's check never changes (projects hold it)", h == smp_check(&a) && h == 0x20);
        memset(&b, 0xA5, sizeof b);
        strcpy(b.name, "classic");
        b.n = 40000, b.rate = 22050, b.root = 53, b.bars = 1;
        check("no pointer, loop, padding or byte after the name's end counts", smp_check(&b) == h);
        b.n++;
        ok = smp_check(&b) != h, b.n--;
        b.n ^= 0x10000u;
        ok &= smp_check(&b) != h, b.n ^= 0x10000u;
        b.rate = 22051;
        ok &= smp_check(&b) != h, b.rate = 22050 + 256;
        ok &= smp_check(&b) != h, b.rate = 22050;
        b.root++;
        ok &= smp_check(&b) != h, b.root--;
        b.bars++;
        ok &= smp_check(&b) != h, b.bars--;
        b.name[3]++;
        check("its name, length, rate, root and bars each do", ok && smp_check(&b) != h);
        /* which points play: each way the track's can fail, then the sample's or none */
        f[0] = 0, f[1] = 20000, f[2] = 50000;
        put(&c, f, 3);
        a.ncut = 5;
        c.v[1] = h;
        ok = smp_from(&a, c.v) == CUTS_TRK;
        c.v[1]++;
        ok &= smp_from(&a, c.v) == CUTS_SMP;
        a.ncut = 0;
        ok &= smp_from(&a, c.v) == CUTS_EVEN && smp_from(&a, 0) == CUTS_EVEN;
        c.v[1] = h;
        c.v[0] = 33;
        ok &= smp_from(&a, c.v) == CUTS_EVEN;
        c.v[0] = 3;
        a.ncut = 2;
        ok &= smp_from(&a, c.v) == CUTS_TRK && smp_from(&a, 0) == CUTS_SMP;
        check("the track's points play when the check matches, then the sample's, then none", ok);
        a.n = 160;                               /* (another sample with the same check by chance, too short) */
        c.v[1] = smp_check(&a);
        check("and only when they are valid for the sample", smp_from(&a, c.v) == CUTS_SMP);
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

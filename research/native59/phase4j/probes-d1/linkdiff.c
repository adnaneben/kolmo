// SPDX-License-Identifier: Apache-2.0
/* CLAUDE 2026-12-24 (lane D1): THE LINK DIFFERENTIAL (plan/ROUND6.md, lane D1, proof 1).
 *
 * This file includes inverse.c (so it replaces inverse.c in a build) with INV_WALK set to stop before the walk when
 * asked, and defines probe_dec_links(), which frame.c calls instead of pjm_dec_links() when compiled with
 * -Dpjm_dec_links=probe_dec_links. For every block the frame decodes through the links:
 *   1. the column is decoded independently by pjm_dec_t() (one thread) and the links by the real pjm_dec_links();
 *      their verdicts must be equal (corrupt streams included);
 *   2. if both accept: the links' scratch, after b4_inverse_links()'s preparation (stopped before its walk), must
 *      equal byte for byte the scratch b4_inverse() builds from the column with histogram() + links() (n <=
 *      INV_COMPACT_MIN) or hist_c() + prefix + fill_c() (compact), stopped before its walk; the same primary row; and
 *      the counts K->cnt must equal the column's histogram. Plain links without the starts (Jobs.lf: the walk adds
 *      starts[c] at each step, visit() mode 4) get starts[c] << 8 added here first, from the stopped walk's starts:
 *      mode 4's next row starts[c] + occ + 1 is then what modes 0 and 1 compute from the compared entries.
 * The block then goes on as in the real decoder. Totals are printed at exit (stderr: "LINKDIFF ...").
 *
 * With -DLINKDIFF_MAIN it is also a program (with model/pjm.c, krans.c, par.c) that makes boundary columns, encodes
 * them with pjm_enc_preset() and runs the same check for many primary rows:
 *   linkdiff [quick]   sizes around MW_MIN, 2^24, INV_COMPACT_MIN = 32 MiB, blocks of 2^16 rows; a byte with more than
 *                      2^24 rows; primaries 1, 2, n/2, n - 1, n and next to the 2^16 rulers; presets lite and fast
 *                      (all four on the small sizes). quick: the sizes up to 2^21 + 1 only. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int probe_stop; /* 1: INV_WALK returns before the walk */
static int probe_lf;   /* the stopped walk's Jobs.lf, and its starts */
static uint32_t probe_starts[256];
#define INV_WALK(j, t) \
    (probe_stop ? (probe_lf = (j)->lf, memcpy(probe_starts, (j)->starts, sizeof probe_starts), 0) : run_walk((j), (t)))
#include "../inverse.c"
#include "model/pjm.h"

static unsigned long long ld_blocks, ld_same, ld_diff, ld_verdict, ld_rejected, ld_plain, ld_compact, ld_wide, ld_lf;
static void ld_report(void) {
    fprintf(stderr, "LINKDIFF blocks %llu same %llu DIFFER %llu verdict-mismatch %llu both-rejected %llu plain %llu "
                    "compact %llu wide %llu startless %llu\n",
            ld_blocks, ld_same, ld_diff, ld_verdict, ld_rejected, ld_plain, ld_compact, ld_wide, ld_lf);
}
int probe_dec_links(const unsigned char *in, size_t z, size_t n, PjmLinks *K);
int probe_dec_links(const unsigned char *in, size_t z, size_t n, PjmLinks *K) {
    static int reg;
    if (!reg) { reg = 1; atexit(ld_report); }
    ld_blocks++;
    unsigned char *col = malloc(n ? n : 1);
    const int r0 = col ? pjm_dec_t(in, z, col, n, 1) : -1;
    const int r1 = pjm_dec_links(in, z, n, K);
    if (!col || (r0 != 0) != (r1 != 0)) {
        ld_verdict++;
        fprintf(stderr, "LINKDIFF verdict n %zu z %zu pjm_dec_t %d pjm_dec_links %d\n", n, z, r0, r1);
        free(col);
        return r1;
    }
    if (r1) { ld_rejected++; free(col); return r1; }
    int bad = 0;
    uint32_t h[256] = {0};
    for (size_t i = 0; i < n; i++) h[col[i]]++;
    if (memcmp(h, K->cnt, sizeof h)) bad = 1;
    const size_t S = b4_inverse_scratch((int)n);
    uint8_t *fz = malloc(S), *rf = malloc(S), *o1 = malloc(n + 1), *o2 = malloc(n + 1);
    if (!fz || !rf || !o1 || !o2) { fprintf(stderr, "LINKDIFF no memory\n"); exit(2); }
    memcpy(fz, K->pk ? (const void *)K->chk : (const void *)K->map, S);
    memset(rf, 0xA5, S); /* bytes the build does not write would show */
    const int32_t rows[1] = {(int32_t)K->primary};
    int wide = 0;
    for (int c = 0; c < 256; c++) if (h[c] > MOD) wide = 1;
    probe_stop = 1;
    probe_lf = 0;
    const int a1 = b4_inverse_links(o1, (int32_t *)(void *)fz, (int)n, (int)n, rows, 1, K->cnt);
    const int lf = probe_lf; /* b4_inverse() below sets probe_lf again (to 0) */
    uint32_t st[256];
    memcpy(st, probe_starts, sizeof st);
    const int a2 = b4_inverse(col, o2, (int32_t *)(void *)rf, (int)n, (int)n, rows, 1);
    probe_stop = 0;
    if (a1 != a2) bad = 1;
    if (lf) { /* links without the starts: add them as modes 0 and 1 read them */
        if (K->pk || wide) bad = 1;
        uint32_t *m = (uint32_t *)(void *)fz;
        for (size_t r = 0; r <= n; r++) m[r] += st[m[r] & 255] << 8;
        ld_lf++;
    }
    /* the wide fallback writes the column into o1 and builds with b4_inverse(): compare it too */
    if (!K->pk && wide && memcmp(o1, col, n)) bad = 1;
    /* the plain build leaves the bytes of no row untouched; the compact build writes chk, rows 0..n+1 and the slack */
    size_t used = S;
    if (memcmp(fz, rf, used)) {
        size_t i = 0;
        while (i < used && fz[i] == rf[i]) i++;
        fprintf(stderr, "LINKDIFF differ n %zu p %u %s at byte %zu of %zu: %02x %02x\n", n, K->primary,
                K->pk ? "compact" : "plain", i, used, fz[i], rf[i]);
        bad = 1;
    }
    if (K->pk) ld_compact++; else if (wide) ld_wide++; else ld_plain++;
    if (bad) ld_diff++; else ld_same++;
    free(fz); free(rf); free(o1); free(o2); free(col);
    return r1;
}

#ifdef LINKDIFF_MAIN
/* xorshift64* (Vigna, "An experimental exploration of Marsaglia's xorshift generators, scrambled", 2016) */
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd(void) { rs ^= rs >> 12; rs ^= rs << 25; rs ^= rs >> 27; return rs * 2685821657736338717ull; }
/* kind 0: runs of geometric length over a skewed alphabet (BWT-like); 1: uniform bytes; 2: one byte everywhere but
 * every 1000th position (a byte with more than 2^24 rows once n > 2^24 + 2^24 / 1000) */
static void gen(uint8_t *x, size_t n, int kind) {
    size_t i = 0;
    while (i < n) {
        if (kind == 1) { x[i++] = (uint8_t)rnd(); continue; }
        if (kind == 2) { x[i] = i % 1000 == 999 ? (uint8_t)(rnd() % 7) : 'A'; i++; continue; }
        const uint64_t v = rnd();
        uint8_t c = (uint8_t)((v & 0xFF) % ((v >> 8) & 1 ? 4 : 40));
        size_t L = 1;
        while (L < 64 && (rnd() & 3)) L++;
        for (size_t k = 0; k < L && i < n; k++) x[i++] = c;
    }
}
static int one(const uint8_t *x, size_t n, int preset, const uint32_t *prim, int np) {
    const size_t cap = pjm_bound(n);
    unsigned char *z = malloc(cap);
    if (!z) return -1;
    const size_t zl = pjm_enc_preset(x, n, z, cap, preset);
    if (!zl) { fprintf(stderr, "encode failed n %zu\n", n); free(z); return -1; }
    const size_t S = b4_inverse_scratch((int)n);
    uint8_t *s = malloc(S);
    PjmLinks K;
    for (int i = 0; i < np; i++) {
        if (prim[i] < 1 || prim[i] > n) continue;
        memset(&K, 0, sizeof K);
        memset(s, 0x5A, S);
        K.primary = prim[i];
        if (n > INV_COMPACT_MIN) {
            K.chk = (uint32_t *)(void *)s;
            K.pk = s + b4_inverse_chk_bytes((int)n);
            K.nblk = (uint32_t)(((n + 1) >> 16) + 1);
        } else K.map = (uint32_t *)(void *)s;
        if (probe_dec_links(z, zl, n, &K)) { fprintf(stderr, "rejected n %zu\n", n); return -1; }
    }
    /* a damaged stream: same verdict (the counts may differ; only the verdict is compared) */
    if (zl > 16) {
        z[zl / 2] ^= 0x40;
        memset(&K, 0, sizeof K);
        K.primary = 1;
        if (n > INV_COMPACT_MIN) {
            K.chk = (uint32_t *)(void *)s;
            K.pk = s + b4_inverse_chk_bytes((int)n);
            K.nblk = (uint32_t)(((n + 1) >> 16) + 1);
        } else K.map = (uint32_t *)(void *)s;
        (void)probe_dec_links(z, zl, n, &K);
    }
    free(s);
    free(z);
    return 0;
}
int main(int argc, char **argv) {
    const int quick = argc > 1 && !strcmp(argv[1], "quick");
    const size_t M = (size_t)1 << 21, H = (size_t)1 << 24, C = (size_t)INV_COMPACT_MIN;
    size_t sizes[64];
    int ns = 0;
    const size_t small[] = {1, 2, 3, 4, 5, 7, 100, 4095, 4096, 4097, 65535, 65536, 65537, 131071, 131072, 131073,
                            300000};
    for (size_t i = 0; i < sizeof small / sizeof *small; i++) sizes[ns++] = small[i];
    sizes[ns++] = M - 1; sizes[ns++] = M; sizes[ns++] = M + 1;
    if (!quick) {
        sizes[ns++] = H - 1; sizes[ns++] = H; sizes[ns++] = H + 1;
        sizes[ns++] = H + H / 3;
        sizes[ns++] = C - 1; sizes[ns++] = C; sizes[ns++] = C + 1;
        sizes[ns++] = C + 65536 + 3;
        sizes[ns++] = C + C / 4;
    }
    uint8_t *x = malloc(C + C / 4 + 16);
    if (!x) return 2;
    int fails = 0;
    for (int si = 0; si < ns; si++) {
        const size_t n = sizes[si];
        uint32_t prim[16];
        int np = 0;
        const uint32_t cand[] = {1, 2, (uint32_t)(n / 2), (uint32_t)(n - 1), (uint32_t)n, 65535, 65536, 65537,
                                 131072, (uint32_t)(n - 65536)};
        for (size_t i = 0; i < sizeof cand / sizeof *cand; i++) if (cand[i] >= 1 && cand[i] <= n) prim[np++] = cand[i];
        for (int kind = 0; kind < 3; kind++) {
            if (kind == 1 && n > H + 1 && n != C + 1) continue; /* uniform: the boundary sizes only */
            gen(x, n, kind);
            const int big = n > M + 1;
            for (int preset = 0; preset < 4; preset++) {
                if (big && preset != PJM_LITE && preset != PJM_FAST) continue;
                if (one(x, n, preset, prim, np)) fails++;
            }
        }
        fprintf(stderr, "linkdiff n %zu done\n", n);
    }
    free(x);
    fprintf(stderr, "linkdiff fails %d\n", fails);
    return fails || ld_diff || ld_verdict ? 1 : 0;
}
#endif

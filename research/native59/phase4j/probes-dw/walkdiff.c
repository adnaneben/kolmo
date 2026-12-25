// SPDX-License-Identifier: Apache-2.0
/* CLAUDE 2026-12-25 (lane DW): new file, test only, not codec code. THE WALK DIFFERENTIAL of lane DW (plan/ROUND7.md
 * lane DW, proof "walk differential"): this tree's inverse.c (lane DW's walk) against the base's (claude/p4j-r6fix
 * b56dd3a4, compiled with every public name prefixed old_, see build.sh walkdiff), on lane D1's boundary columns
 * (probes-d1/linkdiff.c's sizes, kinds and primary rows, re-typed here):
 *   sizes 1 .. 300000, around MW_MIN = 2^21, around 2^24, around INV_COMPACT_MIN = 32 MiB, 32 MiB + 2^16 + 3 and 40 MiB;
 *   kinds 0 (runs over a skewed alphabet), 1 (uniform bytes, the boundary sizes only above 2^24 + 1) and 2 (one byte
 *   everywhere but every 1000th position: a byte of more than 2^24 rows, the wide mode, above 2^24 + 16,777);
 *   primary rows: the forward transform's own (valid) and 1, 2, n/2, n - 1, n, 65535, 65536, 65537, 131072, n - 65536
 *   (with the same column these are mostly NOT single cycles: both must refuse, or both accept with the same bytes);
 *   damaged columns: 1-3 bit flips in the valid column with its primary.
 * Two paths per case, each at one thread (lane DW's walk) and, for the valid primary, at four:
 *   col    b4_inverse(column) (modes 0, 1, 2, 3 by size and kind);
 *   links  pjm_enc_preset(column, lite) once, then pjm_dec_links() into the scratch and b4_inverse_links() (lane D1's
 *          fused path: plain links without the starts, and the compact links above 32 MiB), decoded once per side.
 * Pass: every pair has the same return value and, when both accept, the same bytes; the valid primary is accepted
 * and gives the text. One line per case on stdout; totals and "WALKDIFF PASS" / "WALKDIFF FAIL" at the end.
 *   walkdiff [quick]   quick: sizes up to 2^21 + 1 (the ASan and test-scale builds) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "inverse.h"
#include "transform.h"
#include "model/pjm.h"
size_t old_b4_inverse_scratch(int n);
size_t old_b4_inverse_chk_bytes(int n);
int old_b4_inverse(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
int old_b4_inverse_links(uint8_t *, int32_t *, int, int, const int32_t *, int, const uint32_t cnt[256]);

/* xorshift64* (Vigna, "An experimental exploration of Marsaglia's xorshift generators, scrambled", 2016) */
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd(void) { rs ^= rs >> 12; rs ^= rs << 25; rs ^= rs >> 27; return rs * 2685821657736338717ull; }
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
static void *xm(size_t b) { void *p = malloc(b ? b : 1); if (!p) { fprintf(stderr, "out of memory\n"); exit(2); } return p; }
static long cases, accepted, refused, fails;
static void verdict(const char *what, size_t n, int kind, uint32_t p, int t, int rb, int rn, const uint8_t *ob,
                    const uint8_t *on, const uint8_t *x, int valid) {
    int bad = (rb != 0) != (rn != 0) || (rb == 0 && rn == 0 && memcmp(ob, on, n));
    if (valid && (rn != 0 || memcmp(on, x, n))) bad = 1;
    cases++;
    if (rn == 0) accepted++; else refused++;
    if (bad) fails++;
    if (bad || valid) printf("%s %s n=%zu kind=%d p=%u t=%d base=%d new=%d\n", bad ? "FAIL" : "ok", what, n, kind, p, t, rb, rn);
}
static void setk(PjmLinks *K, uint8_t *s, size_t n, uint32_t p, int old) {
    memset(K, 0, sizeof *K);
    K->primary = p;
    if (n > INV_COMPACT_MIN) {
        K->chk = (uint32_t *)(void *)s;
        K->pk = s + (old ? old_b4_inverse_chk_bytes((int)n) : b4_inverse_chk_bytes((int)n));
        K->nblk = (uint32_t)(((n + 1) >> 16) + 1);
    } else K->map = (uint32_t *)(void *)s;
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
        sizes[ns++] = H - 1; sizes[ns++] = H; sizes[ns++] = H + 1; sizes[ns++] = H + H / 3;
        sizes[ns++] = C - 1; sizes[ns++] = C; sizes[ns++] = C + 1; sizes[ns++] = C + 65536 + 3; sizes[ns++] = C + C / 4;
    }
    const size_t NX = sizes[ns - 1];
    uint8_t *x = xm(NX), *col = xm(NX), *dmg = xm(NX), *ob = xm(NX), *on = xm(NX);
    if (old_b4_inverse_scratch((int)NX) != b4_inverse_scratch((int)NX)) { printf("scratch sizes differ\n"); return 1; }
    for (int si = 0; si < ns; si++) {
        const size_t n = sizes[si];
        const size_t S = b4_inverse_scratch((int)n);
        if (S != old_b4_inverse_scratch((int)n)) { printf("FAIL scratch n=%zu\n", n); fails++; continue; }
        int32_t *a = xm(4 * (n + 1) > S ? 4 * (n + 1) : S);
        uint32_t prim[16];
        int np = 0;
        const uint32_t cand[] = {1, 2, (uint32_t)(n / 2), (uint32_t)(n - 1), (uint32_t)n, 65535, 65536, 65537,
                                 131072, (uint32_t)(n - 65536)};
        for (int kind = 0; kind < 3; kind++) {
            if (kind == 1 && n > H + 1 && n != C + 1) continue; /* uniform: the boundary sizes only (as lane D1) */
            gen(x, n, kind);
            int32_t rows[1];
            if (b4_forward_col(x, a, (int)n, (int)n, rows, 1)) { printf("FAIL forward n=%zu\n", n); fails++; continue; }
            memcpy(col, a, n);
            const uint32_t p0 = (uint32_t)rows[0];
            np = 0;
            prim[np++] = p0;
            for (size_t i = 0; i < sizeof cand / sizeof *cand; i++) {
                int dup = cand[i] < 1 || cand[i] > n;
                for (int k = 0; k < np && !dup; k++) dup = prim[k] == cand[i];
                if (!dup) prim[np++] = cand[i];
            }
            /* col: b4_inverse() */
            for (int i = 0; i < np; i++) {
                rows[0] = (int32_t)prim[i];
                for (int t = 1; t <= (i == 0 ? 4 : 1); t += 3) {
                    const int rb = old_b4_inverse(col, ob, a, (int)n, (int)n, rows, t);
                    const int rn = b4_inverse(col, on, a, (int)n, (int)n, rows, t);
                    verdict("col", n, kind, prim[i], t, rb, rn, ob, on, x, i == 0);
                }
            }
            /* damaged columns, the valid primary */
            for (int d = 0; d < 6 && n > 1; d++) {
                memcpy(dmg, col, n);
                const int flips = 1 + d % 3;
                for (int f = 0; f < flips; f++) { const uint64_t v = rnd(); dmg[v % n] ^= (uint8_t)(1u << ((v >> 40) & 7)); }
                rows[0] = (int32_t)p0;
                const int rb = old_b4_inverse(dmg, ob, a, (int)n, (int)n, rows, 1);
                const int rn = b4_inverse(dmg, on, a, (int)n, (int)n, rows, 1);
                verdict("dmg", n, kind, p0, 1, rb, rn, ob, on, x, 0);
            }
            /* links: pjm_dec_links() + b4_inverse_links() */
            if (n >= 2) {
                const size_t cap = pjm_bound(n);
                unsigned char *z = xm(cap);
                const size_t zl = pjm_enc_preset(col, n, z, cap, PJM_LITE);
                if (!zl) { printf("FAIL encode n=%zu\n", n); fails++; free(z); continue; }
                for (int i = 0; i < np; i++) {
                    PjmLinks K;
                    rows[0] = (int32_t)prim[i];
                    memset(a, 0x5A, S);
                    setk(&K, (uint8_t *)a, n, prim[i], 1);
                    if (pjm_dec_links(z, zl, n, &K)) { printf("FAIL dec_links n=%zu\n", n); fails++; continue; }
                    const int rb = old_b4_inverse_links(ob, a, (int)n, (int)n, rows, 1, K.cnt);
                    memset(a, 0x5A, S);
                    setk(&K, (uint8_t *)a, n, prim[i], 0);
                    if (pjm_dec_links(z, zl, n, &K)) { printf("FAIL dec_links n=%zu\n", n); fails++; continue; }
                    const int rn = b4_inverse_links(on, a, (int)n, (int)n, rows, 1, K.cnt);
                    verdict("links", n, kind, prim[i], 1, rb, rn, ob, on, x, i == 0);
                }
                free(z);
            }
        }
        free(a);
        printf("size n=%zu done: cases %ld accepted %ld refused %ld fails %ld\n", n, cases, accepted, refused, fails);
        fflush(stdout);
    }
    printf("WALKDIFF %s cases %ld accepted %ld refused %ld fails %ld\n", fails ? "FAIL" : "PASS", cases, accepted, refused, fails);
    return fails ? 1 : 0;
}

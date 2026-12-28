/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-26 (lane BF): new file, test only, not codec code. The counted entry b4_forward_col_counted() of this
 * sort.c against the base sorter (claude/p4j-r7c's sort.c, entry points renamed v0_*: build with probes-bf/build.sh
 * vab_bf / vab_bf_san):
 *   - the column (first n bytes of a) and the 16 sampled rows equal v0_b4_forward_col()'s, at every thread count;
 *   - when the entry reports the counts complete, cnt[k][c] equals a plain count of the column for every k < K, c
 *     (segment k = column[n*k/K .. n*(k+1)/K), its first byte heading a run: pjm.c choose_depths()'s w[]);
 *   - at one thread the counts are always complete (n >= 4K); every K = 1..8 the entry accepts is tried, not only
 *     pjm_segments(n), so that segment starts fall on and around the primary slot on small inputs.
 * Generated inputs (seeded): random bytes over alphabets of 1, 2, 3, 4, 16 and 256 symbols, runs of random lengths,
 * periodic strings, Fibonacci words, text-like mixes, lengths 1 to 300,000; then every FILE given on the command line
 * (its first min(size, 32 MiB) bytes) with K = pjm_segments(n). Thread counts: $VAB_THREADS (default "1 2 3 4 8 16").
 *   vab_bf [quick] [FILE...]       exit 0 and "VAB_BF PASS checks" when everything matches */
#include "transform.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int v0_b4_forward_col(const uint8_t *, int32_t *, int, int, int32_t *, int);
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 11); }
static int thr[16], nthr;
static long checks, counted;
static int check(const uint8_t *x, int n, int K, int32_t *A, int32_t *B, uint8_t *c0, const char *what) {
    int32_t R0[64], R[64];
    int step = (n + 15) / 16;
    static uint32_t cnt[8][256], ref[8][256];
    memset(R0, 0, sizeof R0);
    if (v0_b4_forward_col(x, B, n, step, R0, 1)) { printf("BASE FAILED %s n=%d\n", what, n); return 1; }
    memcpy(c0, B, (size_t)n);
    memset(ref, 0, sizeof ref);
    for (int k = 0; k < K; k++) {
        size_t lo = (size_t)((uint64_t)n * k / K), hi = (size_t)((uint64_t)n * (k + 1) / K);
        for (size_t i = lo; i < hi; i++) ref[k][c0[i]] += i == lo || c0[i] != c0[i - 1];
    }
    for (int ti = 0; ti < nthr; ti++) {
        int ok = -1;
        memset(R, 0, sizeof R);
        memset(cnt, 0xA5, sizeof cnt);
        int rc = b4_forward_col_counted(x, A, n, step, R, thr[ti], cnt, K, &ok);
        int rows = n < 2 ? 1 : (n + step - 1) / step;
        if (rc || memcmp(A, c0, (size_t)n) || memcmp(R, R0, (size_t)rows * sizeof *R)) {
            printf("COLUMN OR ROWS DIFFER %s n=%d K=%d T=%d rc=%d\n", what, n, K, thr[ti], rc); return 1;
        }
        if (thr[ti] == 1 && n >= 2 && n >= 4 * K && ok != 1) { printf("NOT COUNTED %s n=%d K=%d T=1\n", what, n, K); return 1; }
        if (ok == 1) {
            counted++;
            if (memcmp(cnt, ref, (size_t)K * sizeof cnt[0])) {
                printf("COUNTS DIFFER %s n=%d K=%d T=%d\n", what, n, K, thr[ti]); return 1;
            }
        }
        checks++;
    }
    return 0;
}
static void gen(uint8_t *x, int n, int kind) {
    switch (kind) {
    case 0: case 1: case 2: case 3: case 4: case 5: { /* random over 1, 2, 3, 4, 16, 256 symbols */
        static const int al[6] = {1, 2, 3, 4, 16, 256};
        for (int i = 0; i < n; i++) x[i] = (uint8_t)(rnd() % (uint32_t)al[kind]);
        break; }
    case 6: { /* runs of random lengths (1 to 2^(1..12)) over 4 symbols */
        int i = 0;
        while (i < n) { int c = (int)(rnd() & 3), L = 1 + (int)(rnd() % (1u << (1 + rnd() % 12))); while (L-- && i < n) x[i++] = (uint8_t)c; }
        break; }
    case 7: { /* periodic with period 1 to 64, a few errors */
        int p = 1 + (int)(rnd() % 64);
        for (int i = 0; i < n; i++) x[i] = i < p ? (uint8_t)(rnd() & 7) : x[i - p];
        for (int e = (int)(rnd() % 4); e-- && n;) x[rnd() % (uint32_t)n] ^= 1;
        break; }
    case 8: { /* Fibonacci word over {a, b}: position i is 'a' iff floor((i+2)/phi) - floor((i+1)/phi) == 1 */
        double phi = 1.6180339887498949;
        for (int i = 0; i < n; i++) x[i] = (int)((i + 2) / phi) - (int)((i + 1) / phi) ? 'a' : 'b';
        break; }
    default: { /* text-like: words from an 8-word list, spaces, newlines */
        static const char *w[8] = {"the", "of", "induced", "sorting", "suffix", "array", "run", "heads"};
        int i = 0;
        while (i < n) { const char *s = w[rnd() % 8]; while (*s && i < n) x[i++] = (uint8_t)*s++; if (i < n) x[i++] = rnd() % 9 ? ' ' : '\n'; }
        break; }
    }
}
int main(int argc, char **argv) {
    int quick = argc > 1 && !strcmp(argv[1], "quick"), arg = 1 + quick;
    const char *e = getenv("VAB_THREADS");
    char buf[256];
    snprintf(buf, sizeof buf, "%s", e ? e : "1 2 3 4 8 16");
    for (char *t = strtok(buf, " "); t && nthr < 16; t = strtok(NULL, " ")) thr[nthr++] = atoi(t);
    size_t cap = (size_t)32 << 20;
    int32_t *A = malloc(cap * 4), *B = malloc(cap * 4);
    uint8_t *x = malloc(cap), *c0 = malloc(cap);
    if (!A || !B || !x || !c0) return 2;
    static const int sizes[] = {1, 2, 3, 4, 5, 7, 8, 15, 16, 31, 32, 33, 63, 64, 100, 255, 256, 1000, 4095, 4096, 65536,
                                100000, 262143, 262144, 300000};
    int ns = (int)(sizeof sizes / sizeof *sizes);
    int reps = quick ? 2 : 6;
    char what[64];
    for (int r = 0; r < reps; r++)
        for (int kind = 0; kind < 10; kind++)
            for (int si = 0; si < ns; si++) {
                int n = sizes[si] + (r ? (int)(rnd() % 17) : 0);
                gen(x, n, kind);
                for (int K = 1; K <= 8; K++) {
                    if (n < 4 * K && K > 1) break;
                    snprintf(what, sizeof what, "gen kind=%d rep=%d", kind, r);
                    if (check(x, n, K, A, B, c0, what)) return 1;
                }
            }
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) { printf("cannot open %s\n", argv[arg]); return 2; }
        int n = (int)fread(x, 1, cap, f);
        fclose(f);
        int K = n / (4 << 20);
        K = K < 1 ? 1 : K > 8 ? 8 : K;
        const char *b = strrchr(argv[arg], '/');
        snprintf(what, sizeof what, "%s", b ? b + 1 : argv[arg]);
        if (check(x, n, K, A, B, c0, what)) return 1;
        printf("file %s n=%d K=%d ok\n", what, n, K);
        fflush(stdout);
    }
    printf("VAB_BF PASS %ld checks (%ld with counts compared)\n", checks, counted);
    return 0;
}

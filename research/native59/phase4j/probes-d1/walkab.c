// SPDX-License-Identifier: Apache-2.0
/* CLAUDE 2026-12-24 (lane D1): THE WALK A/B of step 3 (development probe, not a bench claim). Includes inverse.c with
 * INV_WALK hooked, so that one process times, alternately, on the same links:
 *   A  step 1's preparation: one pass adding starts[c] << 8 to the n + 1 entries, then the walk on those (mode 0, or
 *      mode 1 above 2^24 rows);
 *   B  step 3's: the walk adds starts[c] at each step (Jobs.lf, mode 4), no pass.
 * Input: a file; its column and the frame's sampled rows (R = 1, 8 or 16 as frame.c's j_rows(), step = ceil(n / R))
 * come from b4_forward_col(); the links occ << 8 | c are built here as pjm_dec_links() writes them. Every run's output
 * is compared with the file. Times: CLOCK_THREAD_CPUTIME_ID per inverse (preparation + walk), min and median of REPS
 * pairs, order flipped every pair.
 *   walkab FILE [REPS]   (n <= INV_COMPACT_MIN: plain links only)
 * The measurements in lanes/D1.md (step 3) were taken with mode 4 at every size; the code kept uses it above 2^24 rows
 * only, so a file of at most 2^24 bytes now times the same preparation twice (A = B). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static int wab_old; /* 1: variant A */
#define INV_WALK(j, t) (wab_old ? wab_fix((j)) : 0, run_walk((j), (t)))
struct Jobs_;
static int wab_fix(void *jv);
#include "../inverse.c"
#include "../transform.h"
static int wab_fix(void *jv) {
    Jobs *j = jv;
    if (!j->lf) return 0;
    uint32_t add[256];
    for (int c = 0; c < 256; c++) add[c] = j->starts[c] << 8;
    uint32_t *map = j->map;
    const uint32_t p = (uint32_t)j->rows[0];
    for (uint32_t r = 0; r <= (uint32_t)j->n; r++) { uint32_t v = map[r]; map[r] = v + add[v & 255]; }
    map[p] = map[0];
    j->lf = 0;
    return 0;
}
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: walkab FILE [REPS]\n"); return 2; }
    const int reps = argc > 2 ? atoi(argv[2]) : 11;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *in = malloc((size_t)n + 1), *out = malloc((size_t)n + 1);
    if (fread(in, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    if (n < 2 || (size_t)n > (size_t)INV_COMPACT_MIN) { fprintf(stderr, "walkab: plain sizes only\n"); return 2; }
    const int R = n < (1 << 16) ? 1 : n < (1 << 24) ? 8 : 16, step = (int)((n + R - 1) / R);
    int32_t rows[16];
    const size_t S = b4_inverse_scratch((int)n) > (size_t)n * 4 + 8 ? b4_inverse_scratch((int)n) : (size_t)n * 4 + 8;
    int32_t *a = malloc(S), *lk = malloc(((size_t)n + 4) * 4);
    if (b4_forward_col(in, a, (int)n, step, rows, 1) < 0) { fprintf(stderr, "walkab: sort failed\n"); return 2; }
    const uint8_t *col = (const uint8_t *)a;
    uint32_t cnt[256] = {0}, occ[256] = {0};
    for (long x = 0; x < n; x++) cnt[col[x]]++;
    const uint32_t p = (uint32_t)rows[0];
    for (uint32_t x = 0; x < (uint32_t)n; x++) { uint8_t c = col[x]; lk[x + (x >= p)] = (int32_t)(occ[c]++ << 8 | c); }
    lk[p] = 0;
    double *ta = malloc(sizeof(double) * reps), *tb = malloc(sizeof(double) * reps);
    for (int r = 0; r < reps; r++)
        for (int k = 0; k < 2; k++) {
            const int old = (r & 1) ? !k : k;
            memcpy(a, lk, ((size_t)n + 1) * 4);
            memset(out, 0, (size_t)n);
            wab_old = old;
            const double t0 = now();
            const int rc = b4_inverse_links(out, a, (int)n, step, rows, 1, cnt);
            const double t = now() - t0;
            if (rc < 0 || memcmp(out, in, (size_t)n)) { fprintf(stderr, "walkab: WRONG (%s)\n", old ? "A" : "B"); return 1; }
            (old ? ta : tb)[r] = t;
        }
    qsort(ta, reps, sizeof(double), cmpd);
    qsort(tb, reps, sizeof(double), cmpd);
    printf("%s n %ld R %d A min %.3f med %.3f ms  B min %.3f med %.3f ms  B/A min %+.2f%% med %+.2f%%  (c/B at 4.36 GHz: A %.2f B %.2f)\n",
           argv[1], n, R, ta[0] * 1e3, ta[reps / 2] * 1e3, tb[0] * 1e3, tb[reps / 2] * 1e3, (tb[0] / ta[0] - 1) * 100,
           (tb[reps / 2] / ta[reps / 2] - 1) * 100, ta[0] * 4.36e9 / n, tb[0] * 4.36e9 / n);
    return 0;
}

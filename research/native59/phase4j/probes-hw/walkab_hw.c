// SPDX-License-Identifier: Apache-2.0
/* CLAUDE 2026-12-26 (lane HW): part C's walk A/B (development probe, not a bench claim). After lane D1's
 * probes-d1/walkab.c, for the column path: includes inverse.c with INV_HW_LF made a run-time switch and INV_WALK hooked,
 * so that one process times, alternately on the same column:
 *   A  b4_inverse() as at p4j-r8 above 2^24 rows: links with the starts, walk mode 1;
 *   B  part C: links without the starts (bins seeded with the per-tile prefix counts), walk mode 4 (Jobs.lf).
 * Input: a file of more than 2^24 and at most 32 MiB bytes; its column and sampled rows (R = 16, step = ceil(n / R), as
 * frame.c's j_rows()) from b4_forward_col(). Every output is compared with the file. Times (CLOCK_THREAD_CPUTIME_ID at
 * THREADS = 1; wall time otherwise): the whole b4_inverse() and the walk alone (INV_WALK), min and median of REPS
 * pairs, order flipped every pair.
 *   walkab_hw FILE [REPS] [THREADS]
 * Needs part C applied to inverse.c (probes-hw/partc-inverse.patch, git apply; NO-GO, not in the lane's commit). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static int hw_lf_on;
static double hw_walk_t;
static double now(int thr) {
    struct timespec t;
    clock_gettime(thr ? CLOCK_THREAD_CPUTIME_ID : CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}
static int hw_thr1;
#define INV_HW_LF hw_lf_on
#define INV_WALK(j, t) hw_walk((j), (t))
struct Jobs_;
static int hw_walk(void *j, int t);
#include "../inverse.c"
#include "../transform.h"
static int hw_walk(void *jv, int t) {
    const double t0 = now(hw_thr1);
    const int r = run_walk((Jobs *)jv, t);
    hw_walk_t = now(hw_thr1) - t0;
    return r;
}
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: walkab_hw FILE [REPS] [THREADS]\n"); return 2; }
    const int reps = argc > 2 ? atoi(argv[2]) : 11, thr = argc > 3 ? atoi(argv[3]) : 1;
    hw_thr1 = thr == 1;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *in = malloc((size_t)n + 1), *out = malloc((size_t)n + 1);
    if (fread(in, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    if (n <= (1L << 24) || (size_t)n > (size_t)INV_COMPACT_MIN) { fprintf(stderr, "walkab_hw: 2^24 < n <= 32 MiB only\n"); return 2; }
    const int R = 16, step = (int)((n + R - 1) / R);
    int32_t rows[16];
    const size_t S = b4_inverse_scratch((int)n) > (size_t)n * 4 + 8 ? b4_inverse_scratch((int)n) : (size_t)n * 4 + 8;
    int32_t *a = malloc(S);
    uint8_t *col = malloc((size_t)n);
    if (b4_forward_col(in, a, (int)n, step, rows, 1) < 0) { fprintf(stderr, "walkab_hw: sort failed\n"); return 2; }
    memcpy(col, a, (size_t)n);
    double *ta = malloc(sizeof(double) * reps), *tb = malloc(sizeof(double) * reps);
    double *wa = malloc(sizeof(double) * reps), *wb = malloc(sizeof(double) * reps);
    for (int r = 0; r < reps; r++)
        for (int k = 0; k < 2; k++) {
            const int old = (r & 1) ? !k : k;
            memset(out, 0, (size_t)n);
            hw_lf_on = !old;
            const double t0 = now(hw_thr1);
            const int rc = b4_inverse(col, out, a, (int)n, step, rows, thr);
            const double t = now(hw_thr1) - t0;
            if (rc < 0 || memcmp(out, in, (size_t)n)) { fprintf(stderr, "walkab_hw: WRONG (%s)\n", old ? "A" : "B"); return 1; }
            (old ? ta : tb)[r] = t;
            (old ? wa : wb)[r] = hw_walk_t;
        }
    qsort(ta, reps, sizeof(double), cmpd);
    qsort(tb, reps, sizeof(double), cmpd);
    qsort(wa, reps, sizeof(double), cmpd);
    qsort(wb, reps, sizeof(double), cmpd);
    printf("%s n %ld threads %d | inverse A min %.2f med %.2f ms, B min %.2f med %.2f ms, B/A min %+.2f%% med %+.2f%% | "
           "walk A min %.2f med %.2f, B min %.2f med %.2f, B/A min %+.2f%% med %+.2f%%\n",
           argv[1], n, thr, ta[0] * 1e3, ta[reps / 2] * 1e3, tb[0] * 1e3, tb[reps / 2] * 1e3, (tb[0] / ta[0] - 1) * 100,
           (tb[reps / 2] / ta[reps / 2] - 1) * 100, wa[0] * 1e3, wa[reps / 2] * 1e3, wb[0] * 1e3, wb[reps / 2] * 1e3,
           (wb[0] / wa[0] - 1) * 100, (wb[reps / 2] / wa[reps / 2] - 1) * 100);
    return 0;
}

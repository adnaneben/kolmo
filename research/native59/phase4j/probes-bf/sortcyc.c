/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Cycles and instructions of one block sort, three arms in one
 * process, alternated:
 *     base  v0_b4_forward_col()          the base sort.c (claude/p4j-r7c, renamed with -Db4_*=v0_b4_*)
 *     nc    b4_forward_col()             this sort.c, no counts (must cost what base costs)
 *     bf    b4_forward_col_counted()     this sort.c, the last sweep counts the run heads (lane BF (a))
 * For every FILE (its first min(size, SB_CAP = 32 MiB) bytes, step ceil(n/16) as a 32 MiB block) the arms run REPS
 * times each in rotating order; per arm the MINIMUM per-process cycles and instructions (proc_pid_rusage, as
 * model/pjcyc.c) per input byte are printed, the column and rows of every arm are compared with base's, and bf's counts
 * with a plain count of base's column. Also the MEDIAN over repetitions of each arm's cycles divided by base's cycles
 * of the same repetition (the three runs of a repetition are adjacent, so they share the machine's load). Development
 * proxy only.
 *   sortcyc REPS FILE...
 */
#include "transform.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libproc.h>
#include <unistd.h>
int v0_b4_forward_col(const uint8_t *, int32_t *, int, int, int32_t *, int);
static void counters(uint64_t *ins, uint64_t *cyc) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) { *ins = *cyc = 0; return; }
    *ins = ri.ri_instructions;
    *cyc = ri.ri_cycles;
}
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    int reps = atoi(argv[1]);
    size_t cap = (size_t)32 << 20;
    if (getenv("SB_CAP")) cap = (size_t)atol(getenv("SB_CAP"));
    int32_t *A = malloc(cap * 4), R0[64], R[64];
    uint8_t *x = malloc(cap), *c0 = malloc(cap);
    static uint32_t cnt[8][256], ref[8][256];
    double tn = 0, tc[3] = {0}, ti[3] = {0}, gmed[3] = {0};
    int status = 0;
    for (int f = 2; f < argc; f++) {
        FILE *fp = fopen(argv[f], "rb");
        if (!fp) return 2;
        int n = (int)fread(x, 1, cap, fp);
        fclose(fp);
        int K = n / (4 << 20);
        K = K < 1 ? 1 : K > 8 ? 8 : K;
        int step = (n + 15) / 16;
        uint64_t bc[3], bi[3], rc3[3][64];
        for (int a = 0; a < 3; a++) bc[a] = bi[a] = UINT64_MAX;
        if (reps > 64) reps = 64;
        if (v0_b4_forward_col(x, A, n, step, R0, 1)) return 3;
        memcpy(c0, A, (size_t)n);
        memset(ref, 0, sizeof ref);
        for (int k = 0; k < K; k++) {
            size_t lo = (size_t)((uint64_t)n * k / K), hi = (size_t)((uint64_t)n * (k + 1) / K);
            for (size_t i = lo; i < hi; i++) ref[k][c0[i]] += i == lo || c0[i] != c0[i - 1];
        }
        for (int r = 0; r < reps; r++) {
            for (int s = 0; s < 3; s++) {
                int a = (r + (r & 1 ? 2 - s : s)) % 3, ok = 1, rc;
                uint64_t i0, cy0, i1, cy1;
                memset(R, 0, sizeof R);
                counters(&i0, &cy0);
                if (a == 0) rc = v0_b4_forward_col(x, A, n, step, R, 1);
                else if (a == 1) rc = b4_forward_col(x, A, n, step, R, 1);
                else rc = b4_forward_col_counted(x, A, n, step, R, 1, cnt, K, &ok);
                counters(&i1, &cy1);
                if (rc || !ok || memcmp(A, c0, (size_t)n) || memcmp(R, R0, 16 * sizeof *R) ||
                    (a == 2 && memcmp(cnt, ref, (size_t)K * sizeof cnt[0]))) {
                    printf("MISMATCH arm %d file %s\n", a, argv[f]);
                    status = 3;
                }
                rc3[a][r] = cy1 - cy0;
                if (cy1 - cy0 < bc[a]) bc[a] = cy1 - cy0;
                if (i1 - i0 < bi[a]) bi[a] = i1 - i0;
            }
        }
        double med[3];
        for (int a = 1; a < 3; a++) {
            double q[64];
            for (int r = 0; r < reps; r++) {
                double v = (double)rc3[a][r] / (double)rc3[0][r];
                int i = r;
                while (i > 0 && q[i - 1] > v) { q[i] = q[i - 1]; i--; }
                q[i] = v;
            }
            med[a] = reps & 1 ? q[reps / 2] : (q[reps / 2 - 1] + q[reps / 2]) / 2;
            gmed[a] += (med[a] - 1) * (double)bc[0];
        }
        const char *b = strrchr(argv[f], '/');
        double dn = (double)n;
        printf("%-24.24s %9d  c/B %7.3f %7.3f %7.3f  i/B %7.2f %7.2f %7.2f  median ratio nc %+.2f%% bf %+.2f%%\n",
               b ? b + 1 : argv[f], n, bc[0] / dn, bc[1] / dn, bc[2] / dn, bi[0] / dn, bi[1] / dn, bi[2] / dn,
               100 * (med[1] - 1), 100 * (med[2] - 1));
        fflush(stdout);
        tn += dn;
        for (int a = 0; a < 3; a++) { tc[a] += (double)bc[a]; ti[a] += (double)bi[a]; }
    }
    printf("TOTAL %.0f  c/B base %.3f nc %.3f bf %.3f  i/B %.2f %.2f %.2f  bf-base %+.3f c/B (%+.2f%%) nc-base %+.3f\n",
           tn, tc[0] / tn, tc[1] / tn, tc[2] / tn, ti[0] / tn, ti[1] / tn, ti[2] / tn, (tc[2] - tc[0]) / tn,
           100 * (tc[2] / tc[0] - 1), (tc[1] - tc[0]) / tn);
    printf("MEDIAN-RATIO (weighted by base cycles): nc %+.3f c/B, bf %+.3f c/B\n", gmed[1] / tn, gmed[2] / tn);
    return status;
}

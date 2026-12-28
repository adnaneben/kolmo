/* SPDX-License-Identifier: Apache-2.0
 *
 * bfcyc.c: lane BF step 0 (1), what the encoder's counting pass costs (CLAUDE 2026-12-26 (lane BF), new file, not
 * Codex code). For each FILE (a block-sorted string, model/mkbwt.sh) it computes every segment's run-head counts
 * OUTSIDE the measured window (a plain loop here, the definition of choose_depths()'s w[]), then runs, REPS times in
 * rotating order:
 *     base     pjm_enc_tx(..., threads 1)                       (choose_depths() counts each segment)
 *     aa       the same call again                              (the A/A arm)
 *     counted  pjm_enc_tx_counted(..., threads 1, counts)       (depths_from_counts(): no counting pass)
 * and prints the minimum per-process cycles and instructions per input byte of each arm (kernel counters,
 * proc_pid_rusage, as model/pjcyc.c), and checks that the three outputs are identical. Development proxy only.
 * Usage: bfcyc [-p lite|mix|fast|strong] [-r REPS] FILE...
 */
#include "pjm.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__APPLE__)
#include <libproc.h>
#include <unistd.h>
static void counters(uint64_t *ins, uint64_t *cyc) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) { *ins = *cyc = 0; return; }
    *ins = ri.ri_instructions;
    *cyc = ri.ri_cycles;
}
#else
static void counters(uint64_t *ins, uint64_t *cyc) { *ins = *cyc = 0; }
#endif

int main(int argc, char **argv) {
    int preset = PJM_LITE, reps = 5, arg = 1;
    static const char *const names[4] = {"lite", "mix", "fast", "strong"};
    for (; arg < argc && argv[arg][0] == '-'; arg++) {
        if (!strcmp(argv[arg], "-p") && arg + 1 < argc) {
            arg++;
            preset = -1;
            for (int k = 0; k < 4; k++) if (!strcmp(argv[arg], names[k])) preset = k;
            if (preset < 0) return 1;
        } else if (!strcmp(argv[arg], "-r") && arg + 1 < argc) reps = atoi(argv[++arg]);
        else return 1;
    }
    double tn = 0, tc[3] = {0}, ti[3] = {0};
    int status = 0;
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) return 2;
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        size_t cap = pjm_bound(n);
        uint8_t *x = malloc(n + 1), *y[3];
        for (int a = 0; a < 3; a++) y[a] = malloc(cap);
        void *ws = malloc(pjm_state_bytes());
        if (!x || !ws || fread(x, 1, n, f) != n) return 2;
        fclose(f);
        static uint32_t cnt[8][256];
        memset(cnt, 0, sizeof cnt);
        size_t K = pjm_segments(n);
        for (size_t k = 0; k < K; k++) {
            size_t lo = (size_t)((uint64_t)n * k / K), hi = (size_t)((uint64_t)n * (k + 1) / K);
            for (size_t i = lo; i < hi; i++) cnt[k][x[i]] += i == lo || x[i] != x[i - 1];
        }
        uint64_t bc[3], bi[3];
        size_t z[3] = {0};
        for (int a = 0; a < 3; a++) bc[a] = bi[a] = UINT64_MAX;
        for (int r = 0; r < reps; r++) {
            for (int s = 0; s < 3; s++) {
                int a = (r + (r & 1 ? 3 - s : s)) % 3;
                uint64_t i0, c0, i1, c1;
                int err = 0;
                counters(&i0, &c0);
                if (a == 2) z[a] = pjm_enc_tx_counted(x, n, y[a], cap, preset, ws, pjm_state_bytes(), &err, 1,
                                                      (const uint32_t (*)[256])cnt);
                else z[a] = pjm_enc_tx(x, n, y[a], cap, preset, ws, pjm_state_bytes(), &err, 1);
                counters(&i1, &c1);
                if (c1 - c0 < bc[a]) bc[a] = c1 - c0;
                if (i1 - i0 < bi[a]) bi[a] = i1 - i0;
            }
        }
        int same = z[0] && z[0] == z[1] && z[0] == z[2] && !memcmp(y[0], y[1], z[0]) && !memcmp(y[0], y[2], z[0]);
        if (!same) status = 3;
        const char *nm = strrchr(argv[arg], '/');
        double dn = n ? (double)n : 1;
        printf("%s\t%zu\t%zu\t%.3f\t%.3f\t%.3f\t%.2f\t%.2f\t%.2f%s\n", nm ? nm + 1 : argv[arg], n, z[0], bc[0] / dn,
               bc[1] / dn, bc[2] / dn, bi[0] / dn, bi[1] / dn, bi[2] / dn, same ? "" : "\tDIFFERENT");
        tn += dn;
        for (int a = 0; a < 3; a++) { tc[a] += (double)bc[a]; ti[a] += (double)bi[a]; }
        free(x); free(ws);
        for (int a = 0; a < 3; a++) free(y[a]);
    }
    printf("TOTAL\t%.0f\t-\t%.3f\t%.3f\t%.3f\t%.2f\t%.2f\t%.2f\n", tn, tc[0] / tn, tc[1] / tn, tc[2] / tn, ti[0] / tn,
           ti[1] / tn, ti[2] / tn);
    printf("# columns: name n z | cycles/B base aa counted | instructions/B base aa counted\n");
    printf("# counted-base %.3f c/B (%+.2f%%), aa-base %.3f c/B (%+.2f%%); instructions counted-base %.2f /B\n",
           (tc[2] - tc[0]) / tn, 100 * (tc[2] / tc[0] - 1), (tc[1] - tc[0]) / tn, 100 * (tc[1] / tc[0] - 1),
           (ti[2] - ti[0]) / tn);
    return status;
}

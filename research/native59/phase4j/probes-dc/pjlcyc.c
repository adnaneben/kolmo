/* SPDX-License-Identifier: Apache-2.0
 *
 * pjlcyc.c: cycles and instructions of the PJM model DECODER alone, column decode (pjm_dec_t(), one thread) against the
 * links decode (pjm_dec_links(), the fused path of frame.c's one-thread decode), per block-sorted string. Development
 * proxy (BRIEF rule 4), not timing.
 *
 * WHAT: for each FILE: one encode (pjm_enc_t, one thread), then REPS rounds; in each round every ARM of -m decodes the
 *       stream once, in an order that rotates per round (round r starts at arm r mod k; odd rounds reversed), each call
 *       bracketed by the kernel's per-process counters (proc_pid_rusage RUSAGE_INFO_V4: ri_cycles, ri_instructions).
 *       Arms: t = pjm_dec_t(..., 1) into a column (checked equal to the input), p = pjm_dec_links() plain layout,
 *       c = pjm_dec_links() compact layout (both checked: rc 0 and cnt[] equal to the input's histogram). An arm letter
 *       may repeat (A/A: "tt", "pp"). Prints per file and arm the MINIMUM cycles/B and instructions/B over the rounds,
 *       then TOTAL (sums of minima / total bytes).
 *       -P k: the primary row is 1 + (n * k / 7) (default k = 3); its position moves one event of the links writers.
 * WHO:  Claude, 2026-12-26, lane DC (round 8). New file; built by probes-dc/mk.sh from a given pjm.c.
 *
 * Usage: pjlcyc [-p lite|mix|fast|strong] [-r REPS] [-m ARMS] [-P k] FILE...
 * Exit status: 0 when every decode matched, 3 otherwise.
 */
#include "pjm.h"
#include <libproc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void counters(uint64_t *ins, uint64_t *cyc) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) { *ins = *cyc = 0; return; }
    *ins = ri.ri_instructions;
    *cyc = ri.ri_cycles;
}
int main(int argc, char **argv) {
    int preset = PJM_FAST, reps = 5, arg = 1, pk7 = 3;
    const char *arms = "tp";
    static const char *const names[4] = {"lite", "mix", "fast", "strong"};
    for (; arg < argc && argv[arg][0] == '-'; arg++) {
        if (!strcmp(argv[arg], "-p") && arg + 1 < argc) {
            int found = -1;
            arg++;
            for (int k = 0; k < 4; k++) if (!strcmp(argv[arg], names[k])) found = k;
            if (found < 0) return 1;
            preset = found;
        } else if (!strcmp(argv[arg], "-r") && arg + 1 < argc) reps = atoi(argv[++arg]);
        else if (!strcmp(argv[arg], "-m") && arg + 1 < argc) arms = argv[++arg];
        else if (!strcmp(argv[arg], "-P") && arg + 1 < argc) pk7 = atoi(argv[++arg]);
        else { fprintf(stderr, "usage: pjlcyc [-p PRESET] [-r REPS] [-m ARMS] [-P k] FILE...\n"); return 1; }
    }
    const int k = (int)strlen(arms);
    if (reps < 1 || k < 1 || k > 8) return 1;
    int status = 0;
    double tn = 0, tc[8] = {0}, ti[8] = {0};
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) { perror(argv[arg]); return 2; }
        fseek(f, 0, SEEK_END);
        const size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        const size_t cap = pjm_bound(n), nblk = ((n + 1) >> 16) + 1;
        uint8_t *x = malloc(n + 1), *y = malloc(cap), *back = malloc(n + 1), *pk = malloc(3 * (n + 2) + 8);
        uint32_t *map = malloc(4 * (n + 1)), *chk = malloc(nblk * 256 * 4), hist[256] = {0};
        if (!x || !y || !back || !pk || !map || !chk || fread(x, 1, n, f) != n) return 2;
        fclose(f);
        for (size_t i = 0; i < n; i++) hist[x[i]]++;
        int err = 0;
        const size_t z = pjm_enc_t(x, n, y, cap, preset, NULL, &err, 1);
        if (!z) { fprintf(stderr, "pjlcyc: encode failed %s\n", argv[arg]); return 3; }
        /* touch every output page once so that the first round does not pay the page faults alone */
        memset(back, 0, n + 1);
        memset(pk, 0, 3 * (n + 2) + 8);
        memset(map, 0, 4 * (n + 1));
        memset(chk, 0, nblk * 1024);
        uint64_t mc[8], mi[8];
        for (int a = 0; a < k; a++) mc[a] = mi[a] = UINT64_MAX;
        int bad = 0;
        for (int r = 0; r < reps; r++) {
            for (int j = 0; j < k; j++) {
                int a = (j + r) % k;
                if (r & 1) a = k - 1 - a;
                uint64_t i0, c0, i1, c1;
                int rc;
                PjmLinks K;
                memset(&K, 0, sizeof K);
                K.primary = n ? (uint32_t)(1 + (uint64_t)n * (uint64_t)pk7 / 7) : 0;
                if (K.primary > n) K.primary = (uint32_t)n;
                if (arms[a] == 'c') { K.pk = pk; K.chk = chk; K.nblk = (uint32_t)nblk; } else K.map = map;
                counters(&i0, &c0);
                if (arms[a] == 't') rc = pjm_dec_t(y, z, back, n, 1);
                else rc = pjm_dec_links(y, z, n, &K);
                counters(&i1, &c1);
                if (rc) bad = 1;
                else if (arms[a] == 't') { if (memcmp(back, x, n)) bad = 1; }
                else if (memcmp(K.cnt, hist, sizeof hist)) bad = 1;
                if (c1 - c0 < mc[a]) mc[a] = c1 - c0;
                if (i1 - i0 < mi[a]) mi[a] = i1 - i0;
            }
        }
        const char *name = strrchr(argv[arg], '/');
        const double dn = n ? (double)n : 1.0;
        printf("%s\t%zu\t%zu", name ? name + 1 : argv[arg], n, z);
        for (int a = 0; a < k; a++) {
            printf("\t%c\t%.2f\t%.1f", arms[a], mc[a] / dn, mi[a] / dn);
            tc[a] += (double)mc[a];
            ti[a] += (double)mi[a];
        }
        printf("%s\n", bad ? "\tDECODE-FAILED" : "");
        fflush(stdout);
        tn += (double)n;
        if (bad) status = 3;
        free(x); free(y); free(back); free(pk); free(map); free(chk);
    }
    if (tn > 0) {
        printf("TOTAL\t%.0f\t0", tn);
        for (int a = 0; a < k; a++) printf("\t%c\t%.2f\t%.1f", arms[a], tc[a] / tn, ti[a] / tn);
        printf("\n");
    }
    return status;
}

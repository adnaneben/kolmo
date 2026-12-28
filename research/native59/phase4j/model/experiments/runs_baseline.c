/* SPDX-License-Identifier: Apache-2.0
 *
 * runs_baseline.c: MEASUREMENT RECORD, not part of the build. Codex's Phase 4B run coder (phase4b/runs.h, included
 * from its sealed folder, unmodified) on the same block-sorted strings that pjdrive -b measures, so that PJM can
 * be compared with the second stage it is meant to replace, block for block.
 *
 * WHAT: for each FILE (one block-sorted block): runs() encode, runs() decode, compare, and print
 *           name  n  bytes_out  enc_instr_per_byte  dec_instr_per_byte  [ROUNDTRIP-FAILED]
 *       runs.h says "Blocks <= 4 MiB" and codes a run length in at most 23 bits; this tool calls it on blocks of
 *       up to 32 MiB all the same and reports any block that does not round trip instead of trusting it.
 * WHO:  Claude, 2026-12-17, lane D, second run. New file; it contains no code from runs.h, it only includes it.
 *
 * Build: cc -std=c11 -O3 -I research/native59/phase4b experiments/runs_baseline.c -o runs_baseline
 */
#include "runs.h"
#include <stdio.h>

#if defined(__APPLE__)
#include <libproc.h>
#include <unistd.h>
static uint64_t instructions(void) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) return 0;
    return ri.ri_instructions;
}
#else
static uint64_t instructions(void) { return 0; }
#endif

int main(int argc, char **argv) {
    int status = 0;
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        if (!f) { perror(argv[a]); return 2; }
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        size_t cap = n + n / 4 + 1024;
        uint8_t *x = malloc(n + 1), *y = malloc(cap), *back = malloc(n + 1);
        if (!x || !y || !back || fread(x, 1, n, f) != n) { fprintf(stderr, "runs_baseline: cannot load %s\n", argv[a]); return 2; }
        fclose(f);
        uint64_t t0 = instructions();
        int z = n ? runs(x, NULL, (unsigned)n, y, NULL, (unsigned)cap) : 0;
        uint64_t t1 = instructions();
        int got = z > 0 ? runs(NULL, back, (unsigned)n, NULL, y, (unsigned)z) : 0;
        uint64_t t2 = instructions();
        int bad = n && (z <= 0 || got != (int)n || memcmp(x, back, n));
        const char *name = strrchr(argv[a], '/');
        printf("%s\t%zu\t%d\t%.1f\t%.1f%s\n", name ? name + 1 : argv[a], n, z, n ? (double)(t1 - t0) / (double)n : 0.0,
               n ? (double)(t2 - t1) / (double)n : 0.0, bad ? "\tROUNDTRIP-FAILED" : "");
        if (bad) status = 3;
        free(x); free(y); free(back);
    }
    return status;
}

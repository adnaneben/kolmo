/* SPDX-License-Identifier: Apache-2.0
 *
 * pjdrive.c: measure the PJM model stage alone, file by file.
 *
 * WHAT: for each file, obtain the block-sorted string of each block (Codex's phase4b sorter, unmodified, or a
 *       ready-made column with -b), run pjm_enc and pjm_dec on it, check the round trip and print
 *           name  n  blocks  runs  bytes_out  enc_instr_per_byte  dec_instr_per_byte
 *       The instruction counts cover only the pjm_enc / pjm_dec calls (the sort is outside the bracket). They
 *       are development proxies (BRIEF rule 4), read from the kernel's per-process counter, not timings.
 * WHO:  Claude, 2026-12-17, lane D. New file.
 *
 * Usage: pjdrive [-p lite|mix|fast|strong|auto] [-m BLOCK_MIB] [-b] FILE...
 *          -p   preset (default strong)
 *          -m   block size in MiB for the sorter (default 32, at most 127)
 *          -b   FILE is already a block-sorted string: one block, no sorting
 * Exit status: 0 when every round trip matched, 3 otherwise.
 */
#include "pjm.h"
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__APPLE__)
#include <libproc.h>
#include <unistd.h>
static uint64_t instructions(void) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) return 0;
    return ri.ri_instructions;
}
#else
static uint64_t instructions(void) { return 0; } /* not wired on this platform: columns print 0 */
#endif

typedef struct { size_t n, out, runs, blocks; uint64_t ei, di; int bad; } Tally;

static void one_block(const uint8_t *u, size_t n, int preset, Tally *t, uint8_t *y, size_t cap, uint8_t *back) {
    for (size_t i = 0; i < n; i++) t->runs += !i || u[i] != u[i - 1];
    uint64_t a = instructions();
    size_t z = pjm_enc_preset(u, n, y, cap, preset);
    uint64_t b = instructions();
    int rc = z ? pjm_dec(y, z, back, n) : -1;
    uint64_t c = instructions();
    if (rc || memcmp(u, back, n)) t->bad = 1;
    t->n += n; t->out += z; t->ei += b - a; t->di += c - b; t->blocks++;
}

int main(int argc, char **argv) {
    int preset = PJM_STRONG, sorted = 0, arg = 1;
    long mib = 32;
    for (; arg < argc && argv[arg][0] == '-'; arg++) {
        if (!strcmp(argv[arg], "-b")) sorted = 1;
        else if (!strcmp(argv[arg], "-p") && arg + 1 < argc) {
            /* CLAUDE 2026-12-17: an unknown preset name used to fall through to strong without a word; a typo
             * in a measurement command must stop the run instead. */
            static const char *const names[5] = {"lite", "mix", "fast", "strong", "auto"};
            static const int values[5] = {PJM_LITE, PJM_MIX, PJM_FAST, PJM_STRONG, PJM_AUTO};
            int found = -1;
            arg++;
            for (int k = 0; k < 5; k++) if (!strcmp(argv[arg], names[k])) found = k;
            if (found < 0) { fprintf(stderr, "pjdrive: unknown preset %s\n", argv[arg]); return 1; }
            preset = values[found];
        }
        else if (!strcmp(argv[arg], "-m") && arg + 1 < argc) mib = strtol(argv[++arg], NULL, 10);
        else { fprintf(stderr, "usage: pjdrive [-p lite|mix|fast|strong|auto] [-m BLOCK_MIB] [-b] FILE...\n"); return 1; }
    }
    if (mib < 1 || mib > 127) { fprintf(stderr, "pjdrive: -m must be 1..127\n"); return 1; }
    int status = 0;
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) { perror(argv[arg]); return 2; }
        fseek(f, 0, SEEK_END);
        size_t total = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        size_t block = sorted ? total : (size_t)mib << 20;
        if (block > total) block = total;
        if (sorted && total > ((size_t)127 << 20)) { fprintf(stderr, "pjdrive: column too large\n"); return 2; }
        size_t cap = pjm_bound(block);
        uint8_t *x = malloc(block + 1), *u = malloc(block + 1), *y = malloc(cap), *back = malloc(block + 1);
        int32_t *a = sorted ? NULL : malloc((block + 1) * sizeof *a);
        if (!x || !u || !y || !back || (!sorted && !a)) { fprintf(stderr, "pjdrive: out of memory\n"); return 2; }
        Tally t = {0};
        for (;;) {
            size_t n = fread(x, 1, block, f);
            if (!n) break;
            if (sorted) {
                one_block(x, n, preset, &t, y, cap, back);
            } else {
                int32_t row = 0;
                if (b4_forward(x, u, a, (int)n, 1 << 30, &row, 1)) { fprintf(stderr, "pjdrive: sorter refused\n"); return 2; }
                one_block(u, n, preset, &t, y, cap, back);
            }
        }
        fclose(f);
        const char *name = strrchr(argv[arg], '/');
        printf("%s\t%zu\t%zu\t%zu\t%zu\t%.1f\t%.1f%s\n", name ? name + 1 : argv[arg], t.n, t.blocks, t.runs, t.out,
               t.n ? (double)t.ei / (double)t.n : 0.0, t.n ? (double)t.di / (double)t.n : 0.0, t.bad ? "\tROUNDTRIP-FAILED" : "");
        if (t.bad) status = 3;
        free(x); free(u); free(y); free(back); free(a);
    }
    return status;
}

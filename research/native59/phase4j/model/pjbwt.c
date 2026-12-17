/* SPDX-License-Identifier: Apache-2.0
 *
 * pjbwt.c: write the block-sorted string (BWT column) of a file, one block of up to BLOCK bytes at a time.
 *
 * WHAT: a small test-data tool for the second-stage model probe (pjm.c). It calls Codex's Phase 4B sorter
 *       (research/native59/phase4b/sort.c, b4_forward, compiled from its sealed location, unmodified) on each
 *       block and writes the column. The model lane needs real block-sorted data and nothing else from the frame.
 * WHO:  Claude, 2026-12-17 (lane D of the native codec performance programme). New file, no Codex code inside.
 * SOURCES: only the public interface in phase4b/transform.h.
 *
 * Usage:  pjbwt IN OUTPREFIX [BLOCK_MIB] [check]   (BLOCK_MIB defaults to 32; at most 127)
 *         With "check" each column is also inverted with Codex's b4_inverse and compared with the input, so
 *         that the test data is known to be a true block-sorted string (exit status 4 when it is not).
 * Output: OUTPREFIX.b0, OUTPREFIX.b1, ...  each holds exactly the n column bytes of one block (the implicit
 *         terminal is not stored, as in b4_forward), and one line per block on stdout: index, n, primary row.
 *         The primary row is printed, not stored: the model stage does not code it.
 * Memory: about 6 bytes per block byte (4n suffix array, n input, n column); 7 with "check".
 */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: pjbwt IN OUTPREFIX [BLOCK_MIB] [check]\n"); return 1; }
    int check = argc > 4 && !strcmp(argv[4], "check");
    long mib = argc > 3 ? strtol(argv[3], NULL, 10) : 32;
    if (mib < 1 || mib > 127) { fprintf(stderr, "pjbwt: BLOCK_MIB must be 1..127\n"); return 1; }
    size_t block = (size_t)mib << 20;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    uint8_t *x = malloc(block ? block : 1), *u = malloc(block ? block : 1);
    int32_t *a = malloc(block * sizeof *a);
    uint8_t *back = check ? malloc(block ? block : 1) : NULL;
    if (!x || !u || !a || (check && !back)) { fprintf(stderr, "pjbwt: out of memory\n"); return 2; }
    for (unsigned k = 0;; k++) {
        size_t n = fread(x, 1, block, f);
        if (!n) break;
        int32_t row = 0;
        /* step = 2^30 keeps exactly one sampled row (text position 0): the primary index. */
        if (b4_forward(x, u, a, (int)n, 1 << 30, &row, 1)) { fprintf(stderr, "pjbwt: sorter refused\n"); return 3; }
        if (check && (b4_inverse(u, back, a, (int)n, 1 << 30, &row, 1) || memcmp(x, back, n))) {
            fprintf(stderr, "pjbwt: block %u does not invert to the input\n", k);
            return 4;
        }
        char name[4096];
        snprintf(name, sizeof name, "%s.b%u", argv[2], k);
        FILE *g = fopen(name, "wb");
        if (!g || fwrite(u, 1, n, g) != n || fclose(g)) { perror(name); return 2; }
        printf("%u\t%zu\t%d\n", k, n, (int)row);
    }
    fclose(f);
    free(x); free(u); free(a); free(back);
    return 0;
}

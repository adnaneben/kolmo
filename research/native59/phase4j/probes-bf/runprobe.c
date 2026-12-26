/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Step 0 (2): per FILE (first min(size, 32 MiB) bytes, one
 * thread, b4_forward_col()), the share of byte-level insertions that target the same bucket as the previous insertion
 * of the same sweep, for the four sweeps (first induction L and S, last induction L and S). Needs the instrumented copy
 * of sort.c written by mkrunprobe.py. Counts, not timing.  runprobe FILE... */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
unsigned long long bfp_ins[4], bfp_same[4];
int bfp_last[4] = {-1, -1, -1, -1};
int main(int argc, char **argv) {
    size_t cap = (size_t)32 << 20;
    int32_t *A = malloc(cap * 4), R[64];
    uint8_t *x = malloc(cap);
    static const char *nm[4] = {"first L", "first S", "last L", "last S"};
    printf("%-26s %10s  %s\n", "file", "n", "per sweep: insertions/n, same-bucket share");
    for (int f = 1; f < argc; f++) {
        FILE *fp = fopen(argv[f], "rb");
        if (!fp) return 2;
        int n = (int)fread(x, 1, cap, fp);
        fclose(fp);
        memset(bfp_ins, 0, sizeof bfp_ins);
        memset(bfp_same, 0, sizeof bfp_same);
        for (int w = 0; w < 4; w++) bfp_last[w] = -1;
        if (b4_forward_col(x, A, n, (n + 15) / 16, R, 1)) return 3;
        const char *b = strrchr(argv[f], '/');
        printf("%-26.26s %10d ", b ? b + 1 : argv[f], n);
        unsigned long long ti = 0, ts = 0;
        for (int w = 0; w < 4; w++) {
            printf(" %s %.3f %5.1f%%", nm[w], (double)bfp_ins[w] / n, bfp_ins[w] ? 100.0 * bfp_same[w] / bfp_ins[w] : 0);
            ti += bfp_ins[w]; ts += bfp_same[w];
        }
        printf("  all %5.1f%%\n", 100.0 * ts / ti);
    }
    return 0;
}

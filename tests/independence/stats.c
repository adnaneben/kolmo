/* Data statistics of the block-sorting pipeline (docs/independence/BASELINE.md parts 5 and 7). Apache-2.0, Kolmo
   contributors. Informal: one machine, one run.

   usage: build/indep-stats FILE [SIZE]      (SIZE: cut or repeat the file to SIZE bytes; 0 or absent: whole file)

   One block, codec 18's defaults (LZP 17/96, then the BWT, then QLFC). Everything below the stage outputs is computed
   here from the definitions, not read from the implementation:
     - LZP: matches, bytes they cover, escapes (parsed from the LZP stream by the rules of FORMAT 22.7);
     - BWT output: order-0 entropy, runs (count, mean, histogram of lengths by powers of two);
     - the run-head symbol stream with move-to-front ranks (rank of a run head = the number of distinct symbols seen
       since the previous run of the same symbol): order-0 entropy of ranks and of run-length classes, and the same
       with one symbol of context (the previous rank's class), as "simple model" estimates of what an entropy coder
       of this decomposition could reach;
     - QLFC: actual sizes of the static and adaptive models, in bits per input byte and against the estimates. */
#include "indep.h"
#include "vectors_common.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double H(const double *c, int k) {        /* entropy in bits of a histogram, total bits = H * sum */
    double s = 0, h = 0; for (int i = 0; i < k; i++) s += c[i];
    for (int i = 0; i < k; i++) if (c[i] > 0) h -= c[i] / s * log2(c[i] / s);
    return h;
}
static int lg(uint32_t x) { int b = 0; while (x >>= 1) b++; return b; }

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s FILE [SIZE]\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END); long fs = ftell(f); fseek(f, 0, SEEK_SET);
    long size = argc > 2 ? atol(argv[2]) : 0; if (size <= 0) size = fs;
    uint8_t *in = malloc((size_t)size + 64); long got = (long)fread(in, 1, (size_t)(fs < size ? fs : size), f); fclose(f);
    for (long i = got; i < size; i++) in[i] = in[i - got];
    int n = (int)size;
    const indep_impl *R = &indep_reference;
    uint8_t *lz = malloc((size_t)n + 64), *u = malloc((size_t)n + 64), *q = malloc((size_t)n + 128);
    int32_t *A = malloc(((size_t)n + 2) * 4), I[300];

    /* LZP */
    int m = R->lzp_compress(in, lz, n, 17, 96, 1);
    long matches = 0, covered = 0, escapes = 0, lits = 0;
    if (m > 0) {   /* parse the block table and every coded block (FORMAT 22.7) */
        int nb = lz[0]; long ip = nb == 1 ? 1 : 1 + 8L * nb;
        for (int b = 0; b < nb; b++) {
            int32_t o = nb == 1 ? n : (int32_t)(lz[1 + 8 * b] | lz[2 + 8 * b] << 8 | lz[3 + 8 * b] << 16 | (uint32_t)lz[4 + 8 * b] << 24);
            int32_t c = nb == 1 ? m - 1 : (int32_t)(lz[5 + 8 * b] | lz[6 + 8 * b] << 8 | lz[7 + 8 * b] << 16 | (uint32_t)lz[8 + 8 * b] << 24);
            if (c == o) { lits += o; ip += c; continue; }
            const uint8_t *p = lz + ip, *e = p + c; uint32_t mask = (1u << 17) - 1;
            int32_t *tab = calloc((size_t)mask + 1, 4); uint8_t *out = malloc((size_t)o + 8); long op = 0;
            for (int k = 0; k < 4; k++) out[op++] = *p++;
            lits += 4;
            while (p < e) {
                uint32_t ctx = (uint32_t)out[op - 1] | (uint32_t)out[op - 2] << 8 | (uint32_t)out[op - 3] << 16 | (uint32_t)out[op - 4] << 24;
                uint32_t h = ((ctx >> 15) ^ ctx ^ (ctx >> 3)) & mask; int32_t v = tab[h]; tab[h] = (int32_t)op;
                if (*p == 0xF2 && v > 0) {
                    p++;
                    if (*p == 255) { p++; out[op++] = 0xF2; escapes++; lits++; continue; }
                    long len = 96; for (;;) { uint8_t x = *p++; len += x; if (x != 254) break; }
                    for (long k = 0; k < len; k++) out[op + k] = out[v + k];
                    op += len; matches++; covered += len;
                } else { out[op++] = *p++; lits++; }
            }
            free(tab); free(out); ip += c;
        }
    } else { memcpy(lz, in, (size_t)n); m = n; }
    printf("file %s n=%d\n", argv[1], n);
    printf("lzp 17/96: output %d (%.2f%% of input); %ld matches covering %ld bytes (%.2f%%, mean %.0f), %ld literals, %ld escapes\n",
           m, 100.0 * m / n, matches, covered, 100.0 * covered / n, matches ? (double)covered / matches : 0.0, lits, escapes);

    /* BWT */
    int r = 1 << vec_rlog18(m, 0);
    if (R->bwt_aux(lz, u, A, m, r, I, 4)) { fprintf(stderr, "bwt failed\n"); return 1; }
    double c0[256] = {0}, cin[256] = {0}; for (int i = 0; i < m; i++) c0[u[i]]++; for (int i = 0; i < n; i++) cin[in[i]]++;
    long runs = 0; double rl[32] = {0};
    for (int i = 0; i < m;) { int j = i + 1; while (j < m && u[j] == u[i]) j++; runs++; rl[lg((uint32_t)(j - i))]++; i = j; }
    printf("input order-0 entropy %.3f bits/byte; BWT output order-0 %.3f bits/byte; %ld runs, mean length %.2f\n",
           H(cin, 256), H(c0, 256), runs, (double)m / runs);
    printf("run lengths by floor(log2):"); for (int k = 0; k < 32; k++) if (rl[k] > 0) printf(" [%d]%.1f%%", k, 100.0 * rl[k] / runs); printf("\n");

    /* run heads, MTF ranks, run classes */
    uint8_t list[256]; for (int k = 0; k < 256; k++) list[k] = (uint8_t)k;
    static double rk[256], rc[32], rkc[9][256], rcc[9][32], rkrun[2][256];
    int prevc = 0; long rank1 = 0;
    for (int i = 0; i < m;) {
        int j = i + 1; while (j < m && u[j] == u[i]) j++;
        int s = u[i], pos = 0; while (list[pos] != s) pos++;
        memmove(list + 1, list, (size_t)pos); list[0] = (uint8_t)s;
        int cls = lg((uint32_t)(j - i)), pcl = prevc;
        rk[pos]++; rc[cls]++; rkc[pcl][pos]++; rcc[pos < 8 ? pos : 8][cls]++; rkrun[j - i > 1][pos]++;
        prevc = pos < 8 ? pos : 8; rank1 += pos == 1;
        i = j;
    }
    /* bits: rank symbols + run-length classes + the mantissa bits of each run length (log2 floor bits, raw) */
    double mant = 0; for (int k = 0; k < 32; k++) mant += rl[k] * k;
    double b0 = H(rk, 256) * runs + H(rc, 32) * runs + mant, b1 = 0;
    for (int c = 0; c < 9; c++) { double s = 0; for (int k = 0; k < 256; k++) s += rkc[c][k]; b1 += H(rkc[c], 256) * s; }
    for (int c = 0; c < 9; c++) { double s = 0; for (int k = 0; k < 32; k++) s += rcc[c][k]; b1 += H(rcc[c], 32) * s; }
    b1 += mant;
    printf("MTF ranks of run heads: rank 1 %.1f%%, order-0 %.3f bits/run; run classes order-0 %.3f bits/run; mantissa %.3f bits/run\n",
           100.0 * rank1 / runs, H(rk, 256), H(rc, 32), mant / runs);
    printf("estimate, order-0 (rank, run class, raw mantissa): %.0f bytes = %.3f bits/input byte\n", b0 / 8, b0 / n);
    printf("estimate, one-symbol context (rank | previous rank class, run class | rank class): %.0f bytes = %.3f bits/input byte\n", b1 / 8, b1 / n);

    for (int coder = 1; coder <= 2; coder++) {
        int s = R->qlfc_compress(u, q, m, coder, 4 << 20, 4);
        printf("qlfc %s: %d bytes = %.3f bits/input byte (%.1f%% of the order-0 estimate, %.1f%% of the context estimate)\n",
               coder == 1 ? "static  " : "adaptive", s, 8.0 * s / n, 100.0 * 8 * s / b0, 100.0 * 8 * s / b1);
    }
    return 0;
}

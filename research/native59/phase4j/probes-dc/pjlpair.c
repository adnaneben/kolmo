/* SPDX-License-Identifier: Apache-2.0
 *
 * pjlpair.c: in-process paired A/B of two builds of the PJM model DECODER (development proxy for a shared machine).
 *
 * WHAT: lane DR's pjpair.c (probes-dr/) extended to the links decoder. Two copies of pjm.c are linked into one program
 *       with their external names prefixed A_ and B_ (probes-dc/mkpair.sh), each with its own -D switches. For every
 *       block-sorted string: one encode by copy A (the encoders of both copies are the same machine code: every lane
 *       DC switch is decoder-only), then ROUNDS pairs of decodes in MODE (t = pjm_dec_t() one thread into a column,
 *       p = pjm_dec_links() plain, c = pjm_dec_links() compact), A then B in even pairs and B then A in odd pairs, each
 *       bracketed by the process's cycle and instruction counters (proc_pid_rusage, RUSAGE_INFO_V4). Both arms of a
 *       pair run within milliseconds, so machine load affects them alike. Every decode is checked (column equal to the
 *       input; links: rc 0 and cnt[] equal to the histogram, and the entries of A and B identical).
 *       Prints per string: n, min cycles/B of A and B, B/A of the minima, median of the paired ratios, instructions/B
 *       of A and B; then TOTAL: sums of minima and the size-weighted median of all paired ratios.
 * WHO:  Claude, 2026-12-26, lane DC (round 8). New file, after probes-dr/pjpair.c (lane DR).
 *
 * Usage: pjlpair PRESET(lite|mix|fast|strong) MODE(t|p|c) ROUNDS FILE...
 */
#include <libproc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "pjm.h"
size_t A_pjm_enc_t(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws, int *err,
                   int threads);
size_t A_pjm_bound(size_t n);
int A_pjm_dec_t(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads);
int B_pjm_dec_t(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads);
int A_pjm_dec_links(const unsigned char *in, size_t z, size_t n, PjmLinks *K);
int B_pjm_dec_links(const unsigned char *in, size_t z, size_t n, PjmLinks *K);
static void ctr(uint64_t *c, uint64_t *i) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) { *c = *i = 0; return; }
    *c = ri.ri_cycles;
    *i = ri.ri_instructions;
}
static int cmpd(const void *a, const void *b) {
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}
int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: pjlpair PRESET MODE ROUNDS FILE...\n"); return 1; }
    static const char *nm[4] = {"lite", "mix", "fast", "strong"};
    int preset = -1;
    for (int k = 0; k < 4; k++) if (!strcmp(argv[1], nm[k])) preset = k;
    const char mode = argv[2][0];
    const int rounds = atoi(argv[3]);
    if (preset < 0 || rounds < 1 || (mode != 't' && mode != 'p' && mode != 'c')) return 1;
    double ta = 0, tb = 0, tn = 0, tia = 0, tib = 0;
    double *all = malloc(sizeof(double) * (size_t)rounds * (size_t)argc);
    double *wt = malloc(sizeof(double) * (size_t)rounds * (size_t)argc);
    size_t na = 0;
    for (int f = 4; f < argc; f++) {
        FILE *fp = fopen(argv[f], "rb");
        if (!fp) return 2;
        fseek(fp, 0, SEEK_END);
        const size_t n = (size_t)ftell(fp);
        fseek(fp, 0, SEEK_SET);
        const size_t nblk = ((n + 1) >> 16) + 1, ksz = mode == 'c' ? 3 * (n + 2) + 8 : 4 * (n + 1);
        unsigned char *x = malloc(n + 1), *y = malloc(A_pjm_bound(n)), *u = malloc(n + 1);
        unsigned char *ka = malloc(ksz), *kb = malloc(ksz);
        uint32_t *ca = malloc(nblk * 1024), *cb = malloc(nblk * 1024), hist[256] = {0};
        if (!x || !y || !u || !ka || !kb || !ca || !cb || fread(x, 1, n, fp) != n) return 2;
        fclose(fp);
        for (size_t i = 0; i < n; i++) hist[x[i]]++;
        memset(u, 0, n + 1); memset(ka, 0, ksz); memset(kb, 0, ksz); memset(ca, 0, nblk * 1024); memset(cb, 0, nblk * 1024);
        int err = 0;
        const size_t z = A_pjm_enc_t(x, n, y, A_pjm_bound(n), preset, NULL, &err, 1);
        if (!z) { fprintf(stderr, "encode failed %s\n", argv[f]); return 3; }
        double ma = 1e30, mb = 1e30, ia = 0, ib = 0;
        double *r = malloc(sizeof(double) * (size_t)rounds);
        for (int k = 0; k < rounds; k++) {
            double c[2], in[2];
            for (int s = 0; s < 2; s++) {
                const int arm = (k & 1) ? 1 - s : s;
                PjmLinks K;
                memset(&K, 0, sizeof K);
                K.primary = n ? (uint32_t)(1 + (uint64_t)n * 3 / 7) : 0;
                if (mode == 'c') { K.pk = arm ? kb : ka; K.chk = arm ? cb : ca; K.nblk = (uint32_t)nblk; }
                else K.map = (uint32_t *)(void *)(arm ? kb : ka);
                uint64_t c0, i0, c1, i1;
                int rc;
                ctr(&c0, &i0);
                if (mode == 't') rc = arm ? B_pjm_dec_t(y, z, u, n, 1) : A_pjm_dec_t(y, z, u, n, 1);
                else rc = arm ? B_pjm_dec_links(y, z, n, &K) : A_pjm_dec_links(y, z, n, &K);
                ctr(&c1, &i1);
                if (rc || (mode == 't' ? memcmp(u, x, n) != 0 : memcmp(K.cnt, hist, sizeof hist) != 0)) {
                    fprintf(stderr, "decode mismatch arm %d %s\n", arm, argv[f]);
                    return 3;
                }
                c[arm] = (double)(c1 - c0);
                in[arm] = (double)(i1 - i0);
            }
            if (c[0] < ma) ma = c[0];
            if (c[1] < mb) mb = c[1];
            ia = in[0]; ib = in[1];
            r[k] = c[1] / c[0];
            all[na] = r[k];
            wt[na++] = (double)n / rounds;
        }
        if (mode != 't') { /* the entries of A and B are the same (rows 0..n but the primary row, whose entry is unset) */
            const uint32_t p = n ? (uint32_t)(1 + (uint64_t)n * 3 / 7) : 0;
            const size_t es = mode == 'c' ? 3 : 4;
            for (size_t row = 0; row <= n; row++)
                if (row != p && memcmp(ka + row * es, kb + row * es, es)) { fprintf(stderr, "links differ %s row %zu\n", argv[f], row); return 3; }
            if (mode == 'c' && memcmp(ca, cb, nblk * 1024)) { fprintf(stderr, "chk differs %s\n", argv[f]); return 3; }
        }
        qsort(r, (size_t)rounds, sizeof *r, cmpd);
        const char *b = strrchr(argv[f], '/');
        printf("%s\t%zu\t%.2f\t%.2f\t%+.2f%%\t%+.2f%%\t%.1f\t%.1f\n", b ? b + 1 : argv[f], n, ma / n, mb / n,
               100 * (mb / ma - 1), 100 * (r[rounds / 2] - 1), ia / n, ib / n);
        fflush(stdout);
        ta += ma; tb += mb; tn += (double)n; tia += ia; tib += ib;
        free(r); free(x); free(y); free(u); free(ka); free(kb); free(ca); free(cb);
    }
    size_t *idx = malloc(sizeof(size_t) * (na ? na : 1));
    for (size_t i = 0; i < na; i++) idx[i] = i;
    for (size_t i = 1; i < na; i++)
        for (size_t j = i; j > 0 && all[idx[j - 1]] > all[idx[j]]; j--) { size_t t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
    double half = 0, acc = 0, med = 1;
    for (size_t i = 0; i < na; i++) half += wt[i];
    for (size_t i = 0; i < na; i++) { acc += wt[idx[i]]; if (acc >= half / 2) { med = all[idx[i]]; break; } }
    printf("TOTAL\t%.0f\t%.2f\t%.2f\t%+.2f%%\t%+.2f%%\t%.1f\t%.1f\n", tn, ta / tn, tb / tn, 100 * (tb / ta - 1),
           100 * (med - 1), tia / tn, tib / tn);
    return 0;
}

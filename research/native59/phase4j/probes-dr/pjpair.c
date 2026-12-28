/* CLAUDE 2026-12-25 (lane DR): pjpair, an in-process paired A/B of two builds of the PJM model decoder (development
 * measurement for a machine under load). Two copies of pjm.c are linked into one program with their external names
 * prefixed A_ and B_ (rename_a.h / rename_b.h, -include) and each with its own -D switches. For every block-sorted
 * string: one encode by A (the streams of A and B are equal: same encoder code, checked by decoding with both), then
 * ROUNDS pairs of decodes, A then B in even pairs and B then A in odd pairs, each bracketed by the process's cycle
 * counter (proc_pid_rusage, RUSAGE_INFO_V4). Both arms of a pair run within milliseconds of each other, so machine
 * load and core type affect them alike; the paired ratio's median over rounds and strings is the estimate.
 * Prints per string: n, min cycles/B of A and B, median of B/A; then the totals (sum of minima) and the median of all
 * paired ratios weighted by string size.
 * Usage: pjpair PRESET(lite|mix|fast|strong) ROUNDS FILE...
 */
#include <libproc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
size_t A_pjm_enc_t(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws, int *err, int threads);
size_t A_pjm_bound(size_t n);
int A_pjm_dec_t(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads);
int B_pjm_dec_t(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads);
static uint64_t cyc(void) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) return 0;
    return ri.ri_cycles;
}
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
int main(int argc, char **argv) {
    if (argc < 4) return 1;
    static const char *nm[4] = {"lite", "mix", "fast", "strong"};
    int preset = -1;
    for (int k = 0; k < 4; k++) if (!strcmp(argv[1], nm[k])) preset = k;
    const int rounds = atoi(argv[2]);
    double ta = 0, tb = 0, tn = 0;
    double *all = malloc(sizeof(double) * (size_t)rounds * (size_t)argc);
    double *wt = malloc(sizeof(double) * (size_t)rounds * (size_t)argc);
    size_t na = 0;
    for (int f = 3; f < argc; f++) {
        FILE *fp = fopen(argv[f], "rb");
        if (!fp) return 2;
        fseek(fp, 0, SEEK_END);
        const size_t n = (size_t)ftell(fp);
        fseek(fp, 0, SEEK_SET);
        unsigned char *x = malloc(n + 1), *y = malloc(A_pjm_bound(n)), *u = malloc(n + 1);
        if (fread(x, 1, n, fp) != n) return 2;
        fclose(fp);
        int err = 0;
        const size_t z = A_pjm_enc_t(x, n, y, A_pjm_bound(n), preset, NULL, &err, 1);
        if (!z) { fprintf(stderr, "encode failed %s\n", argv[f]); return 3; }
        double ma = 1e30, mb = 1e30;
        double *r = malloc(sizeof(double) * (size_t)rounds);
        for (int k = 0; k < rounds; k++) {
            double c[2];
            for (int s = 0; s < 2; s++) {
                const int arm = (k & 1) ? 1 - s : s;
                memset(u, 0, n);
                const uint64_t t0 = cyc();
                const int rc = arm ? B_pjm_dec_t(y, z, u, n, 1) : A_pjm_dec_t(y, z, u, n, 1);
                const uint64_t t1 = cyc();
                if (rc || memcmp(u, x, n)) { fprintf(stderr, "decode mismatch arm %d %s\n", arm, argv[f]); return 3; }
                c[arm] = (double)(t1 - t0);
            }
            if (c[0] < ma) ma = c[0];
            if (c[1] < mb) mb = c[1];
            r[k] = c[1] / c[0];
            all[na] = r[k];
            wt[na++] = (double)n / rounds;
        }
        qsort(r, (size_t)rounds, sizeof *r, cmpd);
        printf("%s\t%zu\t%.2f\t%.2f\t%+.2f%%\t%+.2f%%\n", argv[f], n, ma / n, mb / n, 100 * (mb / ma - 1),
               100 * (r[rounds / 2] - 1));
        ta += ma; tb += mb; tn += (double)n;
        free(r); free(x); free(y); free(u);
    }
    /* weighted median of the paired ratios */
    size_t *idx = malloc(sizeof(size_t) * na);
    for (size_t i = 0; i < na; i++) idx[i] = i;
    for (size_t i = 1; i < na; i++) for (size_t j = i; j > 0 && all[idx[j - 1]] > all[idx[j]]; j--) { size_t t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
    double half = 0, acc = 0, med = 1;
    for (size_t i = 0; i < na; i++) half += wt[i];
    for (size_t i = 0; i < na; i++) { acc += wt[idx[i]]; if (acc >= half / 2) { med = all[idx[i]]; break; } }
    printf("TOTAL\t%.0f\t%.2f\t%.2f\t%+.2f%%\t%+.2f%%\n", tn, ta / tn, tb / tn, 100 * (tb / ta - 1), 100 * (med - 1));
    return 0;
}

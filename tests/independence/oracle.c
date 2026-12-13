/* Independent oracle for the suffix array, forward BWT and inverse BWT conventions (COMPAT_SPEC.md 2.1-2.2).
   Apache-2.0, Kolmo contributors. Written from the textbook definitions only (prefix doubling, Manber and Myers
   1993; LF mapping, Burrows and Wheeler 1994): slow but obviously correct, and used to check that the reference and
   any candidate agree with the definitions, not only with each other. */
#include "indep.h"
#include <stdlib.h>
#include <string.h>

/* Stable counting sort of idx[0..n) by key[idx[i]] in 0..K-1 into out. */
static void csort(const int32_t *idx, int32_t *out, const int32_t *key, int32_t n, int32_t K, int32_t *cnt) {
    memset(cnt, 0, ((size_t)K + 1) * sizeof(int32_t));
    for (int32_t i = 0; i < n; i++) cnt[key[idx[i]] + 1]++;
    for (int32_t k = 0; k < K; k++) cnt[k + 1] += cnt[k];
    for (int32_t i = 0; i < n; i++) out[cnt[key[idx[i]]]++] = idx[i];
}

int indep_oracle_sa(const uint8_t *T, int32_t *SA, int32_t n) {
    if (n <= 0) return 0;
    int32_t *rank = malloc(((size_t)n + 1) * sizeof(int32_t)), *k2 = malloc((size_t)n * sizeof(int32_t)),
            *tmp = malloc((size_t)n * sizeof(int32_t)), *nr = malloc((size_t)n * sizeof(int32_t)),
            *cnt = malloc(((size_t)n + 258) * sizeof(int32_t));
    if (!rank || !k2 || !tmp || !nr || !cnt) { free(rank); free(k2); free(tmp); free(nr); free(cnt); return -2; }
    for (int32_t i = 0; i < n; i++) { rank[i] = T[i]; tmp[i] = i; }
    csort(tmp, SA, rank, n, 256, cnt);
    /* ranks 1..: equal first bytes share a rank; 0 is reserved for "past the end" (a shorter suffix sorts first) */
    int32_t r = 1; nr[SA[0]] = 1;
    for (int32_t i = 1; i < n; i++) { if (T[SA[i]] != T[SA[i - 1]]) r++; nr[SA[i]] = r; }
    memcpy(rank, nr, (size_t)n * sizeof(int32_t));
    for (int64_t h = 1; r < n && h < n; h <<= 1) {
        for (int32_t i = 0; i < n; i++) k2[i] = i + h < n ? rank[i + h] : 0;
        for (int32_t i = 0; i < n; i++) tmp[i] = i;
        csort(tmp, nr, k2, n, r + 1, cnt);           /* by the second half, then stably by the first */
        csort(nr, SA, rank, n, r + 1, cnt);
        r = 1; tmp[SA[0]] = 1;
        for (int32_t i = 1; i < n; i++) {
            int32_t a = SA[i], b = SA[i - 1];
            if (rank[a] != rank[b] || k2[a] != k2[b]) r++;
            tmp[a] = r;
        }
        memcpy(rank, tmp, (size_t)n * sizeof(int32_t));
    }
    free(rank); free(k2); free(tmp); free(nr); free(cnt);
    return 0;
}

void indep_oracle_bwt_from_sa(const uint8_t *T, const int32_t *SA, int32_t n, int32_t r, uint8_t *U, int32_t *I) {
    /* rows 0..n of the sorted rotations of T$: row 0 is the suffix "$" (position n), row j >= 1 is SA[j - 1] */
    if (n == 0) { I[0] = 0; return; }
    int32_t o = 0;
    U[o++] = T[n - 1];                                   /* row 0: the character before "$" */
    for (int32_t j = 1; j <= n; j++) {
        int32_t p = SA[j - 1];
        if (p == 0) I[0] = j; else U[o++] = T[p - 1];
        if (p % r == 0) I[p / r] = j;
    }
}

int indep_oracle_unbwt(const uint8_t *U, int32_t n, int32_t index, uint8_t *T) {
    if (n == 0) return index == 0 ? 0 : -1;
    if (index < 1 || index > n) return -1;
    /* L has n + 1 rows: U with the end marker inserted at row `index`; the marker sorts before every byte */
    int32_t C[257]; memset(C, 0, sizeof C);
    for (int32_t i = 0; i < n; i++) C[U[i] + 1]++;
    C[0] = 1; for (int c = 0; c < 256; c++) C[c + 1] += C[c];          /* C[c]: rows whose first symbol is < c */
    int32_t *lf = malloc(((size_t)n + 1) * sizeof(int32_t)); if (!lf) return -2;
    int32_t seen[256]; memset(seen, 0, sizeof seen);
    for (int32_t row = 0, u = 0; row <= n; row++) {
        if (row == index) { lf[row] = 0; continue; }
        uint8_t c = U[u++]; lf[row] = C[c] + seen[c]++;
    }
    int32_t row = 0;
    for (int32_t k = n - 1; k >= 0; k--) {
        T[k] = U[row < index ? row : row - 1];
        row = lf[row];
    }
    free(lf);
    return 0;
}

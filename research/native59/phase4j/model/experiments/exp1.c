/* SPDX-License-Identifier: Apache-2.0
 *
 * exp1.c: EXPERIMENT RECORD, not part of the build. An estimator from the FIRST run of lane D (Claude, 2026-12-17),
 * copied unchanged below this comment from that run's scratch folder by the second run, which re-ran it for
 * DESIGN.md section 6.1.
 *
 * WHAT: candidate tests (K_CAND most recent symbols, each with its own contexts) before an 8-level byte tree.
 *       It is an ESTIMATOR, not a codec: it adds up -log2 of the model's own probabilities in floating point and
 *       prints, per block-sorted file, name, n, runs and estimated bytes (then per-class columns).
 * WHO:  first run of lane D wrote it and left no notes; the comment that follows this one is its own.
 * SOURCES: as pjm.c (it states none itself).
 */
/* exp1.c: lane D experiment 1 (scratch, not shipped). Integer model, cost estimated from the model's own
 * 16-bit probabilities. Variant switches by -D. Prints per file: n, runs, estimated bytes and class split. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef K_CAND
#define K_CAND 3
#endif
#ifndef MSH
#define MSH 14
#endif
#ifndef ARATE
#define ARATE 6
#endif
#ifndef LIM_A
#define LIM_A 30
#endif
#ifndef LIM_B
#define LIM_B 60
#endif
#ifndef LIM_T
#define LIM_T 255
#endif
#ifndef W0
#define W0 22000
#endif
#ifndef H2BITS
#define H2BITS 18
#endif

enum { C_CAND1, C_CAND2, C_CAND3, C_TREE, C_LEXP, C_LMANT, C_N };
static int16_t ST[4096];
static uint16_t SQ[2 * 2816 + 1];
static double COST[65537];
static uint32_t RC[1024];
static double cost[C_N];
static uint64_t nev[C_N];

static void tables(void) {
    for (int i = 0; i < 4096; i++) {
        double p = (i + 0.5) / 4096;
        int v = (int)lrint(log(p / (1 - p)) * 256);
        ST[i] = (int16_t)(v > 2047 ? 2047 : v < -2047 ? -2047 : v);
    }
    for (int x = -2816; x <= 2816; x++) {
        int v = (int)lrint(65536 / (1 + exp(-x / 256.0)));
        SQ[x + 2816] = (uint16_t)(v < 1 ? 1 : v > 65535 ? 65535 : v);
    }
    for (int p = 1; p <= 65536; p++) COST[p] = -log2(p / 65536.0);
    COST[0] = 16;
    for (int n = 0; n < 1024; n++) RC[n] = (uint32_t)(65536.0 * 2 / (2 * n + 3));
}
static inline uint32_t cupd(uint32_t v, int bit, unsigned lim) {
    uint32_t n = v & 1023;
    int32_t p = (int32_t)(v >> 10);
    int32_t t = bit ? (1 << 22) - 1 : 0;
    p += (int32_t)(((int64_t)(t - p) * RC[n]) >> 16);
    if (n < lim) n++;
    return (uint32_t)p << 10 | n;
}
#define CINIT ((uint32_t)(1 << 21) << 10)

#define NIN_MAX 8
typedef struct { int32_t w[NIN_MAX]; } WSet;
static inline void apm_init(uint16_t *a) {
    for (int i = 0; i < 33; i++) a[i] = SQ[(i - 16) * 128 + 2816];
}
/* one binary decision: nin counters, a weight set, an APM row; returns nothing (estimator) */
static inline void decide(int cls, uint32_t **cp, const unsigned *lim, int nin, WSet *ws, uint16_t *apm, int bit) {
    int st[NIN_MAX];
    int64_t dot = 0;
    for (int i = 0; i < nin; i++) {
        st[i] = ST[*cp[i] >> 20];
        dot += (int64_t)ws->w[i] * st[i];
    }
    int x = (int)(dot >> 16);
    if (x > 2815) x = 2815;
    if (x < -2815) x = -2815;
    int pm = SQ[x + 2816];
    int p = pm;
    if (apm) {
        int xa = x > 2047 ? 2047 : x < -2047 ? -2047 : x;
        int pos = (xa + 2048) * 32;
        int idx = pos >> 12, fr = pos & 4095;
        int pa = (apm[idx] * (4096 - fr) + apm[idx + 1] * fr) >> 12;
        p = (pm + 3 * pa + 2) >> 2;
        int t = bit ? 65535 : 0;
        apm[idx] += (t - apm[idx]) >> ARATE;
        apm[idx + 1] += (t - apm[idx + 1]) >> ARATE;
    }
    if (p < 1) p = 1;
    if (p > 65535) p = 65535;
    cost[cls] += bit ? COST[p] : COST[65536 - p];
    nev[cls]++;
    int err = (bit << 16) - pm;
    for (int i = 0; i < nin; i++) {
        ws->w[i] += (st[i] * err + (1 << (MSH - 1))) >> MSH;
        *cp[i] = cupd(*cp[i], bit, lim[i]);
    }
}
static inline unsigned rq(unsigned r) {
    return r <= 4 ? r - 1 : r <= 6 ? 4 : r <= 10 ? 5 : r <= 18 ? 6 : 7;
}
static inline unsigned lq(size_t L) {
    return L <= 2 ? (unsigned)L - 1 : L <= 4 ? 2 : L <= 8 ? 3 : L <= 16 ? 4 : L <= 32 ? 5 : L <= 128 ? 6 : 7;
}
static inline unsigned aq(uint32_t a) {
    return a <= 3 ? (a ? a - 1 : 0) : a <= 5 ? 3 : a <= 9 ? 4 : a <= 17 ? 5 : a <= 33 ? 6 : 7;
}
static inline uint32_t hash3(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    uint32_t h = (a * 0x9E3779B1u) ^ (b * 0x85EBCA6Bu) ^ (c * 0xC2B2AE35u) ^ (d * 0x27D4EB2Fu);
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return h >> (32 - H2BITS);
}

typedef struct {
    /* candidate decisions */
    uint32_t ca[K_CAND ? K_CAND : 1][8][8][8];       /* k, rq(r1), rq(r2), lq(L) */
    uint32_t cb[K_CAND ? K_CAND : 1][256][256];      /* k, s, cand */
    uint32_t cc[K_CAND ? K_CAND : 1][8][8][8];       /* k, aq(age), lastlen[c], lq(L) */
    uint32_t *cd;                                    /* hashed order-2 */
    WSet wc[K_CAND ? K_CAND : 1][8];
    uint16_t ac[K_CAND ? K_CAND : 1][256][33];
    /* tree */
    uint32_t t0[256];
    uint32_t t1[256][256];
    uint32_t *t2;
    WSet wt[256];
    uint16_t at[256][33];
    /* length exponent */
    uint32_t la[32][256][8];
    uint32_t lb[32][8][8];
    uint32_t lc[32][8][8];
    uint32_t *ld;
    WSet wl[32][8];
    uint16_t al[32][8][33];
    uint32_t lm[32][32][4];
} Model;

static void minit(Model *m) {
    memset(m, 0, sizeof *m);
    size_t h = (size_t)1 << H2BITS;
    m->cd = malloc(h * 4); m->t2 = malloc(h * 4); m->ld = malloc(h * 4);
    for (size_t i = 0; i < h; i++) m->cd[i] = m->t2[i] = m->ld[i] = CINIT;
#define FILL(a) for (size_t i = 0; i < sizeof(a) / 4; i++) ((uint32_t *)(a))[i] = CINIT
    FILL(m->ca); FILL(m->cb); FILL(m->cc); FILL(m->t0); FILL(m->t1); FILL(m->la); FILL(m->lb); FILL(m->lc); FILL(m->lm);
#define WFILL(a) for (size_t i = 0; i < sizeof(a) / sizeof(WSet); i++) for (int j = 0; j < NIN_MAX; j++) ((WSet *)(a))[i].w[j] = W0
    WFILL(m->wc); WFILL(m->wt); WFILL(m->wl);
#define AFILL(a) for (size_t i = 0; i < sizeof(a) / (33 * 2); i++) apm_init((uint16_t *)(a) + i * 33)
    AFILL(m->ac); AFILL(m->at); AFILL(m->al);
}

static double model(const uint8_t *x, size_t n, size_t *nruns) {
    Model *m = malloc(sizeof *m);
    minit(m);
    memset(cost, 0, sizeof cost);
    memset(nev, 0, sizeof nev);
    uint8_t q[256], lastlen[256] = {0};
    uint32_t lastrun[256] = {0};
    for (int i = 0; i < 256; i++) q[i] = (uint8_t)i;
    unsigned r1 = 1, r2 = 1;
    size_t at = 0, runs = 0;
    unsigned c = x[0], s = c, t = 0;
    size_t Lprev = 1;
    { unsigned r = c; memmove(q + 1, q, r); q[0] = (uint8_t)c; }
    double total = 8;
    unsigned r = 1;
    for (;;) {
        /* --- run length of symbol c (coded with rank r), previous run was of s with length Lprev --- */
        size_t L = 1;
        while (at + L < n && x[at + L] == c) L++;
        {
            unsigned e = 0;
            while ((L >> (e + 1)) != 0) e++;
            uint32_t age = (uint32_t)runs - lastrun[c];
            for (unsigned k = 0;; k++) {
                int bit = k < e;
                unsigned kk = k < 31 ? k : 31;
                uint32_t *cp[4] = {&m->la[kk][c][lastlen[c]], &m->lb[kk][rq(r)][lq(Lprev)], &m->lc[kk][aq(age)][rq(r1)],
                                   &m->ld[hash3(kk, s, c, 77)]};
                static const unsigned lim[4] = {LIM_B, LIM_A, LIM_A, LIM_B};
                decide(C_LEXP, cp, lim, 4, &m->wl[kk][rq(r)], m->al[kk][lastlen[c]], bit);
                if (!bit) break;
            }
            unsigned top = 1;
            for (unsigned j = e; j-- > 0;) {
                int bit = (L >> j) & 1;
                unsigned d = e - 1 - j; /* 0 for the first mantissa bit */
                uint32_t *cp = &m->lm[e < 31 ? e : 31][d < 31 ? d : 31][d < 2 ? top & 3 : 0];
                int p = (int)(*cp >> 16);
                if (p < 1) p = 1;
                if (p > 65535) p = 65535;
                cost[C_LMANT] += bit ? COST[p] : COST[65536 - p];
                nev[C_LMANT]++;
                *cp = cupd(*cp, bit, LIM_A);
                top = top * 2 + (unsigned)bit;
            }
        }
        runs++;
        lastlen[c] = (uint8_t)lq(L);
        lastrun[c] = (uint32_t)runs;
        at += L;
        if (at >= n) break;
        /* --- next head --- */
        t = s; s = c; r2 = r1; r1 = r;
        unsigned sym = x[at];
        unsigned rank = 1;
        while (q[rank] != sym) rank++;
        int done = 0;
        for (unsigned k = 1; k <= K_CAND && !done; k++) {
            unsigned cand = q[k];
            int bit = rank == k;
            uint32_t age = (uint32_t)runs - lastrun[cand];
            uint32_t *cp[4] = {&m->ca[k - 1][rq(r1)][rq(r2)][lq(L)], &m->cb[k - 1][s][cand],
                               &m->cc[k - 1][aq(age)][lastlen[cand]][lq(L)], &m->cd[hash3(k, s, q[1], q[2])]};
            static const unsigned lim[4] = {LIM_A, LIM_B, LIM_A, LIM_B};
            decide(C_CAND1 + (int)k - 1, cp, lim, 4, &m->wc[k - 1][rq(r1)], m->ac[k - 1][s], bit);
            if (bit) done = 1;
        }
        if (!done) {
            unsigned node = 1;
            for (int j = 7; j >= 0; j--) {
                int bit = (sym >> j) & 1;
                uint32_t *cp[3] = {&m->t0[node], &m->t1[s][node], &m->t2[hash3(node, s, t, 99)]};
                static const unsigned lim[3] = {LIM_T, LIM_B, LIM_B};
                decide(C_TREE, cp, lim, 3, &m->wt[node], m->at[node], bit);
                node = node * 2 + (unsigned)bit;
            }
        }
        r = rank;
        c = sym;
        memmove(q + 1, q, rank);
        q[0] = (uint8_t)c;
        Lprev = L;
    }
    for (int i = 0; i < C_N; i++) total += cost[i];
    *nruns = runs;
    free(m->cd); free(m->t2); free(m->ld); free(m);
    return total / 8 + 4;
}

int main(int argc, char **argv) {
    tables();
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        if (!f) { perror(argv[i]); return 2; }
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *x = malloc(n + 1);
        if (fread(x, 1, n, f) != n) return 2;
        fclose(f);
        size_t runs = 0;
        double b = n ? model(x, n, &runs) : 0;
        const char *nm = strrchr(argv[i], '/');
        printf("%s\t%zu\t%zu\t%.0f", nm ? nm + 1 : argv[i], n, runs, b);
        for (int k = 0; k < C_N; k++) printf("\t%.0f/%llu", cost[k] / 8, (unsigned long long)nev[k]);
        printf("\n");
        free(x);
    }
    return 0;
}

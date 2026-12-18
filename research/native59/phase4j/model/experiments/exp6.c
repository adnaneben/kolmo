/* SPDX-License-Identifier: Apache-2.0
 *
 * exp6.c: EXPERIMENT RECORD, not part of the build. An estimator from the FIRST run of lane D (Claude, 2026-12-17),
 * copied unchanged below this comment from that run's scratch folder by the second run, which re-ran it for
 * DESIGN.md section 6.8.
 *
 * WHAT: direct coding of run heads on a shaped tree with switches read from the environment, among them GATE (code from one confident counter) and SKIP.
 *       It is an ESTIMATOR, not a codec: it adds up -log2 of the model's own probabilities in floating point and
 *       prints, per block-sorted file, name, n, runs and estimated bytes (then per-class columns).
 * WHO:  first run of lane D wrote it and left no notes; the comment that follows this one is its own.
 * SOURCES: as pjm.c (it states none itself).
 */
/* exp2.c: lane D experiment 2 (scratch). Direct bitwise coding of run heads with symbol-domain contexts plus
 * recency (candidate) inputs; run length exponent/mantissa. Switches come from the environment so that
 * ablations need no rebuild. Estimator: cost from the model's own 16-bit probabilities. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int G(const char *name, int def) {
    const char *e = getenv(name);
    return e ? (int)strtol(e, NULL, 0) : def;
}
static int GATE, GATEN, SKIP, APMK; static uint64_t ngate, nskip;
static int TRV, TREE, FLOORSH, XS, AVSH, TMASK, LMASK, WSEL, ASEL, MSH, ARATE, LT0, LT0F, L1, L2, LR, LLA, LLB, H2BITS, W0, AMIX, WLSEL, ALSEL, MMODE;

enum { C_TREE, C_LEXP, C_LMANT, C_N };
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

#define NIN_MAX 12
typedef struct { int32_t w[NIN_MAX]; } WSet;
static inline void apm_init(uint16_t *a) {
    for (int i = 0; i < 33; i++) a[i] = SQ[(i - 16) * 128 + 2816];
}
static inline void decide(int cls, uint32_t **cp, const unsigned *lim, int nin, WSet *ws, uint16_t *apm, int bit, int gate) {
    int st[NIN_MAX];
    int64_t dot = 0;
    if (GATE && gate >= 0) {
        uint32_t v = *cp[gate];
        int p12 = (int)(v >> 20);
        if ((int)(v & 1023) >= GATEN && (p12 >= 4096 - GATE || p12 < GATE)) {
            int p = (int)(v >> 16);
            if (p < 16) p = 16;
            if (p > 65520) p = 65520;
            cost[cls] += bit ? COST[p] : COST[65536 - p];
            nev[cls]++; ngate++;
            *cp[gate] = cupd(v, bit, lim[gate]);
            return;
        }
    }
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
        int t = bit ? 65535 : 0;
        if (APMK) {
            idx = (pos + 2048) >> 12;
            p = (pm * (4 - AMIX) + AMIX * apm[idx] + 2) >> 2;
            apm[idx] += (t - apm[idx]) >> ARATE;
        } else {
            int pa = (apm[idx] * (4096 - fr) + apm[idx + 1] * fr) >> 12;
            p = (pm * (4 - AMIX) + AMIX * pa + 2) >> 2;
            apm[idx] += (t - apm[idx]) >> ARATE;
            apm[idx + 1] += (t - apm[idx + 1]) >> ARATE;
        }
    }
    if (p < 1) p = 1;
    if (p > 65535) p = 65535;
    cost[cls] += bit ? COST[p] : COST[65536 - p];
    nev[cls]++;
    int err = (bit << 16) - pm;
    if (SKIP && (err < SKIP && err > -SKIP)) { nskip++; return; }
    for (int i = 0; i < nin; i++) {
        ws->w[i] += (st[i] * err + (1 << (MSH - 1))) >> MSH;
        *cp[i] = cupd(*cp[i], bit, lim[i]);
    }
}
static int RCAP;
static inline unsigned rq(unsigned r) {
    if (RCAP) return r < 4 ? r - 1 : 3;
    return r <= 4 ? r - 1 : r <= 6 ? 4 : r <= 10 ? 5 : r <= 18 ? 6 : 7;
}
static inline unsigned lq(size_t L) {
    return L <= 2 ? (unsigned)L - 1 : L <= 4 ? 2 : L <= 8 ? 3 : L <= 16 ? 4 : L <= 32 ? 5 : L <= 128 ? 6 : 7;
}
static inline unsigned l3(size_t L) { return L == 1 ? 0 : L <= 3 ? 1 : 2; }
static inline unsigned aq(uint32_t a) {
    return a <= 3 ? (a ? a - 1 : 0) : a <= 5 ? 3 : a <= 9 ? 4 : a <= 17 ? 5 : a <= 33 ? 6 : 7;
}
static inline uint32_t hash4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    uint32_t h = (a * 0x9E3779B1u) ^ (b * 0x85EBCA6Bu) ^ (c * 0xC2B2AE35u) ^ (d * 0x27D4EB2Fu);
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return h >> (32 - H2BITS);
}


/* ---- tree shapes: 0 balanced (MSB first), 1 Huffman, 2 alphabetic weight-balanced ---- */
static uint32_t CW[256]; static uint8_t CL[256]; static uint8_t PATH[256][40]; static int NNODE;
static uint64_t TW[256];
static void assign(int lo, int hi, const int *syms, uint32_t cw, int d, const uint8_t *anc) {
    /* alphabetic: syms[lo..hi) in numeric order */
    if (hi - lo == 1) { int c = syms[lo]; CW[c] = cw; CL[c] = (uint8_t)d; memcpy(PATH[c], anc, (size_t)d); return; }
    uint64_t tot = 0; for (int i = lo; i < hi; i++) tot += TW[syms[i]];
    uint64_t acc = 0; int cut = lo + 1; uint64_t best = ~(uint64_t)0;
    for (int i = lo; i < hi - 1; i++) { acc += TW[syms[i]]; uint64_t dlt = acc * 2 > tot ? acc * 2 - tot : tot - acc * 2; if (dlt < best) { best = dlt; cut = i + 1; } }
    uint8_t a2[40]; memcpy(a2, anc, (size_t)d); a2[d] = (uint8_t)NNODE++;
    assign(lo, cut, syms, cw, d + 1, a2);
    assign(cut, hi, syms, cw | (1u << (31 - d)), d + 1, a2);
}
typedef struct { uint64_t w; int l, r, sym; } HN;
static void hassign(HN *h, int v, uint32_t cw, int d, const uint8_t *anc) {
    if (h[v].sym >= 0) { int c = h[v].sym; CW[c] = cw; CL[c] = (uint8_t)d; memcpy(PATH[c], anc, (size_t)d); return; }
    uint8_t a2[40]; memcpy(a2, anc, (size_t)d); a2[d] = (uint8_t)NNODE++;
    hassign(h, h[v].l, cw, d + 1, a2);
    hassign(h, h[v].r, cw | (1u << (31 - d)), d + 1, a2);
}
static void build_tree(const uint8_t *x, size_t n, int mode) {
    size_t hs[256] = {0}, runs = 0;
    for (size_t i = 0; i < n; i++) if (!i || x[i] != x[i - 1]) { hs[x[i]]++; runs++; }
    int syms[256], ns = 0; uint8_t anc[40];
    NNODE = 0;
    if (mode == 0) { for (int c = 0; c < 256; c++) { CW[c] = (uint32_t)c << 24; CL[c] = 8; for (int d = 0; d < 8; d++) PATH[c][d] = (uint8_t)((c | 256) >> (8 - d)); } NNODE = 256; return; }
    for (int c = 0; c < 256; c++) if (hs[c]) { syms[ns++] = c; TW[c] = hs[c] + (runs >> FLOORSH) + 1; }
    if (ns == 1) { CW[syms[0]] = 0; CL[syms[0]] = 0; return; }
    if (mode == 2) { assign(0, ns, syms, 0, 0, anc); return; }
    HN h[512]; int alive[256], na = ns, nh = 0;
    for (int i = 0; i < ns; i++) { h[nh] = (HN){TW[syms[i]], -1, -1, syms[i]}; alive[i] = nh++; }
    while (na > 1) {
        int a = 0, b = 1; if (h[alive[b]].w < h[alive[a]].w) { a = 1; b = 0; }
        for (int i = 2; i < na; i++) { if (h[alive[i]].w < h[alive[a]].w) { b = a; a = i; } else if (h[alive[i]].w < h[alive[b]].w) b = i; }
        h[nh] = (HN){h[alive[a]].w + h[alive[b]].w, alive[a], alive[b], -1};
        int lo = a < b ? a : b, hi = a < b ? b : a;
        alive[lo] = nh++; alive[hi] = alive[--na];
    }
    hassign(h, alive[0], 0, 0, anc);
}

typedef struct {
    uint32_t t0[256], t0f[256];
    uint32_t t1[256][256], t1f[256][256];
    uint32_t t1l[3][256][256];
    uint32_t *t2, *t3, *t2l;
    uint32_t tr[81][8][8];
    uint32_t trn[108][256];
    uint32_t tav[8][9][8];
    uint32_t tf[256][256];
    uint32_t *tfs;
    uint32_t lav[32][8][8];
    uint32_t *lfc;
    uint32_t lff[32][256];
    uint32_t trl[9][8][8][8];
    WSet wt[8192];
    uint16_t at[8192][33];
    uint32_t la[32][256][8];
    uint32_t lb[32][8][8];
    uint32_t lc[32][8][8];
    uint32_t *ld, *le;
    uint32_t lf[32][256];
    uint32_t lg[32][8][8];
    WSet wl[32 * 64];
    uint16_t al[32 * 256][33];
    uint32_t lm[32][32][4];
    uint32_t lmc[256][8][16];
} Model;

static void minit(Model *m) {
    memset(m, 0, sizeof *m);
    size_t h = (size_t)1 << H2BITS;
    uint32_t **hp[] = {&m->t2, &m->t3, &m->t2l, &m->ld, &m->le, &m->tfs, &m->lfc};
    for (int k = 0; k < 7; k++) {
        *hp[k] = malloc(h * 4);
        for (size_t i = 0; i < h; i++) (*hp[k])[i] = CINIT;
    }
#define FILL(a) for (size_t i = 0; i < sizeof(a) / 4; i++) ((uint32_t *)(a))[i] = CINIT
    FILL(m->t0); FILL(m->t0f); FILL(m->t1); FILL(m->t1f); FILL(m->t1l); FILL(m->tr); FILL(m->trl);
    FILL(m->trn); FILL(m->tav); FILL(m->tf); FILL(m->lav); FILL(m->lff); FILL(m->la); FILL(m->lb); FILL(m->lc); FILL(m->lf); FILL(m->lg); FILL(m->lm); FILL(m->lmc);
#define WFILL(a) for (size_t i = 0; i < sizeof(a) / sizeof(WSet); i++) for (int j = 0; j < NIN_MAX; j++) ((WSet *)(a))[i].w[j] = W0
    WFILL(m->wt); WFILL(m->wl);
#define AFILL(a) for (size_t i = 0; i < sizeof(a) / (33 * 2); i++) apm_init((uint16_t *)(a) + i * 33)
    AFILL(m->at); AFILL(m->al);
}

static double model(const uint8_t *x, size_t n, size_t *nruns) {
    Model *m = malloc(sizeof *m);
    minit(m);
    build_tree(x, n, TREE);
    memset(cost, 0, sizeof cost);
    memset(nev, 0, sizeof nev);
    uint8_t q[256], lastlen[256] = {0};
    uint32_t lastrun[256] = {0};
    for (int i = 0; i < 256; i++) q[i] = (uint8_t)i;
    unsigned r1 = 1;
    size_t at = 0, runs = 0;
    unsigned c = x[0], s = c, t = 0, u = 0;
    size_t Lprev = 1, Lprev2 = 1;
    { unsigned r = c; memmove(q + 1, q, r); q[0] = (uint8_t)c; }
    double total = 8;
    unsigned r = 1;
    size_t cnt[256] = {0};
    for (size_t i = 0; i < n; i++) cnt[x[i]]++;
    unsigned f = 0; size_t fend = 1 + cnt[0];
    unsigned avl = 0;
    for (;;) {
        size_t L = 1;
        while (at + L < n && x[at + L] == c) L++;
        {
            unsigned e = 0;
            while ((L >> (e + 1)) != 0) e++;
            uint32_t age = (uint32_t)runs - lastrun[c];
            while (at >= fend && f < 255) fend += cnt[++f];
            for (unsigned k = 0;; k++) {
                int bit = k < e;
                unsigned kk = k < 31 ? k : 31;
                uint32_t *cp[NIN_MAX];
                unsigned lim[NIN_MAX];
                int nin = 0;
#define LIN(bitno, ptr, l) if (LMASK >> (bitno) & 1) { cp[nin] = (ptr); lim[nin++] = (unsigned)(l); }
                LIN(0, &m->la[kk][c][lastlen[c]], LLB)
                LIN(1, &m->lb[kk][rq(r)][lq(Lprev)], LLA)
                LIN(2, &m->lc[kk][aq(age)][rq(r1)], LLA)
                LIN(3, &m->ld[hash4(kk, s, c, 77)], LLB)
                LIN(4, &m->lf[kk][c], 255)
                LIN(5, &m->le[hash4(kk, s, c, t + 1000)], LLB)
                LIN(6, &m->lg[kk][lq(Lprev)][lq(Lprev2)], LLA)
                LIN(7, &m->lav[kk][avl >> 5][lastlen[c]], LLA)
                LIN(8, &m->lfc[hash4(kk, f, c, 4242)], LLB)
                LIN(9, &m->lff[kk][f], LLB)
                unsigned ws = WLSEL == 0 ? rq(r) : WLSEL == 1 ? lastlen[c] : WLSEL == 2 ? lq(Lprev) : 0;
                unsigned as = ALSEL == 0 ? lastlen[c] : ALSEL == 1 ? c : ALSEL == 2 ? rq(r) * 8 + lq(Lprev) : 0;
                decide(C_LEXP, cp, lim, nin, &m->wl[kk * 64 + ws], ALSEL == 9 ? NULL : m->al[kk * 256 + as], bit, (LMASK & 1) ? 0 : -1);
                if (!bit) break;
            }
            unsigned top = 1;
            for (unsigned j = e; j-- > 0;) {
                int bit = (L >> j) & 1;
                unsigned d = e - 1 - j;
                uint32_t *cp = MMODE == 1 && e < 8 ? &m->lmc[c][e][top & 15] : &m->lm[e < 31 ? e : 31][d < 31 ? d : 31][d < 2 ? top & 3 : 0];
                int p = (int)(*cp >> 16);
                if (p < 1) p = 1;
                if (p > 65535) p = 65535;
                cost[C_LMANT] += bit ? COST[p] : COST[65536 - p];
                nev[C_LMANT]++;
                *cp = cupd(*cp, bit, (unsigned)LLA);
                top = top * 2 + (unsigned)bit;
            }
        }
        runs++;
        avl += (lq(L) * 32 - avl + 2) >> AVSH; if (avl > 255) avl = 255;
        lastlen[c] = (uint8_t)lq(L);
        lastrun[c] = (uint32_t)runs;
        at += L;
        if (at >= n) break;
        u = t; t = s; s = c; r1 = r;
        unsigned sym = x[at];
        while (at >= fend && f < 255) fend += cnt[++f];
        unsigned rank = 1;
        while (q[rank] != sym) rank++;
        {
            unsigned c1 = q[1], c2 = q[2], c3 = q[3];
            uint32_t cw = CW[sym];
            for (unsigned d = 0; d < CL[sym]; d++) {
                int bit = (cw >> (31 - d)) & 1;
                unsigned node = PATH[sym][d];
#define CSTATE(cc) ((CL[cc] > d && (d == 0 || ((CW[cc] ^ cw) >> (32 - d)) == 0)) ? 1 + ((CW[cc] >> (31 - d)) & 1) : 0)
                unsigned s1 = CSTATE(c1), s2 = CSTATE(c2), s3 = CSTATE(c3);
                unsigned s0 = XS ? CSTATE(s) : 0;
                unsigned dd = d < 7 ? d : 7;
                uint32_t *cp[NIN_MAX];
                unsigned lim[NIN_MAX];
                int nin = 0;
#define TIN(bitno, ptr, l) if (TMASK >> (bitno) & 1) { cp[nin] = (ptr); lim[nin++] = (unsigned)(l); }
                TIN(0, &m->t0[node], LT0)
                TIN(1, &m->t0f[node], LT0F)
                TIN(2, &m->t1[s][node], L1)
                TIN(3, &m->t1l[l3(L)][s][node], L1)
                TIN(4, &m->t2[hash4(node, s, t, 99)], L2)
                TIN(5, &m->t3[hash4(node, s, t, u + 500)], L2)
                TIN(6, TRV == 0 ? &m->tr[s0 * 27 + s1 * 9 + s2 * 3 + s3][dd][rq(r1)] : TRV == 1 ? &m->tr[s0 * 9 + s1 * 3 + s2][dd][rq(r1)] : TRV == 2 ? &m->trn[s0 * 9 + s1 * 3 + s2][node] : TRV == 3 ? &m->tr[s0 * 9 + s1 * 3 + s2][dd][lq(L)] : TRV == 4 ? &m->tr[s1 * 3 + s2][dd][rq(r1)] : TRV == 5 ? &m->trn[(s0 * 9 + s1 * 3 + s2) * 4 + (rq(r1) < 3 ? rq(r1) : 3)][node] : &m->trn[(s0 * 9 + s1 * 3 + s2) * 4 + (lq(L) < 3 ? lq(L) : 3)][node], LR)
                TIN(7, &m->trl[s1 * 3 + s2][dd][lq(L)][lastlen[c1]], LR)
                TIN(8, &m->t1f[s][node], LT0F)
                TIN(9, &m->t2l[hash4(node, s, t, l3(L) + 300)], L2)
                TIN(10, &m->tav[avl >> 5][s1 * 3 + s2][dd], LR)
                TIN(11, &m->tf[f][node], L1)
                TIN(12, &m->tfs[hash4(node, s, f, 808)], L2)
                int GIDX = -1; { int k2 = 0; for (int b2 = 0; b2 < 2; b2++) if (TMASK >> b2 & 1) k2++; if (TMASK & 4) GIDX = k2; }
                unsigned ws = WSEL == 0 ? node : WSEL == 1 ? dd * 9 + s1 * 3 + s2 : WSEL == 7 ? (dd * 9 + s1 * 3 + s2) * 8 + (avl >> 5) : WSEL == 9 ? node * 9 + s1 * 3 + s2 : 0;
                unsigned as = ASEL == 0 ? node : ASEL == 1 ? node * 9 + s1 * 3 + s2 : ASEL == 3 ? node * 27 + s0 * 9 + s1 * 3 + s2 : ASEL == 2 ? node * 8 + lq(L) : 0;
                decide(C_TREE, cp, lim, nin, &m->wt[ws], ASEL == 9 ? NULL : m->at[as], bit, GIDX);
            }
        }
        r = rank;
        c = sym;
        memmove(q + 1, q, rank);
        q[0] = (uint8_t)c;
        Lprev2 = Lprev;
        Lprev = L;
    }
    for (int i = 0; i < C_N; i++) total += cost[i];
    *nruns = runs;
    free(m->t2); free(m->t3); free(m->t2l); free(m->ld); free(m->le); free(m->tfs); free(m->lfc); free(m);
    return total / 8 + 4;
}

int main(int argc, char **argv) {
    TMASK = G("TMASK", 0x15); LMASK = G("LMASK", 0xf); WSEL = G("WSEL", 0); ASEL = G("ASEL", 0);
    MSH = G("MSH", 15); ARATE = G("ARATE", 6); LT0 = G("LT0", 255); LT0F = G("LT0F", 6); L1 = G("L1", 60);
    L2 = G("L2", 60); LR = G("LR", 60); LLA = G("LLA", 30); LLB = G("LLB", 60); H2BITS = G("H2BITS", 18);
    W0 = G("W0", 22000); AMIX = G("AMIX", 3); WLSEL = G("WLSEL", 0); ALSEL = G("ALSEL", 0); MMODE = G("MMODE", 0);
    GATE = G("GATE", 0); GATEN = G("GATEN", 8); SKIP = G("SKIP", 0); APMK = G("APMK", 0);
    TRV = G("TRV", 0); RCAP = G("RCAP", 0); TREE = G("TREE", 2); FLOORSH = G("FLOORSH", 12); XS = G("XS", 0); AVSH = G("AVSH", 2);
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
        printf("\tgate %llu skip %llu", (unsigned long long)ngate, (unsigned long long)nskip); ngate = nskip = 0;
        printf("\n");
        free(x);
    }
    return 0;
}

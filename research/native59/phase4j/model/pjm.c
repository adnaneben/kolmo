/* SPDX-License-Identifier: Apache-2.0
 *
 * pjm.c: second-stage model for one block-sorted block ("PJM", phase 4J model probe).
 *
 * WHAT: see pjm.h for the interface and DESIGN.md for the reasoning, the measurements and what was rejected.
 * WHO:  Claude, 2026-12-17, lane D of the native codec performance programme. New code, written from the
 *       published literature only; it contains no code from Codex and none from any compression library.
 * HISTORY: two runs of lane D on 2026-12-17. The first wrote this file, pjm.h, pjbwt.c and pjdrive.c and stopped
 *       before tests, notes or a commit. The second (this hand-over) found them untracked in the lane's folder,
 *       read every line, reproduced every size the first run had recorded, added the tests, the diagnostic
 *       counters (PJ_STATS), the default of pjm_enc and the notes, and changed nothing in the model itself. The
 *       design and the constants are therefore the first run's; DESIGN.md says which of its claims the second
 *       run re-measured and which it did not.
 * SOURCES (ideas, not code):
 *   - Run heads and run lengths as separate events: Fenwick, "Block sorting text compression", ACSC 1996;
 *     Abel, "Post BWT stages of the Burrows-Wheeler compression algorithm", SPE 40(9), 2010 (lengths as
 *     exponent and mantissa in their own contexts).
 *   - Binary decisions over an alphabet tree; alphabetic (order-preserving) trees built by weight bisection:
 *     Gilbert and Moore 1959; Mehlhorn, "A best possible bound for the weighted path length of binary search
 *     trees", SIAM J. Comput. 6(2), 1977 (the bisection rule).
 *   - Adaptive probability counters whose rate falls as 1/(n+1.5) to a floor, logistic mixing of several
 *     predictions with learned weights, and the final interpolated probability map (SSE/APM): Mahoney,
 *     "Adaptive weighing of context models for lossless data compression", 2005, and "Data Compression
 *     Explained", 2010, sections 4.3 and 5.5.
 *   - Carry-less binary arithmetic coder over a 32-bit interval: same reference, section 3.2; Codex's
 *     phase4b/runs.h uses the same family with 12-bit probabilities.
 * What is specific to this file (not taken from any library): the choice to code each run head directly as a
 * symbol on a per-block alphabetic tree instead of a recency rank, the "recency state" contexts (where the
 * current symbol and the last three other symbols sit relative to the tree node), every context set, table size
 * and constant. DESIGN.md says why each was chosen and what it measured.
 *
 * STREAM (version 1):
 *   byte 0        0x40 | shaped<<2 | preset            (preset 0 lite, 1 mix, 2 fast, 3 strong)
 *   byte 1..      one arithmetic-coded stream, ended by the coder's 4-byte flush:
 *                 [shaped only] 256 leaf depths (5 bits each, 0 = symbol absent)
 *                 first symbol (8 bits at probability 1/2)
 *                 then, until n bytes are covered:  run length of the current symbol ; next run head
 *
 * NOTE FOR READERS: one function (pjm_code) is both the encoder and the decoder; `dec` and `preset` are
 * compile-time constants at each call site, so the compiler emits specialised copies. That keeps the two
 * directions in step by construction: there is no second copy of the model to drift.
 * Signed right shifts of negative values are used and must be arithmetic (true of every compiler Kolmo supports).
 */
#include "pjm.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define PJM_INLINE static inline __attribute__((always_inline))
#else
#define PJM_INLINE static inline
#endif

/* ------------------------------------------------------------------------------------------------------------
 * Constants. Every one of them was chosen on the development panel (DESIGN.md, "Constants").
 * ---------------------------------------------------------------------------------------------------------- */
enum {
    NODES = 256,         /* an alphabet of at most 256 leaves has at most 255 inner nodes */
    MAX_DEPTH = 24,      /* deepest leaf the stream format can describe (5-bit depths) */
    SHAPE_MIN = 1 << 17, /* below this many bytes the tree is the plain 8-level byte tree: no header to pay for */
    FLOOR_SHIFT = 12,    /* tree weights are floored at runs/4096 so that no leaf sits absurdly deep */
    T2_BITS = 18,        /* slots of the hashed "pair of previous symbols" table */
    LK = 32,             /* length-exponent steps with their own contexts */
    T0_SHIFT = 3,        /* fixed-rate 16-bit counters: step = distance >> shift */
    TR_SHIFT = 6,
    LIM_T1 = 60,         /* count limits = adaptation floors: the rate settles at 1/(limit+1.5) */
    LIM_T2 = 60,
    LIM_LA = 60,
    LIM_LB = 30,
    LIM_LM = 30,
    LIM_HD = 30,
    MIX_SHIFT = 15,      /* mixer learning rate */
    APM_RATE = 6,        /* the final probability map moves 1/64 of the way per decision */
    APM_KNOTS = 45,      /* its knots: stretched probability -2816..2816 in steps of 128 */
    SKIP_ERR = 1300,     /* a decision predicted right to within 1300/65536 updates only the final map */
    AUTO_RUNS_NUM = 7,   /* PJM_AUTO: a block with more than 7 runs per 10 bytes takes the mix preset */
    AUTO_RUNS_DEN = 10,
    W_INIT = 22000       /* initial mixer weight, 65536 = 1.0 */
};
#define CTR_INIT 0x80000000u /* adaptive counter word: probability 1/2 (22 bits), count 0 (10 bits) */

/* ------------------------------------------------------------------------------------------------------------
 * Model state: one allocation, fixed size.
 * ---------------------------------------------------------------------------------------------------------- */
/* Everything a head decision needs that depends on the tree node alone sits in one 32-byte record, so that the
 * hot loop addresses it from one pointer. */
typedef struct {
    uint16_t child[2]; /* < 256: inner node; >= 256: leaf for symbol value-256; 0xFFFF while building */
    uint16_t t0;       /* fast fixed-rate counter by node alone: which symbols were heads a moment ago */
    uint16_t dcls;     /* depth class of the node: min(depth, 7) */
    int32_t w[4];      /* mixing weights of this node */
    uint32_t pad[2];
} Node;

typedef struct {
    uint32_t cw[256];         /* code word of each symbol, left-aligned in 32 bits */
    uint8_t cl[256];          /* its length in bits = leaf depth; 0 = absent */
    uint8_t ins[NODES][256];  /* where symbol c is relative to node v: 0 not below, 1 below-left, 2 below-right */
} Tree;

/* CLAUDE 2026-12-17 (lane E): fields reordered (no field changed, so the bytes do not change): every table that
 * all presets initialise comes first, then the fast/strong final maps (apl, apt), then strong's tr and t2 last.
 * Why: the initialisation touches exactly the tables a preset uses, and the frame puts the state behind the
 * column inside its sort-order buffer (phase4j/frame.c, encode_column_j()), where the first part of the state
 * overlaps memory the sort has already touched. With the tables a preset leaves untouched (t2's unused slots,
 * apt and apl for lite and mix) at the end, as much as possible of what is touched lies in that overlap. On
 * esc50 (441 KB) the strong preset's encoder peak went from 5.18 MB with lane D's order to the figure in
 * CHANGES.md. Lane D's order was: st, sq, rc, tree, nd, t1, t2, tr, apt, la, lb, wl, apl, lm, hd. */
typedef struct {
    /* O(1) tables, rebuilt per call by integer arithmetic (identical on every CPU) */
    int16_t st[4096];          /* stretch: ln(p/(1-p)) in 1/256 units, by 12-bit probability */
    uint16_t sq[2 * 2816 + 1]; /* squash: 16-bit probability by stretched value -2816..2816 */
    uint32_t rc[1024];         /* 65536/(n+1.5): the step of an adaptive counter that has seen n decisions */
    Tree tree;
    /* run-head model */
    Node nd[NODES];                 /* children, the by-node counter and the mixing weights */
    uint32_t t1[256][NODES];        /* by current symbol and node: what follows this symbol */
    /* run-length model */
    uint32_t la[LK][256][8];        /* by step, symbol, class of that symbol's previous run length */
    uint32_t lb[LK][4][8];          /* by step, rank class of this head, class of the previous run's length */
    int32_t wl[LK][4][2];
    uint32_t lm[32][32][4];         /* mantissa bits: by exponent, bit index, the bits above (first two only) */
    uint32_t hd[2][32];             /* header: leaf depths */
    /* CLAUDE 2026-12-17 (lane E): log2 of the slots of t2 actually used for this block (t2_bits()) */
    unsigned t2bits;
    /* fast and strong only */
    uint16_t apl[8][256][APM_KNOTS]; /* final map for the first 8 steps, by symbol */
    uint16_t apt[NODES * 27][APM_KNOTS]; /* final map by node and recency state of 3 symbols (run heads) */
    /* strong only */
    uint16_t tr[81][8][4];          /* by recency state of 4 symbols, depth class, rank class of current head */
    uint32_t t2[1 << T2_BITS];      /* by hash(current symbol, previous symbol) + node */
} State;

size_t pjm_state_bytes(void) { return sizeof(State); }
size_t pjm_bound(size_t n) { return n + n / 8 + 1024; }

/* Logistic function at -2816, -2688, ... +2816 (in 1/256 units), as 16-bit probabilities. These 45 numbers are
 * round(65536/(1+exp(-x/256))) clamped to 1..65535: mathematics, not a library's table. They are also the
 * initial contents of every final-map row (the identity map). */
static const uint16_t SQ_KNOT[APM_KNOTS] = {
    1,     2,     3,     5,     8,     13,    22,    36,    60,    98,    162,   267,   439,   720,   1179,
    1921,  3108,  4971,  7812,  11955, 17625, 24743, 32768, 40793, 47911, 53581, 57724, 60565, 62428, 63615,
    64357, 64816, 65097, 65269, 65374, 65438, 65476, 65500, 65514, 65523, 65528, 65531, 65533, 65534, 65535};

static void tables_init(State *S) {
    for (int x = -2816; x <= 2816; x++) {
        int u = x + 2816, i = u >> 7, f = u & 127;
        int v = i >= 44 ? SQ_KNOT[44] : (SQ_KNOT[i] * (128 - f) + SQ_KNOT[i + 1] * f + 64) >> 7;
        S->sq[u] = (uint16_t)v;
    }
    /* stretch is the inverse of squash, found by walking squash upwards once (Mahoney's construction) */
    int pi = 0;
    for (int x = -2047; x <= 2047; x++) {
        int v = S->sq[x + 2816] >> 4;
        for (int j = pi; j <= v; j++) S->st[j] = (int16_t)x;
        if (v + 1 > pi) pi = v + 1;
    }
    for (int j = pi; j < 4096; j++) S->st[j] = 2047;
    for (int n = 0; n < 1024; n++) S->rc[n] = (uint32_t)(131072 / (2 * n + 3));
}

static void fill32(uint32_t *p, size_t count, uint32_t v) {
    for (size_t i = 0; i < count; i++) p[i] = v;
}
static void fill16(uint16_t *p, size_t count, uint16_t v) {
    for (size_t i = 0; i < count; i++) p[i] = v;
}
static void apm_fill(uint16_t (*rows)[APM_KNOTS], size_t count) {
    for (size_t r = 0; r < count; r++) memcpy(rows[r], SQ_KNOT, sizeof SQ_KNOT);
}
/* CLAUDE 2026-12-17 (lane E): the strong preset's hashed table t2 uses 2^t2_bits(n) of its 2^18 slots: 2^16
 * (256 KiB) for blocks of at most 512 KiB, 2^17 up to 1 MiB, all 2^18 (lane D's model, same bytes) above. Reason:
 * the frame (lane E) must keep the encoder's peak memory at or below codec 18's on every panel file. The model
 * state is touched in full by its initialisation, and on the panel's files of 16 KB to 441 KB the whole 1 MiB
 * table put the strong preset 0.1 to 1.7 MB above codec 18 (4.3 MB against 4.2 MB on the 16 KB files, 6.5 MB
 * against 4.8 MB on esc50). 2^16 slots is still at least one per 8 bytes of such a block (lane D's 2^18 is one
 * per 128 bytes of a 32 MiB block). The change in bytes is in CHANGES.md. Both directions compute the same value
 * from n. */
static unsigned t2_bits(size_t n) {
    return n <= ((size_t)1 << 19) ? 16u : n <= ((size_t)1 << 20) ? 17u : (unsigned)T2_BITS;
}
static void model_init(State *S, int preset, size_t n) {
    fill32(&S->t1[0][0], 256 * NODES, CTR_INIT);
    S->t2bits = t2_bits(n); /* CLAUDE 2026-12-17 (lane E) */
    if (preset == PJM_STRONG) {
        fill32(S->t2, (size_t)1 << S->t2bits, CTR_INIT); /* CLAUDE 2026-12-17 (lane E): was 1 << T2_BITS */
        fill16(&S->tr[0][0][0], 81 * 8 * 4, 32768);
    }
    fill32(&S->la[0][0][0], LK * 256 * 8, CTR_INIT);
    fill32(&S->lb[0][0][0], LK * 4 * 8, CTR_INIT);
    fill32(&S->lm[0][0][0], 32 * 32 * 4, CTR_INIT);
    fill32(&S->hd[0][0], 2 * 32, CTR_INIT);
    for (int v = 0; v < NODES; v++) {
        S->nd[v].t0 = 32768;
        for (int i = 0; i < 4; i++) S->nd[v].w[i] = W_INIT;
    }
    for (int k = 0; k < LK; k++)
        for (int r = 0; r < 4; r++) S->wl[k][r][0] = S->wl[k][r][1] = W_INIT;
    if (preset >= PJM_FAST) {
        apm_fill(S->apt, NODES * 27);
        apm_fill(&S->apl[0][0], 8 * 256);
    }
}

/* ------------------------------------------------------------------------------------------------------------
 * Symbol tree. The stream carries only the leaf depths, in symbol order; an alphabetic prefix code is fully
 * determined by them. tree_from_depths is the single builder for both directions and also the validator.
 * ---------------------------------------------------------------------------------------------------------- */
static int tree_from_depths(State *S, const uint8_t *depth) {
    Tree *T = &S->tree;
    for (int v = 0; v < NODES; v++) {
        S->nd[v].child[0] = S->nd[v].child[1] = 0xFFFF;
        S->nd[v].dcls = 0;
    }
    memset(T->ins, 0, sizeof T->ins);
    uint64_t next = 0;  /* first code word not yet used, as a 32-bit binary fraction */
    unsigned nodes = 1; /* node 0 is the root */
    for (unsigned c = 0; c < 256; c++) {
        unsigned d = depth[c];
        T->cl[c] = (uint8_t)d;
        T->cw[c] = 0;
        if (!d) continue;
        if (d > MAX_DEPTH || (next >> 32) || (next & ((1ull << (32 - d)) - 1))) return -1;
        uint32_t cw = (uint32_t)next;
        unsigned v = 0;
        for (unsigned k = 0; k < d; k++) {
            unsigned bit = (cw >> (31 - k)) & 1;
            T->ins[v][c] = (uint8_t)(1 + bit);
            unsigned nx = S->nd[v].child[bit];
            if (k == d - 1) {
                if (nx != 0xFFFF) return -1;
                S->nd[v].child[bit] = (uint16_t)(256 + c);
            } else {
                if (nx == 0xFFFF) {
                    if (nodes == NODES) return -1;
                    nx = nodes++;
                    S->nd[v].child[bit] = (uint16_t)nx;
                    S->nd[nx].dcls = (uint16_t)(k + 1 < 7 ? k + 1 : 7);
                } else if (nx >= 256) {
                    return -1;
                }
                v = nx;
            }
        }
        T->cw[c] = cw;
        next += 1ull << (32 - d);
    }
    return next == (1ull << 32) ? 0 : -1; /* the code must be complete: every inner node has two children */
}

/* Weight bisection: split the symbols lo..hi-1 (in symbol order) where the two halves weigh most alike. */
static void bisect(const uint64_t *w, const int *syms, int lo, int hi, unsigned d, uint8_t *depth, unsigned *deepest) {
    if (hi - lo == 1) {
        depth[syms[lo]] = (uint8_t)(d > 255 ? 255 : d);
        if (d > *deepest) *deepest = d;
        return;
    }
    uint64_t total = 0, acc = 0, best = ~(uint64_t)0;
    for (int i = lo; i < hi; i++) total += w[syms[i]];
    int cut = lo + 1;
    for (int i = lo; i < hi - 1; i++) {
        acc += w[syms[i]];
        uint64_t gap = acc * 2 > total ? acc * 2 - total : total - acc * 2;
        if (gap < best) { best = gap; cut = i + 1; }
    }
    bisect(w, syms, lo, cut, d + 1, depth, deepest);
    bisect(w, syms, cut, hi, d + 1, depth, deepest);
}
/* Encoder only: count run heads, choose the leaf depths. Returns 1 when a shaped tree is used. */
static int choose_depths(const uint8_t *x, size_t n, uint8_t *depth, uint64_t *run_count) {
    memset(depth, 8, 256);
    uint64_t w[256] = {0}, runs = 0;
    unsigned prev = 256;
    for (size_t i = 0; i < n; i++) {
        unsigned c = x[i];
        if (c != prev) { w[c]++; runs++; prev = c; }
    }
    *run_count = runs;
    if (n < SHAPE_MIN) return 0;
    int syms[256], ns = 0;
    for (int c = 0; c < 256; c++)
        if (w[c]) { syms[ns++] = c; w[c] += (runs >> FLOOR_SHIFT) + 1; }
    if (ns < 2) return 0;
    uint8_t shaped[256] = {0};
    unsigned deepest = 0;
    bisect(w, syms, 0, ns, 0, shaped, &deepest);
    if (deepest > MAX_DEPTH) return 0;
    memcpy(depth, shaped, 256);
    return 1;
}

/* ------------------------------------------------------------------------------------------------------------
 * Arithmetic coder: 32-bit interval [lo, hi], no carries. p1 is P(bit = 1) in 1/65536 units, 1..65535.
 * ---------------------------------------------------------------------------------------------------------- */
typedef struct {
    uint32_t lo, hi, code;
    const uint8_t *in;
    uint8_t *out;
    size_t pos, lim; /* pos may run past lim: the encoder then reports "does not fit", the decoder "malformed" */
} Coder;

/* Diagnostic build only (-DPJ_STATS, see build.sh: pjdrive-stats): the encoder adds up the ideal code length of
 * every decision by class (tree header, first length step, later length steps, mantissa bits, tree depth 0..11+)
 * and pjm_enc_preset prints the split on stderr. It uses floating point and static counters, so it is neither
 * thread-safe nor part of the codec; the coded bytes are the same with and without it. */
#ifdef PJ_STATS
#include <math.h>
#include <stdio.h>
static double pj_bits[16];
static unsigned long long pj_cnt[16];
static int pj_cls;
#define PJ_CLS(k) (pj_cls = (k))
#else
#define PJ_CLS(k) ((void)0)
#endif
PJM_INLINE int coder_bit(Coder *c, uint32_t p1, int bit, const int dec) {
    uint32_t cut = c->lo + (uint32_t)(((uint64_t)(c->hi - c->lo) * p1) >> 16);
    if (dec) bit = c->code <= cut;
#ifdef PJ_STATS
    if (!dec) { pj_bits[pj_cls] -= log2((bit ? p1 : 65536 - p1) / 65536.0); pj_cnt[pj_cls]++; }
#endif
    if (bit) c->hi = cut;
    else c->lo = cut + 1;
    while (((c->lo ^ c->hi) >> 24) == 0) {
        if (dec) {
            c->code = c->code << 8 | (c->pos < c->lim ? c->in[c->pos] : 0u);
        } else if (c->pos < c->lim) {
            c->out[c->pos] = (uint8_t)(c->lo >> 24);
        }
        c->pos++;
        c->lo <<= 8;
        c->hi = c->hi << 8 | 255u;
    }
    return bit;
}

/* ------------------------------------------------------------------------------------------------------------
 * Probability counters.
 *   adaptive: one 32-bit word, probability that the bit is 1 (22 bits) and a count (10 bits); the step is
 *             1/(count+1.5) of the distance, so a fresh context learns at once and an old one settles.
 *   fixed:    a 16-bit probability moved by distance >> shift; for small context sets visited all the time.
 * ---------------------------------------------------------------------------------------------------------- */
PJM_INLINE uint32_t ctr_update(const State *S, uint32_t v, int bit, uint32_t limit) {
    uint32_t n = v & 1023;
    int32_t p = (int32_t)(v >> 10);
    int32_t target = bit ? 0x3FFFFF : 0;
    p += (int32_t)(((int64_t)(target - p) * (int64_t)S->rc[n]) >> 16);
    n += n < limit;
    return (uint32_t)p << 10 | n;
}
PJM_INLINE uint16_t fix_update(uint16_t p, int bit, const int shift) {
    int target = bit ? 65535 : 0;
    return (uint16_t)((int)p + ((target - (int)p) >> shift));
}
/* A decision predicted by one adaptive counter alone (header, mantissa bits). */
PJM_INLINE int direct_bit(const State *S, Coder *c, uint32_t *ctr, uint32_t limit, int bit, const int dec) {
    uint32_t p1 = *ctr >> 16;
    if (p1 < 1) p1 = 1;
    bit = coder_bit(c, p1, bit, dec);
    *ctr = ctr_update(S, *ctr, bit, limit);
    return bit;
}

/* ------------------------------------------------------------------------------------------------------------
 * Mixed decisions: several counters, stretched, weighted and summed (logistic mixing), then refined.
 * ---------------------------------------------------------------------------------------------------------- */
PJM_INLINE int clamp_x(int64_t dot) {
    int x = (int)(dot >> 16);
    if (x > 2815) x = 2815;
    if (x < -2815) x = -2815;
    return x;
}
/* The last two steps of every mixed decision. x is the mixed prediction in the stretched domain, clamped to
 * -2815..2815. The final map `apm` (APM_KNOTS knots, linear interpolation) refines it; the coded probability is
 * the mean of the mixed and the refined one; the two knots used then move towards the coded bit. Returns the bit
 * and, through *err, the mixer's own error in 1/65536 units. apm may be NULL (no refinement). */
PJM_INLINE int refine_and_code(const State *S, Coder *c, int x, uint16_t *apm, int bit, int *err, const int dec) {
    const int pm = S->sq[x + 2816];
    if (apm) {
        const int u = x + 2816, idx = u >> 7, fr = u & 127;
        const int a0 = apm[idx], a1 = apm[idx + 1];
        const int pa = a0 + (((a1 - a0) * fr) >> 7);
        bit = coder_bit(c, (uint32_t)((pm + pa + 1) >> 1), bit, dec);
        const int target = bit ? 65535 : 0;
        apm[idx] = (uint16_t)(a0 + ((target - a0) >> APM_RATE));
        apm[idx + 1] = (uint16_t)(a1 + ((target - a1) >> APM_RATE));
    } else {
        bit = coder_bit(c, (uint32_t)pm, bit, dec);
    }
    *err = (bit << 16) - pm;
    return bit;
}
/* Mixer weight step. Unsigned addition: a hostile stream must not be able to cause signed overflow. */
PJM_INLINE int32_t w_step(int32_t w, int st, int err) {
    return (int32_t)((uint32_t)w + (uint32_t)((st * err + (1 << (MIX_SHIFT - 1))) >> MIX_SHIFT));
}
/* Run-head decision, strong preset: four predictions (pjm_code says what each context is). */
PJM_INLINE int head_bit4(State *S, Coder *c, uint16_t *p0, uint32_t *p1, uint32_t *p2, uint16_t *p3, int32_t *w,
                         uint16_t *apm, int bit, const int dec) {
    const int s0 = S->st[*p0 >> 4], s1 = S->st[*p1 >> 20], s2 = S->st[*p2 >> 20], s3 = S->st[*p3 >> 4];
    const int x = clamp_x((int64_t)w[0] * s0 + (int64_t)w[1] * s1 + (int64_t)w[2] * s2 + (int64_t)w[3] * s3);
    int err;
    bit = refine_and_code(S, c, x, apm, bit, &err, dec);
    if (err >= SKIP_ERR || err <= -SKIP_ERR) {
        w[0] = w_step(w[0], s0, err);
        w[1] = w_step(w[1], s1, err);
        w[2] = w_step(w[2], s2, err);
        w[3] = w_step(w[3], s3, err);
        *p0 = fix_update(*p0, bit, T0_SHIFT);
        *p1 = ctr_update(S, *p1, bit, LIM_T1);
        *p2 = ctr_update(S, *p2, bit, LIM_T2);
        *p3 = fix_update(*p3, bit, TR_SHIFT);
    }
    return bit;
}
/* Run-head decision, fast preset: two predictions. */
PJM_INLINE int head_bit2(State *S, Coder *c, uint16_t *p0, uint32_t *p1, int32_t *w, uint16_t *apm, int bit,
                         const int dec) {
    const int s0 = S->st[*p0 >> 4], s1 = S->st[*p1 >> 20];
    const int x = clamp_x((int64_t)w[0] * s0 + (int64_t)w[1] * s1);
    int err;
    bit = refine_and_code(S, c, x, apm, bit, &err, dec);
    if (err >= SKIP_ERR || err <= -SKIP_ERR) {
        w[0] = w_step(w[0], s0, err);
        w[1] = w_step(w[1], s1, err);
        *p0 = fix_update(*p0, bit, T0_SHIFT);
        *p1 = ctr_update(S, *p1, bit, LIM_T1);
    }
    return bit;
}
/* Run-head decision, lite preset: the same two predictions with fixed weights 1/2 and 1/2, no final map and
 * nothing learned but the two counters. */
PJM_INLINE int head_bit_lite(State *S, Coder *c, uint16_t *p0, uint32_t *p1, int bit, const int dec) {
    const int x = (S->st[*p0 >> 4] + S->st[*p1 >> 20]) >> 1;
    bit = coder_bit(c, S->sq[x + 2816], bit, dec);
    *p0 = fix_update(*p0, bit, T0_SHIFT);
    *p1 = ctr_update(S, *p1, bit, LIM_T1);
    return bit;
}
/* Run-length exponent decision: two predictions. */
PJM_INLINE int len_bit(State *S, Coder *c, uint32_t *p0, uint32_t *p1, int32_t *w, uint16_t *apm, int bit,
                       const int dec) {
    const int s0 = S->st[*p0 >> 20], s1 = S->st[*p1 >> 20];
    const int x = clamp_x((int64_t)w[0] * s0 + (int64_t)w[1] * s1);
    int err;
    bit = refine_and_code(S, c, x, apm, bit, &err, dec);
    if (err >= SKIP_ERR || err <= -SKIP_ERR) {
        w[0] = w_step(w[0], s0, err);
        w[1] = w_step(w[1], s1, err);
        *p0 = ctr_update(S, *p0, bit, LIM_LA);
        *p1 = ctr_update(S, *p1, bit, LIM_LB);
    }
    return bit;
}

/* Run-length class used as context: 1, 2, 3-4, 5-8, 9-16, 17-32, 33-128, longer. */
PJM_INLINE unsigned len_class(uint32_t L) {
    return L <= 2 ? L - 1 : L <= 4 ? 2 : L <= 8 ? 3 : L <= 16 ? 4 : L <= 32 ? 5 : L <= 128 ? 6 : 7;
}

/* ------------------------------------------------------------------------------------------------------------
 * The model, both directions. Returns 0 on success. enc: x is the input. dec: x is the output buffer.
 * ---------------------------------------------------------------------------------------------------------- */
PJM_INLINE int pjm_code(State *S, Coder *c, uint8_t *x, size_t n, const int preset, const int shaped, const int dec) {
    Tree *T = &S->tree;
    /* --- header: leaf depths --- */
    if (shaped) {
        uint8_t depth[256];
        unsigned before = 0;
        for (unsigned s = 0; s < 256; s++) {
            unsigned d = dec ? 0 : T->cl[s], node = 1;
            for (int j = 4; j >= 0; j--) {
                PJ_CLS(0);
                int bit = direct_bit(S, c, &S->hd[before][node], LIM_HD, (int)((d >> j) & 1), dec);
                node = node * 2 + (unsigned)bit;
            }
            depth[s] = (uint8_t)(node - 32);
            before = depth[s] != 0;
        }
        if (dec && tree_from_depths(S, depth)) return -1;
    }
    /* --- first symbol --- */
    unsigned cur = dec ? 0 : x[0];
    {
        unsigned v = 0;
        for (int j = 7; j >= 0; j--) v = v * 2 + (unsigned)coder_bit(c, 32768, (int)((cur >> j) & 1), dec);
        cur = v;
    }
    if (T->cl[cur] == 0) return -1; /* the first symbol is a run head, so it has a leaf */

    /* recency list: cur, then the three most recent other symbols c1, c2, c3;
     * rcls = which of them cur was when it was coded (0, 1, 2) or 3 for "none of them" */
    unsigned c1 = cur, c2 = cur, c3 = cur, rcls = 0;
    uint8_t lastlen[256]; /* class of the length of each symbol's previous run */
    memset(lastlen, 0, sizeof lastlen);
    unsigned prevlen_cls = 0;
    size_t at = 0;

    for (;;) {
        /* ================= run length of `cur` =================
         * exponent e = floor(log2 L) in unary (step k asks "is L >= 2^(k+1)?"), then e mantissa bits.
         * Predictions for a step: (step, this symbol, class of its previous run length) and
         * (step, rank class of this head, class of the previous run's length). */
        uint32_t L = 1;
        if (!dec) {
            size_t room = n - at;
            while (L < room && x[at + L] == cur) L++;
        }
        unsigned e = 0;
        {
            unsigned e_true = 0;
            if (!dec) while ((L >> (e_true + 1)) != 0) e_true++;
            const unsigned ll = lastlen[cur];
            for (;; e++) {
                if (e > 31) return -1;
                int bit;
                PJ_CLS(e ? 2 : 1);
                if (preset == PJM_LITE)
                    bit = direct_bit(S, c, &S->la[e][cur][ll], LIM_LA, (int)(e < e_true), dec);
                else
                    bit = len_bit(S, c, &S->la[e][cur][ll], &S->lb[e][rcls][prevlen_cls], S->wl[e][rcls],
                                  preset != PJM_MIX && e < 8 ? S->apl[e][cur] : NULL, (int)(e < e_true), dec);
                if (!bit) break;
            }
            uint32_t v = 1;
            for (unsigned d = 0; d < e; d++) {
                unsigned j = e - 1 - d;
                PJ_CLS(3);
                int bit = direct_bit(S, c, &S->lm[e][d][d < 2 ? v & 3 : 0], LIM_LM, (int)((L >> j) & 1), dec);
                v = v * 2 + (unsigned)bit;
            }
            if (dec) {
                L = v;
                if (L > n - at) return -1;
                /* A constant-size 16-byte store for short runs was tried here and measured 1.5 instructions
                 * per byte WORSE in every preset on the development subset (DESIGN.md, "Rejected"). */
                memset(x + at, (int)cur, L);
            }
        }
        const unsigned lcls = len_class(L);
        lastlen[cur] = (uint8_t)lcls;
        at += L;
        if (at == n) break;

        /* ================= next run head =================
         * Walk the alphabetic tree from the root, one mixed decision per level. Predictions at node v:
         *   nd[v].t0                   fast counter by node alone: which symbols were heads a moment ago
         *   t1[s][v]                   by the symbol s of the run just ended: what follows s
         *   t2[hash(s, c1) + v]        by s and the symbol before it                       (strong only)
         *   tr[state][depth][rcls]     by the recency state of s, c1, c2, c3 at this node  (strong only)
         * The final map is chosen by the node and the recency state of s, c1, c2.
         * Recency state of a symbol at a node: not below it / below on the 0 side / below on the 1 side.
         * s itself cannot be the next head; c1, c2, c3 are the likeliest ones on text. */
        unsigned sym;
        {
            const unsigned s = cur;
            const uint32_t cw = dec ? 0 : T->cw[x[at]];
            uint32_t *const t1row = S->t1[s];
            /* CLAUDE 2026-12-17 (lane E): S->t2bits was T2_BITS (t2_bits()) */
            const unsigned tb = S->t2bits;
            const uint32_t h2 = (((s << 8) | c1) * 0x9E3779B1u) >> (32 - tb);
            unsigned v = 0, d = 0;
            for (;;) {
                Node *nd = &S->nd[v];
                int bit = (int)((cw >> (31 - d)) & 1);
                PJ_CLS(4 + (d < 11 ? d : 11));
                if (preset == PJM_LITE) {
                    bit = head_bit_lite(S, c, &nd->t0, &t1row[v], bit, dec);
                } else if (preset == PJM_MIX) {
                    bit = head_bit2(S, c, &nd->t0, &t1row[v], nd->w, NULL, bit, dec);
                } else {
                    const uint8_t *ins = T->ins[v];
                    const unsigned st3 = ((unsigned)ins[s] * 3 + ins[c1]) * 3 + ins[c2]; /* 0..26 */
                    uint16_t *apm = S->apt[v * 27 + st3];
                    if (preset == PJM_STRONG) {
                        bit = head_bit4(S, c, &nd->t0, &t1row[v], &S->t2[(h2 + v) & ((1u << tb) - 1)],
                                        &S->tr[st3 * 3 + ins[c3]][nd->dcls][rcls], nd->w, apm, bit, dec);
                    } else {
                        bit = head_bit2(S, c, &nd->t0, &t1row[v], nd->w, apm, bit, dec);
                    }
                }
                unsigned nx = nd->child[bit];
                d++;
                if (nx >= 256) { sym = nx - 256; break; }
                v = nx;
            }
            if (sym == s) return -1; /* a run head never repeats the run before it */
            /* move sym to the front of the recency list and remember which place it had */
            if (sym == c1) { rcls = 0; c1 = s; }
            else if (sym == c2) { rcls = 1; c2 = c1; c1 = s; }
            else { rcls = sym == c3 ? 2 : 3; c3 = c2; c2 = c1; c1 = s; }
        }
        prevlen_cls = lcls;
        cur = sym;
    }
    return 0;
}

/* One specialised, separately compiled copy per preset and direction. Each works on a local copy of the coder
 * state so that the compiler can keep it in registers (through a pointer it would have to assume that every
 * table store may change it). Measured against one function holding every copy: 2 to 4% fewer instructions. */
#if defined(__GNUC__) || defined(__clang__)
#define PJM_NOINLINE __attribute__((noinline))
#else
#define PJM_NOINLINE
#endif
#define PJM_SPECIALISE(name, preset, dec)                                              \
    static PJM_NOINLINE int name(State *S, Coder *cp, uint8_t *x, size_t n, int shaped) { \
        Coder c = *cp;                                                                 \
        int rc = pjm_code(S, &c, x, n, preset, shaped, dec);                           \
        *cp = c;                                                                       \
        return rc;                                                                     \
    }
PJM_SPECIALISE(enc_lite, PJM_LITE, 0)
PJM_SPECIALISE(enc_mix, PJM_MIX, 0)
PJM_SPECIALISE(enc_fast, PJM_FAST, 0)
PJM_SPECIALISE(enc_strong, PJM_STRONG, 0)
PJM_SPECIALISE(dec_lite, PJM_LITE, 1)
PJM_SPECIALISE(dec_mix, PJM_MIX, 1)
PJM_SPECIALISE(dec_fast, PJM_FAST, 1)
PJM_SPECIALISE(dec_strong, PJM_STRONG, 1)

/* ------------------------------------------------------------------------------------------------------------
 * Public entry points.
 * ---------------------------------------------------------------------------------------------------------- */
/* CLAUDE 2026-12-17 (lane E): pjm_enc_ws() is the old body of pjm_enc_preset() plus two parameters for the frame
 * (phase4j/frame.c):
 *  - err, so that the frame can tell "does not fit in cap" (0, *err = 0: the block is then stored) from "invalid
 *    arguments or no memory for the state" (0, *err = 1: the whole pack fails, as every other allocation failure
 *    of the frame does);
 *  - ws, an optional caller-owned work area of pjm_state_bytes() bytes, 4-byte aligned, used for the model state
 *    instead of a fresh allocation (NULL: allocate as before). The frame passes the unused tail of its sort-order
 *    buffer, so that the state takes no memory beyond the sort's own (encode_column_j()).
 * pjm_enc_preset() and pjm_enc_ex() are wrappers; the bytes written are unchanged. */
size_t pjm_enc_ws(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws, int *err) {
    *err = 1;
    if (!out || cap < 1 || n > 0x7FFFFFFFu || preset < PJM_LITE || preset > PJM_AUTO || (n && !bwt)) return 0;
    if (!n) {
        out[0] = (uint8_t)(0x40 | (preset == PJM_AUTO ? PJM_STRONG : preset));
        *err = 0;
        return 1;
    }
    State *S = ws ? (State *)ws : malloc(sizeof *S);
    if (!S) return 0;
    *err = 0;
    uint8_t depth[256];
    uint64_t runs = 0;
    int shaped = choose_depths(bwt, n, depth, &runs);
    if (preset == PJM_AUTO)
        preset = runs * AUTO_RUNS_DEN > (uint64_t)n * AUTO_RUNS_NUM ? PJM_MIX : PJM_STRONG;
    tables_init(S);
    model_init(S, preset, n); /* CLAUDE 2026-12-17 (lane E): n added (t2_bits()) */
    size_t result = 0;
    if (!tree_from_depths(S, depth)) {
        out[0] = (uint8_t)(0x40 | shaped << 2 | preset);
        Coder c = {.lo = 0, .hi = 0xFFFFFFFFu, .code = 0, .in = NULL, .out = out, .pos = 1, .lim = cap};
        /* the encoder never writes through x; the cast only lets both directions share one function */
        uint8_t *x = (uint8_t *)(uintptr_t)bwt;
        int rc = preset == PJM_STRONG ? enc_strong(S, &c, x, n, shaped)
                 : preset == PJM_FAST ? enc_fast(S, &c, x, n, shaped)
                 : preset == PJM_MIX  ? enc_mix(S, &c, x, n, shaped)
                                      : enc_lite(S, &c, x, n, shaped);
        if (!rc && c.pos <= cap && cap - c.pos >= 4) {
            for (int i = 3; i >= 0; i--) out[c.pos++] = (uint8_t)(c.lo >> (8 * i));
            result = c.pos;
        }
#ifdef PJ_STATS
        {
            static const char *nm[16] = {"hdr", "len0", "lenE", "mant", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7", "t8", "t9", "t10", "t11+"};
            double hb = 0; unsigned long long hc = 0;
            for (int i = 4; i < 16; i++) { hb += pj_bits[i]; hc += pj_cnt[i]; }
            fprintf(stderr, "n %zu runs %llu out %zu | head %.0f B (%llu dec, %.2f/run) |", n, (unsigned long long)runs, result, hb / 8, hc, (double)hc / (double)runs);
            for (int i = 0; i < 16; i++) { fprintf(stderr, " %s %.0f/%llu", nm[i], pj_bits[i] / 8, pj_cnt[i]); pj_bits[i] = 0; pj_cnt[i] = 0; }
            fprintf(stderr, "\n");
        }
#endif
    }
    if (!ws) free(S);
    return result;
}
size_t pjm_enc_ex(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, int *err) {
    return pjm_enc_ws(bwt, n, out, cap, preset, NULL, err);
}
size_t pjm_enc_preset(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset) {
    int err;
    return pjm_enc_ws(bwt, n, out, cap, preset, NULL, &err);
}
/* The default is the mix preset: of the four it is the one nearest the lane's budget of 250 model instructions
 * per byte (measured 251 encode / 254 decode over the 26 target files, lanes/D.md). PJM_AUTO leans to size and
 * costs about half as much again. */
size_t pjm_enc(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap) {
    return pjm_enc_preset(bwt, n, out, cap, PJM_MIX);
}
int pjm_dec(const unsigned char *in, size_t z, unsigned char *bwt, size_t n) {
    if (!in || z < 1 || n > 0x7FFFFFFFu || (in[0] & 0xF8) != 0x40 || (n && !bwt)) return -1;
    int preset = in[0] & 3, shaped = (in[0] >> 2) & 1;
    if (!n) return z == 1 && !shaped ? 0 : -1;
    if (z < 5) return -1;
    State *S = malloc(sizeof *S);
    if (!S) return -1;
    tables_init(S);
    model_init(S, preset, n); /* CLAUDE 2026-12-17 (lane E): n added (t2_bits()) */
    int rc = -1;
    uint8_t depth[256];
    memset(depth, 8, sizeof depth);
    if (shaped || !tree_from_depths(S, depth)) {
        Coder c = {.lo = 0, .hi = 0xFFFFFFFFu, .code = 0, .in = in, .out = NULL, .pos = 1, .lim = z};
        for (int i = 0; i < 4; i++) c.code = c.code << 8 | in[c.pos++];
        rc = preset == PJM_STRONG ? dec_strong(S, &c, bwt, n, shaped)
             : preset == PJM_FAST ? dec_fast(S, &c, bwt, n, shaped)
             : preset == PJM_MIX  ? dec_mix(S, &c, bwt, n, shaped)
                                  : dec_lite(S, &c, bwt, n, shaped);
        /* the encoder ends with the four bytes of lo: a correct stream is consumed exactly and lands on them */
        if (!rc && (c.pos != z || c.code != c.lo)) rc = -1;
    }
    free(S);
    return rc;
}

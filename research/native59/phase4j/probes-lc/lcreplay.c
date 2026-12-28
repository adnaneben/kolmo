/* SPDX-License-Identifier: Apache-2.0
 *
 * lcreplay.c: the PJM encoder's coder ALONE, replayed over recorded decisions (lane LC step 0, plan/ROUND10.md).
 *
 * WHAT: for each block-sorted string FILE (model/mkbwt.sh) encodes it once with a recording copy of p4j-r9's pjm.c
 *       (probes-lc/lcrec.py: every coded decision e = p << 48 | bit in coding order, every segment's start), then
 *       replays the recorded decisions of every complete segment through several coder forms, each a noinline loop
 *       over the array, alternated, and reads the process's cycle and instruction counters (proc_pid_rusage) around
 *       each replay. Lane J's method (lanes/J.md s1: "coder alone, replaying the recorded decisions in a loop").
 *       Forms (the real ones code the base's bytes; the program checks every byte, the length and the final lo):
 *         base   p4j-r9's enc_code(): r = hi - lo, t = umulh(r, e), cut = lo + t, branch on the bit, renormalise
 *                while ((lo ^ hi) >> 24) == 0 (a branch, unlikely)
 *         aa     the same statements in a second function (A/A)
 *         lc     (lo, r) carried: r' = umulh(r, E) with E = bit ? p << 48 | 1 : ~(p << 48) (one multiply-high on the
 *                loop-carried chain); bit 0 also lo += r - r'; renormalise as base on (lo, lo + r)
 *         bf     base + a branch-free first renormalisation step (one conditional shift, one store whose position
 *                advances by the condition, a sink byte past lim) and a rarely taken loop for further steps
 *         lcbf   lc + the same branch-free first step
 *         bfu, lcbfu  bf and lcbf with the store unclamped (no sink: timing of the clamp; the replay buffer is large)
 *         lcs    lc with the bit's lo update as a select (W3's counter-record form, on the shorter chain)
 *       Timing-only ceilings (wrong bytes, not checked):
 *         nochainbr   no carried chain: each decision's r is the base's r loaded from an array, the renormalisation
 *                     count from a second array, branched on (the base's mispredicts, no chain)
 *         nochainbf   the same with the count applied branch-free (no chain, no mispredict: a throughput floor)
 *         chainpred   lc's chain (one umulh) with the renormalisation applied branch-free from the recorded counts
 *                     (the chain, no mispredict)
 *       Output per preset: per form, cycles and instructions per decision and per input byte, change against base.
 *       -t: the coder-equivalence test instead (random and adversarial decision streams, lengths around the true
 *       output length): base, lc, bf, lcbf, lcs must agree on every byte, the length and the final lo.
 *       Development proxy (BRIEF rule 4), not timing.
 * WHO:  Claude, 2026-12-27, lane LC (round 10). New file, not Codex code. Literature: G. N. N. Martin, "Range encoding:
 *       an algorithm for removing redundancy from a digitised message", Video and Data Recording Conference,
 *       Southampton, 1979 (range coding); the carry-less renormalisation and the decision queue are phase4j's own
 *       (lanes D and J).
 *
 * Usage: lcreplay [-p lite|mix|fast] [-R ROUNDS] [-r REPS] [-c CAP_MILLIONS] FILE...      lcreplay -t [SEED]
 */
#include "pjm.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint64_t *lc_rec;
size_t lc_rec_n, lc_rec_cap, lc_seg[64], lc_seg_n;

#if defined(__APPLE__)
#include <libproc.h>
#include <unistd.h>
static void counters(uint64_t *ins, uint64_t *cyc) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) { *ins = *cyc = 0; return; }
    *ins = ri.ri_instructions;
    *cyc = ri.ri_cycles;
}
#else
static void counters(uint64_t *ins, uint64_t *cyc) { *ins = *cyc = 0; }
#endif

#define NOINLINE __attribute__((noinline))
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
static inline uint32_t umulh32(uint32_t r, uint64_t e) { return (uint32_t)(((unsigned __int128)r * e) >> 64); }
/* E for the lc forms: bit 1: p << 48 | 1 (as base); bit 0: ~(p << 48). Both have bit 0 set; bit 1 of E is !bit. */
static inline uint64_t lc_entry(uint64_t e) { return ((e & ~(uint64_t)1) ^ ((e & 1) - 1)) | 1; }

typedef struct { size_t pos; uint32_t lo; } Res;
typedef Res (*Form)(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb);

/* p4j-r9 enc_code(), statement for statement */
#define BASE_BODY                                                                                                      \
    uint32_t lo = 0, hi = 0xFFFFFFFFu;                                                                                 \
    size_t pos = 0;                                                                                                    \
    (void)rr; (void)nb;                                                                                                \
    for (size_t i = 0; i < n; i++) {                                                                                   \
        const uint64_t x = e[i];                                                                                       \
        const uint32_t r = hi - lo, t = umulh32(r, x), cut = lo + t;                                                   \
        if (x & 1) hi = cut;                                                                                           \
        else lo = cut + 1;                                                                                             \
        if (UNLIKELY(((lo ^ hi) >> 24) == 0)) {                                                                        \
            do {                                                                                                       \
                if (pos < lim) out[pos] = (uint8_t)(lo >> 24);                                                         \
                pos++;                                                                                                 \
                lo <<= 8;                                                                                              \
                hi = hi << 8 | 255u;                                                                                   \
            } while (((lo ^ hi) >> 24) == 0);                                                                          \
        }                                                                                                              \
    }                                                                                                                  \
    return (Res){pos, lo};
static NOINLINE Res f_base(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) { BASE_BODY }
static NOINLINE Res f_aa(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) { BASE_BODY }

/* lc: (lo, r); e holds E (lc_entry) */
static NOINLINE Res f_lc(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) {
    uint32_t lo = 0, r = 0xFFFFFFFFu;
    size_t pos = 0;
    (void)rr; (void)nb;
    for (size_t i = 0; i < n; i++) {
        const uint64_t x = e[i];
        const uint32_t r1 = umulh32(r, x);
        if (x & 2) lo += r - r1;
        r = r1;
        if (UNLIKELY(((lo ^ (lo + r)) >> 24) == 0)) {
            do {
                if (pos < lim) out[pos] = (uint8_t)(lo >> 24);
                pos++;
                lo <<= 8;
                r = r << 8 | 255u;
            } while (((lo ^ (lo + r)) >> 24) == 0);
        }
    }
    return (Res){pos, lo};
}
/* lcs: lc with the bit's lo update as a select (mask) */
static NOINLINE Res f_lcs(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) {
    uint32_t lo = 0, r = 0xFFFFFFFFu;
    size_t pos = 0;
    (void)rr; (void)nb;
    for (size_t i = 0; i < n; i++) {
        const uint64_t x = e[i];
        const uint32_t r1 = umulh32(r, x);
        lo += (r - r1) & (0u - (uint32_t)(x >> 1 & 1));
        r = r1;
        if (UNLIKELY(((lo ^ (lo + r)) >> 24) == 0)) {
            do {
                if (pos < lim) out[pos] = (uint8_t)(lo >> 24);
                pos++;
                lo <<= 8;
                r = r << 8 | 255u;
            } while (((lo ^ (lo + r)) >> 24) == 0);
        }
    }
    return (Res){pos, lo};
}
/* branch-free first step: CLAMP 1 writes to a sink byte when pos >= lim */
#define BF_STEP(LO, HI_EXPR, SHIFT_HI, CLAMP)                                                                          \
    {                                                                                                                  \
        const uint32_t h_ = (HI_EXPR);                                                                                 \
        const int c_ = ((LO ^ h_) >> 24) == 0;                                                                         \
        uint8_t *d_ = CLAMP ? (pos < lim ? out + pos : &sink) : out + pos;                                             \
        *d_ = (uint8_t)(LO >> 24);                                                                                     \
        pos += (size_t)c_;                                                                                             \
        LO = c_ ? LO << 8 : LO;                                                                                        \
        SHIFT_HI;                                                                                                      \
    }
#define BF_BASE(CLAMP)                                                                                                 \
    uint32_t lo = 0, hi = 0xFFFFFFFFu;                                                                                 \
    size_t pos = 0;                                                                                                    \
    uint8_t sink;                                                                                                      \
    (void)rr; (void)nb;                                                                                                \
    for (size_t i = 0; i < n; i++) {                                                                                   \
        const uint64_t x = e[i];                                                                                       \
        const uint32_t r = hi - lo, t = umulh32(r, x), cut = lo + t;                                                   \
        if (x & 1) hi = cut;                                                                                           \
        else lo = cut + 1;                                                                                             \
        BF_STEP(lo, hi, hi = c_ ? hi << 8 | 255u : hi, CLAMP)                                                          \
        while (UNLIKELY(((lo ^ hi) >> 24) == 0)) {                                                                     \
            if (pos < lim) out[pos] = (uint8_t)(lo >> 24);                                                             \
            pos++;                                                                                                     \
            lo <<= 8;                                                                                                  \
            hi = hi << 8 | 255u;                                                                                       \
        }                                                                                                              \
    }                                                                                                                  \
    (void)sink;                                                                                                        \
    return (Res){pos, lo};
static NOINLINE Res f_bf(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) { BF_BASE(1) }
static NOINLINE Res f_bfu(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) { BF_BASE(0) }
#define BF_LC(CLAMP)                                                                                                   \
    uint32_t lo = 0, r = 0xFFFFFFFFu;                                                                                  \
    size_t pos = 0;                                                                                                    \
    uint8_t sink;                                                                                                      \
    (void)rr; (void)nb;                                                                                                \
    for (size_t i = 0; i < n; i++) {                                                                                   \
        const uint64_t x = e[i];                                                                                       \
        const uint32_t r1 = umulh32(r, x);                                                                             \
        if (x & 2) lo += r - r1;                                                                                       \
        r = r1;                                                                                                        \
        BF_STEP(lo, lo + r, r = c_ ? r << 8 | 255u : r, CLAMP)                                                         \
        while (UNLIKELY(((lo ^ (lo + r)) >> 24) == 0)) {                                                               \
            if (pos < lim) out[pos] = (uint8_t)(lo >> 24);                                                             \
            pos++;                                                                                                     \
            lo <<= 8;                                                                                                  \
            r = r << 8 | 255u;                                                                                         \
        }                                                                                                              \
    }                                                                                                                  \
    (void)sink;                                                                                                        \
    return (Res){pos, lo};
static NOINLINE Res f_lcbf(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) { BF_LC(1) }
static NOINLINE Res f_lcbfu(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) { BF_LC(0) }

/* ceilings (timing only) */
static NOINLINE Res f_nochainbr(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) {
    uint32_t acc = 0;
    size_t pos = 0;
    (void)lim;
    for (size_t i = 0; i < n; i++) {
        const uint32_t t = umulh32(rr[i], e[i]);
        acc += t;
        if (UNLIKELY(nb[i])) {
            unsigned k = nb[i];
            do { out[pos++] = (uint8_t)acc; } while (--k);
        }
    }
    return (Res){pos, acc};
}
static NOINLINE Res f_nochainbf(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) {
    uint32_t acc = 0;
    size_t pos = 0;
    (void)lim;
    for (size_t i = 0; i < n; i++) {
        const uint32_t t = umulh32(rr[i], e[i]);
        acc += t;
        out[pos] = (uint8_t)acc;
        pos += nb[i];
    }
    return (Res){pos, acc};
}
static NOINLINE Res f_chainpred(const uint64_t *e, size_t n, uint8_t *out, size_t lim, const uint32_t *rr, const uint8_t *nb) {
    uint32_t r = 0xFFFFFFFFu, lo = 0;
    size_t pos = 0;
    (void)lim; (void)rr;
    for (size_t i = 0; i < n; i++) {
        const uint64_t x = e[i];
        const uint32_t r1 = umulh32(r, x);
        lo += (r - r1) & (0u - (uint32_t)(x >> 1 & 1));
        const unsigned k = nb[i];
        out[pos] = (uint8_t)lo;
        pos += k;
        r = k ? r1 << 8 | 255u : r1; /* one shift whatever k: the chain, not the value, is what is timed */
        r |= 1u;                     /* keep r >= 1 so the product is never trivially zero */
    }
    return (Res){pos, lo};
}

typedef struct { const char *name; Form f; int lcE; int real; } FormDef;
static const FormDef FORMS[] = {
    {"base", f_base, 0, 1},       {"aa", f_aa, 0, 1},         {"lc", f_lc, 1, 1},           {"lcs", f_lcs, 1, 1},
    {"bf", f_bf, 0, 1},           {"lcbf", f_lcbf, 1, 1},     {"bfu", f_bfu, 0, 1},         {"lcbfu", f_lcbfu, 1, 1},
    {"nochainbr", f_nochainbr, 0, 0}, {"nochainbf", f_nochainbf, 0, 0}, {"chainpred", f_chainpred, 1, 0},
};
#define NF ((int)(sizeof FORMS / sizeof FORMS[0]))

/* the base's r before each decision and the bytes it emits after it (inputs of the ceilings) */
static void trace(const uint64_t *e, size_t n, uint32_t *rr, uint8_t *nb) {
    uint32_t lo = 0, hi = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        const uint64_t x = e[i];
        const uint32_t r = hi - lo, t = umulh32(r, x), cut = lo + t;
        rr[i] = r;
        if (x & 1) hi = cut;
        else lo = cut + 1;
        unsigned k = 0;
        while (((lo ^ hi) >> 24) == 0) { k++; lo <<= 8; hi = hi << 8 | 255u; }
        nb[i] = (uint8_t)k;
    }
}

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint64_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }

/* -t: coder equivalence on generated streams. Kinds: uniform p and bit; p from the extremes (1, 2, 65534, 65535)
 * with the unlikely bit (renormalisation cascades); long runs of p = 1 / bit 1 and p = 65535 / bit 0 (the interval
 * shrinks by the most per decision); biased (bit agrees with p); mixtures. Each stream is coded with lim = the true
 * length + {-5..+5}, 0, 1 and a large buffer; every real form must give the base's length, bytes (up to lim) and lo. */
static int eqtest(unsigned long seed, int count) {
    rng ^= seed * 0x2545F4914F6CDD1Dull;
    size_t maxn = 1 << 16;
    uint64_t *e = malloc(maxn * 8), *E = malloc(maxn * 8);
    uint8_t *o0 = malloc(maxn * 8 + 64), *o1 = malloc(maxn * 8 + 64);
    long fails = 0, cases = 0;
    for (int it = 0; it < count; it++) {
        const int kind = it % 6;
        const size_t n = 1 + (size_t)(rnd() % (it % 10 == 0 ? maxn : 4096));
        for (size_t i = 0; i < n; i++) {
            uint32_t p;
            int bit;
            const uint64_t z = rnd();
            switch (kind) {
            case 0: p = 1 + (uint32_t)(z % 65535); bit = (int)(z >> 40 & 1); break;
            case 1: { static const uint32_t X[4] = {1, 2, 65534, 65535}; p = X[z & 3]; bit = p > 32768 ? 0 : 1; if (z >> 50 & 1) bit ^= 1; break; }
            case 2: p = 1; bit = 1; if ((z & 63) == 0) { p = 65535; bit = 0; } break;
            case 3: p = 65535; bit = 0; if ((z & 31) == 0) { p = 1 + (uint32_t)(z >> 20) % 65535; bit = (int)(z >> 60 & 1); } break;
            case 4: p = 1 + (uint32_t)(z % 65535); bit = (uint32_t)(z >> 32 & 0xFFFF) < p; break;
            default: p = (z & 1) ? 1 + (uint32_t)(z >> 8 & 15) : 65535 - (uint32_t)(z >> 8 & 15); bit = (int)(z >> 30 & 1); break;
            }
            e[i] = (uint64_t)p << 48 | (uint64_t)bit;
            E[i] = lc_entry(e[i]);
        }
        const Res full = f_base(e, n, o0, maxn * 8, NULL, NULL);
        size_t lims[16];
        int nl = 0;
        for (int d = -5; d <= 5; d++) if ((long)full.pos + d >= 0) lims[nl++] = full.pos + (size_t)d;
        lims[nl++] = 0;
        lims[nl++] = 1;
        lims[nl++] = maxn * 8;
        for (int l = 0; l < nl; l++) {
            const size_t lim = lims[l];
            memset(o0, 0xA5, maxn * 8 + 64);
            const Res b = f_base(e, n, o0, lim, NULL, NULL);
            for (int f = 1; f < NF; f++) {
                if (!FORMS[f].real || FORMS[f].f == f_bfu || FORMS[f].f == f_lcbfu) continue;
                memset(o1, 0xA5, maxn * 8 + 64);
                const Res x = FORMS[f].f(FORMS[f].lcE ? E : e, n, o1, lim, NULL, NULL);
                /* bytes [0, min(pos, lim)) must agree; the branch-free forms may also have written o1[pos] (pos <
                 * lim), the position the flush writes next, so only bytes past min(pos + 1, lim) must be untouched */
                const size_t w = b.pos < lim ? b.pos : lim;
                int bad = x.pos != b.pos || x.lo != b.lo || memcmp(o0, o1, w);
                for (size_t i = (w + 1 < lim ? w + 1 : lim); i < lim && !bad; i++) bad = o1[i] != 0xA5;
                for (size_t i = lim; i < lim + 64 && !bad; i++) bad = o1[i] != 0xA5;
                cases++;
                if (bad) {
                    if (fails < 10)
                        fprintf(stderr, "DIFFER form %s kind %d n %zu lim %zu: pos %zu/%zu lo %08x/%08x\n", FORMS[f].name,
                                kind, n, lim, x.pos, b.pos, x.lo, b.lo);
                    fails++;
                }
            }
        }
    }
    printf("LCEQ streams %d cases %ld failures %ld\n", count, cases, fails);
    free(e); free(E); free(o0); free(o1);
    return fails ? 3 : 0;
}

int main(int argc, char **argv) {
    int preset = PJM_LITE, rounds = 5, reps = 3, arg = 1;
    size_t capm = 48;
    static const char *const names[5] = {"lite", "mix", "fast", "strong", "auto"};
    if (argc > 1 && !strcmp(argv[1], "-t")) return eqtest(argc > 2 ? strtoul(argv[2], NULL, 10) : 1, argc > 3 ? atoi(argv[3]) : 6000);
    for (; arg < argc && argv[arg][0] == '-'; arg++) {
        if (!strcmp(argv[arg], "-p") && arg + 1 < argc) {
            int found = -1;
            arg++;
            for (int k = 0; k < 5; k++) if (!strcmp(argv[arg], names[k])) found = k;
            if (found < 0) return 1;
            preset = found;
        } else if (!strcmp(argv[arg], "-R") && arg + 1 < argc) rounds = atoi(argv[++arg]);
        else if (!strcmp(argv[arg], "-r") && arg + 1 < argc) reps = atoi(argv[++arg]);
        else if (!strcmp(argv[arg], "-c") && arg + 1 < argc) capm = (size_t)atoi(argv[++arg]);
        else { fprintf(stderr, "usage: lcreplay [-p PRESET] [-R ROUNDS] [-r REPS] [-c CAP_M] FILE...\n"); return 1; }
    }
    lc_rec_cap = capm << 20;
    lc_rec = malloc(lc_rec_cap * 8);
    uint64_t *E = malloc(lc_rec_cap * 8);
    uint32_t *rr = malloc(lc_rec_cap * 4);
    uint8_t *nb = malloc(lc_rec_cap);
    void *ws = malloc(pjm_state_bytes());
    if (!lc_rec || !E || !rr || !nb || !ws) return 2;
    double cyc[NF][64], ins[NF][64]; /* per form, per round: sums over files */
    memset(cyc, 0, sizeof cyc);
    memset(ins, 0, sizeof ins);
    double tdec = 0, tbytes = 0, tn = 0;
    int status = 0;
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) { perror(argv[arg]); return 2; }
        fseek(f, 0, SEEK_END);
        const size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *x = malloc(n + 1), *y = malloc(pjm_bound(n));
        if (!x || !y || fread(x, 1, n, f) != n) return 2;
        fclose(f);
        lc_rec_n = 0;
        lc_seg_n = 0;
        int err = 0;
        const size_t z = pjm_enc_t(x, n, y, pjm_bound(n), preset, ws, &err, 1);
        if (!z) { fprintf(stderr, "encode failed %s\n", argv[arg]); return 2; }
        /* complete segments within the record */
        size_t segs = 0, nd = 0;
        size_t sb[65];
        for (size_t k = 0; k < lc_seg_n; k++) {
            const size_t end = k + 1 < lc_seg_n ? lc_seg[k + 1] : lc_rec_n;
            if (end > lc_rec_cap) break;
            sb[segs++] = lc_seg[k];
            nd = end;
        }
        sb[segs] = nd;
        /* bytes covered: the share of n in the complete segments (segments are equal slices) */
        const double cover = lc_seg_n ? (double)segs / (double)lc_seg_n : 0;
        for (size_t i = 0; i < nd; i++) E[i] = lc_entry(lc_rec[i]);
        size_t outcap = nd / 2 + 4096;
        uint8_t *ob = malloc(outcap * 4 + 64), *ok = malloc(outcap * 4 + 64);
        for (size_t s = 0; s < segs; s++) trace(lc_rec + sb[s], sb[s + 1] - sb[s], rr + sb[s], nb + sb[s]);
        /* check the real forms' bytes against base on every segment (and once with a lim at half the length) */
        for (size_t s = 0; s < segs; s++) {
            const size_t m = sb[s + 1] - sb[s];
            const Res b = f_base(lc_rec + sb[s], m, ob, outcap * 4, NULL, NULL);
            for (int h = 0; h < 2; h++) {
                const size_t lim = h ? b.pos / 2 : outcap * 4;
                for (int fo = 1; fo < NF; fo++) {
                    if (!FORMS[fo].real) continue;
                    if (h && (FORMS[fo].f == f_bfu || FORMS[fo].f == f_lcbfu)) continue;
                    const Res r = FORMS[fo].f((FORMS[fo].lcE ? E : lc_rec) + sb[s], m, ok, lim, NULL, NULL);
                    const size_t w = b.pos < lim ? b.pos : lim;
                    if (r.pos != b.pos || r.lo != b.lo || memcmp(ob, ok, w)) {
                        fprintf(stderr, "MISMATCH %s seg %zu form %s lim %zu\n", argv[arg], s, FORMS[fo].name, lim);
                        status = 3;
                    }
                }
            }
        }
        for (int rd = 0; rd < rounds; rd++) {
            for (int j = 0; j < NF; j++) {
                const int fo = (rd & 1) ? NF - 1 - (j + rd) % NF : (j + rd) % NF;
                uint64_t bc = UINT64_MAX, bi = UINT64_MAX;
                for (int rp = 0; rp < reps; rp++) {
                    uint64_t i0, c0, i1, c1;
                    counters(&i0, &c0);
                    for (size_t s = 0; s < segs; s++) {
                        const size_t m = sb[s + 1] - sb[s];
                        const Res r = FORMS[fo].f((FORMS[fo].lcE ? E : lc_rec) + sb[s], m, ok, outcap * 4, rr + sb[s], nb + sb[s]);
                        __asm__ volatile("" : : "r"(r.pos), "r"(r.lo));
                    }
                    counters(&i1, &c1);
                    if (c1 - c0 < bc) bc = c1 - c0;
                    if (i1 - i0 < bi) bi = i1 - i0;
                }
                cyc[fo][rd] += (double)bc;
                ins[fo][rd] += (double)bi;
            }
        }
        const char *nm = strrchr(argv[arg], '/');
        fprintf(stderr, "%s: n %zu decisions %zu (%.3f per byte, %zu of %zu segments) out %zu\n", nm ? nm + 1 : argv[arg],
                n, nd, nd / (cover * n), segs, lc_seg_n, z);
        tdec += (double)nd;
        tn += cover * (double)n;
        tbytes += (double)z;
        free(x); free(y); free(ob); free(ok);
    }
    printf("preset %s decisions %.0f bytes-covered %.0f (%.4f decisions/B) out %.0f rounds %d reps %d\n", names[preset], tdec, tn,
           tdec / tn, tbytes, rounds, reps);
    printf("form\tcyc/dec\tins/dec\tc/B\tvs_base\trounds(cyc/dec)\n");
    double base = 0;
    for (int fo = 0; fo < NF; fo++) {
        double v[64];
        for (int rd = 0; rd < rounds; rd++) v[rd] = cyc[fo][rd] / tdec;
        /* median over rounds */
        double s[64];
        memcpy(s, v, sizeof(double) * (size_t)rounds);
        for (int a = 0; a < rounds; a++) for (int b = a + 1; b < rounds; b++) if (s[b] < s[a]) { double t = s[a]; s[a] = s[b]; s[b] = t; }
        const double med = s[rounds / 2];
        double im[64];
        for (int rd = 0; rd < rounds; rd++) im[rd] = ins[fo][rd] / tdec;
        for (int a = 0; a < rounds; a++) for (int b = a + 1; b < rounds; b++) if (im[b] < im[a]) { double t = im[a]; im[a] = im[b]; im[b] = t; }
        if (fo == 0) base = med;
        printf("%s\t%.3f\t%.3f\t%.3f\t%+.2f%%\t", FORMS[fo].name, med, im[rounds / 2], med * tdec / tn, 100 * (med / base - 1));
        for (int rd = 0; rd < rounds; rd++) printf(" %.3f", v[rd]);
        printf("\n");
    }
    return status;
}

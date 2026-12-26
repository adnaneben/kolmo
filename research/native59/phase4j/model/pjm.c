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
 *       CLAUDE 2026-12-17 (lane G): stream version 2 (segments), a decoder that computes the next tree level's
 *       predictions before the current decision is known, state initialised by use, threads. The model itself
 *       (contexts, counters, constants, the arithmetic of every prediction and update) is unchanged: a segment of
 *       a version 2 stream holds exactly the bytes a version 1 stream of the same bytes held after its first byte.
 *       Section "LANE G" below says what changed and why; CHANGES-G.md has the numbers (CLAUDE 2026-12-17, lane R2: now ../CHANGES.md "Lane G").
 *       CLAUDE 2026-12-18 (lane J): a faster encoder and a slightly faster lite/mix decoder, same bytes. Encoder: a
 *       decision queue in front of the coder ("THE ENCODER'S DECISION QUEUE"), a per-symbol path table instead of a
 *       tree walk, branch-free length class, recency update and skip rule (mix, fast), the run length by an 8-byte
 *       scan. Decoder: grandchild ids loaded one level ahead (lite, mix). Every change is marked "CLAUDE
 *       2026-12-18 (lane J)"; ../CHANGES.md ("Lane J"; was CHANGES-J.md, folded by lane R3) and DESIGN.md, "7.1 Encoder speed (lane J)", have the measurements and
 *       what was tried and dropped (SIMD, a late final map in the decoder, a shorter final-map expression).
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
 *   - CLAUDE 2026-12-17 (lane G): independent coder segments decoded interleaved in one thread and on several
 *     threads: Giesen, "Interleaved entropy coders", arXiv 1402.3392 (the principle; here each segment also has
 *     its own model, as understand/LITERATURE-PERF.md section 6.3 proposes). Computing the predictions of both
 *     children of a tree node before the decision at the node is known is the textbook way of taking a
 *     dependent load off a serial chain (speculative precomputation of both outcomes of a binary choice); it is
 *     not taken from any compressor.
 *   - CLAUDE 2026-12-18 (lane J): coding the encoder's decisions a fixed number of steps after the model produced
 *     them is software pipelining (Lam, "Software pipelining: an effective scheduling technique for VLIW machines",
 *     PLDI 1988; here the out-of-order core does the overlap once the dependency is cut). Computing (r * p) >> 16
 *     as the high half of r * (p << 48) is plain arithmetic (proof at the queue). Neither is taken from any
 *     compressor; lane J did not check whether a library on the BRIEF's list does the same.
 * What is specific to this file (not taken from any library): the choice to code each run head directly as a
 * symbol on a per-block alphabetic tree instead of a recency rank, the "recency state" contexts (where the
 * current symbol and the last three other symbols sit relative to the tree node), every context set, table size
 * and constant. DESIGN.md says why each was chosen and what it measured.
 *
 * STREAM (version 2; CLAUDE 2026-12-17 (lane G): replaces version 1, whose decoder this file no longer has)
 *   byte 0        0x80 | (K-1)<<4 | S0<<2 | preset   K = number of segments, 1..8, and K must equal
 *                                                pjm_segments(n); S0 = 1 when segment 0 sends its own symbol
 *                                                tree; bit 3 is zero; preset 0 lite, 1 mix, 2 fast, 3 strong;
 *                                                bit 7 set marks version 2 (version 1 had 0x40..0x47: bit 7 clear)
 *   K > 1 only:
 *   byte 1        bit k-1 set when segment k (1..K-1) sends its own symbol tree; bits K-1..7 are zero
 *   bytes 2..     K-1 little-endian 32-bit numbers: the coded length of segments 0 .. K-2 (each at least 4)
 *   then          the K segment streams, back to back; the last one takes the rest of the stream (at least 4)
 *   (So a block of one segment, every block under 8 MiB, has a 1-byte header as in version 1.)
 *   Segment k codes the bytes bwt[n*k/K .. n*(k+1)/K) on its own: its own model state, its own tree and its own
 *   arithmetic coder, which ends with its 4-byte flush. Its content is version 1's after the first byte:
 *                 [shaped only] 256 leaf depths (5 bits each, 0 = symbol absent)
 *                 first symbol (8 bits at probability 1/2)
 *                 then, until the segment is covered:  run length of the current symbol ; next run head
 *   An empty block (n = 0) is the single byte 0x80 | preset.
 *   A version 1 stream (first byte 0x40..0x47) is refused, as is anything else this decoder cannot read.
 *
 * NOTE FOR READERS: one set of functions (seg_begin, seg_run) is both the encoder and the decoder; `dec` and
 * `preset` are compile-time constants at each call site, so the compiler emits specialised copies. That keeps
 * the two directions in step by construction: there is no second copy of the model to drift.
 * Signed right shifts of negative values are used and must be arithmetic (true of every compiler Kolmo supports).
 *
 * LANE G (CLAUDE 2026-12-17), what changed and why, in short (lanes/G.md has the measurements):
 *   1. The decoder was one serial chain: decision -> child node -> load its counters -> stretch -> mix ->
 *      squash -> coder -> decision, about 42 cycles per binary decision at 1.6 to 1.9 instructions per cycle.
 *      Measured before changing anything (lane F's model, four block-sorted strings): with all per-symbol tables
 *      folded into one row (cache-resident) decode cycles moved by -2% to +1% (fast -4%), so cache misses are not
 *      the cost; with no model updates at all decode fell to the encoder's level. The decoder now computes the
 *      complete coded probability of BOTH children of the current node while the current decision is still being
 *      decoded (head_pred() twice, then a branch-free select), so the chain per tree level is only the coder's
 *      multiply and compare. Same arithmetic, same bytes. The decoder then runs at 4 to 5.7 instructions per
 *      cycle: it is limited by its instruction count, not by a chain. The encoder knows its bits and keeps the
 *      plain walk (it would only pay for the extra work).
 *   2. The skip rule's test (`|err| >= SKIP_ERR`) was a branch on the decoded bit; lite and mix decode apply the
 *      same updates through a mask instead (PJM_DEC_MASK). Same bytes.
 *   3. Segments: K independent segments (version 2 above), each with its own model, tree and coder. With
 *      threads > 1 the segments go to separate threads (pjm_enc_t, pjm_dec_t). The bytes depend on n and the
 *      preset only, never on the thread count. Decoding several segments in turn inside one loop (PJM_LOCKSTEP,
 *      Giesen's interleaving with one model per stream) was implemented and measured 0 to 7% SLOWER than one
 *      segment at a time, once item 1 had removed the chain it was meant to hide; the default is 1.
 *   4. State initialised by use: the per-symbol rows (t1, la, apl) are initialised when the symbol first heads a
 *      run, the per-node tables only for the nodes of the tree, the recency-state table `ins` only for the
 *      presets that read it, and the constant tables once per call for all segments. Small blocks and blocks
 *      with few symbols touch less memory and do less set-up.
 *   5. The prediction keeps pointers to the final-map row, the tr cell and the t2 slot it read, so that the
 *      update does not find them again (fast and strong did that work twice per decision).
 */
#include "pjm.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* CLAUDE 2026-12-17 (lane G): threads for the segments (Kolmo's fork-join helper, src/algo/par.c). Building
 * with -DPJM_NO_THREADS leaves it out (every threads argument then means one thread). */
#ifndef PJM_NO_THREADS
#include "algo/par.h"
#ifdef BF_CHECK
#include <stdio.h> /* CLAUDE 2026-12-26 (lane BF): BF_CHECK builds report a difference on stderr */
#endif
#endif

#if defined(__GNUC__) || defined(__clang__)
#define PJM_INLINE static inline __attribute__((always_inline))
#define PJM_NOINLINE __attribute__((noinline))
#define PJM_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define PJM_INLINE static inline
#define PJM_NOINLINE
#define PJM_UNLIKELY(x) (x)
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
    W_INIT = 22000,      /* initial mixer weight, 65536 = 1.0 */
    SEG_MAX = 8          /* CLAUDE 2026-12-17 (lane G): most segments a stream may have (3 bits in byte 0) */
};
#define CTR_INIT 0x80000000u /* adaptive counter word: probability 1/2 (22 bits), count 0 (10 bits) */

/* CLAUDE 2026-12-17 (lane G): segment size. pjm_segments(n) = min(SEG_MAX, max(1, n / PJM_SEG_BYTES)): one
 * segment below 2*PJM_SEG_BYTES, eight from 8*PJM_SEG_BYTES up. The value is part of the format (the decoder
 * requires K == pjm_segments(n)); test builds may lower it (-DPJM_SEG_BYTES=4096) to reach segments with small
 * inputs, and their streams are then only readable by a build with the same value. Chosen on the panel
 * (lanes/G.md): see the comment at pjm_segments(). */
#ifndef PJM_SEG_BYTES
#define PJM_SEG_BYTES (4u << 20)
#endif
/* CLAUDE 2026-12-17 (lane G): how many segments one thread decodes in turn (in lockstep). Not part of the
 * format: any value decodes any stream to the same bytes. It sets the decoder's memory (one model state per
 * segment in a group) and its speed; lanes/G.md has the measurements behind the default. */
#ifndef PJM_LOCKSTEP
#define PJM_LOCKSTEP 1
#endif
#ifndef PJM_DEC_LEAN
#define PJM_DEC_LEAN(preset) ((preset) <= PJM_FAST)
#endif
enum { LEAN_MAXD = 21 };
/* CLAUDE 2026-12-19 (lane S): fast too (was lite and mix only, (preset) <= PJM_MIX). Measured on the whole codec,
 * bench.py BENCH_REPS=3, 30 files, one thread: fast decode 125.4 -> 124.0 cycles per byte (-1.1%); the walk's
 * values and the bytes are the same (the grandchildren ids are the ones the next level loads otherwise). */
#ifndef PJM_LEAN_GRAND
#define PJM_LEAN_GRAND(preset) ((preset) <= PJM_FAST)
#endif
#define PJM_SCACHE(preset) PJM_DEC_LEAN(preset)
/* CLAUDE 2026-12-18 (lane Q): 1 for a preset = the decoder writes each run with 8-byte stores instead of a call
 * of memset() (seg_run()). Measured (model alone, four strings, three alternations of three repetitions; machine
 * shared): lite decode -2% (52.0 against 53.2 c/B, median), mix +1.8%, fast -0.7% (noise); so lite only. Same
 * bytes either way. */
#ifndef PJM_DEC_FILL8
#define PJM_DEC_FILL8(preset) ((preset) == PJM_LITE)
#endif
/* CLAUDE 2026-12-26 (lane DC): 1 for a preset = the DECODER updates the recency list (c1, c2, c3, rcls; seg_run()) in
 * the encoder's branch-free form (lane J) instead of lane D's chain of branches on the decoded symbol, which the branch
 * predictor misses whenever the new head is not the likeliest one. Lane DR's candidate (probes-dr/pjm_candidates.c,
 * PJM_DEC_RSEL; lanes/DR.md: fast about -1.1% of the model, measured under load); re-measured by lane DC (lanes/DC.md):
 * fast, model decoder alone, paired in-process A/B in both orders, links path -1.0% (12 fused strings), column path
 * (see DC.md). Lane G had measured a branch-free form within the noise for every preset in round 1 (before the lean
 * walk). Fast only. Lite keeps no list. Same list and rcls (the first match wins in both forms), same bytes. */
#ifndef PJM_DEC_RSEL
#define PJM_DEC_RSEL(preset) ((preset) == PJM_FAST)
#endif
/* CLAUDE 2026-12-17 (lane G): how the decoder applies lane D's skip rule (update the counters and weights only
 * when the mixer was off by SKIP_ERR or more): 1 through a mask (no branch on the decoded bit), 0 through a
 * branch as the encoder does. Same values either way. Measured on four block-sorted strings (lanes/G.md): the
 * mask is 3.7% faster for mix, the branch 2% faster for fast (whose update is larger, so skipping it pays);
 * hence the mask for lite and mix only. Lite has no skip rule. */
#define PJM_DEC_MASK(preset) ((preset) <= PJM_MIX)
/* CLAUDE 2026-12-18 (lane J): 1 for a preset = the decoder's look-ahead predicts both children only up to the
 * mixer and applies the final map (head_apm()) to the child the bit selects: half the final-map work per tree
 * level, but the final map then sits on the chain between two decisions. Measured on fast (model alone, four
 * strings, lanes/J.md): 14% fewer decode instructions and 10% MORE decode cycles, so the fast decoder is bound
 * by the latency of a prediction, not by its instruction count (unlike mix). Off for every preset; kept as a
 * switch for the record. Any value decodes the same bytes. */
/* CLAUDE 2026-12-18 (lane J): 1 = the decoder loads the grandchildren ids one level ahead (seg_run). Measured
 * (model alone, four strings, lanes/J.md), decode cycles: lite -4%, mix -2.7%, fast 0%, strong +2% (strong and
 * fast retire 10-11% more instructions with it); so lite and mix only. Same values either way. */
#ifndef PJM_DEC_GRAND
#define PJM_DEC_GRAND(preset) ((preset) <= PJM_MIX)
#endif
#ifndef PJM_DEC_LATE_APM
#define PJM_DEC_LATE_APM(preset) 0
#endif
/* CLAUDE 2026-12-18 (lane J): the same choice for the ENCODER, whose bit is known early but whose skip test
 * depends on the prediction: a branch on it is missed often. Measured on four block-sorted strings (model
 * alone, lanes/J.md), mask against branch, encode cycles: mix -8%, fast -4%; strong within the noise (its update
 * is the largest), so strong keeps lane D's branch. Same values either way. */
#ifndef PJM_ENC_MASK
#define PJM_ENC_MASK(preset) ((preset) <= PJM_FAST)
#endif

/* ------------------------------------------------------------------------------------------------------------
 * Model state.
 * CLAUDE 2026-12-17 (lane G): split in two. `Tables` holds the constant tables (stretch, squash, reciprocals),
 * computed once per call and shared read-only by every segment and thread (CLAUDE 2026-12-18 (lane Q): now
 * computed once at build time, the static PJM_TB; see CONSTANT TABLES). `Model` holds what one segment
 * learns, plus its tree. The fields of Model are ordered so that what every preset touches comes first and the
 * big, lazily or preset-dependently touched tables come last (lane E's reasoning, frame.c encode_column_j()).
 * ---------------------------------------------------------------------------------------------------------- */
/* Everything a head decision needs that depends on the tree node alone sits in one 32-byte record, so that the
 * hot loop addresses it from one pointer. */
typedef struct {
    uint16_t child[2]; /* < 256: inner node; >= 256: leaf for symbol value-256; 0xFFFF while building */
    uint16_t t0;       /* fast fixed-rate counter by node alone: which symbols were heads a moment ago */
    uint16_t dcls;     /* depth class of the node: min(depth, 7) */
    int32_t w[4];      /* mixing weights of this node */
    /* CLAUDE 2026-12-18 (lane Q): byte offset of this node's first final-map row in Model.apt (v * 27 * 90), set by
     * seg_begin() for the fast decoder only; the lean decoder (THE LEAN DECODER WALK below) reads it from the record it already
     * loads for t0 and w instead of multiplying the node id by two constants (one register and two multiplies
     * fewer per prediction). Was the first of two padding words; the record stays 32 bytes. */
    uint32_t aptoff;
    int16_t s0c;       /* CLAUDE 2026-12-18 (lane Q): decoder (lite, mix, fast): st[t0 >> 4], kept up to date (SCACHE) */
    uint16_t pad;
} Node;

typedef struct {
    int16_t st[4096];          /* stretch: ln(p/(1-p)) in 1/256 units, by 12-bit probability */
    uint16_t sq[2 * 2816 + 1]; /* squash: 16-bit probability by stretched value -2816..2816 */
    uint32_t rc[1024];         /* 65536/(n+1.5): the step of an adaptive counter that has seen n decisions */
    /* CLAUDE 2026-12-18 (lane Q): 90 * (recency state of 3 symbols, 0..26) by (U << 3 | B), for the lean decoder
     * (THE LEAN DECODER WALK below): U says which of (s, c1, c2) lie below a node, B their next code bit. */
    uint16_t t90[64];
} Tables;

typedef struct {
    /* tree (per segment: each segment sends its own) */
    Node nd[NODES];                 /* children, the by-node counter and the mixing weights */
    uint32_t cw[256];               /* code word of each symbol, left-aligned in 32 bits */
    uint8_t cl[256];                /* its length in bits = leaf depth; 0 = absent */
    /* CLAUDE 2026-12-18 (lane J): encoder only: the inner nodes on the path from the root to each symbol's leaf,
     * path[c][k] = node at depth k (k < cl[c]); written by tree_from_depths() when the encoder builds its tree,
     * never read by the decoder. The encoder walked the tree like the decoder, loading child[bit] at each level
     * before the next level's counters could be loaded: a chain of dependent loads, about 5 cycles per level and
     * 5-8 levels per run head. With the path known in advance every level's loads are independent. */
    uint8_t path[256][MAX_DEPTH];
    unsigned nnodes;                /* CLAUDE 2026-12-17 (lane G): inner nodes of the tree (node ids 0..nnodes-1) */
    unsigned maxd;                  /* CLAUDE 2026-12-18 (lane Q): deepest leaf of the tree (tree_from_depths()) */
    unsigned t2bits;                /* log2 of the slots of t2 used for this segment (t2_bits(), lane E) */
    uint8_t seen[256];              /* CLAUDE 2026-12-17 (lane G): 1 when the symbol's rows are initialised */
    uint8_t lastlen[256];           /* class of the length of each symbol's previous run */
    /* run-length model, small parts */
    uint32_t lb[LK][4][8];          /* by step, rank class of this head, class of the previous run's length */
    int32_t wl[LK][4][2];
    uint32_t lm[32][32][4];         /* mantissa bits: by exponent, bit index, the bits above (first two only) */
    uint32_t hd[2][32];             /* header: leaf depths */
    uint16_t tr[81][8][4];          /* strong only: by recency state of 4 symbols, depth class, rank class */
    /* per-symbol rows, initialised when the symbol first heads a run (sym_init()) */
    uint32_t t1[256][NODES];        /* by current symbol and node: what follows this symbol */
    /* CLAUDE 2026-12-17 (lane G): la and apl keep lane D's order [step][symbol]: the first step (e = 0, most
     * runs end there) of every symbol then sits in 8 KiB of la and 23 KB of apl. A first version of this lane
     * used [symbol][step] so that sym_init() could fill one block per symbol; that spread the e = 0 cells over
     * 256 KiB and made the lite encoder 4% slower in cycles (lanes/G.md). */
    uint32_t la[LK][256][8];        /* by step, symbol, class of that symbol's previous run length */
    uint16_t apl[8][256][APM_KNOTS]; /* fast and strong: final map for the first 8 steps, by symbol */
    /* fast and strong only */
    uint8_t ins[NODES][256];        /* where symbol c is relative to node v: 0 not below, 1 below-left, 2 below-right */
    uint16_t apt[NODES * 27][APM_KNOTS]; /* final map by node and recency state of 3 symbols (run heads) */
    /* strong only */
    uint32_t t2[1 << T2_BITS];      /* by hash(current symbol, previous symbol) + node */
    /* CLAUDE 2026-12-18 (lane Q): the decoder's two additions sit at the END of the record, so that every field
     * before them keeps lane J's offset and the encoder, which never touches them, keeps its memory layout.
     * (Placing them there was also tried as a cure for the strong decoder's 5.6% more instructions (lanes/Q.md):
     * it is not the cause.) */
    /* decoder (lite, mix, fast): st[t1[s][v] >> 20], kept up to date (SCACHE) */
    int16_t s1c[256][NODES];
    /* decoder, fast preset only (THE LEAN DECODER WALK below): the first 21 code bits of each symbol spread three
     * bit positions apart, spread[c] bit 3k = bit k (from the root) of c's code word. Written by sym_init() when c
     * first heads a run; read only for symbols that have (the current one and c1, c2). */
    uint64_t spread[256];
} Model;

/* CLAUDE 2026-12-17 (lane G): the work area of one call: the constant tables and one model (pjm_enc_ws() keeps
 * using the caller's area for exactly this; extra models for threads are allocated).
 * CLAUDE 2026-12-18 (lane Q): the constant tables are no longer part of it: they are the static read-only PJM_TB
 * (see "CONSTANT TABLES" below), so pjm_state_bytes() is one Model. */
typedef struct {
    Model m;
} State;

size_t pjm_state_bytes(void) { return sizeof(State); }
size_t pjm_bound(size_t n) { return n + n / 8 + 1024; }

/* CLAUDE 2026-12-17 (lane G): number of segments of a block of n bytes (both directions; part of the format).
 * One segment per PJM_SEG_BYTES (4 MiB) of block, at most SEG_MAX. Why this size: cutting a block costs almost
 * nothing in bytes (each segment's own tree and fresh counters fit the local statistics; on the 26 block-sorting
 * panel files, all presets, the total moved by less than 0.03% for 2, 4 or 8 pieces; lanes/G.md), and segments of
 * at least 4 MiB keep the per-segment start-up (initialisation, tree header, 4 flush bytes) below 0.01% of the
 * work. Eight 4 MiB segments of a 32 MiB block give eight threads something to do. */
size_t pjm_segments(size_t n) {
    size_t k = n / PJM_SEG_BYTES;
    return k < 1 ? 1 : k > SEG_MAX ? SEG_MAX : k;
}

/* Logistic function at -2816, -2688, ... +2816 (in 1/256 units), as 16-bit probabilities. These 45 numbers are
 * round(65536/(1+exp(-x/256))) clamped to 1..65535: mathematics, not a library's table. They are also the
 * initial contents of every final-map row (the identity map). */
static const uint16_t SQ_KNOT[APM_KNOTS] = {
    1,     2,     3,     5,     8,     13,    22,    36,    60,    98,    162,   267,   439,   720,   1179,
    1921,  3108,  4971,  7812,  11955, 17625, 24743, 32768, 40793, 47911, 53581, 57724, 60565, 62428, 63615,
    64357, 64816, 65097, 65269, 65374, 65438, 65476, 65500, 65514, 65523, 65528, 65531, 65533, 65534, 65535};

/* CLAUDE 2026-12-18 (lane Q): CONSTANT TABLES. Lane D/G computed these tables (about 11,000 entries, about 90,000
 * instructions) at every call of the encoder and the decoder: on a block of a few kilobytes that was a large
 * part of the model's fixed cost (lanes/Q.md). They depend on nothing but SQ_KNOT, so they are now computed once,
 * at build time: gentables.c compiles this file with PJM_GEN_TABLES, runs tables_init() below and prints
 * pjm_tables.h, which every other build includes as the static read-only PJM_TB. tables_init() stays the one
 * definition of the tables; test.sh's step "tables" regenerates the header and compares it byte for byte with
 * the committed one. */
#ifdef PJM_GEN_TABLES
static Tables PJM_TB;
#else
#include "pjm_tables.h"
static const Tables PJM_TB = {PJM_TB_ST, PJM_TB_SQ, PJM_TB_RC, PJM_TB_T90};
#endif
#ifdef PJM_GEN_TABLES
static void tables_init(Tables *S) {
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
    /* CLAUDE 2026-12-18 (lane Q): t90 (see Tables). Bit 2 of U and B is the current symbol s, bit 1 is c1, bit 0
     * is c2. A symbol below the node goes left (ins = 1) when its bit is 0 and right (ins = 2) when it is 1, as
     * tree_from_depths() fills `ins`; a symbol not below the node has ins = 0. */
    for (unsigned i = 0; i < 64; i++) {
        const unsigned U = i >> 3, B = i & 7;
        unsigned st3 = 0;
        for (int j = 2; j >= 0; j--) st3 = st3 * 3 + (((U >> j) & 1) ? 1 + ((B >> j) & 1) : 0);
        S->t90[i] = (uint16_t)(st3 * 90);
    }
}
#endif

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
 * from n. CLAUDE 2026-12-17 (lane G): n is now the segment's length. */
static unsigned t2_bits(size_t n) {
    return n <= ((size_t)1 << 19) ? 16u : n <= ((size_t)1 << 20) ? 17u : (unsigned)T2_BITS;
}
/* CLAUDE 2026-12-17 (lane G): model_init() now initialises only what does not depend on the tree; the per-node
 * tables are initialised by nodes_init() once the tree is known, the per-symbol rows by sym_init() when the
 * symbol first heads a run. Every field a preset reads still holds the value lane D's model_init() gave it at the
 * moment it is first read, so the bytes are unchanged. (Lane D initialised t1 and la in full, 512 KiB, for every
 * block; apt in full, 622 KB, for fast and strong.) */
static void model_init(Model *M, int preset, size_t n) {
    memset(M->seen, 0, sizeof M->seen);
    memset(M->lastlen, 0, sizeof M->lastlen);
    M->t2bits = t2_bits(n);
    if (preset == PJM_STRONG) {
        fill32(M->t2, (size_t)1 << M->t2bits, CTR_INIT);
        fill16(&M->tr[0][0][0], 81 * 8 * 4, 32768);
    }
    fill32(&M->lb[0][0][0], LK * 4 * 8, CTR_INIT);
    fill32(&M->lm[0][0][0], 32 * 32 * 4, CTR_INIT);
    fill32(&M->hd[0][0], 2 * 32, CTR_INIT);
    for (int k = 0; k < LK; k++)
        for (int r = 0; r < 4; r++) M->wl[k][r][0] = M->wl[k][r][1] = W_INIT;
}
/* CLAUDE 2026-12-17 (lane G): the per-node part of lane D's model_init(), for the nodes of this tree only
 * (tree_from_depths() has set nnodes). The weights and t0 of nodes past nnodes are never read. */
static void nodes_init(Model *M, int preset) {
    for (unsigned v = 0; v < M->nnodes; v++) {
        M->nd[v].t0 = 32768;
        for (int i = 0; i < 4; i++) M->nd[v].w[i] = W_INIT;
    }
    if (preset >= PJM_FAST) apm_fill(M->apt, (size_t)M->nnodes * 27);
}
/* CLAUDE 2026-12-17 (lane G): the rows of symbol s, initialised when s first heads a run (seen[s] == 0). t1[s]
 * is read only for the tree's nodes. */
/* CLAUDE 2026-12-18 (lane Q): `dec` 1 also fills spread[s] for the lean fast decoder (see Model.spread). */
static PJM_NOINLINE void sym_init(const Tables *S, Model *M, unsigned s, int preset, int dec) {
    M->seen[s] = 1;
    if (dec && PJM_SCACHE(preset)) fill16((uint16_t *)M->s1c[s], M->nnodes, (uint16_t)S->st[CTR_INIT >> 20]);
    if (dec && preset == PJM_FAST) {
        uint64_t z = 0;
        for (unsigned k = 0; k < 21; k++) z |= (uint64_t)((M->cw[s] >> (31 - k)) & 1) << (3 * k);
        M->spread[s] = z;
    }
    fill32(M->t1[s], M->nnodes, CTR_INIT);
    for (int e = 0; e < LK; e++) fill32(M->la[e][s], 8, CTR_INIT);
    if (preset >= PJM_FAST)
        for (int e = 0; e < 8; e++) memcpy(M->apl[e][s], SQ_KNOT, sizeof SQ_KNOT);
}

/* ------------------------------------------------------------------------------------------------------------
 * Symbol tree. The stream carries only the leaf depths, in symbol order; an alphabetic prefix code is fully
 * determined by them. tree_from_depths is the single builder for both directions and also the validator.
 * CLAUDE 2026-12-17 (lane G): `ins` (64 KiB) is cleared and filled only when the preset reads it (fast and
 * strong); nnodes is recorded.
 * ---------------------------------------------------------------------------------------------------------- */
/* CLAUDE 2026-12-18 (lane J): with_path (encoder) also fills M->path (see Model). */
static int tree_from_depths(Model *M, const uint8_t *depth, int with_ins, int with_path) {
    for (int v = 0; v < NODES; v++) {
        M->nd[v].child[0] = M->nd[v].child[1] = 0xFFFF;
        M->nd[v].dcls = 0;
    }
    if (with_ins) memset(M->ins, 0, sizeof M->ins);
    uint64_t next = 0;  /* first code word not yet used, as a 32-bit binary fraction */
    unsigned nodes = 1; /* node 0 is the root */
    unsigned maxd = 0;  /* CLAUDE 2026-12-18 (lane Q): deepest leaf */
    for (unsigned c = 0; c < 256; c++) {
        unsigned d = depth[c];
        M->cl[c] = (uint8_t)d;
        M->cw[c] = 0;
        if (!d) continue;
        if (d > MAX_DEPTH || (next >> 32) || (next & ((1ull << (32 - d)) - 1))) return -1;
        uint32_t cw = (uint32_t)next;
        unsigned v = 0;
        for (unsigned k = 0; k < d; k++) {
            unsigned bit = (cw >> (31 - k)) & 1;
            if (with_ins) M->ins[v][c] = (uint8_t)(1 + bit);
            if (with_path) M->path[c][k] = (uint8_t)v; /* CLAUDE 2026-12-18 (lane J): node ids are < NODES = 256 */
            unsigned nx = M->nd[v].child[bit];
            if (k == d - 1) {
                if (nx != 0xFFFF) return -1;
                M->nd[v].child[bit] = (uint16_t)(256 + c);
            } else {
                if (nx == 0xFFFF) {
                    if (nodes == NODES) return -1;
                    nx = nodes++;
                    M->nd[v].child[bit] = (uint16_t)nx;
                    M->nd[nx].dcls = (uint16_t)(k + 1 < 7 ? k + 1 : 7);
                } else if (nx >= 256) {
                    return -1;
                }
                v = nx;
            }
        }
        M->cw[c] = cw;
        next += 1ull << (32 - d);
        if (d > maxd) maxd = d;
    }
    M->nnodes = nodes;
    M->maxd = maxd;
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
/* CLAUDE 2026-12-17 (lane G): heads[c] is set to 1 when c heads a run (for the encoder's up-front sym_init()). */
static int choose_depths(const uint8_t *x, size_t n, uint8_t *depth, uint64_t *run_count, uint8_t *heads) {
    memset(depth, 8, 256);
    uint64_t w[256] = {0}, runs = 0;
    /* CLAUDE 2026-12-24 (lane W): W3a, THE COUNTING PASS WITHOUT A BRANCH PER RUN (same w[] and runs, so the same tree
     * and the same bytes in every preset). Lane D's loop was
     *     unsigned prev = 256; for (i < n) { c = x[i]; if (c != prev) { w[c]++; runs++; prev = c; } }
     * Its branch is taken once per run, where the predictor cannot know it (the panel's columns have 0.06 to 1 runs
     * per byte); lane J measured this pass with the initialisation at 3.5 of lite's 41.9 encode cycles per byte
     * (DESIGN.md 7.1, before lane J; lane J did not change it). Now every byte adds (x[i] != x[i-1]) to its own
     * value's count (x[0] counts 1, as prev = 256 did): w[c] = the number of i with x[i] = c and i = 0 or x[i] !=
     * x[i-1], which is lane D's count, and runs = the sum of w. Four tables used in turn (i mod 4 from i = 1) keep
     * the read-modify-writes of one value apart: inside a run every byte hits the same cell, and with one table each
     * add would wait for the store before it. 4 KiB on the stack; a table counts at most n/4 + 1 < 2^31 heads.
     * CLAUDE 2026-12-24 (lane RF): PROVENANCE (R5-verify-review nit 5). Splitting one count table into several used
     * in turn is lane W's own construction here, written from the store-to-load dependency argument above; no
     * published source and no library code was used (lanes/W.md: nothing on the provenance list was opened), and no
     * published source is claimed for it. Why it is correct: every position i >= 1 adds its 0 or 1 to exactly one
     * table (q = (i - 1) mod 4 inside the unrolled loop, table 0 in the tail), x[0] adds 1 to table 0, and integer
     * addition is associative and commutative, so t[0][c] + t[1][c] + t[2][c] + t[3][c] is lane D's single count of
     * run heads of value c, whatever the order. model/test.sh and every PJM frame of the differentials are
     * unchanged by it (lanes/W.md, R5-verify-review section 3). */
    {
        uint32_t t[4][256];
        memset(t, 0, sizeof t);
        if (n) {
            t[0][x[0]] = 1;
            size_t i = 1;
            for (; i + 4 <= n; i += 4) {
                const unsigned p = x[i - 1], a = x[i], b = x[i + 1], c = x[i + 2], d = x[i + 3];
                t[0][a] += a != p;
                t[1][b] += b != a;
                t[2][c] += c != b;
                t[3][d] += d != c;
            }
            for (; i < n; i++) t[0][x[i]] += x[i] != x[i - 1];
        }
        for (int c = 0; c < 256; c++) {
            w[c] = (uint64_t)t[0][c] + t[1][c] + t[2][c] + t[3][c];
            runs += w[c];
        }
    }
    *run_count = runs;
    for (int c = 0; c < 256; c++) heads[c] = w[c] != 0;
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
/* CLAUDE 2026-12-26 (lane BF): choose_depths() WITHOUT ITS COUNTING PASS. wc[c] is the segment's run-head count of
 * byte c, exactly choose_depths()'s w[c] after its counting block: the number of positions i of the segment x[0..n)
 * with x[i] = c and (i == 0 or x[i] != x[i-1]). The byte level's last induction sweep counts them while it writes the
 * column (sort.c, induce(), "BF"), so the encoder need not read the column again. From here on this is choose_depths()'s
 * code after the counting block, statement for statement (same runs, same floor, same bisection, same deepest test), so
 * the same depth[], *run_count, heads[] and return value follow from the same w[]; choose_depths() itself is unchanged
 * (no lane owns it). A BF_CHECK build compares the two on every segment (encode_segment()). ROUND8.md lane BF (a). */
static int depths_from_counts(const uint32_t *wc, size_t n, uint8_t *depth, uint64_t *run_count, uint8_t *heads) {
    memset(depth, 8, 256);
    uint64_t w[256], runs = 0;
    for (int c = 0; c < 256; c++) {
        w[c] = wc[c];
        runs += w[c];
    }
    *run_count = runs;
    for (int c = 0; c < 256; c++) heads[c] = w[c] != 0;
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
    uint64_t *q, *qbase;
} Coder;

/* Diagnostic build only (-DPJ_STATS, see build.sh: pjdrive-stats): the encoder adds up the ideal code length of
 * every decision by class (tree header, first length step, later length steps, mantissa bits, tree depth 0..11+)
 * and pjm_enc_preset prints the split on stderr. It uses floating point and static counters, so it is neither
 * thread-safe nor part of the codec; the coded bytes are the same with and without it.
 * CLAUDE 2026-12-17 (lane G): the decoder's head walk does not set the class (it is never counted there). */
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
/* CLAUDE 2026-12-18 (lane J): THE ENCODER'S DECISION QUEUE. Measured before this lane (lanes/J.md, model alone):
 * the coder by itself, replayed in a tight loop over recorded decisions, costs about 9 cycles per decision,
 * because each decision's interval depends on the one before (subtract, multiply, shift, add, select: about 7
 * cycles of latency); and the encoder could not start that chain before the decision's prediction was ready
 * (several dependent table loads after the node is known). The encoder knows every bit in advance, so the
 * model no longer hands its decision to the coder at once: coder_bit() (encoder side) appends the decision
 * (probability and bit) to a queue and codes the decision appended PJM_ENC_LAG calls earlier, whose
 * probability has long been computed. The coder then runs on the queue's tail while the model works ahead;
 * the out-of-order core overlaps the two. The decisions are coded in the same order with the same
 * arithmetic, so the bytes are identical.
 *  - Queue entries are 64-bit: e = p << 48 | bit (p = P(bit = 1) in 1/65536 units, 1..65535). The coder's
 *    step (hi - lo) * p >> 16 is then the high 64 bits of the 128-bit product (hi - lo) * e: with r = hi - lo <
 *    2^32, r * e = r*p*2^48 + r*bit, and the low part ((r*p) mod 2^16)*2^48 + r*bit < 2^64 (the first term is at
 *    most 2^64 - 2^48, the second below 2^32), so no carry reaches the high half. One multiply-high instruction
 *    (umulh on arm64, mul on x86-64) replaces multiply and shift on the chain. Compilers without a 128-bit type
 *    use the plain formula (same value).
 *  - The first PJM_ENC_LAG decisions of a segment have nothing before them to code: seg_begin() queues its
 *    decisions (at least 8: the first symbol, plus the tree header when the segment is shaped) without coding
 *    and then codes all but the last PJM_ENC_LAG (enc_drain()); from then on every queued decision codes one.
 *    Hence 1 <= PJM_ENC_LAG <= 8; 0 is lane D's direct coding (kept for A/B builds).
 *  - The queue is a linear buffer (no index masking): enc_room(), once per run, moves the last PJM_ENC_LAG
 *    entries to the front when fewer than 128 places are left (a run queues at most 32 + 31 + 24 decisions).
 *    The entries are 64-bit so that their stores cannot alias the model's 32-bit and 16-bit counters (the
 *    compiler would otherwise reload counters after each queue store).
 *  - encode_segment() codes the last PJM_ENC_LAG entries before the 4-byte flush.
 * Measured (lanes/J.md): lag 8, 16, 32 and 128 performed alike; 8 is used. */
#ifndef PJM_ENC_LAG
#define PJM_ENC_LAG 8
#endif
#if PJM_ENC_LAG < 0 || PJM_ENC_LAG > 8
#error "PJM_ENC_LAG must be 0..8 (seg_begin queues at least 8 decisions)"
#endif
#define PJM_QBUF 512
PJM_INLINE uint64_t enc_entry(uint32_t p1, int bit) { return (uint64_t)p1 << 48 | (uint64_t)(unsigned)bit; }
PJM_INLINE void enc_code(Coder *c, uint64_t e) {
    const uint32_t r = c->hi - c->lo;
#if defined(__SIZEOF_INT128__)
    const uint32_t t = (uint32_t)(((unsigned __int128)r * e) >> 64);
#else
    const uint32_t t = (uint32_t)(((uint64_t)r * (uint32_t)(e >> 48)) >> 16);
#endif
    const uint32_t cut = c->lo + t;
    if (e & 1) c->hi = cut;
    else c->lo = cut + 1;
    if (PJM_UNLIKELY(((c->lo ^ c->hi) >> 24) == 0)) {
        do {
            if (c->pos < c->lim) c->out[c->pos] = (uint8_t)(c->lo >> 24);
            c->pos++;
            c->lo <<= 8;
            c->hi = c->hi << 8 | 255u;
        } while (((c->lo ^ c->hi) >> 24) == 0);
    }
}
PJM_INLINE void enc_room(Coder *c) {
#if PJM_ENC_LAG
    if (PJM_UNLIKELY(c->q > c->qbase + (PJM_QBUF - 128))) {
        memmove(c->qbase, c->q - PJM_ENC_LAG, PJM_ENC_LAG * sizeof *c->q);
        c->q = c->qbase + PJM_ENC_LAG;
    }
#else
    (void)c;
#endif
}
/* seg_begin() only: queue a decision without coding one */
PJM_INLINE void enc_push(Coder *c, uint32_t p1, int bit) {
#ifdef PJ_STATS
    pj_bits[pj_cls] -= log2((bit ? p1 : 65536 - p1) / 65536.0); pj_cnt[pj_cls]++;
#endif
#if PJM_ENC_LAG
    *c->q++ = enc_entry(p1, bit);
#else
    enc_code(c, enc_entry(p1, bit));
#endif
}
/* seg_begin() only: code all queued decisions but the last PJM_ENC_LAG and move those to the front */
PJM_INLINE void enc_drain(Coder *c) {
#if PJM_ENC_LAG
    if (c->q - c->qbase <= PJM_ENC_LAG) return; /* nothing to code yet (the first header symbol) */
    const uint64_t *e = c->qbase;
    for (; e < c->q - PJM_ENC_LAG; e++) enc_code(c, *e);
    memmove(c->qbase, e, PJM_ENC_LAG * sizeof *e);
    c->q = c->qbase + PJM_ENC_LAG;
#else
    (void)c;
#endif
}
PJM_INLINE int coder_bit(Coder *c, uint32_t p1, int bit, const int dec) {
    if (!dec) { /* CLAUDE 2026-12-18 (lane J): the encoder queues (see "THE ENCODER'S DECISION QUEUE") */
#ifdef PJ_STATS
        pj_bits[pj_cls] -= log2((bit ? p1 : 65536 - p1) / 65536.0); pj_cnt[pj_cls]++;
#endif
#if PJM_ENC_LAG
        uint64_t *const q = c->q;
        *q = enc_entry(p1, bit);
        enc_code(c, q[-PJM_ENC_LAG]);
        c->q = q + 1;
#else
        enc_code(c, enc_entry(p1, bit));
#endif
        return bit;
    }
    /* CLAUDE 2026-12-18 (lane J): from here on only the decoder runs (the encoder returned above); lane D's
     * encoder branches below are left as they were but are no longer reached. enc_code() is lane D's encoder
     * step with the queue's entry format. */
    uint32_t cut = c->lo + (uint32_t)(((uint64_t)(c->hi - c->lo) * p1) >> 16);
    if (dec) bit = c->code <= cut;
#ifdef PJ_STATS
    if (!dec) { pj_bits[pj_cls] -= log2((bit ? p1 : 65536 - p1) / 65536.0); pj_cnt[pj_cls]++; }
#endif
    /* CLAUDE 2026-12-17 (lane G): the decoder writes this as selects (the compiler emits conditional moves)
     * rather than an if/else on the bit: there the bit is known late and a branch on it mispredicts. The encoder
     * keeps lane D's if/else (fewer instructions; its bit is known early). Same values. */
    if (dec) {
        const uint32_t m = (uint32_t)0 - (uint32_t)bit;
        c->hi = (cut & m) | (c->hi & ~m);
        c->lo = ((cut + 1) & ~m) | (c->lo & m);
    } else if (bit) {
        c->hi = cut;
    } else {
        c->lo = cut + 1;
    }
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
PJM_INLINE uint32_t ctr_update(const Tables *S, uint32_t v, int bit, uint32_t limit) {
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
PJM_INLINE int direct_bit(const Tables *S, Coder *c, uint32_t *ctr, uint32_t limit, int bit, const int dec) {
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
/* Mixer weight step. Unsigned addition: a hostile stream must not be able to cause signed overflow. */
PJM_INLINE int32_t w_step(int32_t w, int st, int err) {
    return (int32_t)((uint32_t)w + (uint32_t)((st * err + (1 << (MIX_SHIFT - 1))) >> MIX_SHIFT));
}
/* CLAUDE 2026-12-17 (lane G): the skip rule as a mask: all ones when the decision must update its counters and
 * weights (|err| >= SKIP_ERR), zero otherwise. The decoder applies updates through it instead of branching on a
 * value that depends on the bit just decoded. */
PJM_INLINE uint32_t upd_mask(int err) {
    return (uint32_t)0 - (uint32_t)((uint32_t)(err + SKIP_ERR - 1) > 2u * (SKIP_ERR - 1));
}
PJM_INLINE uint32_t sel32(uint32_t m, uint32_t yes, uint32_t no) { return (yes & m) | (no & ~m); }

/* CLAUDE 2026-12-17 (lane G): one head decision is now split into a prediction (head_pred: everything up to the
 * probability given to the coder) and an update (head_update). The arithmetic is lane D's head_bit_lite,
 * head_bit2 and head_bit4 with refine_and_code, unchanged; only the order in which the decoder evaluates it
 * changed (pjm.c header, LANE G item 1). The pointers say which counters the update moves. */
typedef struct {
    int s0, s1, s2, s3; /* stretched inputs (s2, s3: strong only) */
    int pm;             /* the mixer's probability (lite: the coded one) */
    int p;              /* the probability given to the coder */
    int u;              /* x + 2816: final-map position (fast, strong) */
    /* CLAUDE 2026-12-17 (lane G): the cells the prediction read, kept for the update, which used to find them
     * again (three to four recency-state loads and the index arithmetic, twice per decision) */
    uint16_t *apm;      /* final-map row (fast, strong) */
    uint16_t *trc;      /* tr cell (strong) */
    uint32_t *t2p;      /* t2 slot (strong) */
} HPred;
typedef struct {
    const Tables *tb;
    Model *M;
    uint32_t *t1row;    /* t1[s] for the symbol s of the run just ended */
    unsigned s, c1, c2, c3, rcls, h2, t2mask;
} HCtx;

PJM_INLINE uint16_t *apt_row(const HCtx *h, unsigned v) {
    const uint8_t *ins = h->M->ins[v];
    const unsigned st3 = ((unsigned)ins[h->s] * 3 + ins[h->c1]) * 3 + ins[h->c2]; /* 0..26 */
    return h->M->apt[v * 27 + st3];
}
PJM_INLINE uint16_t *tr_cell(const HCtx *h, unsigned v) {
    const uint8_t *ins = h->M->ins[v];
    const unsigned st3 = ((unsigned)ins[h->s] * 3 + ins[h->c1]) * 3 + ins[h->c2];
    return &h->M->tr[st3 * 3 + ins[h->c3]][h->M->nd[v].dcls][h->rcls];
}
/* Prediction at node v. Contexts (lane D): nd[v].t0, the by-node counter; t1[s][v], what follows s;
 * t2[hash(s, c1) + v] and tr[recency state][depth][rcls] (strong); final map by node and recency state (fast,
 * strong). */
/* CLAUDE 2026-12-18 (lane J): the final-map part of head_pred() (fast, strong) on its own, so that the decoder can
 * apply it to the chosen child only (see PJM_DEC_LATE_APM). Lane D's arithmetic, unchanged. */
PJM_INLINE void head_apm(const HCtx *h, unsigned v, HPred *o) {
    uint16_t *const apm = apt_row(h, v);
    o->apm = apm;
    const int idx = o->u >> 7, fr = o->u & 127;
    const int a0 = apm[idx], a1 = apm[idx + 1];
    const int pa = a0 + (((a1 - a0) * fr) >> 7);
    o->p = (o->pm + pa + 1) >> 1; /* the mean of the mixed and the refined probability */
}
/* CLAUDE 2026-12-18 (lane J): `part` 1 stops before the final map (fast, strong): o->p is then not set */
PJM_INLINE void head_pred_p(const HCtx *h, unsigned v, HPred *o, const int preset, const int part);
PJM_INLINE void head_pred(const HCtx *h, unsigned v, HPred *o, const int preset) { head_pred_p(h, v, o, preset, 0); }
PJM_INLINE void head_pred_p(const HCtx *h, unsigned v, HPred *o, const int preset, const int part) {
    const Tables *S = h->tb;
    const Node *nd = &h->M->nd[v];
    const int s0 = S->st[nd->t0 >> 4], s1 = S->st[h->t1row[v] >> 20];
    o->s0 = s0;
    o->s1 = s1;
    o->apm = NULL; /* set below for the presets that use them */
    o->trc = NULL;
    o->t2p = NULL;
    if (preset == PJM_LITE) {
        const int x = (s0 + s1) >> 1;
        o->pm = o->p = S->sq[x + 2816];
        o->s2 = o->s3 = o->u = 0;
        return;
    }
    int x;
    if (preset == PJM_STRONG) {
        uint32_t *const t2p = &h->M->t2[(h->h2 + v) & h->t2mask];
        uint16_t *const trc = tr_cell(h, v);
        o->t2p = t2p;
        o->trc = trc;
        const int s2 = S->st[*t2p >> 20], s3 = S->st[*trc >> 4];
        o->s2 = s2;
        o->s3 = s3;
        x = clamp_x((int64_t)nd->w[0] * s0 + (int64_t)nd->w[1] * s1 + (int64_t)nd->w[2] * s2 +
                    (int64_t)nd->w[3] * s3);
    } else {
        o->s2 = o->s3 = 0;
        x = clamp_x((int64_t)nd->w[0] * s0 + (int64_t)nd->w[1] * s1);
    }
    const int pm = S->sq[x + 2816];
    o->pm = pm;
    o->u = x + 2816;
    if (preset == PJM_MIX) {
        o->p = pm;
    } else if (!part) {
        head_apm(h, v, o);
    }
}
/* Update after the decision at node v. Lane D's rule: the final map always moves; the counters and weights only
 * when the mixer was off by SKIP_ERR or more (lite has no such rule). `masked` (decoder): the skip rule through
 * upd_mask() instead of a branch; same values. */
PJM_INLINE void head_update(const HCtx *h, unsigned v, const HPred *o, int bit, const int preset, const int masked) {
    const Tables *S = h->tb;
    Node *nd = &h->M->nd[v];
    uint32_t *p1 = &h->t1row[v];
    if (preset == PJM_LITE) {
        nd->t0 = fix_update(nd->t0, bit, T0_SHIFT);
        *p1 = ctr_update(S, *p1, bit, LIM_T1);
        return;
    }
    if (preset != PJM_MIX) {
        uint16_t *const apm = o->apm;
        const int idx = o->u >> 7;
        const int target = bit ? 65535 : 0;
        const int a0 = apm[idx], a1 = apm[idx + 1];
        apm[idx] = (uint16_t)(a0 + ((target - a0) >> APM_RATE));
        apm[idx + 1] = (uint16_t)(a1 + ((target - a1) >> APM_RATE));
    }
    const int err = (bit << 16) - o->pm;
    if (masked) {
        const uint32_t m = upd_mask(err);
        nd->w[0] = (int32_t)sel32(m, (uint32_t)w_step(nd->w[0], o->s0, err), (uint32_t)nd->w[0]);
        nd->w[1] = (int32_t)sel32(m, (uint32_t)w_step(nd->w[1], o->s1, err), (uint32_t)nd->w[1]);
        nd->t0 = (uint16_t)sel32(m, fix_update(nd->t0, bit, T0_SHIFT), nd->t0);
        *p1 = sel32(m, ctr_update(S, *p1, bit, LIM_T1), *p1);
        if (preset == PJM_STRONG) {
            uint32_t *p2 = o->t2p;
            uint16_t *p3 = o->trc;
            nd->w[2] = (int32_t)sel32(m, (uint32_t)w_step(nd->w[2], o->s2, err), (uint32_t)nd->w[2]);
            nd->w[3] = (int32_t)sel32(m, (uint32_t)w_step(nd->w[3], o->s3, err), (uint32_t)nd->w[3]);
            *p2 = sel32(m, ctr_update(S, *p2, bit, LIM_T2), *p2);
            *p3 = (uint16_t)sel32(m, fix_update(*p3, bit, TR_SHIFT), *p3);
        }
    } else if (err >= SKIP_ERR || err <= -SKIP_ERR) {
        nd->w[0] = w_step(nd->w[0], o->s0, err);
        nd->w[1] = w_step(nd->w[1], o->s1, err);
        nd->t0 = fix_update(nd->t0, bit, T0_SHIFT);
        *p1 = ctr_update(S, *p1, bit, LIM_T1);
        if (preset == PJM_STRONG) {
            uint32_t *p2 = o->t2p;
            uint16_t *p3 = o->trc;
            nd->w[2] = w_step(nd->w[2], o->s2, err);
            nd->w[3] = w_step(nd->w[3], o->s3, err);
            *p2 = ctr_update(S, *p2, bit, LIM_T2);
            *p3 = fix_update(*p3, bit, TR_SHIFT);
        }
    }
}

/* ------------------------------------------------------------------------------------------------------------
 * CLAUDE 2026-12-18 (lane Q): THE LEAN DECODER WALK (lean_walk(); lite, mix and fast, PJM_DEC_LEAN). Same model,
 * same arithmetic, same bytes; only how the decoder holds and finds things changed. Lane G's walk (one level of
 * look-ahead: both children are predicted while the current decision is decoded) is kept; strong keeps lane G's
 * code unchanged.
 * Why: lite decode is bound by the latency of one tree level (decision -> chosen child -> its prediction ready),
 * not by its instruction count: removing every head update made lite only 20% faster, decoding two or four
 * segments in lock step made fast 5-6% SLOWER, and a two-level look-ahead (four grandchildren predicted per level)
 * cost +60% instructions and +22% cycles (lanes/Q.md). So the changes shorten what one level waits for and take
 * live values out of the loop (the compiled lane G/J fast decoder kept about 37 values live in its head loop
 * against 28 usable registers and spent about 25 of its about 165 instructions per level on spills, reloads and
 * rematerialised constants).
 *  1. STRETCH CACHES. A prediction needs st[t0 >> 4] and st[t1[s][v] >> 20]: a counter load, then a dependent
 *     table load. The decoder now keeps both stretched values next to the counters: Node.s0c and Model.s1c[s][v]
 *     (int16). lean_update() refreshes them after every update (s0c = st[t0 >> 4], s1c = st[t1 >> 20]), so they
 *     always equal what lane D computes from the counters; seg_begin() and sym_init() set them where the counters
 *     are initialised. One dependent load less on the path from a decision to the next prediction: the largest
 *     single step of this lane (fast decode: from -3% to -9% against lane J, lanes/Q.md).
 *  2. A prediction is two registers (LPred): R = p << 48 | pm (lite: p << 48) and, for fast, kp = the address of
 *     the two final-map knots it interpolated. The coder takes R directly: (hi - lo) * p >> 16 is the high half of
 *     (hi - lo) * R, by lane J's proof at "THE ENCODER'S DECISION QUEUE" with pm < 2^16 in place of the bit
 *     (r * pm < 2^48, so the low half cannot carry). The update reads pm from R, s0 and s1 from the caches (v's
 *     cells are unchanged between its prediction and its update) and the knots through kp.
 *  3. For fast, the recency state of a node (which of s, c1, c2 lie below it and on which side; lane D's `ins`
 *     table, three byte loads and two multiply-adds per prediction) is carried down the walk instead: U = which of
 *     the three symbols lie below the current node, Zk = their code bits from the current depth on (Model.spread,
 *     3 bits per depth). For child b of a node at depth k: U_b = U & (B_k if b else ~B_k), and the state is
 *     Tables.t90[U_b << 3 | B_{k+1}] (already times 90, the bytes of one final-map row). Proof that it equals
 *     ins: a symbol c is below an inner node at depth k exactly when the first k bits of its code word equal the
 *     node's path (a prefix code: if c's leaf were at depth <= k on that path the node could not be inner), and
 *     then ins = 1 + bit k of the code word. The row is apt + Node.aptoff + t90 (no multiplies).
 *     Model.spread holds 21 code bits, so this path serves trees whose deepest leaf is at most 21 (LEAN_MAXD):
 *     an inner node is then at depth <= 20 and needs B_k for k <= 20. Deeper trees (possible in a valid stream,
 *     up to MAX_DEPTH = 24; never produced by this encoder on the panel) take lane G's path, which reads `ins`;
 *     the decoder builds `ins` only for them. So the fast decoder no longer clears and fills the 64 KiB `ins`.
 *  4. Mix and fast apply lane D's skip rule through upd_mask() (lane G did so for mix only; for fast in this
 *     form the mask measured 3% fewer cycles than the branch).
 *  5. The final map's two knots are read and written as one 32-bit word (knots_get/knots_put; two 16-bit
 *     accesses on a big-endian or non-GCC/Clang target, same values).
 *  6. Lite and mix load the grandchildren ids one level ahead (lane J's PJM_DEC_GRAND, PJM_LEAN_GRAND here).
 *     CLAUDE 2026-12-19 (lane S): fast too.
 * Tried and not kept (lanes/Q.md): lock step of 2 and 4 segments (+5%), two-level look-ahead (+22%), the coder on
 * an offset interval (r = hi - lo, d = code - lo; +2.5%), the walk as an out-of-line function, branch-free leaf
 * handling (+2.5%), the clamp as an unlikely branch (+2%), a cached product w0 * s0 (+1%), stretch caches in the
 * mix ENCODER (+10% instructions, no gain).
 * ---------------------------------------------------------------------------------------------------------- */
#if (defined(__GNUC__) || defined(__clang__)) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define PJM_LE16X2 1
#else
#define PJM_LE16X2 0
#endif
PJM_INLINE uint32_t knots_get(const uint16_t *kp) {
#if PJM_LE16X2
    uint32_t w;
    memcpy(&w, kp, 4);
    return w;
#else
    return (uint32_t)kp[0] | (uint32_t)kp[1] << 16;
#endif
}
PJM_INLINE void knots_put(uint16_t *kp, uint32_t w) {
#if PJM_LE16X2
    memcpy(kp, &w, 4);
#else
    kp[0] = (uint16_t)w;
    kp[1] = (uint16_t)(w >> 16);
#endif
}
typedef struct {
    uint64_t R;   /* p << 48 | pm: the coded probability and the mixer's (lite: p << 48) */
    uint16_t *kp; /* fast: &apt[row][idx], the two knots the prediction interpolated */
} LPred;
/* head_pred() for lite, mix and fast with the stretch caches (SCACHE) and, for fast, the row given by t90 (see
 * above); same arithmetic */
PJM_INLINE void lean_pred(const Tables *S, const Model *M, const int16_t *s1row, unsigned k, unsigned t90, LPred *o,
                          const int preset) {
    const Node *nd = &M->nd[k];
    const int s0 = nd->s0c, s1 = s1row[k];
    if (preset == PJM_LITE) {
        o->R = (uint64_t)S->sq[((s0 + s1) >> 1) + 2816] << 48;
        (void)t90;
        return;
    }
    const int x = clamp_x((int64_t)nd->w[0] * s0 + (int64_t)nd->w[1] * s1);
    const unsigned u = (unsigned)(x + 2816);
    const unsigned pm = S->sq[u];
    if (preset == PJM_MIX) {
        o->R = (uint64_t)pm << 48 | pm;
        (void)t90;
        return;
    }
    uint16_t *const kp = (uint16_t *)(uintptr_t)((const uint8_t *)M->apt + nd->aptoff + t90) + (u >> 7);
    const uint32_t kn = knots_get(kp);
    const int a0 = (int)(kn & 0xFFFF), a1 = (int)(kn >> 16);
    const int pa = a0 + (((a1 - a0) * (int)(u & 127)) >> 7);
    const unsigned p = (unsigned)((int)pm + pa + 1) >> 1;
    o->R = (uint64_t)p << 48 | pm;
    o->kp = kp;
}
/* coder_bit() (decoder half) with the probability in R's top 16 bits */
PJM_INLINE int coder_dec_R(Coder *c, uint64_t R) {
#if defined(__SIZEOF_INT128__)
    const uint32_t t = (uint32_t)(((unsigned __int128)(c->hi - c->lo) * R) >> 64);
#else
    const uint32_t t = (uint32_t)(((uint64_t)(c->hi - c->lo) * (uint32_t)(R >> 48)) >> 16);
#endif
    const uint32_t cut = c->lo + t;
    const int bit = c->code <= cut;
    const uint32_t m = (uint32_t)0 - (uint32_t)bit;
    c->hi = (cut & m) | (c->hi & ~m);
    c->lo = ((cut + 1) & ~m) | (c->lo & m);
    while (((c->lo ^ c->hi) >> 24) == 0) {
        c->code = c->code << 8 | (c->pos < c->lim ? c->in[c->pos] : 0u);
        c->pos++;
        c->lo <<= 8;
        c->hi = c->hi << 8 | 255u;
    }
    return bit;
}
/* head_update() for lite, mix and fast, keeping the stretch caches; mix and fast apply lane D's skip rule through
 * the mask (upd_mask(); measured for fast in this form: 3% fewer cycles than the branch, lanes/Q.md) */
PJM_INLINE void lean_update(const Tables *S, Model *M, uint32_t *t1row, int16_t *s1row, unsigned v, const LPred *o,
                            int bit, const int preset) {
    Node *nd = &M->nd[v];
    uint32_t t1 = t1row[v];
    uint16_t t0 = nd->t0;
    if (preset == PJM_LITE) {
        t0 = fix_update(t0, bit, T0_SHIFT);
        t1 = ctr_update(S, t1, bit, LIM_T1);
    } else {
        if (preset == PJM_FAST) {
            const int target = bit ? 65535 : 0;
            const uint32_t kn = knots_get(o->kp);
            const int a0 = (int)(kn & 0xFFFF), a1 = (int)(kn >> 16);
            const uint32_t n0 = (uint16_t)(a0 + ((target - a0) >> APM_RATE));
            const uint32_t n1 = (uint16_t)(a1 + ((target - a1) >> APM_RATE));
            knots_put(o->kp, n0 | n1 << 16);
        }
        const int err = (bit << 16) - (int)(o->R & 0xFFFF);
        const int s0 = nd->s0c, s1 = s1row[v]; /* the inputs of the prediction: v's cells are unchanged since */
        const uint32_t mk = upd_mask(err);
        nd->w[0] = (int32_t)sel32(mk, (uint32_t)w_step(nd->w[0], s0, err), (uint32_t)nd->w[0]);
        nd->w[1] = (int32_t)sel32(mk, (uint32_t)w_step(nd->w[1], s1, err), (uint32_t)nd->w[1]);
        t0 = (uint16_t)sel32(mk, fix_update(t0, bit, T0_SHIFT), t0);
        t1 = sel32(mk, ctr_update(S, t1, bit, LIM_T1), t1);
    }
    nd->t0 = t0;
    t1row[v] = t1;
    nd->s0c = S->st[t0 >> 4];
    s1row[v] = S->st[t1 >> 20];
}
/* ------------------------------------------------------------------------------------------------------------
 * CLAUDE 2026-12-26 (lane HW): THE FAST DECODER'S OWN HEAD WALK (hw_walk_fast(); plan/ROUND9.md lane HW part A).
 * Same model, same arithmetic, same decisions in the same order: the bytes and every decoded value are lean_walk()'s
 * for fast. Only how the compiled loop holds its values changed. lean_walk() calls it for fast when PJM_HW_WALK is 1;
 * lite and mix keep lean_walk() and its machine code.
 * Why (lane HW step 0, otool of bench/bin/p4j-r8, lanes/HW.md): the fast head loop kept more values live than the
 * core's registers. Per executed level (two inner children) it made about 29 stack accesses: the four table bases
 * (Tables.t90, .sq, .st and the final map Model.apt: 8 reloads per level, once per child prediction), s1row and
 * t1row, the four grandchildren ids (4 stores + 4 reloads), the two children's recency states U0 and U1 (2 + 2), the
 * child-0 prediction (R and kp: 2 + 2), the input pointer, and the node array's base. Register pressure is a
 * question of how many values are live at once (Chaitin, "Register allocation and spilling via graph coloring",
 * SIGPLAN 1982), so each switch below takes values out of the loop's live set; the one-level look-ahead itself (both
 * children predicted during the decision: Roth and Sohi, "Speculative data-driven multithreading", HPCA 2001) is kept.
 *  PJM_HW_TB   one register for the four constant tables: Tables.st, .sq, .rc and .t90 are read through ONE base (the
 *              Tables pointer) with each table's offset added to the index (hw_tb16()/hw_tb32(); HW_SQ, HW_RC, HW_T90
 *              are offsetof() / element size: the layout of Tables is not changed and not assumed). The index sums
 *              go through HW_OPAQUE (an empty asm statement: no instruction) so that the compiler cannot split them
 *              back into four hoisted bases.
 *  PJM_HW_G    the grandchildren ids as two 32-bit words: Node.child[0..1] of a child is one 4-byte load (child[0] in
 *              the low half), both children's words in one 64-bit value; the bit selects one word, which is the next
 *              level's (k0, k1). Was four 16-bit loads, four ids live across the decision and two selects.
 *  PJM_HW_U    U0 and U1 (the children's recency states, lane Q item 3) are not kept across the decision: after it,
 *              U = U & (bit ? Bk : ~Bk) = U & ~(Bk ^ m) with m = 0 - bit (U <= 7, so only Bk's three bits matter).
 *  PJM_HW_KP   the final-map address from the node array's base (Model *M, which the walk holds: nd is Model's first
 *              field) plus one 32-bit offset (Node.aptoff + offsetof(Model, apt) + the recency state's row + the knot),
 *              instead of a separate base for Model.apt. Node.aptoff keeps its meaning (seg_begin() unchanged).
 *  PJM_HW_DOT  the mixer's two products formed separately (each through HW_OPAQUE: two smull and an add instead of
 *              smull + smaddl, which made the second product wait for the first).
 *  PJM_HW_CLAMP the stretch clamp as two selects with the lower bound applied first through HW_OPAQUE (was a chain of
 *              compares on the rematerialised constants); the squash index is the unsigned u = x + 2816 (hw_sq()).
 *  PJM_HW_P1   the interpolation's pm + a0 + 1 formed (HW_OPAQUE) while the multiply of the knot difference runs, so
 *              the multiply's result needs one add and one shift: p = (b1 + ((a1 - a0) * fr >> 7)) >> 1, the same value.
 * Every switch keeps every value: the same loads (except that two 16-bit loads become one 32-bit load of the same
 * two fields), the same arithmetic, the same stores. Measured one by one: lanes/HW.md part A. KEPT (defaults): G,
 * CLAMP and P1 (pjlpair, 33 strings, column mode, both orders: -1.7% of fast's model decode cycles beyond the A/A).
 * Dropped: TB (+0.8%), KP (+1.4%), U (alone -0.2%, with G +5.5%: U then lives on the stack across the decision, a
 * loop-carried store and reload per level), DOT (+0.2%). The links decoders (dec_fast_lp/lc, where the walk is
 * inlined beside the links writer's state) were slower with the column set (plain links +0.8%, compact +0.4%), so
 * they have their own set (lk = 1, PJM_HW_LK_*): KEPT U, DOT and CLAMP (plain links -1.7%, compact -1.4% of fast's
 * model decode cycles, 33 strings, both orders, A/A -0.2 / +0.2%); dropped there: G (+0.7%), U + CLAMP + DOT + P1
 * (+2.2%), U + CLAMP (-1.1%, less than with DOT).
 * ---------------------------------------------------------------------------------------------------------- */
#ifndef PJM_HW_WALK
#define PJM_HW_WALK 1
#endif
#ifndef PJM_HW_TB
#define PJM_HW_TB 0
#endif
#ifndef PJM_HW_G
#define PJM_HW_G 1
#endif
#ifndef PJM_HW_U
#define PJM_HW_U 0
#endif
#ifndef PJM_HW_KP
#define PJM_HW_KP 0
#endif
#ifndef PJM_HW_DOT
#define PJM_HW_DOT 0
#endif
#ifndef PJM_HW_CLAMP
#define PJM_HW_CLAMP 1
#endif
#ifndef PJM_HW_P1
#define PJM_HW_P1 1
#endif
/* CLAUDE 2026-12-26 (lane HW): the links decoders' own set (dec_fast_lp, dec_fast_lc: lk = 1). PJM_HW_LK 1 = they take
 * hw_walk_fast() too, with the switches PJM_HW_LK_G, _U, _DOT, _CLAMP, _P1 (TB and KP are shared, compile-time). */
#ifndef PJM_HW_LK
#define PJM_HW_LK 1
#endif
#ifndef PJM_HW_LK_G
#define PJM_HW_LK_G 0
#endif
#ifndef PJM_HW_LK_U
#define PJM_HW_LK_U 1
#endif
#ifndef PJM_HW_LK_DOT
#define PJM_HW_LK_DOT 1
#endif
#ifndef PJM_HW_LK_CLAMP
#define PJM_HW_LK_CLAMP 1
#endif
#ifndef PJM_HW_LK_P1
#define PJM_HW_LK_P1 0
#endif
#define HW_ON(sw, lk) ((lk) ? PJM_HW_LK_##sw : PJM_HW_##sw)
#if defined(__GNUC__) || defined(__clang__)
#define HW_OPAQUE(x) __asm__("" : "+r"(x))
#else
#define HW_OPAQUE(x) ((void)0)
#endif
enum {
    HW_SQ = (int)(offsetof(Tables, sq) / sizeof(uint16_t)),
    HW_RC = (int)(offsetof(Tables, rc) / sizeof(uint32_t)),
    HW_T90 = (int)(offsetof(Tables, t90) / sizeof(uint16_t))
};
_Static_assert(offsetof(Tables, st) == 0 && offsetof(Tables, sq) % sizeof(uint16_t) == 0 &&
                   offsetof(Tables, rc) % sizeof(uint32_t) == 0 && offsetof(Tables, t90) % sizeof(uint16_t) == 0,
               "lane HW: the tables are read as Tables base + index (st first)");
_Static_assert(offsetof(Model, nd) == 0 && offsetof(Model, apt) + (size_t)NODES * 27 * APM_KNOTS * 2 < (1u << 31),
               "lane HW: the final map is addressed as Model base + a 32-bit offset");
/* 16-bit entry idx of the tables seen as one array (st at 0, sq at HW_SQ, t90 at HW_T90); 32-bit entry (rc) */
#if PJM_HW_TB
PJM_INLINE unsigned hw_tb16(const Tables *S, uint32_t idx) {
    uint16_t v;
    memcpy(&v, (const uint8_t *)S + (size_t)idx * 2, 2);
    return v;
}
PJM_INLINE int hw_st(const Tables *S, uint32_t idx) { return (int16_t)hw_tb16(S, idx); }
#endif
PJM_INLINE uint32_t hw_rc(const Tables *S, uint32_t n) {
#if PJM_HW_TB
    uint32_t idx = n + (uint32_t)HW_RC, v;
    HW_OPAQUE(idx);
    memcpy(&v, (const uint8_t *)S + (size_t)idx * 4, 4);
    return v;
#else
    return S->rc[n];
#endif
}
PJM_INLINE unsigned hw_sq(const Tables *S, unsigned u) { /* sq[u], u = x + 2816 in 1..5631 */
#if PJM_HW_TB
    uint32_t idx = u + (uint32_t)HW_SQ;
    HW_OPAQUE(idx);
    return hw_tb16(S, idx);
#else
    return S->sq[u];
#endif
}
PJM_INLINE unsigned hw_t90(const Tables *S, unsigned Ush3, uint32_t BnT) { /* t90[Ush3 | Bn], BnT = Bn (+ HW_T90) */
#if PJM_HW_TB
    return hw_tb16(S, Ush3 + BnT); /* Ush3's low three bits are 0: | Bn = + Bn */
#else
    return S->t90[Ush3 | BnT];
#endif
}
#if PJM_HW_G || PJM_HW_LK_G
PJM_INLINE unsigned hw_kids(const Model *M, unsigned k) { /* child[0] | child[1] << 16 */
#if PJM_LE16X2
    uint32_t w;
    memcpy(&w, &M->nd[k].child[0], 4);
    return w;
#else
    return (unsigned)M->nd[k].child[0] | (unsigned)M->nd[k].child[1] << 16;
#endif
}
#endif
/* lean_pred() for fast: same arithmetic (see there) */
PJM_INLINE void hw_pred_fast(const Tables *S, const Model *M, const int16_t *s1row, unsigned k, unsigned t90, uint64_t *R,
                             uint16_t **kpo, const int lk) {
    const Node *nd = &M->nd[k];
    const int s0 = nd->s0c, s1 = s1row[k];
    int64_t dot;
    if (HW_ON(DOT, lk)) {
        /* the two products side by side, then one add (the compiler otherwise chains a multiply and a multiply-add) */
        int64_t d0 = (int64_t)nd->w[0] * s0, d1 = (int64_t)nd->w[1] * s1;
        HW_OPAQUE(d0);
        HW_OPAQUE(d1);
        dot = d0 + d1;
    } else {
        dot = (int64_t)nd->w[0] * s0 + (int64_t)nd->w[1] * s1;
    }
    int x;
    if (HW_ON(CLAMP, lk)) {
        /* clamp_x() with both comparisons made on the unclamped value (the compiler otherwise compares the half-clamped
         * value: compare, select, compare, select in a chain); same result: if x < -2815 the second test fails */
        const int xr = (int)(dot >> 16);
        int xl = xr < -2815 ? -2815 : xr;
        HW_OPAQUE(xl);
        x = xr > 2815 ? 2815 : xl;
    } else {
        x = clamp_x(dot);
    }
    const unsigned u = (unsigned)(x + 2816);
    const unsigned pm = hw_sq(S, u);
#if PJM_HW_KP
    uint32_t off = nd->aptoff + t90 + (uint32_t)offsetof(Model, apt);
    HW_OPAQUE(off);
    uint16_t *const kp = (uint16_t *)(uintptr_t)((const uint8_t *)M + off) + (u >> 7);
#else
    uint16_t *const kp = (uint16_t *)(uintptr_t)((const uint8_t *)M->apt + nd->aptoff + t90) + (u >> 7);
#endif
    const uint32_t kn = knots_get(kp);
    const int a0 = (int)(kn & 0xFFFF), a1 = (int)(kn >> 16);
    unsigned p;
    if (HW_ON(P1, lk)) {
        /* pm + a0 + 1 is formed while the interpolation's multiply runs (the compiler otherwise adds the 1 after it);
         * (pm + (a0 + ((a1 - a0) * fr >> 7)) + 1) >> 1, the same sum regrouped */
        int b1 = (int)pm + a0 + 1;
        HW_OPAQUE(b1);
        p = (unsigned)(b1 + (((a1 - a0) * (int)(u & 127)) >> 7)) >> 1;
    } else {
        const int pa = a0 + (((a1 - a0) * (int)(u & 127)) >> 7);
        p = (unsigned)((int)pm + pa + 1) >> 1;
    }
    *R = (uint64_t)p << 48 | pm;
    *kpo = kp;
}
/* lean_update() for fast: same arithmetic (see there; ctr_update() with the reciprocal read through hw_rc()) */
PJM_INLINE void hw_update_fast(const Tables *S, Model *M, uint32_t *t1row, int16_t *s1row, unsigned v, uint64_t R,
                               uint16_t *kp, int bit) {
    Node *nd = &M->nd[v];
    uint32_t t1 = t1row[v];
    uint16_t t0 = nd->t0;
    const int target = bit ? 65535 : 0;
    const uint32_t kn = knots_get(kp);
    const int a0 = (int)(kn & 0xFFFF), a1 = (int)(kn >> 16);
    const uint32_t n0 = (uint16_t)(a0 + ((target - a0) >> APM_RATE));
    const uint32_t n1 = (uint16_t)(a1 + ((target - a1) >> APM_RATE));
    knots_put(kp, n0 | n1 << 16);
    const int err = (bit << 16) - (int)(R & 0xFFFF);
    const int s0 = nd->s0c, s1 = s1row[v];
    const uint32_t mk = upd_mask(err);
    nd->w[0] = (int32_t)sel32(mk, (uint32_t)w_step(nd->w[0], s0, err), (uint32_t)nd->w[0]);
    nd->w[1] = (int32_t)sel32(mk, (uint32_t)w_step(nd->w[1], s1, err), (uint32_t)nd->w[1]);
    t0 = (uint16_t)sel32(mk, fix_update(t0, bit, T0_SHIFT), t0);
    { /* ctr_update(S, t1, bit, LIM_T1) */
        uint32_t n = t1 & 1023;
        int32_t p = (int32_t)(t1 >> 10);
        const int32_t tg = bit ? 0x3FFFFF : 0;
        p += (int32_t)(((int64_t)(tg - p) * (int64_t)hw_rc(S, n)) >> 16);
        n += n < LIM_T1;
        t1 = sel32(mk, (uint32_t)p << 10 | n, t1);
    }
    nd->t0 = t0;
    t1row[v] = t1;
#if PJM_HW_TB
    nd->s0c = (int16_t)hw_st(S, (uint32_t)(t0 >> 4));
    s1row[v] = (int16_t)hw_st(S, t1 >> 20);
#else
    nd->s0c = S->st[t0 >> 4];
    s1row[v] = S->st[t1 >> 20];
#endif
}
PJM_INLINE unsigned hw_walk_fast(const Tables *S, Model *M, Coder *c, unsigned cur, unsigned c1, unsigned c2,
                                  const int lk) {
    /* lk: 0 for the column decoder, 1 for the links decoders (each its own switch set, HW_ON(); constant per call) */
    const int useG = HW_ON(G, lk), useU = HW_ON(U, lk);
    uint32_t *const t1row = M->t1[cur];
    int16_t *const s1row = M->s1c[cur];
    uint64_t Zk = M->spread[cur] << 2 | M->spread[c1] << 1 | M->spread[c2];
    unsigned U = 7, v = 0; /* the root is above every present symbol */
#if PJM_HW_TB
    const uint32_t T90 = (uint32_t)HW_T90;
#else
    const uint32_t T90 = 0;
#endif
    uint64_t R;
    uint16_t *kp;
    hw_pred_fast(S, M, s1row, 0, hw_t90(S, 7u << 3, (uint32_t)(Zk & 7) + T90), &R, &kp, lk);
    uint32_t G = 0;
    unsigned k0 = 0, k1 = 0;
#if PJM_HW_G || PJM_HW_LK_G
    if (useG) G = hw_kids(M, 0);
    else
#endif
    { k0 = M->nd[0].child[0]; k1 = M->nd[0].child[1]; }
    for (;;) {
        uint64_t GG = 0;
        unsigned g00 = 0, g01 = 0, g10 = 0, g11 = 0;
        if (useG) { k0 = G & 0xFFFFu; k1 = G >> 16; }
        const unsigned Bk = (unsigned)(Zk & 7);
        uint32_t BnT = (uint32_t)((Zk >> 3) & 7) + T90;
#if PJM_HW_TB
        HW_OPAQUE(BnT);
#endif
        unsigned U0 = 0, U1 = 0;
        if (!useU) { U0 = U & ~Bk; U1 = U & Bk; }
        uint64_t R0 = R, R1 = R; /* a leaf child needs no prediction (lane G); its values are never used */
        uint16_t *kp0 = kp, *kp1 = kp;
        if (k0 < 256) {
#if PJM_HW_G || PJM_HW_LK_G
            if (useG) GG = hw_kids(M, k0);
            else
#endif
            { g00 = M->nd[k0].child[0]; g01 = M->nd[k0].child[1]; }
            hw_pred_fast(S, M, s1row, k0, hw_t90(S, (useU ? U & ~Bk : U0) << 3, BnT), &R0, &kp0, lk);
        }
        if (k1 < 256) {
#if PJM_HW_G || PJM_HW_LK_G
            if (useG) GG |= (uint64_t)hw_kids(M, k1) << 32;
            else
#endif
            { g10 = M->nd[k1].child[0]; g11 = M->nd[k1].child[1]; }
            hw_pred_fast(S, M, s1row, k1, hw_t90(S, (useU ? U & Bk : U1) << 3, BnT), &R1, &kp1, lk);
        }
        const int bit = coder_dec_R(c, R);
        hw_update_fast(S, M, t1row, s1row, v, R, kp, bit);
        const uint32_t m = (uint32_t)0 - (uint32_t)bit;
        const unsigned nx = sel32(m, k1, k0);
        if (nx >= 256) return nx - 256;
        R = bit ? R1 : R0;
        kp = bit ? kp1 : kp0;
        if (useU) U &= ~((unsigned)Zk ^ m); /* U & (bit ? Bk : ~Bk); bits above the third are cleared by U <= 7 */
        else U = sel32(m, U1, U0);
        Zk >>= 3;
        v = nx;
        if (useG) G = sel32(m, (uint32_t)(GG >> 32), (uint32_t)GG);
        else { k0 = sel32(m, g10, g00); k1 = sel32(m, g11, g01); }
    }
}

/* The walk: lane G's one-level look-ahead (both children predicted while the current decision is decoded) with
 * LPred records, the stretch caches and (fast) the carried recency state. Returns the decoded symbol. */
PJM_INLINE unsigned lean_walk(const Tables *S, Model *M, Coder *c, unsigned cur, unsigned c1, unsigned c2, const int dec,
                              const int preset) {
    /* CLAUDE 2026-12-26 (lane HW): fast takes its own walk (above) when PJM_HW_WALK is 1; same values. The column
     * decoder (dec == 1) with the switch set PJM_HW_*, the links decoders (dec 2, 3: dec_fast_lp, dec_fast_lc) with
     * PJM_HW_LK_* (lk = 1) when PJM_HW_LK is 1 (PJM_HW_LK 0: they keep this walk and p4j-r8's machine code). */
    if (PJM_HW_WALK && preset == PJM_FAST && (dec == 1 || PJM_HW_LK)) return hw_walk_fast(S, M, c, cur, c1, c2, dec != 1);
    uint32_t *const t1row = M->t1[cur];
    int16_t *const s1row = M->s1c[cur];
    uint64_t Zk = 0;
    unsigned U = 7, v = 0; /* the root is above every present symbol */
    if (preset == PJM_FAST) Zk = M->spread[cur] << 2 | M->spread[c1] << 1 | M->spread[c2];
    LPred o;
    o.kp = NULL;
    lean_pred(S, M, s1row, 0, S->t90[(7u << 3) | (unsigned)(Zk & 7)], &o, preset);
    unsigned k0 = M->nd[0].child[0], k1 = M->nd[0].child[1];
    for (;;) {
        const unsigned Bk = (unsigned)(Zk & 7), Bn = (unsigned)((Zk >> 3) & 7);
        const unsigned U0 = U & ~Bk, U1 = U & Bk;
        LPred o0 = o, o1 = o; /* a leaf child needs no prediction (lane G); its record is never used */
        unsigned g00 = 0, g01 = 0, g10 = 0, g11 = 0;
        if (k0 < 256) {
            if (PJM_LEAN_GRAND(preset)) { g00 = M->nd[k0].child[0]; g01 = M->nd[k0].child[1]; }
            lean_pred(S, M, s1row, k0, preset == PJM_FAST ? S->t90[U0 << 3 | Bn] : 0, &o0, preset);
        }
        if (k1 < 256) {
            if (PJM_LEAN_GRAND(preset)) { g10 = M->nd[k1].child[0]; g11 = M->nd[k1].child[1]; }
            lean_pred(S, M, s1row, k1, preset == PJM_FAST ? S->t90[U1 << 3 | Bn] : 0, &o1, preset);
        }
        const int bit = coder_dec_R(c, o.R);
        lean_update(S, M, t1row, s1row, v, &o, bit, preset);
        const uint32_t m = (uint32_t)0 - (uint32_t)bit;
        const unsigned nx = sel32(m, k1, k0);
        if (nx >= 256) return nx - 256;
        o.R = bit ? o1.R : o0.R;
        if (preset == PJM_FAST) {
            o.kp = bit ? o1.kp : o0.kp;
            U = sel32(m, U1, U0);
            Zk >>= 3;
        }
        v = nx;
        if (PJM_LEAN_GRAND(preset)) {
            k0 = sel32(m, g10, g00);
            k1 = sel32(m, g11, g01);
        } else {
            k0 = M->nd[v].child[0];
            k1 = M->nd[v].child[1];
        }
    }
}

/* Run-length exponent decision: two predictions, plus the final map apl for the first 8 steps (fast, strong).
 * Lane D's len_bit with refine_and_code; CLAUDE 2026-12-17 (lane G): the skip rule as a mask in the decoder. */
PJM_INLINE int len_bit(const Tables *S, Coder *c, uint32_t *p0, uint32_t *p1, int32_t *w, uint16_t *apm, int bit,
                       const int preset, const int dec) {
    const int s0 = S->st[*p0 >> 20], s1 = S->st[*p1 >> 20];
    const int x = clamp_x((int64_t)w[0] * s0 + (int64_t)w[1] * s1);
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
    const int err = (bit << 16) - pm;
    if (dec ? PJM_DEC_MASK(preset) : PJM_ENC_MASK(preset)) {
        const uint32_t m = upd_mask(err);
        w[0] = (int32_t)sel32(m, (uint32_t)w_step(w[0], s0, err), (uint32_t)w[0]);
        w[1] = (int32_t)sel32(m, (uint32_t)w_step(w[1], s1, err), (uint32_t)w[1]);
        *p0 = sel32(m, ctr_update(S, *p0, bit, LIM_LA), *p0);
        *p1 = sel32(m, ctr_update(S, *p1, bit, LIM_LB), *p1);
    } else if (err >= SKIP_ERR || err <= -SKIP_ERR) {
        w[0] = w_step(w[0], s0, err);
        w[1] = w_step(w[1], s1, err);
        *p0 = ctr_update(S, *p0, bit, LIM_LA);
        *p1 = ctr_update(S, *p1, bit, LIM_LB);
    }
    return bit;
}

/* Run-length class used as context: 1, 2, 3-4, 5-8, 9-16, 17-32, 33-128, longer. */
/* CLAUDE 2026-12-18 (lane J): the compiler turned lane D's chain of comparisons into a chain of branches, which
 * the predictor misses about once per run. Same classes from a table indexed by the bit length of L-1 (0 for
 * L = 1, 1 for L = 2, 2 for 3-4, 3 for 5-8, ... 7 for 65-128, 8 and up beyond): no branch. The comparison chain
 * stays as the twin for compilers without __builtin_clzll; both give the same class for every L >= 1. */
static const uint8_t LEN_CLASS_BY_BITS[33] = {0, 1, 2, 3, 4, 5, 6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7,
                                              7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7};
PJM_INLINE unsigned len_class(uint32_t L) {
#if defined(__GNUC__) || defined(__clang__)
    /* bit length of L-1 is floor(log2(2L-1)); 2L-1 >= 1 for L >= 1 (and < 2^32: L < 2^31), so clz never sees 0 */
    return LEN_CLASS_BY_BITS[31 - __builtin_clz(2 * L - 1)];
#else
    (void)LEN_CLASS_BY_BITS;
    return L <= 2 ? L - 1 : L <= 4 ? 2 : L <= 8 ? 3 : L <= 16 ? 4 : L <= 32 ? 5 : L <= 128 ? 6 : 7;
#endif
}

/* CLAUDE 2026-12-18 (lane J): two encoder helpers that replace loops whose exit the branch predictor guesses
 * wrong about once per run (the encoder's cycles were measured to go mostly to such control flow: lanes/J.md).
 * run_len(): length of the run of c that starts at p[0] (p[0] == c), at most room bytes. Eight bytes at a time:
 * XOR with c in every byte, the first nonzero byte ends the run (count trailing zero bits on a little-endian
 * load). A run shorter than 9 bytes now costs one load and no loop. The byte loop is the scalar twin (built
 * with -DP4J_SCALAR, or on a big-endian or non-GCC/Clang target); both return the same L. */
PJM_INLINE uint32_t run_len(const uint8_t *p, size_t room, unsigned c) {
    size_t L = 1;
#if !defined(P4J_SCALAR) && (defined(__GNUC__) || defined(__clang__)) && defined(__BYTE_ORDER__) &&                \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    const uint64_t pat = (uint64_t)c * 0x0101010101010101ull;
    while (L + 8 <= room) {
        uint64_t w;
        memcpy(&w, p + L, 8);
        w ^= pat;
        if (w) return (uint32_t)(L + ((unsigned)__builtin_ctzll(w) >> 3));
        L += 8;
    }
#endif
    while (L < room && p[L] == c) L++;
    return (uint32_t)L;
}
/* floor(log2 x) for x >= 1 */
PJM_INLINE unsigned ilog2_32(uint32_t x) {
#if defined(__GNUC__) || defined(__clang__)
    return 31u - (unsigned)__builtin_clz(x);
#else
    unsigned e = 0;
    while (x >> (e + 1)) e++;
    return e;
#endif
}

/* ------------------------------------------------------------------------------------------------------------
 * One segment, both directions.
 * CLAUDE 2026-12-17 (lane G): lane D's pjm_code() loop, cut into seg_begin() (tree header and first symbol) and
 * seg_run() (one run: its length, then the next run head), so that the decoder can advance several segments in
 * turn. The loop variables live in `Seg`. The model is lane D's, decision for decision.
 * ---------------------------------------------------------------------------------------------------------- */
typedef struct {
    Model *M;
    Coder c;
    uint8_t *x;       /* the segment's bytes: input (encoder) or output (decoder) */
    size_t n, at;     /* its length, and how much is covered */
    unsigned cur;     /* symbol of the current run */
    unsigned c1, c2, c3, rcls, plc; /* recency list (lane D): see seg_run */
    int shaped;
} Seg;
/* CLAUDE 2026-12-24 (lane D1): SegL, a Seg followed by the links sink of pjm_dec_links() (see "THE DECODER THAT WRITES
 * THE LINKS" at dec_put_run()): lbase the entry of the segment's position 0 (plain: uint32_t entries; compact: 3-byte
 * entries) as long as no event is passed, so that the run at g.at starts at entry g.at; lev the position (g.at) where
 * the fast writers must stop (the next event: the primary row, a block boundary of the compact layout, or the end of
 * their room); lrow0 the row of position 0 (the row of position at is lrow0 + at until the next event); lcnt the
 * running counts the entries take their ranks from; lsink the whole state for the slow path. Only the links decoders
 * use it: seg_run() gets &SegL.g, and dec_put_run() (dec = 2 or 3) converts it back (a pointer to a struct's first
 * member converts to a pointer to the struct, C11 6.7.2.1). Seg itself is unchanged: a first version added these
 * fields to Seg, and every existing decoder and encoder compiled differently (+1.5% decode instructions on files that
 * do not take this path; lanes/D1.md). The fast path keeps few values live (lbase, lev, lcnt; g.at is the decoder's):
 * a second version kept a row, an event row, an end and two pointers, and the lite decoder spilled them. */
typedef struct {
    Seg g;
    uint8_t *lbase;
    uint32_t *lcnt;
    size_t lev;
    uint32_t lrow0;
    PjmLinks *lsink;
} SegL;

/* Tree header (when shaped) and first symbol. Returns 0, or -1 for a malformed stream. */
PJM_INLINE int seg_begin(const Tables *S, Seg *g, const int preset, const int dec) {
    Model *M = g->M;
    Coder *c = &g->c;
    if (g->shaped) {
        uint8_t depth[256];
        unsigned before = 0;
        for (unsigned s = 0; s < 256; s++) {
            unsigned d = dec ? 0 : M->cl[s], node = 1;
            for (int j = 4; j >= 0; j--) {
                PJ_CLS(0);
                int bit;
                if (dec) {
                    bit = direct_bit(S, c, &M->hd[before][node], LIM_HD, 0, 1);
                } else {
                    /* CLAUDE 2026-12-18 (lane J): direct_bit()'s arithmetic with a queued decision (see
                     * "THE ENCODER'S DECISION QUEUE": seg_begin queues without coding) */
                    uint32_t *const ctr = &M->hd[before][node], p1 = *ctr >> 16;
                    bit = (int)((d >> j) & 1);
                    enc_push(c, p1 < 1 ? 1 : p1, bit);
                    *ctr = ctr_update(S, *ctr, bit, LIM_HD);
                }
                node = node * 2 + (unsigned)bit;
            }
            if (!dec) enc_drain(c); /* CLAUDE 2026-12-18 (lane J): keeps the queue short (5 per symbol) */
            depth[s] = (uint8_t)(node - 32);
            before = depth[s] != 0;
        }
        /* CLAUDE 2026-12-18 (lane Q): the lean fast decoder needs `ins` only for trees deeper than LEAN_MAXD */
        if (dec && tree_from_depths(M, depth, preset == PJM_STRONG || (preset == PJM_FAST && !PJM_DEC_LEAN(PJM_FAST)), 0))
            return -1;
        if (dec && preset == PJM_FAST && PJM_DEC_LEAN(PJM_FAST) && M->maxd > LEAN_MAXD) (void)tree_from_depths(M, depth, 1, 0);
    }
    if (dec) nodes_init(M, preset); /* the encoder initialised them when it built the tree */
    if (dec && PJM_SCACHE(preset))
        for (unsigned v = 0; v < M->nnodes; v++) M->nd[v].s0c = S->st[M->nd[v].t0 >> 4];
    /* CLAUDE 2026-12-18 (lane Q): Node.aptoff, for the lean fast decoder only. It was set in nodes_init() for
     * every preset at first; that one store in nodes_init() (inlined into every decoder) changed the strong
     * decoder's register allocation and cost it 5.6% more decode instructions (found by bisection, lanes/Q.md). */
    if (dec && preset == PJM_FAST && PJM_DEC_LEAN(PJM_FAST))
        for (unsigned v = 0; v < M->nnodes; v++) M->nd[v].aptoff = v * 27u * (unsigned)sizeof M->apt[0];
    unsigned cur = dec ? 0 : g->x[0];
    if (dec) {
        unsigned v = 0;
        for (int j = 7; j >= 0; j--) v = v * 2 + (unsigned)coder_bit(c, 32768, 0, 1);
        cur = v;
    } else {
        /* CLAUDE 2026-12-18 (lane J): queued without coding, then all but the last PJM_ENC_LAG coded: after
         * this at least PJM_ENC_LAG (<= 8) decisions wait in the queue, as coder_bit() requires */
        for (int j = 7; j >= 0; j--) enc_push(c, 32768, (int)((cur >> j) & 1));
        enc_drain(c);
    }
    if (M->cl[cur] == 0) return -1; /* the first symbol is a run head, so it has a leaf */
    /* recency list: cur, then the three most recent other symbols c1, c2, c3;
     * rcls = which of them cur was when it was coded (0, 1, 2) or 3 for "none of them" */
    g->cur = g->c1 = g->c2 = g->c3 = cur;
    g->rcls = 0;
    g->plc = 0;
    g->at = 0;
    return 0;
}

/* CLAUDE 2026-12-24 (lane P0): THE DECODER'S RUN WRITE, A FUNCTION OF ITS OWN. seg_run() wrote the decoded run
 * (L copies of cur at g->x + g->at; L <= g->n - g->at was checked just before) inline; the same statements, byte for
 * byte (only their indentation changed), now form this always-inlined function, called from the same place. Why:
 * round 6 gives seg_run() to lane D2 and the run write to lane D1 (plan/ROUND6.md, section 4: D1 adds a sink here that
 * also writes the inverse's links), and two lanes must not edit one function. No change of behaviour: PJM_INLINE is
 * always_inline under GCC and Clang, so the decoder's loop is compiled from the same statements. */
/* CLAUDE 2026-12-24 (lane D1): THE DECODER THAT WRITES THE LINKS (pjm.h, pjm_dec_links(); plan/ROUND6.md lane D1).
 *
 * Why: after the model decoder wrote a column, the inverse read it twice more to build its links (inverse.c:
 * histogram() then links(), or hist_c() then fill_c() above 32 MiB): 953 Mcycles of the 30 panel files' one-thread
 * fast decode (lanes/D1.md, step 0), for information the decoder has in hand when it emits a run: the run's byte c,
 * its length L and its rows. Now, in pjm_dec_links() only, the run is written as L link entries with consecutive
 * ranks (occ << 8 | c, occ + 1 << 8 | c, ...) taken from a running count of c, instead of L bytes; the column is
 * never written and the inverse skips its two passes (inverse.c b4_inverse_links()). This is the LF mapping
 * (Burrows and Wheeler, SRC report 124, 1994: the rank of a row's byte among the rows with the same byte, plus the
 * start of that byte's range) computed in text order of the column instead of in a separate pass; the compact layout
 * is lane M's rank directory (Jacobson, FOCS 1989; Ferragina and Manzini, FOCS 2000: block counts plus a count in the
 * block), whose block counts (chk) are snapshots of the running counts at every 2^16-th row.
 *
 * How it is compiled: seg_run() passes its `dec` to this function; pjm_dec_links() runs seg_run() with dec = 2
 * (plain 32-bit links) or 3 (compact links), both true wherever seg_run() and the coder test `dec`, so those are the
 * decoder's statements; here the constant selects the writer. dec = 1 (pjm_dec_t()) is the old run write below,
 * unchanged. Each (preset, layout) pair is a separately compiled decoder (dec_*_lp, dec_*_lc below), so the old
 * decoders keep their code. An integrator of lane D2 (which owns seg_run()) must keep `dec` a truth value there (no
 * `dec == 1`). */
enum { PJM_SINK_PLAIN = 2, PJM_SINK_COMPACT = 3 };
/* How the writers are compiled differs by preset (PJM_LK_HOT: lite and mix): the instructions of the whole decoder
 * moved by 1-2% with choices that the writers' own few instructions do not explain (register allocation over the
 * model's loop); each preset takes the variant measured best for it (lanes/D1.md, "Writers"):
 *  - lite and mix: the slow path's state comes back as values (links_slow() returns the row and the next event); the
 *    plain writer stores 4 entries with one 16-byte store; the compiler's own vector loops are disabled (their
 *    dispatch cost more per short run than they saved);
 *  - fast and strong: links_seek(), the compiler's choice to inline it or not (it was not: the decoder's SegL is then
 *    in memory around the slow path's call), 4 scalar stores, the compiler's loops.
 * [CLAUDE 2026-12-26 (lane DC): fast now takes the first variant (lite, mix and fast); strong keeps the second.] */
/* CLAUDE 2026-12-26 (lane DC): fast takes the lite/mix variant too (was lite and mix only). Why: with links_seek()
 * called (not inlined) the decoder's local SegL has its address taken, so the compiler keeps the whole SegL, the coder
 * included, in memory: dec_fast_lp / dec_fast_lc loaded lo, hi and code from the stack and stored lo and hi back at
 * every head level and every length decision (2 loads and 1 store on the coder's chain, served by store-to-load
 * forwarding; otool of p4j-r7c, lanes/DC.md step 0), while dec_fast (column), whose Seg does not escape, kept them in
 * registers. With the slow path's state returned as values (links_slow() -> links_set(), inlined) nothing takes the
 * SegL's address and the coder stays in registers. D1 had chosen w1 for fast by instructions (w4: +0.6% on fastq,
 * +2% on webster); by cycles w4 is faster: model decoder alone, pjm_dec_links() plain on the 12 fused panel strings,
 * paired in-process A/B in both orders (probes-dc/pjlpair.c), -2.6% (A/A -0.2%), instructions +1.7%. Strong keeps
 * w1. Overridable (-D) for A/B builds. Same entries, same bytes. */
#ifndef PJM_LK_HOT
#define PJM_LK_HOT(preset) ((preset) == PJM_LITE || (preset) == PJM_MIX || (preset) == PJM_FAST)
#endif
#if defined(__clang__)
#define PJM_NOVEC _Pragma("clang loop vectorize(disable) interleave(disable) unroll(disable)")
#else
#define PJM_NOVEC
#endif
PJM_INLINE void lk_st32(uint8_t *p, uint32_t x) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    x = __builtin_bswap32(x);
#endif
    memcpy(p, &x, 4);
}
/* the first row from r on where the fast writers below must stop: the primary row (if not passed), the next block
 * boundary of the compact layout above row 0, or K->ev, the end of their room (plain: they may write 3 entries past a
 * run, and the map's last row is n; compact: one byte past it, into row n + 1) */
static uint32_t links_event(const PjmLinks *K, uint32_t r) {
    uint32_t e = K->ev;
    if (K->primary >= r && K->primary < e) e = K->primary;
    if (K->pk) {
        const uint32_t b = ((r ? r - 1 : 0) | 0xFFFFu) + 1u; /* the first multiple of 2^16 that is >= r and > 0 */
        if (b < e) e = b;
    }
    return e > r ? e : r;
}
/* compact layout: row r = b << 16 (b >= 1) is reached: the counts of block b - 1 join the totals, chk[b] = totals */
static void links_block(PjmLinks *K, uint32_t b) {
    uint32_t *const t = K->chk + (size_t)b * 256;
    for (int c = 0; c < 256; c++) { K->cnt[c] += K->loc[c]; t[c] = K->cnt[c]; K->loc[c] = 0; }
    K->nbdone = b + 1;
}
/* the slow path: a run of L rows from row r that reaches an event; one row at a time, events in row order (block
 * boundaries, the primary row, whose entry is set later: compact 0 here, plain by the inverse). Returns the row after
 * the run (low half) and the next event from there (high half). Its arguments are values, not the SegL. */
static PJM_NOINLINE uint64_t links_slow(PjmLinks *const K, uint32_t *const lcnt, uint32_t r, const unsigned cur,
                                         const uint32_t L) {
    for (uint32_t i = 0; i < L; i++) {
        for (;;) {
            if (K->pk && r && !(r & 0xFFFFu) && K->nbdone <= (r >> 16)) links_block(K, r >> 16);
            if (r != K->primary) break;
            if (K->pk) lk_st32(K->pk + (size_t)r * 3, 0); /* the primary row's compact entry is 0 */
            r++;
        }
        const uint32_t e = lcnt[cur]++ << 8 | cur;
        if (K->pk) lk_st32(K->pk + (size_t)r * 3, e);
        else K->map[r] = e;
        r++;
    }
    return (uint64_t)links_event(K, r) << 32 | r;
}
/* the state of the fast writers for a segment position `at` whose row is r and whose next event is row ev */
PJM_INLINE void links_set(SegL *const g, const size_t at, const uint32_t r, const uint32_t ev) {
    const PjmLinks *const K = g->lsink;
    g->lrow0 = r - (uint32_t)at;
    g->lbase = K->pk ? K->pk + (size_t)g->lrow0 * 3 : (uint8_t *)(void *)(K->map + g->lrow0);
    g->lev = at + (ev - r);
}
static void links_seek(SegL *const g, const size_t at, const uint32_t r) { links_set(g, at, r, links_event(g->lsink, r)); }
PJM_INLINE void links_slow_g(SegL *const g, const unsigned cur, const uint32_t L, const int preset) {
    const size_t at = g->g.at;
    const uint64_t v = links_slow(g->lsink, g->lcnt, g->lrow0 + (uint32_t)at, cur, L);
    if (PJM_LK_HOT(preset)) links_set(g, at + L, (uint32_t)v, (uint32_t)(v >> 32));
    else links_seek(g, at + L, (uint32_t)v);
}
/* plain layout: L entries from position g.at; 4 at a time, which may write up to 3 entries past the run (into rows
 * written again later: rows are written in increasing order, every row 0..n but the primary one, whose entry the
 * inverse sets; and never past row n: lev). */
PJM_INLINE void links_put_plain(SegL *const g, const unsigned cur, const uint32_t L, const int preset) {
    const size_t at = g->g.at;
    if (PJM_UNLIKELY(L > g->lev - at)) { links_slow_g(g, cur, L, preset); return; }
    uint32_t *const d = (uint32_t *)(void *)g->lbase + at;
    uint32_t e = g->lcnt[cur] << 8 | cur;
    g->lcnt[cur] += L;
    uint32_t i = 0;
#if defined(__GNUC__) || defined(__clang__)
    if (PJM_LK_HOT(preset)) {
        typedef uint32_t v4u __attribute__((vector_size(16)));
        v4u v = (v4u){e, e, e, e} + (v4u){0, 256, 512, 768};
        PJM_NOVEC
        do {
            memcpy(d + i, &v, 16);
            v += 1024;
            i += 4;
        } while (i < L);
        return;
    }
#endif
    do {
        d[i] = e;
        d[i + 1] = e + 256;
        d[i + 2] = e + 512;
        d[i + 3] = e + 768;
        e += 1024;
        i += 4;
    } while (i < L);
}
/* compact layout: L entries of 3 bytes from position g.at, each by a 4-byte store whose last byte the next entry
 * overwrites (the last one's goes into the next row, written later, or into the extra row n + 1, zeroed by the
 * inverse); all rows of the run lie before lev, so in one block and none of them the primary row */
PJM_INLINE void links_put_compact(SegL *const g, const unsigned cur, const uint32_t L, const int preset) {
    const size_t at = g->g.at;
    if (PJM_UNLIKELY(L > g->lev - at)) { links_slow_g(g, cur, L, preset); return; }
    uint8_t *d = g->lbase + at * 3;
    uint32_t e = g->lcnt[cur] << 8 | cur;
    g->lcnt[cur] += L;
    uint32_t i = 0;
    if (PJM_LK_HOT(preset)) {
        PJM_NOVEC
        do {
            lk_st32(d, e);
            d += 3;
            e += 256;
        } while (++i < L);
        return;
    }
    do {
        lk_st32(d, e);
        d += 3;
        e += 256;
    } while (++i < L);
}
/* CLAUDE 2026-12-24 (lane D1): `dec` added (seg_run()'s; see above): 2 and 3 write link entries, 1 the bytes */
PJM_INLINE void dec_put_run(Seg *const g, const unsigned cur, const uint32_t L, const int preset, const int dec) {
    if (dec == PJM_SINK_PLAIN) { links_put_plain((SegL *)(void *)g, cur, L, preset); return; }
    if (dec == PJM_SINK_COMPACT) { links_put_compact((SegL *)(void *)g, cur, L, preset); return; }
    (void)preset; /* used by PJM_DEC_FILL8() below; PJM_DEC_FILL8 may be overridden (-D) by one that ignores it */
    /* A constant-size 16-byte store for short runs was tried here and measured 1.5 instructions
     * per byte WORSE in every preset on the development subset (DESIGN.md, "Rejected"). */
    /* CLAUDE 2026-12-17 (lane G): two 8-byte stores for runs of at most 16 bytes instead of memset were
     * measured again in cycles: within the noise (lite -2%, mix +2%, fast +1.5%); not kept. */
    if (PJM_DEC_FILL8(preset)) {
        /* CLAUDE 2026-12-18 (lane Q): the run is written by 8-byte stores of the repeated symbol, which may
         * run past the run's end but never past the segment's (room): those bytes belong to later runs and
         * are overwritten by them. The last few bytes of a segment are written one at a time. This replaces
         * a call of memset() per run (a call, its size dispatch, and the spills around the call in this
         * loop). Same bytes. */
        uint8_t *const d = g->x + g->at;
        const size_t room = g->n - g->at;
        const uint64_t pat = (uint64_t)cur * 0x0101010101010101ull;
        size_t i = 0;
        for (; i < L && room - i >= 8; i += 8) memcpy(d + i, &pat, 8);
        for (; i < L; i++) d[i] = (uint8_t)cur;
    } else {
        memset(g->x + g->at, (int)cur, L);
    }
}

/* One run. Returns 0 when the segment goes on, 1 when it is covered, -1 for a malformed stream. */
PJM_INLINE int seg_run(const Tables *S, Seg *gp, const int preset, const int dec) {
    /* CLAUDE 2026-12-17 (lane G): works on the caller's Seg directly. A copy here (lane G's first version) was
     * loaded and stored back once per run, about 30 instructions per run, because the output bytes written
     * through g->x may alias it; the callers now keep the Seg in a local variable instead (seg_encode(),
     * seg_decode_group()), which the compiler keeps in registers. */
    Seg *const g = gp;
    Model *const M = g->M;
    const unsigned cur = g->cur;
    /* CLAUDE 2026-12-17 (lane G): the decoder initialises a symbol's rows when it first heads a run; the encoder
     * has done it for every head before the first run (encode_segment()), which keeps this test out of its loop */
    if (dec && PJM_UNLIKELY(!M->seen[cur])) sym_init(S, M, cur, preset, 1);
    if (!dec) enc_room(&g->c);
    /* ================= run length of `cur` =================
     * exponent e = floor(log2 L) in unary (step k asks "is L >= 2^(k+1)?"), then e mantissa bits.
     * Predictions for a step: (step, this symbol, class of its previous run length) and
     * (step, rank class of this head, class of the previous run's length). */
    uint32_t L = 1;
    if (!dec) L = run_len(g->x + g->at, g->n - g->at, cur);
    {
        unsigned e = 0, e_true = 0;
        /* CLAUDE 2026-12-18 (lane J): e_true = floor(log2 L) from the leading-zero count (was a loop) */
        if (!dec) e_true = ilog2_32(L);
        const unsigned ll = M->lastlen[cur];
        for (;; e++) {
            /* CLAUDE 2026-12-18 (lane J): the bound is the decoder's (the encoder stops at e_true <= 31) */
            if (dec && e > 31) return -1;
            int bit;
            PJ_CLS(e ? 2 : 1);
            if (preset == PJM_LITE)
                bit = direct_bit(S, &g->c, &M->la[e][cur][ll], LIM_LA, (int)(e < e_true), dec);
            else
                bit = len_bit(S, &g->c, &M->la[e][cur][ll], &M->lb[e][g->rcls][g->plc], M->wl[e][g->rcls],
                              preset != PJM_MIX && e < 8 ? M->apl[e][cur] : NULL, (int)(e < e_true), preset, dec);
            if (!bit) break;
        }
        uint32_t v = 1;
        for (unsigned d = 0; d < e; d++) {
            unsigned j = e - 1 - d;
            PJ_CLS(3);
            int bit = direct_bit(S, &g->c, &M->lm[e][d][d < 2 ? v & 3 : 0], LIM_LM, (int)((L >> j) & 1), dec);
            v = v * 2 + (unsigned)bit;
        }
        if (dec) {
            L = v;
            if (L > g->n - g->at) return -1;
            /* CLAUDE 2026-12-24 (lane P0): the run's write moved, byte for byte, into dec_put_run() (above seg_run()) */
            dec_put_run(g, cur, L, preset, dec); /* CLAUDE 2026-12-24 (lane D1): + dec (the links sink's layout) */
        }
    }
    const unsigned lcls = len_class(L);
    M->lastlen[cur] = (uint8_t)lcls;
    g->at += L;
    if (g->at == g->n) return 1;

    /* ================= next run head =================
     * Walk the alphabetic tree from the root, one mixed decision per level (head_pred, head_update).
     * s itself cannot be the next head; c1, c2, c3 are the likeliest ones on text. */
    unsigned sym;
    {
        /* CLAUDE 2026-12-17 (lane G): computing the root's prediction before the run length (so that a
         * mispredicted branch of the length decode does not discard it) was measured: lite -1.6%, mix +0.5%,
         * fast +4% decode cycles; not kept. */
        HCtx h;
        h.tb = S;
        h.M = M;
        h.s = cur;
        h.c1 = g->c1;
        h.c2 = g->c2;
        h.c3 = g->c3;
        h.rcls = g->rcls;
        h.t1row = M->t1[cur];
        h.h2 = (((cur << 8) | g->c1) * 0x9E3779B1u) >> (32 - M->t2bits);
        h.t2mask = (1u << M->t2bits) - 1;
        unsigned v = 0;
        if (!dec) {
            /* encoder: lane D's walk, same decisions in the same order.
             * CLAUDE 2026-12-18 (lane J): the nodes come from M->path[sym] instead of from child[bit] of the node
             * before (see Model.path): no chain of dependent loads; the loop runs cl[sym] times. */
            const unsigned se = g->x[g->at];
            const uint32_t cw = M->cw[se];
            const unsigned depth = M->cl[se];
            const uint8_t *const path = M->path[se];
            (void)v;
            for (unsigned d = 0; d < depth; d++) {
                HPred o;
                const unsigned vd = path[d];
                PJ_CLS(4 + (d < 11 ? d : 11));
                head_pred(&h, vd, &o, preset);
                const int bit = (int)((cw >> (31 - d)) & 1);
                coder_bit(&g->c, (uint32_t)o.p, bit, 0);
                head_update(&h, vd, &o, bit, preset, PJM_ENC_MASK(preset));
            }
            sym = se;
        } else if (PJM_DEC_LEAN(preset) && (preset != PJM_FAST || M->maxd <= LEAN_MAXD)) {
            sym = lean_walk(S, M, &g->c, cur, g->c1, g->c2, dec, preset); /* CLAUDE 2026-12-18 (lane Q): LEAN; CLAUDE 2026-12-26 (lane HW): + dec */
        } else {
            /* CLAUDE 2026-12-17 (lane G): decoder with one level of look-ahead. While the decision at v is being
             * decoded, the predictions at both children of v are computed (a leaf child needs none). None of
             * them reads what the update at v writes: the update moves v's own t0, weights, t1[s][v], final-map
             * row and t2 slot, and every one of those is indexed by v. The one
             * exception is strong's `tr` cell, shared by nodes with the same recency state and depth class: when
             * the child's cell is v's cell and the update moved it, the child's prediction is computed again. */
            HPred o;
            /* CLAUDE 2026-12-18 (lane J): with PJM_DEC_LATE_APM(preset) the children are predicted up to the
             * mixer only, and the final map (head_apm()) is applied to the child the bit selects; see the macro */
            const int LATE_APM = PJM_DEC_LATE_APM(preset);
            head_pred(&h, 0, &o, preset);
            /* CLAUDE 2026-12-18 (lane J): the children of the current node are carried from the level before
             * (k0, k1), and the children of both children (g00..g11, from the same 32-byte Node records the
             * predictions read) are loaded during this level; the bit then selects the next level's pair, so the
             * next level's predictions do not first wait for a load of child[] (about 4 cycles per level on the
             * decoder's critical path: the prediction of a child, lanes/J.md). Same nodes, same values. */
            unsigned k0 = M->nd[0].child[0], k1 = M->nd[0].child[1];
            for (;;) {
                HPred o0, o1;
                unsigned g00 = 0, g01 = 0, g10 = 0, g11 = 0;
                if (PJM_DEC_GRAND(preset)) {
                    if (k0 < 256) { g00 = M->nd[k0].child[0]; g01 = M->nd[k0].child[1]; }
                    if (k1 < 256) { g10 = M->nd[k1].child[0]; g11 = M->nd[k1].child[1]; }
                }
                /* a leaf child needs no prediction: its fields are only blended away below (the walk ends
                 * before they are used), so it gets a copy of o. Skipping the work behind a branch on the tree's
                 * shape (a first version predicted at the root instead, unused) measured -2% (mix) to -4%
                 * (lite, fast) decode cycles. */
                if (k0 < 256) head_pred_p(&h, k0, &o0, preset, LATE_APM);
                else o0 = o;
                if (k1 < 256) head_pred_p(&h, k1, &o1, preset, LATE_APM);
                else o1 = o;
                const int bit = coder_bit(&g->c, (uint32_t)o.p, 0, 1);
                head_update(&h, v, &o, bit, preset, PJM_DEC_MASK(preset));
                const uint32_t m = (uint32_t)0 - (uint32_t)bit;
                const unsigned nx = sel32(m, k1, k0);
                if (nx >= 256) { sym = nx - 256; break; }
                if (preset == PJM_STRONG && (bit ? o1.trc : o0.trc) == o.trc) {
                    head_pred(&h, nx, &o, preset);
                } else {
                    o.s0 = (int)sel32(m, (uint32_t)o1.s0, (uint32_t)o0.s0);
                    o.s1 = (int)sel32(m, (uint32_t)o1.s1, (uint32_t)o0.s1);
                    if (preset == PJM_STRONG) {
                        o.s2 = (int)sel32(m, (uint32_t)o1.s2, (uint32_t)o0.s2);
                        o.s3 = (int)sel32(m, (uint32_t)o1.s3, (uint32_t)o0.s3);
                    }
                    o.pm = (int)sel32(m, (uint32_t)o1.pm, (uint32_t)o0.pm);
                    o.p = (int)sel32(m, (uint32_t)o1.p, (uint32_t)o0.p);
                    o.u = (int)sel32(m, (uint32_t)o1.u, (uint32_t)o0.u);
                    if (preset != PJM_MIX && !LATE_APM) o.apm = bit ? o1.apm : o0.apm;
                    if (preset == PJM_STRONG) {
                        o.trc = bit ? o1.trc : o0.trc;
                        o.t2p = bit ? o1.t2p : o0.t2p;
                    }
                    if (LATE_APM) head_apm(&h, nx, &o);
                }
                v = nx;
                if (PJM_DEC_GRAND(preset)) {
                    k0 = sel32(m, g10, g00);
                    k1 = sel32(m, g11, g01);
                } else {
                    k0 = M->nd[v].child[0];
                    k1 = M->nd[v].child[1];
                }
            }
        }
        if (sym == cur) return -1; /* a run head never repeats the run before it */
        /* move sym to the front of the recency list and remember which place it had */
        /* CLAUDE 2026-12-17 (lane G): a branch-free form of this update (selects) was measured within the noise
         * (lite -3%, mix +0.7%, fast -1% decode cycles; lanes/G.md) and not kept. */
        /* CLAUDE 2026-12-18 (lane Q): lite's DECODER now skips it too, as lite's encoder has since lane J (see
         * below: lite reads neither the list nor rcls). Measured: lite decode -2.6% (53.2 against 54.6 c/B). */
        if (dec && PJM_DEC_RSEL(preset) && preset != PJM_LITE) {
            /* CLAUDE 2026-12-26 (lane DC): PJM_DEC_RSEL: the encoder's branch-free update below (lane J), same values */
            const unsigned e1 = sym == g->c1, e2 = sym == g->c2, e3 = sym == g->c3;
            g->rcls = e1 ? 0u : e2 ? 1u : e3 ? 2u : 3u;
            g->c3 = (e1 | e2) ? g->c3 : g->c2;
            g->c2 = e1 ? g->c2 : g->c1;
            g->c1 = cur;
        } else if (dec) {
            if (preset != PJM_LITE) {
                if (sym == g->c1) { g->rcls = 0; g->c1 = cur; }
                else if (sym == g->c2) { g->rcls = 1; g->c2 = g->c1; g->c1 = cur; }
                else { g->rcls = sym == g->c3 ? 2 : 3; g->c3 = g->c2; g->c2 = g->c1; g->c1 = cur; }
            }
        } else if (preset != PJM_LITE) {
            /* CLAUDE 2026-12-18 (lane J): the encoder does the same update without branches (the first match
             * wins, as in the chain above; c1..c3 may hold equal symbols at the start of a segment). Lite reads
             * neither the recency list nor rcls (its contexts are t0, t1[s] and la[e][s]), so its encoder skips
             * the update. */
            const unsigned e1 = sym == g->c1, e2 = sym == g->c2, e3 = sym == g->c3;
            g->rcls = e1 ? 0u : e2 ? 1u : e3 ? 2u : 3u;
            g->c3 = (e1 | e2) ? g->c3 : g->c2;
            g->c2 = e1 ? g->c2 : g->c1;
            g->c1 = cur;
        }
    }
    g->plc = lcls;
    g->cur = sym;
    return 0;
}

/* ------------------------------------------------------------------------------------------------------------
 * CLAUDE 2026-12-26 (lane EL): THE ENCODER'S OWN RUN LOOP (seg_run_enc(); mix, fast and lite; plan/ROUND8.md lane
 * EL steps 1 and 3). Same model, same arithmetic, same decisions in the same order, same queue lag: the bytes are
 * identical. Only how the encoder holds and finds things changed. seg_run() stays the one definition of the model for
 * the decoder, for strong, and for fast trees deeper than LEAN_MAXD; seg_encode() chooses. Fast's path is built only
 * with -DPJM_EL_FAST=1: on a quiet machine it cut fast's model encode by 1.23% (A/A 0.11%) for 5.9% fewer
 * instructions, short of the step-1 gate's 3%, so by default fast keeps seg_run() and its machine code (see
 * seg_encode()); mix -2.78%, lite -3.88%.
 * Why: the compiled seg_run() encoder of fast spent about 116 instructions and 21.9 cycles per head level (lane EL
 * step 0: least squares over the 33 block-sorted strings, lanes/EL.md), 79% of its model encode, and the loop kept
 * more values live than the core's registers: four stack reloads (the stretch table, `ins`, c2, `apt`), four
 * register moves and seven re-materialised constants per head level. What this loop does instead:
 *  1. The coder's interval, the queue pointer and the output position are locals of this loop (struct EncL, never
 *     stored, so the compiler keeps them in registers), and every helper is always inlined with them.
 *  2. Fast: the recency state of a node (lane D's `ins` table: three byte loads and two multiply-adds per head
 *     level) is carried down the walk as the lean decoder does (lane Q, "THE LEAN DECODER WALK", item 3): U = which
 *     of (s, c1, c2) lie below the node, Z = their code bits three per depth (a local spread table built once per
 *     segment), the final-map row = apt + v * 27 rows + Tables.t90[U << 3 | B]. Lane Q's proof applies as it stands
 *     (a symbol lies below an inner node at depth k exactly when its first k code bits equal the node's path; then
 *     ins = 1 + bit k). The encoder knows its bit, so only one child's U is formed: U &= bit ? B : ~B. Trees deeper
 *     than LEAN_MAXD (21) keep seg_run() (the spread table holds 21 bits per symbol).
 *  3. The final map's two knots are read and written as one 32-bit word (knots_get/knots_put, lane Q item 5), in the
 *     head walk and in the first 8 length steps.
 *  4. The head bit is the top bit of the code word, shifted once per level; the walk is driven by the path pointer.
 *  5. The first exponent step (every run codes it) is coded before the step loop, its cells addressed without a
 *     step index; the mantissa row of lm[e] is hoisted (lite).
 *  6. Lite (step 3, lane LM's proposal): the same loop with lite's own statements only (fixed weights 1/2, no skip
 *     rule, no recency list, direct exponent steps): seg_run()'s lite branches, nothing else.
 *  7. Mix: the recency list c1, c2, c3 in one word and the length classes as one index (PJM_EL_PACK), so that
 *     fewer values stay live across the head walk.
 * No stretch caches (lanes/Q.md: +10% instructions in the mix encoder, no gain). Literature (the model, not this
 * code shape): Mahoney 2005 and 2010 (counters, mixing, carry-less binary arithmetic coder), Fenwick 1996 and Abel
 * 2010 (run events), Gilbert and Moore 1959 (alphabetic tree). Measurements: lanes/EL.md and DESIGN.md 7.8.
 * ---------------------------------------------------------------------------------------------------------- */
/* Switches of this block (lane EL's A/B arms; the defaults are the measured choices, lanes/EL.md). Any value codes the
 * same bytes. PJM_EL_HEAD_CALL 1: the head walk as an out-of-line function per preset (measured: more instructions);
 * PJM_EL_STEP0 1: the first exponent step of every run coded before the step loop; PJM_EL_T0T 1: t0's target as
 * b16 - bit (see enc_head_lean()). */
#ifndef PJM_EL_HEAD_CALL
#define PJM_EL_HEAD_CALL 0
#endif
#ifndef PJM_EL_STEP0
#define PJM_EL_STEP0 1
#endif
#ifndef PJM_EL_T0T
#define PJM_EL_T0T 1
#endif
/* PJM_EL_MAXD: the deepest fast tree seg_run_enc() takes (LEAN_MAXD, the spread table's 21 bits). choose_depths()
 * did not produce a tree deeper than 13 levels on the 33 block-sorted strings nor on 40 generated skewed inputs
 * (probes-el/deepgen.py; its weights are floored at runs/4096), so lane EL's proof that deeper fast trees still take
 * seg_run() and code the same bytes uses a test build with a lower bound (-DPJM_EL_MAXD=9 or 10). Must not exceed
 * LEAN_MAXD. */
#ifndef PJM_EL_MAXD
#define PJM_EL_MAXD LEAN_MAXD
#endif
_Static_assert(PJM_EL_MAXD <= LEAN_MAXD, "seg_run_enc()'s spread table holds LEAN_MAXD code bits");
#ifndef PJM_EL_PACK
#define PJM_EL_PACK (1 << PJM_MIX)
#endif
typedef struct {
    uint32_t lo, hi; /* the coder's interval (Coder.lo, Coder.hi) */
    uint64_t *q;     /* the decision queue's next free entry (Coder.q) */
    size_t pos;      /* bytes written (Coder.pos) */
} EncL;
/* enc_code() on the loop's locals; same statements */
PJM_INLINE void enc_code_l(EncL *k, uint8_t *const out, const size_t lim, const uint64_t e) {
    const uint32_t r = k->hi - k->lo;
#if defined(__SIZEOF_INT128__)
    const uint32_t t = (uint32_t)(((unsigned __int128)r * e) >> 64);
#else
    const uint32_t t = (uint32_t)(((uint64_t)r * (uint32_t)(e >> 48)) >> 16);
#endif
    const uint32_t cut = k->lo + t;
    if (e & 1) k->hi = cut;
    else k->lo = cut + 1;
    if (PJM_UNLIKELY(((k->lo ^ k->hi) >> 24) == 0)) {
        do {
            if (k->pos < lim) out[k->pos] = (uint8_t)(k->lo >> 24);
            k->pos++;
            k->lo <<= 8;
            k->hi = k->hi << 8 | 255u;
        } while (((k->lo ^ k->hi) >> 24) == 0);
    }
}
/* coder_bit()'s encoder half on the loop's locals: queue (p1, bit), code the decision queued PJM_ENC_LAG calls ago */
PJM_INLINE void enc_bit_l(EncL *k, uint8_t *const out, const size_t lim, const uint32_t p1, const int bit) {
#if PJM_ENC_LAG
    uint64_t *const q = k->q;
    *q = enc_entry(p1, bit);
    enc_code_l(k, out, lim, q[-PJM_ENC_LAG]);
    k->q = q + 1;
#else
    enc_code_l(k, out, lim, enc_entry(p1, bit));
#endif
}
/* enc_room() on the loop's locals */
PJM_INLINE void enc_room_l(EncL *k, uint64_t *const qbase) {
#if PJM_ENC_LAG
    if (PJM_UNLIKELY(k->q > qbase + (PJM_QBUF - 128))) {
        memmove(qbase, k->q - PJM_ENC_LAG, PJM_ENC_LAG * sizeof *k->q);
        k->q = qbase + PJM_ENC_LAG;
    }
#else
    (void)k;
    (void)qbase;
#endif
}
/* direct_bit()'s encoder half (mantissa bits): same arithmetic */
PJM_INLINE void enc_direct_bit(const Tables *S, EncL *k, uint8_t *const out, const size_t lim, uint32_t *const ctr,
                               const uint32_t limit, const int bit) {
    const uint32_t c = *ctr;
    uint32_t p1 = c >> 16;
    if (p1 < 1) p1 = 1;
    enc_bit_l(k, out, lim, p1, bit);
    *ctr = ctr_update(S, c, bit, limit);
}
/* len_bit()'s encoder half for mix and fast (skip rule by mask, PJM_ENC_MASK), the knots as one 32-bit word */
PJM_INLINE void enc_len_bit(const Tables *S, EncL *k, uint8_t *const out, const size_t lim, uint32_t *const p0,
                            uint32_t *const p1, int32_t *const w, uint16_t *const apm, const int bit) {
    const uint32_t c0 = *p0, c1 = *p1;
    const int32_t w0 = w[0], w1 = w[1];
    const int s0 = S->st[c0 >> 20], s1 = S->st[c1 >> 20];
    const int x = clamp_x((int64_t)w0 * s0 + (int64_t)w1 * s1);
    const int pm = S->sq[x + 2816];
    if (apm) {
        const unsigned u = (unsigned)(x + 2816);
        uint16_t *const kp = apm + (u >> 7);
        const uint32_t kn = knots_get(kp);
        const int a0 = (int)(kn & 0xFFFF), a1 = (int)(kn >> 16);
        const int pa = a0 + (((a1 - a0) * (int)(u & 127)) >> 7);
        enc_bit_l(k, out, lim, (uint32_t)((pm + pa + 1) >> 1), bit);
        const int target = bit ? 65535 : 0;
        const uint32_t n0 = (uint16_t)(a0 + ((target - a0) >> APM_RATE));
        const uint32_t n1 = (uint16_t)(a1 + ((target - a1) >> APM_RATE));
        knots_put(kp, n0 | n1 << 16);
    } else {
        enc_bit_l(k, out, lim, (uint32_t)pm, bit);
    }
    const int err = (bit << 16) - pm;
    const uint32_t m = upd_mask(err);
    w[0] = (int32_t)sel32(m, (uint32_t)w_step(w0, s0, err), (uint32_t)w0);
    w[1] = (int32_t)sel32(m, (uint32_t)w_step(w1, s1, err), (uint32_t)w1);
    *p0 = sel32(m, ctr_update(S, c0, bit, LIM_LA), c0);
    *p1 = sel32(m, ctr_update(S, c1, bit, LIM_LB), c1);
}
/* The head walk of one run head se after a run of cur (lite, mix and fast): head_pred() + coder_bit() +
 * head_update() at every node of se's path, in the same order; for fast the recency state carried as described above.
 */
PJM_INLINE void enc_head_lean(const Tables *S, Model *const M, EncL *kp, uint8_t *const out, const size_t lim,
                              const unsigned se, const unsigned cur, uint64_t Z, const int preset) {
    EncL kk = *kp, *const k = &kk; /* a local copy: the model's 32-bit stores cannot alias it */
    uint32_t *const t1row = M->t1[cur];
    uint32_t cw = M->cw[se];
    const uint8_t *pp = M->path[se];
    const uint8_t *const pe = pp + M->cl[se];
    unsigned U = 7; /* fast: the root is above every present symbol */
    do {
        const unsigned v = *pp;
        Node *const nd = &M->nd[v];
        const int bit = (int)(cw >> 31);
        cw <<= 1;
        const uint32_t t1 = t1row[v];
        const uint16_t t0 = nd->t0;
        const int s0 = S->st[t0 >> 4], s1 = S->st[t1 >> 20];
        if (preset == PJM_LITE) { /* head_pred() and head_update() of lite: fixed weights, no skip rule */
            enc_bit_l(k, out, lim, S->sq[((s0 + s1) >> 1) + 2816], bit);
            nd->t0 = fix_update(t0, bit, T0_SHIFT);
            t1row[v] = ctr_update(S, t1, bit, LIM_T1);
            continue;
        }
        const int32_t w0 = nd->w[0], w1 = nd->w[1];
        const int x = clamp_x((int64_t)w0 * s0 + (int64_t)w1 * s1);
        const unsigned u = (unsigned)(x + 2816);
        const int pm = S->sq[u];
        if (preset == PJM_FAST) {
            const unsigned B = (unsigned)(Z & 7);
            uint16_t *const kp = (uint16_t *)(uintptr_t)((uint8_t *)M->apt + (size_t)v * (27u * sizeof M->apt[0]) +
                                                         S->t90[U << 3 | B]) + (u >> 7);
            const uint32_t kn = knots_get(kp);
            const int a0 = (int)(kn & 0xFFFF), a1 = (int)(kn >> 16);
            const int pa = a0 + (((a1 - a0) * (int)(u & 127)) >> 7);
            enc_bit_l(k, out, lim, (uint32_t)((pm + pa + 1) >> 1), bit);
            const int target = bit ? 65535 : 0;
            const uint32_t n0 = (uint16_t)(a0 + ((target - a0) >> APM_RATE));
            const uint32_t n1 = (uint16_t)(a1 + ((target - a1) >> APM_RATE));
            knots_put(kp, n0 | n1 << 16);
            U &= bit ? B : ~B;
            Z >>= 3;
        } else {
            enc_bit_l(k, out, lim, (uint32_t)pm, bit);
        }
        const int b16 = bit << 16;
        const int err = b16 - pm;
        const uint32_t m = upd_mask(err);
        nd->w[0] = (int32_t)sel32(m, (uint32_t)w_step(w0, s0, err), (uint32_t)w0);
        nd->w[1] = (int32_t)sel32(m, (uint32_t)w_step(w1, s1, err), (uint32_t)w1);
        /* fix_update(t0, bit, T0_SHIFT) with its target (bit ? 65535 : 0) written as b16 - bit, which reuses err's
         * shift instead of a constant (PJM_EL_T0T; same value) */
#if PJM_EL_T0T
        nd->t0 = (uint16_t)sel32(m, (uint16_t)((int)t0 + ((b16 - bit - (int)t0) >> T0_SHIFT)), t0);
        t1row[v] = sel32(m, ctr_update(S, t1, bit, LIM_T1), t1);
#else
        nd->t0 = (uint16_t)sel32(m, fix_update(t0, bit, T0_SHIFT), t0);
        t1row[v] = sel32(m, ctr_update(S, t1, bit, LIM_T1), t1);
#endif
    } while (++pp < pe);
    *kp = kk;
}
#if PJM_EL_HEAD_CALL
static PJM_NOINLINE void enc_head_mix_l(const Tables *S, Model *M, EncL *k, uint8_t *out, size_t lim, unsigned se,
                                        unsigned cur) {
    enc_head_lean(S, M, k, out, lim, se, cur, 0, PJM_MIX);
}
static PJM_NOINLINE void enc_head_fast_l(const Tables *S, Model *M, EncL *k, uint8_t *out, size_t lim, unsigned se,
                                         unsigned cur, uint64_t Z) {
    enc_head_lean(S, M, k, out, lim, se, cur, Z, PJM_FAST);
}
#endif
/* Every run of the segment after seg_begin() (which queued the header and the first symbol): seg_run()'s encoder
 * statements for lite, mix and fast, with the coder in locals. Returns 1 (the segment is covered). */
PJM_INLINE int seg_run_enc(const Tables *S, Seg *const g, const int preset) {
    Model *const M = g->M;
    const uint8_t *const x = g->x;
    const size_t n = g->n;
    uint8_t *const out = g->c.out;
    const size_t lim = g->c.lim;
    uint64_t *const qbase = g->c.qbase;
    EncL k;
    k.lo = g->c.lo;
    k.hi = g->c.hi;
    k.q = g->c.q;
    k.pos = g->c.pos;
    /* fast: the first LEAN_MAXD code bits of every symbol of the tree three bit positions apart (Model.spread's
     * layout, here on the stack: the encoder does not touch the decoder's fields) */
    uint64_t sp[256];
    if (preset == PJM_FAST) {
        for (unsigned c = 0; c < 256; c++) {
            uint64_t z = 0;
            const uint32_t cw = M->cw[c];
            for (unsigned b = 0; b < LEAN_MAXD; b++) z |= (uint64_t)((cw >> (31 - b)) & 1) << (3 * b);
            sp[c] = z;
        }
    }
    size_t at = g->at;
    unsigned cur = g->cur;
    /* pk (PJM_EL_PACK, bit per preset): the recency list c1, c2, c3 in one word and the two length classes as one
     * index into lb[e] (fewer live values across the head walk; same contexts). Measured: fewer instructions for
     * mix, more for fast (the compiler then spills other values), so it is chosen per preset. */
    const int pk = (PJM_EL_PACK >> preset) & 1;
    unsigned c1 = g->c1, c2 = g->c2, c3 = g->c3, rcls = g->rcls, plc = g->plc;
    uint32_t rec = (uint32_t)g->c1 | (uint32_t)g->c2 << 8 | (uint32_t)g->c3 << 16;
    unsigned rp = (unsigned)g->rcls * 8u + g->plc;
#define EL_LB(e) (pk ? &M->lb[e][0][0] + rp : &M->lb[e][rcls][plc])
#define EL_WL(e) (pk ? M->wl[e][rp >> 3] : M->wl[e][rcls])
#define EL_C1 (pk ? rec & 255u : c1)
#define EL_C2 (pk ? rec >> 8 & 255u : c2)
    for (;;) {
        enc_room_l(&k, qbase);
        /* run length of cur: exponent e = floor(log2 L) in unary (steps 0..e, the last one a 0), then e mantissa
         * bits from the top, as seg_run() */
        const uint32_t L = run_len(x + at, n - at, cur);
        const unsigned et = ilog2_32(L);
        const unsigned ll = M->lastlen[cur];
        if (preset == PJM_LITE) {
            /* lite: the exponent steps are direct decisions on la[e][cur][ll] alone (seg_run()'s direct_bit()), then
             * the mantissa as for mix and fast; step 0 on its own as below */
            enc_direct_bit(S, &k, out, lim, &M->la[0][cur][ll], LIM_LA, et > 0);
            if (et) {
                for (unsigned e = 1;; e++) {
                    const int bit = e < et;
                    enc_direct_bit(S, &k, out, lim, &M->la[e][cur][ll], LIM_LA, bit);
                    if (!bit) break;
                }
                uint32_t (*const lmr)[4] = M->lm[et];
                uint32_t v = 1;
                for (unsigned d = 0; d < et; d++) {
                    const int bit = (int)((L >> (et - 1 - d)) & 1);
                    enc_direct_bit(S, &k, out, lim, &lmr[d][d < 2 ? v & 3 : 0], LIM_LM, bit);
                    v = v * 2 + (unsigned)bit;
                }
            }
        } else {
#if PJM_EL_STEP0
        /* step 0, which every run codes, on its own (its cells' addresses need no step index); then, for L >= 2
         * only, steps 1..e and the mantissa: the same decisions in the same order as the loop below */
        enc_len_bit(S, &k, out, lim, &M->la[0][cur][ll], EL_LB(0), EL_WL(0),
                    preset != PJM_MIX ? M->apl[0][cur] : NULL, et > 0);
        if (et) {
            for (unsigned e = 1;; e++) {
                const int bit = e < et;
                enc_len_bit(S, &k, out, lim, &M->la[e][cur][ll], EL_LB(e), EL_WL(e),
                            preset != PJM_MIX && e < 8 ? M->apl[e][cur] : NULL, bit);
                if (!bit) break;
            }
            uint32_t v = 1;
            for (unsigned d = 0; d < et; d++) {
                const int bit = (int)((L >> (et - 1 - d)) & 1);
                enc_direct_bit(S, &k, out, lim, &M->lm[et][d][d < 2 ? v & 3 : 0], LIM_LM, bit);
                v = v * 2 + (unsigned)bit;
            }
        }
#else
        for (unsigned e = 0;; e++) {
            const int bit = e < et;
            enc_len_bit(S, &k, out, lim, &M->la[e][cur][ll], EL_LB(e), EL_WL(e),
                        preset != PJM_MIX && e < 8 ? M->apl[e][cur] : NULL, bit);
            if (!bit) break;
        }
        uint32_t v = 1;
        for (unsigned d = 0; d < et; d++) {
            const int bit = (int)((L >> (et - 1 - d)) & 1);
            enc_direct_bit(S, &k, out, lim, &M->lm[et][d][d < 2 ? v & 3 : 0], LIM_LM, bit);
            v = v * 2 + (unsigned)bit;
        }
#endif
        }
        const unsigned lcls = len_class(L);
        M->lastlen[cur] = (uint8_t)lcls;
        at += L;
        if (at == n) break;
        /* next run head */
        const unsigned se = x[at];
        const uint64_t Z = preset == PJM_FAST ? sp[cur] << 2 | sp[EL_C1] << 1 | sp[EL_C2] : 0;
#if PJM_EL_HEAD_CALL
        if (preset == PJM_FAST) enc_head_fast_l(S, M, &k, out, lim, se, cur, Z);
        else if (preset == PJM_MIX) enc_head_mix_l(S, M, &k, out, lim, se, cur);
        else
#endif
        enc_head_lean(S, M, &k, out, lim, se, cur, Z, preset);
        if (preset == PJM_LITE) { /* lite reads neither the recency list nor rcls nor plc (seg_run(), lane J) */
            cur = se;
            continue;
        }
        /* the recency list, seg_run()'s encoder form (lane J: the first match wins) */
        if (pk) {
            const unsigned r1 = rec & 255u, r2 = rec >> 8 & 255u, r3 = rec >> 16;
            const unsigned e1 = se == r1, e2 = se == r2, e3 = se == r3;
            const unsigned rc = e1 ? 0u : e2 ? 1u : e3 ? 2u : 3u;
            rec = cur | (e1 ? r2 : r1) << 8 | ((e1 | e2) ? r3 : r2) << 16;
            rp = rc * 8u + lcls;
        } else {
            const unsigned e1 = se == c1, e2 = se == c2, e3 = se == c3;
            rcls = e1 ? 0u : e2 ? 1u : e3 ? 2u : 3u;
            c3 = (e1 | e2) ? c3 : c2;
            c2 = e1 ? c2 : c1;
            c1 = cur;
            plc = lcls;
        }
        cur = se;
    }
#undef EL_LB
#undef EL_WL
#undef EL_C1
#undef EL_C2
    g->c.lo = k.lo;
    g->c.hi = k.hi;
    g->c.q = k.q;
    g->c.pos = k.pos;
    g->at = at;
    return 1;
}

/* Whole segment, encoder. The tree and the nodes are set up by the caller. Returns 0, or -1 (does not happen
 * for a correct encoder; kept for symmetry). */
/* CLAUDE 2026-12-26 (lane EL): lite and mix take seg_run_enc() (above), and fast with trees of at most LEAN_MAXD
 * levels when PJM_EL_FAST is 1 (off by default: the step-1 gate failed for fast); strong keeps seg_run(). The
 * diagnostic build (PJ_STATS, which counts decisions by class inside seg_run()) and an A/B build without the queue
 * (PJM_ENC_LAG 0) keep seg_run() for every preset; -DPJM_EL_OFF does so too (lane EL's A/B arm). */
#if !defined(PJM_EL_OFF) && !defined(PJ_STATS) && PJM_ENC_LAG
/* PJM_EL_LITE 0: lite keeps seg_run() (lane EL's A/B arm for step 3).
 * PJM_EL_FAST 1: fast takes seg_run_enc() too. Off: at lane EL's step-1 gate (quiet machine, load1 3.2-4.4, elcyc on
 * the 33 strings, 5 x 3 alternated with an A/A arm) fast's model encode moved -1.23% (A/A +0.11%) for -5.9%
 * instructions, short of the gate's -3%: the gate failed and fast keeps seg_run() and the base's machine code
 * (lanes/EL.md). Mix -2.78% and lite -3.88% (A/A +0.15%, +0.01%) passed their bars. */
#ifndef PJM_EL_LITE
#define PJM_EL_LITE 1
#endif
#ifndef PJM_EL_FAST
#define PJM_EL_FAST 0
#endif
#define PJM_ENC_LEAN(preset)                                                                                          \
    ((preset) == PJM_MIX || (PJM_EL_FAST && (preset) == PJM_FAST) || (PJM_EL_LITE && (preset) == PJM_LITE))
#else
#define PJM_ENC_LEAN(preset) 0
#endif
PJM_INLINE int seg_encode(const Tables *S, Seg *gp, const int preset) {
    Seg g = *gp; /* CLAUDE 2026-12-17 (lane G): a local copy for the loop (see seg_run) */
    int r = seg_begin(S, &g, preset, 0);
    if (!r && PJM_ENC_LEAN(preset) && (preset != PJM_FAST || g.M->maxd <= PJM_EL_MAXD)) r = seg_run_enc(S, &g, preset);
    while (!r) r = seg_run(S, &g, preset, 0);
    *gp = g;
    return r < 0 ? -1 : 0;
}
/* CLAUDE 2026-12-17 (lane G): `cnt` segments decoded in turn, one run of each per turn (cnt <= PJM_LOCKSTEP).
 * The segments are independent, so the out-of-order core can work on one segment's chain while another's
 * waits. Returns 0, or -1 when any segment is malformed. */
PJM_INLINE int seg_decode_group(const Tables *S, Seg *g, int cnt, const int preset) {
    int live[PJM_LOCKSTEP];
    for (int k = 0; k < cnt; k++) {
        if (seg_begin(S, &g[k], preset, 1)) return -1;
        live[k] = 1;
    }
    if (cnt == 1) {
        Seg one = g[0]; /* CLAUDE 2026-12-17 (lane G): a local copy for the loop (see seg_run) */
        int r;
        do r = seg_run(S, &one, preset, 1);
        while (!r);
        g[0] = one;
        return r < 0 ? -1 : 0;
    }
    for (int left = cnt; left;) {
        for (int k = 0; k < cnt; k++) {
            if (!live[k]) continue;
            const int r = seg_run(S, &g[k], preset, 1);
            if (r < 0) return -1;
            if (r) { live[k] = 0; left--; }
        }
    }
    return 0;
}

/* CLAUDE 2026-12-25 (lane DR, step 0): PJM_DEC_ALIGN, the start address of every specialised DECODER (dec_* and
 * dec_*_lp / dec_*_lc below) aligned to PJM_DEC_ALIGN_BYTES. Why: the program is linked from cli.c, frame.c, sort.c,
 * inverse.c and pjm.c in that order, and Clang places these functions at 4-byte granularity, so every byte added to
 * frame.c, sort.c or inverse.c (the guard, the ring, the walk's mode 4) moved the decoders' loops to another offset
 * within their 64-byte lines. p4j-rf had dec_fast at 0 and dec_mix at 16 mod 64; p4j-r6fix has them at 4 and 20.
 * The machine code of dec_mix and dec_fast is the same instruction for instruction in p4j-rf, p4j-d1 and p4j-r6fix
 * (lanes/DR.md, otool), yet R6FIX-verify measured the one-thread decode of mix +0.97% and fast +0.41% against p4j-rf,
 * most of it on a file whose decode path did not change at all (devstral, unfused: mix +1.8% at +0.01% instructions).
 * A fixed alignment makes the decoders' loop placement independent of the rest of the program: a lane's change
 * elsewhere no longer moves the decoders' cycles. The value was chosen by measurement (lanes/DR.md, step 0). Same
 * instructions and same bytes for any value; 0 = no attribute (the base's placement). */
/* [CLAUDE 2026-12-25 (lane R7C): what is fixed is each decoder's start address modulo PJM_DEC_ALIGN_BYTES, nothing
 * more. Its address modulo a larger power of two (this host's cache line is 128 bytes, hw.cachelinesize), the 16 KiB
 * text page it falls on, its neighbours and the decoders' relative order are not fixed: the toolchain does not
 * guarantee the order of functions within the object or in the link, and an edit elsewhere still shifts the decoders
 * by multiples of PJM_DEC_ALIGN_BYTES (R7C's 64-byte smaller gt_wt_prep()/gt_wt_free() moved dec_mix from 0 to 64 mod
 * 128 and dec_fast from 64 to 0; CLAUDE 2026-12-26 (lane R8), lanes/R7C-verify.md N3: in fact all twelve decoders changed
 * their address modulo 128, p4j-r7 3 at 0 and 9 at 64, p4j-r7c 9 at 0 and 3 at 64). So "no longer moves the decoders' cycles" means: no longer moves their loops within
 * a 64-byte line. R7C tried 128 and 128 with an ld64 order file (lanes/R7C.md, alignment).] */
#ifndef PJM_DEC_ALIGN_BYTES
#define PJM_DEC_ALIGN_BYTES 64
#endif
#if (defined(__GNUC__) || defined(__clang__)) && PJM_DEC_ALIGN_BYTES > 0
#define PJM_DEC_ALIGN __attribute__((aligned(PJM_DEC_ALIGN_BYTES)))
#else
#define PJM_DEC_ALIGN
#endif
/* One specialised, separately compiled copy per preset and direction. */
/* CLAUDE 2026-12-25 (lane DR, step 0): + PJM_DEC_ALIGN on the decoder (see above); the encoder is unchanged */
#define PJM_SPECIALISE(enc_name, dec_name, preset)                                                       \
    static PJM_NOINLINE int enc_name(const Tables *S, Seg *g) { return seg_encode(S, g, preset); }     \
    static PJM_NOINLINE PJM_DEC_ALIGN int dec_name(const Tables *S, Seg *g, int cnt) { return seg_decode_group(S, g, cnt, preset); }
PJM_SPECIALISE(enc_lite, dec_lite, PJM_LITE)
PJM_SPECIALISE(enc_mix, dec_mix, PJM_MIX)
PJM_SPECIALISE(enc_fast, dec_fast, PJM_FAST)
PJM_SPECIALISE(enc_strong, dec_strong, PJM_STRONG)
/* CLAUDE 2026-12-24 (lane D1): the decoders of pjm_dec_links(): one segment, its runs written as link entries
 * (dec_put_run(), "THE DECODER THAT WRITES THE LINKS"); seg_begin() is the decoder's (dec = 1: it writes nothing).
 * The Seg is a local copy for the loop, as in seg_decode_group(). */
PJM_INLINE int seg_decode_links(const Tables *S, SegL *gp, const int preset, const int sink) {
    if (seg_begin(S, &gp->g, preset, 1)) return -1;
    SegL one = *gp;
    int r;
    do r = seg_run(S, &one.g, preset, sink);
    while (!r);
    *gp = one;
    return r < 0 ? -1 : 0;
}
/* CLAUDE 2026-12-25 (lane DR, step 0): + PJM_DEC_ALIGN (see PJM_SPECIALISE) */
#define PJM_SPECIALISE_LINKS(plain_name, compact_name, preset)                                                      \
    static PJM_NOINLINE PJM_DEC_ALIGN int plain_name(const Tables *S, SegL *g) { return seg_decode_links(S, g, preset, PJM_SINK_PLAIN); } \
    static PJM_NOINLINE PJM_DEC_ALIGN int compact_name(const Tables *S, SegL *g) { return seg_decode_links(S, g, preset, PJM_SINK_COMPACT); }
PJM_SPECIALISE_LINKS(dec_lite_lp, dec_lite_lc, PJM_LITE)
PJM_SPECIALISE_LINKS(dec_mix_lp, dec_mix_lc, PJM_MIX)
PJM_SPECIALISE_LINKS(dec_fast_lp, dec_fast_lc, PJM_FAST)
PJM_SPECIALISE_LINKS(dec_strong_lp, dec_strong_lc, PJM_STRONG)

/* ------------------------------------------------------------------------------------------------------------
 * Segments, threads and the stream header.
 * ---------------------------------------------------------------------------------------------------------- */
static size_t seg_lo(size_t n, size_t K, size_t k) { return (size_t)((uint64_t)n * k / K); }
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

/* Encode segment piece x[0..n) into out[0..cap) with model M. Returns its length, or 0 when it does not fit.
 * *shaped tells whether it sent its own tree. */
/* CLAUDE 2026-12-26 (lane BF): `wc` added: NULL (every caller but pjm_enc_tx_counted()), or the segment's 256 run-head
 * counts from the sort's last sweep; then depths_from_counts() replaces choose_depths()'s pass over x (same tree, same
 * bytes; BF_CHECK builds recompute choose_depths() and abort on any difference). */
static size_t encode_segment(const Tables *S, Model *M, const uint8_t *x, size_t n, uint8_t *out, size_t cap,
                             int preset, int *shaped, const uint32_t *wc) {
    uint8_t depth[256];
    uint64_t runs;
    uint8_t heads[256];
    *shaped = wc ? depths_from_counts(wc, n, depth, &runs, heads) : choose_depths(x, n, depth, &runs, heads);
#ifdef BF_CHECK
    if (wc) {
        uint8_t d2[256], h2[256];
        uint64_t r2;
        int s2 = choose_depths(x, n, d2, &r2, h2);
        uint32_t w2[256] = {0}; /* and the counts themselves, by lane D's definition */
        for (size_t i = 0; i < n; i++) w2[x[i]] += i == 0 || x[i] != x[i - 1];
        if (s2 != *shaped || r2 != runs || memcmp(d2, depth, 256) || memcmp(h2, heads, 256) || memcmp(w2, wc, sizeof w2)) {
            fprintf(stderr, "BF_CHECK: depths_from_counts differs from choose_depths (n %zu)\n", n);
            abort();
        }
        fprintf(stderr, "BF_CHECK: segment of %zu bytes, counts equal (runs %llu, shaped %d)\n", n,
                (unsigned long long)runs, *shaped);
    }
#endif
    model_init(M, preset, n);
    if (tree_from_depths(M, depth, preset >= PJM_FAST, 1)) return 0; /* cannot happen: choose_depths is complete */
    nodes_init(M, preset);
    for (unsigned c = 0; c < 256; c++)
        if (heads[c]) sym_init(S, M, c, preset, 0); /* CLAUDE 2026-12-17 (lane G): see seg_run */
    Seg g;
    memset(&g, 0, sizeof g);
    g.M = M;
    g.c.lo = 0;
    g.c.hi = 0xFFFFFFFFu;
    g.c.out = out;
    g.c.pos = 0;
    g.c.lim = cap;
    g.x = (uint8_t *)(uintptr_t)x; /* the encoder never writes through x */
    g.n = n;
    g.shaped = *shaped;
    uint64_t qbuf[PJM_QBUF]; /* CLAUDE 2026-12-18 (lane J): the decision queue (coder_bit()), empty */
    g.c.qbase = qbuf;
    g.c.q = qbuf;
    int rc = preset == PJM_STRONG ? enc_strong(S, &g)
             : preset == PJM_FAST ? enc_fast(S, &g)
             : preset == PJM_MIX  ? enc_mix(S, &g)
                                  : enc_lite(S, &g);
#if PJM_ENC_LAG
    for (const uint64_t *e = g.c.q - PJM_ENC_LAG; e < g.c.q; e++) enc_code(&g.c, *e);
#endif
    if (rc || g.c.pos > cap || cap - g.c.pos < 4) return 0;
    for (int i = 3; i >= 0; i--) out[g.c.pos++] = (uint8_t)(g.c.lo >> (8 * i));
    return g.c.pos;
}

/* Parallel encode: segment k into its slice of the output (see pjm_enc_t). */
typedef struct {
    const Tables *S;
    const uint8_t *x;
    size_t n, K;
    uint8_t *base;
    size_t slice[SEG_MAX], off[SEG_MAX], len[SEG_MAX];
    int shaped[SEG_MAX], preset, fail;
    Model *models; /* CLAUDE 2026-12-24 (lane M1) M1-3: NULL, or one model per worker (nmodels), in the caller's area */
    int nmodels;
} EncJob;
/* CLAUDE 2026-12-24 (lane M1) M1-3: with J->models (pjm_enc_tx() had room for them in the caller's work area) worker w
 * codes its segments with model w, which encode_segment() initialises for every segment exactly as it initialises a
 * fresh allocation (the one-thread path already reuses one model for all segments: ws). A worker runs its tasks one
 * after another (kolmo_par_for(): worker ids 0 .. threads-1, threads <= K), so no two running tasks share a model.
 * Was: every task allocated a model of its own and freed it (2.5 MiB each; at four threads the frees left up to
 * 7.5 MiB of the allocator's cached pages in the encoder's peak, lanes/M1.md). Without J->models: as before. */
static void enc_task(void *ctx, int task, int worker) {
    EncJob *J = ctx;
    const int own = !J->models || worker < 0 || worker >= J->nmodels;
    Model *M = own ? malloc(sizeof *M) : J->models + worker;
    if (!M) { J->fail = 2; return; }
    const size_t lo = seg_lo(J->n, J->K, (size_t)task), hi = seg_lo(J->n, J->K, (size_t)task + 1);
    J->len[task] = encode_segment(J->S, M, J->x + lo, hi - lo, J->base + J->off[task], J->slice[task], J->preset,
                                  &J->shaped[task], NULL); /* CLAUDE 2026-12-26 (lane BF): NULL, encode_segment()'s new
                                  * argument (no counts on the parallel path); nothing else in enc_task() changed */
    if (own) free(M);
}

/* CLAUDE 2026-12-17 (lane G): the encoder of version 2. threads > 1 encodes the segments in parallel, each into
 * its own slice of out (slices in proportion to the segment lengths, so no extra buffer); when a segment does
 * not fit its slice the whole block is encoded again with one thread, which writes the segments back to back.
 * The bytes are the same either way (each segment is coded alone). ws (one State) serves the one-thread path;
 * the parallel path allocates one Model per running task. */
size_t pjm_enc_t(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws, int *err,
                 int threads) {
    /* CLAUDE 2026-12-24 (lane M1) M1-3: the body is now pjm_enc_tx(); a work area of exactly one state, as before */
    return pjm_enc_tx(bwt, n, out, cap, preset, ws, ws ? sizeof(State) : 0, err, threads);
}
/* CLAUDE 2026-12-24 (lane M1) M1-3: pjm_enc_t() with the size of the caller's work area (wsbytes >= pjm_state_bytes()
 * when ws is given). PARALLEL SEGMENTS INSIDE THE WORK AREA: when threads > 1, K > 1 and the area holds W models
 * (W = min(threads, K): one per worker, model 0 being the one-thread path's state) and cap more bytes, the workers use
 * those models and code their segments into slices of that scratch (the same slices as before, at the same offsets
 * relative to its start), and the segments are then copied back to back into out. Was: every task allocated a model,
 * and the slices were spread over out[hdr, cap), so the parallel path touched pages of out beyond the coded length
 * (devstral's output pages: 26.6 MiB resident at four threads against 23.3 at one, lane T's ledger) and its models'
 * pages were left in the allocator's cache. phase4j's frame passes the rest of the block's sort-order buffer as the
 * area (frame.c encode_column_j(): resident already, the sort used it), so the parallel path adds no memory to the
 * frame. Same bytes: the segments, their slices and the one-thread fallback (when a segment does not fit its slice)
 * are unchanged; only where the slices and models live changes. Without the room (a small area, test builds with
 * small segments): exactly the old path. */
size_t pjm_enc_tx(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws,
                  size_t wsbytes, int *err, int threads) {
    *err = 1;
    if (!out || cap < 1 || n > 0x7FFFFFFFu || preset < PJM_LITE || preset > PJM_AUTO || (n && !bwt)) return 0;
    if (!n) {
        out[0] = (uint8_t)(0x80 | (preset == PJM_AUTO ? PJM_STRONG : preset));
        *err = 0;
        return 1;
    }
    if (preset == PJM_AUTO) { /* lane D's rule, on the whole block */
        uint64_t runs = 0;
        unsigned prev = 256;
        for (size_t i = 0; i < n; i++)
            if (bwt[i] != prev) { runs++; prev = bwt[i]; }
        preset = runs * AUTO_RUNS_DEN > (uint64_t)n * AUTO_RUNS_NUM ? PJM_MIX : PJM_STRONG;
    }
    const size_t K = pjm_segments(n), hdr = K > 1 ? 2 + 4 * (K - 1) : 1;
    State *St = ws ? (State *)ws : malloc(sizeof *St);
    if (!St) return 0;
    *err = 0;
    /* CLAUDE 2026-12-18 (lane Q): tables_init(&St->tb) removed: the tables are PJM_TB (CONSTANT TABLES) */
    size_t result = 0;
    if (cap < hdr + 4 * K) goto done;
    size_t len[SEG_MAX];
    int shaped[SEG_MAX];
    int parallel_done = 0;
#ifndef PJM_NO_THREADS
    if (threads > 1 && K > 1) {
        EncJob J;
        memset(&J, 0, sizeof J);
        J.S = &PJM_TB;
        J.x = bwt;
        J.n = n;
        J.K = K;
        J.base = out;
        J.preset = preset;
        /* CLAUDE 2026-12-24 (lane M1) M1-3: models and slices in the work area when it has the room (see above) */
        const size_t W = (size_t)threads < K ? (size_t)threads : K;
        /* models[0] is St->m and models[1..W-1] follow it: State must be exactly one Model */
        _Static_assert(offsetof(State, m) == 0 && sizeof(State) == sizeof(Model), "State is one Model (lane M1)");
        if (ws && wsbytes / sizeof(Model) >= W && (wsbytes - W * sizeof(Model)) >= cap) {
            J.models = &St->m;
            J.nmodels = (int)W;
            J.base = (uint8_t *)ws + W * sizeof(Model);
        }
        size_t room = cap - hdr, at = hdr;
        for (size_t k = 0; k < K; k++) {
            J.off[k] = at;
            J.slice[k] = k + 1 < K ? (size_t)((uint64_t)room * (seg_lo(n, K, k + 1) - seg_lo(n, K, k)) / n) : cap - at;
            at += J.slice[k];
        }
        kolmo_par_for(threads, (int)K, enc_task, &J);
        if (J.fail) { *err = 1; goto done; }
        int fits = 1;
        for (size_t k = 0; k < K; k++) fits &= J.len[k] != 0;
        if (fits) {
            size_t pos = hdr;
            for (size_t k = 0; k < K; k++) {
                /* CLAUDE 2026-12-24 (lane M1) M1-3: from the work area's slices (J.base != out), or within out as before */
                if (J.base != out) memcpy(out + pos, J.base + J.off[k], J.len[k]);
                else if (J.off[k] != pos) memmove(out + pos, out + J.off[k], J.len[k]);
                pos += J.len[k];
                len[k] = J.len[k];
                shaped[k] = J.shaped[k];
            }
            parallel_done = 1;
        }
    }
#else
    (void)threads;
#endif
    if (!parallel_done) {
        size_t pos = hdr;
        for (size_t k = 0; k < K; k++) {
            const size_t lo = seg_lo(n, K, k), hi = seg_lo(n, K, k + 1);
            len[k] = encode_segment(&PJM_TB, &St->m, bwt + lo, hi - lo, out + pos, cap - pos, preset, &shaped[k], NULL); /* CLAUDE 2026-12-26 (lane BF): NULL */
            if (!len[k]) goto done;
            pos += len[k];
        }
    }
    {
        size_t total = hdr;
        unsigned mask = 0;
        for (size_t k = 0; k < K; k++) {
            total += len[k];
            mask |= (unsigned)shaped[k] << k;
            if (k + 1 < K) {
                if (len[k] > 0xFFFFFFFFu) goto done;
                put32(out + 2 + 4 * k, (uint32_t)len[k]);
            }
        }
        out[0] = (uint8_t)(0x80 | (K - 1) << 4 | (mask & 1) << 2 | (unsigned)preset);
        if (K > 1) out[1] = (uint8_t)(mask >> 1);
        result = total;
    }
#ifdef PJ_STATS
    {
        static const char *nm[16] = {"hdr", "len0", "lenE", "mant", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7", "t8", "t9", "t10", "t11+"};
        double hb = 0; unsigned long long hc = 0;
        for (int i = 4; i < 16; i++) { hb += pj_bits[i]; hc += pj_cnt[i]; }
        fprintf(stderr, "n %zu out %zu | head %.0f B (%llu dec) |", n, result, hb / 8, hc);
        for (int i = 0; i < 16; i++) { fprintf(stderr, " %s %.0f/%llu", nm[i], pj_bits[i] / 8, pj_cnt[i]); pj_bits[i] = 0; pj_cnt[i] = 0; }
        fprintf(stderr, "\n");
    }
#endif
done:
    if (!ws) free(St);
    return result;
}

/* CLAUDE 2026-12-26 (lane BF): pjm_enc_tx() ON ONE THREAD WITH THE RUN-HEAD COUNTS GIVEN. cnt[k][c] is segment k's
 * run-head count of byte c (k < pjm_segments(n), segment k = bwt[seg_lo(n, K, k) .. seg_lo(n, K, k + 1)), the first
 * byte of every segment counting as a head), as phase4j's sort counts them in its last sweep (sort.c,
 * b4_forward_col_counted()). Each segment is then coded by encode_segment() with depths_from_counts() instead of
 * choose_depths()'s pass over the column: the same trees, so the same bytes as pjm_enc_tx(). Everything else is
 * pjm_enc_tx()'s one-thread path, line for line (arguments, the empty block, the header, the per-segment loop, the
 * mask). Whenever the counts cannot be used (cnt NULL; threads > 1 with K > 1: pjm_enc_tx()'s parallel path; PJM_AUTO, whose rule
 * reads the whole block; a statistics build) the call is pjm_enc_tx()'s, unchanged. */
size_t pjm_enc_tx_counted(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws,
                          size_t wsbytes, int *err, int threads, const uint32_t (*cnt)[256]) {
#ifdef PJ_STATS
    cnt = NULL;
#endif
    if (!cnt || (threads > 1 && pjm_segments(n) > 1) || preset == PJM_AUTO || !n)
        return pjm_enc_tx(bwt, n, out, cap, preset, ws, wsbytes, err, threads);
    (void)wsbytes; /* the one-thread path uses one state at ws, as pjm_enc_tx()'s; threads > 1 with one segment is that
                    * path too (pjm_enc_tx() codes in parallel only when K > 1) */
    *err = 1;
    if (!out || cap < 1 || n > 0x7FFFFFFFu || preset < PJM_LITE || preset > PJM_STRONG || !bwt) return 0;
    const size_t K = pjm_segments(n), hdr = K > 1 ? 2 + 4 * (K - 1) : 1;
    State *St = ws ? (State *)ws : malloc(sizeof *St);
    if (!St) return 0;
    *err = 0;
    size_t result = 0;
    if (cap < hdr + 4 * K) goto done;
    size_t len[SEG_MAX];
    int shaped[SEG_MAX];
    {
        size_t pos = hdr;
        for (size_t k = 0; k < K; k++) {
            const size_t lo = seg_lo(n, K, k), hi = seg_lo(n, K, k + 1);
            len[k] = encode_segment(&PJM_TB, &St->m, bwt + lo, hi - lo, out + pos, cap - pos, preset, &shaped[k], cnt[k]);
            if (!len[k]) goto done;
            pos += len[k];
        }
    }
    {
        size_t total = hdr;
        unsigned mask = 0;
        for (size_t k = 0; k < K; k++) {
            total += len[k];
            mask |= (unsigned)shaped[k] << k;
            if (k + 1 < K) {
                if (len[k] > 0xFFFFFFFFu) goto done;
                put32(out + 2 + 4 * k, (uint32_t)len[k]);
            }
        }
        out[0] = (uint8_t)(0x80 | (K - 1) << 4 | (mask & 1) << 2 | (unsigned)preset);
        if (K > 1) out[1] = (uint8_t)(mask >> 1);
        result = total;
    }
done:
    if (!ws) free(St);
    return result;
}

/* CLAUDE 2026-12-17 (lane E): pjm_enc_ws() is the old body of pjm_enc_preset() plus two parameters for the frame
 * (phase4j/frame.c): err ("does not fit" against "invalid arguments or no memory") and ws (a caller-owned work
 * area of pjm_state_bytes() bytes, used for the model state instead of an allocation). CLAUDE 2026-12-17
 * (lane G): now pjm_enc_t() with one thread; the work area holds the constant tables and one segment's model. */
size_t pjm_enc_ws(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws, int *err) {
    return pjm_enc_t(bwt, n, out, cap, preset, ws, err, 1);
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

/* Decoder: one task = one group of up to PJM_LOCKSTEP consecutive segments, decoded in turn by one thread. */
typedef struct {
    const Tables *S;
    const uint8_t *in;
    uint8_t *bwt;
    size_t n, K, per;
    size_t start[SEG_MAX + 1]; /* stream offsets of the segments; start[K] = z */
    unsigned mask;
    int preset;
    int rc[SEG_MAX];
} DecJob;
static void dec_task(void *ctx, int task, int worker) {
    (void)worker;
    DecJob *J = ctx;
    const size_t k0 = (size_t)task * J->per, cnt = J->K - k0 < J->per ? J->K - k0 : J->per;
    Model *M = malloc(cnt * sizeof *M);
    if (!M) { J->rc[task] = -1; return; }
    Seg g[PJM_LOCKSTEP];
    memset(g, 0, sizeof g);
    for (size_t j = 0; j < cnt; j++) {
        const size_t k = k0 + j, lo = seg_lo(J->n, J->K, k), hi = seg_lo(J->n, J->K, k + 1);
        Seg *s = &g[j];
        s->M = &M[j];
        s->x = J->bwt + lo;
        s->n = hi - lo;
        s->shaped = (int)((J->mask >> k) & 1);
        model_init(s->M, J->preset, s->n);
        uint8_t depth[256];
        memset(depth, 8, sizeof depth);
        /* CLAUDE 2026-12-18 (lane Q): the plain tree (depth 8) needs `ins` only for strong, or fast off the lean walk */
        if (!s->shaped && tree_from_depths(s->M, depth, J->preset == PJM_STRONG || (J->preset == PJM_FAST && !PJM_DEC_LEAN(PJM_FAST)), 0)) { free(M); J->rc[task] = -1; return; }
        s->c.lo = 0;
        s->c.hi = 0xFFFFFFFFu;
        s->c.in = J->in + J->start[k];
        s->c.lim = J->start[k + 1] - J->start[k];
        s->c.pos = 0;
        s->c.code = 0;
        for (int i = 0; i < 4; i++) s->c.code = s->c.code << 8 | s->c.in[s->c.pos++];
    }
    int rc = J->preset == PJM_STRONG ? dec_strong(J->S, g, (int)cnt)
             : J->preset == PJM_FAST ? dec_fast(J->S, g, (int)cnt)
             : J->preset == PJM_MIX  ? dec_mix(J->S, g, (int)cnt)
                                     : dec_lite(J->S, g, (int)cnt);
    /* the encoder ends each segment with the four bytes of lo: a correct segment is consumed exactly and lands
     * on them */
    for (size_t j = 0; j < cnt && !rc; j++)
        if (g[j].c.pos != g[j].c.lim || g[j].c.code != g[j].c.lo) rc = -1;
    J->rc[task] = rc;
    free(M);
}

/* CLAUDE 2026-12-17 (lane G): the decoder of version 2. Validates the header completely before decoding:
 * version bits, reserved bits, K == pjm_segments(n), the shaped mask, every segment length >= 4 and the lengths
 * adding up to the stream. threads > 1 gives the groups of segments to separate threads; the decoded bytes do
 * not depend on it. Memory: one Model per segment of a running group (PJM_LOCKSTEP per thread at most). */
/* CLAUDE 2026-12-24 (lane D1): the header checks of pjm_dec_t() (lane G's, unchanged), moved into dec_head() so that
 * pjm_dec_links() makes exactly the same ones: 1 for an empty block (valid iff the stream is the one empty-block
 * byte), 0 with J's preset, K, mask and segment starts set, -1 for a malformed header. */
static int dec_head(const unsigned char *in, size_t z, size_t n, DecJob *J) {
    if (!in || z < 1 || n > 0x7FFFFFFFu || (in[0] & 0x88) != 0x80) return -1;
    const int preset = in[0] & 3;
    const size_t K = (size_t)((in[0] >> 4) & 7) + 1;
    if (!n) return z == 1 && K == 1 && !(in[0] & 4) ? 1 : -1;
    if (K != pjm_segments(n)) return -1;
    const size_t hdr = K > 1 ? 2 + 4 * (K - 1) : 1;
    if (z < hdr + 4 * K) return -1;
    /* shaped flags: segment 0 in byte 0, segments 1..K-1 in byte 1 */
    const unsigned mask = ((in[0] >> 2) & 1u) | (K > 1 ? (unsigned)in[1] << 1 : 0u);
    if (mask >> K) return -1;
    J->in = in;
    J->n = n;
    J->K = K;
    J->mask = mask;
    J->preset = preset;
    size_t at = hdr;
    for (size_t k = 0; k + 1 < K; k++) {
        const size_t len = get32(in + 2 + 4 * k);
        if (len < 4 || len > z - at - 4) return -1; /* every segment, the last included, holds at least 4 bytes */
        J->start[k] = at;
        at += len;
    }
    J->start[K - 1] = at;
    J->start[K] = z;
    if (z - at < 4) return -1;
    return 0;
}
int pjm_dec_t(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads) {
    /* CLAUDE 2026-12-24 (lane D1): the header checks are dec_head()'s (moved, same order and verdicts) */
    if (n && !bwt) return -1;
    DecJob J;
    memset(&J, 0, sizeof J);
    const int h = dec_head(in, z, n, &J);
    if (h) return h > 0 ? 0 : -1;
    J.bwt = bwt;
    const size_t K = J.K;
    if (threads < 1) threads = 1;
    /* group size: PJM_LOCKSTEP segments per thread at one thread; with more threads, fewer per group so that
     * every thread gets one */
    size_t per = (K + (size_t)threads - 1) / (size_t)threads;
    if (per > PJM_LOCKSTEP) per = PJM_LOCKSTEP;
    if (per < 1) per = 1;
    J.per = per;
    const int groups = (int)((K + per - 1) / per);
    J.S = &PJM_TB; /* CLAUDE 2026-12-18 (lane Q): was a per-call allocation and tables_init() */
#ifndef PJM_NO_THREADS
    kolmo_par_for(threads, groups, dec_task, &J);
#else
    for (int t = 0; t < groups; t++) dec_task(&J, t, 0);
#endif
    for (int t = 0; t < groups; t++)
        if (J.rc[t]) return -1;
    return 0;
}
int pjm_dec(const unsigned char *in, size_t z, unsigned char *bwt, size_t n) {
    return pjm_dec_t(in, z, bwt, n, 1);
}
/* CLAUDE 2026-12-24 (lane D1): pjm_dec_links() (pjm.h; "THE DECODER THAT WRITES THE LINKS" at dec_put_run()). The
 * same checks as pjm_dec_t() (dec_head(), then per segment dec_task()'s set-up, the decoder, and the end test), the
 * segments one after another on this thread with ONE Model (as pjm_enc_t() does on one thread; model_init() sets
 * every field a segment reads), and the sink's row and counts carried from one segment to the next. */
int pjm_dec_links(const unsigned char *in, size_t z, size_t n, PjmLinks *K) {
    if (!K || (!K->map == !K->pk) || (K->pk && !K->chk) || (n && (K->primary < 1 || K->primary > n))) return -1;
    DecJob J;
    memset(&J, 0, sizeof J);
    memset(K->cnt, 0, sizeof K->cnt);
    memset(K->loc, 0, sizeof K->loc);
    const int h = dec_head(in, z, n, &J);
    /* CLAUDE 2026-12-24 (lane D1): an empty column (n = 0, h = 1): row 0 is the primary row and has no entry; compact
     * links still give every block its (zero) counts. Found by the ASan build of pjlinks.c (malloc not zeroed). */
    if (h > 0 && K->pk) memset(K->chk, 0, (size_t)K->nblk * 256 * sizeof *K->chk);
    if (h) return h > 0 ? 0 : -1;
    /* rows 0..n; the fast writers' room (links_event()): plain up to row n - 3 (+3 past it), compact up to row n */
    K->ev = K->pk ? (uint32_t)n + 1 : (n > 3 ? (uint32_t)n - 2 : 0);
    K->row = 0;
    K->nbdone = 1;
    if (K->pk) memset(K->chk, 0, 256 * sizeof *K->chk); /* block 0: nothing before row 0 */
    Model *M = malloc(sizeof *M);
    if (!M) return -1;
    int rc = 0;
    for (size_t k = 0; k < J.K && !rc; k++) {
        const size_t lo = seg_lo(n, J.K, k), hi = seg_lo(n, J.K, k + 1);
        SegL gl;
        memset(&gl, 0, sizeof gl);
        Seg *const gs = &gl.g;
        gs->M = M;
        gs->x = NULL; /* the decoder's runs go to the sink */
        gs->n = hi - lo;
        gs->shaped = (int)((J.mask >> k) & 1);
        model_init(M, J.preset, gs->n);
        uint8_t depth[256];
        memset(depth, 8, sizeof depth);
        /* the plain tree (depth 8) needs `ins` only for strong, or fast off the lean walk (as dec_task()) */
        if (!gs->shaped && tree_from_depths(M, depth, J.preset == PJM_STRONG || (J.preset == PJM_FAST && !PJM_DEC_LEAN(PJM_FAST)), 0)) { rc = -1; break; }
        gs->c.lo = 0;
        gs->c.hi = 0xFFFFFFFFu;
        gs->c.in = in + J.start[k];
        gs->c.lim = J.start[k + 1] - J.start[k];
        gs->c.pos = 0;
        gs->c.code = 0;
        for (int i = 0; i < 4; i++) gs->c.code = gs->c.code << 8 | gs->c.in[gs->c.pos++];
        gl.lcnt = K->pk ? K->loc : K->cnt;
        gl.lsink = K;
        links_seek(&gl, 0, K->row);
        const int compact = K->pk != NULL;
        rc = J.preset == PJM_STRONG ? (compact ? dec_strong_lc(&PJM_TB, &gl) : dec_strong_lp(&PJM_TB, &gl))
             : J.preset == PJM_FAST ? (compact ? dec_fast_lc(&PJM_TB, &gl) : dec_fast_lp(&PJM_TB, &gl))
             : J.preset == PJM_MIX  ? (compact ? dec_mix_lc(&PJM_TB, &gl) : dec_mix_lp(&PJM_TB, &gl))
                                    : (compact ? dec_lite_lc(&PJM_TB, &gl) : dec_lite_lp(&PJM_TB, &gl));
        /* the encoder ends each segment with the four bytes of lo (as dec_task()) */
        if (!rc && (gs->c.pos != gs->c.lim || gs->c.code != gs->c.lo)) rc = -1;
        K->row = gl.lrow0 + (uint32_t)gs->at;
    }
    free(M);
    if (rc) return -1;
    if (K->pk) {
        /* the last block's counts join the totals; the blocks after the last row written (the extra row n + 1, a
         * primary row n) get the totals */
        for (int c = 0; c < 256; c++) { K->cnt[c] += K->loc[c]; K->loc[c] = 0; }
        for (uint32_t b = K->nbdone; b < K->nblk; b++) memcpy(K->chk + (size_t)b * 256, K->cnt, sizeof K->cnt);
        K->nbdone = K->nblk;
    }
    return 0;
}

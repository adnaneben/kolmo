/* Shared by gen_vectors.c and conform.c: the fixed vector set (COMPAT_SPEC.md 7.1) and the rules the spec states
   for the default aux-index interval. Apache-2.0, Kolmo contributors. */
#ifndef KOLMO_TESTS_INDEP_VECTORS_COMMON_H
#define KOLMO_TESTS_INDEP_VECTORS_COMMON_H
#include "indep.h"

static const char *const VEC_INPUTS[] = {
    "zero:0", "zero:1", "random:1:1", "random:2:2", "equal:2:65", "ramp:3", "random:7:3", "period:15:3", "period:16:3",
    "period:17:3", "random:28:4", "random:29:5", "text:64:2", "alpha:256:1", "text:159:3", "text:160:3", "equal:1000:0",
    "period:1000:1", "random:2047:21", "random:2048:22", "zero:4096", "skew:5000:3", "runs:20000:4", "period:65536:7",
    "text:65535:5", "text:65536:6", "text:65537:7", "random:65536:8", "binary:100000:9", "lzp:200000:10",
    "text:262143:11", "text:262144:12", "random:262144:13", "alpha:300000:15", "binary:1048576:14", "runs:1048577:16",
    "zero:2097152", "period:3000000:2", "skew:3000000:20", "text:4194304:17", "text:8388608:18", "lzp:9437184:19",
};
#define VEC_NINPUTS ((int)(sizeof(VEC_INPUTS) / sizeof(VEC_INPUTS[0])))

/* LZP parameter pairs (hash bits, minimum match) of the vectors: codec 18's default, codec 5's, two extremes */
static const int VEC_LZP[][2] = {{17, 96}, {15, 72}, {12, 16}, {20, 255}};
#define VEC_NLZP 4

/* Codec 18 parameter sets of the vectors: {lzp_hash, lzp_min, coder, index_log2, min_block, static_pct} */
static const indep_bwt_params VEC_C18[] = {
    {17, 96, 2, 0, 4 << 20, 0},   /* KOLMO_BWT_DEFAULTS: what codec 18 writes */
    {17, 96, 1, 0, 4 << 20, 0},   /* static QLFC */
    {0, 0, 2, 0, 0, 0},           /* no LZP, the default QLFC split */
    {15, 72, 2, 5, 1 << 20, 0},   /* explicit index interval 2^5, 1 MiB coder blocks */
    {17, 96, 2, 0, 4 << 20, 1},   /* static fallback when adaptive gains < 1% */
};
#define VEC_NC18 5

/* The default aux-index interval of codec 18 for a BWT input of lz bytes (COMPAT_SPEC 2.3). */
static inline int vec_rlog18(int lz, int index_log2) {
    int rlog;
    if (index_log2 > 0) rlog = index_log2;
    else {
        long q = lz / 8, p = 1; while (p * 2 <= q) p *= 2;              /* largest power of two <= lz / 8 (1 if none) */
        rlog = 0; while ((2L << rlog) <= p) rlog++;
        if (rlog < 1) rlog = 1;
    }
    while (rlog < 30 && (((long)lz - 1) >> rlog) > 255) rlog++;
    return rlog;
}
/* The aux-index interval of codec 5 (libbsc's rule): the largest power of two <= n / 8, or 1. */
static inline int vec_r5(int n) { long q = n / 8, p = 1; while (p * 2 <= q) p *= 2; return (int)p; }
#endif

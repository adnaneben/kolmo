/* SPDX-License-Identifier: Apache-2.0
 * Research encoder derived from Kolmo KRANS, copyright 2026 Adnane Aqartit
 * and contributors. generate.py extracts stock normalization and estimation. */
#include "krans.h"
#include <string.h>
#include "prefix.inc"

_Static_assert(sizeof(size_t) >= 8 && KR_N == 8, "64-bit eight-lane prototype");

/* Read transforms directly from immutable bytes, in either direction. */
static inline unsigned sym(const uint8_t *p, size_t i, unsigned lag) {
    unsigned pred = 0;
    if (lag == 1 && i) pred = p[i-1];
    if (lag == 3 && i >= 3) pred = (p[i-1] + p[i-2] + p[i-3] + 1) / 3;
    return (uint8_t)(p[i] - pred);
}

/* The first pass measures lane lengths. In the second pass cursors start
 * at their exact ends and decrease to the prefix sums in start[]. */
static inline void pass(const uint8_t *in, size_t n, unsigned lag,
                        const uint32_t *f, const uint32_t *c0, const uint64_t *rcp,
                        uint32_t x[KR_N], size_t cursor[KR_N], uint8_t *out) {
    for (unsigned k = 0; k < KR_N; k++) x[k] = KR_L;
#define STEP(i,k) do {                                                         \
        unsigned s = sym(in, (i), lag);                                        \
        uint32_t v = x[k], fs = f[s];                                         \
        if (v >= ((KR_L >> KR_PB) << 16) * fs) {                               \
            if (out) {                                                         \
                cursor[k] -= 2;                                                \
                out[cursor[k]] = (uint8_t)(v >> 8);                            \
                out[cursor[k]+1] = (uint8_t)v;                                 \
            } else cursor[k] += 2;                                             \
            v >>= 16;                                                          \
        }                                                                      \
        uint32_t q = (uint32_t)(((uint64_t)v * rcp[s]) >> 44);                 \
        x[k] = (q << KR_PB) + (v - q * fs) + c0[s];                           \
    } while (0)
    while (n % KR_N) {
        --n;
        unsigned k = n % KR_N;
        STEP(n,k);
    }
    while (n) {
        n -= KR_N;
        STEP(n+7,7); STEP(n+6,6); STEP(n+5,5); STEP(n+4,4);
        STEP(n+3,3); STEP(n+2,2); STEP(n+1,1); STEP(n,0);
    }
#undef STEP
}

/* Within one address space, disjoint ranges with actual advertised sizes.
 * No pointer subtraction between objects and no unchecked end addition. */
static int overlap(const uint8_t *in, size_t n, uint8_t *dst, size_t cap) {
    uintptr_t a = (uintptr_t)in, b = (uintptr_t)dst;
    return a > b ? a-b < cap : b-a < n;
}

/* Private physical cap may be tighter than stock bound. SIZE_MAX means a
 * valid encoding exists but did not fit. A zero is a refusal. */
size_t kg_tight(const uint8_t *in, size_t n, uint8_t *dst, size_t cap, size_t limit, unsigned lag) {
    if (!in || !dst || !n || n > UINT32_MAX || overlap(in,n,dst,cap) ||
        (lag != 0 && lag != 1 && lag != 3)) return 0;
    uint8_t out[1 + 256*2 + 4*KR_N + 5*(KR_N-1)];
#include "model.inc"
    size_t len[KR_N] = {0}, end[KR_N];
    uint32_t x[KR_N];
    pass(in,n,lag,f,c0,rcp,x,len,NULL);
    size_t need = o + 4*KR_N + 5*(KR_N-1);
    for (unsigned k = 0; k < KR_N; k++) {
        need += len[k];
        for (unsigned shift = 0; shift < 32; shift += 8)
            out[o++] = (uint8_t)(x[k] >> shift);
    }
    if (need > kolmo_krans_bound(n)) return 0;
    for (unsigned k = 0; k < KR_N-1; k++) o += kr_put_uv(out+o,(uint32_t)len[k]);
    size_t z = o;
    for (unsigned k = 0; k < KR_N; k++) end[k] = (z += len[k]);
    if (z > cap) return SIZE_MAX;
    memcpy(dst,out,o);
    pass(in,n,lag,f,c0,rcp,x,end,dst);
    return z;
}

size_t kp_limit(const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t limit) {
    if (n > UINT32_MAX || cap < kolmo_krans_bound(n)) return 0;
    size_t z = kg_tight(in,n,out,cap,limit,0);
    return z == SIZE_MAX ? 0 : z;
}

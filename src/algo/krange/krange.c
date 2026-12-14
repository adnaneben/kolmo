/* Kolmo KRange. Original scalar implementation of binary arithmetic coding.
 * SPDX-License-Identifier: Apache-2.0 */
#include "krange.h"
#include <string.h>

#define KR_HALF UINT32_C(0x80000000)
#define KR_QTR  UINT32_C(0x40000000)

typedef struct {
    uint32_t lo, hi;
    uint16_t count[256][2];
} kr_interval;

/* Model a byte MSB first. Each nonempty path starts at node 1.
 * One pseudocount per branch, with deterministic ageing at 8192 samples.
 * Before a split the interval spans at least one quarter of the domain. */
static uint32_t kr_cut(const kr_interval *r, unsigned node) {
    const uint16_t *p = r->count[node];
    uint64_t span = (uint64_t)r->hi - r->lo + 1;
    return r->lo + (uint32_t)(span * (1u + p[0]) / (2u + p[0] + p[1]));
}

static void kr_take(kr_interval *r, unsigned node, unsigned bit, uint32_t cut) {
    uint16_t *p = r->count[node];
    if (bit) r->lo = cut;
    else r->hi = cut - 1;
    ++p[bit];
    if (p[0] + p[1] == 8192) {
        p[0] >>= 1;
        p[1] >>= 1;
    }
}

/* Equal leading bits can be emitted. In the middle half, delete the
 * second bit now and restore it as the complement of the next leading bit. */
static uint32_t kr_step(const kr_interval *r) {
    if (!((r->hi ^ r->lo) & KR_HALF)) return r->lo & KR_HALF;
    if ((r->lo & KR_QTR) && !(r->hi & KR_QTR)) return KR_QTR;
    return UINT32_MAX;
}

static void kr_shift(kr_interval *r, uint32_t base) {
    r->lo = (r->lo - base) << 1;
    r->hi = ((r->hi - base) << 1) | 1u;
}

typedef struct {
    uint8_t *data;
    size_t cap, used, pending;
    unsigned bits, partial;
} kr_writer;

/* Accumulate in registers, with one store and bound check per complete
 * byte. Long E3 deferrals become a repeated byte pattern. */
static int kr_put(kr_writer *w, unsigned bit) {
    w->partial = (w->partial << 1) | bit;
    if (++w->bits == 8) {
        if (w->used == w->cap) return -1;
        w->data[w->used++] = (uint8_t)w->partial;
        w->bits = w->partial = 0;
    }
    return 0;
}

static int kr_emit(kr_writer *w, unsigned bit) {
    if (kr_put(w, bit)) return -1;
    while (w->pending) {
        if (w->pending >= 8 && !w->bits) {
            size_t bytes = w->pending / 8;
            if (bytes > w->cap - w->used) return -1;
            memset(w->data + w->used, bit ? 0 : 255, bytes);
            w->used += bytes;
            w->pending %= 8;
        } else {
            if (kr_put(w, bit ^ 1u)) return -1;
            --w->pending;
        }
    }
    return 0;
}

int krange_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *written) {
    if (!written) return -1;
    *written = 0;
    if (!n) return 0;
    if (!src || !dst || cap < 4) return -1;
    kr_interval r = { .hi = UINT32_MAX };
    kr_writer w = { .data = dst, .cap = cap };
    for (size_t i = 0; i < n; ++i) {
        unsigned node = 1;
        for (int j = 7; j >= 0; --j) {
            unsigned bit = (src[i] >> j) & 1u;
            kr_take(&r, node, bit, kr_cut(&r, node));
            node = node * 2 + bit;
            uint32_t base;
            while ((base = kr_step(&r)) != UINT32_MAX) {
                if (base == KR_QTR) {
                    if (w.pending == SIZE_MAX) return -1;
                    ++w.pending;
                } else if (kr_emit(&w, base >> 31)) return -1;
                kr_shift(&r, base);
            }
        }
    }
    /* Terminate with the full lower endpoint. The decoder reads exactly
     * 32 initial bits plus one per shift, never implicit zero extension. */
    for (int j = 31; j >= 0; --j)
        if (kr_emit(&w, (r.lo >> j) & 1u)) return -1;
    if (w.bits) {
        if (w.used == cap) return -1;
        dst[w.used++] = (uint8_t)(w.partial << (8 - w.bits));
    }
    *written = w.used;
    return 0;
}

int krange_decode(const uint8_t *src, size_t len, uint8_t *dst, size_t n) {
    if (!n) return len ? -1 : 0;
    if (!src || !dst || len < 4) return -1;
    kr_interval r = { .hi = UINT32_MAX };
    uint32_t code = 0;
    for (unsigned k = 0; k < 4; ++k) code = (code << 8) | src[k];
    size_t pos = 4;
    unsigned left = 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned node = 1;
        while (node < 256) {
            uint32_t cut = kr_cut(&r, node);
            unsigned bit = code >= cut;
            kr_take(&r, node, bit, cut);
            node = node * 2 + bit;
            uint32_t base;
            while ((base = kr_step(&r)) != UINT32_MAX) {
                if (!left) {
                    if (pos == len) return -1;
                    ++pos;
                    left = 8;
                }
                code = ((code - base) << 1) | ((src[pos - 1] >> --left) & 1u);
                kr_shift(&r, base);
            }
        }
        dst[i] = (uint8_t)(node - 256);
    }
    if (code != r.lo || pos != len || (src[pos - 1] & ((1u << left) - 1u))) return -1;
    return 0;
}

/* Independent static byte rANS candidate, 12-bit frequency precision.
 * Stream: alphabet size minus 1, strictly increasing symbols (bitmap if
 * more than 32), frequencies as minimal unsigned base-128 integers except
 * the last (inferred), then a big-endian u32 state and renormalization
 * bytes. One-symbol streams stop after the symbol. No host-endian loads.
 * The caller authenticates the declared size and checks the decoded block.
 */
enum { KR_SCALE = 12, KR_TOTAL = 1 << KR_SCALE, KR_MIN = 1 << 23 };

typedef struct {
    uint16_t start, freq;
} kr_slot;

int krans_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *written) {
    if (!written) return -1;
    *written = 0;
    if (!n) return 0;
    if (!src || !dst || n > UINT32_MAX || cap < 2) return -1;
    uint32_t hist[256] = {0};
    unsigned k = 0;
    for (size_t i = 0; i < n; ++i) ++hist[src[i]];
    for (unsigned c = 0; c < 256; ++c) k += hist[c] != 0;
    dst[0] = (uint8_t)(k - 1);
    if (k == 1) {
        dst[1] = src[0];
        *written = 2;
        return 0;
    }

    size_t h = 1 + (k > 32 ? 32 : k);
    if (cap < h + 4) return -1;
    if (k > 32) memset(dst + 1, 0, 32);
    kr_slot model[256];
    uint32_t seen = 0;
    unsigned sum = 0, left = k;
    for (unsigned c = 0; c < 256; ++c) {
        if (!hist[c]) continue;
        if (k > 32) dst[1 + c/8] |= (uint8_t)(1u << (c%8));
        else dst[1 + k - left] = (uint8_t)c;
        --left;
        /* Round cumulative mass, reserving one slot per remaining symbol.
         * Even a very rare symbol always has positive frequency. */
        seen += hist[c];
        unsigned next = (unsigned)(((uint64_t)seen * KR_TOTAL + n/2) / n);
        if (next <= sum) next = sum + 1;
        if (next > KR_TOTAL - left) next = KR_TOTAL - left;
        unsigned f = next - sum;
        model[c] = (kr_slot){(uint16_t)sum, (uint16_t)f};
        sum = next;
        if (left) {
            if (cap-h < 5u + (f >= 128)) return -1;
            if (f >= 128) {
                dst[h++] = (uint8_t)(128u | (f & 127u));
                f >>= 7;
            }
            dst[h++] = (uint8_t)f;
        }
    }

    /* Reverse traversal allows the decoder to consume bytes forward.
     * x in [2^23,2^31), f>=1 implies at most two spills per input. */
    uint32_t x = KR_MIN;
    size_t p = cap;
    for (size_t i = n; i; --i) {
        kr_slot v = model[src[i-1]];
        uint32_t limit = (uint32_t)v.freq * ((KR_MIN >> KR_SCALE) * 256u);
        while (x >= limit) {
            if (p == h + 4) return -1;
            dst[--p] = (uint8_t)x;
            x >>= 8;
        }
        uint32_t q = x / v.freq;
        x = (q << KR_SCALE) + (x - q * v.freq) + v.start;
    }
    for (unsigned i = 0; i < 4; ++i) dst[h++] = (uint8_t)(x >> (24 - 8*i));
    memmove(dst + h, dst + p, cap - p);
    *written = h + (cap - p);
    return 0;
}

int krans_decode(const uint8_t *src, size_t len, uint8_t *dst, size_t n) {
    if (!n) return len ? -1 : 0;
    if (!src || !dst || n > UINT32_MAX || len < 2) return -1;
    unsigned k = 1u + src[0];
    if (k > n) return -1;
    if (k == 1) {
        if (len != 2) return -1;
        memset(dst, src[1], n);
        return 0;
    }
    size_t p = 1 + (k > 32 ? 32 : k);
    if (len < p + 4) return -1;
    uint8_t table[KR_TOTAL];
    kr_slot model[256];
    unsigned sum = 0, count = 0, sym = 0;
    for (unsigned i = 0; i < (k > 32 ? 256u : k); ++i) {
        if (k > 32) {
            if (!(src[1 + i/8] & (1u << (i%8)))) continue;
            sym = i;
        } else {
            if (i && src[1+i] <= sym) return -1;
            sym = src[1+i];
        }
        if (++count > k) return -1;
        unsigned f = KR_TOTAL - sum;
        if (count < k) {
            if (p == len) return -1;
            f = src[p++];
            if (f >= 128) {
                if (p == len || !src[p] || src[p] > 31) return -1;
                f = (f & 127u) + 128u * src[p++];
            }
            if (!f || f > KR_TOTAL - sum - (k - count)) return -1;
        }
        model[sym] = (kr_slot){(uint16_t)sum, (uint16_t)f};
        memset(table + sum, sym, f);
        sum += f;
    }
    if (count != k || len - p < 4) return -1;
    uint32_t x = 0;
    for (unsigned i = 0; i < 4; ++i) x = (x << 8) | src[p++];
    if (x < KR_MIN || x >= 256u * KR_MIN) return -1;
    for (size_t i = 0; i < n; ++i) {
        unsigned slot = x & (KR_TOTAL - 1);
        uint8_t c = table[slot];
        kr_slot v = model[c];
        dst[i] = c;
        x = (x >> KR_SCALE) * v.freq + (slot - v.start);
        while (x < KR_MIN) {
            if (p == len) return -1;
            x = (x << 8) | src[p++];
        }
    }
    return x == KR_MIN && p == len ? 0 : -1;
}

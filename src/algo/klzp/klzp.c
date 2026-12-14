/* Kolmo native prediction prototype. Apache-2.0.
 * Groups of 1..8 tokens: flag byte (low bit first), then one byte per
 * token. A zero flag is a literal. A set flag predicts 4..259 bytes
 * from the last position in the same context bucket, with overlap.
 * Hash collisions are legal predictions. No input alignment assumed. */
#include "klzp.h"
#include <stdlib.h>
#include <string.h>

#if !defined(KLZP_NO_SIMD) && !defined(NO_ASM)
# if defined(__aarch64__) && defined(__ARM_NEON)
#  include <arm_neon.h>
#  define KLZP_NEON 1
# elif defined(__SSE2__)
#  include <emmintrin.h>
#  define KLZP_SSE2 1
# endif
#endif

enum { KLZP_BUCKETS = 16384, KLZP_SMALL = 2048 };
typedef struct {
    uint8_t *mem;
    unsigned mask, width;
} klzp_context;

/* No useful match before offset 5. Tiny blocks need only an exact sparse
 * map from the original hash to offsets. At most half of its slots can be
 * occupied. Larger blocks use direct indexing and the narrowest offset
 * that can represent n-1. */
static size_t klzp_space(size_t n, klzp_context *c)
{
    c->mask = 0;
    c->width = 0;
    if (n <= 8) return 0;
    if (n <= KLZP_SMALL) {
        unsigned slots = 32;
        while (slots < 2*n) slots *= 2;
        c->mask = slots - 1;
        return slots * sizeof(uint32_t);
    }
    c->width = n-1 <= UINT16_MAX ? 2 : n-1 <= UINT32_MAX ? 4 : sizeof(size_t);
    return KLZP_BUCKETS * c->width;
}

size_t klzp_bytes(size_t n)
{
    klzp_context c;
    return klzp_space(n, &c);
}

static int klzp_init(klzp_context *c, size_t n, void *work, size_t bytes)
{
    size_t need = klzp_space(n, c);
    if (need && (!work || ((uintptr_t)work & 7u) || bytes < need)) return -1;
    if (need) memset(work, 0, need);
    c->mem = work;
    return 0;
}

static unsigned klzp_key(const uint8_t *data, size_t i)
{
    uint32_t x = (uint32_t)data[i-4] << 24 | (uint32_t)data[i-3] << 16 |
                 (uint32_t)data[i-2] << 8 | data[i-1];
    x ^= x >> 13;
    return (x * UINT32_C(0x9e3779b1)) >> 18;
}

/* A prediction only needs the previous offset. Install the new one at
 * lookup time. For the compact map each key has at most ceil(16384/slots)
 * distinct colliding keys at its home slot. memcpy accepts byte arenas. */
static inline size_t klzp_replace(const klzp_context *c, unsigned key, size_t pos)
{
    if (c->mask) {
        unsigned index = key & c->mask;
        uint32_t prev;
        for (;;) {
            memcpy(&prev, c->mem + 4*index, 4);
            if (!prev || (prev >> 16) == key) break;
            index = (index + 1) & c->mask;
        }
        uint32_t entry = ((uint32_t)key << 16) | (uint32_t)pos;
        memcpy(c->mem + 4*index, &entry, 4);
        return prev & UINT16_MAX;
    }
    if (!c->width) return 0;
    uint8_t *slot = c->mem + key*c->width;
    if (c->width == 2) {
        uint16_t v, p = (uint16_t)pos;
        memcpy(&v, slot, 2);
        memcpy(slot, &p, 2);
        return v;
    }
    if (c->width == 4) {
        uint32_t v, p = (uint32_t)pos;
        memcpy(&v, slot, 4);
        memcpy(slot, &p, 4);
        return v;
    }
    size_t v;
    memcpy(&v, slot, sizeof v);
    memcpy(slot, &pos, sizeof pos);
    return v;
}

static inline size_t klzp_predict(const klzp_context *c, const uint8_t *data, size_t pos)
{
    return pos < 4 ? 0 : klzp_replace(c, klzp_key(data, pos), pos);
}

static inline size_t klzp_match(const uint8_t *a, const uint8_t *b, size_t limit)
{
    /* Both inputs point into the original block. Short mismatches need
     * just one fixed-width equality test, and every load stays in range. */
    if (limit < 4 || memcmp(a, b, 4)) return 0;
    size_t i = 4;
#if defined(KLZP_NEON)
    for (; limit-i >= 16; i += 16) {
        uint8x16_t diff = veorq_u8(vld1q_u8(a+i), vld1q_u8(b+i));
        if (vmaxvq_u8(diff)) break;
    }
#elif defined(KLZP_SSE2)
    for (; limit-i >= 16; i += 16) {
        __m128i x, y;
        memcpy(&x, a+i, 16);
        memcpy(&y, b+i, 16);
        unsigned eq = (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(x,y));
        if (eq != 65535u) break;
    }
#endif
    while (limit-i >= 8 && !memcmp(a+i, b+i, 8)) i += 8;
    while (i < limit && a[i] == b[i]) ++i;
    return i;
}

static inline void klzp_expand(uint8_t *dst, size_t pos, size_t ref, size_t run)
{
    size_t distance = pos - ref;
    if (distance == 1) { memset(dst+pos, dst[ref], run); return; }
    /* Copy only already available, disjoint portions. The source span
     * doubles once a complete period has been reconstructed. */
    while (run > distance) {
        memcpy(dst+pos, dst+ref, distance);
        run -= distance;
        pos += distance;
        distance *= 2;
    }
    memcpy(dst+pos, dst+ref, run);
}

int klzp_encode_work(const uint8_t *src, size_t n, uint8_t *dst, size_t cap,
                     size_t *written, void *work, size_t bytes)
{
    if (!written) return -1;
    *written = 0;
    if (!n) return 0;
    klzp_context c;
    if (!src || !dst || klzp_init(&c, n, work, bytes)) return -1;
    size_t pos = 0, used = 0;
    while (pos < n) {
        if (used == cap) return -1;
        size_t flag = used++;
        dst[flag] = 0;
        for (unsigned bit = 0; bit < 8 && pos < n; ++bit) {
            if (used == cap) return -1;
            size_t ref = klzp_predict(&c, src, pos);
            size_t limit = n-pos < 259 ? n-pos : 259;
            size_t run = ref ? klzp_match(src+ref, src+pos, limit) : 0;
            if (run) {
                dst[flag] |= (uint8_t)(1u << bit);
                dst[used++] = (uint8_t)(run - 4);
                for (size_t j = 1; j < run; ++j) klzp_predict(&c, src, pos+j);
                pos += run;
            } else {
                dst[used++] = src[pos++];
            }
        }
    }
    *written = used;
    return 0;
}

int klzp_decode_work(const uint8_t *src, size_t len, uint8_t *dst, size_t n,
                     void *work, size_t bytes)
{
    if (!n) return len ? -1 : 0;
    klzp_context c;
    if (!src || !dst || len < 2 || klzp_init(&c, n, work, bytes)) return -1;
    size_t pos = 0, used = 0;
    while (pos < n) {
        if (used == len) return -1;
        unsigned flags = src[used++];
        for (unsigned bit = 0; bit < 8 && pos < n; ++bit) {
            if (used == len) return -1;
            unsigned token = src[used++];
            size_t ref = klzp_predict(&c, dst, pos);
            if (flags & 1u) {
                size_t run = token + 4u;
                if (!ref || run > n-pos) return -1;
                klzp_expand(dst, pos, ref, run);
                for (size_t j = 1; j < run; ++j) klzp_predict(&c, dst, pos+j);
                pos += run;
            } else {
                dst[pos++] = (uint8_t)token;
            }
            flags >>= 1;
        }
        if (flags) return -1;
    }
    return used == len ? 0 : -1;
}

int klzp_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *written)
{
    size_t bytes = klzp_bytes(n);
    void *work = bytes ? malloc(bytes) : NULL;
    int rc = klzp_encode_work(src,n,dst,cap,written,work,bytes);
    free(work);
    return rc;
}

int klzp_decode(const uint8_t *src, size_t len, uint8_t *dst, size_t n)
{
    size_t bytes = klzp_bytes(n);
    void *work = bytes ? malloc(bytes) : NULL;
    int rc = klzp_decode_work(src,len,dst,n,work,bytes);
    free(work);
    return rc;
}

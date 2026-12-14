/* Kolmo experimental quantized local frequency transform. Apache-2.0.
 * After the first rank, zero denotes a run extension. The model switches
 * to the pair code after evidence that pairs outnumber longer runs.
 * Ordinary  r>=2: rank 0 ULEB(r-2)
 * Pair mode r=2: rank 0          r>=3: rank 0 0 ULEB(r-3)
 * The token after a pair cannot be zero unless it extends the same run.
 * Max expansion is still floor(n/2), attained by ordinary pairs. */
#include "kqlfc.h"
#include <string.h>

typedef struct {
    uint8_t order[256], heat[256];
    /* first[b] = 1 + count of tail symbols with heat band above b. */
    uint16_t first[9];
    uint8_t clock, pairs;
} kq_model;

static void kq_init(kq_model *m) {
    memset(m, 0, sizeof(*m));
    for (unsigned i = 0; i < 256; ++i) m->order[i] = (uint8_t)i;
    for (unsigned b = 0; b < 9; ++b) m->first[b] = 1;
}

static unsigned kq_band(unsigned h) {
    unsigned b = 0;
    while (h) { ++b; h >>= 1; }
    return b;
}

static void kq_note(kq_model *m, unsigned i, size_t run) {
    if (run == 2 && m->pairs < 6) ++m->pairs;
    else if (run > 2 && m->pairs) --m->pairs;
    if (++m->clock == 128) {
        for (unsigned k = 0; k < 256; ++k) m->heat[k] >>= 1;
        /* Positive bands fall by one, preserving a sorted tail. */
        for (unsigned b = 0; b < 8; ++b) m->first[b] = m->first[b+1];
        m->clock = 0;
    }
    uint8_t x = m->order[i];
    unsigned old = kq_band(m->heat[x]);
    unsigned h = m->heat[x] + (run > 8 ? 8u : (unsigned)run);
    m->heat[x] = (uint8_t)(h > 255 ? 255 : h);
    if (!i) return;
    uint8_t prev = m->order[0];
    unsigned band = kq_band(m->heat[prev]);
    /* Exchange x for prev in the band counts. Insert prev ahead of ties.
     * No per-symbol rank repair is needed when shifting the tail. */
    for (unsigned b = old; b < band; ++b) ++m->first[b];
    for (unsigned b = band; b < old; ++b) --m->first[b];
    unsigned j = m->first[band];
    if (i > j) memmove(m->order + j + 1, m->order + j, i - j);
    else if (i < j) memmove(m->order + i, m->order + i + 1, j - i);
    m->order[j] = prev;
    m->order[0] = x;
}

int kqlfc_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *written) {
    if (!written) return -1;
    *written = 0;
    if (n && (!src || !dst)) return -1;
    kq_model m;
    kq_init(&m);
    size_t p = 0, q = 0;
    while (p < n) {
        uint8_t x = src[p];
        size_t start = p++;
        while (p < n && src[p] == x) ++p;
        size_t run = p - start;
        if (q == cap) return -1;
        /* order is a permutation. Later runs never repeat order[0]. */
        const uint8_t *pos = m.order[1] == x ? m.order + 1 :
                             (const uint8_t *)memchr(m.order, x, sizeof m.order);
        unsigned rank = (unsigned)(pos - m.order);
        dst[q++] = (uint8_t)rank;
        if (run > 1) {
            if (q == cap) return -1;
            dst[q++] = 0;
            unsigned pair = m.pairs >= 3;
            if (!pair || run > 2) {
                if (pair) {
                    if (q == cap) return -1;
                    dst[q++] = 0;
                }
                size_t v = run - 2 - pair;
                do {
                    if (q == cap) return -1;
                    uint8_t digit = (uint8_t)(v & 127);
                    v >>= 7;
                    dst[q++] = (uint8_t)(digit | (v ? 128 : 0));
                } while (v);
            }
        }
        kq_note(&m, rank, run);
    }
    *written = q;
    return 0;
}

int kqlfc_decode(const uint8_t *src, size_t len, uint8_t *dst, size_t n) {
    if ((len && !src) || (n && !dst)) return -1;
    kq_model m;
    kq_init(&m);
    size_t p = 0, q = 0;
    while (p < len) {
        uint8_t rank = src[p++];
        if (q == n || (q && !rank)) return -1;
        uint8_t x = m.order[rank];
        size_t run = 1;
        if (p < len && !src[p]) {
            ++p;
            if (n - q < 2) return -1;
            run = 2;
            unsigned pair = m.pairs >= 3;
            if (!pair || (p < len && !src[p])) {
                if (pair) {
                    if (n - q < 3) return -1;
                    ++p;
                    ++run;
                }
                size_t weight = 1;
                for (;;) {
                    if (p == len) return -1;
                    uint8_t token = src[p++], value = token & 127;
                    if (value > (n - q - run) / weight) return -1;
                    run += value * weight;
                    if (!(token & 128)) {
                        if (!value && weight != 1) return -1;
                        break;
                    }
                    if (weight > (n - q - run) / 128) return -1;
                    weight *= 128;
                }
            }
        }
        if (run == 1) dst[q] = x;
        else memset(dst + q, x, run);
        q += run;
        kq_note(&m, rank, run);
    }
    return q == n ? 0 : -1;
}

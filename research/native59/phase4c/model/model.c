/* SPDX-License-Identifier: Apache-2.0
 * M4C1. Independent serial research codec, from arithmetic interval
 * subdivision, recursive count estimates and online logistic regression.
 * No embedded probability/state tables, production or vendor dependencies.
 */
#include "model.h"
#include <stdlib.h>
#include <string.h>

enum { CHAIN = 6, MODELS = 10, SIGNALS = MODELS + 1, ROWS = 256 };
typedef struct {
    uint16_t tag;
    uint8_t count[15][2];       /* prefix tree for one nibble */
} Page;
typedef struct {
    int16_t weight[ROWS][SIGNALS];
    uint16_t power[256];        /* 32 log2(1 + 4 count) */
    uint16_t tail[513];         /* 65536 / (1 + 2^(index / 32)) */
} Learner;

static size_t slots(size_t n) {
    size_t s = 1024;
    while (s < 131072 && s * 4 < n) s *= 2;
    return s;
}

static size_t scratch(size_t s, unsigned variant) {
    if (variant == M4_BACKOFF) return CHAIN * s * sizeof(Page);
    return MODELS * s * sizeof(Page) + 4 * s * sizeof(uint32_t) + sizeof(Learner);
}

size_t m4_bound(size_t n) { return n > M4_MAX ? 0 : M4_HEADER + n; }

size_t m4_encode_heap(size_t n) {
    if (n > M4_MAX) return SIZE_MAX;
    return n <= 4 ? 0 : scratch(slots(n), M4_MIX);
}

size_t m4_decode_heap(size_t n) { return m4_encode_heap(n); }

static void put32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(x >> (8 * i));
}

static uint32_t get32(const uint8_t *p) {
    uint32_t x = 0;
    for (unsigned i = 0; i < 4; ++i) x |= (uint32_t)p[i] << (8 * i);
    return x;
}

static uint32_t crc(uint32_t x, const uint8_t *p, size_t n) {
    while (n--) {
        x ^= *p++;
        for (unsigned j = 0; j < 8; ++j)
            x = (x >> 1) ^ ((0u - (x & 1u)) & UINT32_C(0x82f63b78));
    }
    return x;
}

static uint32_t frame_crc(const uint8_t *f, size_t z) {
    return ~crc(crc(UINT32_MAX, f, 12), f + M4_HEADER, z - M4_HEADER);
}

static unsigned category(unsigned x) {
    if ((x | 32) >= 'a' && (x | 32) <= 'z') return 1 + (x < 'a');
    if (x >= '0' && x <= '9') return 3;
    if (x <= ' ') return x == ' ' ? 4 : x == '\n' ? 5 : 6 + (x == 0);
    return 8 + (x >> 5);
}

static uint32_t scatter(uint32_t x) {
    x ^= x >> 16;
    x *= UINT32_C(2306867209);
    x ^= x >> 13;
    return x;
}

/* Generate both directions of the link in integer arithmetic. 66971 is
 * round(65536 * 2^(1/32)). Ratios increase up to about 65536 in Q16. */
static void train_start(Learner *l) {
    uint64_t ratio = 65536;
    unsigned next = 0;
    for (unsigned d = 0; d <= 512; ++d) {
        while (next <= 255 && (1 + 4 * next) * UINT64_C(65536) <= ratio)
            l->power[next++] = (uint16_t)d;
        uint64_t denom = ratio + 65536;
        l->tail[d] = (uint16_t)(((UINT64_C(1) << 32) + denom / 2) / denom);
        ratio = (ratio * 66971 + 32768) >> 16;
    }
    for (unsigned i = 0; i < 128; ++i) {
        for (unsigned j = 0; j < CHAIN; ++j) l->weight[i][j] = 504;
        for (unsigned j = CHAIN; j < MODELS; ++j) l->weight[i][j] = 160;
        l->weight[i][MODELS] = 896;
    }
}

static unsigned estimate(const Learner *l, const int16_t *a, const int16_t *b,
                         const int *feature) {
    int dot = 0;
    for (unsigned j = 0; j < SIGNALS; ++j)
        dot += (a[j] + b[j]) * feature[j];
    int d = dot / 4096;
    if (d < -512) return 1;
    if (d > 512) return 65535;
    return d <= 0 ? l->tail[-d] : 65536u - l->tail[d];
}

static int16_t adjusted(int w, int delta) {
    w += delta;
    return (int16_t)(w < -8192 ? -8192 : w > 8192 ? 8192 : w);
}

static void learn(int16_t *a, int16_t *b, const int *feature, int error) {
    for (unsigned j = 0; j < SIGNALS; ++j) {
        int step = feature[j] * error;
        a[j] = adjusted(a[j], step / 262144);
        b[j] = adjusted(b[j], step / 524288);
    }
}

static void observe(uint8_t *pair, unsigned bit) {
    if (pair[bit] == 255) {
        pair[bit] = 128;
        pair[!bit] = (uint8_t)((pair[!bit] + 1) / 2);
    } else {
        ++pair[bit];
    }
}

/* codec input and output are deliberately disjoint. For decoding the
 * context source is the already-reconstructed raw prefix, never lookahead. */
static size_t stream(const uint8_t *in, uint8_t *out, size_t n, size_t limit,
                     unsigned variant, int reading, void *work) {
    const uint8_t *past = reading ? out : in;
    const size_t s = slots(n);
    const int mix = variant == M4_MIX;
    const unsigned models = mix ? MODELS : CHAIN;
    Page *bank = work;
    uint32_t *last = mix ? (uint32_t *)(bank + MODELS * s) : NULL;
    Learner *learner = mix ? (Learner *)(last + 4 * s) : NULL;
    uint32_t lo = 0, hi = UINT32_MAX, code = 0;
    size_t pos = 0;
    if (reading) {
        if (limit < 4) return 0;
        while (pos < 4) code = (code << 8) | in[pos++];
    }
    if (mix) train_start(learner);
    uint64_t history = 0;
    uint32_t classes = 0, word = 0, candidate = 0, streak = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t h = (uint32_t)history, old = (uint32_t)(history >> 32);
        uint32_t keys[MODELS] = {
            0, h & 255, h & 65535, h & 16777215,
            h ^ ((old & 255) * 31337u), h ^ (old * 2950751u),
            word, classes & 0xffffff, (h >> 8) & 255, h >> 24
        };
        unsigned predicted = 0, trust = 0;
        if (mix && i >= 5) {
            size_t index = scatter(keys[4]) & (4 * s - 1);
            if (!streak) candidate = last[index];
            last[index] = (uint32_t)i;
            if (candidate && (streak || !memcmp(past + i - 5, past + candidate - 5, 5))) {
                predicted = 256u | past[candidate];
                trust = 64;
                for (unsigned u = streak; u && trust < 384; u >>= 1) trust += 32;
            }
        }
        unsigned byte = 1;
        for (int shift = 7; shift >= 3; shift -= 4) {
            Page *page[MODELS];
            unsigned support = 0;
            for (unsigned j = 0; j < models; ++j) {
                uint32_t k = scatter(keys[j] * 33 + byte);
                Page *p = &bank[j * s + (k & (s - 1))];
                uint16_t tag = (uint16_t)(k >> 16);
                if (tag != p->tag) {
                    memset(p, 0, sizeof *p);
                    p->tag = tag;
                }
                if (j < CHAIN && (p->count[0][0] | p->count[0][1])) support = j;
                page[j] = p;
            }
            unsigned node = 1;
            for (int k = shift; k > shift - 4; --k) {
                unsigned p1 = 32768;
                int feature[SIGNALS];
                int16_t *a = NULL, *b = NULL;
                if (mix) {
                    for (unsigned j = 0; j < MODELS; ++j) {
                        const uint8_t *c = page[j]->count[node - 1];
                        feature[j] = learner->power[c[1]] - learner->power[c[0]];
                    }
                    unsigned active = (predicted >> (k + 1)) == byte;
                    feature[MODELS] = !active ? 0 :
                        ((predicted >> k) & 1) ? (int)trust : -(int)trust;
                    unsigned bucket = !active ? 0 : streak < 3 ? 1 : streak < 16 ? 2 : 3;
                    a = learner->weight[(bucket * CHAIN + support) * 4 + (unsigned)k / 2];
                    b = learner->weight[128 + (classes & 15) * 8 + (unsigned)k];
                    p1 = estimate(learner, a, b, feature);
                } else {
                    for (unsigned j = 0; j < CHAIN; ++j) {
                        const uint8_t *c = page[j]->count[node - 1];
                        p1 = ((uint32_t)c[1] * 65536u + p1) / (c[0] + c[1] + 1u);
                    }
                    if (!p1) p1 = 1;
                }
                /* Both subintervals remain nonempty. Renormalization
                 * guarantees hi > lo even when a split yields one code. */
                uint32_t cut = lo + (uint32_t)(((uint64_t)(hi - lo) * p1) >> 16);
                unsigned bit = reading ? code <= cut : (in[i] >> k) & 1u;
                if (bit) hi = cut;
                else lo = cut + 1;
                while ((lo >> 24) == (hi >> 24)) {
                    if (pos >= limit) return 0;
                    if (reading) code = (code << 8) | in[pos++];
                    else out[pos++] = (uint8_t)(lo >> 24);
                    hi = (hi << 8) | 255u;
                    lo <<= 8;
                }
                if (mix) learn(a, b, feature, (int)bit * 65536 - (int)p1);
                for (unsigned j = 0; j < models; ++j)
                    observe(page[j]->count[node - 1], bit);
                node = 2 * node + bit;
                byte = 2 * byte + bit;
            }
        }
        if (reading) out[i] = (uint8_t)byte;
        if (byte == predicted) {
            ++candidate;
            ++streak;
        } else streak = 0;
        byte &= 255;
        history = (history << 8) | byte;
        unsigned type = category(byte);
        classes = (classes << 4) | type;
        word = type <= 3 ? word * 131 + (byte | 32u) : 0;
    }
    if (reading) return pos == limit && code == lo ? pos : 0;
    if (limit - pos < 4) return 0;
    for (int k = 24; k >= 0; k -= 8) out[pos++] = (uint8_t)(lo >> k);
    return pos;
}

size_t m4_pack_variant(const uint8_t *src, size_t n, uint8_t *out, size_t cap,
                       unsigned variant) {
    if (n > M4_MAX || (n && !src) || !out || cap < M4_HEADER ||
        variant < M4_BACKOFF || variant > M4_MIX) return 0;
    size_t payload = 0, room = cap - M4_HEADER;
    if (n > 4 && room >= 4) {
        void *work = calloc(1, scratch(slots(n), variant));
        if (!work) return 0;
        payload = stream(src, out + M4_HEADER, n, room < n ? room : n - 1,
                         variant, 0, work);
        free(work);
    }
    if (!payload) {
        if (room < n) return 0;
        variant = M4_RAW;
        if (n) memcpy(out + M4_HEADER, src, n);
        payload = n;
    }
    memcpy(out, "M4C1", 4);
    put32(out + 4, ((uint32_t)variant << 30) | (uint32_t)n);
    put32(out + 8, ~crc(UINT32_MAX, src, n));
    put32(out + 12, frame_crc(out, M4_HEADER + payload));
    return M4_HEADER + payload;
}

size_t m4_pack(const uint8_t *src, size_t n, uint8_t *out, size_t cap) {
    return m4_pack_variant(src, n, out, cap, M4_MIX);
}

int m4_unpack(const uint8_t *src, size_t z, uint8_t *out, size_t n) {
    if (!src || (n && !out) || n > M4_MAX || z < M4_HEADER ||
        z > m4_bound(n) || memcmp(src, "M4C1", 4)) return -1;
    uint32_t field = get32(src + 4);
    unsigned variant = field >> 30;
    if ((field & 0x3fffffffu) != n || variant > M4_MIX ||
        get32(src + 12) != frame_crc(src, z)) return -1;
    size_t payload = z - M4_HEADER;
    if (variant == M4_RAW) {
        if (payload != n) return -1;
        if (n) memcpy(out, src + M4_HEADER, n);
    } else {
        if (payload < 4 || payload >= n) return -1;
        void *work = calloc(1, scratch(slots(n), variant));
        if (!work) return -1;
        size_t read = stream(src + M4_HEADER, out, n, payload, variant, 1, work);
        free(work);
        if (read != payload) return -1;
    }
    return get32(src + 8) == ~crc(UINT32_MAX, out, n) ? 0 : -1;
}

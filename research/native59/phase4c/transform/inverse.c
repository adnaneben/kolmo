/* SPDX-License-Identifier: Apache-2.0
 * One primary row per P4B1 block. Build the square of LF by regrouping
 * symbol pairs in the expired column. All internal ranks are one-based. */
#include "transform.h"
#include <string.h>

enum {
    LIMIT = 1 << 22, RANK_BITS = 23, LABELS = 1 << (32 - RANK_BITS),
    MASK = (1 << RANK_BITS) - 1, SMALL = 16, SHIFT = 9
};
_Static_assert(LIMIT < MASK, "room for one-based rank and counter increment");

/* The primary has no predecessor. Turn it and row zero into absorbing
 * failures after retaining the initial link. A short path then cannot
 * return to the primary at the expected length. */
static int single(const uint8_t *src, uint8_t *out, uint32_t *map,
                  unsigned n, unsigned primary, uint32_t *pos) {
    for (unsigned i = 0; i < n; ++i) {
        uint32_t c = src[i];
        map[i + (i >= primary)] = (c << 24) | pos[c]++;
    }
    uint32_t word = map[0];
    map[primary] = map[0] = 0;
    for (unsigned i = n - 1; i; --i) {
        out[i] = (uint8_t)(word >> 24);
        word = map[word & 0xffffffu];
    }
    out[0] = (uint8_t)(word >> 24);
    return (word & 0xffffffu) == primary ? 0 : -1;
}

/* Counters can live in an unaligned byte buffer. No typed access to out. */
static inline uint32_t get(const uint8_t *table, unsigned key) {
    uint32_t v;
    memcpy(&v, table + 4 * key, sizeof v);
    return v;
}
static inline void put(uint8_t *table, unsigned key, uint32_t v) {
    memcpy(table + 4 * key, &v, sizeof v);
}

typedef union {
    uint8_t pair[LABELS][2];
    uint8_t first[1 + (LIMIT >> SHIFT)];
} Labels;

/* The ranks in a 512-row tile are often all in the same symbol range.
 * Use a bounded search for a split tile, including on invalid paths. */
static inline uint8_t symbol(const Labels *labels, const uint32_t *end, uint32_t z) {
    unsigned lo = labels->first[z >> SHIFT], hi = 255;
    if (z <= end[lo]) return (uint8_t)lo;
    ++lo;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (z <= end[mid]) hi = mid;
        else lo = mid + 1;
    }
    return (uint8_t)lo;
}

static int pairs(const uint8_t *src, uint8_t *out, uint32_t *map,
                 unsigned n, unsigned primary, uint32_t *pos,
                 const uint8_t *id, const uint8_t *byte, unsigned d) {
    uint8_t local[4 * SMALL * SMALL];
    uint8_t *table = d <= SMALL ? local : out;
    Labels labels;
    const uint8_t last = src[0];
    const unsigned head = pos[last];

    /* For each x in compact order, y=LF(x) increases within the range
     * of c. Save the key (b,c) where b precedes y. Only y=primary lacks
     * b. Mark that broken two-step edge and the missing primary edge. */
    map[primary] = UINT32_MAX;
    for (unsigned i = 0; i < n; ++i) {
        uint8_t c = src[i];
        unsigned x = i + (i >= primary);
        unsigned y = pos[c]++;
        map[x] = y == primary ? UINT32_MAX : id[src[y - (y > primary)]] * d + id[c];
    }
    /* All reads from src are over, so even an aliased output is free. */
    memset(table, 0, 4 * d * d);
    unsigned live = 0;
    for (unsigned x = 0; x <= n; ++x) {
        uint32_t k = map[x];
        if (k == UINT32_MAX) continue;
        unsigned count = get(table, k);
        live += count == 0;
        put(table, k, count + 1);
    }

    /* In order by (b,c), then by x, these are exactly the occurrences
     * of b in increasing y. Restore the one excluded y=0 as the first
     * occurrence of last. Save each starting rank and label together. */
    unsigned rank = 1, label = 0;
    for (unsigned b = 0; b < d; ++b) {
        rank += byte[b] == last;
        for (unsigned c = 0; c < d; ++c) {
            unsigned k = b * d + c, count = get(table, k);
            if (!count) continue;
            uint32_t tag = byte[c];
            if (live <= LABELS) {
                labels.pair[label][0] = byte[b];
                labels.pair[label][1] = byte[c];
                tag = label++;
            }
            put(table, k, rank | (tag << RANK_BITS));
            rank += count;
        }
    }
    for (unsigned x = 0; x <= n; ++x) {
        unsigned k = map[x];
        if (k == UINT32_MAX) {
            map[x] = 0;
        } else {
            map[x] = get(table, k);
            put(table, k, map[x] + 1);
        }
    }

    /* Consume the terminal's unmatched symbol first for odd lengths.
     * A failed link has rank zero and remains there unconditionally. */
    unsigned z = 0;
    if (n & 1) {
        out[--n] = last;
        z = head;
    }
    uint32_t word = map[z];
    map[0] = 0;
    if (live <= LABELS) {
        for (unsigned i = n; i; i -= 2) {
            z = word & MASK;
            memcpy(out + i - 2, labels.pair[word >> RANK_BITS], 2);
            word = map[z];
        }
    } else {
        /* pos now holds the exclusive upper endpoints in one-based
         * coordinates. Convert to inclusive endpoints for the lookup. */
        for (unsigned c = 0; c < 256; ++c) --pos[c];
        unsigned c = 0;
        for (unsigned r = 0; r <= n; r += 1u << SHIFT) {
            while (r > pos[c]) ++c;
            labels.first[r >> SHIFT] = (uint8_t)c;
        }
        for (unsigned i = n; i; i -= 2) {
            z = word & MASK;
            out[i - 1] = (uint8_t)(word >> RANK_BITS);
            out[i - 2] = symbol(&labels, pos, z);
            word = map[z];
        }
    }
    return z == primary ? 0 : -1;
}

static int inverse(const uint8_t *src, uint8_t *out, int32_t *a, int n,
                   int step, const int32_t *rows, int threads, int use_pairs) {
    if (!src || !out || !a || !rows || n < 0 ||
        (step != n && (step < 2 || (step & (step - 1))))) return -1;
    if (!n) return rows[0] ? -1 : 0;
    if (n > LIMIT || step < n)
        return b4_inverse(src, out, a, n, step, rows, threads);
    if (rows[0] < 1 || rows[0] > n) return -1;
    uint32_t pos[256] = {0};
    uint8_t id[256], byte[256];
    for (int i = 0; i < n; ++i) ++pos[src[i]];
    unsigned d = 0, base = 1;
    for (unsigned c = 0; c < 256; ++c) {
        unsigned count = pos[c];
        pos[c] = base;
        base += count;
        if (count) {
            id[c] = (uint8_t)d;
            byte[d++] = (uint8_t)c;
        }
    }
    if (use_pairs && n >= 2 && (d <= SMALL || 4 * d * d <= (unsigned)n))
        return pairs(src, out, (uint32_t *)a, n, rows[0], pos, id, byte, d);
    return single(src, out, (uint32_t *)a, n, rows[0], pos);
}

int c4_inverse(const uint8_t *src, uint8_t *out, int32_t *a, int n,
               int step, const int32_t *rows, int threads) {
    return inverse(src, out, a, n, step, rows, threads, 1);
}
int c4_single(const uint8_t *src, uint8_t *out, int32_t *a, int n,
              int step, const int32_t *rows, int threads) {
    return inverse(src, out, a, n, step, rows, threads, 0);
}

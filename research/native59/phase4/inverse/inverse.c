/* SPDX-License-Identifier: Apache-2.0
 * Reverse traversal of the stored chain intervals using a cyclic LF map. */
#include "inverse.h"
#include "../../phase3/chains/chains.h"
#include <string.h>

enum { CAP = 1u << 27, WORKERS = 16, GROUP = 8, HINT_BITS = 10 };
_Static_assert(CAP - 1 <= (UINT32_MAX >> 5), "rank must fit in a wide link");
_Static_assert((1u << HINT_BITS) <= 256 * sizeof(uint32_t), "hint table");

size_t p4_chain_bytes(uint32_t n, int workers) {
    return p3_chain_bytes(n, workers);
}

typedef struct {
    const uint8_t *column;
    uint8_t *out;
    const uint32_t *rows;
    uint32_t *ends, *counts, *link;
    uint32_t n, step, count, root, shift;
    int failed[WORKERS];
} traversal;

/* L[0] is the byte preceding the implicit terminal. Store that transition
 * in the otherwise missing root slot. For all other compact positions i,
 * before the primary write slot i-1, and after it write slot i. Scanning
 * forward across the split maintains occurrence order of each byte. */
static inline void fill(const uint8_t *src, uint32_t n, uint32_t *dst,
                        uint32_t *pos, int wide) {
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t c = src[i];
        uint32_t r = pos[c]++;
        dst[i] = wide ? r | (c << 27) : r | (c << 24);
    }
}

/* The 5-bit residue picks the first matching symbol from the hint.
 * Spill only for a rank tile containing more than 32 symbol values. */
static inline uint8_t symbol(const traversal *a, const uint8_t *hint,
                             uint32_t v, uint32_t r) {
    unsigned base = hint[r >> a->shift];
    unsigned c = base + (((v >> 27) - base) & 31);
    while (r >= a->ends[c]) c += 32;
    return (uint8_t)c;
}

/* All lengths in this wave are equal. For a partial block the last
 * wave starts the full chains first, then adds the shorter last chain.
 * count is a compile-time constant at every call. */
#if defined(__clang__) || defined(__GNUC__)
#define FORCE_INLINE static inline __attribute__((always_inline))
#else
#define FORCE_INLINE static inline
#endif
FORCE_INLINE uint32_t wave(const traversal *a, const uint8_t *hint, int wide,
                           unsigned count, uint32_t *ranks, uint32_t len, uint8_t *restrict dst) {
    uint32_t r[GROUP];
    memcpy(r, ranks, count * sizeof(*r));
    const uint32_t *link = a->link;
    const uint32_t root = a->root, stride = a->step;
    const uint32_t mask = wide ? (1u << 27) - 1 : (1u << 24) - 1;
    uint32_t hits = 0;
    for (uint32_t i = 0; i < len; ++i) {
        uint32_t entry[GROUP];
        for (unsigned j = 0; j < count; ++j) {
            entry[j] = link[r[j]];
            r[j] = entry[j] & mask;
        }
        --dst;
        for (unsigned j = 0; j < count; ++j) {
            hits += r[j] == root;
            dst[j * stride] = wide ? symbol(a, hint, entry[j], r[j]) :
                                     (uint8_t)(entry[j] >> 24);
        }
    }
    memcpy(ranks, r, count * sizeof(*r));
    return hits;
}

static uint32_t dispatch(const traversal *a, const uint8_t *hint, int wide,
                         unsigned count, uint32_t *r, uint32_t len, uint8_t *dst) {
#define WAVE(k) case k: return wide ? wave(a, hint, 1, k, r, len, dst) : \
                           wave(a, hint, 0, k, r, len, dst)
    switch (count) {
        WAVE(1); WAVE(2); WAVE(3); WAVE(4);
        WAVE(5); WAVE(6); WAVE(7); WAVE(8);
        default: return 0;
    }
#undef WAVE
}

static int walk(const traversal *a, uint8_t *hint, int wide, unsigned lo, unsigned hi) {
    if (wide) {
        /* Each worker reuses its own count array as the directory. */
        unsigned c = 0;
        for (uint32_t i = 0; (i << a->shift) < a->n; ++i) {
            while ((i << a->shift) >= a->ends[c]) ++c;
            hint[i] = (uint8_t)c;
        }
    }
    /* Distribute remainders across groups so that 9 chains run as 5+4
     * rather than 8+1. Each endpoint must match and the root must be
     * reached exactly once by the worker covering output position zero. */
    uint32_t hits = 0, expected = lo == 0;
    for (; lo < hi;) {
        unsigned left = hi - lo, groups = (left + GROUP - 1) / GROUP;
        unsigned width = (left + groups - 1) / groups;
        uint32_t r[GROUP];
        for (unsigned j = 0; j < width; ++j) {
            unsigned next = lo + j + 1;
            r[j] = next == a->count ? a->root : a->rows[next] - 1;
        }
        uint32_t span = a->step;
        if (lo + width == a->count) span = a->n - (a->count - 1) * a->step;
        uint8_t *base = a->out + lo * a->step;
        if (span != a->step && width > 1)
            hits += dispatch(a, hint, wide, width - 1, r, a->step - span, base + a->step);
        hits += dispatch(a, hint, wide, width, r, span, base + span);
        for (unsigned j = 0; j < width; ++j)
            if (r[j] != a->rows[lo + j] - 1) return -1;
        lo += width;
    }
    return hits != expected ? -1 : 0;
}

static void decode(void *ctx, int id, int lanes, kolmo_team *team) {
    traversal *a = ctx;
    uint32_t lo = (uint32_t)((uint64_t)a->n * id / lanes);
    uint32_t hi = (uint32_t)((uint64_t)a->n * (id + 1) / lanes);
    uint32_t *pos = a->counts + 256 * id;
    memset(pos, 0, 256 * sizeof(*pos));
    for (uint32_t i = lo; i < hi; ++i) ++pos[a->column[i]];
    kolmo_team_barrier(team);
    if (!id) {
        uint32_t total = 0;
        for (unsigned c = 0; c < 256; ++c) {
            for (int t = 0; t < lanes; ++t) {
                uint32_t *slot = a->counts + 256 * t + c;
                uint32_t n = *slot;
                *slot = total;
                total += n;
            }
            a->ends[c] = total;
        }
    }
    kolmo_team_barrier(team);
    int wide = a->n > (1u << 24);
#ifdef P4_INVERSE_FORCE_WIDE
    wide = 1;
#endif
    if (!lo) {
        fill(a->column, 1, a->link + a->root, pos, wide);
        ++lo;
    }
    uint32_t primary = a->root + 1;
    if (lo < primary) {
        uint32_t end = hi < primary ? hi : primary;
        fill(a->column + lo, end - lo, a->link + (lo - 1), pos, wide);
        lo = end;
    }
    if (lo < hi) fill(a->column + lo, hi - lo, a->link + lo, pos, wide);
    kolmo_team_barrier(team); /* All input consumed, even in-place. */
    a->failed[id] = walk(a, (uint8_t *)pos, wide, a->count * id / lanes,
                         a->count * (id + 1) / lanes);
}

int p4_chain_inverse(kolmo_crew *crew, int workers, const uint8_t *column,
                     uint32_t n, uint32_t step, const uint32_t *rows, size_t count,
                     uint8_t *output, void *work, size_t bytes) {
    size_t need = p4_chain_bytes(n, workers);
    if (need == SIZE_MAX || bytes < need || count > 256 ||
        count != p3_row_count(n, step)) return -1;
    if (!n) return 0;
    if (!column || !output || !work || !rows || ((uintptr_t)work & 7)) return -1;
    for (size_t j = 0; j < count; ++j)
        if (!rows[j] || rows[j] > n) return -1;
    if (workers > WORKERS) workers = WORKERS;
    if (workers > (int)count) workers = (int)count;
    uint32_t *block = work;
    traversal a = {.column = column, .out = output, .rows = rows,
                   .ends = block, .counts = block + 256,
                   .link = block + 256 * (1 + workers),
                   .n = n, .step = step, .count = (uint32_t)count, .root = rows[0] - 1};
    while ((1u << (a.shift + HINT_BITS)) < n) ++a.shift;
    kolmo_crew_run(crew, workers, decode, &a);
    for (int i = 0; i < workers; ++i) if (a.failed[i]) return -1;
    return 0;
}

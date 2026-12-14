/* SPDX-License-Identifier: Apache-2.0
 * Experimental two-symbol variant. Each stored edge advances two inverse
 * positions. The pair emitted by an edge is recovered from its destination. */
#include "pair.h"
#include "../../phase3/chains/chains.h"
#include <string.h>

enum { P = 1u << 16, T = 16, MASK = (1u << 27) - 1, W = 8 };
typedef struct {
    uint32_t ends[P + 1], sym[P + 1], hint[P];
} directory;

size_t p4_pair_bytes(uint32_t n, int workers) {
    size_t bytes = p4_chain_bytes(n, workers);
    if (bytes == SIZE_MAX || !n) return bytes;
    return bytes - 256 * sizeof(uint32_t) + sizeof(directory) + (size_t)(workers > T ? T : workers) * P * 4;
}

typedef struct {
    directory *dict;
    uint32_t *pairs, *pos, *link;
    const uint8_t *col;
    const uint32_t *rows;
    uint8_t *out;
    uint32_t n, step, count, root, shift;
    uint32_t z0, special, tail;
    int failed[T];
} inverse2;

/* Prefix for the first transition, partitioned by L byte and worker. */
static void byte_starts(inverse2 *a, int lanes) {
    uint32_t sum = 0;
    for (unsigned c = 0; c < 256; ++c) {
        for (int t = 0; t < lanes; ++t) {
            uint32_t *p = a->pos + 256 * t + c;
            uint32_t k = *p;
            *p = sum;
            sum += k;
        }
    }
    a->tail = a->col[0];
    a->z0 = a->pos[a->tail]; /* LF(root) */
}

/* Pair (b,c) receives an interval in sorted order. The exceptional
 * transition with intermediate rank root comes first for its b. */
static void pair_starts(inverse2 *a, int lanes) {
    directory *d = a->dict;
    uint32_t sum = 0, index = 0;
    for (uint32_t key = 0; key < P; ++key) {
        if (key == (a->tail << 8)) {
            a->special = sum | (index << 27);
            d->sym[index] = key;
            d->ends[index++] = ++sum;
        }
        uint32_t start = sum;
        for (int t = 0; t < lanes; ++t) {
            uint32_t *p = a->pairs + t * P + key;
            uint32_t k = *p;
            *p = sum | (index << 27);
            sum += k;
        }
        if (sum > start) {
            d->sym[index] = key;
            d->ends[index++] = sum;
        }
    }
    uint32_t group = 0;
    for (uint32_t i = 0; (i << a->shift) < a->n; ++i) {
        while ((i << a->shift) >= d->ends[group]) ++group;
        d->hint[i] = group;
    }
}

static inline uint32_t pair_for(const directory *d, uint32_t k,
                                uint32_t r, uint32_t shift) {
    unsigned base = d->hint[r >> shift];
    unsigned group = base + (((k >> 27) - base) & 31);
    while (r >= d->ends[group]) group += 32;
    return d->sym[group];
}

/* Grouped walks begin at the even common length. At most one shorter
 * slice exists, the final one, whose last byte can be emitted directly. */
#if defined(__clang__) || defined(__GNUC__)
#define FORCE_INLINE static inline __attribute__((always_inline))
#else
#define FORCE_INLINE static inline
#endif
FORCE_INLINE uint32_t wave(const inverse2 *a, unsigned width, uint32_t *starts,
                           uint32_t len, uint8_t *restrict end) {
    uint32_t r[W], hits = 0, early = 0;
    memcpy(r, starts, width * sizeof(*r));
    for (uint32_t i = 0; i < len; i += 2) {
        uint32_t entries[W];
        for (unsigned j = 0; j < width; ++j) {
            entries[j] = a->link[r[j]];
            r[j] = entries[j] & MASK;
        }
        end -= 2;
        for (unsigned j = 0; j < width; ++j) {
            hits += r[j] == a->root;
            early |= r[j] == a->z0;
            unsigned bc = pair_for(a->dict, entries[j], r[j], a->shift);
            end[j * a->step] = (uint8_t)(bc >> 8);
            end[j * a->step + 1] = (uint8_t)bc;
        }
    }
    memcpy(starts, r, width * sizeof(*r));
    /* z0 is reached iff the skipped intermediate was root. This is
     * always too early, even on the very last pair. */
    return hits | (early << 31);
}

static uint32_t dispatch(const inverse2 *a, unsigned width, uint32_t *r,
                         uint32_t len, uint8_t *end) {
#define WAVE(k) case k: return wave(a, k, r, len, end)
    switch (width) {
        WAVE(1); WAVE(2); WAVE(3); WAVE(4);
        WAVE(5); WAVE(6); WAVE(7); WAVE(8);
        default: return 0;
    }
#undef WAVE
}

static int walk(const inverse2 *a, unsigned lo, unsigned hi) {
    uint32_t hits = 0, expected = lo == 0;
    if (a->z0 == a->root) return -1; /* cycle of length one, n > 1 */
    if (hi == a->count && (a->n & 1)) a->out[a->n - 1] = (uint8_t)a->tail;
    while (lo < hi) {
        unsigned left = hi - lo, groups = (left + W - 1) / W;
        unsigned width = (left + groups - 1) / groups;
        uint32_t r[W], span = a->step;
        for (unsigned j = 0; j < width; ++j) {
            unsigned next = lo + j + 1;
            if (next != a->count) r[j] = a->rows[next] - 1;
            else {
                span = (a->n & ~1u) - (a->count - 1) * a->step;
                r[j] = (a->n & 1) ? a->z0 : a->root;
            }
        }
        uint8_t *base = a->out + lo * a->step;
        if (span != a->step && width > 1) {
            uint32_t k = dispatch(a, width - 1, r, a->step - span, base + a->step);
            if (k >> 31) return -1;
            hits += k;
        }
        uint32_t k = dispatch(a, width, r, span, base + span);
        if (k >> 31) return -1;
        hits += k;
        for (unsigned j = 0; j < width; ++j)
            if (r[j] != a->rows[lo + j] - 1) return -1;
        lo += width;
    }
    return hits != expected ? -1 : 0;
}

static void build(void *ctx, int id, int lanes, kolmo_team *team) {
    inverse2 *a = ctx;
    uint32_t lo = (uint32_t)((uint64_t)a->n * id / lanes);
    uint32_t hi = (uint32_t)((uint64_t)a->n * (id + 1) / lanes);
    uint32_t *pos = a->pos + 256 * id, *pairs = a->pairs + P * id;
    memset(pos, 0, 256 * sizeof(*pos));
    memset(pairs, 0, P * sizeof(*pairs));
    for (uint32_t i = lo; i < hi; ++i) ++pos[a->col[i]];
    kolmo_team_barrier(team);
    if (!id) byte_starts(a, lanes);
    kolmo_team_barrier(team);
    /* For each c, LF(x)=y increases in compact column order. Thus for
     * fixed (b,c), the z=LF(y) destinations also increase in that order,
     * except for y=root, handled separately. */
    for (uint32_t i = lo; i < hi; ++i) {
        uint32_t c = a->col[i], y = pos[c]++;
        uint32_t x = i ? i - (i <= a->root) : a->root;
        uint32_t key = P;
        if (y != a->root) {
            unsigned b = a->col[y + (y < a->root)];
            key = (b << 8) | c;
            ++pairs[key];
        }
        a->link[x] = key;
    }
    kolmo_team_barrier(team);
    if (!id) pair_starts(a, lanes);
    kolmo_team_barrier(team);
    for (uint32_t i = lo; i < hi; ++i) {
        uint32_t x = i ? i - (i <= a->root) : a->root;
        uint32_t key = a->link[x];
        a->link[x] = key == P ? a->special : pairs[key]++;
    }
    kolmo_team_barrier(team);
    a->failed[id] = walk(a, a->count * id / lanes, a->count * (id + 1) / lanes);
}

int p4_pair_inverse(kolmo_crew *crew, int workers, const uint8_t *column,
                    uint32_t n, uint32_t step, const uint32_t *rows, size_t count,
                    uint8_t *output, void *work, size_t bytes) {
    size_t need = p4_pair_bytes(n, workers);
    if (need == SIZE_MAX || bytes < need || count > 256 ||
        count != p3_row_count(n, step)) return -1;
    if (n < 2 || step == 1)
        return p4_chain_inverse(crew, workers, column, n, step, rows, count, output, work, bytes);
    if (!column || !output || !work || !rows || ((uintptr_t)work & 7)) return -1;
    for (size_t j = 0; j < count; ++j)
        if (!rows[j] || rows[j] > n) return -1;
    if (workers > T) workers = T;
    if (workers > (int)count) workers = (int)count;
    directory *dict = work;
    uint32_t *block = (uint32_t *)(dict + 1);
    inverse2 a = {.dict = dict, .pairs = block, .pos = block + P * workers,
                  .link = block + (P + 256) * workers,
                  .col = column, .out = output, .rows = rows, .n = n,
                  .step = step, .count = (uint32_t)count, .root = rows[0] - 1};
    while ((1u << (a.shift + 16)) < n) ++a.shift;
    kolmo_crew_run(crew, workers, build, &a);
    for (int i = 0; i < workers; ++i) if (a.failed[i]) return -1;
    return 0;
}

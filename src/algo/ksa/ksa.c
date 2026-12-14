/* Kolmo scalar suffix sorting by prefix doubling (Manber and Myers).
 * Independent implementation. Apache-2.0. */
#include "ksa.h"
#include <stdlib.h>
#include <string.h>

static void ksa_starts(uint32_t *counts, uint32_t k) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < k; ++i) {
        uint32_t len = counts[i];
        counts[i] = sum;
        sum += len;
    }
}

int ksa_build(const uint8_t *src, uint32_t n, uint32_t *sa) {
    if (!n) return 0;
    if (!src || !sa) return -1;
    if (n == 1) { sa[0] = 0; return 0; }
#if SIZE_MAX <= UINT32_MAX
    if (n > SIZE_MAX / (3 * sizeof(uint32_t))) return -1;
#endif
    uint32_t *mem = malloc((size_t)n * 3 * sizeof(*mem));
    if (!mem) return -1;
    uint32_t *rank = mem, *order = rank + n, *next = order + n;

    uint32_t hist[256] = {0};
    for (uint32_t i = 0; i < n; ++i) ++hist[src[i]];
    ksa_starts(hist, 256);
    for (uint32_t i = 0; i < n; ++i) sa[hist[src[i]]++] = i;

    uint32_t groups = 1;
    rank[sa[0]] = 0;
    for (uint32_t i = 1; i < n; ++i) {
        groups += src[sa[i]] != src[sa[i-1]];
        rank[sa[i]] = groups - 1;
    }
    for (uint32_t width = 1; groups < n; width *= 2) {
        /* Prefixes of length width are already ranked. Shift the sorted
         * offsets left by width to order second halves, putting suffixes
         * with empty second halves at the front. */
        uint32_t split = n - width;
        for (uint32_t i = 0; i < width; ++i) order[i] = split + i;
        uint32_t pos = width;
        for (uint32_t i = 0; i < n; ++i)
            if (sa[i] >= width) order[pos++] = sa[i] - width;

        /* Stable radix pass on the first half. The histogram becomes the
         * next rank vector once scatter completes. */
        memset(next, 0, (size_t)groups * sizeof(*next));
        for (uint32_t i = 0; i < n; ++i) ++next[rank[i]];
        ksa_starts(next, groups);
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t off = order[i];
            sa[next[rank[off]]++] = off;
        }

        groups = 1;
        next[sa[0]] = 0;
        for (uint32_t i = 1; i < n; ++i) {
            uint32_t a = sa[i-1], b = sa[i];
            if (rank[a] != rank[b] || (a < split) != (b < split) ||
                (a < split && rank[a+width] != rank[b+width])) ++groups;
            next[b] = groups - 1;
        }
        uint32_t *tmp = rank;
        rank = next;
        next = tmp;
        /* Once the doubled prefix spans n, every suffix is distinct.
         * Exit before doubling width could wrap on very large inputs. */
        if (width >= split) break;
    }
    free(mem);
    return 0;
}

/* Induced sorting after Nong, Zhang and Chan (SA-IS).
 * A suffix i is S if it precedes i+1, L otherwise. With an implicit end
 * marker the last real suffix is L. Only real L-to-S turns are stored.
 *
 * Recursion reuses the SA: its first m words hold the child order, its
 * last m the child text. Turns cannot be adjacent, so 2m < n. The parent
 * rebuilds its types on return, letting all levels share one workspace.
 * Each child symbol records the first rank of its equivalence class,
 * doubled and tagged odd for a non-singleton class. This gives singletons
 * their final slot without a cursor. Two non-singleton classes start at
 * least two ranks apart and therefore need only floor(m/2) cursors.
 * All child levels have m <= floor(n/2), so n/4 cursors suffice. */
typedef struct {
    const uint8_t *raw;
    const uint32_t *names;
    uint32_t n;
    uint32_t *cursor;
    uint8_t *types;
} ksa_text;

static inline uint32_t ksa_symbol(const ksa_text *t, uint32_t i) {
    return t->raw ? t->raw[i] : t->names[i];
}

static inline unsigned ksa_small(const ksa_text *t, uint32_t i) {
    return (t->types[i >> 3] >> (i & 7u)) & 1u;
}

static inline int ksa_turn(const ksa_text *t, uint32_t i) {
    return i && ksa_small(t,i) && !ksa_small(t,i-1);
}

static void ksa_classify(const ksa_text *t) {
    memset(t->types, 0, (t->n + 7u) / 8u);
    unsigned s = 0;
    uint32_t right = ksa_symbol(t,t->n-1);
    for (uint32_t i = t->n-1; i; ) {
        uint32_t left = ksa_symbol(t,--i);
        s = left < right || (left == right && s);
        t->types[i >> 3] |= (uint8_t)(s << (i & 7u));
        right = left;
    }
}

/* Prepare either inclusive heads or exclusive tails. */
static void ksa_reset(const ksa_text *t, int tail) {
    uint32_t *p = t->cursor;
    if (t->raw) {
        memset(p, 0, 256 * sizeof(*p));
        for (uint32_t i = 0; i < t->n; ++i) ++p[t->raw[i]];
        uint32_t total = 0;
        for (unsigned c = 0; c < 256; ++c) {
            uint32_t count = p[c];
            p[c] = tail ? total + count : total;
            total += count;
        }
    } else {
        for (uint32_t i = 0; i < t->n; ++i) {
            uint32_t k = t->names[i];
            if (k & 1u) p[k >> 2] = k >> 1;
        }
        if (tail) for (uint32_t i = 0; i < t->n; ++i) {
            uint32_t k = t->names[i];
            if (k & 1u) ++p[k >> 2];
        }
    }
}

static inline uint32_t ksa_slot(const ksa_text *t, uint32_t i, int tail) {
    uint32_t c = ksa_symbol(t,i);
    if (!t->raw) {
        if (!(c & 1u)) return c >> 1;
        c >>= 2;
    }
    return tail ? --t->cursor[c] : t->cursor[c]++;
}

static void ksa_sweep(const ksa_text *t, uint32_t *sa) {
    ksa_reset(t,0);
    /* The omitted sentinel row would induce the final suffix first. */
    sa[ksa_slot(t,t->n-1,0)] = t->n-1;
    for (uint32_t j = 0; j < t->n; ++j) {
        uint32_t i = sa[j] - 1u;
        if (i < t->n && !ksa_small(t,i)) sa[ksa_slot(t,i,0)] = i;
    }
    ksa_reset(t,1);
    for (uint32_t j = t->n; j; ) {
        uint32_t i = sa[--j] - 1u;
        if (i < t->n && ksa_small(t,i)) sa[ksa_slot(t,i,1)] = i;
    }
}

/* Compare through and including the next turn. Adjacent comparisons visit
 * every turn interval at most twice. The end marker has no peer. */
static int ksa_same(const ksa_text *t, uint32_t a, uint32_t b) {
    for (;;) {
        if (ksa_symbol(t,a) != ksa_symbol(t,b) ||
            ksa_small(t,a) != ksa_small(t,b)) return 0;
        ++a; ++b;
        if (a == t->n || b == t->n) return 0;
        if (ksa_turn(t,a) || ksa_turn(t,b))
            return ksa_turn(t,a) && ksa_turn(t,b) &&
                   ksa_symbol(t,a) == ksa_symbol(t,b);
    }
}

static void ksa_sort_turns(ksa_text t, uint32_t *sa) {
    ksa_classify(&t);
    ksa_reset(&t,1);
    memset(sa, 0xff, t.n * sizeof(*sa));
    for (uint32_t i = t.n-1; i; --i)
        if (ksa_turn(&t,i)) sa[ksa_slot(&t,i,1)] = i;
    ksa_sweep(&t,sa);

    uint32_t m = 0;
    for (uint32_t i = 0; i < t.n; ++i) {
        uint32_t x = sa[i];
        if (ksa_turn(&t,x)) sa[m++] = x;
    }
    /* A sweep with no turns already sorted the entire text. */
    if (!m) return;
    uint32_t *sparse = sa + m;
    memset(sparse, 0xff, (t.n/2) * sizeof(*sa));
    uint32_t tag = 0;
    int recurse = 0;
    for (uint32_t i = 0; i < m; ++i) {
        if (i && ksa_same(&t,sa[i-1],sa[i])) {
            recurse = 1;
            tag |= 1u;
            sparse[sa[i-1] >> 1] = tag;
        } else tag = 2*i;
        sparse[sa[i] >> 1] = tag;
    }
    if (recurse) {
        uint32_t *child = sa + (t.n - m);
        uint32_t pos = m;
        for (uint32_t i = t.n/2; i; ) {
            uint32_t k = sparse[--i];
            if (k != UINT32_MAX) child[--pos] = k;
        }
        ksa_text sub = {NULL, child, m, t.cursor, t.types};
        ksa_sort_turns(sub,sa);
        ksa_classify(&t);
        pos = 0;
        for (uint32_t i = 1; i < t.n; ++i)
            if (ksa_turn(&t,i)) child[pos++] = i;
        for (uint32_t i = 0; i < m; ++i) sa[i] = child[sa[i]];
    }
    /* The i-th sorted turn belongs at or after i. Scatter backwards
     * without overwriting pending entries in the compact list. */
    memset(sa + m, 0xff, (t.n - m) * sizeof(*sa));
    ksa_reset(&t,1);
    while (m) {
        uint32_t i = sa[--m];
        sa[m] = UINT32_MAX;
        sa[ksa_slot(&t,i,1)] = i;
    }
    ksa_sweep(&t,sa);
}

static size_t ksa_cursors(uint32_t n) { return n/4 > 256 ? n/4 : 256; }

size_t ksa_induced_bytes(uint32_t n) {
    if (n > INT32_MAX) return SIZE_MAX;
#if SIZE_MAX <= UINT32_MAX
    if (n > SIZE_MAX / sizeof(uint32_t)) return SIZE_MAX;
#endif
    if (n < 2) return 0;
    return ksa_cursors(n) * sizeof(uint32_t) + (n + 7u) / 8u;
}

int ksa_induced(const uint8_t *src, uint32_t n, uint32_t *sa,
                void *work, size_t bytes) {
    if (!n) return 0;
    if (!src || !sa) return -1;
    if (n == 1) { sa[0] = 0; return 0; }
    size_t need = ksa_induced_bytes(n);
    if (need == SIZE_MAX || !work || ((uintptr_t)work & 7u) || bytes < need) return -1;
    ksa_text t = {src, NULL, n, work, (uint8_t *)work + 4 * ksa_cursors(n)};
    ksa_sort_turns(t,sa);
    return 0;
}

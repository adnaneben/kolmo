/* SPDX-License-Identifier: Apache-2.0
 * Refine equal prefixes by the rank of their continuation. A completed
 * interval only needs its length until we invert the finished ranks. */
#include "transform.h"
#include <stdlib.h>
#include <string.h>

enum { LIMIT = 1 << 22, END = 1 << 28, BITS = 6, BINS = 1 << BITS };

typedef struct {
    const int32_t *rank;
    int length, span;
} Keys;

static inline int key(Keys keys, int p) {
    int next = p + keys.span;
    return next < keys.length ? keys.rank[next] : 0;
}

/* A group already agrees for span bytes. Partition the continuation
 * ranks in place, most significant digit first. There are at most four
 * digits. No tie order is required within an equal-rank partition. */
static void by_tail(int32_t *a, int size, Keys keys, int shift) {
    if (size <= 16) {
        for (int i = 1; i < size; ++i) {
            int p = a[i], v = key(keys, p), j = i;
            while (j && key(keys, a[j - 1]) > v) {
                a[j] = a[j - 1];
                --j;
            }
            a[j] = p;
        }
        return;
    }
    int ends[BINS] = {0}, cursor[BINS];
    for (int i = 0; i < size; ++i)
        ++ends[(key(keys, a[i]) >> shift) & (BINS - 1)];
    int head = 0;
    for (int d = 0; d < BINS; ++d) {
        cursor[d] = head;
        head += ends[d];
        ends[d] = head;
    }
    for (int d = 0; d < BINS; ++d) {
        while (cursor[d] < ends[d]) {
            int i = cursor[d], p = a[i];
            int b = (key(keys, p) >> shift) & (BINS - 1);
            a[i] = a[cursor[b]];
            a[cursor[b]++] = p;
        }
    }
    if (shift) {
        int start = 0;
        for (int d = 0; d < BINS; ++d) {
            if (ends[d] > start + 1)
                by_tail(a + start, ends[d] - start, keys, shift - BITS);
            start = ends[d];
        }
    }
}

/* Positive ranks are the exclusive right boundaries of groups. Final
 * ranks never change. Negative order entries skip final positions, which
 * remain recoverable from rank. Mark all cuts before changing any rank. */
static int refine(const uint8_t *x, int32_t *a, int n) {
    if (n == 1) { a[0] = 0; return 0; }
    int32_t *rank = malloc((size_t)n * sizeof *rank);
    if (!rank) return -2;
    int bucket[257] = {0};
    for (int i = 0; i < n; ++i) ++bucket[1 + x[i]];
    for (int c = 0; c < 256; ++c) bucket[c + 1] += bucket[c];
    for (int i = 0; i < n; ++i) a[bucket[x[i]]++] = i;
    for (int i = 0; i < n; ++i) rank[i] = bucket[x[i]];
    int shift = 0;
    while ((1 << (shift + BITS)) <= n) shift += BITS;
    for (int span = 1; span < n; span *= 2) {
        Keys keys = {rank, n, span};
        for (int i = 0; i < n;) {
            if (a[i] < 0) { i -= a[i]; continue; }
            int end = rank[a[i]];
            if (end == i + 1) {
                a[i++] = -1;
                continue;
            }
            by_tail(a + i, end - i, keys, shift);
            for (int j = i; j + 1 < end; ++j)
                if (key(keys, a[j]) != key(keys, a[j + 1])) a[j] |= END;
            a[end - 1] |= END;
            i = end;
        }
        int live = 0, run = -1;
        for (int i = 0; i < n;) {
            if (a[i] < 0) {
                if (run < 0) run = i;
                i -= a[i];
                a[run] = run - i;
                continue;
            }
            int last = i;
            while (!(a[last] & END)) ++last;
            a[last] ^= END;
            for (int j = i; j <= last; ++j) rank[a[j]] = last + 1;
            if (last == i) {
                if (run < 0) run = i;
                a[run] = run - i - 1;
            } else {
                run = -1;
                live = 1;
            }
            i = last + 1;
        }
        if (!live) break;
    }
    for (int i = 0; i < n; ++i) a[rank[i] - 1] = i;
    free(rank);
    return 0;
}

int c4_sa(const uint8_t *src, int32_t *a, int n, int threads) {
    if (!src || !a || n < 0) return -1;
    if (n > LIMIT) return b4_sa(src, a, n, threads);
    if (!n) return 0;
    /* Compute the shortest period using proper prefix/suffix lengths.
     * Retain all short suffixes and one complete rotation per residue.
     * Distinct rotations of the primitive period differ within p bytes. */
    a[0] = 0;
    for (int i = 1; i < n; ++i) {
        int j = a[i - 1];
        while (j && src[i] != src[j]) j = a[j - 1];
        a[i] = j + (src[i] == src[j]);
    }
    int p = n - a[n - 1];
    if (2 * p > n) return refine(src, a, n);
    int m = 2 * p - 1;
    int rc = refine(src + (n - m), a, m);
    if (rc) return rc;
    /* Expand from the right so that each representative is consumed
     * before its slot can be overwritten. Prefix ties put shorter first. */
    int write = n;
    for (int i = m; i--;) {
        int rep = a[i], q = n - m + rep;
        if (rep >= p) a[--write] = q;
        else for (int k = q % p; k <= q; k += p) a[--write] = k;
    }
    return 0;
}

int c4_forward(const uint8_t *src, uint8_t *out, int32_t *a, int n,
               int step, int32_t *rows, int threads) {
    if (!out || !rows || step < 2 || (step & (step - 1))) return -1;
    int rc = c4_sa(src, a, n, threads);
    if (rc) return rc;
    if (!n) { rows[0] = 0; return 0; }
    uint8_t *column = out == src ? (uint8_t *)a : out;
    int write = 1;
    for (int i = 0; i < n; ++i) {
        int offset = a[i];
        if ((offset & (step - 1)) == 0) rows[offset / step] = i + 1;
        if (offset) column[write++] = src[offset - 1];
    }
    column[0] = src[n - 1];
    if (out == src) memcpy(out, column, (size_t)n);
    return 0;
}

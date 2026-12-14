/* SPDX-License-Identifier: Apache-2.0
 * Prefix doubling with in-place suffix-group refinement. */
#include "refine.h"

#define GROUP_START UINT32_C(0x80000000)

size_t ksa_refine_bytes(uint32_t n) {
    if (n > INT32_MAX) return SIZE_MAX;
#if SIZE_MAX <= UINT32_MAX
    if (n > SIZE_MAX / sizeof(uint32_t)) return SIZE_MAX;
#endif
    return n < 2 ? 0 : n * sizeof(uint32_t);
}

/* tail points to rank + width. Suffixes without a second half sort first. */
static inline uint32_t second(const uint32_t *tail, uint32_t limit, uint32_t x) {
    return x < limit ? tail[x] : 0;
}

/* Place x in the max-heap rooted at i. Both children are heaps already. */
static void sink(uint32_t *a, uint32_t len, uint32_t i, uint32_t x,
                 const uint32_t *tail, uint32_t limit) {
    uint32_t key = second(tail,limit,x);
    while (i < len / 2) {
        uint32_t child = 2*i + 1;
        if (child+1 < len && second(tail,limit,a[child+1]) >
                             second(tail,limit,a[child])) ++child;
        if (second(tail,limit,a[child]) <= key) break;
        a[i] = a[child];
        i = child;
    }
    a[i] = x;
}

static void refine_group(uint32_t *a, uint32_t len, const uint32_t *tail,
                         uint32_t limit) {
    /* Skip the heap entirely if second ranks are already nondecreasing. */
    uint32_t j = 1;
    while (j < len && second(tail,limit,a[j-1]) <= second(tail,limit,a[j])) ++j;
    if (j == len) return;
    for (uint32_t i = len/2; i; --i) sink(a,len,i-1,a[i-1],tail,limit);
    while (len > 1) {
        uint32_t x = a[--len];
        a[len] = a[0];
        sink(a,len,0,x,tail,limit);
    }
}

int ksa_refine(const uint8_t *src, uint32_t n, uint32_t *sa,
               void *work, size_t bytes) {
    if (!n) return 0;
    if (!src || !sa) return -1;
    if (n == 1) { sa[0] = 0; return 0; }
    size_t need = ksa_refine_bytes(n);
    if (need == SIZE_MAX || !work || ((uintptr_t)work & 7u) || bytes < need)
        return -1;

    uint32_t *rank = work;
    uint32_t heads[256] = {0};
    for (uint32_t i = 0; i < n; ++i) ++heads[src[i]];
    uint32_t sum = 0;
    for (unsigned c = 0; c < 256; ++c) {
        uint32_t count = heads[c];
        heads[c] = sum;
        sum += count;
    }
    for (uint32_t i = 0; i < n; ++i) {
        sa[heads[src[i]]++] = i;
        rank[i] = (uint32_t)src[i] + 1;
    }

    for (uint32_t h = 1; h < n; h *= 2) {
        const uint32_t *tail = rank + h;
        uint32_t limit = n - h;
        for (uint32_t start = 0; start < n; ) {
            uint32_t end = start + 1;
            while (end < n && rank[sa[end]] == rank[sa[start]]) ++end;
            if (end - start > 1) {
                refine_group(sa+start,end-start,tail,limit);
                /* Walk backwards so the previous offset remains unmarked. */
                for (uint32_t i = end-1; i > start; --i)
                    if (second(tail,limit,sa[i]) != second(tail,limit,sa[i-1]))
                        sa[i] |= GROUP_START;
            }
            sa[start] |= GROUP_START;
            start = end;
        }
        /* Every key has now been consumed, so the old ranks may be reused. */
        uint32_t groups = 0;
        for (uint32_t i = 0; i < n; ++i) {
            groups += sa[i] >> 31;
            sa[i] &= ~GROUP_START;
            rank[sa[i]] = groups;
        }
        if (groups == n) return 0;
    }
    return -1; /* All suffixes must differ once the prefixes span n. */
}
#undef GROUP_START

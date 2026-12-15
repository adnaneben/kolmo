/* SPDX-License-Identifier: Apache-2.0
 * Separate KBZ2 research adapter. Deliberately excluded from b.a.
 * The caller supplies post-first-RLE bytes. No bzip2 parser or entropy code.
 */
#include "sort.c"

/* The caller supplies disjoint output arrays of n bytes, n words, one word.
 * UINT32_MAX requests the default pointer. A caller-provided override is
 * honored in range. The surrounding rebuild must still verify the bytes. */
int h4b_rotate(const Byte *src, unsigned n, Word override,
               Byte *col, Word *starts, Word *primary) {
    if (!src || !n || n > 900000 || !col || !starts || !primary ||
        (override != UINT32_MAX && override >= n)) return 1;
    Word *tmp = malloc(3*(n+1)*sizeof *tmp);
    if (!tmp) return 1;
    /* If there are h equal rotations, every tie class has exactly h
     * members. The least period that tiles src gives h = n / period. */
    tmp[0] = 0;
    for (unsigned j = 1; j < n; ++j) {
        unsigned prefix = tmp[j-1];
        while (prefix && src[j] != src[prefix]) prefix = tmp[prefix-1];
        tmp[j] = prefix + (src[j] == src[prefix]);
    }
    unsigned p = n - tmp[n-1], h = n % p ? 1 : n / p;
    Word *a = order(src,n,1,tmp);
    for (unsigned j = 0; j < n; j += h) {
        for (unsigned k = 0; k < h; ++k) {
            /* Shorter doubled suffix precedes its extension. */
            unsigned start = a[j+h-1-k];
            starts[j+k] = start;
            col[j+k] = src[start ? start-1 : n-1];
            if (!start) *primary = j+k;
        }
    }
    if (override != UINT32_MAX) *primary = override;
    free(tmp);
    return 0;
}

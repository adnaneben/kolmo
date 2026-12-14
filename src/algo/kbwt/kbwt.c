/* Kolmo Burrows-Wheeler transform. SPDX-License-Identifier: Apache-2.0 */
#include "kbwt.h"
#include <stdlib.h>
#include <string.h>

int kbwt_forward(const uint8_t *src, uint32_t n, const uint32_t *sa,
                 uint8_t *out, uint32_t *primary)
{
    if (!primary || (n && (!src || !sa || !out))) return -1;
    if (!n) { *primary = 0; return 0; }

    /* The sentinel suffix comes first. Split the gather at the suffix
     * whose predecessor is the omitted sentinel, so both loops store to
     * contiguous, fixed-offset destinations. Guard the final slot if the
     * caller incorrectly supplied no zero offset. */
    out[0] = src[n-1];
    uint32_t i = 0;
    while (i < n-1 && sa[i]) {
        uint32_t offset = sa[i];
        if (offset >= n) return -1;
        out[i+1] = src[offset-1];
        ++i;
    }
    if (sa[i]) return -1;
    uint32_t gap = ++i;
    for (; i < n; ++i) {
        uint32_t prev = sa[i] - 1u;
        if (prev >= n-1) return -1;
        out[i] = src[prev];
    }
    *primary = gap;
    return 0;
}

size_t kbwt_inverse_bytes(uint32_t n)
{
#if SIZE_MAX <= UINT32_MAX
    if (n > SIZE_MAX / sizeof(uint32_t)) return SIZE_MAX;
#endif
    return (size_t)n * sizeof(uint32_t);
}

/* memcpy lets the caller supply a byte arena without type punning. */
static inline uint32_t kbwt_link(const uint8_t *table, uint32_t row)
{
    uint32_t link;
    memcpy(&link, table + (size_t)row * sizeof link, sizeof link);
    return link;
}

int kbwt_inverse_work(const uint8_t *src, uint32_t n, uint32_t primary,
                      uint8_t *out, void *work, size_t bytes)
{
    if (!n) return primary ? -1 : 0;
    size_t need = kbwt_inverse_bytes(n);
    if (!src || !out || !primary || primary > n || !work ||
        need == SIZE_MAX || bytes < need) return -1;

    uint8_t *table = work;
    uint32_t end[256] = {0};
    for (uint32_t i = 0; i < n; ++i) ++end[src[i]];
    for (unsigned c = 1; c < 256; ++c) end[c] += end[c-1];

    /* First-column ranks 1..n map to compact last-column positions
     * 1..primary-1, 0, primary..n-1. Thus zero closes the LF cycle.
     * Up to 2^24 bytes, recording each row's symbol alongside its link
     * removes a second scattered read from each step of traversal. */
    int packed = n <= (UINT32_C(1) << 24);
    for (uint32_t i = n; i; --i) {
        uint32_t c = src[i-1], row = end[c]--;
        uint32_t link = row == primary ? 0 : row - (row > primary);
        if (packed) link = (link << 8) | c;
        memcpy(table + (size_t)(i-1) * sizeof link, &link, sizeof link);
    }
    uint32_t pos = 0, left = n;
    if (packed) {
        do {
            uint32_t pair = kbwt_link(table, pos);
            pos = pair >> 8;
            out[--left] = (uint8_t)pair;
        } while (pos && left);
    } else {
        do {
            out[--left] = src[pos];
            pos = kbwt_link(table, pos);
        } while (pos && left);
    }
    return (left || pos) ? -1 : 0;
}

int kbwt_inverse(const uint8_t *src, uint32_t n, uint32_t primary, uint8_t *out)
{
    if (!n) return primary ? -1 : 0;
    if (!src || !out || !primary || primary > n) return -1;
    size_t bytes = kbwt_inverse_bytes(n);
    if (bytes == SIZE_MAX) return -1;
    void *work = malloc(bytes);
    if (!work) return -1;
    int result = kbwt_inverse_work(src, n, primary, out, work, bytes);
    free(work);
    return result;
}

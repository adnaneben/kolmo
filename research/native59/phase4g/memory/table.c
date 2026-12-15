/* SPDX-License-Identifier: Apache-2.0
 * Include only the production prefix through the table implementation.
 * Rename the CRC symbol to leave the stock P4X1 CRC linked as usual. */
#define kolmo_crc32c table_crc32c
#include "table-prefix.h"
#include <assert.h>
_Static_assert(KOLMO_BWT_STATIC_PCT == 0, "No optional static QLFC");

void table_start(void *p, size_t cap) {
    assert(!arena && !zs_n && !outstanding && p);
    arena = p;
    limit = cap;
    offset = 0;
}
size_t table_encode(const uint8_t *raw, size_t n, uint8_t *t) {
    unsigned modes = 0;
    int64_t z = tbl2_encode(raw, n, ',', 4, 0, NULL, t, &modes);
    assert(z > 0 && (size_t)z <= n + TBL_SLACK(n) - 64);
    return (size_t)z;
}
int table_decode(const uint8_t *t, size_t z, uint8_t *raw, size_t n) {
    return tbl2_decode(t, z, ',', raw, n);
}
size_t table_stop(size_t *cached) {
    *cached = 0;
    for (int i = 0; i < zs_n; ++i)
        *cached += sizeof(zs_hdr) + zs_cache[i].h->cap;
    assert(*cached <= offset && offset <= limit);
    zs_trim();
    assert(!outstanding && !zs_n);
    arena = NULL;
    return offset;
}

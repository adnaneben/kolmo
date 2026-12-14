/* SPDX-License-Identifier: Apache-2.0 */
#include "portfolio.h"
#include <stdlib.h>
#include <string.h>

enum { PREDICT = 4 };

size_t x4_portfolio_encode_heap(const uint8_t *x, size_t n, int threads) {
    size_t room = x4_preferred(n);
    if (!x || !room || threads < 1 || threads > 16) return SIZE_MAX;
    size_t a = x4_encode_heap(x, n, PREDICT, threads, room);
    size_t b = x4_encode_heap(x, n, X4_MODEL, threads, room);
    size_t peak = a > b ? a : b;
    return room > (SIZE_MAX - peak) / 2 ? SIZE_MAX : 2 * room + peak;
}

size_t x4_portfolio_pack(const uint8_t *x, size_t n, uint8_t *out, size_t cap,
                         int threads, size_t budget) {
    if (!out || cap < X4_HEADER) return 0;
    size_t need = x4_portfolio_encode_heap(x, n, threads);
    if (need == SIZE_MAX || need > budget) return 0;
    size_t room = x4_preferred(n);
    uint8_t *a = malloc(2 * room);
    if (!a) return 0;
    uint8_t *b = a + room;
    /* Budget each inner call after reserving both full output slices.
     * Caller capacity influences only whether the final copy can succeed. */
    size_t scratch = need - 2 * room;
    size_t za = x4_pack(x, n, a, room, PREDICT, threads, scratch);
    size_t zb = za ? x4_pack(x, n, b, room, X4_MODEL, threads, scratch) : 0;
    size_t z = za < zb ? za : zb;
    if (z > cap) z = 0;
    if (z) memcpy(out, za <= zb ? a : b, z);
    free(a);
    return z;
}

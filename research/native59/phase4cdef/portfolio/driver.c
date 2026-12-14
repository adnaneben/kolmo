/* SPDX-License-Identifier: Apache-2.0 */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include "portfolio.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef NDEBUG
#error Assertions required
#endif

static void verify(const uint8_t *x, size_t n, int audit) {
    size_t cap = x4_bound(n), heap = x4_portfolio_encode_heap(x, n, 1);
    uint8_t *wire = malloc(cap + 1), *raw = malloc(n + 1);
    assert(wire && raw && heap != SIZE_MAX && heap > 0);
    memset(wire, 113, cap + 1);
    assert(!x4_portfolio_pack(x, n, wire, cap, 1, heap - 1));
    for (size_t i = 0; i <= cap; ++i) assert(wire[i] == 113);
    size_t z = x4_portfolio_pack(x, n, wire, cap, 1, heap);
    assert(z >= X4_HEADER && z <= cap && wire[cap] == 113);
    size_t d = x4_decode_heap(wire, z, n, 1);
    assert(d != SIZE_MAX);
    if (d) assert(x4_unpack(wire, z, raw, n, 1, d - 1));
    raw[n] = 75;
    assert(!x4_unpack(wire, z, raw, n, 1, d) && raw[n] == 75 && !memcmp(x, raw, n));
    if (audit) {
        uint8_t *tight = malloc(z + 1);
        assert(tight);
        memset(tight, 49, z + 1);
        assert(!x4_portfolio_pack(x, n, tight, z - 1, 1, heap));
        for (size_t i = 0; i <= z; ++i) assert(tight[i] == 49);
        assert(x4_portfolio_pack(x, n, tight, z, 1, heap) == z);
        assert(!memcmp(wire, tight, z) && tight[z] == 49);
        free(tight);
    }
    printf("%zu %zu %zu %zu %d\n", n, z, heap, d, wire[4] - 1);
    assert(fwrite(wire, 1, z, stdout) == z);
    assert(fwrite(raw, 1, n, stdout) == n);
    free(wire);
    free(raw);
}
int main(int argc, char **argv) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    assert(argc == 2 || argc == 3);
    FILE *f = fopen(argv[1], "rb");
    assert(f && !fseek(f, 0, SEEK_END));
    long n = ftell(f);
    assert(n >= 0 && n <= X4_MAX && !fseek(f, 0, SEEK_SET));
    uint8_t *x = malloc((size_t)n + 1);
    assert(x && fread(x, 1, n, f) == (size_t)n && !fclose(f));
    assert(x4_portfolio_encode_heap(x, X4_MAX + 1, 1) == SIZE_MAX);
    assert(x4_portfolio_encode_heap(x, n, 17) == SIZE_MAX);
    verify(x, n, argc == 3);
    free(x);
    return 0;
}

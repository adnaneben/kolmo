/* SPDX-License-Identifier: Apache-2.0
 * Standalone boundary replay. Interpose only the candidate's allocation.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef NDEBUG
#error Assertions required
#endif
static int fail;
static void *test_alloc(size_t count, size_t width) {
    return fail ? NULL : calloc(count, width);
}
#define calloc test_alloc
#include "c.c"
#undef calloc

static size_t accepts, declines, truncations, mutations, same_output;
static void check(const uint8_t *x, size_t n) {
    uint8_t *body = malloc(n + 1), *dst = malloc(n + 1), *guard = malloc(n + 1);
    assert(body && dst && guard);
    memset(guard, 0xcd, n + 1);
    memcpy(dst, guard, n + 1);
    memcpy(body, guard, n + 1);
    size_t z = i4c_enc(x, n, body, n);
    assert(!memcmp(body + z, guard + z, n + 1 - z));
    if (!z) {
        declines++;
        goto done;
    }
    accepts++;
    assert(z < n);
    assert(!i4c_enc(x, n, dst, z - 1) && !memcmp(dst, guard, n + 1));
    fail = 1;
    assert(!i4c_enc(x, n, dst, z) && !memcmp(dst, guard, n + 1));
    assert(i4c_dec(body, z, dst, n) && !memcmp(dst, guard, n + 1));
    fail = 0;
    assert(i4c_enc(x, n, dst, z) == z && !memcmp(body, dst, n + 1));
    memcpy(dst, guard, n + 1);
    assert(i4c_dec(body, z, dst, n - 1) && !memcmp(dst, guard, n + 1));
    assert(i4c_dec(body, z, dst, n + 1) && !memcmp(dst, guard, n + 1));
    assert(i4c_dec(body, z + 1, dst, n) && !memcmp(dst, guard, n + 1));
    for (size_t k = 0; k < z; k++) {
        if (z > 80 && k >= 12 && k != z - 1) continue;
        assert(i4c_dec(body, k, dst, n) && !memcmp(dst, guard, n + 1));
        truncations++;
    }
    if (n <= 1024) {
        for (size_t k = 0; k < 8 * z; k++) {
            uint8_t bit = (uint8_t)(1u << (k % 8));
            body[k / 8] ^= bit;
            if (i4c_dec(body, z, dst, n)) assert(!memcmp(dst, guard, n + 1));
            else {
                assert(!memcmp(dst, x, n) && dst[n] == guard[n]);
                same_output++;
                memcpy(dst, guard, n + 1);
            }
            mutations++;
            body[k / 8] ^= bit;
        }
    }
    assert(!i4c_dec(body, z, dst, n) && !memcmp(dst, x, n) && dst[n] == guard[n]);
done:
    free(body);
    free(dst);
    free(guard);
}

int main(void) {
    uint8_t *x = malloc(LIMIT);
    assert(x);
    memset(x, 0x75, LIMIT);
    assert(!i4c_enc(NULL, 64, x, 64) && !i4c_enc(x, 64, NULL, 64));
    assert(i4c_dec(NULL, 12, x, 64) && i4c_dec(x, 12, NULL, 64));
    uint8_t dst[65] = {0};
    assert(!i4c_enc(x, LIMIT + 1, dst, 64) && i4c_dec(x, 12, dst, LIMIT + 1));
    for (size_t n = 0; n < 17; n++) check(x, n);
    check(x, LIMIT);
    x[0] = 1;
    x[128] = 2;
    x[257] = 3;
    x[16641] = 4;
    x[33026] = 5;
    check(x, 33027);
    for (unsigned n = 1; n < 10; n++) {
        for (unsigned i = 0; i < 169; i++)
            x[i] = (uint8_t)(i % (n + 1) == 0 ? i + 1 : 19);
        check(x, 169);
        for (unsigned i = 1; i < 169; i++)
            x[i] = (uint8_t)(x[i - 1] + 237 + (i % (n + 1) == 0));
        check(x, 169);
    }
    free(x);
    printf("accepts=%zu declines=%zu truncations=%zu flips=%zu same_output=%zu\n",
           accepts, declines, truncations, mutations, same_output);
    return 0;
}

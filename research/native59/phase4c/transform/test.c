/* SPDX-License-Identifier: Apache-2.0 */
#include "transform.h"
#include "indep.h"
#include <assert.h>
#ifdef NDEBUG
#error "Test assertions required: the checks and their CSV columns live inside assert()"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_N = 1 << 22, BITS = 12 };
typedef int (*Inverse)(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
static Inverse const methods[] = {c4_single, c4_inverse};

static void binary(uint8_t *p, int n, unsigned v) {
    for (int j = 0; j < n; ++j) p[j] = (v >> j) & 1 ? 255 : 0;
}
static unsigned pack(const uint8_t *p, int n) {
    unsigned v = 0;
    for (int i = 0; i < n; ++i) v |= !!p[i] << i;
    return v;
}
static void exhaustive(void) {
    static int originals[1 << BITS][BITS + 1];
    uint8_t src[BITS], col[BITS], got[BITS + 2];
    int32_t a[BITS + 3], primary;
    for (int n = 0; n <= BITS; ++n) {
        unsigned valid = 0, invalid = 0, b4_extra = 0;
        for (unsigned v = 0; v < (1u << n); ++v) {
            binary(src, n, v);
            assert(!indep_oracle_sa(src, a, n));
            indep_oracle_bwt_from_sa(src, a, n, MAX_N, col, &primary);
            originals[pack(col, n)][primary] = (int)v + 1;
        }
        for (unsigned v = 0; v < (1u << n); ++v) {
            binary(col, n, v);
            for (int32_t p = !!n; p <= n; ++p) {
                int expect = originals[v][p];
                originals[v][p] = 0;
                int rc = b4_inverse(col, got, a, n, MAX_N, &p, 1);
                if (expect) {
                    ++valid;
                    binary(src, n, expect - 1);
                    assert(!rc && !memcmp(src, got, n));
                } else {
                    ++invalid;
                    b4_extra += !rc;
                }
                for (int j = 0; j < 2; ++j) for (int alias = 0; alias < 2; ++alias) {
                    got[0] = got[n+1] = 73;
                    a[0] = a[n+2] = 999;
                    if (alias) memcpy(got + 1, col, n);
                    rc = methods[j](alias ? got + 1 : col, got + 1, a + 1, n, MAX_N, &p, 1);
                    assert(rc == (expect ? 0 : -1));
                    assert(!expect || !memcmp(got + 1, src, n));
                    assert(got[0] == 73 && got[n+1] == 73 && a[0] == 999 && a[n+2] == 999);
                }
            }
        }
        assert(valid == 1u << n);
        printf("binary,%d,%u,%u,%u,,,pass\n", n, valid, invalid, b4_extra);
    }
}

static uint32_t state = 0xab416c3bu;
static uint32_t random_word(void) {
    state ^= state << 13;
    state ^= state >> 17;
    return state ^= state << 5;
}
static void differential(int n, int d, int pattern) {
    int32_t *a = malloc(sizeof(*a) * (n + 3)), row;
    uint8_t *src = malloc(n), *col = malloc(n), *out = malloc(n + 2);
    assert(a && src && col && out);
    for (int i = 0; i < n; ++i) {
        unsigned v = pattern == 0 ? random_word() % d :
                     pattern == 1 ? (unsigned)(i % d) :
                     pattern == 2 ? (unsigned)((i & 1) ? i >> 1 : i >> 9) :
                     pattern == 3 ? ((i & 511) ? 255 : random_word() & 255) :
                     (unsigned)((i & 1) ? i >> 1 : 0);
        src[i] = (uint8_t)v;
    }
    if (pattern >= 5) src[n-2] = src[n-3];
    if (pattern == 5) src[n-1] = src[n-3];
    unsigned char seen[65536] = {0};
    unsigned live = 0;
    for (int i = 1; i < n; ++i) {
        unsigned key = src[i-1] * 256u + src[i];
        live += !seen[key];
        seen[key] = 1;
    }
    if (pattern >= 4) assert(live == 511u + (unsigned)(pattern - 4));
    assert(!b4_forward(src, col, a, n, MAX_N, &row, 1));
    assert(!b4_inverse(col, out, a, n, MAX_N, &row, 1) && !memcmp(src, out, n));
    for (int j = 0; j < 2; ++j) for (int alias = 0; alias < 2; ++alias) {
        if (alias) memcpy(out + 1, col, n);
        a[0] = a[n + 2] = -189;
        out[0] = out[n + 1] = 43;
        assert(!methods[j](alias ? out + 1 : col, out + 1, a + 1, n, MAX_N, &row, 1));
        assert(!memcmp(out + 1, src, n));
        assert(a[0] == -189 && a[n + 2] == -189 && out[0] == 43 && out[n + 1] == 43);
    }
    /* Force the primary to the first destination so even a wide
     * directory walk must reject after entering the absorbing rank. */
    int32_t bad = 1;
    for (int i = 0; i < n; ++i) bad += col[i] < col[0];
    assert(bad != row);
    int extra = b4_inverse(col, out, a, n, MAX_N, &bad, 1) == 0;
    for (int j = 0; j < 2; ++j) for (int alias = 0; alias < 2; ++alias) {
        if (alias) memcpy(out + 1, col, n);
        assert(methods[j](alias ? out + 1 : col, out + 1, a + 1, n, MAX_N, &bad, 1) == -1);
    }
    const char *arm = (d > 16 && 4*d*d > n) ? "single" : live <= 512 ? "labels" : "directory";
    printf("generated_%d_d%d,%d,1,1,%d,%u,%s,pass\n", pattern, d, n, extra, live, arm);
    free(a); free(src); free(col); free(out);
}

static void arguments(void) {
    uint8_t x[8] = {0}, y[8];
    int32_t a[9], p[4] = {8, 6, 4, 2};
    for (int j = 0; j < 2; ++j) {
        Inverse m = methods[j];
        assert(m(NULL, y, a, 8, MAX_N, p, 1) == -1);
        assert(m(x, NULL, a, 8, MAX_N, p, 1) == -1);
        assert(m(x, y, NULL, 8, MAX_N, p, 1) == -1);
        assert(m(x, y, a, 8, MAX_N, NULL, 1) == -1);
        assert(m(x, y, a, 0, MAX_N, p, 1) == -1);
        assert(m(x, y, a, -1, MAX_N, p, 1) == -1);
        assert(m(x, y, a, B4_MAX + 1, MAX_N, p, 1) == -1);
        assert(m(x, y, a, 8, 3, p, 1) == -1);
        assert(!m(x, y, a, 8, 2, p, 1) && !memcmp(x, y, 8));
        for (int32_t row = -1; row <= 9; ++row)
            assert(m(x, y, a, 8, 8, &row, 1) == (row == 8 ? 0 : -1));
    }
}

int main(void) {
    puts("fixture,n,canonical,invalid,b4_noncanonical_accepted,live_pairs,expected_arm,result");
    arguments();
    exhaustive();
    differential(1155, 17, 1);
    differential(1156, 17, 1);
    differential(1157, 17, 1);
    differential(8192, 22, 0);
    differential(8193, 23, 0);
    differential(262143, 256, 1);
    differential(262144, 256, 1);
    differential(262145, 256, 2);
    for (int i = 4; i <= 6; ++i) differential(262144, 256, i);
    differential(262656, 256, 3);
    differential(MAX_N - 1, 256, 0);
    differential(MAX_N, 256, 2);
    differential(MAX_N, 1, 1);
    return 0;
}

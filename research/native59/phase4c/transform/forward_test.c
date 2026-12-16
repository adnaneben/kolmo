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

enum { CAP = 1 << 22 };
static uint32_t state = 0x44ca3f91u;
static uint32_t draw(void) {
    state ^= state << 13;
    state ^= state >> 17;
    return state ^= state << 5;
}

static void compare(const uint8_t *x, int n, int step, int alias) {
    size_t words = ((size_t)n + 2) * sizeof(int32_t);
    int count = n ? 1 + (n - 1) / step : 1;
    int32_t *a = malloc(words), *b = malloc(words);
    int32_t *p = malloc((count + 1) * sizeof(*p)), *q = malloc(count * sizeof(*q));
    uint8_t *col = malloc(n + 1), *out = malloc(n + 1);
    assert(a && b && p && q && col && out);
    a[0] = a[n+1] = 471;
    if (n <= 8192) assert(!indep_oracle_sa(x, b, n));
    else assert(!b4_sa(x, b, n, 1));
    assert(!c4_sa(x, a + 1, n, 1));
    assert(!memcmp(a + 1, b, (size_t)n * sizeof(*a)));
    indep_oracle_bwt_from_sa(x, b, n, step, col, q);
    if (alias) memcpy(out, x, n);
    out[n] = 49;
    p[count] = -55;
    assert(!c4_forward(alias ? out : x, out, a + 1, n, step, p, 1));
    assert(out[n] == 49 && p[count] == -55 && a[0] == 471 && a[n+1] == 471);
    assert(!memcmp(col, out, n) && !memcmp(p, q, count * sizeof(*p)));
    assert(!b4_inverse(out, out, b, n, step, p, 1) && !memcmp(x, out, n));
    if (step >= n)
        assert(!c4_inverse(col, col, b, n, step, p, 1) && !memcmp(x, col, n));
    free(a); free(b); free(p); free(q); free(col); free(out);
}

static void exhaustive(void) {
    uint8_t x[16];
    int32_t a[16], r[9];
    assert(c4_sa(NULL, a, 1, 1) == -1);
    assert(c4_sa(x, NULL, 1, 1) == -1);
    assert(c4_sa(x, a, -1, 1) == -1);
    assert(c4_sa(x, a, B4_MAX + 1, 1) == -1);
    assert(c4_forward(x, x, a, 1, 5, r, 1) == -1);
    assert(c4_forward(x, NULL, a, 1, 2, r, 1) == -1);
    assert(c4_forward(x, x, a, 1, 2, NULL, 1) == -1);
    unsigned cases = 0;
    for (int n = 0; n <= 14; ++n) for (unsigned v = 0; v < 1u << n; ++v) {
        for (int i = 0; i < n; ++i) x[i] = ((v >> i) & 1) ? 0 : 255;
        compare(x, n, 2 << (v % 5), (v + n) & 1);
        ++cases;
    }
    printf("binary,0-14,%u,pass\n", cases);
}
static void periodic(void) {
    uint8_t x[1024];
    int cases = 0;
    for (int p = 1; p <= 128; ++p) {
        for (int i = 0; i < p; ++i) x[i] = (uint8_t)(draw() % 7);
        for (int i = p; i < 8 * p; ++i) x[i] = x[i-p];
        for (int j = -1; j <= 1; ++j) {
            compare(x, 2 * p + j, 32, 1);
            ++cases;
        }
        compare(x, 8 * p - 1, CAP, 0);
        x[8 * p - 2] ^= 255;
        compare(x, 8 * p - 1, CAP, 1);
        cases += 2;
    }
    printf("periodic_and_near,1-1023,%d,pass\n", cases);
}
static void generated(int n, int mode) {
    uint8_t *x = malloc(n);
    assert(x);
    for (int i = 0; i < n; ++i) {
        uint32_t v = draw();
        x[i] = (uint8_t)(mode == 0 ? v : mode == 1 ? v & 3 :
            mode == 2 ? ((i & 1) ? 240 : (v & 31)) :
            mode == 3 ? (unsigned)(i % 253) :
            mode == 4 ? (unsigned)(i == n/2) : (i % 31 ? 255 : v));
    }
    compare(x, n, n > 8192 ? CAP : 1024, (mode + n) & 1);
    printf("generated_%d,%d,1,pass\n", mode, n);
    free(x);
}
int main(void) {
    puts("family,n,comparisons,result");
    exhaustive();
    periodic();
    for (int m = 0; m < 6; ++m) {
        generated(4095 + m, m);
        generated(65536 + m, m);
    }
    generated(1 << 18, 2);
    generated(CAP, 3);
    generated(CAP, 0);
    return 0;
}

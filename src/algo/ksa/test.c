/* Standalone differential tests for KSA. Apache-2.0. */
#include "ksa.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_N = 65537 };
static uint8_t data[MAX_N];
static uint32_t actual[MAX_N], expected[MAX_N], length, cases;

static int cmp(const void *lhs, const void *rhs) {
    uint32_t a = *(const uint32_t *)lhs, b = *(const uint32_t *)rhs;
    int r = memcmp(data+a, data+b, length - (a > b ? a : b));
    return r ? r : (a < b) - (a > b);
}

static void induced_check(uint32_t n) {
    size_t bytes = ksa_induced_bytes(n);
    void *mem = malloc(bytes);
    if (bytes) {
        actual[0] = 1234;
        assert(ksa_induced(data,n,actual,mem,bytes-1) != 0);
        assert(ksa_induced(data,n,actual,(uint8_t *)mem+1,bytes) != 0);
        assert(actual[0] == 1234);
    }
    assert(ksa_induced(data,n,actual,mem,bytes) == 0);
    free(mem);
    assert(memcmp(actual,expected,n*sizeof(*actual)) == 0);
}

static void check(uint32_t n) {
    length = n;
    for (uint32_t i = 0; i < n; ++i) expected[i] = i;
    qsort(expected, n, sizeof(*expected), cmp);
    assert(ksa_build(data, n, actual) == 0);
    assert(memcmp(actual, expected, n * sizeof(*actual)) == 0);
    induced_check(n);
    ++cases;
}

int main(void) {
    assert(ksa_build(NULL, 0, NULL) == 0);
    assert(ksa_build(NULL, 1, actual) != 0);
    assert(ksa_build(data, 1, NULL) != 0);
    for (uint32_t n = 0, bound = 1; n <= 9; ++n, bound *= 3) {
        for (uint32_t x = 0; x < bound; ++x) {
            uint32_t y = x;
            for (uint32_t j = 0; j < n; ++j, y /= 3)
                data[j] = (uint8_t[]){0,1,255}[y % 3];
            check(n);
        }
    }
    uint32_t seed = 123456789;
    for (uint32_t n = 1; n <= 1025; ++n) {
        for (uint32_t i = 0; i < n; ++i) data[i] = (uint8_t)(i % 7);
        check(n);
        for (uint32_t i = 0; i < n; ++i) {
            seed = 1664525u * seed + 1013904223u;
            data[i] = (uint8_t)((seed >> 24) & (n % 2 ? 3 : 255));
        }
        check(n);
    }
    for (uint32_t i = 0; i < MAX_N; ++i) {
        seed = 1664525u * seed + 1013904223u;
        data[i] = (uint8_t)(seed >> 24);
    }
    check(65535); check(65536); check(65537);
    memset(data, 0, sizeof(data));
    assert(ksa_build(data, MAX_N, actual) == 0);
    for (uint32_t i = 0; i < MAX_N; ++i) assert(actual[i] == MAX_N-1-i);
    memcpy(expected,actual,sizeof(expected));
    induced_check(MAX_N);
    assert(ksa_induced_bytes(UINT32_MAX)==SIZE_MAX);
    assert(ksa_induced_bytes(1u<<27)==(144u<<20));
    assert(ksa_induced(NULL,0,NULL,NULL,0)==0);
    assert(ksa_induced(NULL,1,actual,NULL,0)!=0);
    for (unsigned kind=0;kind<16;++kind) {
        for (uint32_t i=0;i<MAX_N;++i) {
            seed=1664525u*seed+1013904223u;
            uint8_t c=(uint8_t)(seed>>24);
            data[i] = kind<8 ? (i&1 ? c >> kind : 255) :
                      kind<14 ? (c >> (kind-8)) :
                      kind==14 ? (i%3u == 0) : (i&1 ? 127 : 0);
        }
        assert(ksa_build(data,MAX_N,expected)==0);
        induced_check(MAX_N);
    }
    /* Dense turn lists, long ties and nested naming/renaming. */
    for (unsigned trial=0;trial<256;++trial) {
        uint32_t n = 1024 + trial*7;
        for (uint32_t i=0;i<n;++i) {
            seed=1664525u*seed+1013904223u;
            unsigned parity=0;
            for (uint32_t j=i; j; j &= j-1) parity ^= 1u;
            uint8_t c = (uint8_t)(seed>>24);
            data[i] = trial%3==0 ? (c<3 ? 31u : i % (trial+1)) :
                      trial%3==1 ? (i&1 ? (i/2) % (trial+1) : 255u) :
                      (c<2 ? 2u : parity);
        }
        assert(ksa_build(data,n,expected)==0);
        induced_check(n);
    }
    printf("KSA: %u qsort and 273 additional induced-sort checks passed\n", cases);
    return 0;
}

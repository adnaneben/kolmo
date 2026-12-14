/* SPDX-License-Identifier: Apache-2.0 */
#include "refine.h"
#include "../ksa.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_N = 16385 };
static uint8_t text[MAX_N];
static uint32_t a[MAX_N], b[MAX_N], m;
static int compare(const void *x, const void *y) {
    uint32_t i = *(const uint32_t *)x, j = *(const uint32_t *)y;
    int r = memcmp(text+i,text+j,m - (i > j ? i : j));
    return r ? r : (i < j) - (i > j);
}

static void check(uint32_t n) {
    size_t nr = ksa_refine_bytes(n);
    size_t ni = ksa_induced_bytes(n);
    void *work = malloc(nr);
    if (n >= 2) {
        assert(work && nr == 4u*n);
        a[0] = UINT32_MAX;
        assert(ksa_refine(text,n,a,work,nr-1) == -1);
        assert(ksa_refine(text,n,a,(uint8_t *)work+1,nr) == -1);
        assert(a[0] == UINT32_MAX);
    }
    assert(!ksa_refine(text,n,a,work,nr));
    free(work);
    work = malloc(ni);
    assert(!ksa_induced(text,n,b,work,ni));
    free(work);
    assert(!memcmp(a,b,n*sizeof(*a)));
    if (n <= 257) {
        m = n;
        for (uint32_t i = 0; i < n; ++i) b[i] = i;
        qsort(b,n,sizeof(*b),compare);
        assert(!memcmp(a,b,n*sizeof(*a)));
    }
}

int main(void) {
    assert(ksa_refine_bytes(UINT32_MAX) == SIZE_MAX);
    assert(ksa_refine_bytes(1u<<27) == (512u<<20));
    assert(ksa_refine(NULL,0,NULL,NULL,0) == 0);
    assert(ksa_refine(NULL,1,a,NULL,0) == -1);
    assert(ksa_refine(text,1,NULL,NULL,0) == -1);
    for (unsigned n = 0, bound = 1; n <= 7; ++n, bound *= 3)
        for (unsigned w = 0; w < bound; ++w) {
            unsigned q = w;
            for (unsigned j = 0; j < n; ++j, q /= 3)
                text[j] = (uint8_t[]){0,128,255}[q%3];
            check(n);
        }
    uint32_t seed = 9;
    for (unsigned n = 8; n <= 257; ++n) {
        for (unsigned j = 0; j < n; ++j) {
            seed = seed * 1664525u + 1013904223u;
            text[j] = (uint8_t)((seed >> 24) & (n & 1 ? 7 : 255));
        }
        check(n);
    }
    for (unsigned j = 0; j < MAX_N; ++j) text[j] = (uint8_t)(j%11);
    check(MAX_N);
    memset(text,255,sizeof(text));
    check(MAX_N-1);
    puts("KSA refinement: 3530 naive and 3532 SA-IS comparisons passed");
}

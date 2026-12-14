/* Standalone scalar checks. SPDX-License-Identifier: Apache-2.0 */
#include "kbwt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t text[1024], last[1024], back[1024];
static uint32_t sa[1024], length;
static uint8_t arena[4 * sizeof(text) + 2];

/* Reference inversion on tiny inputs: count the number of strictly
 * smaller bytes and earlier equal bytes, working in full row indices. */
static int invert_slow(const uint8_t *src, uint32_t n, uint32_t p, uint8_t *out)
{
    uint32_t row = 0;
    for (uint32_t i = n; i; --i) {
        if (row == p) return -1;
        uint32_t at = row - (row > p), next = 1;
        uint8_t c = src[at];
        for (uint32_t j = 0; j < n; ++j)
            next += src[j] < c || (src[j] == c && j < at);
        out[i-1] = c;
        row = next;
    }
    return row == p ? 0 : -1;
}

static void boundary(uint32_t n)
{
    size_t bytes = kbwt_inverse_bytes(n);
    uint8_t *src = malloc(n), *dst = malloc(n), *work = malloc(bytes);
    assert(src && dst && work);
    /* For A...AB the nonempty suffixes are already ordered, and
     * rotating the last byte to the front gives the compact column. */
    memset(src, 'A', n);
    src[0] = 'B';
    assert(kbwt_inverse_work(src,n,1,dst,work,bytes-1));
    assert(!kbwt_inverse_work(src,n,1,dst,work,bytes));
    assert(dst[n-1]=='B' && !memcmp(src+1,dst,n-1));
    src[0] = 'A';
    assert(!kbwt_inverse_work(src,n,n,dst,work,bytes));
    assert(!memcmp(dst,src,n));
    assert(kbwt_inverse_work(src,n,n-1,dst,work,bytes));
    free(work); free(dst); free(src);
}

/* Independent oracle: compare the actual suffixes, shortest prefix first. */
static int compare(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    int order = memcmp(text+x, text+y, length-(x > y ? x : y));
    return order ? order : (x < y) - (x > y);
}

static void check(uint32_t n)
{
    uint32_t p;
    length = n;
    for (uint32_t i = 0; i < n; ++i) sa[i] = i;
    qsort(sa, n, sizeof(*sa), compare);
    assert(!kbwt_forward(text,n,sa,last,&p));
    assert(p && p <= n && sa[p-1] == 0);
    assert(last[0] == text[n-1]);
    for (uint32_t i = 0; i < n; ++i)
        if (sa[i]) assert(last[i+1-(i+1>p)] == text[sa[i]-1]);
    assert(!kbwt_inverse(last,n,p,back));
    assert(!memcmp(text,back,n));
    size_t bytes = kbwt_inverse_bytes(n);
    assert(bytes == 4u*n);
    arena[0]=arena[bytes+1]=0x55;
    assert(!kbwt_inverse_work(last,n,p,back,arena+1,bytes));
    assert(arena[0]==0x55 && arena[bytes+1]==0x55);
    assert(!memcmp(text,back,n));
    assert(kbwt_inverse_work(last,n,p,back,arena+1,bytes-1));
}

int main(void)
{
    uint32_t p;
    assert(!kbwt_forward(NULL,0,NULL,NULL,&p) && p == 0);
    assert(!kbwt_inverse(NULL,0,0,NULL));
    assert(!kbwt_inverse_work(NULL,0,0,NULL,NULL,0));
    assert(kbwt_inverse_work(text,1,1,back,NULL,4));
    assert(kbwt_inverse_bytes(0)==0);
#if SIZE_MAX <= UINT32_MAX
    assert(kbwt_inverse_bytes(UINT32_MAX)==SIZE_MAX);
#else
    assert(kbwt_inverse_bytes(UINT32_MAX)==(size_t)4*UINT32_MAX);
#endif
    assert(kbwt_inverse(NULL,0,1,NULL));
    memcpy(text,"banana",6);
    check(6);
    assert(!memcmp(last,"annbaa",6) && sa[3] == 0);
    assert(!kbwt_inverse(last,6,4,back) && !memcmp(back,"banana",6));

    /* A valid column plus primary maps uniquely back to a string. Count
     * all valid pairs over a tiny alphabet to exercise cycle rejection. */
    uint32_t count = 1;
    for (uint32_t n = 1; n <= 9; ++n) {
        count *= 3;
        uint32_t valid = 0;
        for (uint32_t v = 0; v < count; ++v) {
            uint32_t t = v;
            for (uint32_t i = 0; i < n; ++i, t /= 3)
                text[i] = (uint8_t)((t % 3)*255/2);
            check(n);
            for (uint32_t k = 1; k <= n; ++k) {
                uint8_t oracle[9];
                int result = kbwt_inverse_work(text,n,k,back,arena,4*n);
                assert(result == invert_slow(text,n,k,oracle));
                if (!result) {
                    assert(!memcmp(back,oracle,n));
                    ++valid;
                }
            }
        }
        assert(valid == count);
    }
    uint32_t seed = 49;
    for (unsigned j = 0; j < 128; ++j) {
        for (unsigned i = 0; i < sizeof(text); ++i) {
            seed = seed * 1664525u + 1013904223u;
            text[i] = (uint8_t)(seed >> 24);
        }
        check(sizeof(text));
    }
    memset(text,255,sizeof(text));
    check(sizeof(text));
    assert(kbwt_inverse(last,2,0,back));
    assert(kbwt_inverse(last,2,3,back));
    assert(kbwt_inverse(last,2,1,back));
    assert(kbwt_forward(text,2,(uint32_t[]){0,0},last,&p));
    assert(kbwt_forward(text,2,(uint32_t[]){1,1},last,&p));
    assert(kbwt_forward(text,2,(uint32_t[]){0,2},last,&p));
    boundary(1u << 24);
    boundary((1u << 24) + 1);
    puts("KBWT scalar and bounded checks passed");
}

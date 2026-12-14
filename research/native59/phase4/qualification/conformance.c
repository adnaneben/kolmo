/* SPDX-License-Identifier: Apache-2.0
 * Conformance only. No codec registration. The c18 slot in #149 exercises
 * the N3 contract against its own streams, never against production frames. */
#include "pipeline.h"
#include "indep.h"
#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static int encode(const uint8_t *in,uint8_t *out,size_t cap,int n,
                  const indep_bwt_params *p,int threads) {
    (void)p;
    (void)threads;
    if (n<0 || n>P3_LIMIT) return -1;
    size_t a=p3_auto_enc_bytes((size_t)n),z=0;
    uint8_t *arena=malloc(a?a:1);
    if (!arena) return -2;
    int rc=p3_pack_sampled(in,(size_t)n,out,cap,&z,arena,a,7,0);
    free(arena);
    /* With N+24 available, failure must fail the test rather than be
     * counted as two matching declines. */
    if (cap>=(size_t)n+P3_HEADER) assert(!rc && z>=P3_HEADER);
    return rc?-3:(int)z;
}

static int decode(const uint8_t *in,size_t len,uint8_t *out,int n,int threads) {
    (void)threads;
    if (n<0 || n>P3_LIMIT) return -1;
    size_t b=p3_sampled_dec_bytes((size_t)n);
    uint8_t *arena=malloc(b?b:1);
    if (!arena) return -2;
    int rc=p3_unpack(in,len,out,(size_t)n,arena,b);
    free(arena);
    return rc?-6:0;
}

/* The historical KSA declaration is wider. Restrict *every* entry point
 * using it to the verified bound before invoking that code. */
#define indep_candidate historical_stages
#include "../../adapter/candidate.c"
#undef indep_candidate

static int sa(const uint8_t *src,int32_t *out,int32_t n,int t) {
    return n>P3_LIMIT?-1:candidate_sa(src,out,n,t);
}
static int32_t forward(const uint8_t *src,uint8_t *out,int32_t *scratch,int32_t n,
                       int32_t r,int32_t *rows,int32_t t) {
    return n>P3_LIMIT?-1:candidate_forward(src,out,scratch,n,r,rows,t);
}
static int32_t inverse(const uint8_t *src,uint8_t *out,int32_t *scratch,int32_t n,
                       int32_t r,const int32_t *rows,int32_t t) {
    return n>P3_LIMIT?-1:candidate_inverse(src,out,scratch,n,r,rows,t);
}

const indep_impl *indep_candidate(void) {
    static const indep_impl c={
        .name="KSA + KBWT (<=128 MiB), N3 sampled via c18 slot, serial",
        .sa=sa,.bwt_aux=forward,.unbwt_aux=inverse,
        .c18_compress=encode,.c18_decompress=decode
    };
    uint8_t x=0,y=17;
    int32_t a=123,i=1;
    assert(sa(&x,&a,P3_LIMIT+1,1)==-1 && a==123);
    assert(forward(&x,&y,&a,P3_LIMIT+1,2,&i,1)==-1 && y==17);
    assert(inverse(&x,&y,&a,P3_LIMIT+1,2,&i,1)==-1 && y==17);
    return &c;
}

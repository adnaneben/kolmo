/* SPDX-License-Identifier: Apache-2.0 */
#include "trial.h"
#include "krange/krange.h"
#include "klzp/klzp.h"
#include "ksa/ksa.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned layouts, masks, ties;

/* Check all live intervals using direct offsets in a widened domain.
 * Probe both ways of placing packets, including the transition where the
 * entire packet and trial fit before the column. No large allocation. */
static void layout(uint64_t n,uint64_t m,int predicted) {
    uint64_t enc=n59_enc_bytes(n), dec=n59_dec_bytes(n);
    uint64_t pre=predicted?n*7/8:0;
    assert(m<=(predicted?pre:n));
    uint64_t end=enc-pre;
    uint64_t sa=4*m, col=(sa+7)/8*8, packets=m+m/2;
    assert(col+ksa_induced_bytes((uint32_t)m)<=end);
    assert(col+m<=end);
    assert(packets+n<=col || m+packets+n<=end);
    assert(dec>=packets && dec>=sa+(predicted?m:0));
    if (predicted) {
        assert(end>=klzp_bytes(n));
        assert(dec>=m+klzp_bytes(n));
    }
    assert(enc<=UINT32_MAX && dec<=UINT32_MAX);
    ++layouts;
}

static void bounds(size_t n) {
    layout(n,n,0);
    size_t l=n*7/8;
    layout(n,l,1);
    for (size_t i=0; i<=12; ++i) {
        size_t m=2*n/5+i;
        if(m<=l) layout(n,m,1);
        if(2*n/5>=i) layout(n,2*n/5-i,1);
    }
}

static void choices(const uint8_t *x,size_t n) {
    enum { MAXIMUM=192 };
    uint8_t trials[11][MAXIMUM+N59_HEADER], got[MAXIMUM+N59_HEADER+1];
    uint8_t out[MAXIMUM+1];
    size_t costs[11],z,enc=n59_enc_bytes(n),dec=n59_dec_bytes(n);
    void *e=malloc(enc),*d=malloc(dec);
    assert(n<=MAXIMUM && e && d);
    for (unsigned i=0;i<=10;i++) {
        unsigned mask=i==10?0:1u<<i;
        assert(!n59_pack(x,n,trials[i],n+N59_HEADER,&costs[i],e,enc,mask));
    }
    /* Phase 2 fixed tie order, constant across all admitted subsets. */
    const unsigned order[]={8,0,4,2,6,9,1,5,3,7};
    for (unsigned mask=0;mask<=N59_ALL;mask++) {
        unsigned winner=10;
        for (unsigned j=0;j<10;j++) {
            unsigned i=order[j];
            if (!(mask & (1u<<i))) continue;
            if (costs[i]<costs[winner]) winner=i;
            else if (costs[i]==costs[winner] && costs[i]<costs[10]) ++ties;
        }
        size_t cap=costs[winner];
        memset(e,0x5a,enc);
        got[cap]=0xab;
        assert(!n59_pack(x,n,got,cap,&z,e,enc,mask));
        assert(cap==z && got[cap]==0xab && !memcmp(got,trials[winner],cap));
        out[n]=0x9c;
        assert(!n59_unpack(got,z,out,n,d,dec));
        assert(out[n]==0x9c && !memcmp(x,out,n));
        got[cap-1]=0x11;
        assert(n59_pack(x,n,got,cap-1,&z,e,enc,mask) && !z && got[cap-1]==0x11);
        ++masks;
    }
    free(e); free(d);
}

int main(void) {
    for (unsigned shift=0;shift<=27;shift++)
        for (int d=-9;d<=9;d++) {
            int n=(1<<shift)+d;
            if (n>=0 && n<=N59_MAX) bounds((size_t)n);
        }
    uint8_t x[192]={0};
    choices(x,3);
    choices(x,64);
    for(unsigned i=0;i<sizeof x;i++) x[i]=(uint8_t)(i%7);
    choices(x,sizeof x);
    for(unsigned i=0;i<sizeof x;i++) x[i]=(uint8_t)(i<51?i:i%11);
    choices(x,sizeof x);
    assert(ties);
    /* Repeated output can be a smaller payload but a larger envelope. */
    uint8_t f[27], zeros[3]={0};
    size_t enc=n59_enc_bytes(3),z;
    void *w=malloc(enc);
    assert(w && !n59_pack(zeros,3,f,sizeof f,&z,w,enc,N59_ALL));
    assert(f[3]==4 && z==26);
    free(w);
    printf("%u layouts, %u masks, %u equal-cost comparisons, 3-byte raw vs %zu-byte trial\n",
           layouts,masks,ties,z);
    return 0;
}

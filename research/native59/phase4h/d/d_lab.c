/* SPDX-License-Identifier: Apache-2.0 */
#include "lab.h"

#define D_EVENT(part,start,weight,total,i) note(1+part,start,weight,total,i)
#include "d.c"

/* Compare logical state. Padding bytes in Slot and Event do not matter. */
static int same(const Model *a,const Model *b) {
    if (memcmp(a,b,offsetof(Model,two))) return 0;
    for (size_t i=0;i<16384;i++)
        if (a->two[i].key!=b->two[i].key ||
            memcmp(&a->two[i].hist,&b->two[i].hist,sizeof(Hist))) return 0;
    for (unsigned i=0;i<BATCH;i++)
        if (a->pending[i].x!=b->pending[i].x ||
            a->pending[i].pair!=b->pending[i].pair) return 0;
    return 1;
}

/* Caller gives 16*n+32 bytes for the uncensored study stream. Verify
 * exact restoration and attempt the genuine capped encode separately. */
size_t study(const uint8_t *x,size_t n,uint8_t *y,uint8_t *out,double *stats) {
    size_t cap=16*n+32;
    Model *a=calloc(1,sizeof(Model)+cap), *b=calloc(1,sizeof(Model)+n);
    if (!a || !b) FAIL();
    rawlen=n;
    trace=stats;
    size_t z=process(x,n,0,cap,a);
    double readback[CELLS]={0};
    trace=readback;
    if (!z || !process(a->stage,n,1,z,b) || !same(a,b) ||
        memcmp(stats,readback,sizeof readback) || memcmp(x,b->stage,n)) FAIL();
    memcpy(y,a->stage,z);
    memcpy(out,b->stage,n);
    free(a);
    free(b);
    trace=stats+CELLS;
    uint8_t *actual=malloc(n);
    if (!actual) FAIL();
    size_t issued=h4d_enc(x,n,actual,2*n+4096);
    trace=NULL;
    if ((z<n && (issued!=z || memcmp(y,actual,z) || h4d_dec(actual,z,out,n)))
            || (z>=n && issued)) FAIL();
    free(actual);
    stats[SIZE]=sizeof(Model);
    stats[NBYTES]=(double)issued;
    stats[FINISH]=6;
    return z;
}

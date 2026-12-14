/* SPDX-License-Identifier: Apache-2.0
 * Per-block order of distinct run heads plus positive run lengths.
 * Explicit 32-bit integer interval. No shared adaptive state. */
#ifndef KOLMO_P4B_RUNS_H
#define KOLMO_P4B_RUNS_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t lo,hi,code;
    unsigned at,limit;
    uint8_t *dst;
    const uint8_t *src;
    int failed;
} Interval;

static inline int event(Interval *a,uint16_t *p,int bit) {
    uint32_t cut=a->lo+(uint32_t)(((uint64_t)(a->hi-a->lo)* *p)>>12);
    if(a->src) bit=a->code>cut;
    if(bit) {
        a->lo=cut+1;
        *p-=(uint16_t)(*p>>5);
    } else {
        a->hi=cut;
        *p+=(uint16_t)((4096-*p)>>5);
    }
    while((a->lo>>24)==(a->hi>>24)) {
        if(a->at==a->limit) { a->failed=1; break; }
        if(a->src) a->code=(a->code<<8)|a->src[a->at++];
        else a->dst[a->at++]=(uint8_t)(a->lo>>24);
        a->lo<<=8; a->hi=(a->hi<<8)|255u;
    }
    return bit;
}
/* A positive integer in [1,2^(top+1)-1]. Code its bit length, then
 * suffix digits with a bounded model shared across large exponents. */
typedef struct { uint16_t stop[23],tail[6][22]; } Positive;
static unsigned number(Interval *a,Positive *model,unsigned x,unsigned top) {
    unsigned k=0;
    while(k<top && event(a,model->stop+k,(x>>(k+1))!=0)) k++;
    uint16_t *p=model->tail[k<5?k:5];
    unsigned v=1;
    while(k) {
        k--;
        v=2*v+(unsigned)event(a,p+k,(x>>k)&1);
    }
    return v;
}
typedef struct { Positive rank[16],run[32]; } Models;
/* One caller passes decoded data in x, the other in out. Encoded bytes
 * are either emitted into dst or consumed from src. Blocks <= 4 MiB. */
static int runs(const uint8_t *x,uint8_t *out,unsigned n,uint8_t *dst,const uint8_t *src,unsigned limit) {
    if(!n || limit<5) return 0;
    Models m;
    for(unsigned i=0;i<16+32;i++) {
        Positive *p=i<16?&m.rank[i]:&m.run[i-16];
        for(int j=0;j<23;j++) p->stop[j]=2048;
        for(int j=0;j<6;j++) for(int k=0;k<22;k++) p->tail[j][k]=2048;
    }
    Interval a={.hi=UINT32_MAX,.at=1,.limit=limit,.dst=dst,.src=src};
    uint8_t q[256];
    for(int i=0;i<256;i++) q[i]=(uint8_t)i;
    if(src) for(int i=0;i<4;i++) a.code=(a.code<<8)|src[a.at++];
    else dst[0]=x[0];
    unsigned rankctx=0;
    uint8_t previous[256]={0};
    for(unsigned at=0;at<n;) {
        unsigned r=0;
        if(!src) { while(q[r]!=x[at]) r++; }
        if(!at) r=src?src[0]:x[0];
        else r=number(&a,m.rank+rankctx,r,7);
        if(a.failed || r>=256) return 0;
        uint8_t c=q[r];
        memmove(q+1,q,r);
        q[0]=c;
        unsigned cat=(r>1)+(r>3)+(r>15);
        unsigned ctx=cat*8+previous[c];
        unsigned len=1;
        if(!src) while(len<n-at && x[at+len]==c) len++;
        len=number(&a,m.run+ctx,len,22);
        if(a.failed || len>n-at) return 0;
        if(src) memset(out+at,c,len);
        previous[c]=(uint8_t)((len>1)+(len>2)+(len>4)+(len>8)+(len>16)+(len>32)+(len>64));
        rankctx=4*cat+(len>1)+(len>3)+(len>15);
        at+=len;
    }
    if(src) return a.at==limit && a.code==a.lo?(int)n:0;
    if(limit-a.at<4) return 0;
    for(int i=3;i>=0;i--) dst[a.at++]=(uint8_t)(a.lo>>(8*i));
    return (int)a.at;
}
#endif

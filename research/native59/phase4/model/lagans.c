/* SPDX-License-Identifier: Apache-2.0
 * Static, byte-renormalised rANS with optional interleaving and causal
 * lag prediction. The initial state is the least normalized integer. */
#include "lagans.h"
#include <string.h>

enum { LOG=12, TOTAL=1u<<LOG, LOWER=1u<<23, MAX_N=1u<<27, MAX_ID=14 };

static unsigned distance(unsigned id)
{
    unsigned k=id&15;
    return k ? 1u<<(k-1) : 0;
}

static inline uint8_t predict(const uint8_t *a,size_t i,unsigned id)
{
    unsigned d=distance(id);
    if (!d || i<d) return 0;
    int anchor=a[i-d];
    if (!(id&32) || i<4*d) return (uint8_t)anchor;
    unsigned drift=id>>8;
    int total=0;
    for (unsigned k=1;k<=3;k++) {
        unsigned delta=(a[i-(k+1)*d]+k*drift+256-(unsigned)anchor)&255;
        if (delta>16 && delta<240) return (uint8_t)anchor;
        total+=delta<128?(int)delta:(int)delta-256;
    }
    return (uint8_t)(anchor+total/4);
}

uint8_t p4_prediction(const uint8_t *src,size_t i,unsigned id)
{
    return predict(src,i,id);
}

static inline uint8_t residual(const uint8_t *a,size_t i,unsigned id)
{
    return (uint8_t)(a[i]-predict(a,i,id));
}

/* Sum c log2 c in Q8 using linear interpolation between powers of two.
 * Up to 4096 sampled bytes, so the sum fits comfortably in uint32_t. */
static unsigned score(const unsigned *bins)
{
    unsigned bits=0;
    for (unsigned j=0;j<256;j++) if (bins[j]) {
        unsigned v=bins[j], b=0;
        while ((2u<<b)<=v) b++;
        bits+=v*(256*b+((v<<8)>>b)-256);
    }
    return bits;
}

/* Deterministically stratified sample. Shift positions within each bin
 * to avoid phase lock with the signal's stride. */
unsigned p4_lag(const uint8_t *src,size_t n)
{
    if (!src || n<512 || n>MAX_N) return 0;
    unsigned best=0, top=0;
    unsigned count=n<4096?(unsigned)n:4096;
    for (unsigned id=0;id<=MAX_ID && distance(id)<=n/4;id++) {
        unsigned key=id;
        for (unsigned pass=0;pass<=1;pass++) {
            unsigned bins[256]={0},mode=0;
            uint32_t seed=93;
            for (unsigned j=0;j<count;j++) {
                seed=seed*1664525u+1013904223u;
                size_t i=(size_t)((((uint64_t)j<<16)+(seed>>16))*n/((uint64_t)count<<16));
                unsigned v=residual(src,i,key);
                if (++bins[v]>bins[mode]) mode=v;
            }
            unsigned gain=score(bins);
            if (gain>top) { top=gain+count*4; best=key; }
            if (id==0 || bins[mode]<count/32) break;
            key=id|32|(mode<<8);
        }
    }
    return best;
}

int p4_ans_fixed(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,
                 size_t *written,unsigned id,unsigned states)
{
    if (!written) return -1;
    *written=0;
    if ((id&15)>MAX_ID || (id&~0xff2fu) || ((id&32)?!(id&15):id>MAX_ID) ||
        (states!=1 && states!=4) || n>MAX_N) return -1;
    if (!n) return 0;
    unsigned d=distance(id);
    if (!src || !dst || d>=n) return -1;
    uint32_t counts[256]={0};
    for (size_t i=0;i<n;i++) counts[residual(src,i,id)]++;
    unsigned live=0;
    for (unsigned s=0;s<256;s++) live+=counts[s]!=0;
    size_t h=3*live+states*4+!!(id&32);
    if (cap<h) return -1;
    uint16_t start[256],freq[256];
    uint64_t accum=0;
    unsigned cursor=0,seen=0;
    size_t at=0;
    dst[at++]=(uint8_t)(id+(states==4?16:0));
    if (id&32) dst[at++]=(uint8_t)(id>>8);
    dst[at++]=(uint8_t)(live-1);
    for (unsigned s=0;s<256;s++) if (counts[s]) {
        accum+=(uint64_t)counts[s]*(TOTAL-live);
        unsigned end=++seen+(unsigned)(accum/n);
        freq[s]=(uint16_t)(end-cursor);
        start[s]=(uint16_t)cursor;
        cursor=end;
        dst[at++]=(uint8_t)s;
        if (seen<live) {
            dst[at++]=(uint8_t)freq[s];
            dst[at++]=(uint8_t)(freq[s]>>8);
        }
    }
    uint32_t x[4]={LOWER,LOWER,LOWER,LOWER};
    size_t pos=cap;
    for (size_t i=n;i;) {
        unsigned s=residual(src,--i,id), f=freq[s];
        unsigned lane=(unsigned)i&(states-1);
        uint32_t r=x[lane];
        while (r>=(f<<19)) {
            if (pos==h) return -1;
            dst[--pos]=(uint8_t)r;
            r>>=8;
        }
        x[lane]=((r/f)<<LOG)+r%f+start[s];
    }
    for (unsigned k=0;k<states;k++)
        for (unsigned j=0;j<4;j++) dst[at++]=(uint8_t)(x[k]>>(8*j));
    memmove(dst+h,dst+pos,cap-pos);
    *written=h+(cap-pos);
    return 0;
}

int p4_ans_encode(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written)
{
    return p4_ans_fixed(src,n,dst,cap,written,p4_lag(src,n),4);
}

int p4_ans_decode(const uint8_t *src,size_t len,uint8_t *dst,size_t n)
{
    if (!n) return len?-1:0;
    if (n>MAX_N || !src || !dst || len<2 || src[0]>=64) return -1;
    unsigned id=src[0]&15, states=(src[0]&16)?4:1;
    if (id>MAX_ID || distance(id)>=n) return -1;
    size_t cursor=1;
    if (src[0]&32) {
        if (!id || len<3) return -1;
        id|=32u|((unsigned)src[cursor++]<<8);
    }
    unsigned live=1+src[cursor++];
    if (len<3*live+states*4+!!(id&32) || live>n) return -1;
    uint16_t start[256],freq[256];
    uint8_t sym[TOTAL];
    unsigned prev=0,base=0;
    for (unsigned i=0;i<live;i++) {
        unsigned s=src[cursor++];
        if (i && s<=prev) return -1;
        prev=s;
        unsigned f=TOTAL-base;
        if (i+1<live) {
            f=src[cursor]+(src[cursor+1]<<8);
            cursor+=2;
            if (!f || f>=TOTAL-base) return -1;
        }
        freq[s]=(uint16_t)f;
        start[s]=(uint16_t)base;
        memset(sym+base,(int)s,f);
        base+=f;
    }
    uint32_t x[4]={0};
    for (unsigned j=0;j<states;j++) {
        for (unsigned k=0;k<4;k++) x[j]|=(uint32_t)src[cursor++]<<(8*k);
        if (x[j]<LOWER || x[j]>=(1u<<31)) return -1;
    }
    for (size_t i=0;i<n;i++) {
        unsigned lane=(unsigned)i&(states-1);
        uint32_t r=x[lane];
        unsigned slot=r&(TOTAL-1),s=sym[slot];
        dst[i]=(uint8_t)(s+predict(dst,i,id));
        r=(r>>LOG)*freq[s]+(slot-start[s]);
        while (r<LOWER) {
            if (cursor==len) return -1;
            r=(r<<8)|src[cursor++];
        }
        x[lane]=r;
    }
    for (unsigned j=0;j<states;j++) if (x[j]!=LOWER) return -1;
    return cursor==len?0:-1;
}

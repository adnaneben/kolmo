/* SPDX-License-Identifier: Apache-2.0
 * Greedy explicit-distance matches. Literal bytes grow from the left,
 * backwards-readable commands from the right. Never emit a short copy.
 * At most 12 command bytes per match plus a four-byte boundary. */
#include "filters.h"
#include <string.h>
enum { MIN_COPY=32 };

size_t p3_hash_bytes(size_t n) {
    size_t slots=256;
    while (slots<n && slots<(1u<<20)) slots*=2;
    return 4*slots;
}
static uint32_t key(const uint8_t *p) {
    uint64_t k=0;
    for (unsigned i=0;i<8;i++) k=(k<<8)|p[i];
    k^=k>>27;
    return (uint32_t)((k*UINT64_C(0x9e3779b97f4a7c15))>>32);
}
static void put(uint8_t *p,size_t *end,size_t x) {
    do {
        p[--*end]=(uint8_t)((x&127)|(x>=128?128:0));
        x>>=7;
    } while (x);
}
static int get(const uint8_t *p,size_t *end,size_t start,size_t *v) {
    *v=0;
    for (unsigned shift=0;shift<28 && *end>start;shift+=7) {
        unsigned c=p[--*end];
        *v|=(size_t)(c&127)<<shift;
        if (c<128) return !c && shift?-1:0;
    }
    return -1;
}
size_t p3_copies(const uint8_t *x,size_t n,uint8_t *res,void *work) {
    if (n<=MIN_COPY) return 0;
    uint32_t *table=work;
    size_t bytes=p3_hash_bytes(n),mask=bytes/4-1;
    memset(table,0,bytes);
    size_t base=0,lit=4,end=n;
    for (size_t i=0;i<=n-MIN_COPY;) {
        size_t h=key(x+i)&mask;
        size_t hit=table[h];
        table[h]=(uint32_t)(i+1);
        if (!hit || memcmp(x+hit-1,x+i,MIN_COPY)) { i++; continue; }
        size_t from=hit-1,d=i-from,j=i+MIN_COPY;
        while (j<n && x[j]==x[j-d]) j++;
        size_t left=i;
        while (left>base && left>d && x[left-1]==x[left-1-d]) left--;
        memcpy(res+lit,x+base,left-base);
        lit+=left-base;
        put(res,&end,left-base);
        put(res,&end,j-left-MIN_COPY);
        put(res,&end,d-1);
        /* Install skipped positions, including overlapping matches. */
        for (++i;i<j && i<=n-MIN_COPY;i++)
            table[key(x+i)&mask]=(uint32_t)(i+1);
        i=base=j;
    }
    if (!base) return 0;
    memcpy(res+lit,x+base,n-base);
    lit+=n-base;
    memmove(res+lit,res+end,n-end);
    for (unsigned i=0;i<4;i++) res[i]=(uint8_t)(lit>>(8*i));
    return lit+n-end;
}
int p3_expand(const uint8_t *res,size_t m,uint8_t *x,size_t n) {
    if (m<5 || m>=n) return -1;
    size_t stop=0,lit=4,pos=0;
    for (unsigned i=0;i<4;i++) stop|=(size_t)res[i]<<(8*i);
    if (stop<4 || stop>=m) return -1;
    while (m>stop) {
        size_t gap,len,d;
        if (get(res,&m,stop,&gap) || get(res,&m,stop,&len) || get(res,&m,stop,&d)) return -1;
        if (gap>stop-lit || gap>n-pos) return -1;
        memcpy(x+pos,res+lit,gap);
        lit+=gap; pos+=gap;
        len+=MIN_COPY;
        d++;
        if (d>pos || len>n-pos) return -1;
        for (size_t i=0;i<len;i++,pos++) x[pos]=x[pos-d];
    }
    if (n-pos!=stop-lit) return -1;
    memcpy(x+pos,res+lit,stop-lit);
    return 0;
}

/* Score repeat evidence above adjacent-byte coincidence. Prefer the
 * shortest convincing period. Samples only influence encoder choices. */
unsigned p3_period(const uint8_t *x,size_t n) {
    if (n<512) return 0;
    unsigned best=0,top=0;
    size_t count=n-64;
    if (count>8192) count=8192;
    for (unsigned step=1;step<=64;step*=2) {
        unsigned hits=0;
        for (size_t i=64;i<64+count;i++) hits+=x[i]==x[i-step];
        if (step==1) top=hits+(unsigned)(count/10);
        else if (hits>top) {
            top=hits+(unsigned)(count/40);
            best=step;
        }
    }
    return best;
}

/* Layout [period, bit mask, lanes..., partial last record]. For each lane
 * choose modular first differences only when the sampled histogram has
 * more collisions. No floating point, input-dependent allocations or
 * implicit decoder decisions. */
size_t p3_lanes(const uint8_t *x,size_t n,uint8_t *res,unsigned period) {
    if (period<2 || period>64 || (period&(period-1)) || n<period) return 0;
    size_t rows=n/period,h=1+(period+7)/8;
    res[0]=(uint8_t)period;
    memset(res+1,0,h-1);
    for (unsigned c=0;c<period;c++) {
        unsigned raw[256]={0},delta[256]={0},a=0,b=0;
        uint8_t prev=0;
        for (size_t i=0;i<rows && i<512;i++) {
            uint8_t v=x[i*period+c];
            a+=raw[v]++;
            b+=delta[(uint8_t)(v-prev)]++;
            prev=v;
        }
        unsigned diff=b>a;
        res[1+c/8]|=(uint8_t)(diff<<(c%8));
        prev=0;
        for (size_t i=0;i<rows;i++) {
            uint8_t v=x[i*period+c];
            res[h+c*rows+i]=(uint8_t)(v-(diff?prev:0));
            prev=v;
        }
    }
    memcpy(res+h+rows*period,x+rows*period,n%period);
    return n+h;
}
int p3_weave(const uint8_t *res,size_t m,uint8_t *x,size_t n) {
    if (!m) return -1;
    unsigned period=res[0];
    if (period<2 || period>64 || (period&(period-1)) || n<period) return -1;
    size_t rows=n/period,h=1+(period+7)/8;
    if (m!=h+n || (period<8 && res[1]>>period)) return -1;
    for (unsigned c=0;c<period;c++) {
        unsigned diff=(res[1+c/8]>>(c%8))&1;
        uint8_t prev=0;
        for (size_t i=0;i<rows;i++) {
            uint8_t v=res[h+c*rows+i];
            x[i*period+c]=prev=(uint8_t)(v+(diff?prev:0));
        }
    }
    memcpy(x+rows*period,res+h+rows*period,n%period);
    return 0;
}

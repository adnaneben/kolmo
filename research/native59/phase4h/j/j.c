/* SPDX-License-Identifier: Apache-2.0
 * J1. Select a stride and a predictor per residue class from a bounded prefix.
 * Separate unpredictable lanes and constant innovations from the KT interval.
 * Independent C. Caller owns disjoint buffers. No timestamps or external state. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char U;
typedef uint32_t I;
enum { W=32, PREFIX=4096, MAX_N=1<<27 };
static const U strides[] = {1,2,3,4,5,6,8,10,12,16,20,24,32};

static U predict(const U *x,size_t i,unsigned w,int m) {
    U a = i>=w ? x[i-w] : 0;
    U b = i>=2*w ? x[i-2*w] : 0;
    if (m==1) return a;
    if (m==2) return (U)(2*a-b);
    if (m==3 && i>w) return (U)(a+x[i-1]-x[i-1-w]);
    return 0;
}
/* Linear interpolation of log2() in Q8, no floating decisions. */
static I lg(I a) {
    I s=1,k=0;
    while (s*2<=a) { s*=2; k+=256; }
    return k+(a-s)*256/s;
}
static I lane(const U *x,size_t n,unsigned w,unsigned j,U *mode) {
    I len=(I)((n+w-1-j)/w);
    if(n>PREFIX) len=(PREFIX+w-1-j)/w;
    I opt=len*2048;
    *mode=4;
    for(int m=0;m<(j?4:3);m++) {
        I h[256]={0},cost=0;
#ifdef PREFIX_ONLY
        for(size_t i=j;i<n;i+=w) h[(U)(x[i]-predict(x,i,w,m))]++;
#else
        /* Four residue-aligned windows. Price each residual in its true context. */
        size_t full=n;
        for(I t=0;t<len;t++) {
            size_t gap=(full-1-j)/w+1-len;
            size_t block=(size_t)t*4/len;
            size_t i=j+w*(t+gap*block/3);
            h[(U)(x[i]-predict(x,i,w,m))]++;
        }
#endif
        for(int b=0;b<256;b++) if(h[b])
            cost+=h[b]*(lg(len)-lg(h[b]))+lg(len)/2+256;
        if(cost<opt) { opt=cost; *mode=(U)m; }
    }
    return opt;
}
static unsigned proposal(const U *x,size_t n,U *modes) {
    unsigned win=1;
    I best=UINT32_MAX;
    size_t s=n>PREFIX?PREFIX:n;
    for(size_t i=0;i<sizeof strides && strides[i]<=s;i++) {
        unsigned w=strides[i];
        U tmp[W];
        I cost=w*2048;
        for(unsigned j=0;j<w;j++) {
#ifdef PREFIX_ONLY
            cost+=lane(x,s,w,j,tmp+j);
#else
            cost+=lane(x,n,w,j,tmp+j);
#endif
        }
        if(cost<best) { best=cost; win=w; memcpy(modes,tmp,w); }
    }
#ifndef PREFIX_ONLY
    /* Replace each proven constant column by one seed byte. */
    for(unsigned j=0;j<win;j++) {
        size_t i=j+win;
        while(i<n && x[i]==x[j]) i+=win;
        if(i>=n && n>=4*win) modes[j]=5;
    }
#endif
    return win;
}
typedef struct {
    I lo,hi,code;
    uint16_t a[256][2];
    size_t pos,end;
    U *buf;
    const U *src;
} Coder;
static int stream(Coder *r,int bit,unsigned p) {
    I a=2u*r->a[p][0]+1,b=2u*r->a[p][1]+1;
    uint64_t width=(uint64_t)r->hi-r->lo+1,q=width*a/(a+b);
    if(!q) q=1;
    I mid=r->lo+(I)(q-1);
    if(r->src) bit=r->code>mid;
    if(bit) r->lo=mid+1; else r->hi=mid;
    r->a[p][bit]++;
    if(a+b>=32768) { r->a[p][0]/=2; r->a[p][1]/=2; }
    while((r->hi^r->lo)<(1u<<24)) {
        if(r->pos>=r->end) return -1;
        if(r->src) r->code=(r->code<<8)|r->src[r->pos];
        else r->buf[r->pos]=(U)(r->lo>>24);
        r->pos++;
        r->lo<<=8;
        r->hi=(r->hi<<8)|255;
    }
    return bit;
}
/* Raw byte lanes are written outside the arithmetic stream, in index order.
 * A causal column gradient can see the previous column, never a later one. */
static size_t process(const U *x,U *y,size_t n,unsigned w,const U *mode,Coder *r) {
    size_t pos=w+1;
    for(unsigned j=0;j<w;j++){
        if(mode[j]>5) return 0;
        if(mode[j]==5) pos++;
        if(mode[j]==4) pos+=(n+w-1-j)/w;
        else if(mode[j]==3 && !j) return 0;
    }
    size_t bypass=w+1;
    if(pos+4>r->end) return 0;
    if(r->src) for(int i=0;i<4;i++) r->code=(r->code<<8)|r->src[pos++];
    r->pos=pos;
    r->hi=UINT32_MAX;
    Coder *lanes=r;
    for(size_t i=0;i<n;i++) {
        unsigned j=(unsigned)(i%w);
        if(mode[j]==5) {
            if(i<w) {
                if(r->src) y[i]=r->src[bypass++]; else r->buf[bypass++]=x[i];
            } else if(r->src) y[i]=y[i-w];
            continue;
        }
        if(mode[j]==4) {
            if(r->src) y[i]=r->src[bypass++]; else r->buf[bypass++]=x[i];
            continue;
        }
        U pred=predict(r->src?y:x,i,w,mode[j]);
        U value=r->src?0:(U)(x[i]-pred);
        unsigned p=1;
        /* Switch adaptive trees but keep one interval. */
        Coder *t=lanes+j;
        if(j) {
            t->lo=r->lo; t->hi=r->hi; t->code=r->code; t->pos=r->pos;
            t->end=r->end; t->buf=r->buf; t->src=r->src;
        }
        for(int shift=7;shift>=0;shift--){
            int v=stream(t,(value>>shift)&1,p);
            if(v<0) return 0;
            p=2*p+(unsigned)v;
        }
        if(j) { r->lo=t->lo; r->hi=t->hi; r->code=t->code; r->pos=t->pos; }
        if(r->src) y[i]=(U)(pred+p);
    }
    if(r->src) return r->pos==r->end && r->lo==r->code ? n:0;
    if(r->pos+4>r->end) return 0;
    for(int k=3;k>=0;k--) r->buf[r->pos++]=(U)(r->lo>>(8*k));
    return r->pos;
}
size_t h4j_enc(const U *x,size_t n,U *out,size_t cap){
    if(!x||!out||n<8||n>MAX_N||cap<6) return 0;
    U mode[W];
    unsigned w=proposal(x,n,mode);
    if(cap>=n) cap=n-1;
    U *tmp=malloc(cap);
    Coder *r=calloc(w,sizeof *r);
    if(!tmp||!r||w+5>cap) {free(tmp);free(r);return 0;}
    tmp[0]=(U)w; memcpy(tmp+1,mode,w);
    r->end=cap; r->buf=tmp;
    size_t z=process(x,NULL,n,w,mode,r);
    if(z) memcpy(out,tmp,z);
    free(tmp);free(r);
    return z;
}
int h4j_dec(const U *src,size_t z,U *y,size_t n){
    if(!src||!y||n<8||n>MAX_N||z<6||z>=n) return 1;
    unsigned w=src[0];
    if(!w||w>W||w>n||w+5>z) return 1;
    Coder *r=calloc(w,sizeof *r);
    U *tmp=malloc(n);
    if(!tmp||!r) {free(tmp);free(r);return 1;}
    r->src=src; r->end=z;
    int ok=process(NULL,tmp,n,w,src+1,r)==n;
    if(ok) memcpy(y,tmp,n);
    free(tmp);free(r);
    return !ok;
}

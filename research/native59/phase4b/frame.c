/* SPDX-License-Identifier: Apache-2.0 */
#include "frame.h"
#include "runs.h"
#include "algo/par.h"
#include "algo/krans.h"
#include <pthread.h>
#include "arch/x86_64/crc32c_sse42.c"
#include "arch/aarch64/crc32c_arm.c"
#include "arch/crc32c.c"

static uint32_t read32(const uint8_t *p) {
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void write32(uint8_t *p,uint32_t x) {
    for(int i=0;i<4;i++) p[i]=(uint8_t)(x>>(8*i));
}
typedef struct {
    const uint8_t *in;
    uint8_t *out;
    unsigned n,z,method,lag,primary;
    int auto_mode,failed;
} Block;
enum { HEADER=16, ENTRY=8, SMALL=1<<20, LARGE=1<<22, MAX_BLOCKS=B4_MAX/SMALL };

/* Sample adjacent pairs and a small dyadic lag grid. Compare the number
 * of equal-adjacent bytes to the count expected under independence.
 * Probe positions are staggered across byte lanes to avoid stride aliasing. */
static unsigned choose(const uint8_t *x,unsigned n,unsigned *lag) {
    if(n<64) return RAW;
    unsigned h[256]={0},near[6]={0},close[6]={0};
    unsigned samples=n-32<4096?n-32:4096;
    for(unsigned i=0;i<samples;i++) {
        unsigned at=32+(unsigned)((uint64_t)i*(n-32)/samples);
        if(at+31<n && n-32>=samples*32) at+=i&31;
        h[x[at]]++;
        for(int j=0;j<6;j++) {
            uint8_t d=(uint8_t)(x[at]-x[at-(1u<<j)]);
            near[j]+=!d;
            close[j]+=(uint8_t)(d+1)<=2;
        }
    }
    if(near[0]*32>31*samples) return DIRECT_RUN;
    unsigned best=0,collisions=0,live=0;
    for(int j=0;j<256;j++) { collisions+=h[j]*(h[j]-!!h[j]); live+=!!h[j]; }
    for(int j=1;j<6;j++) if(close[j]>close[best]) best=j;
    if(close[best]*4>samples && close[best]*2>3*close[0] &&
        near[best]*samples>collisions+samples*samples/16) {
        *lag=1u<<best;
        return DIFFERENCE;
    }
    if(live<64 && near[0]*samples<collisions+samples*samples/32 &&
        near[best]*samples<collisions+samples*samples/32) return STATIC;
    return COLUMN;
}
static void encode(void *ctx,int id,int worker) {
    (void)worker;
    Block *b=(Block *)ctx+id;
    unsigned n=b->n;
    b->method=b->auto_mode?choose(b->in,n,&b->lag):COLUMN;
    if(b->method==STATIC) {
        b->z=(unsigned)kolmo_krans_compress(b->in,n,b->out,n);
    } else if(b->method==DIRECT_RUN) {
        b->z=(unsigned)runs(b->in,NULL,n,b->out,NULL,n);
    } else if(b->method!=RAW) {
        int32_t *order=malloc(4*(size_t)n);
        uint8_t *u=malloc(n);
        if(!order || !u) { free(order); free(u); b->failed=1; return; }
        const uint8_t *src=b->in;
        if(b->lag) {
            unsigned k=0;
            for(unsigned lane=0;lane<b->lag;lane++)
                for(unsigned i=lane;i<n;i+=b->lag) u[k++]=(uint8_t)(src[i]-(i>=b->lag?src[i-b->lag]:0));
            src=u;
        }
        int32_t primary=0;
        if(b4_forward(src,u,order,(int)n,LARGE,&primary,1)) b->failed=1;
        free(order);
        if(!b->failed) b->z=(unsigned)runs(u,NULL,n,b->out,NULL,n);
        b->primary=(unsigned)primary;
        free(u);
    }
    if(!b->z || b->z>=n) {
        b->method=RAW; b->lag=b->primary=0;
        memcpy(b->out,b->in,n);
        b->z=n;
    }
}
static void decode(void *ctx,int id,int worker) {
    (void)worker;
    Block *b=(Block *)ctx+id;
    unsigned n=b->n;
    if(b->method==RAW) { memcpy(b->out,b->in,n); return; }
    if(b->method==STATIC) {
        b->failed=kolmo_krans_decompress(b->in,b->z,b->out,n)!=0;
        return;
    }
    if(!runs(NULL,b->out,n,NULL,b->in,b->z)) { b->failed=1; return; }
    if(b->method==DIRECT_RUN) return;
    int32_t row=(int32_t)b->primary,*a=malloc(4*((size_t)n+1));
    uint8_t *t=b->lag?malloc(n):b->out;
    if(!a || !t || b4_inverse(b->out,t,a,(int)n,LARGE,&row,1)) b->failed=1;
    if(!b->failed && b->lag) {
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag) b->out[i]=(uint8_t)(t[k++]+(i>=b->lag?b->out[i-b->lag]:0));
    }
    if(b->lag) free(t);
    free(a);
}
size_t b4_bound(size_t n) {
    return n>B4_MAX?0:HEADER+n+ENTRY*((n+SMALL-1)/SMALL);
}
static uint32_t check(const uint8_t *p,size_t z) {
    return kolmo_crc32c(kolmo_crc32c(0,p,12),p+HEADER,z-HEADER);
}
size_t b4_pack(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads) {
    if(!src || !out || n>B4_MAX || cap<HEADER || (unsigned)policy>B4_AUTO || threads<1 || threads>16) return 0;
    unsigned block=policy==B4_SMALL?SMALL:LARGE;
    unsigned count=(unsigned)((n+block-1)/block);
    size_t start=HEADER+count*ENTRY;
    if(cap<start) return 0;
    uint8_t *tmp=malloc(n?n:1);
    if(!tmp) return 0;
    Block jobs[MAX_BLOCKS]={0};
    for(unsigned i=0;i<count;i++) {
        unsigned at=i*block;
        jobs[i]=(Block){.in=src+at,.out=tmp+at,.n=n-at<block?(unsigned)n-at:block,.auto_mode=policy==B4_AUTO};
    }
    kolmo_par_for(threads,(int)count,encode,jobs);
    size_t z=start;
    memcpy(out,"P4B1",4);
    write32(out+4,(unsigned)n);
    write32(out+8,block);
    for(unsigned i=0;i<count;i++) {
        Block *b=jobs+i;
        if(b->failed || b->z>cap-z) { free(tmp); return 0; }
        uint8_t *p=out+HEADER+i*ENTRY;
        write32(p,b->z|(b->method<<24));
        write32(p+4,b->primary|(b->lag<<24));
        memcpy(out+z,b->out,b->z);
        z+=b->z;
    }
    free(tmp);
    write32(out+12,kolmo_crc32c(check(out,z),src,n));
    return z;
}
int b4_unpack(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads) {
    if(!src || !out || n>B4_MAX || z<HEADER || z>b4_bound(n) || threads<1 || threads>16 ||
       memcmp(src,"P4B1",4) || read32(src+4)!=n) return -1;
    unsigned block=read32(src+8);
    if(block!=SMALL && block!=LARGE) return -1;
    unsigned count=(unsigned)((n+block-1)/block);
    size_t pos=HEADER+count*ENTRY;
    if(z<pos) return -1;
    Block jobs[MAX_BLOCKS]={0};
    for(unsigned i=0;i<count;i++) {
        const uint8_t *p=src+HEADER+i*ENTRY;
        unsigned at=i*block,raw=n-at<block?(unsigned)n-at:block;
        unsigned len=read32(p)&0xffffff,mode=p[3],row=read32(p+4)&0xffffff,lag=p[7];
        if(!len || len>z-pos || mode>DIFFERENCE || (mode==RAW?len!=raw:len>=raw)) return -1;
        if((mode==COLUMN || mode==DIFFERENCE)?(!row || row>raw):row!=0) return -1;
        if(mode==DIFFERENCE?(!lag || lag>32 || (lag&(lag-1))):lag!=0) return -1;
        jobs[i]=(Block){.in=src+pos,.out=out+at,.n=raw,.z=len,.method=mode,.lag=lag,.primary=row};
        pos+=len;
    }
    if(pos!=z) return -1;
    kolmo_par_for(threads,(int)count,decode,jobs);
    for(unsigned i=0;i<count;i++) if(jobs[i].failed) return -1;
    return read32(src+12)==kolmo_crc32c(check(src,z),out,n)?0:-1;
}

/* SPDX-License-Identifier: Apache-2.0
 * Forward run and reinsertion coding for a Burrows-Wheeler column.
 * No vendor implementation or probability table is used. */
#include "model.h"
#include <string.h>
#include <limits.h>
_Static_assert(INT_MAX>=2147483647 && UINT_MAX>=4294967295u,"32-bit integer arithmetic required");

enum { LIMIT=128u<<20, CHUNK=1u<<17, BLOCKS=LIMIT/CHUNK, EXPERTS=7 };
typedef struct { uint8_t v[2]; } Counts;
typedef struct {
    Counts short_term[2][544], long_term[2][544];
    Counts context[EXPERTS-2][2][256][64];
    int weights[2][4][4][EXPERTS+1];
    uint16_t log2q8[256], prob[225];
} Predictor;
typedef struct {
    Predictor predictor;
    uint16_t size[BLOCKS+1];
    uint8_t seed[BLOCKS+1][256], at[CHUNK];
} Workspace;
_Static_assert(sizeof(Workspace) <= (1u<<20),"model workspace exceeds 1 MiB");
size_t p3_model_bytes(void) { return sizeof(Workspace); }

typedef struct {
    uint32_t lo,hi,code;
    const uint8_t *src;
    uint8_t *dst;
    size_t pos,limit;
    Predictor *model;
    unsigned fast;
} Stream;

/* Generate logarithms by squaring normalized integers. The sigmoid
 * knots use powers of 2^(-1/16) rounded to Q24. No floating point. */
static void reset(Predictor *p,unsigned fast) {
    if (fast) {
        memset(p->short_term,0,sizeof(p->short_term));
        return;
    }
    memset(p,0,sizeof(*p));
    for (unsigned i=0;i<256;i++) {
        unsigned x=2*i+1,level=0;
        while (x<32768) { x*=2; ++level; }
        unsigned q=(15-level)*256;
        for (unsigned bit=128;bit;bit>>=1) {
            x=(x*x)>>15;
            if (x>=65536) { x>>=1; q+=bit; }
        }
        p->log2q8[i]=(uint16_t)q;
    }
    uint64_t v=1u<<24;
    for (unsigned i=0;i<=224;i++) {
        p->prob[i]=(uint16_t)((UINT64_C(1)<<39)/((1u<<24)+v));
        v=(v*16065917+(1u<<23))>>24;
    }
    for (unsigned t=0;t<2;t++)
        for (unsigned g=0;g<4;g++)
            for (unsigned s=0;s<4;s++) {
                int *w=p->weights[t][g][s];
                w[0]=1024; w[1]=768; w[2]=1024; w[3]=640;
                w[4]=640; w[5]=640; w[6]=512;
            }
}

static inline void learn(Counts *a,unsigned bit,unsigned threshold) {
    if (++a->v[bit]>=threshold) {
        a->v[0]>>=1;
        a->v[1]>>=1;
    }
}

typedef struct {
    unsigned type,trend;
    uint8_t id[EXPERTS-2];
} Context;

/* Prefix of a gamma exponent or suffix. The coarse node pools rare
 * prefixes. A signed gradient adjusts log-odds weights in Q12. */
static int binary(Stream *s,const Context *h,unsigned node,unsigned coarse,
                  unsigned group,unsigned b) {
    Predictor *p=s->model;
    unsigned t=h->type;
    Counts *a[EXPERTS];
    a[0]=&p->short_term[t][node];
    a[1]=&p->long_term[t][node];
    int x[EXPERTS+1],*w=p->weights[t][group][h->trend];
    unsigned prob;
    if (s->fast) {
        Counts *u=a[0];
        prob=((2u*u->v[1]+1u)<<14)/(1u+u->v[0]+u->v[1]);
    } else {
        for (unsigned j=2;j<EXPERTS;j++)
            a[j]=&p->context[j-2][t][h->id[j-2]][coarse];
        x[EXPERTS]=256;
        int z=256*w[EXPERTS];
        for (unsigned j=0;j<EXPERTS;j++) {
            x[j]=(int)p->log2q8[a[j]->v[1]]-p->log2q8[a[j]->v[0]];
            z+=x[j]*w[j];
        }
        unsigned k=(unsigned)((z<0?-z:z)+32768)>>16;
        prob=p->prob[k>224?224:k];
        if (z<0) prob=32768-prob;
    }
    /* With different top bytes the interval contains at least two
     * values. Clamp the split so both subintervals stay nonempty. */
    uint64_t width=(uint64_t)s->hi-s->lo+1;
    uint32_t part=(uint32_t)((width*prob)>>15);
    if (!part) part=1;
    uint32_t split=s->hi-part+1;
    if (s->src) b=(s->code>=split);
    if (b) s->lo=split; else s->hi=split-1;
    while (!((s->lo^s->hi)>>24)) {
        if (s->pos==s->limit) return -1;
        if (s->src) s->code=(s->code<<8)|s->src[s->pos];
        else s->dst[s->pos]=(uint8_t)(s->lo>>24);
        ++s->pos; s->lo<<=8; s->hi=(s->hi<<8)|255u;
    }
    learn(a[0],b,s->fast?96:24);
    if (!s->fast) {
        int error=(int)(32768*b)-(int)prob;
        for (unsigned j=0;j<=EXPERTS;j++) {
            int v=w[j]+error*x[j]/1048576;
            w[j]=v < -8192 ? -8192 : v > 8192 ? 8192 : v;
            if (j && j<EXPERTS) learn(a[j],b,j==1?224:96);
        }
    }
    return (int)b;
}

/* All legal positive integers are <= 2^27. Suppress every branch
 * that cannot be taken given the remaining number of positions. */
static unsigned number(Stream *s,const Context *h,unsigned v,unsigned upper) {
    unsigned k=0;
    while ((upper>>(k+1))!=0) {
        int b=binary(s,h,k,k,k<2?k:2,(v>>k)>1);
        if (b<0) return 0;
        if (!b) break;
        ++k;
    }
    unsigned value=1;
    for (unsigned d=k;d;d--) {
        unsigned bit=d-1;
        unsigned id=k<=8?32+(1u<<k)+value:32+bit;
        unsigned coarse=32+bit;
        if (k<=4) coarse=32+(1u<<k)+value;
        value*=2;
        if (((value+1)<<bit)<=upper) {
            int b=binary(s,h,id,coarse,3,(v>>bit)&1);
            if (b<0) return 0;
            value+=(unsigned)b;
        }
    }
    return value;
}

/* The queue at boundary j is the list of symbols of runs starting
 * at or after j*CHUNK, in order of first occurrence. A continuation
 * across the boundary contributes no start. The final queue is empty. */
static void prepare(Workspace *w,const uint8_t *in,unsigned n) {
    unsigned count=(n+CHUNK-1)/CHUNK;
    w->size[count]=0;
    while (count) {
        unsigned j=--count,first=j*CHUNK,last=first+CHUNK;
        if (last>n) last=n;
        unsigned live=0;
        uint8_t used[256]={0},*q=w->seed[j];
        for (unsigned i=first;i<last && live<256;i++) {
            uint8_t x=in[i];
            if (!used[x] && (!i || x!=in[i-1])) {
                used[x]=1; q[live++]=x;
            }
        }
        for (unsigned i=0;i<w->size[j+1];i++) {
            uint8_t x=w->seed[j+1][i];
            if (!used[x]) q[live++]=x;
        }
        w->size[j]=(uint16_t)live;
    }
}

/* A zero byte means x has no future occurrence. A present x cannot
 * already be at the front, since adjacent maximal runs differ. */
static void positions(Workspace *w,const uint8_t *in,unsigned n,unsigned j) {
    uint8_t q[256];
    unsigned live=w->size[j+1],first=j*CHUNK,last=first+CHUNK;
    if (last>n) last=n;
    memcpy(q,w->seed[j+1],live);
    for (unsigned i=last;i>first;) {
        --i;
        uint8_t x=in[i];
        if (i && x==in[i-1]) continue;
        uint8_t *p=memchr(q,x,live);
        unsigned index=p?(unsigned)(p-q):live++;
        w->at[i-first]=p?(uint8_t)index:0;
        memmove(q+1,q,index);
        q[0]=x;
    }
}
static unsigned magnitude(unsigned x) {
    unsigned m=0;
    while (x>1 && m<7) { x>>=1; ++m; }
    return m;
}
static int transform(Stream *s,Workspace *w,const uint8_t *in,uint8_t *out,
                     unsigned n,uint8_t *queue,unsigned live) {
    unsigned last[2]={0},avg[2]={0},history[2]={0};
    uint8_t previous[2][256]={{0}},prior=0;
    unsigned chunk=BLOCKS;
    for (unsigned i=0;i<n;) {
        unsigned sym=queue[0],run=1,rank=0;
        if (in) {
            if (chunk!=i/CHUNK) {
                chunk=i/CHUNK;
                positions(w,in,n,chunk);
            }
            while (run<n-i && in[i+run]==sym) ++run;
            rank=w->at[i%CHUNK];
            if (!rank) rank=live;
        }
        if (live==1) {
            if (in && run!=n-i) return -1;
            if (out) memset(out+i,sym,n-i);
            return 0;
        }
        for (unsigned t=0;t<2;t++) {
            unsigned other=t^1u;
            Context h={.type=t,.trend=avg[t]>>4};
            h.id[0]=(uint8_t)((avg[t]>>2)*16+(avg[other]>>2));
            h.id[1]=(uint8_t)(history[t]*4+(last[other]>3?3:last[other]));
            h.id[2]=(uint8_t)sym;
            h.id[3]=(uint8_t)(previous[t][sym]*32+previous[other][sym]*4+
                                (last[t]>3?3:last[t]));
            h.id[4]=(uint8_t)(prior*29+sym*73);
            unsigned cap=t?live:n-i-live+1;
            unsigned v=number(s,&h,t?rank:run,cap);
            if (!v) return -1;
            unsigned m=magnitude(v);
            avg[t]=avg[t]-(avg[t]>>3)+m;
            history[t]=((history[t]<<3)|m)&63;
            previous[t][sym]=(uint8_t)m;
            last[t]=m;
            if (t) rank=v; else run=v;
        }
        if (out) memset(out+i,sym,run);
        i+=run;
        prior=(uint8_t)sym;
        if (rank==live) {
            --live;
            memmove(queue,queue+1,live);
        } else {
            memmove(queue,queue+1,rank);
            queue[rank]=(uint8_t)sym;
        }
        if (n-i<live) return -1;
    }
    return -1;
}

static int valid(void *work,size_t bytes,unsigned variant) {
    return work && !((uintptr_t)work&7) && bytes>=sizeof(Workspace) && variant<2;
}
int p3_model_encode(const uint8_t *in,size_t n,uint8_t *out,size_t cap,
                    size_t *written,void *work,size_t bytes,unsigned variant) {
    if (!written) return -1;
    *written=0;
    if (!valid(work,bytes,variant) || n>LIMIT) return -1;
    if (!n) return 0;
    if (!in || !out || cap<6) return -1;
    Workspace *w=work;
    prepare(w,in,(unsigned)n);
    unsigned live=w->size[0];
    if (cap<5+live) return -1;
    uint8_t queue[256];
    memcpy(queue,w->seed[0],live);
    out[0]=(uint8_t)(live-1);
    memcpy(out+1,queue,live);
    reset(&w->predictor,variant);
    Stream s={.dst=out,.pos=1+live,.limit=cap-4,.hi=UINT32_MAX,
              .model=&w->predictor,.fast=variant};
    if (transform(&s,w,in,NULL,(unsigned)n,queue,live)) return -1;
    for (int k=24;k>=0;k-=8) out[s.pos++]=(uint8_t)(s.lo>>k);
    *written=s.pos;
    return 0;
}

int p3_model_decode(const uint8_t *in,size_t len,uint8_t *out,size_t n,
                    void *work,size_t bytes,unsigned variant) {
    if (!valid(work,bytes,variant) || n>LIMIT) return -1;
    if (!n) return len?-1:0;
    if (!in || !out || len<6) return -1;
    unsigned live=1u+in[0];
    if (live>n || len<5+live) return -1;
    uint8_t queue[256],used[256]={0};
    memcpy(queue,in+1,live);
    for (unsigned j=0;j<live;j++) if (used[queue[j]]++) return -1;
    Workspace *w=work;
    reset(&w->predictor,variant);
    Stream s={.src=in,.pos=1+live,.limit=len,.hi=UINT32_MAX,
              .model=&w->predictor,.fast=variant};
    for (unsigned j=0;j<4;j++) s.code=(s.code<<8)|in[s.pos++];
    if (transform(&s,w,NULL,out,(unsigned)n,queue,live)) return -1;
    return (s.pos==len && s.code==s.lo)?0:-1;
}

/* SPDX-License-Identifier: Apache-2.0
 * D private block codec. The caller identifies this format and protects
 * integrity. Exact length, canonical end state, disjoint I/O, staged commit.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef D_MODE
#define D_MODE 0
#endif
#ifndef D_EVENT
#define D_EVENT(part,start,weight,total,i) ((void)0)
#endif
#ifndef D_STATE
#define D_STATE(object,length) ((void)0)
#endif

enum { UNGATED=1, DELAY=2, TINY=3, LITERAL=4,
       BATCH=D_MODE==DELAY ? 8 : 1,
       MAX_RAW=128u << 20, HEAD=4, FINAL=6 };
#define FULL (UINT64_C(1)<<48)

typedef struct {
    uint8_t counts[D_MODE==TINY ? 8 : 16];
    uint8_t sum, live;
} Hist;
typedef struct { uint32_t key; Hist hist; } Slot;
typedef struct { uint32_t pair; uint8_t x; } Event;
typedef struct {
    uint32_t last[65536];
    uint16_t flag[128][2];
    Hist global[17], one[256*17];
    Slot two[16384];
    Event pending[BATCH];
    uint8_t stage[];
} Model;
typedef struct {
    uint64_t width, value;
    size_t pos, end;
    const uint8_t *source;             /* null on encode */
    uint8_t *output;
} Range;

static unsigned count(const Hist *h, unsigned x) {
    if (D_MODE==TINY) return (h->counts[x/2] >> (4*(x%2))) & 15;
    return h->counts[x];
}
static void set_count(Hist *h, unsigned x, unsigned v) {
    if (D_MODE==TINY) {
        unsigned k=4*(x%2);
        h->counts[x/2]=(uint8_t)((h->counts[x/2]&~(15u<<k)) | (v<<k));
    } else h->counts[x]=(uint8_t)v;
}
static void observe(Hist *h, unsigned x, unsigned limit) {
    if (h->sum >= (D_MODE==TINY ? 15 : limit)) {
        h->sum=h->live=0;
        for (unsigned j=0;j<16;j++) {
            unsigned v=count(h,j)/2;
            set_count(h,j,v);
            h->sum+=(uint8_t)v;
            h->live+=v!=0;
        }
    }
    unsigned old=count(h,x);
    set_count(h,x,old+1);
    h->sum++;
    h->live+=!old;
}

static unsigned hash32(uint32_t key, unsigned bits) {
    return (key*UINT32_C(0x9e3779b1))>>(32-bits);
}

static void record(Model *m, unsigned pair, unsigned x) {
    for (unsigned k=0;k<2;k++) {
        unsigned context=k ? 1+(x>>4) : 0;
        unsigned nib=k ? x&15 : x>>4;
        uint32_t key=17*pair+context;
        Slot *slot=m->two+hash32(key,14);
        if (slot->key!=key) *slot=(Slot){.key=key};
        observe(&m->global[context],nib,192);
        observe(&m->one[(pair&255)*17+context],nib,96);
        observe(&slot->hist,nib,96);
    }
}

/* The encoder holds a 48-bit low bound. Carry into an already emitted
 * prefix increments it as a big-endian integer. The decoder keeps only
 * its distance above the low bound. Both discard width % total. */
static int narrow(Range *r, uint64_t unit, unsigned start, unsigned mass) {
    if (r->source) r->value-=unit*start;
    else {
        r->value+=unit*start;
        if (r->value>=FULL) {
            r->value-=FULL;
            size_t k=r->pos;
            do {
                if (k==HEAD) return 0;
            } while (++r->output[--k]==0);
        }
    }
    r->width=mass*unit;
    while (r->width < FULL/256) {
        if (r->pos==r->end) return 0;
        if (r->source) r->value=(r->value<<8)+r->source[r->pos];
        else {
            r->output[r->pos]=(uint8_t)(r->value>>40);
            r->value=(r->value<<8)&(FULL-1);
        }
        r->pos++;
        r->width<<=8;
    }
    return 1;
}

/* A hit emits one binary symbol. On a miss, remove the impossible byte
 * at the low nibble. High and low each mix order 0, 1 and 2. */
static int literal(Range *r, Model *m, unsigned pair, unsigned forbidden,
                   unsigned *byte, size_t i) {
    (void)i;
    unsigned x=0;
    for (unsigned k=0;k<2;k++) {
        unsigned ctx=k ? 1+x : 0;
        unsigned skip=k && (forbidden>>4)==x ? forbidden&15 : 16;
        uint32_t key=pair*17+ctx;
        Slot *slot=m->two+hash32(key,14);
        const Hist empty={0};
        const Hist *g=&m->global[ctx], *a=&m->one[(pair&255)*17+ctx];
        const Hist *b=slot->key==key ? &slot->hist : &empty;
        unsigned base=16+2*g->sum, prior1=a->live+1, prior2=b->live+1;
        unsigned level1=base*(prior1+a->sum);
        unsigned total=level1*(prior2+b->sum);
        unsigned mass[16];
        for (unsigned j=0;j<16;j++)
            mass[j]=((1+2*count(g,j))*prior1 + base*count(a,j))*prior2
                    + level1*count(b,j);
        if (skip<16) {
            total-=mass[skip];
            mass[skip]=0;
        }
        unsigned start=0, nib=0;
        uint64_t unit=r->width/total;
        if (r->source) {
            uint64_t q=r->value/unit;
            if (q>=total) return 0;
            while (q>=start+mass[nib]) { start+=mass[nib]; nib++; }
        } else {
            nib=k ? *byte&15 : *byte>>4;
            for (unsigned j=0;j<nib;j++) start+=mass[j];
        }
        D_EVENT(1+k,start,mass[nib],total,i);
        if (!narrow(r,unit,start,mass[nib])) return 0;
        x=16*x+nib;
    }
    *byte=x;
    return 1;
}

static size_t process(const uint8_t *src, size_t n, int decode, size_t limit,
                      Model *m) {
    Range r={FULL,0,HEAD,limit,decode ? src : NULL,m->stage};
    const uint8_t *past=decode ? m->stage : src;
    if (decode) {
        for (unsigned j=0;j<FINAL;j++) r.value=(r.value<<8)+src[r.pos++];
    } else for (unsigned j=0;j<HEAD;j++) m->stage[j]=(uint8_t)(n>>(8*j));
    uint32_t history=0;
    unsigned next=0, streak=0, pending=0;
    for (size_t i=0;i<n;i++) {
        unsigned x=decode ? 0 : src[i], guess=256, hit=0;
        if (D_MODE!=LITERAL && i>=4) {
            unsigned slot=hash32(history,16);
            if (!streak) next=m->last[slot];
            m->last[slot]=(uint32_t)i;
            if (next && (streak || !memcmp(past+next-4,past+i-4,4))) {
                guess=past[next];
                unsigned bucket=0;
                for (unsigned t=streak;t && bucket<7;t>>=1) bucket++;
                uint16_t *h=m->flag[16*bucket+((history>>4)&15)];
                unsigned misses=2*h[0]+1, total=misses+2*h[1]+1;
                uint64_t unit=r.width/total;
                if (decode && r.value>=unit*total) return 0;
                hit=decode ? r.value>=unit*misses : x==guess;
                unsigned start=hit ? misses : 0, mass=hit ? total-misses : misses;
                D_EVENT(0,start,mass,total,i);
                if (!narrow(&r,unit,start,mass)) return 0;
                if (++h[hit]==4096) { h[0]/=2; h[1]/=2; }
            }
        }
        if (hit) {
            x=guess;
            streak++;
            next++;
        } else {
            streak=0;
            if (!literal(&r,m,history&65535,guess,&x,i)) return 0;
        }
        if (decode) m->stage[i]=(uint8_t)x;
        /* A literal is evidence for the fallback distribution. A
         * successful exact match trains the flag without polluting it. */
        if (!hit || D_MODE==UNGATED)
            m->pending[pending++]=(Event){history&65535,(uint8_t)x};
        if ((i+1)%BATCH==0 || i+1==n) {
            for (unsigned j=0;j<pending;j++)
                record(m,m->pending[j].pair,m->pending[j].x);
            pending=0;
        }
        history=history*256+x;
    }
    D_STATE(m,sizeof *m);
    if (decode) return r.pos==limit && r.value==0 ? r.pos : 0;
    if (limit-r.pos<FINAL) return 0;
    for (int shift=40;shift>=0;shift-=8)
        m->stage[r.pos++]=(uint8_t)(r.value>>shift);
    return r.pos;
}

size_t h4d_enc(const unsigned char *in,size_t n,unsigned char *dst,size_t cap) {
    if (!in || !dst || n<=HEAD+FINAL || n>MAX_RAW || cap<HEAD+FINAL) return 0;
    size_t limit=cap<n ? cap : n-1;
    Model *m=calloc(1,sizeof *m+limit);
    if (!m) return 0;
    size_t z=process(in,n,0,limit,m);
    if (z) memcpy(dst,m->stage,z);
    free(m);
    return z;
}

int h4d_dec(const unsigned char *src,size_t z,unsigned char *out,size_t n) {
    if (!src || !out || z<HEAD+FINAL || z>=n || n>MAX_RAW) return -1;
    for (unsigned j=0;j<HEAD;j++) if (src[j]!=(uint8_t)(n>>(8*j))) return -1;
    Model *m=calloc(1,sizeof *m+n);
    if (!m) return -1;
    int ok=process(src,n,1,z,m)!=0;
    if (ok) memcpy(out,m->stage,n);
    free(m);
    return ok ? 0 : -1;
}

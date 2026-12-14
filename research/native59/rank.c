/* SPDX-License-Identifier: Apache-2.0
 * Code one positive rank and one positive length per maximal run.
 * No packet markers or intermediate byte stream. */
#include "rank.h"
#include "trial.h"
#include <string.h>

typedef struct {
    uint32_t lo,hi,code;
    size_t pos,limit;
    uint8_t *dst;
    const uint8_t *src;
    uint8_t counts[32][32][2], tails[2][32][2];
} coder;

/* Shared high bytes are immutable. Once they have been drained,
 * even the narrowest remaining interval has at least two points. */
static int decision(coder *c,uint8_t counts[2],unsigned bit) {
    uint64_t width=(uint64_t)c->hi-c->lo+1;
    uint32_t part=(uint32_t)(width*(2u*counts[0]+1)/(2u*(counts[0]+counts[1]+1)));
    if (!part) part=1;
    uint32_t edge=c->lo+part;
    if (c->src) bit=c->code>=edge;
    if (bit) c->lo=edge;
    else c->hi=edge-1;
    if (++counts[bit]==192) {
        counts[0]>>=1;
        counts[1]>>=1;
    }
    while (!((c->lo^c->hi)>>24)) {
        if (c->pos==c->limit) return -1;
        if (c->src) c->code=(c->code<<8)|c->src[c->pos];
        else c->dst[c->pos]=(uint8_t)(c->lo>>24);
        ++c->pos;
        c->lo<<=8;
        c->hi=(c->hi<<8)|255u;
    }
    return (int)bit;
}

/* Elias gamma binarisation. Condition the exponent on recent activity,
 * pool low bits across contexts. Bounds apply before any variable shift. */
static unsigned number(coder *c,unsigned ctx,unsigned val,unsigned max) {
    unsigned k=0;
    while (1) {
        int more=decision(c,c->counts[ctx][k],(val>>k)>1);
        if (more<0) return 0;
        if (!more) break;
        if (!(max>>++k)) return 0;
    }
    unsigned result=1;
    while (k) {
        --k;
        int digit=decision(c,c->tails[ctx>>4][k],(val>>k)&1u);
        if (digit<0) return 0;
        result=2*result+(unsigned)digit;
    }
    return result>max?0:result;
}

static unsigned bucket(unsigned x) {
    return (x>1)+(x>3)+(x>15);
}

static int transform(coder *c,const uint8_t *in,uint8_t *out,unsigned n) {
    uint8_t list[256],history[256]={0};
    for (unsigned i=0;i<256;i++) list[i]=(uint8_t)i;
    unsigned last=0,activity=0;
    for (unsigned pos=0;pos<n;) {
        unsigned first=pos==0,rank=0,len=1;
        if (in) {
            rank=(unsigned)((const uint8_t *)memchr(list,in[pos],256)-list)+first;
            while (len<n-pos && in[pos+len]==in[pos]) ++len;
        }
        rank=number(c,last*4+(activity>>2),rank,255+first);
        if (!rank) return -1;
        unsigned i=rank-first;
        uint8_t sym=list[i];
        memmove(list+1,list,i);
        list[0]=sym;
        len=number(c,16+last*4+history[sym],len,n-pos);
        if (!len) return -1;
        if (out) memset(out+pos,sym,len);
        pos+=len;
        history[sym]=(uint8_t)(last=bucket(len));
        activity=activity-(activity>>2)+bucket(rank);
    }
    return 0;
}

int rank_pack(const uint8_t *in,size_t n,uint8_t *out,size_t cap,size_t *written) {
    if (!written) return -1;
    *written=0;
    if (!n || n>N59_MAX || !in || !out || cap<4) return -1;
    coder c={.hi=UINT32_MAX,.dst=out,.limit=cap-4};
    if (transform(&c,in,NULL,(unsigned)n)) return -1;
    for (int i=24;i>=0;i-=8) out[c.pos++]=(uint8_t)(c.lo>>i);
    *written=c.pos;
    return 0;
}

int rank_unpack(const uint8_t *in,size_t z,uint8_t *out,size_t n) {
    if (!n || n>N59_MAX || !in || !out || z<4) return -1;
    coder c={.hi=UINT32_MAX,.src=in,.limit=z};
    while (c.pos<4) c.code=(c.code<<8)|in[c.pos++];
    if (transform(&c,NULL,out,(unsigned)n)) return -1;
    return c.code==c.lo && c.pos==z?0:-1;
}

/* SPDX-License-Identifier: Apache-2.0
 * Native unregistered research codec. All state is private to a call.
 * A distance and additive shift follow from the last two differences.
 * A run is valid even when longer than its distance. */
#include "tc.h"
#include <stdlib.h>

typedef uint8_t Byte;
typedef uint32_t Word;

typedef struct {
    uint16_t count[2];
} Pair;

typedef struct {
    Word prior[65536];       /* 0 = absent, earliest usable position is 3 */
    Pair global[2][256];
    Pair local[2][256][256];
    Pair copy[2][2][2];
    Pair unary[2][16];
    Pair tail[16][16];
} Model;

typedef struct {
    const Byte *in;          /* NULL for writer */
    Byte *out;
    size_t limit, pos;
    Word lo, hi, code;
} Stream;

_Static_assert(sizeof(Model)==789664, "unexpected model layout");

static void observe(Pair *c, int bit)
{
    c->count[bit]++;
    if (c->count[0] + c->count[1] >= 1024) {
        for (unsigned i=0; i<2; ++i)
            c->count[i] = (uint16_t)((c->count[i]+1)/2);
    }
}

/* The arithmetic cutoff represents p/q chance of zero. Every branch
 * remains possible even on an exceptionally narrow carry boundary. */
static int exchange(Stream *a, Pair *model, Pair *backoff, int bit)
{
    Word p = model->count[0] + 1u;
    Word q = p + model->count[1] + 1u;
    if (backoff) {
        Word h = backoff->count[0] + backoff->count[1] + 2u;
        p = model->count[0]*h + 4u*(backoff->count[0]+1u);
        q = (q+2u)*h;
    }
    uint64_t width = (uint64_t)a->hi - a->lo + 1;
    uint64_t step = (width*p)/q;
    if (step == 0) step = 1;
    if (step >= width) step = width-1;
    Word split = a->lo + (Word)step;
    if (a->in) bit = a->code >= split;
    if (bit) a->lo = split;
    else a->hi = split-1;
    observe(model,bit);
    if (backoff) observe(backoff,bit);
    while ((a->lo >> 24) == (a->hi >> 24)) {
        if (a->pos == a->limit) return -1;
        if (a->in) a->code = (a->code << 8) | a->in[a->pos];
        else a->out[a->pos] = (Byte)(a->lo >> 24);
        a->pos++;
        a->lo <<= 8;
        a->hi = (a->hi << 8) | 255u;
    }
    return bit;
}

static unsigned send_length(Stream *a, Model *m, unsigned shifted, unsigned len)
{
    unsigned k=0;
    for (;;) {
        int bit = exchange(a,&m->unary[shifted][k],NULL,(len>>(k+1)) != 0);
        if (bit < 0) return 0;
        if (!bit) break;
        if (++k > 15) return 0;
    }
    unsigned v=1;
    for (unsigned b=0; b<k; ++b) {
        int bit = exchange(a,&m->tail[k][b],NULL,(int)((len>>(k-b-1))&1u));
        if (bit < 0) return 0;
        v = 2*v + (unsigned)bit;
    }
    return v;
}

/* The complete two-difference key, including wraparound. */
static unsigned key(const Byte *x, size_t i)
{
    unsigned u=(Byte)(x[i-2]-x[i-3]), v=(Byte)(x[i-1]-x[i-2]);
    return 256*u+v;
}

static int walk(Stream *a, Model *m, const Byte *x, Byte *dst, size_t n, int runs)
{
    int previous=0;
    for (size_t i=0; i<n;) {
        size_t j = i<3 ? 0 : m->prior[key(x,i)];
        Byte s = j ? (Byte)(x[i-1]-x[j-1]) : 0;
        Byte guess = j ? (Byte)(x[j]+s) : 0;
        int copy=0;
        if (runs && j) {
            Pair *flag = &m->copy[previous][s!=0][i-j<=16];
            copy = exchange(a,flag,NULL,!dst && x[i]==guess);
            if (copy < 0) return 0;
        }
        unsigned len=1;
        if (copy) {
            if (!dst) {
                while (len < 65535 && len < n-i && x[i+len]==(Byte)(x[j+len]+s))
                    ++len;
            }
            len = send_length(a,m,s!=0,len);
            if (!len || len > n-i) return 0;
            if (dst) {
                for (unsigned r=0; r<len; ++r)
                    dst[i+r] = (Byte)(x[j+r]+s);
            }
        } else {
            unsigned last = i ? x[i-1] : 0;
            unsigned delta = dst ? 0 : x[i]^guess, node=1;
            for (unsigned b=8; b>0; --b) {
                int bit=exchange(a,&m->local[j!=0][last][node],&m->global[j!=0][node],
                                 (int)((delta>>(b-1))&1u));
                if (bit < 0) return 0;
                node = node*2 + (unsigned)bit;
            }
            if (dst) dst[i] = (Byte)(node^guess);
        }
        for (size_t h=i; h<i+len; ++h)
            if (h>=3) m->prior[key(x,h)] = (Word)h;
        i += len;
        previous = copy;
    }
    return 1;
}

size_t tc_enc(const Byte *x, size_t n, Byte *out, size_t cap, int mode)
{
    if (!x || !out || !n || n>(1u<<24) || cap<5 || (mode!=0 && mode!=1))
        return 0;
    Model *m = calloc(1,sizeof *m);
    if (!m) return 0;
    out[0] = (Byte)(0xd0+mode);
    Stream a = {.out=out, .limit=cap-4, .pos=1, .hi=UINT32_MAX};
    int ok=walk(&a,m,x,NULL,n,mode);
    free(m);
    if (!ok) return 0;
    for (unsigned i=0; i<4; ++i) out[a.pos++] = (Byte)(a.lo>>(24-8*i));
    return a.pos;
}

int tc_dec(const Byte *in, size_t z, Byte *out, size_t n)
{
    if (!in || !out || !n || n>(1u<<24) || z<5 || (in[0]!=0xd0 && in[0]!=0xd1))
        return -1;
    Model *m = calloc(1,sizeof *m);
    if (!m) return -1;
    Stream a = {.in=in, .limit=z, .pos=5, .hi=UINT32_MAX};
    for (unsigned i=1; i<5; ++i) a.code=(a.code<<8)|in[i];
    int ok=walk(&a,m,out,out,n,in[0]&1);
    free(m);
    return ok && a.pos==z && a.code==a.lo ? 0 : -1;
}

/* Derived from ../../phase4h/e/e.c at 65e0ca3e4dc2e60940df617b201f1fa4629c13d2.
   Phase 4I B adds only a bounded pair index and copy offer. Same E4h1 wire. */
#ifndef I4B_DEPTH
#error "Specify I4B_DEPTH=1 (E1) or 8 (E2)"
#elif I4B_DEPTH != 1 && I4B_DEPTH != 8
#error "Unregistered pair depth"
#endif
/* E4h1. Standalone development codec. See README.md for the experiments. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char byte;
typedef uint32_t u32;
enum { CHUNK=65536, LIMIT=1<<28, RING=1<<17, FAR=1<<17, PROBES=12,
       OP=42, DIST=30, LIT=256, COPY=21, INF=1<<26 };
enum { FIXED, SINGLE, DENSE, SPARSE };

static u32 get(const byte *b, unsigned count) {
    u32 v=0;
    for (unsigned i=0; i<count; ++i) v |= (u32)b[i]<<(8*i);
    return v;
}
static void put(byte *b, u32 v, unsigned count) {
    for (unsigned i=0; i<count; ++i) b[i]=(byte)(v>>(8*i));
}
static unsigned lg(u32 n) {
    unsigned h=0;
    if (n>=65536) { n>>=16; h=16; }
    if (n>=256) { n>>=8; h+=8; }
    if (n>=16) { n>>=4; h+=4; }
    if (n>=4) { n>>=2; h+=2; }
    return h+(n>=2);
}

/* Prefix code. start[w] is the first integer of width w, rank[w] its
   first position in sorted (width, symbol) order. */
typedef struct {
    u32 kind, width, bytes, header, one;
    u32 start[16], rank[16], count[16], code[256];
    byte len[256], sorted[256];
} Book;

static int canonical(Book *b, u32 k) {
    u32 pos=0;
    for (u32 i=0; i<k; i++) if (b->len[i]) b->count[b->len[i]]++;
    u32 next[16];
    for (u32 w=1; w<=15; w++) {
        b->rank[w]=pos;
        next[w]=pos;
        pos+=b->count[w];
        b->start[w]=(b->start[w-1]+b->count[w-1])*2;
        if (b->start[w]+b->count[w]>(1u<<w)) return 0;
    }
    if (b->start[15]+b->count[15]!=(1u<<15)) return 0;
    for (u32 i=0; i<k; i++) {
        u32 w=b->len[i];
        if (!w) continue;
        b->code[i]=b->start[w]+next[w]-b->rank[w];
        b->sorted[next[w]++]=(byte)i;
    }
    return 1;
}

static void fixed(Book *b, u32 k) {
    memset(b,0,sizeof *b);
    b->width=lg(k-1)+1;
    for (u32 i=0; i<k; i++) {
        b->len[i]=(byte)b->width;
        b->code[i]=i;
    }
}

static u32 pop_min(u32 *mass, u32 *q) {
    u32 result=q[1], v=q[q[0]--], j=1;
    while (2*j<=q[0]) {
        u32 c=2*j;
        if (c<q[0] && mass[q[c+1]]<mass[q[c]]) c++;
        if (mass[q[c]]>=mass[v]) break;
        q[j]=q[c];
        j=c;
    }
    q[j]=v;
    return result;
}
static void push(u32 *mass, u32 *q, u32 i) {
    u32 j=++q[0];
    while (j>1 && mass[q[j/2]]>mass[i]) {
        q[j]=q[j/2];
        j/=2;
    }
    q[j]=i;
}

/* Use a prefix tree only when the complete stream strictly shrinks. */
static void train(Book *b, u32 *f, u32 k, u32 extra) {
    u32 mass[512], parent[512], q[257]={0}, symbols=0, plain=extra;
    for (u32 i=0; i<k; i++) if (f[i]) {
        mass[i]=f[i];
        symbols+=f[i];
        push(mass,q,i);
    }
    fixed(b,k);
    plain=(plain+symbols*b->width+7)/8;
    b->bytes=plain;
    if (!symbols) return;
    u32 used=q[0];
    if (used==1) {
        u32 z=1+(extra+7)/8;
        if (z>=plain) return;
        b->kind=SINGLE;
        b->header=1;
        b->bytes=z;
        b->one=q[1];
        b->len[b->one]=0;
        b->code[b->one]=0;
        return;
    }
    u32 last=k-1;
    while (q[0]>1) {
        u32 x=pop_min(mass,q), y=pop_min(mass,q);
        parent[x]=parent[y]=++last;
        mass[last]=mass[x]+mass[y];
        push(mass,q,last);
    }
    u32 bits=extra;
    byte lens[256]={0};
    for (u32 i=0; i<k; i++) if (f[i]) {
        for (u32 t=i; t!=last; t=parent[t]) lens[i]++;
        if (lens[i]>15) return;
        bits+=f[i]*lens[i];
    }
    u32 sparse=1+2*used, dense=k/2, hdr=sparse<dense?sparse:dense;
    u32 z=hdr+(bits+7)/8;
    if (z>=plain) return;
    b->kind=hdr==dense?DENSE:SPARSE;
    b->header=hdr;
    b->bytes=z;
    memcpy(b->len,lens,k);
    if (!canonical(b,k)) {
        fixed(b,k);
        b->bytes=plain;
    }
}

typedef struct {
    const byte *src;
    byte *dst;
    u32 at, limit, bad;
} Bits;

static void append(Bits *s, u32 x, u32 w) {
    if (s->limit-s->at<w) { s->bad=1; return; }
    while (w) {
        u32 rem=8-(s->at&7), take=w<rem?w:rem;
        w-=take;
        s->dst[s->at/8]|=(byte)(((x>>w)&((1u<<take)-1))<<(rem-take));
        s->at+=take;
    }
}
static u32 read_bits(Bits *s, u32 w) {
    if (s->limit-s->at<w) { s->bad=1; return 0; }
    u32 x=0;
    while (w) {
        u32 rem=8-(s->at&7), take=w<rem?w:rem;
        x=(x<<take)|((s->src[s->at/8]>>(rem-take))&((1u<<take)-1));
        s->at+=take;
        w-=take;
    }
    return x;
}
static void emit(Bits *s, const Book *b, u32 x) {
    append(s,b->code[x],b->len[x]);
}
static u32 symbol(Bits *s, const Book *b) {
    if (b->kind==SINGLE) return b->one;
    if (b->kind==FIXED) return read_bits(s,b->width);
    u32 v=0;
    for (u32 w=1; w<=15; w++) {
        v=(v<<1)|read_bits(s,1);
        u32 index=v-b->start[w];
        if (index<b->count[w]) return b->sorted[b->rank[w]+index];
    }
    s->bad=1;
    return 0;
}
static void write_book(byte *p, const Book *b, u32 k, Bits *s) {
    put(p,b->bytes*4+b->kind,3);
    p+=3;
    memset(p,0,b->bytes);
    if (b->kind==SINGLE) *p=(byte)b->one;
    if (b->kind==DENSE) {
        for (u32 i=0; i<k; i+=2) p[i/2]=(byte)(b->len[i]*16+b->len[i+1]);
    }
    if (b->kind==SPARSE) {
        for (u32 i=0; i<k; i++) if (b->len[i]) {
            p[2*(*p)+1]=(byte)i;
            p[2*(*p)+2]=b->len[i];
            (*p)++;
        }
    }
    *s=(Bits){ .dst=p+b->header, .limit=(b->bytes-b->header)*8 };
}
static int read_book(const byte *p, Book *b, u32 k, Bits *s) {
    u32 z=b->bytes;
    if (b->kind==FIXED) b->width=lg(k-1)+1;
    if (b->kind==SINGLE) {
        if (!z || *p>=k) return 0;
        b->one=*p;
        b->header=1;
    }
    if (b->kind==DENSE) {
        if (z<k/2) return 0;
        b->header=k/2;
        for (u32 i=0; i<k; i++) b->len[i]=(p[i/2]>>(i%2?0:4))&15;
    }
    if (b->kind==SPARSE) {
        if (!z || z<1u+2u*(*p)) return 0;
        b->header=1+2*(*p);
        for (u32 j=1; j<b->header; j+=2) {
            if (p[j]>=k || !p[j+1] || p[j+1]>15 || (j>1 && p[j]<=p[j-2])) return 0;
            b->len[p[j]]=p[j+1];
        }
    }
    if (b->kind>=DENSE && !canonical(b,k)) return 0;
    *s=(Bits){ .src=p+b->header, .limit=(z-b->header)*8 };
    return 1;
}

typedef struct { u32 d, len; } Edge;
typedef struct { u32 price, a, b; Edge via; } Node;
typedef struct { Edge near, best; } Offers;
typedef struct {
    u32 head[CHUNK], prev[RING], sparse[FAR];
    u32 pair_head[CHUNK];
    uint16_t back[I4B_DEPTH==1 ? CHUNK : RING];
    Offers offer[CHUNK];
    Node node[CHUNK+1];
    Edge path[CHUNK+1];
} Work;
typedef struct { Book op, dist, lit; u32 mode; } Model;
static u32 charge(const Model *m) {
    return 10+m->op.bytes+m->dist.bytes+m->lit.bytes;
}
static u32 prediction(const byte *p, u32 i, u32 a, u32 mode) {
    u32 d=mode==1?a:mode==2?1:mode==3?4:0;
    return d && i>=d?p[i-d]:0;
}
static u32 length_class(u32 x) { return x<8?x:5+lg(x); }
static u32 extra_len(u32 c) { return c<8?0:c-5; }
static u32 dist_class(u32 a, u32 b, u32 d) {
    return d==a?0:d==b?1:2+lg(d);
}
static u32 extra_dist(u32 c) { return c<2?0:c-2; }
static u32 price(const Book *b, u32 c) {
    /* Unseen pilot symbol. Re-estimation will charge its actual code. */
    return b->len[c] || (b->kind==SINGLE && c==b->one)?b->len[c]:15;
}
static u32 ll_cost(const Book *op, u32 x) {
    u32 c=length_class(x);
    return price(op,c)+extra_len(c);
}
static u32 match(const byte *p, u32 i, u32 d, u32 limit) {
    if (!d || d>i) return 0;
    u32 l=0;
    while (l<limit && p[i+l]==p[i+l-d]) l++;
    return l;
}

/* Build once for both passes. Defer the start at the final byte of
   each epoch until a successor exists. A zero link terminates the walk. */
static void index_pairs(Work *w, const byte *p, u32 base, u32 n) {
    for (u32 i=base-(base!=0); i+1<base+n; i++) {
        u32 key=get(p+i,2), prev=w->pair_head[key], delta=i+1-prev;
        w->pair_head[key]=i+1;
        w->back[i%(I4B_DEPTH==1 ? CHUNK : RING)] =
            prev && delta<CHUNK ? (uint16_t)delta : 0;
    }
}

static u32 pair_offer(const Work *w, const Model *m, const Node *u,
                      Offers o, u32 i) {
    u32 best=0, bits=INF, d=0;
    for (u32 step=0; step<I4B_DEPTH; step++) {
        u32 delta=w->back[(i-d)%(I4B_DEPTH==1 ? CHUNK : RING)];
        if (!delta || d+delta>=CHUNK) break;
        d+=delta;
        /* E has already relaxed these endpoints with their true classes. */
        if (d==u->a || d==u->b || (o.near.len>=3 && d==o.near.d) ||
            (o.best.len>=3 && d==o.best.d)) continue;
        u32 k=2+lg(d), cost=price(&m->dist,k)+extra_dist(k);
        if (cost<bits) { bits=cost; best=d; }
    }
    return best;
}

/* Every byte enters the chain. At long matches, skip expensive probes
   in the interior but still index those bytes. Sparse is content sampled. */
static void find(Work *w, const byte *p, u32 base, u32 n) {
    index_pairs(w,p,base,n);
    memset(w->offer,0,n*sizeof(Offers));
    u32 skip=0;
    for (u32 j=0; j+3<=n; j++) {
        u32 i=base+j, left=n-j;
        u32 h=(get(p+i,3)*0x9e3779b1u)>>16, prev=w->head[h];
        w->prev[i%RING]=prev;
        w->head[h]=i+1;
        u32 distant=0;
#ifndef H4E_LOCAL
        if (left>=8) {
            u32 mix=(get(p+i,4)*0xb5297a4du) ^ (get(p+i+4,4)*0x68e31da5u);
            mix^=mix>>16;
            if (!(mix&15)) {
                u32 slot=(mix>>4)%FAR;
                distant=w->sparse[slot];
                w->sparse[slot]=i+1;
            }
        }
#endif
        if (j<skip) continue;
        Offers *o=w->offer+j;
        for (u32 step=0; step<PROBES && prev; step++) {
            u32 d=i+1-prev;
            if (d>=RING) break;
            u32 len=match(p,i,d,left);
            if (len>=3 && !o->near.d) o->near=(Edge){d,len};
            if (len>o->best.len) o->best=(Edge){d,len};
            if (len>=128) break;
            prev=w->prev[(i-d)%RING];
        }
        if (distant) {
            u32 d=i+1-distant, len=match(p,i,d,left);
            if (len>o->best.len) o->best=(Edge){d,len};
        }
        if (o->best.len>=128) skip=j+o->best.len;
    }
}

static void relax(Node *to, u32 cost, u32 a, u32 b, u32 d, u32 len) {
    if (cost<to->price) *to=(Node){cost,a,b,{d,len}};
}
static void copies(Node *u, const Model *m, u32 d, u32 len) {
    if (len<2) return;
    u32 k=dist_class(u->a,u->b,d), b=d==u->a?u->b:u->a;
    u32 prefix=u->price+price(&m->dist,k)+extra_dist(k);
    /* Each represented endpoint pays its true prefix + exact extra bits.
       At most one endpoint per length class beyond length nine. */
    while (len>=2) {
        u32 c=length_class(len-2), w=extra_len(c);
        relax(u+len,prefix+price(&m->op,c+COPY)+w,d,b,d,len);
        if (c>8) len=(1u<<w)+1;
        else if (c==8) len=9;
        else len--;
    }
}

/* One survivor per position. Exact edge prices for supported pilot
   symbols do not make this an exact solver (offset state, run state,
   endpoint and search pruning, then refitted tables). */
static u32 parse(Work *w, const byte *p, u32 base, u32 n, const Model *m) {
    Node *nodes=w->node;
    for (u32 i=1; i<=n; i++) nodes[i].price=INF;
    nodes[0]=(Node){0,1,4,{0,0}};
    for (u32 j=0; j<n;) {
        u32 i=base+j, left=n-j, cap=left<128?left:128;
        Node *u=nodes+j;
        u32 run=u->via.d?0:u->via.len;
        u32 res=(p[i]-prediction(p,i,u->a,m->mode))&255;
        u32 cost=u->price+price(&m->lit,res)+ll_cost(&m->op,run);
        if (run) cost-=ll_cost(&m->op,run-1);
        relax(u+1,cost,u->a,u->b,0,run+1);
        Offers o=w->offer[j];
        copies(u,m,u->a,match(p,i,u->a,cap));
        copies(u,m,u->b,match(p,i,u->b,cap));
        if (o.near.d!=o.best.d && o.near.len>=3) copies(u,m,o.near.d,o.near.len);
        if (o.best.len>=3) copies(u,m,o.best.d,o.best.len);
        if (left>=2) {
            u32 pair=pair_offer(w,m,u,o,i);
            if (pair) copies(u,m,pair,2);
        }
        j+=o.best.len>=128?o.best.len:1;
    }
    u32 count=0;
    for (u32 j=n; j;) {
        Edge e=nodes[j].via;
        w->path[count++]=e;
        j-=e.len;
    }
    return count;
}

static void fit(Model *m, const Edge *path, u32 count, const byte *p, u32 i) {
    u32 of[OP]={0}, df[DIST]={0}, lf[4][LIT]={{0}}, oe=0, de=0;
    u32 a=1,b=4;
    while (count) {
        Edge e=path[--count];
        u32 c=length_class(e.len-1-(e.d!=0));
        ++of[c+(e.d?COPY:0)];
        oe+=extra_len(c);
        if (e.d) {
            u32 k=dist_class(a,b,e.d);
            ++df[k];
            de+=extra_dist(k);
            if (e.d!=a) { b=a; a=e.d; }
            i+=e.len;
        } else {
            for (u32 j=0; j<e.len; j++,i++)
                for (u32 r=0; r<4; r++)
                    ++lf[r][(p[i]-prediction(p,i,a,r))&255];
        }
    }
    train(&m->op,of,OP,oe);
    train(&m->dist,df,DIST,de);
    train(&m->lit,lf[0],LIT,0);
    m->mode=0;
#ifndef H4E_PLAIN
    for (u32 r=1; r<4; r++) {
        Book t;
        train(&t,lf[r],LIT,0);
        if (t.bytes<m->lit.bytes) { m->mode=r; m->lit=t; }
    }
#endif
}

static int write_chunk(byte *out, const Model *m, const Edge *path,
                       u32 count, const byte *p, u32 i) {
    Bits op,dist,lit;
    *out++=(byte)m->mode;
    write_book(out,&m->op,OP,&op);
    out+=3+m->op.bytes;
    write_book(out,&m->dist,DIST,&dist);
    out+=3+m->dist.bytes;
    write_book(out,&m->lit,LIT,&lit);
    u32 a=1,b=4;
    while (count) {
        Edge e=path[--count];
        u32 x=e.len-1-(e.d!=0), c=length_class(x);
        emit(&op,&m->op,c+(e.d?COPY:0));
        append(&op,x,extra_len(c));
        if (e.d) {
            u32 k=dist_class(a,b,e.d);
            emit(&dist,&m->dist,k);
            append(&dist,e.d,extra_dist(k));
            if (e.d!=a) { b=a; a=e.d; }
            i+=e.len;
        } else {
            for (u32 j=0; j<e.len; j++,i++)
                emit(&lit,&m->lit,(p[i]-prediction(p,i,a,m->mode))&255);
        }
    }
    return !(op.bad || dist.bad || lit.bad || op.limit-op.at>=8 ||
             dist.limit-dist.at>=8 || lit.limit-lit.at>=8);
}

size_t h4e_enc(const byte *p, size_t n, byte *dst, size_t cap) {
    if (!p || !dst || n<=18 || n>LIMIT || cap<8) return 0;
    Work *w=calloc(1,sizeof *w);
    if (!w) return 0;
    byte *stage=malloc(n);
    if (!stage) { free(w); return 0; }
    memcpy(stage,"E4h1",4);
    put(stage+4,(u32)n,4);
    size_t z=8;
    for (u32 base=0; base<n; base+=CHUNK) {
        u32 span=n-base<CHUNK?(u32)n-base:CHUNK;
        Model first, m;
        find(w,p,base,span);
        fixed(&first.op,OP);
        fixed(&first.dist,DIST);
        fixed(&first.lit,LIT);
        first.mode=0;
        u32 count=parse(w,p,base,span,&first);
        fit(&m,w->path,count,p,base);
#ifndef H4E_ONCE
        count=parse(w,p,base,span,&m);
        fit(&m,w->path,count,p,base);
#endif
        u32 used=charge(&m);
        if (used>=span) used=span+1;
        if (z+used>=n || z+used>cap) { z=0; break; }
        if (used>span) {
            stage[z]=4;
            memcpy(stage+z+1,p+base,span);
        } else if (!write_chunk(stage+z,&m,w->path,count,p,base)) {
            z=0;
            break;
        }
        z+=used;
    }
    if (z) memcpy(dst,stage,z);
    free(stage);
    free(w);
    return z;
}

static int finished(Bits *s) {
    u32 rem=s->limit-s->at;
    return !s->bad && rem<8 && read_bits(s,rem)==0;
}
static int read_chunk(const byte **at, const byte *end, byte *p, u32 i, u32 stop) {
    const byte *src=*at;
    if (src==end) return 0;
    u32 mode=*src++;
    if (mode==4) {
        if (end-src<stop-i) return 0;
        memcpy(p+i,src,stop-i);
        *at=src+(stop-i);
        return 1;
    }
    if (mode>3) return 0;
    const u32 alphabet[3]={OP,DIST,LIT};
    Book m[3]={0};
    Bits s[3];
    for (u32 j=0; j<3; j++) {
        if (end-src<3) return 0;
        u32 h=get(src,3);
        src+=3;
        m[j].bytes=h>>2;
        m[j].kind=h&3;
        if (end-src<m[j].bytes || !read_book(src,m+j,alphabet[j],s+j)) return 0;
        src+=m[j].bytes;
    }
    if ((size_t)(src-*at)>=stop-i) return 0;
    u32 a=1,b=4;
    while (i<stop) {
        u32 op=symbol(s,m);
        if (op>=OP) return 0;
        u32 c=op%COPY;
        u32 x=c<8?c:(1u<<(c-5))|read_bits(s,c-5);
        u32 len=x+1+(op>=COPY);
        if (s[0].bad || len>stop-i) return 0;
        if (op>=COPY) {
            u32 k=symbol(s+1,m+1);
            if (k>=DIST) return 0;
            u32 d=k==0?a:k==1?b:(1u<<(k-2))|read_bits(s+1,k-2);
            if (s[1].bad || d>i || (k>=2 && (d==a || d==b))) return 0;
            if (d!=a) { b=a; a=d; }
            for (u32 j=0; j<len; j++,i++) p[i]=p[i-d];
        } else {
            for (u32 j=0; j<len; j++,i++) {
                u32 r=symbol(s+2,m+2);
                if (s[2].bad) return 0;
                p[i]=(byte)(r+prediction(p,i,a,mode));
            }
        }
    }
    *at=src;
    return finished(s) && finished(s+1) && finished(s+2);
}
int h4e_dec(const byte *src, size_t z, byte *dst, size_t n) {
    if (!src || !dst || n<=18 || n>LIMIT || z<8 || z>=n ||
        memcmp(src,"E4h1",4) || get(src+4,4)!=n) return -1;
    byte *stage=malloc(n);
    if (!stage) return -1;
    const byte *cur=src+8, *end=src+z;
    int ok=1;
    for (u32 i=0; i<n && ok; i+=CHUNK)
        ok=read_chunk(&cur,end,stage,i,n-i<CHUNK?(u32)n:i+CHUNK);
    ok=ok && cur==end;
    if (ok) memcpy(dst,stage,n);
    free(stage);
    return ok?0:-1;
}

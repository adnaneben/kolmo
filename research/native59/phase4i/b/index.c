/* Direct predecessor reference, independent of the rolling compact index.
   Run through three full epochs and a partial fourth epoch under sanitizers. */
#include <assert.h>
#include <stdio.h>
#include "b.c"

enum { N=3*CHUNK+18 };
static byte p[N];
static u32 last[CHUNK], previous[N];

int main(void) {
    Work *w=calloc(1,sizeof *w);
    assert(w);
    u32 state=0x4b1104;
    for (u32 i=0; i<N; ++i) {
        state=1664525u*state+1013904223u;
        p[i]=(byte)(i>CHUNK+60 && i<2*CHUNK+32 ? 3 : state>>25);
    }
    p[10]=p[CHUNK+9]=255;
    p[11]=p[CHUNK+10]=1;
    p[20]=p[CHUNK+20]=255;
    p[21]=p[CHUNK+21]=2;
    p[CHUNK-1]=p[CHUNK+33]=p[N-2]=254;
    p[CHUNK]=p[CHUNK+34]=p[N-1]=5;
    for (u32 i=0; i+1<N; ++i) {
        u32 k=256u*p[i]+p[i+1];
        previous[i]=last[k];
        last[k]=i+1;
    }
    Model m={0};
    const byte lengths[]={3,4,5,5,1,2};
    m.dist.kind=SPARSE;
    memcpy(m.dist.len,lengths,sizeof lengths);
    assert(canonical(&m.dist,DIST));
    u32 checked=0, links=0, offered=0;
    for (u32 base=0; base<N; base+=CHUNK) {
        u32 span=N-base<CHUNK ? N-base : CHUNK;
        index_pairs(w,p,base,span);
        for (u32 i=base; i+1<base+span; ++i) {
            Node u={.a=1,.b=4};
            Offers o={{2,3},{6,3}};
            u32 best=0, least=INF, at=i;
            for (u32 step=0; step<I4B_DEPTH; ++step) {
                u32 ring=sizeof w->back/sizeof w->back[0];
                u32 prev=previous[at];
                u32 d=i+1-prev;
                u32 gap=at+1-prev;
                assert(w->back[at%ring]==(prev && gap<CHUNK ? gap : 0));
                if (!prev || d>=CHUNK) break;
                at=prev-1;
                links++;
                assert(p[at]==p[i] && p[at+1]==p[i+1]);
                if (d==1 || d==4 || d==2 || d==6) continue;
                u32 bits=0;
                while ((2u<<bits)<=d) ++bits;
                u32 cost=bits+(bits+2<6 ? lengths[bits+2] : 15);
                if (cost<least) { least=cost; best=d; }
            }
            assert(pair_offer(w,&m,&u,o,i)==best);
            if (i==CHUNK+9) assert(best==65535);
            if (i==CHUNK+33) assert(best==34);
            if (i==CHUNK+20 || i==N-2) assert(!best);
            checked++;
            offered+=best!=0;
        }
    }
    assert(checked==N-4);
    printf("depth=%u starts=%u links=%u offers=%u\n",
           I4B_DEPTH,checked,links,offered);
    free(w);
    return 0;
}

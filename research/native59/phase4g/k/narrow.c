/* SPDX-License-Identifier: Apache-2.0
 * Compare exact KRC1 plans to a restricted width control. Reuse Kolmo's
 * unchanged residue, encoder and decoder in this private translation unit. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include <assert.h>
#include <stdio.h>
#include "experimental/krc.c"
#ifdef NDEBUG
#error "Test assertions required"
#endif

typedef struct {
    size_t symbols, costs, prefix_costs, pruned;
} Work;

/* Between two present lengths, raising width never removes an exception.
 * At a prefix, still charge ALL words for their low bits. The remaining
 * exceptions can only increase each price. Tie goes to the earlier plan. */
static int scan(unsigned words, unsigned seen, const unsigned hist[33],
                uint64_t mask, unsigned *best, krc_plan *out, Work *w) {
    unsigned exceptions=seen;
    while (mask) {
        unsigned width=(unsigned)__builtin_ctzll(mask);
        mask &= mask-1;
        unsigned packed=(words*width+7)/8;
        if (packed>=*best) break;
        exceptions-=hist[width];
        unsigned size=packed+5*exceptions;
        if (seen!=words) {
            w->prefix_costs++;
            if (size<*best) return 1;
        } else {
            w->costs++;
            if (size<*best) {
                *best=size;
                out->width=width;
                out->exceptions=exceptions;
            }
        }
    }
    return 0;
}
static krc_plan adaptive(const uint8_t *p,unsigned words,int bytes,Work *w) {
    unsigned best=words*4;
    krc_plan winner={0};
    for (unsigned c=1;c<KRC_CANDIDATES && best;c++) {
        unsigned mode=c==1 ? 1 : 2+(c-2)%3;
        unsigned stride=c==1 ? 1 : 1u<<((c-2)/3);
        unsigned h[33]={0}, i=0;
        uint64_t mask=1;
        krc_plan t={mode,stride,0,0};
        unsigned start=best;
        for (;i<words;i++) {
            unsigned width=bits(residue(p,i,mode,stride));
            if (bytes) width=(width+7)&~7u;
            h[width]++;
            mask|=UINT64_C(1)<<width;
            w->symbols++;
            if (i==63 && words>=128 && !scan(words,64,h,mask,&best,&t,w)) {
                w->pruned++;
                break;
            }
        }
        if (i==words) {
            scan(words,words,h,mask,&best,&t,w);
            if (best<start) winner=t;
        }
    }
    return winner;
}

static uint32_t rng(uint32_t *v) {
    return *v=*v*1664525u+1013904223u;
}
static void generate(uint8_t *x,size_t n,int kind) {
    uint32_t seed=0x52f307d9, value=0;
    for (size_t i=0;i<n/4;i++) {
        uint32_t t=rng(&seed);
        switch (kind) {
        case 0: value=t; break;
        case 1: value=0; break;
        case 2: value+=1000+(t>>30); break;
        case 3: value+=i%101 ? t>>27 : t; break;
        case 4: value=t>>(32-(1+i/256%31)); break;
        case 5: value=i%4==0 ? t : (uint32_t)i; break;
        case 6: value=(uint32_t)i*i+0x80000000u; break;
        case 7: value=t>>(i/64%2 ? 31 : 6); break;
        default: value=(i%2 ? UINT32_MAX : 0)^(t>>21);
        }
        wr32(x+4*i,value);
    }
    for (size_t i=n-n%4;i<n;i++) x[i]=(uint8_t)rng(&seed);
}
static FILE *stream;
static void sample(const char *name,int kind,size_t n,int keep) {
    size_t tiles=krc_plan_count(n), cap=krc_bound(n);
    uint8_t *x=malloc(n+1), *r=malloc(n+1), *a=malloc(cap), *b=malloc(cap);
    krc_plan *p=calloc(tiles+1,sizeof *p), *q=calloc(tiles+1,sizeof *q);
    assert(x && r && a && b && p && q);
    generate(x,n,kind);
    assert(!krc_plan_cpu(x,n,p,tiles,1));
    int64_t z=krc_encode(x,n,p,tiles,a,cap);
    assert(z>=32 && (size_t)z<=cap);
    for (int bytes=0;bytes<=1;bytes++) {
        Work w={0};
        size_t raw=0, exceptions=0, narrow=0;
        for (size_t j=0;j<tiles;j++) {
            size_t left=n/4-256*j;
            q[j]=adaptive(x+j*1024,left<256?(unsigned)left:256,bytes,&w);
            raw+=!q[j].mode;
            exceptions+=q[j].exceptions;
            narrow+=!!(q[j].width%8);
            if (!bytes) assert(!memcmp(p+j,q+j,sizeof *p));
        }
        assert(krc_encode(x,n,q,tiles,b,cap-1)==KRC_ERR_CAPACITY);
        int64_t got=krc_encode_threads(x,n,q,tiles,b,cap,keep?4:1);
        assert(got>=z && (size_t)got<=cap);
        if (!bytes) assert(got==z && !memcmp(a,b,(size_t)z));
        assert(krc_decompress(b,got,r,n)==(int64_t)n && !memcmp(r,x,n));
        if (keep) {
            assert(fwrite(x,1,n,stream)==n && fwrite(b,1,got,stream)==(size_t)got);
            assert(fwrite(r,1,n,stream)==n);
            assert(krc_decompress(b,got-1,r,n)<0 && krc_decompress(b,got,r,n-1)<0);
            b[got-1]^=1;
            assert(krc_decompress(b,got,r,n)<0);
            printf("%s,%s,%zu,%zu,%lld,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n",
                name,bytes?"byte":"exact",n,cap,(long long)got,tiles,raw,narrow,exceptions,
                (KRC_CANDIDATES-1)*(n/4),w.symbols,tiles*(KRC_CANDIDATES-1)*33,
                w.costs,w.prefix_costs,w.pruned);
        }
    }
    free(x); free(r); free(a); free(b); free(p); free(q);
}
int main(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    assert(qos_class_self()==QOS_CLASS_BACKGROUND);
#endif
    const char *names[]={"noise","zero","ticks","spikes","stepped","mixed4","quadratic","bursts","alternating"};
    stream=fopen("numeric.raw","wb");
    assert(stream);
    puts("input,width,n,cap,frame_bytes,tiles,raw,nonbyte,exceptions,stock_residues,trial_residues,stock_widths,final_widths,prefix_widths,pruned");
    for (unsigned i=0;i<9;i++) sample(names[i],i,65539+4*i,1);
    for (unsigned n=0;n<=1031;n++) sample("tail",n%9,n,0);
    assert(!fclose(stream));
    puts("tail_lengths,1032,plans_per_length,2");
}

/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code. Randomized equivalence test for phase4j (lane A, "same bytes,
 * faster"). It proves on thousands of small inputs that
 *   1. phase4j/sort.c (fast sorter) gives the same suffix array, the same BWT column and the same sampled rows
 *      as Codex's phase4b/sort.c (linked as ref_b4_sa / ref_b4_forward, see build.sh), and that the column
 *      inverts with phase4j/inverse.c;
 *   2. phase4j/runs.h (runs_fast) is the same codec as Codex's phase4b/runs.h (runs): equal return values and
 *      equal bytes at ample, exact and too-small capacities; each decoder restores the other's stream; on
 *      truncated, bit-flipped and random streams both decoders give the same verdict and, when both accept,
 *      the same bytes; neither writes past out[n] (sentinel) or reads past the stream (exact-size buffers, so
 *      AddressSanitizer catches it in the sanitizer build);
 *   3. phase4j/copy.h (rolling hash, early stop) is the same long-copy prefilter as Codex's phase4b/copy.h:
 *      reduce() gives the same length and bytes without a cap, and the same accept/reject decision and bytes
 *      under frame.c's cap n*7/8-4; expand() gives the same verdict and bytes on the reduced stream and on
 *      damaged streams (and the wrong length n).
 * Inputs (fixed seed, so every run tests the same cases): empty, one byte, all equal, periodic (period 1..40),
 * random over 2, 4 and 256 symbols, long runs, Fibonacci words (deep SA-IS recursion), skewed text-like
 * bytes and random bytes with long copies of earlier stretches (so that the prefilter finds copies); lengths 0 to 70000 (every length 0..300 at least once, plus 65535..65537 and 70000), and the BWT
 * column of every input as a second run-coder input.
 *   equiv_test [CASES [SEED]]     prints a summary line; exit 0 = equal, 1 = mismatch (first one is printed). */
#include "transform.h"
#include "runs.h"
#include "../phase4b/runs.h"
/* Codex's prefilter under other names, then phase4j's (both are header-only and use the same identifiers). */
#define slot ref_slot
#define reduce ref_reduce
#define expand ref_expand
#define DICT REF_DICT
#define MIN_COPY REF_MIN_COPY
#define ESCAPE REF_ESCAPE
#include "../phase4b/copy.h"
#undef slot
#undef reduce
#undef expand
#undef DICT
#undef MIN_COPY
#undef ESCAPE
#include "copy.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ref_b4_sa(const uint8_t *,int32_t *,int,int);
int ref_b4_forward(const uint8_t *,uint8_t *,int32_t *,int,int,int32_t *,int);

static uint64_t state;
static uint64_t rnd(void) { /* splitmix64 */
    uint64_t z=(state+=UINT64_C(0x9E3779B97F4A7C15));
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static unsigned below(unsigned k) { return k?(unsigned)(rnd()%k):0; }
static unsigned long sorts,columns,streams,damaged,accepted,inputs_bytes,reduced,copy_damaged,copy_accepted;
static const char *kind_name;
static void fail(const char *what,unsigned n) {
    fprintf(stderr,"MISMATCH: %s (kind %s, n=%u)\n",what,kind_name,n);
    exit(1);
}
static void *xmalloc(size_t n) {
    void *p=malloc(n?n:1);
    if(!p) { fprintf(stderr,"out of memory\n"); exit(2); }
    return p;
}
static const char *const kinds[]={"empty","one","equal","periodic","random2","random4","random256","runs",
    "fibonacci","text","copies"};
enum { KINDS=sizeof kinds/sizeof *kinds };
static void generate(uint8_t *x,unsigned n,int kind) {
    switch(kind) {
    case 0: break;
    case 1: case 2: { uint8_t c=(uint8_t)rnd(); for(unsigned i=0;i<n;i++) x[i]=c; break; }
    case 3: {
        unsigned p=1+below(40); uint8_t pat[40];
        unsigned sym=1+below(rnd()&1?4:256);
        for(unsigned i=0;i<p;i++) pat[i]=(uint8_t)below(sym);
        for(unsigned i=0;i<n;i++) x[i]=pat[i%p];
        /* sometimes one change in the middle, so that the period almost holds */
        if(n && rnd()&1) x[below(n)]^=1;
        break;
    }
    case 4: for(unsigned i=0;i<n;i++) x[i]=(uint8_t)(rnd()&1); break;
    case 5: for(unsigned i=0;i<n;i++) x[i]=(uint8_t)("ACGT"[rnd()&3]); break;
    case 6: for(unsigned i=0;i<n;i++) x[i]=(uint8_t)rnd(); break;
    case 7: {
        unsigned sym=2+below(255);
        for(unsigned i=0;i<n;) {
            uint8_t c=(uint8_t)below(sym);
            unsigned len=1+(rnd()&3?below(8):below(rnd()&7?200:5000));
            for(unsigned j=0;j<len && i<n;j++) x[i++]=c;
        }
        break;
    }
    case 8: { /* Fibonacci word over {a,b}: maximal repetition, deep recursion */
        uint8_t a=(uint8_t)rnd(),b=(uint8_t)(a+1+below(255));
        unsigned i=0;
        if(n) x[i++]=a;
        if(i<n) x[i++]=b; /* s1="a" s2="ab"; s(k)=s(k-1)s(k-2) built in place */
        unsigned prev=1,cur=2;
        while(i<n) {
            for(unsigned j=0;j<prev && i<n;j++) x[i++]=x[j];
            unsigned t=cur; cur+=prev; prev=t;
        }
        break;
    }
    case 10: { /* random bytes (ESCAPE included) with long copies of earlier stretches */
        for(unsigned i=0;i<n;) {
            if(i>=64 && rnd()&1) {
                unsigned len=64+below(rnd()&3?200:3000),from=below(i);
                for(unsigned j=0;j<len && i<n;j++) x[i++]=x[from+j];
            } else {
                unsigned len=1+below(300);
                for(unsigned j=0;j<len && i<n;j++) x[i++]=rnd()&7?(uint8_t)rnd():(uint8_t)253;
            }
        }
        break;
    }
    default: { /* skewed: geometric symbol distribution with word-like repeats */
        static const char *words[]={"the ","and ","of ","to ","in ","kolmo ","block ","sort "};
        for(unsigned i=0;i<n;) {
            if(rnd()&1) { const char *w=words[rnd()&7]; while(*w && i<n) x[i++]=(uint8_t)*w++; }
            else { unsigned v=0; while(v<200 && rnd()&1) v++; x[i++]=(uint8_t)(32+v%95); }
        }
        break;
    }
    }
}
/* Part 2: one run-coder input u[0..n). */
static void coder(const uint8_t *u,unsigned n) {
    unsigned cap=n+n/2+64;
    uint8_t *a=xmalloc(cap),*b=xmalloc(cap),*d=xmalloc((size_t)n+1),*e=xmalloc((size_t)n+1);
    int za=runs(u,NULL,n,a,NULL,cap),zb=runs_fast(u,NULL,n,b,NULL,cap);
    if(za!=zb || (za>0 && memcmp(a,b,(size_t)za))) fail("encoded bytes",n);
    streams++;
    /* capacities around the result and a few random smaller ones: same success, same bytes on success */
    unsigned caps[6]={za>0?(unsigned)za:5,za>0?(unsigned)za-1:4,5,below(cap+1),below(za>0?(unsigned)za+1:8),4};
    for(int k=0;k<6;k++) {
        unsigned c=caps[k];
        uint8_t *p=xmalloc(c),*r=xmalloc(c);
        int x1=runs(u,NULL,n,p,NULL,c),x2=runs_fast(u,NULL,n,r,NULL,c);
        if(x1!=x2 || (x1>0 && memcmp(p,r,(size_t)x1))) fail("capacity verdict or bytes",n);
        if(k==0 && za>0 && x1!=za) fail("exact capacity",n);
        free(p); free(r);
    }
    if(za>0) {
        /* exact-size copy, so that a read past the stream is an ASan error */
        uint8_t *s=xmalloc((size_t)za);
        memcpy(s,a,(size_t)za);
        d[n]=e[n]=0x5a;
        if(runs_fast(NULL,d,n,NULL,s,(unsigned)za)!=(int)n || memcmp(d,u,n) || d[n]!=0x5a) fail("fast decode",n);
        if(runs(NULL,e,n,NULL,s,(unsigned)za)!=(int)n || memcmp(e,u,n) || e[n]!=0x5a) fail("reference decode",n);
        /* damaged streams: truncation, bit flips, a random tail, random bytes; then a wrong length n */
        for(int t=0;t<8;t++) {
            unsigned z=(unsigned)za;
            uint8_t *m=xmalloc(z);
            memcpy(m,s,z);
            unsigned use=z,want=n;
            switch(t) {
            case 0: use=z-1; break;
            case 1: use=z>5?5+below(z-5):z; break;
            case 2: case 3: case 4: { unsigned flips=1+below(3); for(unsigned f=0;f<flips;f++) m[below(z)]^=(uint8_t)(1u<<below(8)); break; }
            case 5: for(unsigned i=below(z);i<z;i++) m[i]=(uint8_t)rnd(); break;
            case 6: for(unsigned i=0;i<z;i++) m[i]=(uint8_t)rnd(); break;
            default: want=n>1?n-1-below(n-1):n+1; break;
            }
            uint8_t *mm=xmalloc(use); /* exact-size copy of the part the decoder is given */
            memcpy(mm,m,use);
            uint8_t *o1=xmalloc((size_t)want+1),*o2=xmalloc((size_t)want+1);
            o1[want]=o2[want]=0xa5;
            int v1=runs(NULL,o1,want,NULL,mm,use),v2=runs_fast(NULL,o2,want,NULL,mm,use);
            if(v1!=v2) fail("damaged-stream verdict",n);
            if(o1[want]!=0xa5 || o2[want]!=0xa5) fail("write past out[n]",n);
            if(v1>0) { accepted++; if(memcmp(o1,o2,want)) fail("damaged-stream bytes",n); }
            damaged++;
            free(m); free(mm); free(o1); free(o2);
        }
        free(s);
    }
    free(a); free(b); free(d); free(e);
}
/* Part 3: the long-copy prefilter on x[0..n). */
static uint32_t *dict1,*dict2;
static void clear(void) { memset(dict1,0,DICT*sizeof *dict1); memset(dict2,0,DICT*sizeof *dict2); }
static void copier(const uint8_t *x,unsigned n) {
    uint8_t *z1=xmalloc((size_t)n+16),*z2=xmalloc((size_t)n+16);
    clear();
    unsigned r1=ref_reduce(x,n,z1,dict1),r2=reduce(x,n,z2,dict2,UINT_MAX);
    if(r1!=r2 || memcmp(z1,z2,r1)) fail("reduce without cap",n);
    if(n>=1024) { /* frame.c's use: accept iff z && z+4<=n*7/8 */
        clear();
        unsigned r3=reduce(x,n,z2,dict2,n*7/8-4);
        int a1=r1 && r1+4<=n*7/8,a3=r3 && r3+4<=n*7/8;
        if(a1!=a3 || (a1 && (r1!=r3 || memcmp(z1,z2,r1)))) fail("reduce under the frame's cap",n);
    }
    reduced++;
    if(r1) {
        uint8_t *s=xmalloc(r1);
        for(int t=0;t<9;t++) {
            memcpy(s,z1,r1);
            unsigned use=r1,want=n;
            switch(t) {
            case 0: break;
            case 1: use=r1-1; break;
            case 2: case 3: case 4: { unsigned flips=1+below(3); for(unsigned f=0;f<flips;f++) s[below(r1)]^=(uint8_t)(1u<<below(8)); break; }
            case 5: for(unsigned i=below(r1);i<r1;i++) s[i]=rnd()&3?(uint8_t)rnd():(uint8_t)253; break;
            case 6: use=below(r1+1); break;
            default: want=t==7?n+1+below(100):below(n); break;
            }
            uint8_t *o1=xmalloc((size_t)want+1),*o2=xmalloc((size_t)want+1),*ss=xmalloc(use);
            memcpy(ss,s,use);
            o1[want]=o2[want]=0xa5;
            clear();
            int v1=ref_expand(ss,use,o1,want,dict1),v2=expand(ss,use,o2,want,dict2);
            if(v1!=v2) fail("expand verdict",n);
            if(o1[want]!=0xa5 || o2[want]!=0xa5) fail("expand wrote past out[n]",n);
            if(!v1 && memcmp(o1,o2,want)) fail("expand bytes",n);
            if(t==0 && (v1 || memcmp(o1,x,n))) fail("expand round trip",n);
            if(t) { copy_damaged++; copy_accepted+=!v1; }
            free(o1); free(o2); free(ss);
        }
        free(s);
    }
    free(z1); free(z2);
}
/* Part 1: sorter, column, rows and inverse on x[0..n); then part 2 on x and on its column. */
static void one(const uint8_t *x,unsigned n) {
    int32_t *sa=xmalloc(4*((size_t)n+1)),*sb=xmalloc(4*((size_t)n+1));
    if(ref_b4_sa(x,sa,(int)n,1)!=b4_sa(x,sb,(int)n,1)) fail("sorter return",n);
    if(n && memcmp(sa,sb,4*(size_t)n)) fail("suffix array",n);
    sorts++;
    int step=2<<below(12);
    size_t nrows=(size_t)n/(size_t)step+2;
    int32_t *ra=xmalloc(4*nrows),*rb=xmalloc(4*nrows);
    memset(ra,0x77,4*nrows); memset(rb,0x77,4*nrows);
    uint8_t *ca=xmalloc(n),*cb=xmalloc(n),*back=xmalloc(n);
    if(ref_b4_forward(x,ca,sa,(int)n,step,ra,1)!=b4_forward(x,cb,sb,(int)n,step,rb,1)) fail("forward return",n);
    if(memcmp(ca,cb,n) || memcmp(ra,rb,4*nrows)) fail("column or rows",n);
    columns++;
    if(n) {
        int32_t *links=xmalloc(4*((size_t)n+1));
        /* several sampled rows, so inverse.c's multi-chain walk (LANES) runs as well as the single chain */
        if(b4_inverse(cb,back,links,(int)n,step,rb,1) || memcmp(back,x,n)) fail("inverse",n);
        free(links);
        coder(x,n);
        coder(cb,n);
        copier(x,n);
    } else coder(x,0);
    free(sa); free(sb); free(ra); free(rb); free(ca); free(cb); free(back);
}
int main(int argc,char **argv) {
    unsigned cases=argc>1?(unsigned)strtoul(argv[1],NULL,10):6600;
    state=argc>2?strtoull(argv[2],NULL,10):UINT64_C(20261217);
    uint8_t *x=xmalloc(70000);
    dict1=xmalloc(DICT*sizeof *dict1); dict2=xmalloc(DICT*sizeof *dict2);
    for(unsigned i=0;i<cases;i++) {
        int kind=(int)(i%KINDS);
        unsigned n;
        if(kind==0) n=0;
        else if(kind==1) n=1;
        else if(i<301*KINDS) n=i/KINDS;               /* every length 0..300 for every other kind */
        else switch(below(4)) {
            case 0: n=below(513); break;
            case 1: n=below(4097); break;
            case 2: n=below(70001); break;
            default: { static const unsigned edge[]={65535,65536,65537,70000,4096,4097,64,63}; n=edge[below(8)]; }
        }
        kind_name=kinds[kind];
        uint8_t *in=xmalloc(n); /* exact size: ASan sees any read past the input */
        generate(x,n,kind);
        memcpy(in,x,n);
        inputs_bytes+=n;
        one(in,n);
        free(in);
    }
    free(x);
    printf("equiv_test: %u cases, %lu input bytes; sorter %lu equal, columns+rows+inverse %lu equal; "
           "run coder %lu streams equal, %lu damaged streams with equal verdicts (%lu accepted by both); "
           "prefilter %lu inputs equal, %lu damaged streams with equal verdicts (%lu accepted by both)\n",
           cases,inputs_bytes,sorts,columns,streams,damaged,accepted,reduced,copy_damaged,copy_accepted);
    return 0;
}

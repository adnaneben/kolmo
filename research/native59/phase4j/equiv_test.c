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
 *   4. (lane B) frames of policy B4_TRIAL decode exactly with Codex's phase4b decoder (part 4 below).
 *   5. (lane C) P4J1 frames (policy B4_P4J) and the transform with sampled rows (part 5 below).
 *   6. (lane E) P4J2 frames (policies B4_PJM_LITE .. B4_PJM_AUTO: the column coded by lane D's PJM model) and
 *      damaged ones, including every other value of the column-coder byte (part 6 below).
 *   equiv_test [CASES [SEED [FRAME_CASES [P4J_CASES]]]]  prints summary lines; exit 0 = equal, 1 = mismatch (first is printed). */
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
#include "frame.h" /* CLAUDE 2026-12-17 (lane B): part 4 */
#include "model/pjm.h" /* CLAUDE 2026-12-17 (lane I): pjm_dec() for the auto check of part 6 */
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
/* CLAUDE 2026-12-25 (lane R6FIX): b4_unpack_ex()'s release callback for part 6: counts the calls */
static void eq_release(void *c) { (*(int *)c)++; }
#ifdef P4J_TEST_SCALE
extern unsigned long p4j_test_fused; /* frame.c: fused blocks decoded (test-scale build only) */
#endif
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
/* Part 4. CLAUDE 2026-12-17 (lane B): frames of policy B4_TRIAL (the block mode chosen by trial). Checked on
 * every frame: the bytes are the same at 1 and 3 threads; Codex's original decoder (phase4b/frame.c, linked as
 * ref_b4_unpack, see build.sh) and phase4j's decoder both restore the input exactly; for one block of at least
 * 64 and at most TRIAL_EXACT (128 KiB) bytes, where the exact trial codes every candidate, the frame is never
 * larger than policy B4_LARGE's (the plain column); and b4_pack_limited() with the budget b4_encode_heap()
 * reports gives the same frame while one byte less is refused. It runs after parts 1-3 with its own seed, so
 * parts 1-3 test exactly the cases they tested before lane B. Besides the kinds above it uses inputs made for the
 * trial: interleaved 2/4/8-byte integers that drift slowly (DIFFERENCE), a byte random walk (DELTA, MEAN,
 * DIFFERENCE lag 1), and a concatenation of unrelated pieces; larger inputs (128 KiB to 1.3 MB, and three of 4.2
 * to 5 MB, i.e. two blocks) take the sampled trial, the copy trial copy_pays() and the prefix stop (B3). */
int ref_b4_unpack(const uint8_t *,size_t,uint8_t *,size_t,int);
static unsigned long frames,frame_in,frame_out,frame_modes[9],frame_le_column;
static const char *const kinds4[]={"lanes","walk","mixed"};
static void generate4(uint8_t *x,unsigned n,int kind) {
    if(kind==0) { memset(x,0,n); return; } /* "empty" writes nothing in generate(); here it means zeros */
    if(kind<KINDS) { generate(x,n,kind); return; }
    switch(kind-KINDS) {
    case 0: { /* L-byte little-endian integers, each a slow random walk */
        unsigned L=2u<<below(3);
        uint64_t v=rnd();
        for(unsigned i=0;i<n;i++) {
            if(i%L==0) v+=(uint64_t)(int64_t)((int)below(64)-32);
            x[i]=(uint8_t)(v>>(8*(i%L)));
        }
        break;
    }
    case 1: { uint8_t c=(uint8_t)rnd(); for(unsigned i=0;i<n;i++) x[i]=c=(uint8_t)(c+below(7)-3); break; }
    default: /* pieces of the other kinds, each 1 to 64 KiB */
        for(unsigned i=0;i<n;) {
            unsigned len=1024+below(64512);
            if(len>n-i) len=n-i;
            generate4(x+i,len,(int)below(KINDS+2));
            i+=len;
        }
    }
}
static void framer(const uint8_t *x,unsigned n) {
    size_t cap=b4_bound(n);
    uint8_t *f1=xmalloc(cap),*f3=xmalloc(cap),*back=xmalloc(n);
    size_t z1=b4_pack(x,n,f1,cap,B4_TRIAL,1),z3=b4_pack(x,n,f3,cap,B4_TRIAL,3);
    if(!z1) fail("trial pack",n);
    if(z1!=z3 || memcmp(f1,f3,z1)) fail("trial frame depends on the thread count",n);
    if(ref_b4_unpack(f1,z1,back,n,1) || memcmp(back,x,n)) fail("phase4b decoder on a trial frame",n);
    if(n) memset(back,0,n);
    if(b4_unpack(f1,z1,back,n,2) || memcmp(back,x,n)) fail("phase4j decoder on a trial frame",n);
    size_t need=b4_encode_heap(x,n,B4_TRIAL,1);
    if(need==SIZE_MAX || b4_pack_limited(x,n,f3,cap,B4_TRIAL,1,need)!=z1 || memcmp(f1,f3,z1))
        fail("pack within b4_encode_heap",n);
    if(need && b4_pack_limited(x,n,f3,cap,B4_TRIAL,1,need-1)) fail("pack one byte under b4_encode_heap",n);
    unsigned count=(unsigned)(((size_t)n+(1u<<22)-1)>>22);
    for(unsigned i=0;i<count;i++) frame_modes[f1[16+8*i+3]%9]++;
    if(n>=64 && n<=(1u<<17)) {
        size_t zc=b4_pack(x,n,f3,cap,B4_LARGE,1);
        if(!zc) fail("column pack",n);
        if(z1>zc) fail("exact trial larger than the plain column",n);
        frame_le_column++;
    }
    if(getenv("P4J_FRAME_LOG")) { /* one line per frame, to compare builds with diff */
        uint64_t h=UINT64_C(14695981039346656037);
        for(size_t i=0;i<z1;i++) h=(h^f1[i])*UINT64_C(1099511628211);
        printf("frame %lu %s n=%u z=%zu fnv=%016llx\n",frames,kind_name,n,z1,(unsigned long long)h);
    }
    frames++; frame_in+=n; frame_out+=z1;
    free(f1); free(f3); free(back);
}
static void part4(unsigned cases) {
    uint8_t *x=xmalloc(5000000);
    unsigned big=0;
    for(unsigned i=0;i<cases;i++) {
        int kind=(int)(i%(KINDS+3));
        unsigned n;
        switch(i%64) {
            case 0: n=big++<3?4194304+below(805697):131073+below(400000); break; /* two blocks (three times) */
            case 1: case 2: case 3: case 4: n=131073+below(1168928); break;  /* one sampled block, copy_pays() */
            default: n=below(4)?below(70001):below(131073+256);              /* exact trial (and just above) */
        }
        kind_name=kind<KINDS?kinds[kind]:kinds4[kind-KINDS];
        generate4(x,n,kind);
        uint8_t *in=xmalloc(n); /* exact size: ASan sees any read past the input */
        memcpy(in,x,n);
        framer(in,n);
        free(in);
    }
    free(x);
}
/* Part 5. CLAUDE 2026-12-17 (lane C): the P4J1 frame (policy B4_P4J) and the transform with sampled rows.
 *  5a. transform: for random inputs and random steps (any step >= 1, not only powers of two), b4_forward_col()
 *      leaves the same column and rows as b4_forward(), and b4_inverse() restores the input at 1 and 4 threads,
 *      with 1 to many interleaved chains (MAX_LANES groups, the round-based walk of unequal chains);
 *  5b. frames: the bytes are the same at 1 and 3 threads; b4_unpack() restores the input at 1, 2 and 4 threads;
 *      the frame structure is what FORMAT.md says (magic, block size, j_rows(m) rows for every column mode,
 *      0 otherwise); b4_pack_limited() at b4_encode_heap() gives the same frame and refuses one byte less; with a
 *      capacity of exactly the frame size (the staging-buffer path) the frame is the same again; the wrong
 *      length (n-1, n+1) is refused;
 *  5c. damage: on every 4th frame, 24 single-bit flips (half of them in the header and table) and 24 cuts; each
 *      must be refused (b4_unpack returns nonzero), and nothing may crash or touch memory it does not own (the
 *      sanitizer build checks that; the damaged frame is an exact-size copy).
 * The test-scale build (-DP4J_TEST_SCALE) shrinks the P4J1 sizes (32 MiB blocks -> 256 KiB, 16 rows from
 * 64 KiB, 8 rows from 1 KiB) so that these inputs (up to 1.3 MB) take the multi-block and 16-row paths; the
 * normal build adds three real-size inputs (5d): 32 MiB + 1 byte of text-like bytes (two 16 MiB blocks with 16 [CLAUDE
 * 2026-12-17 (lane I): now ONE block of 32 MiB + 1 with 16 rows: the encoder writes one block up to 64 MiB]
 * rows each), 20 MiB of zeros (runs above the run coder's 2^23-1 cap) and 24 MiB of bytes that are 0 with
 * probability 3/4 (a COLUMN block with 16 rows in which 0 occurs more than 2^24 times: the inverse's `wide` mode,
 * in place, with 16 chains; also damaged). */
/* CLAUDE 2026-12-17 (lane F): "20 MiB of zeros" never reached the run coder: the trial codes it as a COPIED block
 * (the copy prefilter), which is why this test missed lanes/E-verify.md finding 1. Long runs through every mode
 * are tested by longrun_test.c (build.sh longrun). Every equiv build now has -DP4J_SELFCHECK. */
#ifdef P4J_TEST_SCALE
/* CLAUDE 2026-12-17 (lane I): T_ONE, the largest block the encoder writes (frame.c J_ONE): 64 MiB, so every
 * normal-scale frame of this test has one block; the test scale keeps the old split (T_ONE = T_BIG) */
enum { T_BIG=1<<18, T_ROWS8=1<<10, T_ROWS16=1<<16, T_ONE=T_BIG };
#else
enum { T_BIG=1<<25, T_ROWS8=1<<16, T_ROWS16=1<<24, T_ONE=1<<26 };
#endif
static unsigned t_rows(unsigned m) { return m<T_ROWS8?1u:m<T_ROWS16?8u:16u; }
static uint32_t rd32(const uint8_t *p) { return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static unsigned long jframes,jin,jout,jblocks,jmulti,jrows[17],jmodes[9],jflips,jcuts,jtransforms,jchains;
static void transform5(const uint8_t *x,unsigned n,unsigned step) {
    int32_t *a=xmalloc(4*((size_t)n+1)),*b=xmalloc(4*((size_t)n+1));
    unsigned count=n?1+(n-1)/step:1;
    int32_t *ra=xmalloc(4*(size_t)count),*rb=xmalloc(4*(size_t)count);
    uint8_t *col=xmalloc(n),*back=xmalloc(n);
    if(b4_forward(x,col,a,(int)n,(int)step,ra,1)) fail("b4_forward",n);
    if(b4_forward_col(x,b,(int)n,(int)step,rb,1)) fail("b4_forward_col",n);
    if(memcmp(col,b,n) || memcmp(ra,rb,4*(size_t)count)) fail("b4_forward_col differs from b4_forward",n);
    if(n) for(int t=1;t<=4;t+=3) {
        memset(back,0,n);
        if(b4_inverse(col,back,a,(int)n,(int)step,ra,t) || memcmp(back,x,n)) fail("inverse with sampled rows",n);
    }
    jtransforms++; jchains+=count;
    free(a); free(b); free(ra); free(rb); free(col); free(back);
}
static void damage(const uint8_t *f,size_t z,unsigned n) {
    uint8_t *back=xmalloc(n);
    for(int k=0;k<48;k++) {
        size_t len=z;
        uint8_t *g;
        if(k<24) {
            g=xmalloc(z); memcpy(g,f,z);
            size_t at=k&1?below((unsigned)(z<16+72*4?z:16+72*4)):below((unsigned)z); /* header and table, or anywhere */
            g[at]^=(uint8_t)(1u<<below(8));
            jflips++;
        } else {
            len=below((unsigned)z); /* 0 .. z-1 bytes */
            g=xmalloc(len); memcpy(g,f,len);
            jcuts++;
        }
        if(!b4_unpack(g,len,back,n,1+(k&3))) fail("damaged P4J1 frame accepted",n);
        free(g);
    }
    free(back);
}
static void framer5(const uint8_t *x,unsigned n,int hurt) {
    size_t cap=b4_bound(n);
    uint8_t *f1=xmalloc(cap),*f3=xmalloc(cap),*back=xmalloc((size_t)n+1);
    size_t z1=b4_pack(x,n,f1,cap,B4_P4J,1),z3=b4_pack(x,n,f3,cap,B4_P4J,3);
    if(!z1) fail("P4J1 pack",n);
    if(z1!=z3 || memcmp(f1,f3,z1)) fail("P4J1 frame depends on the thread count",n);
    for(int t=1;t<=4;t*=2) {
        if(n) memset(back,0,n);
        if(b4_unpack(f1,z1,back,n,t) || memcmp(back,x,n)) fail("P4J1 decode",n);
    }
    if(!b4_unpack(f1,z1,back,n+1,1)) fail("P4J1 frame accepted with length n+1",n);
    if(n && !b4_unpack(f1,z1,back,n-1,1)) fail("P4J1 frame accepted with length n-1",n);
    if(b4_decode_heap(f1,z1,n,1)==SIZE_MAX) fail("P4J1 decode heap",n);
    /* structure (FORMAT.md) */
    if(memcmp(f1,"P4J\1",4) || rd32(f1+4)!=n) fail("P4J1 header",n);
    /* CLAUDE 2026-12-17 (lane I): T_ONE, was T_BIG */
    unsigned count=(unsigned)(((size_t)n+T_ONE-1)/T_ONE),block=count?(unsigned)(((size_t)n+count-1)/count):0;
    if(rd32(f1+8)!=block) fail("P4J1 block size",n);
    size_t p=16,pay=16;
    for(unsigned i=0;i<count;i++) pay+=8+4*(size_t)f1[pay+6];
    for(unsigned i=0;i<count;i++) {
        unsigned len=rd32(f1+p),mode=f1[p+4],R=f1[p+6],raw=n-i*block<block?n-i*block:block;
        unsigned m=mode==COPIED_COLUMN?rd32(f1+pay):raw;
        int column=mode==COLUMN || mode==DIFFERENCE || mode==COPIED_COLUMN;
        if(column?R!=t_rows(m):R!=0) fail("P4J1 row count",n);
        jrows[R]++; jmodes[mode%9]++; jblocks++;
        p+=8+4*(size_t)R; pay+=len;
    }
    if(pay!=z1) fail("P4J1 table and payload lengths",n);
    jmulti+=count>1;
    size_t need=b4_encode_heap(x,n,B4_P4J,1);
    if(need==SIZE_MAX || b4_pack_limited(x,n,f3,cap,B4_P4J,1,need)!=z1 || memcmp(f1,f3,z1))
        fail("P4J1 pack within b4_encode_heap",n);
    if(need && b4_pack_limited(x,n,f3,cap,B4_P4J,1,need-1)) fail("P4J1 pack one byte under b4_encode_heap",n);
    memset(f3,0,cap);
    if(b4_pack(x,n,f3,z1,B4_P4J,1)!=z1 || memcmp(f1,f3,z1)) fail("P4J1 pack with cap = frame size (staging path)",n);
    if(getenv("P4J_FRAME_LOG")) {
        uint64_t h=UINT64_C(14695981039346656037);
        for(size_t i=0;i<z1;i++) h=(h^f1[i])*UINT64_C(1099511628211);
        printf("jframe %lu %s n=%u z=%zu fnv=%016llx\n",jframes,kind_name,n,z1,(unsigned long long)h);
    }
    if(hurt) {
        uint8_t *g=xmalloc(z1);
        memcpy(g,f1,z1);
        damage(g,z1,n);
        free(g);
    }
    jframes++; jin+=n; jout+=z1;
    free(f1); free(f3); free(back);
}
static void part5(unsigned cases) {
    uint8_t *x=xmalloc(1400000);
    for(unsigned i=0;i<cases;i++) {
        int kind=(int)(i%(KINDS+3));
        unsigned n;
        switch(i%16) {
            case 0: case 1: n=262144+below(1048576); break;   /* test scale: 2 to 5 blocks */
            case 2: n=65536+below(196609); break;             /* test scale: one block, 16 rows */
            default: n=below(4)?below(70001):below(4096);     /* 1 or 8 rows; exact trial */
        }
        kind_name=kind<KINDS?kinds[kind]:kinds4[kind-KINDS];
        generate4(x,n,kind);
        uint8_t *in=xmalloc(n);
        memcpy(in,x,n);
        if(i%4==1) { /* transform with a random step (often not a power of two) */
            unsigned m=n<200000?n:200000,step=1+below(rnd()&1?(m?m:1):64);
            transform5(in,m,step);
        }
        framer5(in,n,i%4==0);
        free(in);
    }
    free(x);
#ifndef P4J_TEST_SCALE
    if(!getenv("P4J_SKIP_BIG")) { /* 5d: real-size inputs */
        unsigned big[3]={(1u<<25)+1,20u<<20,24u<<20};
        for(int k=0;k<3;k++) {
            unsigned n=big[k];
            uint8_t *in=xmalloc(n);
            if(k==0) { kind_name="text32M+1"; generate(in,n,9); }
            else if(k==1) { kind_name="zeros20M"; memset(in,0,n); }
            else { kind_name="sparse24M"; for(unsigned j=0;j<n;j++) in[j]=rnd()%4?0:(uint8_t)(1+rnd()%255); }
            framer5(in,n,k==2);
            if(k==2) transform5(in,n,(n+15)/16); /* 16 chains in wide mode */
            free(in);
        }
    }
#endif
}
/* Part 6. CLAUDE 2026-12-17 (lane E): P4J2 frames, the PJM policies 8-12 (FORMAT.md, version 2). Case i uses
 * policy 8 + i%5 (lite, mix, fast, strong, auto) on the same kinds and lengths as part 5. Checks:
 *  6a. the bytes are the same at 1 and 3 threads; b4_unpack() restores the input at 1, 2 and 4 threads; lengths
 *      n-1 and n+1 are refused; b4_pack_limited() at b4_encode_heap() gives the same frame and refuses one byte
 *      less; the staging path (capacity = frame size) gives the same frame;
 *  6b. structure: magic P4J2, the block size, the row rule of part 5, and the coder byte (entry byte 7): for a
 *      block with a BWT column it is the policy's preset (auto: mix or strong) and the PJM stream's first byte
 *      names the same preset; for every other mode it is 0;
 *  6c. damage, on every 3rd frame: 24 bit flips (half in the header and table) and 24 cuts as part 5, and for
 *      every block with a column each of the other 255 values of its coder byte, with the CRC recomputed so that
 *      only the frame's own checks can refuse it: values 5..255 must be refused by the entry check, values 0..4
 *      other than the right one by the stream check or the CRC of the decoded bytes. All must be refused, and
 *      nothing may touch memory it does not own (sanitizer builds).
 * The normal build adds one real-size input (6d, skipped with P4J_SKIP_BIG): 24 MiB of bytes that are 0 with
 * probability 3/4 under the mix policy (a 16-row COLUMN block whose PJM-coded column the inverse walks in
 * `wide` mode). */
uint32_t kolmo_crc32c(uint32_t crc,const void *buf,size_t len); /* frame.c (src/arch/crc32c.c) */
static unsigned long pframes,pin,pout,pblocks,pcoded[6],pflips,pcuts,pcoder,ppolicy[5];
static unsigned long pauto[3]; /* CLAUDE 2026-12-17 (lane I): auto blocks coded mix/fast/strong */
static uint32_t p6_crc(const uint8_t *f,size_t z,const uint8_t *x,unsigned n) { /* FORMAT.md: as P4B1 */
    return kolmo_crc32c(kolmo_crc32c(kolmo_crc32c(0,f,12),f+16,z-16),x,n);
}
static void wr32(uint8_t *p,uint32_t v) { for(int i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i)); }
static unsigned long p6_layout1; /* CLAUDE 2026-12-18 (lane L): part 6 frames written as version 1 (no column) */
static void framer6(const uint8_t *x,unsigned n,int policy,int hurt) {
    size_t cap=b4_bound(n);
    uint8_t *f1=xmalloc(cap),*f3=xmalloc(cap),*back=xmalloc((size_t)n+1);
    size_t z1=b4_pack(x,n,f1,cap,policy,1),z3=b4_pack(x,n,f3,cap,policy,3);
    if(!z1) fail("P4J2 pack",n);
    if(z1!=z3 || memcmp(f1,f3,z1)) fail("P4J2 frame depends on the thread count",n);
    for(int t=1;t<=4;t*=2) {
        if(n) memset(back,0,n);
        if(b4_unpack(f1,z1,back,n,t) || memcmp(back,x,n)) fail("P4J2 decode",n);
    }
    /* CLAUDE 2026-12-25 (lane R6FIX): also through b4_unpack_ex() with a release at one thread, the CLI's path, where
     * lane D1's fused decode runs (frame.c j_links_pass(); at test scale for every column block, j_fusable()) */
    {
        int rel=0;
        if(n) memset(back,0,n);
        if(b4_unpack_ex(f1,z1,back,n,1,SIZE_MAX,eq_release,&rel) || memcmp(back,x,n)) fail("P4J2 decode with release",n);
        if(rel>1) fail("P4J2 release called twice",n);
    }
    if(!b4_unpack(f1,z1,back,n+1,1)) fail("P4J2 frame accepted with length n+1",n);
    if(n && !b4_unpack(f1,z1,back,n-1,1)) fail("P4J2 frame accepted with length n-1",n);
    if(b4_decode_heap(f1,z1,n,1)==SIZE_MAX) fail("P4J2 decode heap",n);
    /* CLAUDE 2026-12-17 (lane R2): the PJM policies now write frame version 5 (P4J2 layout, PJM stream version 2
     * columns; frame.c j_magic()); part 6's inputs have no run of 2^23-1 bytes, so never 6. Was "P4J\2". A copy
     * relabelled 2 or 4 (the versions with PJM version 1 columns), CRC recomputed, must be refused. */
    /* CLAUDE 2026-12-18 (lane L): a frame without any column block (empty, tiny or incompressible inputs: every
     * block RAW, DIRECT_RUN, COPIED or a KRANS mode) is now written in the P4J1 layout, version 1 (frame.c pack_j(),
     * one representation per frame); every other frame of the PJM policies is still version 5. Was: always 5. */
    int anycol=0;
    {
        unsigned cnt=rd32(f1+8)?(unsigned)(((size_t)n+rd32(f1+8)-1)/rd32(f1+8)):0;
        size_t q=16;
        for(unsigned i=0;i<cnt && q+8<=z1;i++) {
            unsigned md=f1[q+4];
            anycol|=md==COLUMN || md==DIFFERENCE || md==COPIED_COLUMN;
            q+=8+4*(size_t)f1[q+6];
        }
    }
    if(memcmp(f1,anycol?"P4J\5":"P4J\1",4) || rd32(f1+4)!=n) fail("P4J2 header",n);
    if(!anycol) p6_layout1++;
    /* CLAUDE 2026-12-18 (lane L): relabelled to the other layout (5 <-> 1), CRC recomputed: refused */
    {
        uint8_t *g=xmalloc(z1);
        memcpy(g,f1,z1);
        g[3]=(uint8_t)(anycol?1:5);
        wr32(g+12,p6_crc(g,z1,x,n));
        if(!b4_unpack(g,z1,back,n,1)) fail("P4J2 frame relabelled to the other layout accepted",n);
        free(g);
    }
    for(int v=2;v<=4;v+=2) {
        uint8_t *g=xmalloc(z1);
        memcpy(g,f1,z1);
        g[3]=(uint8_t)v;
        wr32(g+12,p6_crc(g,z1,x,n));
        if(!b4_unpack(g,z1,back,n,1)) fail("P4J2 frame relabelled version 2 or 4 accepted",n);
        free(g);
    }
    /* CLAUDE 2026-12-17 (lane I): T_ONE, was T_BIG */
    unsigned count=(unsigned)(((size_t)n+T_ONE-1)/T_ONE),block=count?(unsigned)(((size_t)n+count-1)/count):0;
    if(rd32(f1+8)!=block) fail("P4J2 block size",n);
    size_t p=16,pay=16;
    for(unsigned i=0;i<count;i++) pay+=8+4*(size_t)f1[pay+6];
    size_t entry[16],payload[16];
    for(unsigned i=0;i<count;i++) {
        unsigned len=rd32(f1+p),mode=f1[p+4],R=f1[p+6],coder=f1[p+7],raw=n-i*block<block?n-i*block:block;
        unsigned m=mode==COPIED_COLUMN?rd32(f1+pay):raw;
        int column=mode==COLUMN || mode==DIFFERENCE || mode==COPIED_COLUMN;
        if(column?R!=t_rows(m):R!=0) fail("P4J2 row count",n);
        if(column) {
            unsigned want=policy==B4_PJM_AUTO?0:(unsigned)(policy-B4_P4J);
            const uint8_t *st=f1+pay+(mode==COPIED_COLUMN?4:0);
            /* CLAUDE 2026-12-17 (lane I): auto may now also write fast (3); the preset must be the one frame.c
             * auto_coder() gives for the block's column (runs per byte; CLAUDE 2026-12-18 (lane L): < 0.24 strong, < 0.98 fast, else mix; was 0.55, 0.70),
             * checked on the column decoded here from the PJM stream. Was: coder 2 or 4. */
            if(want?coder!=want:(coder<2 || coder>4)) fail("P4J2 coder byte is not the policy's preset",n);
            /* CLAUDE 2026-12-17 (lane R2): PJM stream version 2 (lane G): first byte 1 0 K-1 S0 0 preset, so
             * (b & 0x88) == 0x80; was (b & 0xF8) == 0x40 (version 1). The preset bits are unchanged. */
            if((st[0]&0x88)!=0x80 || (st[0]&3u)+1!=coder) fail("P4J2 stream preset differs from the coder byte",n);
            if(!want) {
                uint8_t *colb=xmalloc((size_t)m+1);
                if(pjm_dec(st,len-(mode==COPIED_COLUMN?4:0),colb,m)) fail("P4J2 auto column does not decode",n);
                uint64_t runs=m?1:0;
                for(unsigned k=1;k<m;k++) runs+=colb[k]!=colb[k-1];
                /* CLAUDE 2026-12-18 (lane L): lane L's thresholds 0.24 and 0.98 (frame.c auto_coder()); was 55, 70 */
                unsigned rule=runs*100<(uint64_t)m*24?4u:runs*100<(uint64_t)m*98?3u:2u;
                if(coder!=rule) fail("P4J2 auto preset is not auto_coder()'s choice",n);
                pauto[coder-2]++;
                free(colb);
            }
        } else if(coder) fail("P4J2 coder byte on a block without a column",n);
        pcoded[column?coder:5]++; pblocks++;
        if(i<16) { entry[i]=p; payload[i]=column?1:0; }
        p+=8+4*(size_t)R; pay+=len;
    }
    if(pay!=z1) fail("P4J2 table and payload lengths",n);
    size_t need=b4_encode_heap(x,n,policy,1);
    if(need==SIZE_MAX || b4_pack_limited(x,n,f3,cap,policy,1,need)!=z1 || memcmp(f1,f3,z1))
        fail("P4J2 pack within b4_encode_heap",n);
    if(need && b4_pack_limited(x,n,f3,cap,policy,1,need-1)) fail("P4J2 pack one byte under b4_encode_heap",n);
    memset(f3,0,cap);
    if(b4_pack(x,n,f3,z1,policy,1)!=z1 || memcmp(f1,f3,z1)) fail("P4J2 pack with cap = frame size (staging path)",n);
    if(getenv("P4J_FRAME_LOG")) {
        uint64_t h=UINT64_C(14695981039346656037);
        for(size_t i=0;i<z1;i++) h=(h^f1[i])*UINT64_C(1099511628211);
        printf("pframe %lu %s policy=%d n=%u z=%zu fnv=%016llx\n",pframes,kind_name,policy,n,z1,(unsigned long long)h);
    }
    if(hurt) {
        uint8_t *g=xmalloc(z1);
        memcpy(g,f1,z1);
        for(int k=0;k<48;k++) { /* as part 5's damage(), counted here */
            size_t len=z1;
            uint8_t *h;
            if(k<24) {
                h=xmalloc(z1); memcpy(h,g,z1);
                size_t at=k&1?below((unsigned)(z1<16+72*4?z1:16+72*4)):below((unsigned)z1);
                h[at]^=(uint8_t)(1u<<below(8));
                pflips++;
            } else {
                len=below((unsigned)z1);
                h=xmalloc(len); memcpy(h,g,len);
                pcuts++;
            }
            if(!b4_unpack(h,len,back,n,1+(k&3))) fail("damaged P4J2 frame accepted",n);
            free(h);
        }
        for(unsigned i=0;i<count && i<16;i++) if(payload[i]) {
            unsigned right=g[entry[i]+7];
            for(unsigned v=0;v<256;v++) if(v!=right) {
                uint8_t *h=xmalloc(z1);
                memcpy(h,g,z1);
                h[entry[i]+7]=(uint8_t)v;
                wr32(h+12,p6_crc(h,z1,x,n)); /* only the frame's own checks may refuse it */
                if(!b4_unpack(h,z1,back,n,1+(v&3))) fail("P4J2 frame with another coder byte accepted",n);
                free(h);
                pcoder++;
            }
        }
        free(g);
    }
    pframes++; pin+=n; pout+=z1; ppolicy[policy-B4_PJM_LITE]++;
    free(f1); free(f3); free(back);
}
static void part6(unsigned cases) {
    uint8_t *x=xmalloc(1400000);
    for(unsigned i=0;i<cases;i++) {
        int kind=(int)(i%(KINDS+3));
        unsigned n;
        switch(i%16) {
            case 0: case 1: n=262144+below(1048576); break;   /* test scale: 2 to 5 blocks */
            case 2: n=65536+below(196609); break;             /* test scale: one block, 16 rows */
            default: n=below(4)?below(70001):below(4096);     /* 1 or 8 rows; exact trial */
        }
        kind_name=kind<KINDS?kinds[kind]:kinds4[kind-KINDS];
        generate4(x,n,kind);
        uint8_t *in=xmalloc(n);
        memcpy(in,x,n);
        framer6(in,n,B4_PJM_LITE+(int)(i%5),i%3==0);
        free(in);
    }
    free(x);
#ifndef P4J_TEST_SCALE
    if(!getenv("P4J_SKIP_BIG")) { /* 6d */
        unsigned n=24u<<20;
        uint8_t *in=xmalloc(n);
        kind_name="sparse24M";
        for(unsigned j=0;j<n;j++) in[j]=rnd()%4?0:(uint8_t)(1+rnd()%255);
        framer6(in,n,B4_PJM_MIX,1);
        free(in);
    }
#endif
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
    /* CLAUDE 2026-12-17 (lane B): part 4, frames of policy B4_TRIAL, own seed (parts 1-3 are unchanged) */
    unsigned fcases=argc>3?(unsigned)strtoul(argv[3],NULL,10):640;
    state=UINT64_C(20261217)^UINT64_C(0xB4B4B4B4);
    part4(fcases);
    /* CLAUDE 2026-12-17 (lane C): part 5, P4J1 frames and sampled rows, own seed (parts 1-4 are unchanged) */
    unsigned jcases=argc>4?(unsigned)strtoul(argv[4],NULL,10):400;
    state=UINT64_C(20261217)^UINT64_C(0xC5C5C5C5);
    part5(jcases);
    /* CLAUDE 2026-12-17 (lane E): part 6, P4J2 frames (PJM policies), own seed (parts 1-5 are unchanged) */
    unsigned pcases=argc>5?(unsigned)strtoul(argv[5],NULL,10):250;
    state=UINT64_C(20261217)^UINT64_C(0xE6E6E6E6);
    part6(pcases);
    printf("equiv_test: %u cases, %lu input bytes; sorter %lu equal, columns+rows+inverse %lu equal; "
           "run coder %lu streams equal, %lu damaged streams with equal verdicts (%lu accepted by both); "
           "prefilter %lu inputs equal, %lu damaged streams with equal verdicts (%lu accepted by both)\n",
           cases,inputs_bytes,sorts,columns,streams,damaged,accepted,reduced,copy_damaged,copy_accepted);
    printf("equiv_test part 4 (B4_TRIAL frames): %lu frames, %lu -> %lu bytes, all decoded by phase4b and phase4j, "
           "equal at 1 and 3 threads, within b4_encode_heap; %lu single exact blocks not larger than the column; "
           "block modes RAW %lu COLUMN %lu DIRECT_RUN %lu STATIC %lu DIFFERENCE %lu COPIED %lu COPIED_COLUMN %lu "
           "DELTA %lu MEAN %lu\n",frames,frame_in,frame_out,frame_le_column,frame_modes[0],frame_modes[1],
           frame_modes[2],frame_modes[3],frame_modes[4],frame_modes[5],frame_modes[6],frame_modes[7],frame_modes[8]);
    printf("equiv_test part 5 (P4J1 frames%s): %lu frames, %lu -> %lu bytes, equal at 1 and 3 threads, decoded at 1, 2 "
           "and 4 threads, within b4_encode_heap, staging path equal; %lu blocks (%lu frames with several), rows "
           "1/8/16: %lu/%lu/%lu, modes RAW %lu COLUMN %lu DIRECT_RUN %lu STATIC %lu DIFFERENCE %lu COPIED %lu "
           "COPIED_COLUMN %lu DELTA %lu MEAN %lu; damaged frames refused: %lu bit flips, %lu cuts; transforms with "
           "sampled rows %lu (%lu chains)\n",
#ifdef P4J_TEST_SCALE
           ", test scale",
#else
           "",
#endif
           jframes,jin,jout,jblocks,jmulti,jrows[1],jrows[8],jrows[16],jmodes[0],jmodes[1],jmodes[2],jmodes[3],
           jmodes[4],jmodes[5],jmodes[6],jmodes[7],jmodes[8],jflips,jcuts,jtransforms,jchains);
#ifdef P4J_TEST_SCALE
    /* CLAUDE 2026-12-25 (lane R6FIX): the fused decode must have run */
    if(!p4j_test_fused) fail("part 6: no fused block decoded (b4_unpack_ex at one thread)",0);
    printf("equiv_test part 6: %lu fused blocks decoded through b4_unpack_ex() (lane D1's path)\n",p4j_test_fused);
#endif
    printf("equiv_test part 6 (P4J2 frames%s): %lu frames (policies lite/mix/fast/strong/auto %lu/%lu/%lu/%lu/%lu), "
           "%lu -> %lu bytes, equal at 1 and 3 threads, decoded at 1, 2 and 4 threads, within b4_encode_heap, staging "
           "path equal; %lu blocks: column coded by runs/lite/mix/fast/strong %lu/%lu/%lu/%lu/%lu, no column %lu; "
           "damaged frames refused: %lu bit flips, %lu cuts, %lu other coder bytes (CRC recomputed); "
           "auto (lane I rule, checked) mix/fast/strong %lu/%lu/%lu\n",
#ifdef P4J_TEST_SCALE
           ", test scale",
#else
           "",
#endif
           pframes,ppolicy[0],ppolicy[1],ppolicy[2],ppolicy[3],ppolicy[4],pin,pout,pblocks,pcoded[0],pcoded[1],
           pcoded[2],pcoded[3],pcoded[4],pcoded[5],pflips,pcuts,pcoder,pauto[0],pauto[1],pauto[2]);
    /* CLAUDE 2026-12-18 (lane L): frames of part 6 written in the P4J1 layout (no column; frame.c pack_j()) */
    printf("equiv_test part 6: %lu frames without a column written as version 1, every frame relabelled to the "
           "other layout refused\n",p6_layout1);
    return 0;
}

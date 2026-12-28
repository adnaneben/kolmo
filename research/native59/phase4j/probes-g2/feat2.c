/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane G2): new file, a probe, not codec code. Candidate signals for lite's split guard, version 2
 * (ROUND6.md section 8), printed per probe for one input file, for analysis in Python (featana2.py).
 *
 * The measure (the "probe-table scan"): K probe windows of W consecutive positions, half of them in each half of the
 * input, 256 per sixteenth (bin) of the input, each at a pseudo-random place in its cell (n/4096 bytes) drawn from a
 * generator seeded by the input's content (64 words spread over it), so no fixed position can be dodged. Every
 * position q of every window goes into a small table keyed by a hash of x[q..q+L). Then the WHOLE input is scanned at
 * every S-th position j; x[j..j+L) is looked up, and on an exact hit (q, j) the common extent around them is measured
 * (at most XCAP bytes each way): a repeat of x[q-b..q+L+f) at j-b. This is Bentley and McIlroy's construction
 * (J. Bentley, D. McIlroy, "Data compression using long common strings", DCC 1999: fingerprints of the blocks at every
 * S-th position of the source, looked up at every position of the target) with the roles swapped: the probe windows
 * hold every position (the target side, few positions), the input is read at every S-th position (the source side),
 * so the table is small (2^b >= 2KW slots) and every exact repeat of at least L+S-1 bytes that covers a window is found.
 * Classes, for a window position r: OWN = repeated earlier in r's own half (source j < r), FIRST = r in the second half,
 * repeated in the first half. For every r the longest OWN and FIRST repeat (capped at 255) is kept.
 * Duplicates inside the probe table (equal L-grams at two probe positions) are paired at insertion: the later one gets
 * the repeat against the earlier one, and the table keeps the later one.
 * Per probe also H0, the order-0 entropy (bits per byte) of the 256 bytes from its start.
 * Output: one line per probe: "side bin h0x100 own[r] first[r] ..." (W pairs). Usage: feat2 FILE [K W L S] */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "../copy.h"
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
static uint64_t mix(uint64_t z) { z+=0x9E3779B97F4A7C15ull; z=(z^(z>>30))*0xBF58476D1CE4E5B9ull; z=(z^(z>>27))*0x94D049BB133111EBull; return z^(z>>31); }
static inline uint32_t gh(const uint8_t *p,unsigned L,unsigned bits) {
    uint64_t v=(ld64(p)^ld64(p+L-8)*UINT64_C(0xff51afd7ed558ccd))*UINT64_C(0x9E3779B97F4A7C15);
    return (uint32_t)(v>>(64-bits));
}
static unsigned K=4096,W=16,L=12,S=16;
enum { XCAP=128 };
int main(int argc,char **argv) {
    FILE *fp=fopen(argv[1],"rb"); if(!fp) { perror(argv[1]); return 2; }
    fseek(fp,0,SEEK_END); size_t n=(size_t)ftell(fp); fseek(fp,0,SEEK_SET);
    uint8_t *x=malloc(n); if(fread(x,1,n,fp)!=n) return 2; fclose(fp);
    if(argc>5) { K=atoi(argv[2]); W=atoi(argv[3]); L=atoi(argv[4]); S=atoi(argv[5]); }
    double t0=now();
    size_t h=n/2;
    uint64_t seed=n;
    for(unsigned k=0;k<64;k++) seed=mix(seed^ld64(x+(size_t)k*(n-8)/63));
    if(getenv("SEEDX")) seed^=strtoull(getenv("SEEDX"),0,10);
    unsigned P=K*W,bits=4; while((1u<<bits)<2*P) bits++;
    uint32_t *pos=malloc(sizeof(uint32_t)*K),*t=malloc(sizeof(uint32_t)<<bits);
    uint8_t *own=calloc(P,1),*fst=calloc(P,1);
    memset(t,0xff,sizeof(uint32_t)<<bits);
    unsigned per=K/16;
    for(unsigned k=0;k<K;k++) {
        unsigned bin=k/per;
        size_t lo=(size_t)bin*n/16,hi=(size_t)(bin+1)*n/16,cell=(hi-lo)/per;
        size_t c0=lo+(size_t)(k%per)*cell;
        uint64_t r=mix(seed+k);
        pos[k]=(uint32_t)(c0+r%(cell-256-W-L));
    }
    unsigned long ext=0,hits=0,looks=0;
    /* insert every window position; pair duplicates */
    for(unsigned k=0;k<K;k++) for(unsigned w=0;w<W;w++) {
        size_t q=pos[k]+w; uint32_t s=gh(x+q,L,bits); uint32_t e=t[s];
        if(e!=UINT32_MAX) {
            size_t q0=pos[e/W]+e%W;
            if(!memcmp(x+q0,x+q,L)) {
                unsigned b=0,f=0; while(b<XCAP && q0>b && x[q0-1-b]==x[q-1-b]) b++;
                while(f<XCAP && q+L+f<n && x[q0+L+f]==x[q+L+f]) f++;
                unsigned len=b+L+f; if(len>255) len=255; ext++;
                int cls=(q0<h)==(q<h)?1:(q0<h && q>=h?2:0);
                if(cls) { size_t ws=pos[k],we=ws+W; size_t a=q-b<ws?ws:q-b,z=q+L+f>we?we:q+L+f;
                    for(size_t rr=a;rr<z;rr++) { uint8_t *m=cls==1?own:fst; unsigned i=k*W+(unsigned)(rr-ws); if(m[i]<len) m[i]=(uint8_t)len; } }
            }
        }
        t[s]=k*W+w;
    }
    /* scan the input at every S-th position */
    for(size_t j=0;j+L<=n;j+=S) {
        looks++;
        uint32_t e=t[gh(x+j,L,bits)];
        if(e==UINT32_MAX) continue;
        unsigned k=e/W; size_t q=pos[k]+e%W;
        if(j>=q) continue;                         /* a source must come before the probe position */
        int cls=(j<h)==(q<h)?1:(j<h && q>=h?2:0);
        if(!cls) continue;
        if(memcmp(x+j,x+q,L)) continue;
        hits++;
        unsigned b=0,f=0; while(b<XCAP && j>b && x[j-1-b]==x[q-1-b]) b++;
        while(f<XCAP && q+L+f<n && x[j+L+f]==x[q+L+f]) f++;
        ext++;
        unsigned len=b+L+f; if(len>255) len=255;
        size_t ws=pos[k],we=ws+W; size_t a=q-b<ws?ws:q-b,z=q+L+f>we?we:q+L+f;
        uint8_t *m=cls==1?own:fst;
        for(size_t rr=a;rr<z;rr++) { unsigned i=k*W+(unsigned)(rr-ws); if(m[i]<len) m[i]=(uint8_t)len; }
    }
    double t1=now();
    printf("# n=%zu K=%u W=%u L=%u S=%u ms=%.2f looks=%lu hits=%lu ext=%lu\n",n,K,W,L,S,t1-t0,looks,hits,ext);
    for(unsigned k=0;k<K;k++) {
        unsigned hist[256]={0}; size_t p=pos[k];
        for(unsigned i=0;i<256;i++) hist[x[p+i]]++;
        double e=0; for(unsigned c=0;c<256;c++) if(hist[c]) e-=hist[c]/256.0*log2(hist[c]/256.0);
        printf("%d %u %d",pos[k]>=h,k/per,(int)(e*100+0.5));
        for(unsigned w=0;w<W;w++) printf(" %u %u",own[k*W+w],fst[k*W+w]);
        printf("\n");
    }
    return 0;
}

/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane RF): new file, a probe, not codec code. Candidate signals for lite's split guard
 * (ROUND5.md lane T step 1's exception), printed for one input file.
 * Index: for each half, a table of the first occurrence of the L-byte window at every S-th position of that half
 * (hash of the window's first and last 8 bytes, copy.h's tag64() mixing). Probe points: K points evenly spaced over
 * the whole input; at a point i the windows at i, i+1, ..., i+S-1 are looked up (so any exact repeat of at least
 * L+S-1 bytes through i is found), each candidate verified byte for byte. For each point:
 *   own  a window has an earlier occurrence (indexed) in the point's own half;
 *   any  own, or (second half) an occurrence in the first half;
 *   o1   (second half) an occurrence in the first half and none earlier in the second half: what the second block
 *        loses when the input is cut in two.
 * Printed per configuration (L, S, K): 16 bins of n/16 bytes, per bin the fraction of its points with own / any /
 * o1 (o1 for bins 8-15 only), and the configuration's time. Then, for reference, the copy prefilter of ONE block
 * over the whole input and over each half (copy.h reduce_until(), frame.c's arguments for a trial block: check n/8,
 * cap n*7/8-4): accepted (z+4 <= n*7/8) and z/n. Usage: feat FILE */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "copy.h"
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e9+t.tv_nsec; }
static inline uint32_t hw(const uint8_t *p,unsigned L,unsigned bits) {
    uint64_t v=(ld64(p)^ld64(p+L-8)*UINT64_C(0xff51afd7ed558ccd))*UINT64_C(0x9E3779B97F4A7C15);
    return (uint32_t)(v>>(64-bits));
}
/* first indexed occurrence of x[i..i+L) found in table t below position `before` (UINT32_MAX: none) */
static inline uint32_t look(const uint32_t *t,const uint8_t *x,size_t i,unsigned L,unsigned S,unsigned bits,
                            size_t before,size_t n) {
    for(unsigned k=0;k<S && i+k+L<=n;k++) {
        uint32_t j=t[hw(x+i+k,L,bits)];
        if(j!=UINT32_MAX && j<before && j!=i+k && !memcmp(x+i+k,x+j,L)) return j;
    }
    return UINT32_MAX;
}
static double measure(const uint8_t *x,size_t n,unsigned L,unsigned S,unsigned K,double own[16],double any[16],
                      double o1[16]) {
    double t0=now();
    size_t h=n/2,cnt=h/S+1;
    unsigned bits=1; while(((size_t)1<<bits)<2*cnt) bits++;
    uint32_t *t1=malloc(sizeof(uint32_t)<<bits),*t2=malloc(sizeof(uint32_t)<<bits);
    memset(t1,0xff,sizeof(uint32_t)<<bits); memset(t2,0xff,sizeof(uint32_t)<<bits);
    for(size_t p=0;p+L<=h;p+=S) { uint32_t k=hw(x+p,L,bits); if(t1[k]==UINT32_MAX) t1[k]=(uint32_t)p; }
    for(size_t p=h;p+L<=n;p+=S) { uint32_t k=hw(x+p,L,bits); if(t2[k]==UINT32_MAX) t2[k]=(uint32_t)p; }
    unsigned q[16]={0},co[16]={0},ca[16]={0},c1[16]={0};
    for(unsigned k=0;k<K;k++) {
        size_t i=(size_t)((2*(uint64_t)k+1)*n/(2*K));
        unsigned bin=(unsigned)((uint64_t)i*16/n);
        q[bin]++;
        if(i<h) {
            if(look(t1,x,i,L,S,bits,i,h)!=UINT32_MAX) { co[bin]++; ca[bin]++; }
        } else {
            int a=look(t2,x,i,L,S,bits,i,n)!=UINT32_MAX;
            int b=look(t1,x,i,L,S,bits,h,n)!=UINT32_MAX;
            co[bin]+=a; ca[bin]+=a||b; c1[bin]+=b&&!a;
        }
    }
    for(unsigned b=0;b<16;b++) { own[b]=q[b]?(double)co[b]/q[b]:0; any[b]=q[b]?(double)ca[b]/q[b]:0; o1[b]=q[b]?(double)c1[b]/q[b]:0; }
    free(t1); free(t2);
    return now()-t0;
}
static int pf(const uint8_t *x,size_t n,double *zr,double *ms) {
    double t0=now();
    uint8_t *z=malloc(n); uint32_t *dict=calloc(DICT,sizeof *dict);
    unsigned zz=reduce_until(x,(unsigned)n,z,dict,(unsigned)(n*7/8-4),n>=(1u<<18)?(unsigned)(n/8):UINT32_MAX);
    free(z); free(dict);
    *zr=(double)zz/n; *ms=(now()-t0)/1e6;
    return zz && zz+4<=n*7/8;
}
static void prof(const char *tag,const double v[16],unsigned from) {
    printf("%s",tag);
    for(unsigned b=from;b<16;b++) printf("%s%.3f",b>from?",":"",v[b]);
}
int main(int argc,char **argv) {
    if(argc<2) return 2;
    int fd=open(argv[1],O_RDONLY); struct stat st; if(fd<0||fstat(fd,&st)) return 2;
    size_t n=(size_t)st.st_size;
    const uint8_t *x=mmap(NULL,n,PROT_READ,MAP_PRIVATE,fd,0);
    if(x==MAP_FAILED) return 2;
    for(size_t i=0;i<n;i+=4096) { volatile uint8_t c=x[i]; (void)c; } /* page in */
    printf("n=%zu",n);
    static const unsigned C[][3]={{32,64,4096},{64,128,4096},{32,256,1024},{64,256,1024}};
    for(unsigned k=0;k<sizeof C/sizeof C[0];k++) {
        double own[16],any[16],o1[16];
        double ns=measure(x,n,C[k][0],C[k][1],C[k][2],own,any,o1);
        printf(" c%u_%u_%u=%.2fms",C[k][0],C[k][1],C[k][2],ns/1e6);
        prof(";own=",own,0); prof(";any=",any,0); prof(";o1=",o1,8);
    }
    double zr,ms;
    int w=pf(x,n,&zr,&ms); printf(" PF=%d,%.4f,%.1fms",w,zr,ms);
    w=pf(x,n/2,&zr,&ms); printf(" PF1=%d,%.4f",w,zr);
    w=pf(x+n/2,n-n/2,&zr,&ms); printf(" PF2=%d,%.4f\n",w,zr);
    return 0;
}

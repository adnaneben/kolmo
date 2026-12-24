/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane V): new file, not Codex code. Same-output check and A/B timing of lane V's sorter against
 * the base sorter (sort.c of claude/p4j-sf, entry points renamed v0_*, see probes-v/build.sh).
 *   vab check T FILE...       for every FILE (its first min(size, 64 MiB; SB_CAP) bytes, and three slices) and for
 *                             generated hard inputs (Fibonacci, Thue-Morse, runs, 'ab'^n, 256 symbols in runs,
 *                             period 7, random small alphabets, a second half that repeats the first, all equal), at
 *                             sizes around the thresholds: b4_sa(T) must equal v0_b4_sa(1), and b4_forward_col(T) must
 *                             give the same column and rows as v0_b4_forward_col(1) for steps 1, 7 and ceil(n/16).
 *                             Prints "VAB PASS checks" or the first difference (exit 1).
 *   vab time REPS T FILE...   b4_forward_col() of base and new, alternated, at 1 and T threads (T=1: one thread
 *                             only), minimum wall time over REPS, ns per byte; the outputs are compared every run.
 * Development hints only, not timing. */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int v0_b4_sa(const uint8_t *, int32_t *, int, int);
int v0_b4_forward_col(const uint8_t *, int32_t *, int, int, int32_t *, int);
static int32_t *A,*B,*RA,*RB;
static long checks;
static uint64_t rng=88172645463325252ull;
static uint64_t next(void) { rng^=rng<<13; rng^=rng>>7; rng^=rng<<17; return rng; }
static void one(const uint8_t *x,int n,int T,const char *what) {
    int ra=b4_sa(x,A,n,T),rb=v0_b4_sa(x,B,n,1);
    if(ra!=rb || (!ra && memcmp(A,B,(size_t)n*4))) { printf("DIFFERENT SA %s n=%d T=%d rc=%d/%d\n",what,n,T,ra,rb); exit(1); }
    checks++;
    if(n<1) return;
    int steps[3]={1,7,(n+15)/16};
    for(int k=0;k<3;k++) {
        int st=steps[k]<1?1:steps[k];
        if(n/st>(1<<20)) continue;
        int cnt=1+(n-1)/st;
        memset(RA,0,(size_t)cnt*4); memset(RB,0,(size_t)cnt*4);
        ra=b4_forward_col(x,A,n,st,RA,T); rb=v0_b4_forward_col(x,B,n,st,RB,1);
        if(ra!=rb || memcmp(A,B,(size_t)n) || memcmp(RA,RB,(size_t)cnt*4)) {
            printf("DIFFERENT COLUMN %s n=%d T=%d step=%d\n",what,n,T,st); exit(1);
        }
        checks++;
    }
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec*1e-9; }
static void gen(uint8_t *x,int n,int kind) {
    switch(kind) {
        case 0: { /* Fibonacci word over {a,b}: f = a b a a b a b a ... (s_k = s_{k-1} s_{k-2}) */
            if(n<1) return;
            x[0]='a'; int len=1;
            if(n>1) { x[1]='b'; len=2; }
            int pl=1; /* length of s_{k-2}: s_1 = "a", s_2 = "ab" */
            while(len<n) { int add=pl<n-len?pl:n-len; memcpy(x+len,x,(size_t)add); pl=len; len+=add; }
            break; }
        case 1: for(int i=0;i<n;i++) x[i]=(uint8_t)('a'+(__builtin_popcount((unsigned)i)&1)); break; /* Thue-Morse */
        case 2: for(int i=0;i<n;i++) { uint64_t r=next(); x[i]=(uint8_t)(i&&(r&63)?x[i-1]:(r>>8)%3); } break; /* runs */
        case 3: for(int i=0;i<n;i++) x[i]=(uint8_t)(i&1?'b':'a'); break;                    /* ('ab')^n */
        case 4: for(int i=0;i<n;i++) x[i]=(uint8_t)((i/97)&255); break;                    /* 256 symbols in runs */
        case 5: for(int i=0;i<n;i++) x[i]=(uint8_t)(i%7); break;                           /* period 7 */
        case 6: for(int i=0;i<n;i++) x[i]=(uint8_t)(next()&3); break;                      /* random, 4 symbols */
        case 7: for(int i=0;i<n;i++) x[i]=(uint8_t)next(); break;                          /* random bytes */
        case 8: for(int i=0;i<n;i++) x[i]=(uint8_t)(i<n/2?(next()&3):x[i-n/2]); break;     /* second half repeats */
        case 9: memset(x,0,(size_t)n); break;                                               /* all equal */
        case 10: for(int i=0;i<n;i++) x[i]=(uint8_t)((7*i)%256); break;                    /* (7 i mod 256) */
        default: for(int i=0;i<n;i++) { uint64_t r=next(); x[i]=(uint8_t)(r%5?"etaoin shrdlu"[(r>>8)%13]:(r>>16)); } break;
    }
}
enum { KINDS=12 };
int main(int argc,char **argv) {
    if(argc<3) return 2;
    size_t cap=(size_t)64<<20;
    if(getenv("SB_CAP")) cap=(size_t)atol(getenv("SB_CAP"));
    uint8_t *x=malloc(cap);
    A=malloc(cap*4+64); B=malloc(cap*4+64); RA=malloc((1<<20)*4+64); RB=malloc((1<<20)*4+64);
    if(!x || !A || !B || !RA || !RB) return 2;
    /* vab one base|new T FILE: one b4_forward_col() of the first min(size, SB_CAP) bytes, nothing else (for
     * /usr/bin/time -l, whose cycle count moves less with the machine's load than wall time) */
    if(!strcmp(argv[1],"one") && argc>=5) {
        int T=atoi(argv[3]);
        FILE *fp=fopen(argv[4],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        int st=(n+15)/16;
        return strcmp(argv[2],"new")?v0_b4_forward_col(x,B,n,st,RB,T)!=0:b4_forward_col(x,A,n,st,RA,T)!=0;
    }
    if(!strcmp(argv[1],"time")) {
        int reps=atoi(argv[2]),T=atoi(argv[3]);
        for(int f=4;f<argc;f++) {
            FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
            int n=(int)fread(x,1,cap,fp); fclose(fp);
            int st=(n+15)/16,cnt=1+(n-1)/st;
            double best[2][2]={{1e30,1e30},{1e30,1e30}};
            for(int r=0;r<reps;r++) for(int k=0;k<(T>1?2:1);k++) for(int v=0;v<2;v++) {
                int th=k?T:1;
                double t0=now();
                int rc=v?b4_forward_col(x,A,n,st,RA,th):v0_b4_forward_col(x,B,n,st,RB,th);
                double t=now()-t0;
                if(rc) return 3;
                if(t<best[k][v]) best[k][v]=t;
            }
            if(memcmp(A,B,(size_t)n) || memcmp(RA,RB,(size_t)cnt*4)) { printf("DIFFERENT %s\n",argv[f]); return 1; }
            const char *b=strrchr(argv[f],'/');
            printf("%-34s n=%9d 1T base %6.2f new %6.2f ns/B (%+.1f%%)",b?b+1:argv[f],n,best[0][0]*1e9/n,best[0][1]*1e9/n,
                   (best[0][1]/best[0][0]-1)*100);
            if(T>1) printf("  %dT base %6.2f new %6.2f (%+.1f%%)  speedup base %.2f new %.2f",T,best[1][0]*1e9/n,
                           best[1][1]*1e9/n,(best[1][1]/best[1][0]-1)*100,best[0][0]/best[1][0],best[0][1]/best[1][1]);
            printf("\n");
            fflush(stdout);
        }
        return 0;
    }
    int T=atoi(argv[2]);
    for(int f=3;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        one(x,n,T,argv[f]);
        int cuts[3]={n/3,n/2+1,n>(1<<20)?(1<<20)+5:n/5};
        for(int k=0;k<3;k++) one(x+(n-cuts[k])/2,cuts[k],T,argv[f]);
        printf("file %s: %ld checks\n",argv[f],checks); fflush(stdout);
    }
    int sizes[]={0,1,2,3,5,17,64,100,255,1000,4097,65535,65536,65537,262143,262144,262145,300000,(1<<20)+3,3000001,
                 (8<<20)+1};
    for(size_t si=0;si<sizeof sizes/sizeof *sizes;si++) {
        int n=sizes[si];
        if((size_t)n>cap) continue;
        for(int kind=0;kind<KINDS;kind++) {
            gen(x,n,kind);
            char what[64]; snprintf(what,sizeof what,"gen kind %d",kind);
            one(x,n,T,what);
        }
    }
    printf("VAB PASS %ld checks (threads %d)\n",checks,T);
    return 0;
}

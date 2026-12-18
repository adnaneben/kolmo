/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane K): new file, not Codex code. Checks and times the threaded block sort (sort.c K1).
 *   sa_par check THREADS FILE...   for every FILE (whole, up to 64 MiB, and slices) and for generated inputs:
 *                                  b4_sa(THREADS) must equal f_b4_sa() (the p4j-f sorter, probes-h/sort_f.c,
 *                                  one thread), and b4_forward_col(THREADS) must give the same column and rows
 *                                  as b4_forward_col(1). Prints "SA_PAR PASS checks" or the first difference.
 *   sa_par time REPS THREADS FILE...  wall time of b4_forward_col() on the first min(size, 64 MiB; SB_CAP)
 *                                  bytes, one thread and THREADS threads, minimum over REPS, and the ratio.
 * Built by probes-k/build.sh, also with tiny -DK_MIN/-DK_BLOCK (sa_par_tiny) so that small generated inputs go
 * through many threaded blocks, safe and replayed. Development hints only, not timing (BRIEF rule 4). */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int f_b4_sa(const uint8_t *, int32_t *, int, int);
static int32_t *A,*B,*RA,*RB;
static long checks;
static uint64_t rng=88172645463325252ull;
static uint64_t next(void) { rng^=rng<<13; rng^=rng>>7; rng^=rng<<17; return rng; }
static void one(const uint8_t *x,int n,int T,const char *what) {
    int ra=b4_sa(x,A,n,T),rb=f_b4_sa(x,B,n,1);
    if(ra!=rb || (!ra && memcmp(A,B,(size_t)n*4))) { printf("DIFFERENT SA %s n=%d T=%d rc=%d/%d\n",what,n,T,ra,rb); exit(1); }
    checks++;
    if(n<1) return;
    int steps[3]={1,7,(n+15)/16};
    for(int k=0;k<3;k++) {
        int st=steps[k]<1?1:steps[k];
        if(n/st>(1<<20)) continue;
        int cnt=1+(n-1)/st;
        memset(RA,0,(size_t)cnt*4); memset(RB,0,(size_t)cnt*4);
        ra=b4_forward_col(x,A,n,st,RA,T); rb=b4_forward_col(x,B,n,st,RB,1);
        if(ra!=rb || memcmp(A,B,(size_t)n) || memcmp(RA,RB,(size_t)cnt*4)) {
            printf("DIFFERENT COLUMN %s n=%d T=%d step=%d\n",what,n,T,st); exit(1);
        }
        checks++;
    }
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec*1e-9; }
int main(int argc,char **argv) {
    if(argc<3) return 2;
    size_t cap=(size_t)64<<20;
    if(getenv("SB_CAP")) cap=(size_t)atol(getenv("SB_CAP"));
    uint8_t *x=malloc(cap);
    A=malloc(cap*4); B=malloc(cap*4); RA=malloc((1<<20)*4+64); RB=malloc((1<<20)*4+64);
    if(!x || !A || !B || !RA || !RB) return 2;
    if(!strcmp(argv[1],"time")) {
        int reps=atoi(argv[2]),T=atoi(argv[3]);
        for(int f=4;f<argc;f++) {
            FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
            int n=(int)fread(x,1,cap,fp); fclose(fp);
            double best[2]={1e30,1e30};
            for(int r=0;r<reps;r++) for(int k=0;k<2;k++) {
                double t0=now();
                if(b4_forward_col(x,A,n,(n+15)/16,RA,k?T:1)) return 3;
                double t=now()-t0;
                if(t<best[k]) best[k]=t;
            }
            const char *b=strrchr(argv[f],'/');
            printf("%-40s n=%9d  1T %7.1f ms %5.2f ns/B  %dT %7.1f ms %5.2f ns/B  speedup %.2f\n",b?b+1:argv[f],n,
                   best[0]*1e3,best[0]*1e9/n,T,best[1]*1e3,best[1]*1e9/n,best[0]/best[1]);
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
    }
    /* generated: small alphabets, runs, periods, all equal; sizes around the thresholds */
    int sizes[]={1,2,3,5,64,100,1000,4097,65535,65536,65537,262143,262144,262145,300000,1<<20,(1<<20)+3,3000001};
    for(size_t si=0;si<sizeof sizes/sizeof *sizes;si++) {
        int n=sizes[si];
        if((size_t)n>cap) continue;
        for(int kind=0;kind<8;kind++) {
            for(int i=0;i<n;i++) {
                uint64_t r=next();
                switch(kind) {
                    case 0: x[i]=(uint8_t)r; break;
                    case 1: x[i]=(uint8_t)(r&1); break;
                    case 2: x[i]=(uint8_t)(r%3?0:1+(r>>8)%3); break;                 /* runs of zeros */
                    case 3: x[i]=(uint8_t)(i%7); break;                               /* period 7 */
                    case 4: x[i]=0; break;                                            /* all equal */
                    case 5: x[i]=(uint8_t)((i/1000)&1?'a':"abracadabra"[i%11]); break;
                    case 6: x[i]=i&&(r&15)?x[i-1]:(uint8_t)(r>>8); break;             /* long runs */
                    case 7: x[i]=(uint8_t)(i<n/2?(r&3):x[i-n/2]); break;              /* second half repeats */
                }
            }
            char what[64]; snprintf(what,sizeof what,"gen kind %d",kind);
            one(x,n,T,what);
        }
    }
    printf("SA_PAR PASS %ld checks (threads %d)\n",checks,T);
    return 0;
}

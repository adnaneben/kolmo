/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17 (lane H): new file, not Codex code. Back-to-back A/B of the block sort.
 *   sort_bench REPS FILE...
 * For every FILE, the block the P4J1 frame sorts first (its first min(size, 32 MiB) bytes) goes through
 * f_b4_forward_col() (the p4j-f sorter, probes-h/sort_f.c) and b4_forward_col() (this lane's sort.c), alternately,
 * REPS times each, with step = ceil(n/16) as frame.c's j_rows() for 32 MiB blocks. Prints the minimum and median
 * wall time per input byte of each and new/ref; the two columns and the sampled rows must be identical on every
 * repetition (exit 1 otherwise). SB_CAP=bytes sets another block size. Alternating in one process puts both
 * under the same machine load; still a development hint, not timing (BRIEF rule 4). */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int f_b4_forward_col(const uint8_t *, int32_t *, int, int, int32_t *, int);
static int cmpd(const void *a,const void *b) { double x=*(const double *)a,y=*(const double *)b; return x<y?-1:x>y; }
int main(int argc,char **argv) {
    if(argc<3) return 2;
    int reps=atoi(argv[1]);
    size_t cap=(size_t)32<<20;
    if(getenv("SB_CAP")) cap=(size_t)atol(getenv("SB_CAP"));  /* block size, default 32 MiB */
    int32_t *A=malloc(cap*4),*B=malloc(cap*4),RA[64],RB[64];
    uint8_t *x=malloc(cap);
    double *ta=malloc(sizeof(double)*(size_t)reps),*tb=malloc(sizeof(double)*(size_t)reps);
    double gr=0,gn=0;
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        int step=(n+15)/16;
        for(int r=0;r<reps;r++) {
            uint64_t t0=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            if(f_b4_forward_col(x,B,n,step,RB,1)) return 3;
            uint64_t t1=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            if(b4_forward_col(x,A,n,step,RA,1)) return 3;
            uint64_t t2=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            if(memcmp(A,B,(size_t)n) || memcmp(RA,RB,sizeof(int32_t)*(size_t)(1+(n-1)/step))) {
                printf("DIFFERENT %s\n",argv[f]); return 1;
            }
            tb[r]=(double)(t1-t0)/n; ta[r]=(double)(t2-t1)/n;
        }
        qsort(ta,(size_t)reps,sizeof *ta,cmpd); qsort(tb,(size_t)reps,sizeof *tb,cmpd);
        const char *b=strrchr(argv[f],'/');
        printf("%-34s n=%9d  ref min %6.2f med %6.2f  new min %6.2f med %6.2f ns/B  new/ref min %.3f med %.3f\n",
               b?b+1:argv[f],n,tb[0],tb[reps/2],ta[0],ta[reps/2],ta[0]/tb[0],ta[reps/2]/tb[reps/2]);
        gr+=tb[reps/2]*n; gn+=ta[reps/2]*n;
    }
    printf("TOTAL median-sum new/ref %.3f\n",gn/gr);
    return 0;
}

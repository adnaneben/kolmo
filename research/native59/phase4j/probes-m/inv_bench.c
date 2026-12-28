/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane M): new file, a probe, not codec code. Times b4_inverse() of phase4j (new) against the
 * inverse of commit 7514f1ad (old, compiled from that commit's inverse.c with b4_inverse renamed old_b4_inverse) on
 * one column, alternating old and new, and checks that both restore the input exactly. Wall time only (a development
 * hint, not timing evidence).
 *   inv_bench FILE [N [R [REPS [THREADS...]]]]
 *     N        bytes of FILE (prefix; default all, at most 128 MiB)
 *     R        sampled rows (chains), step = ceil(N/R); default 16, as the P4J frame for blocks >= 16 MiB
 *     REPS     repetitions per (build, threads); default 5
 *     THREADS  thread counts, default 1 4 */
#include "transform.h"
#include "inverse.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
/* cycles of this process so far, all threads (proc_pid_rusage, RUSAGE_INFO_V4: ri_cycles); 0 elsewhere */
static double cyc(void) { struct rusage_info_v4 r; if(proc_pid_rusage(getpid(),RUSAGE_INFO_V4,(rusage_info_t *)&r)) return 0; return (double)r.ri_cycles; }
#else
static double cyc(void) { return 0; }
#endif
int old_b4_inverse(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC_RAW,&t); return t.tv_sec+t.tv_nsec*1e-9; }
static int cmpd(const void *a,const void *b) { double x=*(const double *)a,y=*(const double *)b; return (x>y)-(x<y); }
int main(int argc,char **argv) {
    if(argc<2) { fprintf(stderr,"usage: inv_bench FILE [N [R [REPS [THREADS...]]]]\n"); return 2; }
    FILE *f=fopen(argv[1],"rb");
    if(!f) return 2;
    size_t cap=(size_t)B4_MAX,n0;
    uint8_t *x=malloc(cap);
    n0=fread(x,1,cap,f); fclose(f);
    int n=argc>2&&atol(argv[2])>0&&(size_t)atol(argv[2])<n0?(int)atol(argv[2]):(int)n0;
    int R=argc>3?atoi(argv[3]):16,reps=argc>4?atoi(argv[4]):5;
    int th[16],nt=0;
    for(int i=5;i<argc&&nt<16;i++) th[nt++]=atoi(argv[i]);
    if(!nt) { th[0]=1; th[1]=4; nt=2; }
    int step=(n+R-1)/R,count=1+(n-1)/step;
    int32_t *rows=malloc(sizeof(int32_t)*(size_t)count);
    int32_t *a=malloc(4*((size_t)n+1));
    if(b4_forward_col(x,a,n,step,rows,8)) { fprintf(stderr,"forward failed\n"); return 1; }
    uint8_t *col=malloc((size_t)n),*out=malloc((size_t)n);
    memcpy(col,a,(size_t)n);
    printf("n=%d R=%d step=%d chains=%d scratch old=%zu new=%zu\n",n,R,step,count,4*((size_t)n+1),b4_inverse_scratch(n));
    double *t=malloc(sizeof(double)*(size_t)reps*2),*cy=malloc(sizeof(double)*(size_t)reps*2);
    for(int k=0;k<nt;k++) {
        for(int r=0;r<reps;r++)
            for(int which=0;which<2;which++) {
                memcpy(out,col,(size_t)n);
                double c0=cyc(),t0=now();
                int rc=which?b4_inverse(out,out,a,n,step,rows,th[k]):old_b4_inverse(out,out,a,n,step,rows,th[k]);
                t[which*reps+r]=now()-t0;
                cy[which*reps+r]=(cyc()-c0)/n;
                if(rc||memcmp(out,x,(size_t)n)) { printf("MISMATCH %s T%d\n",which?"new":"old",th[k]); return 1; }
            }
        qsort(t,(size_t)reps,sizeof *t,cmpd); qsort(t+reps,(size_t)reps,sizeof *t,cmpd);
        qsort(cy,(size_t)reps,sizeof *cy,cmpd); qsort(cy+reps,(size_t)reps,sizeof *cy,cmpd);
        printf("T%-2d wall s: old med %.3f min %.3f | new med %.3f min %.3f | new/old %.3f ; cyc/B (all threads): old %.2f new %.2f (%.3f)\n",
               th[k],t[reps/2],t[0],t[reps+reps/2],t[reps],t[reps+reps/2]/t[reps/2],cy[reps/2],cy[reps+reps/2],cy[reps+reps/2]/cy[reps/2]);
    }
    return 0;
}

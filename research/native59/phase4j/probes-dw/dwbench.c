// SPDX-License-Identifier: Apache-2.0
/* CLAUDE 2026-12-25 (lane DW): step 0 probe (development, not a bench claim). One process times the one-thread walk
 * of the base (inverse.c mask_walk(), lanes S / SF) against the probe variant (dw_walk.h dw_mask_walk()) on the SAME
 * links, alternated, and checks that both restore the input exactly and accept.
 *   dwbench FILE [OFF [N [LINKS [REPS]]]]
 *     OFF, N  the column is the BWT of FILE[OFF .. OFF+N) (N = 0: to the end); R = 8 or 16 sampled rows as frame.c
 *             j_rows() (16 from 16 MiB), step = ceil(N / R)
 *     LINKS   1: above 2^24 rows (and up to INV_COMPACT_MIN), the links the model decoder writes (pjm_dec_links():
 *             occ << 8 | c, walked in mode 4, as fused one-thread blocks are); 0: b4_inverse()'s (mode 1). Below
 *             2^24 rows both are mode 0; above INV_COMPACT_MIN both are the compact links (mode 3).
 *     REPS    pairs (default 9); the order flips every pair; A/A: build with -DDW_AA (the variant is the base).
 * Output: per arm the min and median of the walk's thread CPU time (ms) and cycles (proc_pid_rusage ri_cycles,
 * one thread), and the ratio variant / base. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
static double cyc(void) { struct rusage_info_v4 r; if(proc_pid_rusage(getpid(),RUSAGE_INFO_V4,(rusage_info_t *)&r)) return 0; return (double)r.ri_cycles; }
#else
static double cyc(void) { return 0; }
#endif
static int dw_capture(void *j,int threads);
#define INV_WALK(j,t) dw_capture((j),(t))
#include "../inverse.c"
#include "dw_walk.h"
#include "../transform.h"
static Jobs cap_j;
static uint8_t *cap_scr;
static size_t cap_bytes;
static int dw_capture(void *jv,int threads) {
    (void)threads;
    Jobs *j=jv;
    cap_j=*j;
    cap_bytes=j->pk?b4_inverse_scratch(j->n):4*((size_t)j->n+1);
    cap_scr=malloc(cap_bytes);
    memcpy(cap_scr,j->map,cap_bytes); /* every mode: map = the scratch's start (compact: chk is there too) */
    return 0;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t); return t.tv_sec+t.tv_nsec*1e-9; }
static int cmpd(const void *a,const void *b) { double x=*(const double *)a,y=*(const double *)b; return (x>y)-(x<y); }
int main(int argc,char **argv) {
    if(argc<2) { fprintf(stderr,"usage: dwbench FILE [OFF [N [LINKS [REPS]]]]\n"); return 2; }
    long off=argc>2?atol(argv[2]):0,n=argc>3?atol(argv[3]):0;
    int lf=argc>4?atoi(argv[4]):1,reps=argc>5?atoi(argv[5]):9;
    FILE *f=fopen(argv[1],"rb");
    if(!f) { perror(argv[1]); return 2; }
    fseek(f,0,SEEK_END);
    long all=ftell(f);
    if(off<0 || off>=all) return 2;
    if(n<=0 || off+n>all) n=all-off;
    if(n>B4_MAX) n=B4_MAX;
    uint8_t *x=malloc((size_t)n),*out=malloc((size_t)n);
    fseek(f,off,SEEK_SET);
    if(fread(x,1,(size_t)n,f)!=(size_t)n) return 2;
    fclose(f);
    int R=n<(1<<16)?1:n<(1<<24)?8:16,step=(int)((n+R-1)/R);
    int32_t rows[16];
    size_t S=4*((size_t)n+1);
    int32_t *a=malloc(S);
    if(b4_forward_col(x,a,(int)n,step,rows,2)) { fprintf(stderr,"forward failed\n"); return 1; }
    uint8_t *col=malloc((size_t)n);
    memcpy(col,a,(size_t)n);
    /* build the links with b4_inverse() (INV_WALK captures them and returns before the walk) */
    if(b4_inverse(col,out,a,(int)n,step,rows,1)) { fprintf(stderr,"build failed\n"); return 1; }
    Jobs J0=cap_j;
    int mode=J0.pk?3:J0.wide?2:J0.n>MOD?1:0;
    if(lf && mode==1) { /* the model decoder's links: occ << 8 | c (rank - starts[c]), walked in mode 4 */
        uint32_t *m=(uint32_t *)(void *)cap_scr;
        for(size_t r=0;r<=(size_t)n;r++) { uint32_t v=m[r],c=v&255; m[r]=((((v>>8)-J0.starts[c])&(MOD-1))<<8)|c; }
        J0.lf=1; mode=4;
    }
    printf("file=%s off=%ld n=%ld R=%d step=%d mode=%d scratch=%zu lanes=%d C=%d pfk=%d loc=%d off=%d smax=%d st=%d heap=%zu base_heap=%zu%s\n",argv[1],off,n,R,step,
           mode,cap_bytes,DW_LANES,(int)DW_C,DW_PFK,DW_LOC,DW_OFF,DW_SMAX,DW_ST,dw_size((int)n,16).bytes,mw_size((int)n,16).bytes,
#ifdef DW_AA
           " A/A"
#else
           ""
#endif
           );
    double *t=malloc(sizeof(double)*(size_t)reps*2),*cy=malloc(sizeof(double)*(size_t)reps*2);
    uint8_t *scr=malloc(cap_bytes); /* one buffer, refilled before every walk (the walk overwrites it) */
    for(int r=0;r<reps;r++)
        for(int k=0;k<2;k++) {
            int which=(r&1)?!k:k; /* 0 base, 1 variant */
            Jobs j=J0;
            j.out=out;
            memcpy(scr,cap_scr,cap_bytes);
            if(j.pk) { j.chk=(uint32_t *)(void *)scr; j.pk=scr+inv_chk_bytes(j.n); j.map=(uint32_t *)(void *)scr; }
            else j.map=(uint32_t *)(void *)scr;
            memset(out,0,(size_t)n);
            double c0=cyc(),t0=now();
#ifdef DW_AA
            int ok=which?mask_walk(&j):mask_walk(&j);
#else
            int ok=which?dw_mask_walk(&j):mask_walk(&j);
#endif
            double t1=now(),c1=cyc();
            if(!ok || memcmp(out,x,(size_t)n)) { printf("WRONG %s ok=%d\n",which?"variant":"base",ok); return 1; }
            t[which*reps+r]=(t1-t0)*1e3;
            cy[which*reps+r]=(c1-c0)/(double)n;
        }
    qsort(t,(size_t)reps,sizeof *t,cmpd); qsort(t+reps,(size_t)reps,sizeof *t,cmpd);
    qsort(cy,(size_t)reps,sizeof *cy,cmpd); qsort(cy+reps,(size_t)reps,sizeof *cy,cmpd);
    printf("base ms min %.2f med %.2f | variant ms min %.2f med %.2f | ratio min %.4f med %.4f | c/B base %.2f variant %.2f (med)\n",
           t[0],t[reps/2],t[reps],t[reps+reps/2],t[reps]/t[0],t[reps+reps/2]/t[reps/2],cy[reps/2],cy[reps+reps/2]);
    return 0;
}

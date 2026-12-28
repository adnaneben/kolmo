/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane U): new file, a probe, not codec code. Lane U's step 2 (go/no-go of the pair walk).
 *
 *   inv_bench_u bench FILE [N [R [REPS]]]
 *     One column (the first N bytes of FILE, R sampled rows, step = ceil(N/R), as the P4J frame stores), inverted on
 *     ONE thread, alternating: OLD = p4j-sf's b4_inverse() (commit c7f28c23, compiled renamed old_b4_inverse), NEW =
 *     this tree's b4_inverse_pair() (the pair walk, build passes included), SAME = this tree's b4_inverse(). Each
 *     run starts from a fresh copy of the column, in place (src == out), as the frame decodes COLUMN blocks. Prints
 *     cycles per byte (proc_pid_rusage ri_cycles: development hints, not timing evidence), min and median of REPS.
 *   inv_bench_u fuzz SEED CASES [MAXN]
 *     Generated columns (random, runs, periodic, Fibonacci, few symbols, one symbol, 'ab' repeated; sizes around
 *     MW_MIN and up to MAXN) with valid rows and with damaged rows (a row moved, swapped, set to the primary row,
 *     bit-flipped): b4_inverse_pair() must give the same return value as b4_inverse(..., 1) (this tree) and as
 *     old_b4_inverse(), and the same bytes when both accept. In place and out of place. Build it with
 *     -DP4J_TEST_SCALE too, so that small inputs reach the pair walk (MW_MIN = 4,096 there).
 */
#include "transform.h"
#include "inverse_pair.h" /* lane U prototype: inverse.c + the pair walk (probes-u/inverse_pair.c) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
static double cyc(void) { struct rusage_info_v4 r; if(proc_pid_rusage(getpid(),RUSAGE_INFO_V4,(rusage_info_t *)&r)) return 0; return (double)r.ri_cycles; }
#else
static double cyc(void) { return 0; }
#endif
int old_b4_inverse(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
static int cmpd(const void *a,const void *b) { double x=*(const double *)a,y=*(const double *)b; return (x>y)-(x<y); }
static uint64_t rng=88172645463325252ull;
static uint32_t rnd(void) { rng^=rng<<13; rng^=rng>>7; rng^=rng<<17; return (uint32_t)(rng>>11); }

static int bench(int argc,char **argv) {
    if(argc<3) return 2;
    FILE *f=fopen(argv[2],"rb");
    if(!f) return 2;
    size_t cap=(size_t)B4_MAX,n0;
    uint8_t *x=malloc(cap);
    n0=fread(x,1,cap,f); fclose(f);
    int n=argc>3&&atol(argv[3])>0&&(size_t)atol(argv[3])<n0?(int)atol(argv[3]):(int)n0;
    int R=argc>4?atoi(argv[4]):16,reps=argc>5?atoi(argv[5]):5;
    int step=(n+R-1)/R,count=1+(n-1)/step;
    int32_t *rows=malloc(sizeof(int32_t)*(size_t)count);
    size_t sz=b4_inverse_pair_scratch(n);
    int32_t *a=malloc(sz);
    if(b4_forward_col(x,a,n,step,rows,8)) { fprintf(stderr,"forward failed\n"); return 1; }
    uint8_t *col=malloc((size_t)n),*out=malloc((size_t)n);
    memcpy(col,a,(size_t)n);
    printf("n=%d R=%d step=%d count=%d scratch old=%zu pair=%zu (+%.2f n) ok=%d\n",n,R,step,count,
           b4_inverse_scratch(n),sz,(double)(sz-b4_inverse_scratch(n))/n,b4_inverse_pair_ok(n,count));
    double *cy=malloc(sizeof(double)*(size_t)reps*3);
    for(int r=0;r<reps;r++)
        for(int which=0;which<3;which++) {
            memcpy(out,col,(size_t)n);
            memset(a,0x5a,sz); /* touch the whole scratch, as the frame's fresh malloc would be after first use */
            double c0=cyc();
            int rc=which==0?old_b4_inverse(out,out,a,n,step,rows,1):which==1?b4_inverse_pair(out,out,a,n,step,rows):
                   b4_inverse(out,out,a,n,step,rows,1);
            cy[which*reps+r]=(cyc()-c0)/n;
            if(rc||memcmp(out,x,(size_t)n)) { printf("MISMATCH %s\n",which==0?"old":which==1?"pair":"same"); return 1; }
        }
    for(int w=0;w<3;w++) qsort(cy+w*reps,(size_t)reps,sizeof *cy,cmpd);
    printf("cyc/B one thread: old min %.2f med %.2f | pair min %.2f med %.2f (%.3f) | same min %.2f med %.2f (%.3f)\n",
           cy[0],cy[reps/2],cy[reps],cy[reps+reps/2],cy[reps+reps/2]/cy[reps/2],cy[2*reps],cy[2*reps+reps/2],
           cy[2*reps+reps/2]/cy[reps/2]);
    return 0;
}

static void gen(uint8_t *x,int n,int kind) {
    switch(kind) {
        case 0: for(int i=0;i<n;i++) x[i]=(uint8_t)rnd(); break;
        case 1: for(int i=0;i<n;i++) x[i]=(uint8_t)(rnd()%3); break;                      /* few symbols */
        case 2: memset(x,'a',(size_t)n); break;                                         /* one symbol */
        case 3: for(int i=0;i<n;i++) x[i]="ab"[i&1]; break;                             /* 'ab' repeated */
        case 4: { int P=1+(int)(rnd()%300); for(int i=0;i<n;i++) x[i]=(uint8_t)(7*(i%P)); } break; /* (7i mod 256) */
        case 5: { /* Fibonacci word */
            int a0=1,b0=2; x[0]='a'; if(n>1) x[1]='b';
            int len=2; (void)a0; (void)b0;
            while(len<n) { int k=0; for(int i=0;i<len && len+k<n;i++) { if(x[i]=='a') { x[len+k++]='b'; if(len+k<n) x[len+k++]='a'; } else x[len+k++]='a'; } len+=k; if(!k) break; }
        } break;
        case 6: { int i=0; while(i<n) { int r=1+(int)(rnd()%(rnd()%8==0?5000:20)); uint8_t c=(uint8_t)(rnd()%6); for(int k=0;k<r && i<n;k++) x[i++]=c; } } break; /* runs */
        default: for(int i=0;i<n;i++) x[i]=(uint8_t)("the quick brown fox "[rnd()%20]); break;
    }
}
static int fuzz(int argc,char **argv) {
    if(argc<4) return 2;
    rng^=(uint64_t)strtoull(argv[2],0,10)*0x9E3779B97F4A7C15ull;
    int cases=atoi(argv[3]),maxn=argc>4?atoi(argv[4]):1<<16;
    long ok=0,refused=0,pairs=0;
    for(int c=0;c<cases;c++) {
        int n;
        switch(rnd()%4) {
            case 0: n=4096+(int)(rnd()%5)-2; break;                 /* MW_MIN of the test-scale build, +-2 */
            case 1: n=(1<<21)+(int)(rnd()%5)-2; break;              /* MW_MIN of the normal build, +-2 */
            default: n=1+(int)(rnd()%(uint32_t)maxn); break;
        }
        if(n>maxn && rnd()%2) n=1+(int)(rnd()%(uint32_t)maxn);
        int R=rnd()%3==0?8:rnd()%2?16:2+(int)(rnd()%63);
        if(R>n) R=n;
        int step=(n+R-1)/R,count=1+(n-1)/step,kind=(int)(rnd()%8);
        uint8_t *x=malloc((size_t)n),*col=malloc((size_t)n),*o1=malloc((size_t)n),*o2=malloc((size_t)n),*o3=malloc((size_t)n);
        size_t sz=b4_inverse_pair_scratch(n);
        int32_t *a=malloc(sz),*rows=malloc(sizeof(int32_t)*(size_t)count);
        gen(x,n,kind);
        if(b4_forward_col(x,a,n,step,rows,1)) { printf("forward failed\n"); return 1; }
        memcpy(col,a,(size_t)n);
        int dmg=rnd()%2,inplace=rnd()%2;
        if(dmg) {
            int k=(int)(rnd()%(uint32_t)count);
            switch(rnd()%5) {
                case 0: rows[k]^=1<<(rnd()%22); break;
                case 1: rows[k]+=rnd()%2?1:-1; break;
                case 2: rows[k]=1+(int32_t)(rnd()%(uint32_t)n); break;
                case 3: rows[k]=rows[0]; break;
                default: if(k+1<count) { int32_t t=rows[k]; rows[k]=rows[k+1]; rows[k+1]=t; } else rows[k]=rows[0]; break;
            }
            if(rows[k]<1 || rows[k]>n) rows[k]=1+(int32_t)(rnd()%(uint32_t)n);
        }
        memcpy(o1,col,(size_t)n); memcpy(o2,col,(size_t)n); memcpy(o3,col,(size_t)n);
        int r1=inplace?b4_inverse_pair(o1,o1,a,n,step,rows):b4_inverse_pair(col,o1,a,n,step,rows);
        int r2=inplace?b4_inverse(o2,o2,a,n,step,rows,1):b4_inverse(col,o2,a,n,step,rows,1);
        int r3=inplace?old_b4_inverse(o3,o3,a,n,step,rows,1):old_b4_inverse(col,o3,a,n,step,rows,1);
        pairs+=b4_inverse_pair_ok(n,count);
        if(r1!=r2 || r2!=r3 || (!r1 && (memcmp(o1,o2,(size_t)n) || memcmp(o2,o3,(size_t)n)))) {
            printf("DIFF case %d n=%d R=%d kind=%d dmg=%d inplace=%d rc pair %d same %d old %d\n",c,n,R,kind,dmg,inplace,r1,r2,r3);
            return 1;
        }
        if(!dmg && (r1 || memcmp(o1,x,(size_t)n))) { printf("VALID NOT EXACT case %d n=%d\n",c,n); return 1; }
        if(r1) refused++; else ok++;
        free(x); free(col); free(o1); free(o2); free(o3); free(a); free(rows);
    }
    printf("fuzz: %d cases, %ld accepted, %ld refused, %ld with the pair walk eligible: all the same as b4_inverse and old\n",
           cases,ok,refused,pairs);
    return 0;
}
int main(int argc,char **argv) {
    if(argc>1 && !strcmp(argv[1],"bench")) return bench(argc,argv);
    if(argc>1 && !strcmp(argv[1],"fuzz")) return fuzz(argc,argv);
    fprintf(stderr,"usage: inv_bench_u bench FILE [N [R [REPS]]] | fuzz SEED CASES [MAXN]\n");
    return 2;
}

/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane GT): new file, a probe and test, not codec code. For one input of 32-64 MiB, checks lane GT's
 * guard (frame.c lite_keep_one_pre_t(), j_enc_split_t()) against version 3.2 as lane R6FIX wrote it (old_keep() below:
 * rules 1-7, then the trials A, B and W one after another, then rule 8; copied from claude/p4j-r6fix b56dd3a4):
 *  - the block count of j_enc_split_t(x, n, lite, pre, T) equals the old count, for T in 1 2 3 4 8 16;
 *  - every trial result handed to a block (pre[i].ok) equals trial() of that block's bytes (method, lag, flat);
 * and prints the guard's wall time at each T (best of REPS, default 3; development numbers, CLOCK_MONOTONIC) and the
 * old guard's at one thread:
 *   NAME n lanel count ok|FAIL old_ms t1_ms t2_ms t3_ms t4_ms t8_ms t16_ms pre(T=1) pre(T=4) maydiff
 * Exit 1 on any difference. Build: sh probes-r6fix/build_probe.sh probes-gt/gtcheck.c OUT */
#include "../frame.c"
#include <stdio.h>
#include <time.h>
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
/* lane R6FIX's lite_keep_one_pre() (b56dd3a4), verbatim but for the names */
static int old_keep(const uint8_t *x,size_t n,TrialPre pre[2],Block *A,Block *B,Block *W) {
    if(pre) pre[0].ok=pre[1].ok=0;
    if(lite_keep_one(x,n)) return 1;
    size_t a=(n+1)/2;
    *A=(Block){.in=x,.n=(unsigned)a}; *B=(Block){.in=x+a,.n=(unsigned)(n-a)}; *W=(Block){.in=x,.n=(unsigned)n};
    trial(A); if(A->failed) return 1;
    trial(B); if(B->failed) return 1;
    trial(W); if(W->failed) return 1;
    int da=A->method!=W->method || A->lag!=W->lag,db=B->method!=W->method || B->lag!=W->lag;
    if(W->method==DIFFERENCE && da && db) { if(pre) pre[0]=(TrialPre){W->method,W->lag,W->flat,1}; return 1; }
    if(pre) { pre[0]=(TrialPre){A->method,A->lag,A->flat,1}; pre[1]=(TrialPre){B->method,B->lag,B->flat,1}; }
    return 0;
}
static int same(const TrialPre *p,const Block *b) { return p->method==b->method && p->lag==b->lag && p->flat==b->flat; }
int main(int argc,char **argv) {
    if(argc<2) return 2;
    FILE *fp=fopen(argv[1],"rb"); if(!fp) { perror(argv[1]); return 2; }
    fseek(fp,0,SEEK_END); size_t n=(size_t)ftell(fp); fseek(fp,0,SEEK_SET);
    uint8_t *x=malloc(n?n:1); if(!x || fread(x,1,n,fp)!=n) return 2;
    fclose(fp);
    const char *nm=getenv("NAME")?getenv("NAME"):argv[1];
    int reps=getenv("REPS")?atoi(getenv("REPS")):3;
    if(n<=J_BIG || n>J_ONE) { printf("%s\t%zu\toutside\n",nm,n); return 0; }
    unsigned lanel=j_enc_split(x,n,B4_PJM_MIX);
    Block A={0},B={0},W={0}; TrialPre po[2];
    double t0=now_ms();
    int ok_old=lanel==1?old_keep(x,n,po,&A,&B,&W):-1;
    double old_ms=now_ms()-t0;
    unsigned oldc=lanel==2?2:(ok_old?1:2);
    /* the blocks' own trials, for the check of pre[] */
    size_t a=(n+1)/2;
    Block blk[2];
    if(oldc==2) { blk[0]=(Block){.in=x,.n=(unsigned)a}; blk[1]=(Block){.in=x+a,.n=(unsigned)(n-a)}; trial(&blk[0]); trial(&blk[1]); }
    else { blk[0]=(Block){.in=x,.n=(unsigned)n}; trial(&blk[0]); }
    /* the whole's trial in pieces (gt_wt_*) against trial(), on the whole and on both halves */
    int bad=0;
    for(int w=0;w<3;w++) {
        Block t1=w==0?(Block){.in=x,.n=(unsigned)n}:w==1?(Block){.in=x,.n=(unsigned)a}:(Block){.in=x+a,.n=(unsigned)(n-a)},t2=t1;
        trial(&t1);
        GtWt wt;
        if(gt_wt_prep(&wt,&t2)) { if(wt.sorts) gt_wt_col(&wt); if(wt.sorts==2) gt_wt_dif(&wt); gt_wt_end(&wt); }
        else trial(&t2);
        if(t1.method!=t2.method || t1.lag!=t2.lag || t1.flat!=t2.flat || t1.failed!=t2.failed) {
            fprintf(stderr,"%s: pieces %d: %u/%u/%d/%d, trial %u/%u/%d/%d\n",nm,w,t2.method,t2.lag,t2.flat,t2.failed,
                    t1.method,t1.lag,t1.flat,t1.failed); bad=1; }
    }
    static const int TS[7]={1,2,3,4,8,16,0};
    double ms[7]; char pre1[32]="-",pre4[32]="-";
    for(int i=0;TS[i];i++) {
        double best=1e30;
        for(int r=0;r<reps;r++) {
            TrialPre pn[2];
            double s=now_ms();
            unsigned c=j_enc_split_t(x,n,B4_PJM_LITE,pn,TS[i]);
            double d=now_ms()-s; if(d<best) best=d;
            if(c!=oldc) { fprintf(stderr,"%s: T=%d count %u, old %u\n",nm,TS[i],c,oldc); bad=1; }
            for(int k=0;k<2;k++) if(pn[k].ok) {
                if(k>=(int)c || !same(&pn[k],&blk[k])) { fprintf(stderr,"%s: T=%d pre[%d] %u/%u/%d, block trial %u/%u/%d\n",nm,TS[i],k,
                    pn[k].method,pn[k].lag,pn[k].flat,blk[k].method,blk[k].lag,blk[k].flat); bad=1; }
            }
            if(r==0 && (TS[i]==1 || TS[i]==4)) snprintf(TS[i]==1?pre1:pre4,32,"%d%d",pn[0].ok,pn[1].ok);
        }
        ms[i]=best;
    }
    printf("%s\t%zu\t%u\t%u\t%s\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%s\t%s\t%d\n",nm,n,lanel,oldc,bad?"FAIL":"ok",old_ms,
           ms[0],ms[1],ms[2],ms[3],ms[4],ms[5],pre1,pre4,lanel==1?gt_may_diff(x,n):-1);
    return bad;
}

/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane R6FIX): new file, a probe, not codec code. Prints, for one input, what lite's split guard
 * version 3 (frame.c lite_keep_one_pre()) decides and why:
 *   NAME count lanel scan est u ht f8 o8 rule8 modeA modeB modeW pre0 pre1 ms
 * count: j_enc_split_pre(x, n, lite) (what the encoder plans); lanel: lane L's count (mix); scan: rules 1-7 (1 keep);
 * est/u/ht: the estimates of rules 1, 4 and 5 (x 1e4); f8/o8: rule 7's counts; rule8: the trials' answer (-1 not
 * asked); pre: the presets handed to plan_encode(); ms: the guard's time (rules 1-8, as plan_encode() pays it).
 * Build: sh probes-r6fix/build_probe.sh probes-r6fix/guard3.c OUT */
#include "../frame.c"
#include <stdio.h>
#include <time.h>
int main(int argc,char **argv) {
    if(argc<2) return 2;
    FILE *fp=fopen(argv[1],"rb"); if(!fp) { perror(argv[1]); return 2; }
    fseek(fp,0,SEEK_END); size_t n=(size_t)ftell(fp); fseek(fp,0,SEEK_SET);
    uint8_t *x=malloc(n?n:1); if(!x || fread(x,1,n,fp)!=n) return 2;
    fclose(fp);
    const char *nm=getenv("NAME")?getenv("NAME"):argv[1];
    if(n<=J_BIG || n>J_ONE) { printf("%s\toutside\n",nm); return 0; }
    struct timespec t0,t1;
    TrialPre pre[2];
    clock_gettime(CLOCK_MONOTONIC,&t0);
    unsigned count=j_enc_split_pre(x,n,B4_PJM_LITE,pre);
    clock_gettime(CLOCK_MONOTONIC,&t1);
    double ms=(t1.tv_sec-t0.tv_sec)*1e3+(t1.tv_nsec-t0.tv_nsec)/1e6;
    unsigned lanel=j_enc_split(x,n,B4_PJM_MIX);
    G2Stat st; int scan=lite_keep_one_stat(x,n,&st);
    int r8=-1; Block A={.in=x,.n=(unsigned)((n+1)/2)},B={.in=x+(n+1)/2,.n=(unsigned)(n-(n+1)/2)},W={.in=x,.n=(unsigned)n};
    if(!scan && lanel==1) {
        trial(&A); trial(&B); trial(&W);
        r8=W.method==DIFFERENCE && (A.method!=W.method || A.lag!=W.lag) && (B.method!=W.method || B.lag!=W.lag);
    }
    printf("%s\t%u\t%u\t%d\t%.0f\t%.0f\t%.0f\t%u\t%u\t%d\t%u/%u\t%u/%u\t%u/%u\t%d:%u/%u/%d\t%d:%u/%u/%d\t%.1f\n",nm,count,lanel,scan,
           1e4*((double)st.two/st.one-1),1e4*((double)st.utwo/st.uone-1),1e4*((double)st.htwo/st.hone-1),st.f8,st.o8,r8,
           A.method,A.lag,B.method,B.lag,W.method,W.lag,pre[0].ok,pre[0].method,pre[0].lag,pre[0].flat,
           pre[1].ok,pre[1].method,pre[1].lag,pre[1].flat,ms);
    return 0;
}

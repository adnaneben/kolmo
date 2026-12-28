/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane GT): new file, a probe, not codec code. Times the pieces of lite's split guard (frame.c
 * lite_keep_one_pre()) on one input, one thread, best of R runs (R = $REPS, default 5):
 *   NAME n scan stats(tryW) A B W guard
 * scan = rules 1-7 (lite_keep_one_stat()); stats = the whole input's sampled statistics only (what the guard needs to
 * know that W cannot take DIFFERENCE); A, B, W = trial() of the first half, the second half and the whole;
 * guard = j_enc_split_pre(x, n, lite) as plan_encode() pays it. Development timings only (wall, CLOCK_MONOTONIC).
 * Build: sh probes-r6fix/build_probe.sh probes-gt/gtime.c OUT */
#include "../frame.c"
#include <stdio.h>
#include <time.h>
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
#define BEST(var,...) do { var=1e30; for(int r_=0;r_<reps;r_++) { double t0_=now_ms(); __VA_ARGS__; double d_=now_ms()-t0_; if(d_<var) var=d_; } } while(0)
int main(int argc,char **argv) {
    if(argc<2) return 2;
    FILE *fp=fopen(argv[1],"rb"); if(!fp) { perror(argv[1]); return 2; }
    fseek(fp,0,SEEK_END); size_t n=(size_t)ftell(fp); fseek(fp,0,SEEK_SET);
    uint8_t *x=malloc(n?n:1); if(!x || fread(x,1,n,fp)!=n) return 2;
    fclose(fp);
    const char *nm=getenv("NAME")?getenv("NAME"):argv[1];
    int reps=getenv("REPS")?atoi(getenv("REPS")):5;
    if(n<=J_BIG || n>J_ONE) { printf("%s\toutside\n",nm); return 0; }
    size_t a=(n+1)/2;
    double ts,tst,ta,tb,tw,tg; int keep=0; unsigned count=0; TrialPre pre[2];
    Block A,B,W; Stats st; int tryw=0;
    BEST(ts,keep=lite_keep_one_stat(x,n,NULL));
    double t12,t8; G2Stat g8;
    { G2Mem *m=g2_alloc(); BEST(t12,{ memset(m,0,sizeof *m); g2_scan(m,x,n); }); BEST(t8,g2_scan8(m,x,n,&g8)); g2_free(m); }
    fprintf(stderr,"%s\tg2_scan %.2f\tg2_scan8 %.2f\t(rest of scan %.2f)\n",getenv("NAME")?getenv("NAME"):argv[1],t12,t8,ts-t12-t8);
    BEST(tst,{ unsigned s=trial_sample_capped((unsigned)n),k=TRIAL_CHUNKS,len=s/k; uint8_t *smp=malloc(s);
                for(unsigned c=0;c<k;c++) { unsigned at=(unsigned)((uint64_t)(2*c+1)*n/(2*k))-len/2; if(at+len>n) at=n-len; memcpy(smp+(size_t)c*len,x+at,len); }
                stats(smp,k,len,&st); free(smp); tryw=(uint64_t)st.ed[st.best_lag]*32<=(uint64_t)st.eraw*31; });
    BEST(ta,{ A=(Block){.in=x,.n=(unsigned)a}; trial(&A); });
    BEST(tb,{ B=(Block){.in=x+a,.n=(unsigned)(n-a)}; trial(&B); });
    BEST(tw,{ W=(Block){.in=x,.n=(unsigned)n}; trial(&W); });
    BEST(tg,count=j_enc_split_pre(x,n,B4_PJM_LITE,pre));
    printf("%s\t%zu\tscan %.2f keep=%d\tstats %.2f tryW=%d\tA %.2f (%u/%u)\tB %.2f (%u/%u)\tW %.2f (%u/%u)\tguard %.2f count=%u pre=%d/%d\n",
           nm,n,ts,keep,tst,tryw,ta,A.method,A.lag,tb,B.method,B.lag,tw,W.method,W.lag,tg,count,pre[0].ok,pre[1].ok);
    return 0;
}

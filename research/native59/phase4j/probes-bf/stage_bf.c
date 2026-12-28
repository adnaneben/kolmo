/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-26 (lane BF): copy of probes-v/stage_v.c (lane V, itself lane H's stage_ab.c) with one change: built
 * with -DBF_STAGE_COUNT it sorts through b4_forward_col_counted() (the last sweep counts the column's run heads per PJM
 * segment, K = min(8, max(1, n / 4 MiB)) as pjm_segments()), so that the stage table shows what the counting costs in
 * find_S; without it, b4_forward_col() as stage_v. Development hints only, not timing. Lane V's header follows. */
/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane V): copy of probes-h/stage_ab.c (lane H) with one change: SB_THREADS=T sorts on T threads
 * (default 1); the probe marks of the threaded stages are made by thread 0 after a barrier, so a stage reads as its
 * wall time. Lane H's header follows.
 * CLAUDE 2026-12-17 (lane H): new file, not Codex code. Stage table of one block sort, minimum over repetitions.
 *   stage_ab REPS FILE...
 * Sorts the first min(size, 32 MiB; SB_CAP bytes if set) bytes of every FILE with b4_forward_col() (step =
 * ceil(n/16), as a 32 MiB P4J1 block) REPS times and prints, per recursion level and stage, the smallest time over
 * the repetitions in ns per input byte (sort.c built with -DP4J_SORT_PROBE, see sort_probe.h). The minimum is less
 * sensitive to the load of other processes than one run; still a development hint, not timing (BRIEF rule 4). */
#include "transform.h"
#include "sort_probe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
uint64_t p4j_probe_ns[P_LEVELS][P_STAGES], p4j_probe_last;
int p4j_probe_depth, p4j_probe_small;
static const char *names[P_STAGES]={"alloc","classify","lmsbits","seed","ind_L","ind_S","compact","lengths",
    "naming","reduced","recount","mapback","fseed","find_L","find_S","free","column"};
int main(int argc,char **argv) {
    if(argc<3) return 2;
    int reps=atoi(argv[1]),th=getenv("SB_THREADS")?atoi(getenv("SB_THREADS")):1;
    size_t cap=(size_t)32<<20;
    if(getenv("SB_CAP")) cap=(size_t)atol(getenv("SB_CAP"));
    int32_t *A=malloc(cap*4),R[64];
    uint8_t *x=malloc(cap);
    static double best[P_LEVELS][P_STAGES],tot[P_LEVELS];
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        for(int l=0;l<P_LEVELS;l++) for(int s=0;s<P_STAGES;s++) best[l][s]=1e30;
        double bt=1e30;
        for(int r=0;r<reps;r++) {
            memset(p4j_probe_ns,0,sizeof p4j_probe_ns);
#ifdef BF_STAGE_COUNT
            static uint32_t cnt[8][256]; int ok=0,K=n/(4<<20); K=K<1?1:K>8?8:K;
            if(b4_forward_col_counted(x,A,n,(n+15)/16,R,th,cnt,K,&ok)) return 3;
            if(!ok && th==1) return 4;
#else
            if(b4_forward_col(x,A,n,(n+15)/16,R,th)) return 3;
#endif
            double t=0;
            for(int l=0;l<P_LEVELS;l++) for(int s=0;s<P_STAGES;s++) {
                double v=(double)p4j_probe_ns[l][s]/n; t+=v;
                if(v<best[l][s]) best[l][s]=v;
            }
            if(t<bt) bt=t;
        }
        const char *b=strrchr(argv[f],'/');
        printf("%s n=%d best total %.2f ns/B\n%-6s",b?b+1:argv[f],n,bt,"level");
        for(int s=0;s<P_STAGES;s++) if(s!=P_ALLOC && s!=P_FREE) printf(" %7s",names[s]);
        printf(" %7s\n","sum");
        double all[P_STAGES]={0};
        for(int l=0;l<P_LEVELS-1;l++) {
            double r=0;
            for(int s=0;s<P_STAGES;s++) r+=best[l][s];
            if(r<0.005) continue;
            tot[l]=r;
            printf("L%-5d",l);
            for(int s=0;s<P_STAGES;s++) { all[s]+=best[l][s]; if(s!=P_ALLOC && s!=P_FREE) printf(" %7.2f",best[l][s]); }
            printf(" %7.2f\n",r);
        }
        printf("%-6s","all");
        double r=0;
        for(int s=0;s<P_STAGES;s++) { r+=all[s]; if(s!=P_ALLOC && s!=P_FREE) printf(" %7.2f",all[s]); }
        printf(" %7.2f\n",r);
    }
    return 0;
}

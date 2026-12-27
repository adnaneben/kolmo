/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Lane V's probes-v/stage_v.c (itself lane H's stage_ab.c)
 * with three additions for the sorter ledger (plan/ROUND10.md lane LS, step 0):
 *  - SB_OFF=k: the block starts at byte k of the file (webster's second half without a copy of the file);
 *  - SB_CAP as before (default 32 MiB), but the block is min(cap, size - off) bytes, so a cap of 64 MiB takes the
 *    whole file (webster 41,458,703 bytes);
 *  - SB_COUNTED=1: the block is sorted by b4_forward_col_counted() with K = min(8, max(1, n / 4 MiB)) segments, the
 *    call the PJM presets make in encode_column_j() (frame.c; lane BF's counted last sweep, bf_emit_counted());
 *    default 0: b4_forward_col(), the run coder's call and stage_v's.
 * The rows are stage_v's (minimum over REPS per level and stage, ns per input byte), so probes-il/stage_lv.sh reads
 * them unchanged. The "n=" line also gives the block's offset. Development hints only, not timing (BRIEF rule 4).
 *   stage_ls REPS FILE... */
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
    int counted=getenv("SB_COUNTED")?atoi(getenv("SB_COUNTED")):0;
    size_t cap=(size_t)32<<20;
    long off=getenv("SB_OFF")?atol(getenv("SB_OFF")):0;
    if(getenv("SB_CAP")) cap=(size_t)atol(getenv("SB_CAP"));
    int32_t *A=malloc(cap*4),R[64];
    uint8_t *x=malloc(cap);
    static uint32_t cnt[8][256];
    static double best[P_LEVELS][P_STAGES],tot[P_LEVELS];
    if(!A || !x) return 2;
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        if(off && fseek(fp,off,SEEK_SET)) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        int K=n/(4<<20); if(K<1) K=1; if(K>8) K=8;
        for(int l=0;l<P_LEVELS;l++) for(int s=0;s<P_STAGES;s++) best[l][s]=1e30;
        double bt=1e30;
        for(int r=0;r<reps;r++) {
            memset(p4j_probe_ns,0,sizeof p4j_probe_ns);
            int ok=0;
            if(counted) { if(b4_forward_col_counted(x,A,n,(n+15)/16,R,th,cnt,K,&ok)) return 3; }
            else if(b4_forward_col(x,A,n,(n+15)/16,R,th)) return 3;
            double t=0;
            for(int l=0;l<P_LEVELS;l++) for(int s=0;s<P_STAGES;s++) {
                double v=(double)p4j_probe_ns[l][s]/n; t+=v;
                if(v<best[l][s]) best[l][s]=v;
            }
            if(t<bt) bt=t;
        }
        const char *b=strrchr(argv[f],'/');
        printf("%s n=%d off=%ld counted=%d best total %.2f ns/B\n%-6s",b?b+1:argv[f],n,off,counted,bt,"level");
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

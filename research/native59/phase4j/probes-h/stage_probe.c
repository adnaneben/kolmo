/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17 (lane H): new file, not Codex code. Stage table of the P4J encoder's suffix sort.
 *   stage_probe FILE [POLICY]      (one thread; default policy 7 = P4J1 with the run coder; SP_REPS=k: k encodes)
 * Encodes FILE once with b4_pack() and prints the wall time of each sort stage (sort.c built with -DP4J_SORT_PROBE,
 * see sort_probe.h) per recursion level, in ns per input byte, and the rest of the encoder (prefilter, the mode
 * trial outside its sorts, the column coder, framing) as total minus sort. Build: probes-h/build.sh. */
#include "frame.h"
#include "sort_probe.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
uint64_t p4j_probe_ns[P_LEVELS][P_STAGES], p4j_probe_last;
int p4j_probe_depth, p4j_probe_small;
static const char *names[P_STAGES]={"alloc","classify","lmsbits","seed","ind_L","ind_S","compact","lengths",
    "naming","reduced","recount","mapback","fseed","find_L","find_S","free","column"};
int main(int argc,char **argv) {
    if(argc<2) return 2;
    int policy=argc>2?atoi(argv[2]):B4_P4J;
    FILE *f=fopen(argv[1],"rb"); if(!f) return 2;
    fseek(f,0,SEEK_END); size_t n=(size_t)ftell(f); fseek(f,0,SEEK_SET);
    uint8_t *x=malloc(n),*y=malloc(b4_bound(n));
    if(fread(x,1,n,f)!=n) return 2;
    fclose(f);
    /* SP_REPS=k encodes k times (for a sampling profiler attached to this process); the table is the sum */
    int reps=getenv("SP_REPS")?atoi(getenv("SP_REPS")):1;
    uint64_t t0=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    size_t z=0;
    for(int r=0;r<reps;r++) z=b4_pack(x,n,y,b4_bound(n),policy,1);
    uint64_t total=clock_gettime_nsec_np(CLOCK_UPTIME_RAW)-t0;
    double sum=0,byrow[P_LEVELS]={0},bystage[P_STAGES]={0};
    printf("file %s n=%zu z=%zu policy=%d total %.2f ns/B\n",argv[1],n,z,policy,(double)total/n);
    printf("%-8s","level");
    for(int s=0;s<P_STAGES;s++) printf(" %7s",names[s]);
    printf(" %7s\n","sum");
    for(int l=0;l<P_LEVELS;l++) {
        double r=0;
        for(int s=0;s<P_STAGES;s++) r+=p4j_probe_ns[l][s];
        if(!r) continue;
        printf("%-8s",l==P_SMALL?"trial":(char[]){'L','0'+l,0});
        for(int s=0;s<P_STAGES;s++) { printf(" %7.2f",(double)p4j_probe_ns[l][s]/n); if(l!=P_SMALL) bystage[s]+=p4j_probe_ns[l][s]; }
        printf(" %7.2f\n",r/n);
        byrow[l]=r; sum+=r;
    }
    printf("%-8s","blocks");
    for(int s=0;s<P_STAGES;s++) printf(" %7.2f",bystage[s]/n);
    printf(" %7.2f\n",(sum-byrow[P_SMALL])/n);
    printf("sort(blocks) %.2f  trial-sorts %.2f  rest %.2f  total %.2f ns/B\n",(sum-byrow[P_SMALL])/n,
           byrow[P_SMALL]/n,((double)total-sum)/n,(double)total/n);
    return 0;
}

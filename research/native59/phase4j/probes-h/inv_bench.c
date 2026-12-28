/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17 (lane H): new file, not Codex code. Inverse transform cost against the number of sampled rows.
 *   inv_bench REPS FILE...
 * For the first min(size, 32 MiB; SB_CAP bytes if set) bytes of every FILE: b4_forward_col() with R rows
 * (step = ceil(n/R)) for R = 16 (today's P4J1 frames for large blocks), 32, 64 and 128, then b4_inverse() at one
 * thread REPS times; prints the minimum wall time per byte of the inverse for each R, and checks that the output
 * equals the input. inverse.c walks up to MAX_LANES chains in lockstep (more rows: more independent cache misses
 * in flight). Lane H built it with MAX_LANES = 64 (64 chains in lockstep) and found 16 -> 128 rows worth only
 * 5-10% on 32 MiB blocks, within the noise (lanes/H.md), so inverse.c was left as it is. Link it with
 * sort.c, inverse.c and src/algo/par.c. Development hint, not timing (BRIEF rule 4). */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int main(int argc,char **argv) {
    if(argc<3) return 2;
    int reps=atoi(argv[1]);
    size_t cap=(size_t)32<<20;
    if(getenv("SB_CAP")) cap=(size_t)atol(getenv("SB_CAP"));
    int32_t *a=malloc((cap+1)*4),rows[128];  /* b4_inverse() uses n+1 map entries */
    uint8_t *x=malloc(cap),*col=malloc(cap),*y=malloc(cap);
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        const char *b=strrchr(argv[f],'/');
        printf("%-30s n=%9d",b?b+1:argv[f],n);
        int Rs[4]={16,32,64,128};
        for(int k=0;k<4;k++) {
            int step=(n+Rs[k]-1)/Rs[k];
            if(b4_forward_col(x,a,n,step,rows,1)) return 3;
            memcpy(col,a,(size_t)n);
            double best=1e30;
            for(int r=0;r<reps;r++) {
                uint64_t t0=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
                if(b4_inverse(col,y,a,n,step,rows,1)) { printf(" INVERSE FAILED\n"); return 1; }
                double t=(double)(clock_gettime_nsec_np(CLOCK_UPTIME_RAW)-t0)/n;
                if(memcmp(x,y,(size_t)n)) { printf(" WRONG OUTPUT\n"); return 1; }
                if(t<best) best=t;
            }
            printf("  R=%d %.2f",Rs[k],best);
        }
        printf(" ns/B\n");
    }
    return 0;
}

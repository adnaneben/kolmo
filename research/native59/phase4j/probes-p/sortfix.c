/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane P): new file, not Codex code. Measurement probe only (not built by build.sh).
 * Cost of one call of the suffix sorter (sort.c b4_forward_col(), one thread) on the first m bytes of a file, for m
 * from 4 KiB to 1 MiB: best of 20 calls, in ns per call and per byte, to see the sorter's fixed cost per call
 * (relevant to the 16 KB panel files, whose exact trial sorts two or three times). Fresh buffers per call, as the
 * frame allocates them. usage: sortfix FILE */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int main(int argc,char **argv) {
    FILE *fp=fopen(argv[1],"rb");
    if(!fp) return 1;
    static uint8_t x[1<<20];
    size_t n=fread(x,1,sizeof x,fp);
    fclose(fp);
    for(size_t m=4096;m<=n;m*=2) {
        uint64_t best=UINT64_MAX;
        for(int r=0;r<20;r++) {
            int32_t *a=malloc(4*m+64),rows[16];
            uint64_t t=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            if(b4_forward_col(x,a,(int)m,(int)m,rows,1)) return 1;
            t=clock_gettime_nsec_np(CLOCK_UPTIME_RAW)-t;
            if(t<best) best=t;
            free(a);
        }
        printf("m %8zu  %9.1f us  %6.2f ns/B\n",m,best/1000.0,(double)best/m);
    }
    return 0;
}

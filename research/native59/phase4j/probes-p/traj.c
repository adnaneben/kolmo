/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane P): new file, not Codex code. Measurement probe only (not built by build.sh).
 * Prints the copy prefilter's trajectory on whole files (one block, as the P4J encoder codes every panel file
 * of at most 64 MiB): the output/input ratio (in 1/1000) at i = k*n/16, k = 1..16, until the run gives up, and
 * how it ended (fin = finished, its output size; c7 = gave up at the 7/8 cap; b3 = gave up at lane B's n/8 test
 * when the block is at least 256 KiB). Uses copy.h's reduce_step() unchanged (pause points only).
 * cc -O2 -I.. traj.c -o traj; ./traj FILE... */
#include "copy.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv) {
    for(int f=1;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb");
        if(!fp) return 1;
        fseek(fp,0,SEEK_END); long n=ftell(fp); fseek(fp,0,SEEK_SET);
        uint8_t *x=malloc((size_t)n+1),*z=malloc((size_t)n+1);
        uint32_t *dict=calloc(DICT,4);
        if(fread(x,1,(size_t)n,fp)!=(size_t)n) return 1;
        fclose(fp);
        const char *base=argv[f];
        for(const char *p=argv[f];*p;p++) if(*p=='/') base=p+1;
        printf("%-36.36s %10ld",base,n);
        if(n<1024) { printf(" small\n"); continue; }
        unsigned check=n>=(1<<18)?(unsigned)n/8:UINT32_MAX;
        ReduceAt at={.check=check};
        int st=0;
        for(int k=1;k<=16;k++) {
            unsigned pause=k<16?(unsigned)((uint64_t)n*k/16):UINT32_MAX;
            st=reduce_step(&at,x,(unsigned)n,z,dict,(unsigned)n*7/8-4,pause);
            if(st<0) break;
            if(k<16) printf(" %4u",(unsigned)((uint64_t)at.used*1000/at.i));
        }
        if(st==1) printf("  fin %u (%.3f)%s\n",at.used,(double)at.used/n,at.used+4<=n*7/8?" TAKE":"");
        else printf("  gave-up at i=%u (%.3f of n) %s\n",at.i,(double)at.i/n,at.used>(unsigned)n*7/8-4?"c7":"b3");
        free(x); free(z); free(dict);
    }
    return 0;
}

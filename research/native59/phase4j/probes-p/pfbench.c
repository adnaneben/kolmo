/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane P): new file, not Codex code. Measurement probe only (not built by build.sh).
 * Times the encoder's copy prefilter (copy.h reduce_until(), as encode_column_j() calls it for a P4J block of the
 * whole file: cap n*7/8-4, check n/8 from 256 KiB) on whole files, best of REPS runs, and prints a checksum of
 * its output, so that two builds against two copy.h files (-I) can be compared for identical output and speed.
 * cc -O3 -mcpu=native -I DIR_WITH_COPY_H pfbench.c -o pfbench; ./pfbench REPS FILE... */
#include "copy.h"
#include <stdio.h>
#include <time.h>
int main(int argc,char **argv) {
    int reps=atoi(argv[1]);
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb");
        if(!fp) return 1;
        fseek(fp,0,SEEK_END); long n=ftell(fp); fseek(fp,0,SEEK_SET);
        uint8_t *x=malloc((size_t)n+1),*z=malloc((size_t)n+1);
        uint32_t *dict=malloc(DICT*4);
        if(fread(x,1,(size_t)n,fp)!=(size_t)n) return 1;
        fclose(fp);
        const char *base=argv[f];
        for(const char *p=argv[f];*p;p++) if(*p=='/') base=p+1;
        uint64_t best=UINT64_MAX; unsigned r=0;
        for(int k=0;k<reps;k++) {
            memset(dict,0,DICT*4);
            memset(z,0,(size_t)n);
            uint64_t t=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            r=reduce_until(x,(unsigned)n,z,dict,(unsigned)n*7/8-4,n>=(1<<18)?(unsigned)n/8:UINT32_MAX);
            t=clock_gettime_nsec_np(CLOCK_UPTIME_RAW)-t;
            if(t<best) best=t;
        }
        uint64_t h=1469598103934665603ull;
        for(unsigned i=0;i<r;i++) h=(h^z[i])*1099511628211ull;
        printf("%-36.36s %10ld out %10u hash %016llx  %.3f ns/B\n",base,n,r,(unsigned long long)h,(double)best/n);
        free(x); free(z); free(dict);
    }
    return 0;
}

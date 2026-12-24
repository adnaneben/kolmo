/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane W): new file, measurement only (a development proxy, not timing). Times copy.h's
 * reduce_until() (with the frame's trial arguments: cap n*7/8-4, check n/8 from 256 KiB) and expand() on whole files,
 * best of REPS runs, in nanoseconds and cycles per input byte (at the given GHz). Built once against each copy.h to
 * compare (cc -O3 -mcpu=native -I<dir with copy.h> pftime.c). Prints the output length, so two builds can be checked
 * for the same result.   Usage: pftime REPS GHZ FILE... */
#include "copy.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
static uint32_t dict[DICT];
int main(int argc,char **argv) {
    int reps=atoi(argv[1]);
    double ghz=atof(argv[2]);
    for(int f=3;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb");
        if(!fp) { perror(argv[f]); return 1; }
        fseek(fp,0,SEEK_END); long len=ftell(fp); fseek(fp,0,SEEK_SET);
        unsigned n=(unsigned)(len>(64l<<20)?(64l<<20):len);
        uint8_t *x=malloc(n),*z=malloc(n+16),*o=malloc(n);
        if(fread(x,1,n,fp)!=n) return 1;
        fclose(fp);
        unsigned out=0;
        uint64_t best=UINT64_MAX,bestd=UINT64_MAX;
        for(int r=0;r<reps;r++) {
            memset(dict,0,sizeof dict);
            uint64_t t0=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            out=reduce_until(x,n,z,dict,n*7/8-4,n>=(256u<<10)?n/8:UINT32_MAX);
            uint64_t t1=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            if(t1-t0<best) best=t1-t0;
            if(out) {
                memset(dict,0,sizeof dict);
                t0=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
                int rc=expand(z,out,o,n,dict);
                t1=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
                if(rc || memcmp(o,x,n)) { printf("EXPAND FAILED %s\n",argv[f]); return 2; }
                if(t1-t0<bestd) bestd=t1-t0;
            }
        }
        const char *b=strrchr(argv[f],'/');
        printf("%-34s n %9u out %9u  reduce %8.3f ms %6.2f c/B  expand %8.3f ms %6.2f c/B\n",b?b+1:argv[f],n,out,
               best/1e6,best*ghz/n,out?bestd/1e6:0.0,out?bestd*ghz/n:0.0);
        free(x); free(z); free(o);
    }
    return 0;
}

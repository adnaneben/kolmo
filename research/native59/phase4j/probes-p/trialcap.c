/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane P): new file, not Codex code. Measurement probe only (not built by build.sh).
 * The sampled trial (frame.c trial()) of whole files (one block, as P4J codes every panel file up to 64 MiB) with
 * the sample capped at CAP bytes (s = min(trial_sample(n), CAP)): the chosen mode and lag, the flat flag, and the
 * cycles the trial took. Built against a copy of frame.c in which trial_sample() reads the global probe_cap
 * (see probes-p/README in lanes/P.md). usage: trialcap CAP FILE... (CAP 0 = no cap) */
#include <stdio.h>
#include <time.h>
unsigned probe_cap;
#include "frame_cap.c"
int main(int argc,char **argv) {
    probe_cap=(unsigned)strtoul(argv[1],0,0);
    static const char *mn[]={"RAW","COLUMN","DIRECT_RUN","STATIC","DIFFERENCE","COPIED","COPIED_COLUMN","DELTA","MEAN"};
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb");
        if(!fp) return 1;
        fseek(fp,0,SEEK_END); long n=ftell(fp); fseek(fp,0,SEEK_SET);
        if(n<=TRIAL_EXACT || n>(1l<<26)) { fclose(fp); continue; }
        uint8_t *x=malloc((size_t)n);
        if(fread(x,1,(size_t)n,fp)!=(size_t)n) return 1;
        fclose(fp);
        const char *base=argv[f];
        for(const char *p=argv[f];*p;p++) if(*p=='/') base=p+1;
        Block b={.in=x,.n=(unsigned)n,.trial=1,.j=1};
        uint64_t t=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        trial_body(&b);
        t=clock_gettime_nsec_np(CLOCK_UPTIME_RAW)-t;
        printf("%-40.40s %9ld s %7u %s lag %u flat %d  %.2f ns/B\n",base,n,trial_sample((unsigned)n),mn[b.method],b.lag,b.flat,
               (double)t/n);
        free(x);
    }
    return 0;
}

/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane B). Research probe, not part of the codec.
 * trial_probe: what does frame.c's trial() pick for each 4 MiB block of a file, and what does the trial cost?
 *   trial_probe FILE...   one line per block: file index n method lag flat instructions/byte-of-block
 * (instructions from macOS proc_pid_rusage, a development proxy). */
#include "frame.c"
#include <stdio.h>
#include <libproc.h>
#include <unistd.h>

static uint64_t instr(void) {
    struct rusage_info_v4 ri;
    if(proc_pid_rusage(getpid(),RUSAGE_INFO_V4,(rusage_info_t *)&ri)) return 0;
    return ri.ri_instructions;
}
int main(int argc,char **argv) {
    static const char *names[]={"RAW","COLUMN","DIRECT_RUN","STATIC","DIFFERENCE","COPIED","COPIED_COLUMN","DELTA","MEAN"};
    for(int a=1;a<argc;a++) {
        FILE *f=fopen(argv[a],"rb");
        if(!f) { perror(argv[a]); return 1; }
        fseek(f,0,SEEK_END); long len=ftell(f); fseek(f,0,SEEK_SET);
        uint8_t *x=malloc(len?len:1);
        if(fread(x,1,len,f)!=(size_t)len) return 1;
        fclose(f);
        const char *base=strrchr(argv[a],'/'); base=base?base+1:argv[a];
        for(unsigned at=0,i=0;at<(unsigned)len;at+=LARGE,i++) {
            Block b={.in=x+at,.n=(unsigned)len-at<LARGE?(unsigned)len-at:LARGE,.trial=1,.auto_mode=3};
            uint64_t t0=instr();
            /* CLAUDE 2026-12-17: blocks of at most TRIAL_EXACT bytes are chosen by exact_trial() (it codes the
             * block); the sampled trial() is for larger blocks only */
            uint8_t *out=malloc(b.n?b.n:1);
            b.out=out;
            if(b.n<=TRIAL_EXACT) exact_trial(&b); else trial(&b);
            free(out);
            uint64_t t1=instr();
            printf("%-34.34s %2u %8u %-10s lag=%-2u flat=%d failed=%d trial=%.1f i/B\n",base,i,b.n,names[b.method],b.lag,b.flat,b.failed,(double)(t1-t0)/b.n);
        }
        free(x);
    }
    return 0;
}

/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane R6FIX): new file, a probe, not codec code. Prints the sampled trial's mode (trial_body())
 * for a whole 32-64 MiB input and for each of its two halves, and lane G2's guard statistics.
 *   modes FILE...   build: sh probes-r6fix/build_probe.sh probes-r6fix/modes.c OUT */
#include "../frame.c"
#include <stdio.h>
static void tr1(const uint8_t *x,size_t n,unsigned *m,unsigned *l) {
    Block b; memset(&b,0,sizeof b); b.in=x; b.n=(unsigned)n; b.j=1; b.trial=1;
    trial_body(&b); *m=b.method; *l=b.lag;
}
int main(int argc,char **argv) {
    for(int a=1;a<argc;a++) {
        FILE *fp=fopen(argv[a],"rb"); if(!fp) return 2;
        fseek(fp,0,SEEK_END); size_t n=(size_t)ftell(fp); fseek(fp,0,SEEK_SET);
        uint8_t *x=malloc(n); if(fread(x,1,n,fp)!=n) return 2;
        fclose(fp);
        unsigned mw,lw,ma,la,mb,lb; size_t h=(n+1)/2;
        tr1(x,n,&mw,&lw); tr1(x,h,&ma,&la); tr1(x+h,n-h,&mb,&lb);
        G2Stat st; int keep=lite_keep_one_stat(x,n,&st);
        const char *nm=strrchr(argv[a],'/'); nm=nm?nm+1:argv[a];
        printf("%s %zu whole %u/%u A %u/%u B %u/%u keep %d est %.4f\n",nm,n,mw,lw,ma,la,mb,lb,keep,
               (double)st.two/(double)st.one-1);
        free(x);
    }
    return 0;
}

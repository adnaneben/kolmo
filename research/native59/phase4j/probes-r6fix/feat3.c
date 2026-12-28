/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane R6FIX): new file, a probe, not codec code. Candidate signals for lite's split guard,
 * version 3, for one input per line (analysis in Python, probes-r6fix/fit3.py). Includes frame.c whole (built with
 * -DP4J_G2_PROBE by build_probe.sh) and prints, tab-separated:
 *   name n laneL g2keep one two o64[16] wm wl am al bm bl  nf64 nf32 nfany nown no64h1 uone utwo  fsrc_ms
 * laneL: lane L's count (j_enc_split for mix); g2keep: lane G2's answer; one/two: G2's cost sums; o64: G2's per-bin
 * counts of OWN >= 64; (wm, wl), (am, al), (bm, bl): the sampled trial's mode and lag for the whole input and for each
 * half (trial_body(), what encode() would choose); nf64/nf32: second-half probe positions with a FIRST repeat of
 * >= 64 / >= 32 bytes and no OWN repeat of more than 16; nfany: second-half positions where FIRST > OWN (FIRST > 16);
 * nown: second-half positions with OWN > 16; no64h1: first-half positions with OWN >= 64; uone/utwo: G2's two sums
 * with every literal costing 1 (no H0 weight). */
#include "../frame.c"
#include <stdio.h>
#include <time.h>
static void tr1(const uint8_t *x,size_t n,unsigned *m,unsigned *l) {
    Block b; memset(&b,0,sizeof b); b.in=x; b.n=(unsigned)n; b.j=1; b.trial=1;
    trial_body(&b); *m=b.method; *l=b.lag;
}
static double ms_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
int main(int argc,char **argv) {
    for(int a=1;a<argc;a++) {
        FILE *fp=fopen(argv[a],"rb"); if(!fp) { perror(argv[a]); return 2; }
        fseek(fp,0,SEEK_END); size_t n=(size_t)ftell(fp); fseek(fp,0,SEEK_SET);
        uint8_t *x=malloc(n?n:1); if(!x || fread(x,1,n,fp)!=n) return 2;
        fclose(fp);
        const char *nm=argc>2?argv[a]:(getenv("NAME")?getenv("NAME"):argv[a]);
        if(n<=J_BIG || n>J_ONE) { printf("%s\t%zu\toutside\n",nm,n); free(x); continue; }
        unsigned lanel=j_enc_split(x,n,B4_PJM_MIX);
        G2Mem *m=calloc(1,sizeof *m);
        G2Stat st; int keep=g2_keep(m,x,n,&st);
        size_t h=n/2;
        unsigned long nf64=0,nf32=0,nfany=0,nown=0,no64h1=0;
        uint64_t uone=0,utwo=0;
        uint32_t cost[256];
        for(unsigned l=0;l<256;l++) cost[l]=l<=16?65536:(65536u*256u)/(l*l);
        for(unsigned k=0;k<G2_K;k++) {
            int second=m->pos[k]>=h;
            for(unsigned w=0;w<G2_W;w++) {
                unsigned o=m->own[k*G2_W+w],f=m->fst[k*G2_W+w];
                utwo+=cost[o]; uone+=second && f>o?cost[f]:cost[o];
                if(!second) { no64h1+=o>=64; continue; }
                nf64+=f>=64 && o<=16; nf32+=f>=32 && o<=16; nfany+=f>16 && f>o; nown+=o>16;
            }
        }
        free(m);
        double t0=ms_now();
        unsigned wm,wl,am,al,bm,bl;
        tr1(x,n,&wm,&wl); tr1(x,h,&am,&al); tr1(x+h,n-h,&bm,&bl);
        double t1=ms_now();
        printf("%s\t%zu\t%u\t%d\t%llu\t%llu",nm,n,lanel,keep,(unsigned long long)st.one,(unsigned long long)st.two);
        for(unsigned b=0;b<16;b++) printf("\t%u",st.o64[b]);
        printf("\t%u\t%u\t%u\t%u\t%u\t%u\t%lu\t%lu\t%lu\t%lu\t%lu\t%llu\t%llu\t%.1f\n",wm,wl,am,al,bm,bl,nf64,nf32,nfany,
               nown,no64h1,(unsigned long long)uone,(unsigned long long)utwo,t1-t0);
        fflush(stdout);
        free(x);
    }
    return 0;
}

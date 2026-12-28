/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane B). Research probe, not part of the codec.
 * split_probe: can one 4 MiB suffix sort tell whether four 1 MiB blocks would code smaller?
 * For each 4 MiB block: the column of the block (exact) and, for each 1 MiB quarter, the "filtered column": the
 * quarter's suffixes in the order of the 4 MiB sort (exact except for suffixes whose comparison reaches the
 * quarter's end). Prints coded sizes (run coder) and run counts of both, to compare with mode_oracle's exact
 * 1 MiB column sizes.
 *   split_probe FILE
 * file index n col4 runs4 colq_sum runsq_sum   (colq_sum, runsq_sum: sums over the quarters)
 */
#include "frame.c"
#include <stdio.h>

static unsigned count_runs(const uint8_t *c,unsigned n) {
    unsigned r=n?1:0;
    for(unsigned i=1;i<n;i++) r+=c[i]!=c[i-1];
    return r;
}
int main(int argc,char **argv) {
    if(argc<2) return 2;
    FILE *f=fopen(argv[1],"rb");
    if(!f) { perror(argv[1]); return 1; }
    fseek(f,0,SEEK_END); long len=ftell(f); fseek(f,0,SEEK_SET);
    uint8_t *x=malloc(len?len:1);
    if(fread(x,1,len,f)!=(size_t)len) return 1;
    fclose(f);
    const char *base=strrchr(argv[1],'/'); base=base?base+1:argv[1];
    int32_t *sa=malloc(4*(size_t)LARGE+4);
    uint8_t *col=malloc(LARGE),*dst=malloc(LARGE),*qc[4];
    for(int q=0;q<4;q++) qc[q]=malloc(SMALL);
    for(unsigned at=0,i=0;at<(unsigned)len;at+=LARGE,i++) {
        unsigned n=(unsigned)len-at<LARGE?(unsigned)len-at:LARGE;
        const uint8_t *b=x+at;
        if(n<64) continue;
        if(b4_sa(b,sa,(int)n,1)) return 1;
        unsigned j=1,fill[4];
        col[0]=b[n-1];
        unsigned nq=(n+SMALL-1)/SMALL;
        for(unsigned q=0;q<nq;q++) { unsigned e=q*SMALL+SMALL<n?q*SMALL+SMALL:n; qc[q][0]=b[e-1]; fill[q]=1; }
        for(unsigned k=0;k<n;k++) {
            unsigned p=(unsigned)sa[k];
            if(p) col[j++]=b[p-1];
            unsigned q=p/SMALL;
            if(p%SMALL) qc[q][fill[q]++]=b[p-1];
        }
        unsigned c4=(unsigned)runs_fast(col,NULL,n,dst,NULL,n),r4=count_runs(col,n),cq=0,rq=0;
        for(unsigned q=0;q<nq;q++) {
            unsigned z=(unsigned)runs_fast(qc[q],NULL,fill[q],dst,NULL,fill[q]);
            cq+=z?z:fill[q]; rq+=count_runs(qc[q],fill[q]);
        }
        /* sampled estimate: SEGS segments of the SA order, n/(SEGS*FRAC) rows each; both arms coded as 4 streams */
        unsigned segs=getenv("SEGS")?(unsigned)atoi(getenv("SEGS")):8,frac=getenv("FRAC")?(unsigned)atoi(getenv("FRAC")):16;
        unsigned seg=n/(segs*frac),e4=0,e1=0,tot=0;
        if(nq==4 && seg>=64) {
            unsigned qf[4]={0,0,0,0};
            for(unsigned s=0;s<segs;s++) {
                unsigned r0=(unsigned)((uint64_t)(2*s+1)*n/(2*segs))-seg/2;
                for(unsigned k=r0;k<r0+seg;k++) {
                    unsigned p=(unsigned)sa[k];
                    uint8_t c=p?b[p-1]:b[n-1];
                    col[tot++]=c;
                    unsigned q=p/SMALL;
                    qc[q][qf[q]++]=c;
                }
            }
            for(unsigned q=0;q<4;q++) {
                unsigned piece=tot/4,z=(unsigned)runs_fast(col+q*piece,NULL,piece,dst,NULL,piece);
                e4+=z?z:piece;
                if(qf[q]) { z=(unsigned)runs_fast(qc[q],NULL,qf[q],dst,NULL,qf[q]); e1+=z?z:qf[q]; }
            }
        }
        printf("%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\n",base,i,n,c4?c4:n,r4,cq,rq,e4,e1);
        fflush(stdout);
    }
    return 0;
}

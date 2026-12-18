/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane B, "choose the block mode by trial").
 * mode_oracle: for every block of a file, at 1 MiB and 4 MiB blocks, the EXACT payload size of every block mode
 * P4B1's frame can express, coded with phase4j's own stages (the same functions frame.c calls), plus the
 * instructions each stage retired (macOS proc_pid_rusage; development proxy). It is a research tool: it is how
 * the trial in frame.c (trial(), exact_trial()) was designed and checked; it is not part of the codec.
 *
 *   mode_oracle FILE [BLOCK]     BLOCK = 1 or 4 (MiB), default both
 * One TSV line per block:
 *   file block index n choose4 lag4 column copied_m copied_column dir static delta mean diff1 diff2 .. diff32
 *   i_column i_reduce i_krans
 * Sizes are payload bytes as frame.c would write them (before the RAW fallback), 0 = mode not possible
 * (COPIED_COLUMN only when the reduced block passes the 7/8 test). choose4 is Codex's choose() at policy 4.
 */
#include "frame.c"
#include <stdio.h>
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>

static uint64_t instr(void) {
    struct rusage_info_v4 ri;
    if(proc_pid_rusage(getpid(),RUSAGE_INFO_V4,(rusage_info_t *)&ri)) return 0;
    return ri.ri_instructions;
}
/* BWT column + run coder size of x[0..m) */
static unsigned bwt_size(const uint8_t *x,unsigned m,uint8_t *u,int32_t *order,uint8_t *dst) {
    int32_t primary=0;
    if(b4_forward(x,u,order,(int)m,LARGE,&primary,1)) return 0;
    return (unsigned)runs_fast(u,NULL,m,dst,NULL,m);
}
static unsigned krans_size(const uint8_t *s,unsigned n,uint8_t *scratch,size_t bound) {
    size_t w=kolmo_krans_compress(s,n,scratch,bound);
    return w<n?(unsigned)w:0;
}
int main(int argc,char **argv) {
    if(argc<2) { fprintf(stderr,"usage: mode_oracle FILE [1|4]\n"); return 2; }
    FILE *f=fopen(argv[1],"rb");
    if(!f) { perror(argv[1]); return 1; }
    fseek(f,0,SEEK_END); long len=ftell(f); fseek(f,0,SEEK_SET);
    uint8_t *x=malloc(len?len:1);
    if(fread(x,1,len,f)!=(size_t)len) return 1;
    fclose(f);
    const char *base=strrchr(argv[1],'/'); base=base?base+1:argv[1];
    int sizes[2]={1,4},ns=2;
    if(argc>2) { sizes[0]=atoi(argv[2]); ns=1; }
    uint8_t *u=malloc(LARGE),*v=malloc(LARGE),*dst=malloc(LARGE),*red=malloc(LARGE);
    int32_t *order=malloc(4*(size_t)LARGE+4);
    size_t bound=kolmo_krans_bound(LARGE);
    uint8_t *scratch=malloc(bound);
    uint32_t *dict=malloc(DICT*sizeof *dict);
    for(int s=0;s<ns;s++) {
        unsigned block=sizes[s]==1?SMALL:LARGE;
        for(unsigned at=0,i=0;at<(unsigned)len;at+=block,i++) {
            unsigned n=(unsigned)len-at<block?(unsigned)len-at:block;
            const uint8_t *b=x+at;
            unsigned lag4=0,c4=choose(b,n,&lag4,3);
            uint64_t t0=instr();
            unsigned col=n>=1?bwt_size(b,n,u,order,dst):0;
            uint64_t t1=instr();
            memset(dict,0,DICT*sizeof *dict);
            unsigned m=n>=1024?reduce(b,n,red,dict,n):0;
            uint64_t t2=instr();
            unsigned cc=0;
            if(m && m+4<=n*7/8) { cc=bwt_size(red,m,u,order,dst); if(cc) cc+=4; }
            unsigned dir=(unsigned)runs_fast(b,NULL,n,dst,NULL,n);
            uint64_t t3=instr();
            unsigned st=krans_size(b,n,scratch,bound);
            uint64_t t4=instr();
            v[0]=b[0];
            for(unsigned k=1;k<n;k++) v[k]=(uint8_t)(b[k]-b[k-1]);
            unsigned de=krans_size(v,n,scratch,bound);
            for(unsigned k=0;k<n;k++) v[k]=(uint8_t)(b[k]-(k<3?0:avg(b+k)));
            unsigned me=krans_size(v,n,scratch,bound);
            unsigned diff[6];
            for(int j=0;j<6;j++) {
                unsigned lag=1u<<j,k=0;
                for(unsigned lane=0;lane<lag;lane++)
                    for(unsigned q=lane;q<n;q+=lag) v[k++]=(uint8_t)(b[q]-(q>=lag?b[q-lag]:0));
                diff[j]=bwt_size(v,n,u,order,dst);
            }
            printf("%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u",base,block>>20,i,n,c4,lag4,col,m,cc,dir,st,de,me);
            for(int j=0;j<6;j++) printf("\t%u",diff[j]);
            printf("\t%llu\t%llu\t%llu\n",(unsigned long long)(t1-t0),(unsigned long long)(t2-t1),(unsigned long long)(t4-t3));
            fflush(stdout);
        }
    }
    return 0;
}

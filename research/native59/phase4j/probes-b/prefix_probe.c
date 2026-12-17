/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane B). Research probe, not part of the codec.
 * prefix_probe: is the long-copy prefilter worth it? A fair trial on the block's first P bytes: the column cost of
 * x[0..P) against the column cost of reduce()'s output for the same P input bytes. Both arms see exactly the same
 * data (reduce's matches only point backwards, so its output for the prefix depends on the prefix only).
 *   prefix_probe P FILE...      one line per 4 MiB block whose reduce() passes the 7/8 test:
 *   file index n P col_P cpc_P      (cpc_P includes the 4-byte length word COPIED_COLUMN stores)
 */
#include "frame.c"
#include <stdio.h>

static unsigned bwt_size(const uint8_t *x,unsigned m,uint8_t *u,int32_t *order,uint8_t *dst) {
    int32_t primary=0;
    if(!m) return 0;
    if(b4_forward(x,u,order,(int)m,LARGE,&primary,1)) return 0;
    unsigned z=(unsigned)runs_fast(u,NULL,m,dst,NULL,m);
    return z?z:m;
}
int main(int argc,char **argv) {
    if(argc<3) return 2;
    unsigned PL=(unsigned)atoi(argv[1]);
    uint8_t *u=malloc(LARGE),*dst=malloc(LARGE),*red=malloc(LARGE);
    int32_t *order=malloc(4*(size_t)LARGE+4);
    uint32_t *dict=malloc(DICT*sizeof *dict);
    for(int a=2;a<argc;a++) {
        FILE *f=fopen(argv[a],"rb");
        if(!f) { perror(argv[a]); return 1; }
        fseek(f,0,SEEK_END); long len=ftell(f); fseek(f,0,SEEK_SET);
        uint8_t *x=malloc(len?len:1);
        if(fread(x,1,len,f)!=(size_t)len) return 1;
        fclose(f);
        const char *base=strrchr(argv[a],'/'); base=base?base+1:argv[a];
        for(unsigned at=0,i=0;at<(unsigned)len;at+=LARGE,i++) {
            unsigned n=(unsigned)len-at<LARGE?(unsigned)len-at:LARGE;
            const uint8_t *b=x+at;
            if(n<1024) continue;
            memset(dict,0,DICT*sizeof *dict);
            unsigned m=reduce(b,n,red,dict,n);
            if(!m || m+4>n*7/8) continue;
            unsigned P=PL<n?PL:n;
            memset(dict,0,DICT*sizeof *dict);
            /* reduce of the prefix alone = the full reduce's output up to the token that covers P (matches end
             * inside the prefix here, since the input stops at P) */
            unsigned mp=reduce(b,P,red,dict,P);
            unsigned cp=bwt_size(b,P,u,order,dst),cc=mp?bwt_size(red,mp,u,order,dst)+4:P;
            printf("%s\t%u\t%u\t%u\t%u\t%u\n",base,i,n,P,cp,cc);
            fflush(stdout);
        }
        free(x);
    }
    return 0;
}

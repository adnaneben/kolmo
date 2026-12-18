/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane P): new file, not Codex code. Measurement probe only (not built by build.sh).
 * Lane B's copy trial B2 (frame.c copy_pays()) on whole files of 1 KiB to 1 MiB, for P = 32, 64 and 128 KiB: the
 * run-coded column of x[0..P) (cp) and of the prefilter's output for the same P bytes (cc), and the verdict
 * cc + cc/64 + 4 <= cp. Includes frame.c to reach its static helpers (reduce(), column_cost()).
 * cc -O3 -mcpu=native -I.. -I../../../../src b2probe.c ../sort.c ../inverse.c ../model/pjm.c ../../../../src/algo/krans.c
 *    ../../../../src/algo/par.c -o b2probe; ./b2probe FILE... */
#include "../frame.c"
#include <stdio.h>
int main(int argc,char **argv) {
    for(int f=1;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb");
        if(!fp) return 1;
        fseek(fp,0,SEEK_END); long n=ftell(fp); fseek(fp,0,SEEK_SET);
        if(n<1024 || n>(1<<20)) { fclose(fp); continue; }
        uint8_t *x=malloc((size_t)n);
        if(fread(x,1,(size_t)n,fp)!=(size_t)n) return 1;
        fclose(fp);
        const char *base=argv[f];
        for(const char *p=argv[f];*p;p++) if(*p=='/') base=p+1;
        printf("%-40.40s %8ld",base,n);
        unsigned Ps[3]={1u<<15,1u<<16,1u<<17};
        for(int k=0;k<3;k++) {
            unsigned P=(unsigned)n<Ps[k]?(unsigned)n:Ps[k];
            uint32_t *dict=calloc(DICT,4);
            uint8_t *red=malloc(P),*dst=malloc(P),*col=malloc(P);
            int32_t *order=malloc(4*(size_t)P+4);
            unsigned mp=reduce(x,P,red,dict,P);
            unsigned cp=column_cost(x,P,order,col,dst),cc=mp?column_cost(red,mp,order,col,dst):0;
            printf("   P%3uK cp %7u cc %7u %s",P>>10,cp,cc,!mp?"nored":(uint64_t)cc+cc/64+4<=cp?"COPY":"no");
            free(dict); free(red); free(dst); free(col); free(order);
        }
        printf("\n");
        free(x);
    }
    return 0;
}

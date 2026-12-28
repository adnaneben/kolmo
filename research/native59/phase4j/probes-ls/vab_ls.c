/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Same-output check of a probe sort.c (lspatch.py switches) against
 * the base sorter (claude/p4j-r9's sort.c, entry points renamed v0_*), for BOTH column entry points the encoder uses:
 * b4_forward_col() (run coder) and b4_forward_col_counted() (PJM presets; lane BF's counted last sweep), steps 1, 7 and
 * ceil(n/16), K = min(8, max(1, n / 4 MiB)) and K = 1..8 on generated inputs. Column bytes, rows, counted flag and the
 * per-segment run-head counts must be equal.
 *   vab_ls T FILE...   (each file's first min(size, SB_CAP = 64 MiB) bytes and two slices; then generated inputs)
 * Prints "VABLS PASS checks" or the first difference (exit 1). Development check of a timing probe, not a proof. */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int v0_b4_forward_col(const uint8_t *, int32_t *, int, int, int32_t *, int);
int v0_b4_forward_col_counted(const uint8_t *, int32_t *, int, int, int32_t *, int, uint32_t (*)[256], int, int *);
static int32_t *A,*B,*RA,*RB;
static uint32_t CA[8][256],CB[8][256];
static long checks;
static uint64_t rng=88172645463325252ull;
static uint64_t next(void) { rng^=rng<<13; rng^=rng>>7; rng^=rng<<17; return rng; }
static void one(const uint8_t *x,int n,int T,int K,const char *what) {
    int steps[3]={1,7,(n+15)/16};
    for(int k=0;k<3;k++) {
        int st=steps[k]<1?1:steps[k];
        if(n/st>(1<<20)) continue;
        int cnt=1+(n>0?(n-1)/st:0);
        memset(RA,0,(size_t)cnt*4); memset(RB,0,(size_t)cnt*4);
        int ra=b4_forward_col(x,A,n,st,RA,T),rb=v0_b4_forward_col(x,B,n,st,RB,1);
        if(ra!=rb || memcmp(A,B,(size_t)n) || memcmp(RA,RB,(size_t)cnt*4)) {
            printf("DIFFERENT COLUMN %s n=%d T=%d step=%d\n",what,n,T,st); exit(1);
        }
        checks++;
        memset(RA,0,(size_t)cnt*4); memset(RB,0,(size_t)cnt*4);
        memset(CA,0,sizeof CA); memset(CB,0,sizeof CB);
        int oa=0,ob=0;
        ra=b4_forward_col_counted(x,A,n,st,RA,T,CA,K,&oa); rb=v0_b4_forward_col_counted(x,B,n,st,RB,1,CB,K,&ob);
        if(ra!=rb || oa!=ob || memcmp(A,B,(size_t)n) || memcmp(RA,RB,(size_t)cnt*4) || (oa && memcmp(CA,CB,(size_t)K*sizeof CA[0]))) {
            printf("DIFFERENT COUNTED %s n=%d T=%d step=%d K=%d counted %d/%d\n",what,n,T,st,K,oa,ob); exit(1);
        }
        checks++;
    }
}
static void gen(uint8_t *x,int n,int kind) {
    switch(kind) {
        case 0: for(int i=0;i<n;i++) x[i]=(uint8_t)('a'+(__builtin_popcount((unsigned)i)&1)); break;
        case 1: for(int i=0;i<n;i++) { uint64_t r=next(); x[i]=(uint8_t)(i&&(r&63)?x[i-1]:(r>>8)%3); } break;
        case 2: for(int i=0;i<n;i++) x[i]=(uint8_t)(i&1?'b':'a'); break;
        case 3: for(int i=0;i<n;i++) x[i]=(uint8_t)((i/97)&255); break;
        case 4: for(int i=0;i<n;i++) x[i]=(uint8_t)(next()&3); break;
        case 5: for(int i=0;i<n;i++) x[i]=(uint8_t)next(); break;
        case 6: for(int i=0;i<n;i++) x[i]=(uint8_t)(i<n/2?(next()&3):x[i-n/2]); break;
        case 7: memset(x,0,(size_t)n); break;
        default: for(int i=0;i<n;i++) { uint64_t r=next(); x[i]=(uint8_t)(r%5?"etaoin shrdlu"[(r>>8)%13]:(r>>16)); } break;
    }
}
enum { KINDS=9 };
static int kof(int n) { int K=n/(4<<20); return K<1?1:K>8?8:K; }
int main(int argc,char **argv) {
    if(argc<2) return 2;
    size_t cap=(size_t)64<<20;
    if(getenv("SB_CAP")) cap=(size_t)atol(getenv("SB_CAP"));
    uint8_t *x=malloc(cap);
    A=malloc(cap*4+64); B=malloc(cap*4+64); RA=malloc((1<<20)*4+64); RB=malloc((1<<20)*4+64);
    if(!x || !A || !B || !RA || !RB) return 2;
    int T=atoi(argv[1]);
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        one(x,n,T,kof(n),argv[f]);
        int cuts[2]={n/3,n/2+1};
        for(int k=0;k<2;k++) one(x+(n-cuts[k])/2,cuts[k],T,kof(cuts[k]),argv[f]);
        printf("file %s: %ld checks\n",argv[f],checks); fflush(stdout);
    }
    int sizes[]={2,3,5,17,64,100,255,1000,4097,65537,262145,300000,(1<<20)+3,3000001};
    for(size_t si=0;si<sizeof sizes/sizeof *sizes;si++) {
        int n=sizes[si];
        for(int kind=0;kind<KINDS;kind++) {
            gen(x,n,kind);
            char what[64]; snprintf(what,sizeof what,"gen kind %d",kind);
            for(int K=1;K<=8;K++) if(n>=4*K) one(x,n,T,K,what);
        }
    }
    printf("VABLS PASS %ld checks (threads %d)\n",checks,T);
    return 0;
}

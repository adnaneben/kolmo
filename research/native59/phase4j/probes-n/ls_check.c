/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane N): new file, not Codex code. Checks lane N's sorter (sort.c N1-N4) on inputs made to
 * reach the prefix-doubling path (N1) in its hard cases, against the p4j-f sorter (probes-h/sort_f.c, renamed
 * f_b4_sa), which has none of lane N's changes:
 *   ls_check THREADS [FILE...]
 * Generated inputs (sizes 1 KiB to 8 MiB): random bytes (nearly unique names at every level), random bytes with a
 * copy of a long block (unique names but long repeats: many doubling passes, the budget), random bytes with many
 * short copies, words drawn from a small vocabulary (text-like), a random string over 2 letters with a copied
 * half, and periodic strings with a random prefix. For each, b4_sa(THREADS) must equal f_b4_sa(1), and
 * b4_forward_col(THREADS) must give the same column and rows as the column computed from the reference array.
 * Then every FILE (whole, up to 64 MiB) the same way. Prints "LS_CHECK PASS checks" or the first difference.
 * Built by probes-n/build.sh in several variants (N_LS_PERMILLE=0: doubling at every level where it fits;
 * N_LS_BUDGET=1: it gives up almost always, so the fallback to SA-IS runs on garbage-filled scratch; N_BUF=2: the
 * large-group buffer in the free region is used for every group of three or more). Development check, not timing. */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int f_b4_sa(const uint8_t *, int32_t *, int, int);
static int32_t *A,*B,*RA;
static uint8_t *CB;
static long checks;
static uint64_t rng=0x9e3779b97f4a7c15ull;
static uint64_t next(void) { rng^=rng<<13; rng^=rng>>7; rng^=rng<<17; return rng; }
static void one(const uint8_t *x,int n,int T,const char *what) {
    int ra=b4_sa(x,A,n,T),rb=f_b4_sa(x,B,n,1);
    if(ra!=rb || (!ra && memcmp(A,B,(size_t)n*4))) { printf("DIFFERENT SA %s n=%d T=%d rc=%d/%d\n",what,n,T,ra,rb); exit(1); }
    checks++;
    if(n<2) return;
    /* the column and rows from the reference array (as column() in sort.c computes them), step ceil(n/16) */
    int st=(n+15)/16,cnt=1+(n-1)/st,j=1;
    static int32_t RB[64];
    for(int i=0;i<n;i++) { int p=B[i]; if(!(p%st)) RB[p/st]=i+1; if(p) CB[j++]=x[p-1]; }
    CB[0]=x[n-1];
    memset(RA,0,(size_t)cnt*4);
    if(b4_forward_col(x,A,n,st,RA,T) || memcmp(A,CB,(size_t)n) || memcmp(RA,RB,(size_t)cnt*4)) {
        printf("DIFFERENT COLUMN %s n=%d T=%d\n",what,n,T); exit(1);
    }
    checks++;
}
int main(int argc,char **argv) {
    if(argc<2) return 2;
    int T=atoi(argv[1]);
    size_t cap=(size_t)64<<20;
    uint8_t *x=malloc(cap);
    A=malloc(cap*4); B=malloc(cap*4); RA=malloc(64*4); CB=malloc(cap);
    if(!x || !A || !B || !RA || !CB) return 2;
    static const char *words[]={"the ","of ","and ","to ","in ","a ","is ","that ","for ","it ","as ","was ","with ",
        "be ","by ","on ","not ","he ","this ","are ","or ","his ","from ","at ","which ","but ","have ","an ",
        "had ","they ","you ","were ","their ","one ","all ","we ","can ","her ","has ","there ","been ","if ",
        "more ","when ","will ","would ","who ","so ","no ",". ",", ","\n"};
    const int nw=(int)(sizeof words/sizeof *words);
    int sizes[]={1024,4097,65536,262145,1<<20,(3<<20)+7,8<<20};
    for(size_t si=0;si<sizeof sizes/sizeof *sizes;si++) {
        int n=sizes[si];
        for(int kind=0;kind<6;kind++) {
            for(int i=0;i<n;i++) x[i]=(uint8_t)next();
            switch(kind) {
                case 0: break;                                                    /* random bytes */
                case 1: { int L=n/3; memcpy(x+n-L,x+n/5,(size_t)L); break; }        /* one long copy */
                case 2: for(int k=0;k<n/64;k++) {                                  /* many short copies */
                            int L=8+(int)(next()%200),a=(int)(next()%(uint64_t)n),b=(int)(next()%(uint64_t)n);
                            if(a+L<=n && b+L<=n) memmove(x+b,x+a,(size_t)L);
                        } break;
                case 3: for(int i=0;i<n;) {                                         /* text-like */
                            const char *w=words[next()%(uint64_t)nw];
                            for(;*w && i<n;w++) x[i++]=(uint8_t)*w;
                        } break;
                case 4: for(int i=0;i<n;i++) x[i]=(uint8_t)(i<n/2?(x[i]&1):x[i-n/2]); break; /* 2 letters, half copied */
                case 5: { int P=1+(int)(next()%97); for(int i=n/8;i<n;i++) x[i]=x[n/8-P+(i-n/8)%P]; break; } /* periodic */
            }
            char what[64]; snprintf(what,sizeof what,"gen kind %d",kind);
            one(x,n,T,what);
        }
    }
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        one(x,n,T,argv[f]);
    }
    printf("LS_CHECK PASS %ld checks (threads %d)\n",checks,T);
    return 0;
}

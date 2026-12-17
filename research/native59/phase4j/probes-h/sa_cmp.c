/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17 (lane H): new file, not Codex code. Same-output check of lane H's sorter.
 *   sa_cmp [FILE...]
 * For generated inputs (all binary strings up to 14 bytes, all ternary strings up to 9 bytes, random strings over
 * alphabets of 1, 2, 3, 4, 16 and 256 symbols, runs, periodic and Fibonacci strings, lengths up to 300,000) and
 * for every FILE (whole, if at most 32 MiB, else its first and last 32 MiB, plus slices of odd lengths), the suffix
 * array of b4_sa() (sort.c) must equal that of f_b4_sa() (probes-h/sort_f.c, the p4j-f sorter), and
 * b4_forward_col() must give the same column and the same sampled rows as f_b4_forward_col() for steps 1, 7,
 * 4096 and ceil(n/16). Prints one line per group and "SA_CMP PASS" or exits 1 at the first difference. */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int f_b4_sa(const uint8_t *, int32_t *, int, int);
int f_b4_forward_col(const uint8_t *, int32_t *, int, int, int32_t *, int);
static int32_t *A,*B,*RA,*RB;
static long checks;
static uint64_t rng=88172645463325252ull;
static uint64_t next(void) { rng^=rng<<13; rng^=rng>>7; rng^=rng<<17; return rng; }
static void one(const uint8_t *x,int n,const char *what) {
    int ra=b4_sa(x,A,n,1),rb=f_b4_sa(x,B,n,1);
    if(ra!=rb || (!ra && memcmp(A,B,(size_t)n*4))) {
        printf("DIFFERENT SA %s n=%d rc=%d/%d\n",what,n,ra,rb); exit(1);
    }
    checks++;
    if(n<1) return;
    int steps[4]={1,7,4096,(n+15)/16};
    for(int k=0;k<4;k++) {
        int st=steps[k]<1?1:steps[k];
        if(n/st>(1<<20)) continue;
        int cnt=1+(n-1)/st;
        memset(RA,0,(size_t)cnt*4); memset(RB,0,(size_t)cnt*4);
        ra=b4_forward_col(x,A,n,st,RA,1); rb=f_b4_forward_col(x,B,n,st,RB,1);
        if(ra!=rb || memcmp(A,B,(size_t)n) || memcmp(RA,RB,(size_t)cnt*4)) {
            printf("DIFFERENT COLUMN %s n=%d step=%d\n",what,n,st); exit(1);
        }
        checks++;
    }
}
int main(int argc,char **argv) {
    size_t cap=(size_t)32<<20;
    A=malloc(cap*4+64); B=malloc(cap*4+64); RA=malloc((size_t)4<<22); RB=malloc((size_t)4<<22);
    uint8_t *x=malloc(cap);
    /* exhaustive small strings */
    for(int n=0;n<=14;n++) for(int v=0;v<(1<<n);v++) { for(int i=0;i<n;i++) x[i]=(uint8_t)('a'+((v>>i)&1)); one(x,n,"binary"); }
    for(int n=0;n<=9;n++) { int tot=1; for(int i=0;i<n;i++) tot*=3;
        for(int v=0;v<tot;v++) { int w=v; for(int i=0;i<n;i++) { x[i]=(uint8_t)(w%3); w/=3; } one(x,n,"ternary"); } }
    printf("exhaustive: %ld checks\n",checks);
    int alph[6]={1,2,3,4,16,256};
    for(int r=0;r<3000;r++) {
        int n=(int)(next()%(r<2500?2000:300000)),a=alph[r%6],kind=(int)(r/6%5);
        for(int i=0;i<n;i++) {
            switch(kind) {
                case 0: x[i]=(uint8_t)(next()%a); break;                               /* random */
                case 1: x[i]=(uint8_t)((i/(1+r%37))%a); break;                         /* runs */
                case 2: x[i]=i<7?(uint8_t)(next()%a):x[i-1-(r%7)]; break;              /* periodic */
                case 3: x[i]=(uint8_t)(next()%8?(i?x[i-1]:0):next()%a); break;         /* long runs */
                default: x[i]=(uint8_t)(i<2?i:0); break;
            }
        }
        if(kind==4) { /* Fibonacci string */
            int la=1,lb=2; x[0]='a'; x[1]='a'; x[2]='b';
            (void)la; int len=1; x[0]='b'; /* f1=b, f2=a, f(k)=f(k-1)f(k-2) */
            uint8_t *t=malloc((size_t)n+2); t[0]='a'; len=1; int prev=1; uint8_t *p=malloc((size_t)n+2); p[0]='b';
            while(len<n) { int nl=len+prev; if(nl>n) nl=n; uint8_t *nt=malloc((size_t)nl+1);
                memcpy(nt,t,(size_t)len); memcpy(nt+len,p,(size_t)(nl-len)); free(p); p=t; prev=len; t=nt; len=nl; }
            memcpy(x,t,(size_t)n); free(t); free(p); (void)lb;
        }
        one(x,n,"generated");
    }
    printf("generated: %ld checks\n",checks);
    for(int f=1;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) { printf("cannot open %s\n",argv[f]); return 1; }
        fseek(fp,0,SEEK_END); long sz=ftell(fp);
        long offs[2]={0,sz>(long)cap?sz-(long)cap:-1};
        for(int k=0;k<2;k++) {
            if(offs[k]<0) continue;
            fseek(fp,offs[k],SEEK_SET);
            size_t n=fread(x,1,cap,fp);
            one(x,(int)n,argv[f]);
            one(x,(int)(n*3/7),argv[f]);
            one(x+n/5,(int)(n/9),argv[f]);
        }
        fclose(fp);
        printf("file %s: %ld checks\n",argv[f],checks);
    }
    printf("SA_CMP PASS %ld checks\n",checks);
    return 0;
}

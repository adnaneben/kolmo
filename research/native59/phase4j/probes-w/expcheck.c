/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane W): new file, test only. expand() of ../copy.h (lane W's W1: 16-byte copies, literal loop)
 * against Codex's expand() of phase4b/copy.h on streams whose copies cover every distance d = 1..80 (and some larger
 * ones) and lengths 64..300: for each (d, L, seed) an input of random bytes with a stretch of L bytes of period d
 * (x[j] = x[j-d]) in the middle, reduced by reduce() (which codes the stretch as copies at distance d once six of its
 * bytes are known), then decoded by both expand()s; plus damaged versions of each stream (bit flips, truncation,
 * a wrong length). reduce() itself (lane W's W2) is compared with Codex's on every input. Verdicts must be equal, bytes equal when both accept, the round trip exact, and no write past
 * out[n] (sentinel; the ASan build checks reads and writes too). Exit 0 = all equal.
 * Build: cc -O2 -I.. -I../../phase4b expcheck.c -o expcheck   (and with -fsanitize=address,undefined, -DP4J_SCALAR) */
#define slot ref_slot
#define reduce ref_reduce
#define expand ref_expand
#define DICT REF_DICT
#define MIN_COPY REF_MIN_COPY
#define ESCAPE REF_ESCAPE
#include "../../phase4b/copy.h"
#undef slot
#undef reduce
#undef expand
#undef DICT
#undef MIN_COPY
#undef ESCAPE
#include "copy.h"
#include <stdio.h>
#include <string.h>
static uint64_t st=20261224;
static uint64_t rnd(void) {
    uint64_t z=(st+=UINT64_C(0x9E3779B97F4A7C15));
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static uint32_t d1[DICT],d2[DICT];
static unsigned long long reduced,cases,accepted,damaged,copies;
static int check(const uint8_t *s,unsigned m,unsigned n,const uint8_t *orig) {
    uint8_t *o1=malloc(n+1),*o2=malloc(n+1),*ss=malloc(m?m:1);
    memcpy(ss,s,m);
    o1[n]=o2[n]=0xa5;
    memset(d1,0,sizeof d1); memset(d2,0,sizeof d2);
    int v1=ref_expand(ss,m,o1,n,d1),v2=expand(ss,m,o2,n,d2);
    int bad=v1!=v2 || o1[n]!=0xa5 || o2[n]!=0xa5 || (!v1 && memcmp(o1,o2,n)) || (orig && (v1 || memcmp(o1,orig,n)));
    cases++; accepted+=!v1;
    free(o1); free(o2); free(ss);
    return bad;
}
int main(void) {
    int fails=0;
    for(unsigned d=1;d<=100;d+=(d<80?1:5)) {
        for(unsigned L=64;L<=300;L+=(L<80?1:23)) {
            for(int rep=0;rep<3;rep++) {
                unsigned pre=d+8+(unsigned)(rnd()%200),post=(unsigned)(rnd()%120),n=pre+L+post;
                uint8_t *x=malloc(n);
                for(unsigned j=0;j<n;j++) x[j]=(uint8_t)(rnd()%(rep==2?4:256)); /* rep 2: a small alphabet, with ESCAPE rare */
                if(rep==1) for(unsigned j=0;j<n;j+=7) x[j]=ESCAPE;                  /* rep 1: many ESCAPE literals */
                for(unsigned j=pre;j<pre+L;j++) x[j]=x[j-d];
                uint8_t *z=malloc(n+16);
                memset(d1,0,sizeof d1);
                unsigned m=reduce(x,n,z,d1,UINT32_MAX);
                /* lane W's W2 (reduce_step's literal loop) against Codex's reduce(): same length and bytes */
                {
                    uint8_t *zr=malloc(2*n+16);
                    memset(d2,0,sizeof d2);
                    unsigned mr=ref_reduce(x,n,zr,d2);
                    if(mr!=m || (m && memcmp(zr,z,m))) fails++;
                    reduced++;
                    free(zr);
                }
                if(!m) { free(x); free(z); continue; }
                /* count the copies in the stream (decoding with a counting pass is what expand does; an ESCAPE
                 * followed by a nonzero byte is a copy) */
                for(unsigned j=0;j+1<m;j++) if(z[j]==ESCAPE) {
                    j++;
                    if(z[j]) { copies++; while(j+1<m && (z[j]&128)) j++; }
                }
                fails+=check(z,m,n,x);
                for(int t=0;t<6;t++) {
                    uint8_t *s=malloc(m+1);
                    memcpy(s,z,m);
                    unsigned use=m,want=n;
                    if(t<3) s[rnd()%m]^=(uint8_t)(1u<<(rnd()%8));
                    else if(t==3) use=(unsigned)(rnd()%m);
                    else if(t==4) want=n-1-(unsigned)(rnd()%(n/2));
                    else want=n+1+(unsigned)(rnd()%64);
                    fails+=check(s,use,want,NULL);
                    damaged++;
                    free(s);
                }
                free(x); free(z);
            }
        }
    }
    printf("expcheck: %llu reduce() compared, %llu expand() cases (%llu damaged), %llu accepted, %llu copies in the valid streams, %d mismatches\n",
           reduced,cases,damaged,accepted,copies,fails);
    printf(fails?"FAIL\n":"PASS\n");
    return fails!=0;
}

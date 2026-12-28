/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane M): new file, a test, not codec code. b4_inverse() of this tree against the inverse of
 * commit 7514f1ad (old_b4_inverse) for EVERY length n in [N0, N1] (default 0..65537), four contents (webster text,
 * pseudo-random bytes, one constant byte, runs of growing length), the row sampling of the P4J frame (1 row below
 * 1 KiB, 8 below 64 KiB, 16 from 64 KiB on: frame.c j_rows() at test scale) and also every k-th n with 64 rows, at 1,
 * 2, 4 and 8 threads: both must restore the input (same verdict, same bytes). Build it with -DP4J_TEST_SCALE so that
 * the compact links (n > 4 KiB), the threaded counting (n >= 1 KiB) and the ruling-set walk (n >= 4 KiB, 256-byte
 * chunks) all run with these small inputs. Every 7th case is damaged (one row or one column byte): the new inverse
 * must give the same verdict and bytes at every thread count as at one thread; against the old inverse the verdicts
 * are counted, not required (a damaged chain that runs through the primary row walks on differently: the old links
 * held row 0's link there, the compact links hold entry 0; inverse.c "Compact links").
 *   len_test TEXTFILE [N0 N1] */
#include "transform.h"
#include "inverse.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int old_b4_inverse(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
static uint32_t rng=12345;
static uint32_t rnd(void) { rng=rng*1103515245u+12345u; return rng>>8; }
int main(int argc,char **argv) {
    if(argc<2) return 2;
    FILE *f=fopen(argv[1],"rb");
    if(!f) return 2;
    int n0=argc>2?atoi(argv[2]):0,n1=argc>3?atoi(argv[3]):65537;
    uint8_t *text=malloc((size_t)n1+1);
    size_t got=fread(text,1,(size_t)n1+1,f); fclose(f);
    if(got<(size_t)n1+1) return 2;
    size_t cap=(size_t)n1+16;
    uint8_t *x=malloc(cap),*col=malloc(cap),*o1=malloc(cap),*o2=malloc(cap);
    int32_t *a=malloc(4*(cap+1)),*rows=malloc(4*256);
    long cases=0,damaged=0,same_refusals=0,old_differs=0;
    uint8_t *o3=malloc(cap);
    const int th[4]={1,2,4,8};
    for(int n=n0;n<=n1;n++)
        for(int kind=0;kind<4;kind++)
            for(int rr=0;rr<2;rr++) {
                int R=rr?64:n<1024?1:n<65536?8:16;
                if(rr && (n%97 || n<64)) continue;
                for(int i=0;i<n;i++)
                    x[i]=kind==0?text[i]:kind==1?(uint8_t)rnd():kind==2?(uint8_t)0x5a:(uint8_t)("abc"[(i/(1+i/64))%3]);
                int step=n?(n+R-1)/R:1,count=n?1+(n-1)/step:1;
                if(!n) rows[0]=0;
                else if(b4_forward_col(x,a,n,step,rows,1)) { printf("forward failed n=%d\n",n); return 1; }
                memcpy(col,a,(size_t)n);
                int dmg=(int)(++cases%7==0) && n>1;
                if(dmg) {
                    damaged++;
                    if(rnd()&1) rows[rnd()%(uint32_t)count]=(int32_t)(1+rnd()%(uint32_t)n);
                    else col[rnd()%(uint32_t)n]^=(uint8_t)(1+rnd()%255);
                }
                int base=0;
                for(int t=0;t<4;t++) {
                    memcpy(o1,col,(size_t)n); memcpy(o2,col,(size_t)n);
                    int r1=old_b4_inverse(o1,o1,a,n,step,rows,th[t]);
                    int r2=b4_inverse(o2,o2,a,n,step,rows,th[t]);
                    if(!t) { base=r2; memcpy(o3,o2,(size_t)n); }
                    int bad_new=r2!=base || (!r2 && memcmp(o2,o3,(size_t)n));
                    int bad_old=r1!=r2 || (!r1 && memcmp(o1,o2,(size_t)n));
                    if(bad_new || (!dmg && (bad_old || r2 || memcmp(o2,x,(size_t)n)))) {
                        printf("FAIL n=%d kind=%d R=%d threads=%d damaged=%d old=%d new=%d new@1T=%d\n",n,kind,R,th[t],dmg,r1,r2,base);
                        return 1;
                    }
                    if(dmg && bad_old) old_differs++;
                    if(dmg && r1 && r2) same_refusals++;
                }
            }
    printf("len_test: n %d..%d: %ld cases x 4 thread counts, input restored, same bytes as the old inverse; %ld damaged:"
           " same verdict and bytes at 1, 2, 4, 8 threads; refused by both old and new: %ld thread-runs; old differs: %ld\n",
           n0,n1,cases,damaged,same_refusals,old_differs);
    return 0;
}

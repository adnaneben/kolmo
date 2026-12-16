/* SPDX-License-Identifier: Apache-2.0 */
#include "transform.h"
#include "indep.h"
#include <assert.h>
#ifdef NDEBUG
#error "Test assertions required: the checks and their CSV columns live inside assert()"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void tiny(void) {
    uint8_t x[16],u[16],d[16];
    int32_t a[17],b[17],i[9],j[9];
    unsigned cases=0;
    for(int n=0;n<=15;n++) for(unsigned bits=0;bits<(1u<<n);bits++) {
        for(int k=0;k<n;k++) x[k]=(bits>>k)&1?255:0;
        assert(!indep_oracle_sa(x,b,n));
        assert(!b4_sa(x,a,n,1) && !memcmp(a,b,4*n));
        int r=2<<(bits%4);
        indep_oracle_bwt_from_sa(x,b,n,r,u,i);
        memcpy(d,x,n); d[n]=0xcb; a[n]=77;
        assert(!b4_forward(d,d,a,n,r,j,4));
        assert(a[n]==77 && d[n]==0xcb && !memcmp(d,u,n));
        assert(!memcmp(i,j,(n?1+(n-1)/r:1)*4));
        /* Phase 4D writes the column over the order words (transform.h). */
        a[n]=77;
        assert(!b4_forward(x,(uint8_t *)a,a,n,r,j,4) && a[n]==77);
        assert(!memcmp(a,u,n) && !memcmp(i,j,(n?1+(n-1)/r:1)*4));
        assert(!b4_inverse(d,d,a,n,r,i,10) && d[n]==0xcb && !memcmp(d,x,n));
        cases++;
    }
    printf("exhaustive_binary,0-15,all,%u,pass\n",cases);
}
/* The lexicographic order for a 0..period-1 ramp is by first byte,
 * then by decreasing start position (prefix tie). No reference sorter. */
static void large(int n,int period,int threads) {
    int32_t *a=malloc(4*(size_t)(n+1)),rows[130];
    uint8_t *x=malloc(n),*u=malloc(n),*d=malloc(n);
    assert(a && x && u && d);
    int step=1<<20;
    for(int k=0;k<n;k++) x[k]=(uint8_t)(k%period);
    assert(!b4_forward(x,u,a,n,step,rows,threads));
    int rank=0,pos=1;
    assert(u[0]==x[n-1]);
    for(int c=0;c<period;c++) for(int p=c+period*((n-1-c)/period);p>=0;p-=period) {
        rank++;
        if(p) assert(u[pos++]==x[p-1]);
        if(!(p&(step-1))) assert(rows[p/step]==rank);
    }
    assert(rank==n && pos==n);
    assert(!b4_inverse(u,d,a,n,step,rows,threads) && !memcmp(x,d,n));
    /* The column and primary fix the text and so every sample. A sample
     * that names the primary early, or any other wrong sample, must be
     * refused by the transform itself, not left to an outer checksum. */
    int count=1+(n-1)/step;
    int32_t keep=rows[count-1];
    rows[count-1]=rows[0];
    assert(b4_inverse(u,d,a,n,step,rows,threads)==-1);
    rows[count-1]=keep%n+1;
    assert(b4_inverse(u,d,a,n,step,rows,threads)==-1);
    rows[count-1]=keep;
    assert(!b4_inverse(u,u,a,n,step,rows,threads) && !memcmp(x,u,n));
    printf("ramp%d,%d,%d,4,pass\n",period,n,threads);
    free(a); free(x); free(u); free(d);
}
/* Every (column, samples) tuple over a binary alphabet, for one and for
 * several samples. Exactly one tuple per input may be accepted, and each
 * accepted output must transform back to the same tuple. Four or more
 * samples also cover the four-lane walk. */
static void canonical(void) {
    enum { N=8 };
    uint8_t col[N],out[N],back[N];
    int32_t a[N+2],rows[N],again[N];
    unsigned tuples=0,accepted=0;
    for(int n=1;n<=N;n++) for(int r=2;r<=8;r*=2) {
        int count=1+(n-1)/r;
        unsigned total=1;
        for(int k=0;k<count;k++) total*=(unsigned)n;
        unsigned found=0;
        for(unsigned bits=0;bits<(1u<<n);bits++) {
            for(int k=0;k<n;k++) col[k]=(bits>>k)&1?255:0;
            for(unsigned code=0;code<total;code++) {
                unsigned v=code;
                for(int k=0;k<count;k++) { rows[k]=1+(int32_t)(v%(unsigned)n); v/=(unsigned)n; }
                tuples++;
                if(b4_inverse(col,out,a,n,r,rows,1)) continue;
                found++;
                assert(!b4_forward(out,back,a,n,r,again,1));
                assert(!memcmp(back,col,n) && !memcmp(again,rows,4*(size_t)count));
            }
        }
        assert(found==1u<<n);
        accepted+=found;
    }
    printf("canonical_binary,1-8,steps 2/4/8,%u tuples %u accepted,pass\n",tuples,accepted);
}
int main(int argc,char **argv) {
    (void)argv;
    puts("fixture,bytes,threads,checks,result");
    tiny();
    canonical();
    if(argc>1) {
        large((1<<24)-1,2,2);
        large(1<<24,7,4);
        large((1<<24)+1,3,8);
        large((1<<24)+1,1,10);
        large(B4_MAX,256,16);
    }
}

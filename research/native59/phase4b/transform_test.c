/* SPDX-License-Identifier: Apache-2.0 */
#include "transform.h"
#include "indep.h"
#include <assert.h>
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
    /* The primary slot has no predecessor byte. It must nevertheless
     * contain a representable link even if a sample points there early. */
    assert(a[rows[0]]==a[0]);
    assert(!b4_inverse(u,u,a,n,step,rows,threads) && !memcmp(x,u,n));
    printf("ramp%d,%d,%d,2,pass\n",period,n,threads);
    free(a); free(x); free(u); free(d);
}
int main(int argc,char **argv) {
    (void)argv;
    puts("fixture,bytes,threads,checks,result");
    tiny();
    if(argc>1) {
        large((1<<24)-1,2,2);
        large(1<<24,7,4);
        large((1<<24)+1,3,8);
        large((1<<24)+1,1,10);
        large(B4_MAX,256,16);
    }
}

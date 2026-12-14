/* SPDX-License-Identifier: Apache-2.0 */
#include "parallel.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    uint32_t seed=17;
    size_t sizes[]={0,1,31,32,511,4096,4097,65535,200003};
    int trials=0;
    assert(p4_compare_bytes(P3_LIMIT+1)==SIZE_MAX);
    for(size_t j=0;j<sizeof(sizes)/sizeof(*sizes);j++) {
        size_t n=sizes[j],a=p4_compare_bytes(n),b=p3_auto_dec_bytes(n);
        uint8_t *x=malloc(n+1),*y=malloc(n+24),*back=malloc(n+1);
        void *w=malloc(a>b?a:b);
        assert(x && y && back && w);
        for(int family=0;family<5;family++) {
            for(size_t i=0;i<n;i++) {
                seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
                x[i]=(uint8_t)(family==0?0:family==1?seed:family==2?i+(seed&3):
                        family==3?seed&15:i%900<300?seed:x[i-300]);
            }
            size_t full=0,t=0;
            assert(!p4_compare(x,n,y,n+24,&full,w,a));
            assert(full>=24 && full<=n+24);
            assert(!p3_unpack(y,full,back,n,w,b) && !memcmp(x,back,n));
            /* Put ASan red zones immediately beyond each advertised limit. */
            uint8_t *z=malloc(full),*shorter=malloc(full-1);
            assert(z && shorter);
            assert(!p4_compare(x,n,z,full,&t,w,a) && t==full && !memcmp(y,z,t));
            assert(p4_compare(x,n,shorter,full-1,&t,w,a) && !t);
            assert(p4_compare(x,n,z,full,&t,w,a-1) && !t);
            free(z); free(shorter);
            trials++;
        }
        free(w); free(x); free(y); free(back);
    }
    printf("two-attempt exact-capacity and restore trials: %d\n",trials);
}

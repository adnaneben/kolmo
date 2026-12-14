/* SPDX-License-Identifier: Apache-2.0 */
#include "copies.h"
#include "../../phase3/filters.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t state=0x90625u;
static unsigned random_byte(void) {
    state^=state<<13;
    state^=state>>17;
    state^=state<<5;
    return state&255;
}
int main(void) {
    size_t wins=0,declines=0;
    const size_t edges[]={0,1,2,31,32,33,128,191,192,193,4095,4096,4097,
                          8191,8192,8193,65535,65536,65537,131072,1048576};
    for (unsigned i=0;i<1600;i++) {
        size_t n=i<sizeof(edges)/sizeof(*edges)?edges[i]:4000+(random_byte()<<6)+random_byte();
        size_t h=p3_hash_bytes(n);
        uint8_t *x=malloc(n+1), *a=malloc(n+1), *b=malloc(n+1), *y=malloc(n+1);
        void *w=malloc(h);
        assert(x && a && b && y && w);
        memset(w,0xe5,h);
        for (size_t j=0;j<n;j++) x[j]=(uint8_t)random_byte();
        switch (i%8) {
            case 0: memset(x,0,n); break;
            case 1: memset(x,i%256,n); break;
            case 2: for (size_t j=0;j<n;j++) x[j]=(uint8_t)(j%37); break;
            case 3: for (size_t j=0;j<n;j++) x[j]&=7; break;
            case 4: for (size_t j=1024;j<n;j++) x[j]=x[j-1021]; break;
            case 5: for (size_t j=n/2;j<n;j++) x[j]=x[j-n/2]; break;
            case 6: for (size_t j=0;j+191<n;j+=192) memset(x+j,i+j,191); break;
        }
        a[n]=b[n]=y[n]=0xf1;
        size_t m=p4_copies(x,n,a,w);
        memset(w,0x3e,h);
        assert(p4_copies(x,n,b,w)==m && m<=n && !memcmp(a,b,m));
        if (m) {
            assert(m<n && !p3_expand(a,m,y,n) && !memcmp(x,y,n));
            wins++;
        } else declines++;
        assert(a[n]==0xf1 && b[n]==0xf1 && y[n]==0xf1);
        free(x); free(a); free(b); free(y); free(w);
    }
    printf("copy trials %zu accepted %zu declined %zu\n",wins+declines,wins,declines);
}

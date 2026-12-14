/* SPDX-License-Identifier: Apache-2.0 */
#include "lagans.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t seed=671;
static uint8_t next(void) {
    seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
    return (uint8_t)seed;
}
static unsigned trials;
static uint32_t digest=2166136261u;
static void check(const uint8_t *x,size_t n,unsigned id,unsigned states)
{
    size_t cap=2*n+785,k=0,m=0;
    uint8_t *a=malloc(cap+1),*b=malloc(cap+1),*y=malloc(n+1);
    assert(a && b && y);
    memset(a,0xfa,cap+1); memset(b,0x11,cap+1);
    y[n]=17;
    assert(!p4_ans_fixed(x,n,a,cap,&k,id,states) && k<=cap && a[cap]==0xfa);
    assert(!p4_ans_fixed(x,n,b,k,&m,id,states) && m==k && b[k]==0x11 && !memcmp(a,b,k));
    assert(!p4_ans_decode(a,k,y,n) && !memcmp(x,y,n) && y[n]==17);
    if (k) {
        b[k-1]=88;
        assert(p4_ans_fixed(x,n,b,k-1,&m,id,states) && m==0 && b[k-1]==88);
        assert(p4_ans_decode(a,k-1,y,n));
        assert(p4_ans_decode(a,k+1,y,n));
        for (size_t j=0;j<k;j++) digest=(digest^a[j])*16777619u;
        if (n<=33) for (size_t j=0;j<k;j++) assert(p4_ans_decode(a,j,y,n));
        a[0]=31;
        assert(p4_ans_decode(a,k,y,n));
    }
    free(a); free(b); free(y); trials++;
}
int main(void) {
    size_t sizes[]={0,1,2,3,4,5,15,17,31,32,33,127,255,256,257,512,4095,4096,
                    4097,8192,8193,65537,131073};
    for (unsigned f=0;f<7;f++) for (unsigned i=0;i<sizeof sizes/sizeof *sizes;i++) {
        size_t n=sizes[i];
        uint8_t *x=malloc(n+1);
        assert(x);
        for (size_t j=0;j<n;j++) x[j]=(uint8_t)(f==0?next():f==1?91:f==2?j:
            f==3?next()%4:f==4?j/81:f==5?(j>n/2?1:0):j%29+next()%6);
        for (unsigned s=1;s<=4;s*=4) {
            check(x,n,0,s);
            for (unsigned id=1;id<=14 && (1u<<(id-1))<n;id++)
                { check(x,n,id,s); check(x,n,id|32u|((unsigned)next()<<8),s); }
        }
        free(x);
    }
    printf("lagans trials %u digest %08x\n",trials,digest);
}

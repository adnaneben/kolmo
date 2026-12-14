/* SPDX-License-Identifier: Apache-2.0 */
#include "sort.h"
#include "ksa/ksa.h"
#include "kbwt/kbwt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned cases;

static void check(const uint8_t *src, uint32_t n)
{
    size_t bytes=p3_sort_bytes(n);
    uint32_t *sa=malloc((size_t)n*sizeof(*sa));
    uint8_t *out=malloc(n+2), *ref=malloc(n), *back=malloc(n);
    uint8_t *work=malloc(bytes+1);
    uint32_t primary,expected;
    assert(sa && ref && back && work && out);
    out[0]=out[n+1]=work[bytes]=119;
    assert(!ksa_build(src,n,sa));
    assert(!kbwt_forward(src,n,sa,ref,&expected));
    if (bytes) {
        assert(p3_sort(src,n,out+1,&primary,work,bytes-1));
        assert(p3_sort(src,n,out+1,&primary,work+1,bytes));
        assert(p3_sort(src,n,out+1,&primary,NULL,bytes));
    }
    assert(!p3_sort(src,n,out+1,&primary,work,bytes));
    assert(primary==expected && !memcmp(ref,out+1,n));
    assert(out[0]==119 && out[n+1]==119 && work[bytes]==119);
    assert(!kbwt_inverse(out+1,n,primary,back) && !memcmp(src,back,n));
    uint32_t step=1,rows[256];
    while (n>256*step) step*=2;
    size_t count=(n+step-1)/step;
    assert(p3_sort_sampled(src,n,out+1,step,rows,count-1,work,bytes));
    memset(rows,0,sizeof rows);
    assert(!p3_sort_sampled(src,n,out+1,step,rows,count,work,bytes));
    assert(!memcmp(out+1,ref,n) && rows[0]==expected);
    for (uint32_t i=0;i<n;i++) if (!(sa[i]&(step-1))) assert(rows[sa[i]/step]==i+1);
    assert(out[0]==119 && out[n+1]==119 && work[bytes]==119);
    ++cases;
    free(sa); free(ref); free(back); free(work); free(out);
}

int main(int argc,char **argv)
{
    uint32_t p;
    int tiny=argc>1 && !strcmp(argv[1],"--tiny");
    assert(!p3_sort(NULL,0,NULL,&p,NULL,0) && p==0);
    assert(p3_sort(NULL,0,NULL,NULL,NULL,0));
    assert(p3_sort_bytes(1u<<27)==528u*1024*1024);
    assert(p3_sort_bytes((1u<<27)+1)==SIZE_MAX);
    assert(p3_sort_bytes(UINT32_MAX)==SIZE_MAX);

    uint8_t s[12];
    for (uint32_t n=1,count=3; n<=(tiny?5u:9u); ++n,count*=3) {
        for (uint32_t v=0; v<count; ++v) {
            uint32_t k=v;
            for (uint32_t j=0; j<n; ++j,k/=3) s[j]=(uint8_t[]){0,1,255}[k%3];
            check(s,n);
        }
    }
    const uint32_t sizes[]={7,8,9,15,16,17,31,32,63,127,128,129,255,256,257,
                            1023,1024,1025,4097,8192,32769,65537};
    uint32_t state=42;
    for (size_t j=0; j<sizeof(sizes)/sizeof(*sizes); ++j) {
        uint32_t n=sizes[j];
        if (tiny && n>257) break;
        uint8_t *src=malloc(n);
        assert(src);
        for (unsigned family=0;family<9;family++) {
            for (uint32_t i=0;i<n;++i) {
                state^=state<<13; state^=state>>17; state^=state<<5;
                switch (family) {
                case 0: src[i]=0; break;
                case 1: src[i]=255; break;
                case 2: src[i]=(uint8_t)i; break;
                case 3: src[i]=(uint8_t)(255-i); break;
                case 4: src[i]=(uint8_t)(state&3); break;
                case 5: src[i]=(uint8_t)state; break;
                case 6: src[i]=(uint8_t)((i/17)%7); break;
                case 7: src[i]=(uint8_t)((i&1)?0:(state&3)+1); break;
                default: src[i]=(uint8_t)"abracadabra"[i%11]; break;
                }
            }
            check(src,n);
        }
        free(src);
    }
    printf("Fused BWT matched doubling + KBWT and round-tripped in %u cases\n",cases);
}

/* SPDX-License-Identifier: Apache-2.0 */
#include "model.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { N=131169, CAP=8*N+8192 };
static uint8_t in[N], code[CAP], out[N];
int main(void) {
    const unsigned lengths[]={0,1,2,15,16,17,31,32,33,63,64,65,255,256,257,4097,N};
    size_t bytes=p3_model_bytes();
    void *work=malloc(bytes);
    assert(work);
    unsigned cases=0;
    for (unsigned f=0;f<6;++f) {
        uint32_t x=239;
        for (unsigned i=0;i<N;++i) {
            x^=x<<13; x^=x>>17; x^=x<<5;
            in[i]=(uint8_t)(f==0 ? x : f==1 ? i : f==2 ? x%19 :
                            f==3 ? (i/17)%64 : f==4 ? x%128 : (i<131100 ? 99 : x));
        }
        for (unsigned j=0;j<sizeof lengths/sizeof *lengths;++j) {
            unsigned n=lengths[j];
            for (unsigned v=0;v<2;++v) {
                size_t size=0;
                assert(!p3_model_encode(in,n,code,CAP,&size,work,bytes,v));
                assert(!p3_model_decode(code,size,out,n,work,bytes,v));
                assert(!memcmp(in,out,n));
                for (unsigned k=0;k<4;++k)
                    assert(putchar((int)((size>>(8*k))&255))!=EOF);
                assert(fwrite(code,1,size,stdout)==size);
                ++cases;
            }
        }
    }
    assert(cases==204 && !fflush(stdout));
    free(work);
}

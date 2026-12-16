/* SPDX-License-Identifier: Apache-2.0
 * Four tiny encoder calls, including negative decoder checks.
 */
#include "residual.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    uint8_t source[4096], encoded[4096], output[4096];
    for (unsigned C=1; C<=3; C+=2) for (int d=1; d<=2; ++d) {
        size_t w=31*C, n=36*w;
        for (size_t i=0;i<n;++i) source[i]=(uint8_t)((i*5 + i/w + i%3) % 11);
        size_t z=ar_body(0,d,source,encoded,sizeof encoded,n,w,C);
        assert(z>4 && z<n);
        assert(ar_body(1,d,encoded,output,z,n,w,C)==z);
        assert(!memcmp(output,source,n));
        assert(!ar_body(1,d,encoded,output,z,n,0,C));
        assert(!ar_body(1,d,encoded,output,z,n-1,w,C));
        assert(!ar_body(1,d,encoded,output,z,1u<<21,w,C));
        assert(!ar_body(1,d,encoded,output,z,n,w,0));
        for (size_t cut=0;cut<z;++cut) assert(!ar_body(1,d,encoded,output,cut,n,w,C));
        encoded[z]=0;
        assert(!ar_body(1,d,encoded,output,z+1,n,w,C));
        encoded[z-1]^=1;
        assert(!ar_body(1,d,encoded,output,z,n,w,C));
        printf("profile=asan+ubsan mode=%d c=%u n=%zu z=%zu invalid=%zu\n",d,C,n,z,z+6);
    }
    return 0;
}

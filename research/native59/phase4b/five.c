/* SPDX-License-Identifier: Apache-2.0
 * Standalone reference check for the two historical size losses. */
#include "indep.h"
#include "vectors_common.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    const char *names[]={"runs:1048577:16","skew:3000000:20"};
    puts("name,case,input_fnv,bytes,encoded_fnv,restored");
    for(int i=0;i<2;i++) {
        int n=0;
        uint8_t *in=indep_make_input(names[i],&n),*out=malloc(2*n),*d=malloc(n);
        assert(in && out && d);
        for(int k=0;k<VEC_NC18;k++) {
            int z=indep_reference.c18_compress(in,out,2*n,n,&VEC_C18[k],1);
            assert(z>0 && !indep_reference.c18_decompress(out,z,d,n,1) && !memcmp(in,d,n));
            printf("%s,%d,%016llx,%d,%016llx,1\n",names[i],k,
                   (unsigned long long)indep_fnv(in,n),z,(unsigned long long)indep_fnv(out,z));
        }
        free(in); free(out); free(d);
    }
}

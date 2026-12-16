/* SPDX-License-Identifier: Apache-2.0
 * Standalone reference check for the two historical size losses.
 * The restored column is the computed comparison, not a literal. */
#include "indep.h"
#include "vectors_common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define NEED(x) do { if(!(x)) { fprintf(stderr,"five.c/%d failed %s\n",__LINE__,#x); exit(2); } } while(0)
int main(void) {
    const char *names[]={"runs:1048577:16","skew:3000000:20"};
    int all=1;
    puts("name,case,input_fnv,bytes,encoded_fnv,restored");
    for(int i=0;i<2;i++) {
        int n=0;
        uint8_t *in=indep_make_input(names[i],&n),*out=malloc(2*n),*d=malloc(n);
        NEED(in && out && d);
        for(int k=0;k<VEC_NC18;k++) {
            int z=indep_reference.c18_compress(in,out,2*n,n,&VEC_C18[k],1);
            NEED(z>0);
            int restored=!indep_reference.c18_decompress(out,z,d,n,1) && !memcmp(in,d,n);
            all&=restored;
            printf("%s,%d,%016llx,%d,%016llx,%d\n",names[i],k,
                   (unsigned long long)indep_fnv(in,n),z,(unsigned long long)indep_fnv(out,z),restored);
        }
        free(in); free(out); free(d);
    }
    return all?0:1;
}

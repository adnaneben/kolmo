/* SPDX-License-Identifier: Apache-2.0 */
#include "pipeline.h"
#include "indep.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    char spec[96];
    size_t n,ref,rows=0,total=0,baseline=0,raw=0;
    uint64_t hash;
    puts("input\tfnv\tn\tc18\tadaptive_frame\tmode\tadaptive\tdelta");
    while (scanf("%95s %" SCNx64 " %zu %zu",spec,&hash,&n,&ref)==4) {
        int count;
        uint8_t *x=indep_make_input(spec,&count);
        assert(x && (size_t)count==n && indep_fnv(x,count)==hash);
        size_t a=p3_auto_enc_bytes(n),b=p3_auto_dec_bytes(n),z;
        void *work=malloc(a>b?a:b);
        uint8_t *frame=malloc(n+P3_HEADER),*out=malloc(n);
        assert(work && frame && out);
        assert(!p3_pack(x,n,frame,n+P3_HEADER,&z,work,a,4,7,0));
        assert(!p3_unpack(frame,z,out,n,work,b) && !memcmp(x,out,n));
        size_t size=z<n?z:n;
        printf("%s\t%016" PRIx64 "\t%zu\t%zu\t%zu\t%u\t%zu\t%ld\n",spec,hash,n,ref,z,
               frame[2],size,(long)size-(long)ref);
        total+=size; baseline+=ref; raw+=n; rows++;
        free(out); free(frame); free(work); free(x);
    }
    assert(feof(stdin) && rows==9);
    fprintf(stderr,"Large vectors: raw=%zu, reference=%zu, adaptive=%zu\n",raw,baseline,total);
}

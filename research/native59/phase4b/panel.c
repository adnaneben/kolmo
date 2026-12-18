/* SPDX-License-Identifier: Apache-2.0
 * The only code that calls the historical comparison implementation. */
#include "frame.h"
#include "indep.h"
#include "vectors_common.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv) {
    assert(argc==2);
    for(int i=0;i<2;i++) {
        int n;
        uint8_t *x;
        if(!i) {
            x=indep_make_input(argv[1],&n);
            if(!x) continue;
        } else {
            FILE *f=fopen(argv[1],"rb");
            assert(f && !fseek(f,0,SEEK_END));
            long end=ftell(f);
            assert(end>0 && end<=B4_MAX);
            n=(int)end; rewind(f);
            x=malloc(n);
            assert(x && fread(x,1,n,f)==(size_t)n);
            fclose(f);
        }
        size_t cap=b4_bound(n);
        uint8_t *frame=malloc(n*2u+1024),*d=malloc(n);
        assert(frame && d);
        int ref=indep_reference.c18_compress(x,frame,n*2u+1024,n,&VEC_C18[0],1);
        if(ref>0) assert(!indep_reference.c18_decompress(frame,ref,d,n,1) && !memcmp(d,x,n));
        else assert(ref==-3);
        int price=ref>0 && ref<n?ref:n;
        printf("%d,%016llx,%d,%d",n,(unsigned long long)indep_fnv(x,n),ref,price);
        for(int p=0;p<6;p++) {
            size_t z=b4_pack(x,n,frame,cap,p,4);
            assert(z && z<=cap && !b4_unpack(frame,z,d,n,2) && !memcmp(d,x,n));
            printf(",%zu,%zu,%016llx,",z,z<(size_t)n?z:(size_t)n,(unsigned long long)indep_fnv(frame,z));
            for(int j=0;j<n;j+=p?4194304:1048576) {
                int k=16+(j/(p?4194304:1048576))*8;
                printf("%c","RBDKLCHGM"[frame[k+3]]);
            }
        }
        puts(",1");
        free(x); free(frame); free(d);
        return 0;
    }
    return 1;
}

/* SPDX-License-Identifier: Apache-2.0
 * The only code that calls the historical comparison implementation.
 * Checks never sit inside assert(), so NDEBUG cannot remove the work or
 * turn the final column into an unearned 1. */
#include "frame.h"
#include "indep.h"
#include "vectors_common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define NEED(x) do { if(!(x)) { fprintf(stderr,"panel.c/%d failed %s\n",__LINE__,#x); exit(2); } } while(0)
int main(int argc,char **argv) {
    NEED(argc==2);
    for(int i=0;i<2;i++) {
        int n;
        uint8_t *x;
        if(!i) {
            x=indep_make_input(argv[1],&n);
            if(!x) continue;
        } else {
            FILE *f=fopen(argv[1],"rb");
            NEED(f && !fseek(f,0,SEEK_END));
            long end=ftell(f);
            NEED(end>0 && end<=B4_MAX);
            n=(int)end; rewind(f);
            x=malloc(n);
            NEED(x && fread(x,1,n,f)==(size_t)n);
            fclose(f);
        }
        size_t cap=b4_bound(n);
        uint8_t *frame=malloc(n*2u+1024),*d=malloc(n);
        NEED(frame && d);
        int ref=indep_reference.c18_compress(x,frame,n*2u+1024,n,&VEC_C18[0],1);
        int verified=ref>0?!indep_reference.c18_decompress(frame,ref,d,n,1) && !memcmp(d,x,n):ref==-3;
        NEED(verified);
        int price=ref>0 && ref<n?ref:n;
        printf("%d,%016llx,%d,%d",n,(unsigned long long)indep_fnv(x,n),ref,price);
        for(int p=0;p<6;p++) {
            size_t z=b4_pack(x,n,frame,cap,p,4);
            NEED(z && z<=cap);
            int restored=!b4_unpack(frame,z,d,n,2) && !memcmp(d,x,n);
            NEED(restored);
            verified&=restored;
            printf(",%zu,%zu,%016llx,",z,z<(size_t)n?z:(size_t)n,(unsigned long long)indep_fnv(frame,z));
            for(int j=0;j<n;j+=p?4194304:1048576) {
                int k=16+(j/(p?4194304:1048576))*8;
                printf("%c","RBDKLCHGM"[frame[k+3]]);
            }
        }
        printf(",%d\n",verified);
        free(x); free(frame); free(d);
        return 0;
    }
    return 1;
}

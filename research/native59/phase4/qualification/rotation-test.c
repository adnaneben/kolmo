/* SPDX-License-Identifier: Apache-2.0 */
#include "algo/kbz2.c"
#include <assert.h>
#include <stdio.h>

static unsigned sorts,frames;
static void emit(const void *x,size_t n) { assert(fwrite(x,1,n,stdout)==n); }
static void check(bz_sortws *s,uint8_t *src,int n,int encode) {
    int32_t *ptr=malloc(sizeof(*ptr)*(size_t)n);
    assert(ptr);
    int32_t origin=bz_sort(s,src,n,ptr);
    assert(origin>=0 && origin<n && ptr[origin]==0);
    emit(&origin,sizeof(origin));
    emit(ptr,sizeof(*ptr)*(size_t)n);
    free(ptr);
    ++sorts;
    if (encode) for(unsigned f=0;f<4;f++) {
        kbz2_params p={.level=f&1?9:1,.flags=f};
        uint8_t *out;
        size_t len;
        assert(!kbz2_encode(src,n,&p,&out,&len));
        emit(&len,sizeof(len));
        emit(out,len);
        free(out);
        ++frames;
    }
}

int main(void) {
    bz_sortws s={0};
    uint8_t *src=malloc(900000);
    assert(src);
    for(int n=1;n<=9;n++) for(unsigned pattern=0;pattern<(1u<<n);pattern++) {
        for(int i=0;i<n;i++) src[i]=(uint8_t)(((pattern>>i)&1)*255);
        check(&s,src,n,0);
    }
    int sizes[]={257,4096,99981,99982,899981,900000};
    uint32_t r=19;
    for(size_t i=0;i<sizeof sizes/sizeof *sizes;i++) {
        int n=sizes[i];
        for(int f=0;f<3;f++) {
            for(int j=0;j<n;j++) {
                r^=r<<13; r^=r>>17; r^=r<<5;
                src[j]=f==0?0:f==1?(uint8_t)(j%3):(uint8_t)r;
            }
            check(&s,src,n,1);
        }
    }
    sortws_free(&s);
    free(src);
    fprintf(stderr,"rotation cases=%u encoded streams=%u\n",sorts,frames);
}

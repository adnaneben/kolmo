/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
static int fail;
static void *alloc1(size_t n) { return --fail==0 ? NULL:malloc(n); }
static void *alloc2(size_t n,size_t m) { return --fail==0 ? NULL:calloc(n,m); }
#define malloc alloc1
#define calloc alloc2
#include "j.c"
#undef malloc
#undef calloc
static uint32_t s=17931;
static uint8_t rnd(void) { s=1664525*s+1013904223; return (uint8_t)(s>>24); }
int main(void){
    unsigned a=0,d=0,trunc=0,legal=0,rejected=0;
    static U x[70000],y[70000],z[144096],w[144096];
    int lens[]={0,1,6,7,8,15,31,127,255,512,1023,1024,4095,4096,4097,4099,8192,32769,65539};
    for(size_t row=0;row<sizeof lens/sizeof *lens;row++) for(int stride=0;stride<9;stride++){
        size_t n=lens[row];
        for(size_t i=0;i<n;i++) x[i]=stride==0?rnd():stride==1?0:
            i%stride==1?(U)(i/stride):i%stride==0?rnd():(U)(i%stride);
        fail=-1;
        size_t j=h4j_enc(x,n,z,2*n+4096);
        if(!j){ d++;continue; }
        a++;
        assert(h4j_enc(x,n,w,j)==j && !memcmp(z,w,j));
        memset(w,43,n);
        assert(!h4j_enc(x,n,w,j-1));
        for(int i=1;i<=2;i++){
            fail=i; assert(!h4j_enc(x,n,w,j));
            fail=i; assert(h4j_dec(z,j,w,n));
        }
        fail=-1;
        for(size_t i=0;i<n;i++) assert(w[i]==43);
        for(size_t i=0;i<j;i+=j/7+1){ assert(h4j_dec(z,i,w,n));trunc++; }
        assert(h4j_dec(z,j-1,w,n)); trunc++;
        assert(h4j_dec(z,j+1,w,n));
        for(size_t i=0;i<n;i++) assert(w[i]==43);
        assert(!h4j_dec(z,j,y,n) && !memcmp(x,y,n));
        for(int i=0;i<9;i++){
            size_t at=(uint32_t)rnd()*j/256;
            U flip=1u<<(i%8);
            z[at]^=flip;
            if(h4j_dec(z,j,w,n)) rejected++;
            else legal++;
            z[at]^=flip;
        }
    }
    printf("J1 accepts %u declines %u truncated_refused %u flips_refused %u flips_structural %u\n",
           a,d,trunc,rejected,legal);
    return 0;
}

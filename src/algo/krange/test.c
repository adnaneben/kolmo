/* Standalone KRange scalar tests. SPDX-License-Identifier: Apache-2.0 */
#include "krange.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { N = 131072 };
static uint8_t input[N], buf[2*N+128], again[2*N+128], out[N];
static unsigned cases;

static void check_ans(size_t n) {
    size_t z, t;
    assert(!krans_encode(input,n,buf,sizeof buf-1,&z));
    assert(!krans_decode(buf,z,out,n));
    assert(!memcmp(input,out,n));
    memset(again,0xff,z+1);
    assert(!krans_encode(input,n,again,z,&t));
    assert(z == t && !memcmp(buf,again,z) && again[z] == 0xff);
    if (z) {
        again[z-1] = 91;
        assert(krans_encode(input,n,again,z-1,&t) && !t && again[z-1]==91);
        assert(krans_decode(buf,z-1,out,n));
        if (z <= 96)
            for (size_t j=0;j<z;++j) assert(krans_decode(buf,j,out,n));
    }
    assert(krans_decode(buf,z+1,out,n));
}

static void check(size_t n) {
    check_ans(n);
    size_t z, t;
    assert(!krange_encode(input,n,buf,sizeof buf-1,&z));
    assert(!krange_decode(buf,z,out,n));
    assert(!memcmp(input,out,n));
    memset(again,0xff,z+1);
    assert(!krange_encode(input,n,again,z,&t));
    assert(z == t && !memcmp(buf,again,z) && again[z] == 0xff);
    if (z) {
        again[z-1] = 91;
        assert(krange_encode(input,n,again,z-1,&t) && !t && again[z-1]==91);
        assert(krange_decode(buf,z-1,out,n));
        if (z <= 96)
            for (size_t j=0;j<z;++j) assert(krange_decode(buf,j,out,n));
        buf[z-1] ^= 1;
        assert(krange_decode(buf,z,out,n));
        buf[z-1] ^= 1;
    }
    assert(krange_decode(buf,z+1,out,n));
    ++cases;
}

int main(void) {
    size_t z;
    assert(!krange_encode(NULL,0,NULL,0,&z) && z==0);
    assert(!krange_decode(NULL,0,NULL,0));
    assert(krange_encode(NULL,1,buf,sizeof buf,&z));
    assert(krange_decode(buf,3,out,1));
    assert(!krans_encode(NULL,0,NULL,0,&z) && !z);
    assert(!krans_decode(NULL,0,NULL,0));
    assert(krans_encode(NULL,1,buf,sizeof buf,&z));
    check(0);
    for (unsigned v=0;v<256;++v) {
        input[0]=(uint8_t)v;
        check(1);
        assert(buf[0]==v && !memcmp(buf+1,"\0\0\0\0",4));
    }
    uint32_t x=1729;
    for (unsigned mode=0;mode<6;++mode) {
        for (size_t i=0;i<N;++i) {
            x = x*1664525u+1013904223u;
            input[i]=(uint8_t)(mode==0?0:mode==1?255:mode==2?i:mode==3?i%7:
                              mode==4?(x>>24):(i%8192 ? 23 : x>>16));
        }
        for (size_t i=2;i<=64;++i) check(i);
        for (size_t i=128;i<=N;i*=2) check(i);
        if (mode<2) {
            assert(!krange_encode(input,N,buf,sizeof buf,&z));
            assert(z<128);
        }
    }
    /* Hand-computed stream for two equiprobable symbols. The encoder
     * processes 1 then 0 from state 2^23, ending at 0x02001000. */
    const uint8_t pair[]={1,0,1,128,16,2,0,16,0};
    input[0]=0; input[1]=1;
    assert(!krans_encode(input,2,buf,sizeof buf,&z));
    assert(z==sizeof pair && !memcmp(buf,pair,sizeof pair));
    buf[2]=0; assert(krans_decode(buf,z,out,2)); /* repeated symbol */
    buf[2]=1; buf[4]=0; assert(krans_decode(buf,z,out,2)); /* padded count */
    buf[4]=32; assert(krans_decode(buf,z,out,2)); /* oversubscribed */
    buf[4]=16; buf[5]=128; assert(krans_decode(buf,z,out,2)); /* state */
    for (unsigned k=2;k<=256;k++) {
        for (size_t i=0;i<1024;i++) input[i]=(uint8_t)(i%k);
        check_ans(1024);
    }
    /* A dominant symbol and many minimum-frequency symbols, at either
     * end of the alphabet. Vary the alphabet bitmap population too. */
    for (unsigned heavy=0;heavy<2;heavy++) {
        memset(input,heavy*255,N);
        for (unsigned i=0;i<256;i++) input[i]=(uint8_t)i;
        check_ans(N);
        buf[1]=0; assert(krans_decode(buf,1024,out,N));
    }
    printf("KRange and rANS: %u cases passed\n",cases);
}

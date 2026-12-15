/* SPDX-License-Identifier: Apache-2.0
 * Exercising the private D2 unit only. No product votes. */
#include "d2.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(void){
    unsigned successes=0, flips=0, alternate=0, cuts=0;
    uint8_t x[8192*8],coded[2*sizeof x+4097],copy[sizeof x+1],bad[sizeof coded];
    for(int test=0;test<8;test++){
        unsigned w=(test%3==0?2:test%3==1?4:8),n=8192*w;
        uint64_t step=test?11319:17,value=875;
        for(unsigned i=0;i<n/w;i++){
            if(i==131 || i==260 || i==388 || i==7776)step+=test*19u;
            if(test==7 && i%13==2)step++;
            value+=step;
            put(x+i*w,value,w);
        }
        for(int level=8;level<=10;level++){
            const unsigned cap=n*2+4096;
            coded[cap]=0x5a;
            int64_t z=d2_encode(x,n,coded,cap,level);
            assert(z>=0 && coded[cap]==0x5a);
            printf("case=%d level=%d result=%lld probe=%zu\n",test,level,(long long)z,d2_stat(4));
            if(!z)continue;
            successes++;
            assert(d2_encode(x,n,bad,cap-1,level)==-3);
            copy[n]=0x33;
            assert(d2_decode(coded,z,copy,n,65536)==n && !memcmp(x,copy,n));
            assert(d2_decode(coded,z,copy,n,65535)==-12);
            assert(d2_decode(coded,z,copy,n-1,65536)<0);
            for(size_t i=0;i<(size_t)z;i++){
                assert(d2_decode(coded,i,copy,n,65536)<0);
                cuts++;
                for(int b=0;b<8;b++){
                    memcpy(bad,coded,z);
                    bad[i]^=1u<<b;
                    assert(d2_decode(bad,z,copy,n,65536)<0);
                    flips++;
                    if(i+4<(size_t)z){
                        put(bad+z-4,crc(bad,z-4),4);
                        int64_t rc=d2_decode(bad,z,copy,n,65536);
                        if(rc>=0){assert(rc==n && !memcmp(copy,x,n));alternate++;}
                    }
                }
                assert(copy[n]==0x33);
            }
        }
    }
    /* Truncated, overlong, maximal and overflowing unsigned integers. */
    for(unsigned b=0;b<64;b++){
        uint64_t values[2]={UINT64_C(1)<<b,(UINT64_C(1)<<b)-1};
        for(unsigned j=0;j<2;j++){
            uint64_t a;
            size_t z=writev(coded,values[j]);
            const uint8_t *p=coded;
            assert(readv(&p,coded+z,&a)&&p==coded+z&&a==values[j]);
            p=coded;
            assert(!readv(&p,coded+z-1,&a));
        }
    }
    uint64_t y=0;
    const uint8_t *p=coded;
    memset(coded,255,11);
    assert(!readv(&p,coded+11,&y));
    p=coded; coded[1]=0;
    assert(!readv(&p,coded+2,&y));
    p=coded;
    assert(readv(&p,coded+writev(coded,UINT64_MAX),&y) && y==UINT64_MAX);
    printf("successful=%u cuts=%u flips=%u same_output_aliases=%u\n",successes,cuts,flips,alternate);
    assert(successes);
    return 0;
}

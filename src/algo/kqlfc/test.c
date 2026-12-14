#include "kqlfc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t src[65537], encoded[100000], again[100000], restored[65537];
static void check(size_t n) {
    size_t z, w;
    assert(!kqlfc_encode(src, n, encoded, n+n/2, &z));
    assert(z <= n+n/2);
    assert(!kqlfc_encode(src, n, again, z, &w));
    assert(z == w && !memcmp(encoded, again, z));
    assert(!kqlfc_decode(encoded, z, restored, n));
    assert(!memcmp(src, restored, n));
    if (z) {
        assert(kqlfc_encode(src, n, again, z-1, &w) && !w);
        assert(kqlfc_decode(encoded, z, restored, n-1));
        assert(kqlfc_decode(encoded, z-1, restored, n));
    }
    if (z < 50)
        for (size_t k = 0; k < z; ++k) assert(kqlfc_decode(encoded, k, restored, n));
}
/* Independent slow ordering check: remove by search, insert by comparison,
 * no per-band boundaries. Verify the packet representation at the same time. */
static unsigned band(unsigned v) {
    return (v>=1)+(v>=2)+(v>=4)+(v>=8)+(v>=16)+(v>=32)+(v>=64)+(v>=128);
}
static void oracle(size_t n) {
    uint8_t order[256], heat[256]={0};
    for (unsigned j=0;j<256;++j) order[j]=(uint8_t)j;
    size_t q=0,z=0;
    unsigned pairs=0,runs=0;
    for (size_t i=0;i<n;) {
        uint8_t x=src[i];
        size_t start=i++;
        while (i<n && src[i]==x) ++i;
        size_t len=i-start;
        unsigned r=0;
        while (order[r]!=x) ++r;
        again[q++]=(uint8_t)r;
        if (len>=2) {
            again[q++]=0;
            if (len>=3 || pairs<3) {
                size_t v=len-2;
                if (pairs>=3) {again[q++]=0; --v;}
                while (v>=128) {again[q++]=(uint8_t)(128+v%128);v/=128;}
                again[q++]=(uint8_t)v;
            }
            if (len==2) {if (pairs<6) ++pairs;}
            else if (pairs) --pairs;
        }
        if (++runs%128==0) for (unsigned k=0;k<256;++k) heat[k]/=2;
        unsigned h=heat[x]+(len>8?8u:(unsigned)len);
        heat[x]=(uint8_t)(h>255?255:h);
        if (r) {
            uint8_t old=order[0];
            for (unsigned k=r;k>1;--k) order[k]=order[k-1];
            order[0]=x;
            unsigned j=1;
            while (j<255 && band(heat[order[j+1]])>band(heat[old])) {
                order[j]=order[j+1];
                ++j;
            }
            order[j]=old;
        }
    }
    assert(!kqlfc_encode(src,n,encoded,sizeof encoded,&z));
    assert(z==q && !memcmp(again,encoded,q));
    check(n);
}
int main(void) {
    size_t w;
    assert(!kqlfc_encode(NULL,0,NULL,0,&w) && !w);
    assert(!kqlfc_decode(NULL,0,NULL,0));
    assert(kqlfc_encode(NULL,1,encoded,1,&w));
    assert(kqlfc_decode(NULL,1,restored,1));
    const uint8_t bad[] = {2,0,128,0};
    assert(kqlfc_decode(bad,sizeof bad,restored,256));
    const uint8_t bad2[] = {2,0,0,0};
    assert(kqlfc_decode(bad2,sizeof bad2,restored,3));
    memset(encoded,255,32);
    encoded[1] = 0;
    assert(kqlfc_decode(encoded,32,restored,sizeof restored));
    for (unsigned n=0,count=1; n<=8; ++n,count*=3) {
        for (unsigned i=0; i<count; ++i) {
            unsigned v=i;
            for(unsigned j=0;j<n;++j) {src[j]=(uint8_t)(v%3);v/=3;}
            check(n);
        }
    }
    memset(src, 0, sizeof src);
    size_t lens[]={1,2,3,129,130,131,16385,16386,65537};
    for(size_t i=0;i<sizeof lens/sizeof *lens;++i) check(lens[i]);
    for(size_t i=0;i<sizeof src;++i) src[i]=(uint8_t)(i/2);
    check(sizeof src);
    uint32_t seed=7;
    for(size_t i=0;i<sizeof src;++i) {
        seed=seed*1664525u+1013904223u;
        src[i]=(uint8_t)(seed>>24);
    }
    check(sizeof src);
    oracle(sizeof src);
    for (size_t i=0;i<sizeof src;++i) src[i]=(uint8_t)(i/2);
    oracle(sizeof src);
    assert(!kqlfc_encode(src,sizeof src,encoded,sizeof encoded,&w));
    assert(w==sizeof src+3); /* Only the first three pairs cost an extra byte. */
    const uint8_t prefix[]={0,0,1,1,2,2};
    memcpy(src,prefix,sizeof prefix);
    const size_t lengths[]={2,3,4,129,130,131,16386,16387};
    for (size_t j=0;j<sizeof lengths/sizeof *lengths;++j) {
        memset(src+6,3,lengths[j]);
        oracle(6+lengths[j]);
    }
    for (size_t i=0;i<sizeof src;) {
        seed=seed*1664525u+1013904223u;
        size_t n=1+(seed%5);
        if (n>sizeof src-i) n=sizeof src-i;
        memset(src+i,(seed>>24)&15,n);
        i+=n;
    }
    oracle(sizeof src);
    puts("KQLFC scalar tests passed");
}

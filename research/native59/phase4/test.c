/* SPDX-License-Identifier: Apache-2.0 */
#include "filters.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned trials,mask,filters;
static uint32_t digest=2166136261u,seed;
static uint32_t next(void) {
    seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
    return seed;
}
static void fill(uint8_t *x,size_t n,unsigned family) {
    seed=173;
    for (size_t i=0;i<n;i++) {
        uint8_t b=(uint8_t)(next()>>24);
        switch (family) {
        case 0: x[i]=0; break;
        case 1: x[i]=b; break;
        case 2: x[i]=i%16<12?(uint8_t)((i>>4)+i):b; break;
        case 3: x[i]=i>=79 && i%313>=90?x[i-79]:b; break;
        case 4: x[i]=(uint8_t)(b&3); break;
        case 5: x[i]=i%16<12?0:b; break;
        default: x[i]=i%16<12?(uint8_t)(i%16):b;
        }
    }
}
static void try_one(const uint8_t *x,size_t n,unsigned f,unsigned c,unsigned k) {
    size_t cap=n+P3_HEADER,t=0,z=0;
    size_t a=f==4?p3_auto_enc_bytes(n):p3_enc_bytes(n);
    size_t b=f==4?p3_auto_dec_bytes(n):p3_dec_bytes(n);
    uint8_t *y=malloc(cap+1),*out=malloc(n+1);
    void *e=malloc(a+!a),*d=malloc(b+!b);
    assert(y && out && e && d);
    y[cap]=123; out[n]=42;
    assert(!p3_pack(x,n,y,cap,&z,e,a,f,c,k) && z<=cap && z>=24 && y[cap]==123);
    assert(!p3_unpack(y,z,out,n,d,b) && !memcmp(x,out,n) && out[n]==42);
    mask|=1u<<(y[2]>>3); filters|=1u<<(y[2]&7);
    for (size_t i=0;i<z;i++) digest=(digest^y[i])*16777619u;
    uint8_t *exact=malloc(z);
    assert(exact && !p3_pack(x,n,exact,z,&t,e,a,f,c,k) && z==t && !memcmp(y,exact,z));
    assert(p3_pack(x,n,exact,z-1,&t,e,a,f,c,k) && !t);
    if (a) assert(p3_pack(x,n,exact,z,&t,e,a-1,f,c,k) && !t);
    if (b && f==4) assert(p3_unpack(y,z,out,n,d,b-1));
    assert(p3_unpack(y,z-1,out,n,d,b));
    y[z]=0;
    assert(p3_unpack(y,z+1,out,n,d,b));
    for (size_t i=0;i<24;i+=4) {
        y[i+3]^=128;
        assert(p3_unpack(y,z,out,n,d,b));
        y[i+3]^=128;
    }
    if (z>24) {
        size_t at=24+(next()%(z-24));
        y[at]^=(uint8_t)(1u<<(next()%8));
        int rc=p3_unpack(y,z,out,n,d,b);
        assert(out[n]==42 && (rc || !memcmp(x,out,n)));
    }
    free(exact); free(y); free(out); free(e); free(d);
    ++trials;
}
int main(int argc,char **argv) {
    int tiny=argc>1 && !strcmp(argv[1],"--tiny");
    size_t sizes[]={0,1,2,7,8,9,31,32,33,34,63,257,511,512,513,2048,4099,16385,65539,131073};
    assert(p3_auto_enc_bytes(P3_LIMIT)==686u<<20);
    assert(p3_auto_dec_bytes(P3_LIMIT)==560u<<20);
    assert(p3_enc_bytes(P3_LIMIT)==784u<<20);
    assert(p3_dec_bytes(P3_LIMIT)==640u<<20);
    assert(p3_enc_bytes(P3_LIMIT+1)==SIZE_MAX && p3_dec_bytes(SIZE_MAX)==SIZE_MAX);
    for (unsigned i=0;i<sizeof sizes/sizeof *sizes;i++) {
        size_t n=sizes[i];
        if (tiny && n>4099) break;
        uint8_t *x=malloc(n+1),*res=malloc(n+9),*y=malloc(n+1);
        void *hash=malloc(p3_hash_bytes(n));
        assert(x && res && y && hash);
        for (unsigned family=0;family<7;family++) {
            fill(x,n,family);
            size_t m=p3_copies(x,n,res,hash);
            if (m) assert(m<n && !p3_expand(res,m,y,n) && !memcmp(x,y,n));
            for (unsigned step=2;step<=64 && step<=n;step*=2) {
                m=p3_lanes(x,n,res,step);
                assert(m>n && m<=n+9 && !p3_weave(res,m,y,n) && !memcmp(x,y,n));
            }
            if (tiny) {
                try_one(x,n,4,family%2?5:0,0);
                if (n==4099) for (unsigned c=0;c<=7;c++) try_one(x,n,c%4,c,0);
            } else if (n<=4099) {
                for (unsigned f=0;f<=4;f++)
                    for (unsigned c=0;c<=7;c++) try_one(x,n,f,c,0);
            } else {
                for (unsigned k=14;k<=16;k+=2) try_one(x,n,0,0,k);
                try_one(x,n,4,5,0);
                try_one(x,n,4,0,0);
            }
        }
        free(hash); free(y); free(res); free(x);
    }
    if (!tiny) assert(mask==0x15f && filters==15);
    printf("%u trials, modes %02x, filters %02x, hash %08x\n",trials,mask,filters,digest);
}

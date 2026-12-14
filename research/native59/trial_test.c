/* SPDX-License-Identifier: Apache-2.0 */
#include "trial.h"
#include "compact.h"
#include "kbwt/kbwt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned seen, cases;
static uint32_t hash=2166136261u;

static void exercise(size_t n,unsigned family) {
    size_t enc=n59_enc_bytes(n),dec=n59_dec_bytes(n),cap=n+N59_HEADER;
    uint8_t *x=malloc(n+1),*y=malloc(n+1),*frame=malloc(cap+1);
    void *e=malloc(enc+!enc),*d=malloc(dec+!dec);
    assert(x && y && frame && e && d);
    uint32_t seed=37;
    for(size_t i=0;i<n;i++) {
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        x[i]=(uint8_t)(family==0?0:family==1?i:family==2?seed&3:
                      family==3?seed:"a short phrase, repeated."[i%25]);
    }
    size_t best=cap;
    for(unsigned j=0;j<=11;j++) {
        unsigned mask=j==11?N59_ALL:j==10?0:1u<<j;
        size_t z=0,t=0;
        frame[cap]=92; y[n]=73;
        assert(!n59_pack(x,n,frame,cap,&z,e,enc,mask));
        assert(z<=cap && z>=N59_HEADER && frame[cap]==92);
        assert(frame[3]==8 || j==11 || frame[3]==(j<8?j:j+2));
        if(j==11) assert(z==best);
        if(z<best) best=z;
        seen|=1u<<frame[3];
        for(size_t i=0;i<z;i++) hash=(hash^frame[i])*16777619u;
        assert(!n59_unpack(frame,z,y,n,d,dec) && y[n]==73 && !memcmp(x,y,n));
        assert(n59_unpack(frame,z-1,y,n,d,dec));
        frame[z]=0;
        assert(n59_unpack(frame,z+1,y,n,d,dec));
        for(unsigned i=0;i<N59_HEADER;i+=4) {
            frame[i+3]^=128;
            assert(n59_unpack(frame,z,y,n,d,dec));
            frame[i+3]^=128;
        }
        if(j==11) {
            uint8_t *expected=malloc(z);
            assert(expected);
            memcpy(expected,frame,z);
            memset(frame,0,z);
            assert(!n59_pack(x,n,frame,z,&t,e,enc,mask) && z==t);
            assert(!memcmp(expected,frame,z));
            free(expected);
            assert(n59_pack(x,n,frame,z-1,&t,e,enc,mask) && t==0);
            if(enc) assert(n59_pack(x,n,frame,cap,&t,e,enc-1,mask) && t==0);
            if(dec) assert(n59_unpack(frame,z,y,n,d,dec-1));
        }
        ++cases;
    }
    free(x); free(y); free(frame); free(e); free(d);
}
static void inverse_check(void) {
    uint8_t src[8],dst[8],copy[8],work[32];
    for (unsigned n=1,count=3;n<=8;n++,count*=3) {
        for (unsigned i=0;i<count;i++) {
            unsigned v=i;
            for (unsigned j=0;j<n;j++,v/=3)
                src[j]=(uint8_t[]){0,7,255}[v%3];
            for (unsigned p=1;p<=n;p++) {
                memcpy(copy,src,n);
                int rc=kbwt_inverse_work(src,n,p,dst,work,4*n);
                assert(n59_invert(copy,n,p,work,4*n)==rc);
                if (!rc) assert(!memcmp(dst,copy,n));
            }
        }
    }
}
int main(void) {
    inverse_check();
    const size_t sizes[]={0,1,2,3,4,7,8,9,15,16,31,64,129,259,511,1024,2048,2049,4097,65536,65537};
    assert(n59_enc_bytes(SIZE_MAX)==SIZE_MAX && n59_dec_bytes(N59_MAX+1)==SIZE_MAX);
    assert(n59_enc_bytes(N59_MAX)==686u*1024*1024 && n59_dec_bytes(N59_MAX)==560u*1024*1024);
    size_t z;
    uint8_t empty[24];
    assert(!n59_pack(NULL,0,empty,24,&z,NULL,0,N59_ALL) && z==24);
    assert(!n59_unpack(empty,z,NULL,0,NULL,0));
    for(unsigned i=0;i<sizeof sizes/sizeof *sizes;i++)
        for(unsigned family=0;family<5;family++) exercise(sizes[i],family);
    assert(seen==3583);
    printf("%u trials, modes %03x, hash %08x\n",cases,seen,hash);
}

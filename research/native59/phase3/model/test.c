/* SPDX-License-Identifier: Apache-2.0 */
#include "model.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { N=262197, CAP=8*N+8192 };
static uint8_t in[N],out[N+2],code[CAP],again[CAP];
static uint32_t sig=2166136261u;
static unsigned cases;
static void *work;
static size_t bytes;
static void verify(size_t n,unsigned variant,int all) {
    size_t len=0,z=0;
    assert(!p3_model_encode(in,n,code,CAP,&len,work,bytes,variant));
    memset(out,0xa7,n+2);
    assert(!p3_model_decode(code,len,out+1,n,work,bytes,variant));
    assert(out[0]==0xa7 && out[n+1]==0xa7 && !memcmp(in,out+1,n));
    if (all && len) {
        assert(!p3_model_encode(in,n,again,len,&z,work,bytes,variant));
        assert(z==len && !memcmp(again,code,z));
        assert(p3_model_encode(in,n,again,len-1,&z,work,bytes,variant) && !z);
        assert(p3_model_decode(code,len-1,out,n,work,bytes,variant));
        assert(p3_model_decode(code,len+1,out,n,work,bytes,variant));
        code[len-1]^=1;
        assert(p3_model_decode(code,len,out,n,work,bytes,variant));
        code[len-1]^=1;
    }
    for (size_t i=0;i<len;i++) sig=(sig^code[i])*16777619u;
    cases++;
}
int main(int argc,char **argv) {
    int full=argc==2 && !strcmp(argv[1],"full");
    bytes=p3_model_bytes(); work=malloc(bytes);
    assert(work && bytes<=1u<<20);
    size_t z;
    assert(p3_model_encode(in,1,code,CAP,&z,work,bytes-1,0));
    assert(p3_model_encode(in,1,code,CAP,&z,(uint8_t *)work+1,bytes,0));
    assert(p3_model_encode(in,1,code,CAP,&z,work,bytes,2));
    assert(p3_model_decode(code,0,out,1,work,bytes-1,0));
    assert(p3_model_decode(code,1,out,0,work,bytes,0));
    assert(p3_model_decode((uint8_t[]){1,2,2,0,0,0,0},7,out,3,work,bytes,0));
    assert(p3_model_encode(in,SIZE_MAX,code,CAP,&z,work,bytes,0));
    const unsigned sizes[]={0,1,2,3,7,8,15,255,256,257,4097,
                             131071,131072,131073,262144,N};
    for (unsigned v=0;v<=1;v++) {
        for (unsigned f=0;f<7;f++) {
            uint32_t x=73;
            for (unsigned i=0;i<(full?N:4097);i++) {
                x^=x<<13; x^=x>>17; x^=x<<5;
                in[i]=(uint8_t)(f==0?0:f==1?i:f==2?x&3:f==3?x:
                          f==4?(i/1000)%3:f==5?(i%4096==33?x:7):
                          (i<=131072?255:i%17));
            }
            for (unsigned j=0;j<sizeof sizes/sizeof *sizes;j++) {
                unsigned n=sizes[j];
                if (full || n<=4097) verify(n,v,n<=257);
            }
        }
        /* First run spans the first boundary. The second boundary
         * both starts a run and changes the active alphabet. */
        memset(in,99,N);
        for (unsigned i=131074;i<N;i+=4095) in[i]=(uint8_t)i;
        in[262143]=99; in[262144]=7;
        verify(N,v,1);
        memset(in,0,N);
        in[0]=in[N-1]=1;
        verify(N,v,1); /* a complete chunk with no run start */
        if (full) for (unsigned n=1,m=3;n<=7;n++,m*=3)
            for (unsigned p=0;p<m;p++) {
                for (unsigned i=0,a=p;i<n;i++,a/=3) in[i]=(uint8_t)(a%3);
                verify(n,v,0);
            }
    }
    printf("model: %u checks, workspace %zu, hash %08x\n",cases,bytes,sig);
    free(work);
}

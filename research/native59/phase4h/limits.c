/* SPDX-License-Identifier: Apache-2.0
 * Run the private integrated reader against prior recorded bytes and its own output.
 * No caller-visible bytes until the whole message and all lengths validate. */
#include "kolmo.h"
#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
extern int64_t h4_system(const unsigned char*,size_t,unsigned char*,size_t,const kolmo_params*,int,int);
typedef unsigned char Byte;
static int64_t restore(const Byte *f,size_t z,Byte *out,size_t n,size_t cap,uint64_t budget) {
    Byte *stage=malloc(cap+1); assert(stage);
    stage[cap]=67;
    kolmo_decode_limits lim={0}; lim.max_memory=budget; lim.max_output_bytes=n;
    int64_t rc=kolmo_decompress_limited(f,z,stage,cap,1,&lim);
    assert(stage[cap]==67);
    if(rc>=0){
        assert((size_t)rc==n && n<=cap && kolmo_frame_size(f,z)==(int64_t)z);
        memcpy(out,stage,n);
    }
    free(stage);return rc;
}
int main(int argc,char **argv) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
#endif
    assert(argc==2);
    size_t n=strtoul(argv[1],NULL,10); assert(n>0 && n<=(2u<<20));
    size_t cap=2*n+4096;
    Byte *x=malloc(n),*f=malloc(cap+1),*out=malloc(n);
    assert(x && f && out && fread(x,1,n,stdin)==n);
    kolmo_params p={0}; assert(!kolmo_params_for_level(9,&p));
    p.threads=1; p.mem_limit=(1u<<30);
    int64_t z=h4_system(x,n,f,cap,&p,9,1);
    assert(z>53 && z<=(int64_t)cap && f[44]==50);
    int64_t declared=kolmo_decode_memory(f,z); assert(declared>1);
    assert(restore(f,z,out,n,n,declared)==(int64_t)n && !memcmp(out,x,n));
    memset(out,69,n);
    int64_t mem=restore(f,z,out,n,n,declared-1);
    int64_t dst=restore(f,z,out,n,n-1,declared);
    int64_t truncated=restore(f,z-1,out,n,n,declared);
    f[z]=0;
    int64_t tail=restore(f,z+1,out,n,n,declared);
    f[52]^=128;
    int64_t bad=restore(f,z,out,n,n,declared);
    f[52]^=128;
    assert(mem==KOLMO_ERR_MEMORY && dst<0 && truncated<0 && tail<0 && bad<0);
    for(size_t i=0;i<n;i++) assert(out[i]==69);
    assert(restore(f,z,out,n,n,declared)==(int64_t)n && !memcmp(out,x,n));
    fprintf(stderr,"%lld %lld %lld %lld %lld %lld\n",(long long)declared,(long long)mem,
            (long long)dst,(long long)truncated,(long long)tail,(long long)bad);
    assert(fwrite(f,1,z,stdout)==(size_t)z && fwrite(out,1,n,stdout)==n);
    free(x); free(f); free(out);
}

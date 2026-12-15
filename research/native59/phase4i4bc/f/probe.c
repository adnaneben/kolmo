/* SPDX-License-Identifier: Apache-2.0
 * ASan harness. Link with TC compiled using -Dcalloc=f_alloc -Dfree=f_release.
 * No product code or allocation ticket is replaced outside that object.
 */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef NDEBUG
#error enable assertions
#endif
typedef uint8_t B;
extern size_t tc_enc(const B *,size_t,B *,size_t,int);
extern int tc_dec(const B *,size_t,B *,size_t);
enum { GUARD=29, MAX_N=65541, CAP=4*MAX_N+4096 };
static B wire[CAP+1], raw[MAX_N], test[CAP+1];
static int deny;
static size_t requests, bytes;
static void *active;

void *f_alloc(size_t n, size_t unit) {
    assert(n && unit && n<=SIZE_MAX/unit && !active);
    ++requests;
    bytes+=n*unit;
    return active=deny ? NULL : calloc(n,unit);
}
void f_release(void *p) {
    if (!p) return;
    assert(p==active);
    free(p);
    active=NULL;
}

/* Exactly sized input gives an ASan red zone immediately after the final byte.
 * The output has a separate canary on both sides and is initially 0xa7.
 */
static size_t run(size_t n,int mode,int op,const B *src,size_t len,size_t limit) {
    B *copy=malloc(len), *mem=malloc(limit+2*GUARD);
    assert(copy && mem);
    memcpy(copy,src,len);
    memset(mem,167,limit+2*GUARD);
    B *out=mem+GUARD;
    requests=bytes=0;
    deny=(op==3 || op==6);
    size_t size=0;
    int code=0;
    if (op<5) {
        size=tc_enc(copy,len,out,limit,mode);
        assert(size<=limit);
    } else {
        code=tc_dec(copy,len,out,limit);
    }
    assert(!active && !memcmp(copy,src,len));
    for (int i=0;i<GUARD;i++)
        assert(mem[i]==167 && out[limit+i]==167);
    size_t touched=0;
    for (size_t i=0;i<limit;i++) touched+=out[i]!=167;
    if (op==0 && size) memcpy(wire,out,size);
    printf("%zu %d %d %zu %zu %zu %d %zu %zu %zu\n",
           n,mode,op,len,limit,size,code,requests,bytes,touched);
    size_t payload=op<5 ? size : code ? 0 : limit;
    assert(fwrite(out,1,payload,stdout)==payload);
    assert(!fflush(stdout));
    free(mem);
    free(copy);
    return size;
}

int main(void) {
#ifdef __APPLE__
    assert(pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0)==0);
#endif
    size_t sizes[]={1,3,4,17,1025,4093,32780,65541};
    for (size_t c=0;c<sizeof sizes/sizeof *sizes;c++) {
        size_t n=sizes[c];
        assert(fread(raw,1,n,stdin)==n);
        for (int mode=0;mode<=1;mode++) {
            size_t z=run(n,mode,0,raw,n,4*n+4096);
            assert(z>=5 && z<=CAP);
            run(n,mode,1,raw,n,z);
            run(n,mode,2,raw,n,z-1);
            run(n,mode,3,raw,n,z);
            run(n,mode,4,raw,n,z);
            run(n,mode,5,wire,z,n);
            run(n,mode,6,wire,z,n);
            wire[z]=0;
            run(n,mode,7,wire,z+1,n);
            run(n,mode,8,wire,z-1,n);
            memcpy(test,wire,z);
            test[0]=0xff;
            run(n,mode,9,test,z,n);
            run(n,mode,10,wire,z,n-1);
            memcpy(test,wire,z);
            test[1]^=128;
            run(n,mode,11,test,z,n);
            memcpy(test,wire,z);
            test[z-1]^=1;
            run(n,mode,12,test,z,n);
        }
    }
    assert(getchar()==EOF && !ferror(stdin));
    return 0;
}

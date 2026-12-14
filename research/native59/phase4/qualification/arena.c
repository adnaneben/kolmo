/* SPDX-License-Identifier: Apache-2.0
 * Exact automatic allocations and live relocation witness, untimed. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif
#include "pipeline.h"
#ifdef P4_COMPARE_ARENA
#include "parallel.h"
#endif
#include "sort/sort.h"
#include "model/model.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>

#ifdef NDEBUG
#error "The checks must run"
#endif

typedef struct { unsigned char *base,*start; size_t total,slack; } arena;

static arena allocate(size_t size) {
    long page = sysconf(_SC_PAGESIZE);
    assert(page>0 && !(size%8));
    size_t p=(size_t)page, slack=(p-size%p)%p;
    size_t total=size+slack+2*p;
    unsigned char *ptr=mmap(NULL,total,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    assert(ptr!=MAP_FAILED);
    assert(!mprotect(ptr,p,PROT_NONE));
    assert(!mprotect(ptr+total-p,p,PROT_NONE));
    memset(ptr+p,0x6b,size+slack); /* Fault in the complete request. */
    return (arena){ptr,ptr+p+slack,total,slack};
}

static void release(arena a) {
    for (size_t i=1;i<=a.slack;++i) assert(a.start[-(ptrdiff_t)i]==0x6b);
    assert(!munmap(a.base,a.total));
}

static size_t maxrss(void) {
    struct rusage usage;
    assert(!getrusage(RUSAGE_SELF,&usage));
#ifdef __APPLE__
    return (size_t)usage.ru_maxrss;
#else
    return (size_t)usage.ru_maxrss*1024;
#endif
}

static uint32_t u32(const uint8_t *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}

int main(int argc,char **argv) {
    assert(argc==2);
    int sampled=!strcmp(argv[1],"sampled");
#ifdef P4_COMPARE_ARENA
    assert(!strcmp(argv[1],"compare"));
#else
    assert(sampled || !strcmp(argv[1],"plain"));
#endif
    size_t n=P3_LIMIT,a=p3_auto_enc_bytes(n);
    size_t b=sampled?p3_sampled_dec_bytes(n):p3_auto_dec_bytes(n);
    assert(a==(686u<<20) && b==(560u<<20)+sampled*17u*1024);
    assert(p3_auto_enc_bytes(n+1)==SIZE_MAX && p3_auto_dec_bytes(n+1)==SIZE_MAX);
    assert(p3_sampled_dec_bytes(n+1)==SIZE_MAX && p3_sort_bytes((uint32_t)n+1)==SIZE_MAX);

    /* Restrict to 16 symbols so the adaptive coder really invokes the
     * transform. A nearby 128 KiB repeat survives the hash-table churn. */
    uint8_t *x=malloc(n),*frame=malloc(n+P3_HEADER);
    assert(x && frame);
    uint32_t seed=123456789;
    const size_t pivot=n*7/8-65536;
    for(size_t i=0;i<pivot;i++) {
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        x[i]=(uint8_t)(seed&15u);
    }
    for(size_t i=pivot;i<n;i++) x[i]=x[i-131072];
    memset(frame,0x53,n+P3_HEADER);

#ifdef P4_COMPARE_ARENA
    assert(p4_compare_bytes(n+1)==SIZE_MAX);
    a=p4_compare_bytes(n);
    assert(a==(814u<<20)+P3_HEADER);
#endif
    arena e=allocate(a);
    size_t z=1;
#ifdef P4_COMPARE_ARENA
    #define PACK(bytes) p4_compare(x,n,frame,n+P3_HEADER,&z,e.start,(bytes))
#else
    #define PACK(bytes) (sampled?p3_pack_sampled(x,n,frame,n+P3_HEADER,&z,e.start,(bytes),7,0): \
                    p3_pack(x,n,frame,n+P3_HEADER,&z,e.start,(bytes),4,7,0))
#endif
    assert(PACK(a-1)!=0 && !z);
    assert(!PACK(a));
#ifdef P4_COMPARE_ARENA
    /* Scratch belongs to the last attempt. The selected frame can come
     * from the other attempt, so do not infer a relocation witness. */
    assert(z<n && !memcmp(frame,"N4",2));
    size_t m=u32(frame+8);
    const char *literal="NA", *relocated="NA";
#else
    assert(z<n && frame[2]==(1u+128u*sampled) && !frame[3]);
    size_t m=u32(frame+8),core=p3_sort_bytes((uint32_t)m);
    if (core<p3_model_bytes()) core=p3_model_bytes();
    /* Mirror both tests in pack() at the cap, where bound(n)==n. */
    assert(m>n/2 && m<=7*n/8 && a-n<m+core && a-m>=m+core);
    /* The retained literals are still in the relocated range, untouched
     * by sorting or entropy coding. Confirm the actual bytes there. */
    const uint8_t *pre=e.start+a-m;
    size_t lit=u32(pre);
    assert(lit>4 && lit<m && lit-4<=n && !memcmp(pre+4,x,lit-4));
    char literal[32];
    snprintf(literal,sizeof literal,"%zu",lit-4);
    const char *relocated="1";
#endif
    size_t enc_peak=maxrss();
    release(e);

    uint8_t *y=malloc(n);
    assert(y);
    memset(y,0x93,n);
    arena d=allocate(b);
    assert(p3_unpack(frame,z,y,n,d.start,b-1)!=0);
    assert(!p3_unpack(frame,z,y,n,d.start,b));
    assert(!memcmp(x,y,n));
    size_t dec_peak=maxrss();
    release(d);
    printf("%s\t%zu\t%zu\t%s\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%s\t1\t1\n",
           argv[1],n,m,literal,z,a,b,a+2*n+P3_HEADER,b+3*n+P3_HEADER,enc_peak,dec_peak,relocated);
    free(x); free(y); free(frame);
    return 0;
}

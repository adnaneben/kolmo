/* SPDX-License-Identifier: Apache-2.0
 * Resource-only trial. Disjoint private buffers; never entered by the product.
 * The meter sees only the primitive objects compiled with -Dmalloc=... etc.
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
#include <pthread.h>
#include "../../../phase4g/memory/grant.h"

#ifdef NDEBUG
#error assertions required
#endif

typedef uint8_t Byte;
typedef size_t (*Pack)(const Byte *,size_t,Byte *,size_t);
typedef int (*Read)(const Byte *,size_t,Byte *,size_t);
#define DECL(name) size_t name##_enc(const Byte *,size_t,Byte *,size_t); \
                   int name##_dec(const Byte *,size_t,Byte *,size_t)
DECL(e1);
DECL(e2);
DECL(i4c);
enum { N=65549, STACK=2<<20, EXTRA=1<<16, WORK=4194332, MAX_JOBS=10 };
typedef struct {
    char name[4];
    Pack pack;
    Read read;
    size_t work;
} Codec;
static const Codec codecs[] = {
    {"E1", e1_enc, e1_dec, WORK+393216},
    {"E2", e2_enc, e2_dec, WORK+524288},
    {"IC", i4c_enc, i4c_dec, 0}
};

static void background(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
}

/* One cohort at a time. A second arrival generation isn't needed. */
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t signal_all=PTHREAD_COND_INITIALIZER;
static unsigned arrived;
static size_t live;
static void hold(unsigned count,size_t heap) {
    assert(!pthread_mutex_lock(&lock));
    live += heap;
    ++arrived;
    assert(arrived<=count);
    if(arrived==count) {
        assert(!pthread_cond_broadcast(&signal_all));
    } else {
        while(arrived<count) assert(!pthread_cond_wait(&signal_all,&lock));
    }
    assert(!pthread_mutex_unlock(&lock));
}

typedef struct {
    unsigned calls, fail_at, cohort;
    size_t held, expected;
    void *ptr[2];
    size_t request[2];
} Meter;
static _Thread_local Meter m;
void *f_malloc(size_t n) {
    assert(n && m.calls<2);
    unsigned i=m.calls++;
    if(m.calls==m.fail_at) return NULL;
    void *p=malloc(n);
    assert(p);
    m.ptr[i]=p;
    m.request[i]=n;
    m.held+=n;
    assert(m.held <= m.expected);
    if(m.cohort && m.calls==(m.expected>N ? 2u : 1u)) assert(m.held==m.expected);
    if(m.cohort && m.held==m.expected) hold(m.cohort,m.held);
    return p;
}
void *f_calloc(size_t n,size_t w) {
    assert(n && w && n<=SIZE_MAX/w);
    void *p=f_malloc(n*w);
    if(p) memset(p,0,n*w);
    return p;
}
void f_free(void *p) {
    if(!p) return;
    for(unsigned i=0;i<m.calls;i++) if(m.ptr[i]==p) {
        assert(m.held>=m.request[i]);
        m.held-=m.request[i];
        m.ptr[i]=NULL;
        free(p);
        return;
    }
    abort();
}

/* Reference bytes live outside the reservation. Only the checker reads them. */
static Byte raw[N], expected[N];
static size_t z;
static const Codec *current;
static int is_read(unsigned mode,unsigned j) {
    return mode==1 || (mode==2 && (j&1));
}
static size_t heap(int read,int reserve) {
    return read? N : current->work ? current->work+N : reserve ? N : z;
}
typedef struct {
    Pool *pool;
    unsigned count;
    int read;
} Job;
static void *invoke(void *arg) {
    Job *job=arg;
    background();
    Ticket allocation={0};
    const int rd=job->read;
    const size_t len=rd?z:N, out=rd?N:z;
    const Byte *source=rd?expected:raw, *result=rd?raw:expected;
    assert(take(job->pool,2*N+2+heap(rd,1),&allocation));
    Byte *src=malloc(N), *dst=malloc(N+2);
    assert(src && dst);
    memcpy(src,source,len);
    memset(dst,0x93,N+2);
    m=(Meter){.expected=heap(rd,0), .cohort=job->count};
    if(rd) assert(!current->read(src,z,dst+1,N));
    else assert(current->pack(src,N,dst+1,N)==z);
    assert(m.calls==(rd || !current->work ? 1u : 2u) && !m.held);
    assert(!memcmp(dst+1,result,out) && !memcmp(src,source,len));
    assert(dst[0]==0x93 && dst[N+1]==0x93);
    free(src);
    free(dst);
    assert(give(&allocation));
    return NULL;
}

/* Claim before dispatch and before creating any stack. If one byte short,
 * refuse the complete cohort rather than publish a partial batch. */
static void run(unsigned count,unsigned mode) {
    Ticket parent={0};
    uint64_t stacks=EXTRA+count*(STACK+EXTRA);
    uint64_t need=stacks, requests=0;
    for(unsigned j=0;j<count;j++) {
        int rd=is_read(mode,j);
        need+=2*N+2+heap(rd,1);
        requests+=heap(rd,0);
    }
    Pool shared={.cap=need-1};
    assert(!take(&shared,need,&parent) && !shared.held);
    shared.cap=need;
    assert(take(&shared,need,&parent));

    /* First admission is cooperatively cancelled before dispatch. */
    assert(give(&parent) && !shared.held);
    assert(take(&shared,need,&parent));
    Pool child={.cap=need-stacks};
    pthread_t threads[MAX_JOBS];
    Job jobs[MAX_JOBS];
    pthread_attr_t attr;
    assert(!pthread_attr_init(&attr));
    assert(!pthread_attr_setstacksize(&attr,STACK));
    arrived=0;
    live=0;
    for(unsigned j=0;j<count;j++) {
        jobs[j]=(Job){&child,count,is_read(mode,j)};
        assert(!pthread_create(&threads[j],&attr,invoke,&jobs[j]));
    }
    assert(!pthread_attr_destroy(&attr));
    for(unsigned j=0;j<count;j++) assert(!pthread_join(threads[j],NULL));
    assert(arrived==count && live==requests && !child.held);
    assert(give(&parent) && !shared.held);
    printf("%s,%u,%s,%llu,%zu,%u,%zu\n",current->name,count,
        (const char *[]){"enc","dec","mixed"}[mode],
        (unsigned long long)need,live,arrived,z);
}

static void save(const char *name,const Byte *p,size_t n) {
    FILE *f=fopen(name,"wb");
    assert(f && fwrite(p,1,n,f)==n && !fclose(f));
}
static void faults(int rd) {
    Byte out[N];
    unsigned sites=rd||!current->work?1:2;
    for(unsigned k=1;k<=sites;k++) {
        memset(out,0xa4,N);
        m=(Meter){.expected=heap(rd,0),.fail_at=k};
        if(rd) assert(current->read(expected,z,out,N)!=0);
        else assert(!current->pack(raw,N,out,N));
        assert(m.calls==k && !m.held);
        for(unsigned j=0;j<N;j++) assert(out[j]==0xa4);
        m=(Meter){.expected=heap(rd,0)};
        if(rd) assert(!current->read(expected,z,out,N) && !memcmp(out,raw,N));
        else assert(current->pack(raw,N,out,N)==z && !memcmp(out,expected,z));
        assert(!m.held && m.calls==sites);
    }
}
int main(void) {
    background();
    uint32_t seed=43317;
    for(size_t i=0;i<N;i++) {
        seed=seed*1664525u+1013904223u;
        raw[i]=(Byte)(i%211 ? (i%16)*13 : seed>>24);
    }
    save("source",raw,N);
    puts("codec,workers,direction,reserved,live_requests,arrived,size");
    for(unsigned i=0;i<3;i++) {
        current=codecs+i;
        m=(Meter){.expected=heap(0,1)};
        z=current->pack(raw,N,expected,N);
        assert(z && z<N && !m.held);
        save(current->name,expected,z);
        faults(0);
        faults(1);
        Byte check[N];
        for(unsigned j=0;j<4;j++) {
            unsigned count=(unsigned[]){1,2,4,10}[j];
            run(count,0);
            run(count,1);
            if(count>1) run(count,2);
        }
        m=(Meter){.expected=heap(1,0)};
        assert(!current->read(expected,z,check,N) && !m.held && !memcmp(check,raw,N));
        char name[16];
        snprintf(name,sizeof name,"%s.out",current->name);
        save(name,check,N);
    }
    return 0;
}

/* SPDX-License-Identifier: Apache-2.0
 * A single call at a time, on a fresh thread to observe retained TLS. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "indep.h"
#include "krans.h"
#include "klz.h"
#include "frame.h"
#include "probe.h"
#include "routes.h"

#ifdef NDEBUG
#error "Test assertions required"
#endif

static FILE *vectors;
static size_t trials, borrowed, skipped, first;
int kg_mode;

static void background(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
}

void kg_note(size_t cap, int reuse) {
    if (!trials++) first = kg_calls()+1;
    borrowed += reuse;
    if (reuse) skipped += cap;
}
size_t kg_route(const uint8_t *x, size_t n, uint8_t *p, size_t cap, size_t limit) {
    if (kg_mode == 1) return old_limit(x,n,p,cap,limit);
    if (kg_mode == 2) return kp_limit(x,n,p,cap,limit);
    return kolmo_krans_compress_lim(x,n,p,cap,limit);
}
static uint8_t *allocate(size_t n) {
    uint8_t *p = malloc(n);
    assert(p);
    return p;
}
static size_t changes(const uint8_t *p, size_t n) {
    size_t s = 0;
    while (n--) s += *p++ != 0x5a;
    return s;
}

/* Verify both sides of each actual tight length, including 0, and the
 * entire advertised suffix. Distribution changes every 257 symbols. */
static void contract(void) {
    size_t cases = 0, old_dirty = 0, symbols = 0;
    const size_t max = 131079;
    size_t bound = kolmo_krans_bound(max);
    uint8_t *x=allocate(max), *copy=allocate(max), *a=allocate(bound), *b=allocate(bound+2);
    uint32_t seed=255;
    for (size_t i=0; i<max; i++) {
        seed = 1664525u * seed + 1013904223u;
        x[i] = (uint8_t)(seed >> (24+i/257%8));
    }
    memcpy(copy,x,max);
    for (size_t n=1; n<=max; n=n<265 ? n+1 : n*2+3) {
        size_t cap=kolmo_krans_bound(n);
        size_t z=kolmo_krans_compress_lim(x,n,a,cap,SIZE_MAX);
        assert(z && z<=cap);
        memset(b,0x5a,cap+2);
        assert(old_limit(x,n,b+1,cap,SIZE_MAX)==z && !memcmp(a,b+1,z));
        old_dirty += !!changes(b+1+z,cap-z);
        if (n>1 && x[0]!=x[1]) symbols+=n;
        for (int j=-1; j<=1; j++) {
            size_t room=z+j;
            memset(b,0x5a,cap+2);
            size_t w=kg_tight(x,n,b+1,room,SIZE_MAX,0);
            if (j<0) assert(w==SIZE_MAX && !changes(b,cap+2));
            else assert(w==z && !memcmp(a,b+1,z) && !changes(b+1+z,cap-z+1) && b[0]==0x5a);
        }
        memset(b,0x5a,cap+2);
        assert(kp_limit(x,n,b+1,cap,SIZE_MAX)==z && !memcmp(a,b+1,z));
        assert(!changes(b+z+1,cap-z+1) && b[0]==0x5a);
        memset(b,0x5a,cap+2);
        if (!kp_limit(x,n,b+1,cap,0)) assert(!changes(b,cap+2));
        assert(!memcmp(copy,x,max));
        cases++;
    }
    memset(b,0x5a,bound+2);
    assert(!kp_limit(b,17,b+1,bound,SIZE_MAX));
    assert(!kp_limit(b+1,17,b,bound,SIZE_MAX));
    assert(!kp_limit(b,17,b,bound,SIZE_MAX));
    assert(!kp_limit(NULL,1,b,bound,SIZE_MAX));
    assert(!kp_limit(x,1,NULL,bound,SIZE_MAX));
    assert(!kp_limit(x,(size_t)UINT32_MAX+1,b,SIZE_MAX,SIZE_MAX));
    assert(!kg_tight(x,1,b,bound,SIZE_MAX,2) && !changes(b,bound+2));
    assert(kp_limit(b,1,b+1,bound,SIZE_MAX)>0);
    printf("contracts,%zu,prior_dirty_suffixes,%zu,new_dirty_suffixes,0,non_singleton_symbols,%zu\n",
           cases,old_dirty,symbols);
    free(x); free(copy); free(a); free(b);
}

typedef struct {
    const uint8_t *x;
    uint8_t *p;
    size_t n,cap,budget,z,retained;
    int level;
} Job;
static void *run(void *arg) {
    background();
    Job *j=arg;
    j->z = j->level<0 ? b4_pack_limited(j->x,j->n,j->p,j->cap,-j->level,1,j->budget)
                      : kolmo_klzh2_compress(j->x,j->n,j->p,j->cap,j->level);
    j->retained=kg_live();
    return NULL;
}
static void save(const void *p, size_t n) {
    assert(fwrite(p,1,n,vectors)==n);
}
static size_t row(const char *name, const uint8_t *x, size_t n, int level, size_t cap, size_t fault) {
    uint8_t *ref=allocate(cap+2), *alt=allocate(cap+2), *r=allocate(n);
    size_t z=0, at=0;
    int do_fault = !fault && cap==(level<0 ? b4_bound(n) : kolmo_klzh_bound(n));
    for (kg_mode=0; kg_mode<3; kg_mode++) {
        int d=level<0;
        size_t budget=d ? b4_encode_heap(x,n,-level,1) : SIZE_MAX;
        uint8_t *p=kg_mode ? alt : ref;
        memset(p,0x5a,cap+2);
        Job j={.x=x,.n=n,.p=p+1,.cap=cap,.budget=budget,.level=level};
        trials=borrowed=skipped=first=0;
        pthread_t worker;
        /* Inject only at the first private allocation that is eliminated.
           The same ordinal in other paths can refer to unrelated storage. */
        begin_trace(kg_mode!=2 ? fault : 0,0);
        assert(!pthread_create(&worker,NULL,run,&j));
        assert(!pthread_join(worker,NULL));
        Usage u=end_trace(budget);
        assert(j.z<=cap && p[0]==0x5a && p[cap+1]==0x5a);
        if (!kg_mode) { z=j.z; at=first; }
        else if (!fault) assert(z==j.z && !memcmp(ref+1,alt+1,z));
        if (j.z) {
            memset(r,0,n);
            int rc=d ? b4_unpack(p+1,j.z,r,n,1) : kolmo_klzh2_decompress(p+1,j.z,r,n);
            assert(!rc && !memcmp(r,x,n));
            if (d) {
                uint8_t *discard=allocate(n);
                assert(b4_unpack(p+1,j.z-1,discard,n,1)!=0);
                free(discard);
            }
        }
        printf("%s,%d,%s,%zu,%zu,%d,%d,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n",
               d?"P4B1":"KLZH2",d?-level:level,name,n,cap,kg_mode,(int)fault,j.z,trials,borrowed,
               skipped,u.calls,u.peak,j.retained,d?budget:0,j.z&&d?p[20]:0ul);
        save(x,n);
        save(p+1,j.z);
        if (j.z) save(r,n);
    }
    free(ref); free(alt); free(r);
    if (do_fault && z && at && borrowed) assert(!row(name,x,n,level,cap,at));
    return z;
}

static void panel(const char *name,const uint8_t *x,size_t n,int level) {
    size_t bound=level<0 ? b4_bound(n) : kolmo_klzh_bound(n);
    size_t z=row(name,x,n,level,bound,0);
    if (z) {
        row(name,x,n,level,z,0);
        assert(!row(name,x,n,level,z-1,0));
    }
}
int main(void) {
    background();
    contract();
    vectors=fopen("frame.raw","wb");
    assert(vectors);
    puts("format,policy_or_level,input,n,cap,mode,fault,frame_bytes,trials,reuse,omitted_dest_bytes,calls,peak,retained,declared,method");
    const char *specs[]={"skew:8192:20","text:65536:17","binary:131072:14","period:65536:37",
                         "random:65536:13","period:750:37","skew:3000000:20"};
    for (size_t i=0;i<sizeof specs/sizeof *specs;i++) {
        int n;
        uint8_t *x=indep_make_input(specs[i],&n);
        assert(x);
        if (i==0 || i==6) panel(specs[i],x,n,-B4_PREDICT);
        if (i!=6) {
            panel(specs[i],x,n,0);
            panel(specs[i],x,n,3);
            panel(specs[i],x,n,7);
        }
        free(x);
    }
    uint8_t x[65536];
    unsigned seed=1;
    for (unsigned i=0;i<sizeof x;i++) {
        seed=seed*1664525u+1013904223u;
        int base=i<3 ? 128 : (x[i-3]+x[i-2]+x[i-1]+1)/3;
        x[i]=(uint8_t)(base+((int)(seed>>28)-8));
    }
    panel("walk",x,sizeof x,-B4_PREDICT);
    panel("walk",x,sizeof x,-B4_MEAN);
    assert(!fclose(vectors));
}

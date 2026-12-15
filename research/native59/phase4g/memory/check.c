/* SPDX-License-Identifier: Apache-2.0
 * No clocks. Only generated, immutable development examples are supported. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include "hook.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "grant.h"
#include "constants.h"
#include "../../phase4cdef/resources/admission.h"
#include "../../phase4c/model/model.h"
#include "../../phase4b/frame.h"
#include "../../phase4e/kernels.h"
#ifdef NDEBUG
#error Assertions required
#endif
enum { JOBS=10, WORKERS=4, STACK=2<<20, CUSHION=64<<10, PARENT=64<<10,
       SLAB=8<<20, ROWS=32768, RAW_BYTES=ROWS*11 };
void table_start(void *,size_t);
size_t table_encode(const uint8_t *,size_t,uint8_t *);
int table_decode(const uint8_t *,size_t,uint8_t *,size_t);
size_t table_stop(size_t *);

static void background(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    assert(qos_class_self()==QOS_CLASS_BACKGROUND);
#endif
}
static int launch(pthread_t *t, void *(*fn)(void *), void *arg) {
    pthread_attr_t attr;
    assert(!pthread_attr_init(&attr));
    assert(!pthread_attr_setstacksize(&attr,STACK));
    int rc=pthread_create(t,&attr,fn,arg);
    assert(!pthread_attr_destroy(&attr));
    return rc;
}

/* A reusable rendezvous (Darwin lacks pthread_barrier_t). */
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t next=PTHREAD_COND_INITIALIZER;
static unsigned arrivals,epoch;
static void meet(unsigned n) {
    assert(!pthread_mutex_lock(&lock));
    unsigned old=epoch;
    if (++arrivals==n) {
        arrivals=0;
        epoch++;
        assert(!pthread_cond_broadcast(&next));
    } else while (old==epoch) assert(!pthread_cond_wait(&next,&lock));
    assert(!pthread_mutex_unlock(&lock));
}

typedef struct {
    const char *name;
    int arm,flag;
    size_t raw,n,z;
    uint8_t *input,*stream,*frame;
} Fixture;
typedef struct Job Job;
typedef struct { Job *job; void *(*fn)(void *); void *arg; } Child;
struct Job {
    Fixture *sample;
    RXSlot slot;
    RXPlan plan;
    Pool *pool;
    uint64_t declaration;
    unsigned count,overlap,fail,admitted;
    atomic_uint calls,children;
    atomic_size_t live,peak;
    size_t cache,slab;
    Child child[WORKERS];
};
static _Thread_local Job *current;

static void *invoke(void *p) {
    Child *c=p;
    background();
    current=c->job;
    void *r=c->fn(c->arg);
    current=NULL;
    return r;
}
int tracked_create(pthread_t *t,const pthread_attr_t *a,void *(*fn)(void *),void *arg) {
    Job *j=current;
    assert(!a && j);
    unsigned k=atomic_fetch_add(&j->children,1);
    /* Only a single fork-join group in the multiworker example. */
    assert(k+1<(unsigned)j->slot.threads && k<WORKERS);
    j->child[k]=(Child){j,fn,arg};
    return launch(t,invoke,&j->child[k]);
}

typedef union { max_align_t alignment; size_t n; } Header;
void *tracked_malloc(size_t n) {
    Job *j=current;
    if (!j) return malloc(n); /* Only the independent fixture setup. */
    if (atomic_fetch_add(&j->calls,1)+1==j->fail || n>SIZE_MAX-sizeof(Header)) return NULL;
    Header *h=malloc(sizeof(Header)+n);
    if (!h) return NULL;
    h->n=n;
    size_t live=atomic_fetch_add(&j->live,n)+n,old=atomic_load(&j->peak);
    assert(live<=j->plan.buffers+j->plan.heap+PARENT+(j->slot.flag?SLAB:0));
    while (live>old && !atomic_compare_exchange_weak(&j->peak,&old,live)) {}
    return h+1;
}
void *tracked_calloc(size_t m,size_t n) {
    if (n && m>SIZE_MAX/n) return NULL;
    void *p=tracked_malloc(m*n);
    if (p) memset(p,0,m*n);
    Job *j=current;
    if (j && j->overlap) {
        /* Only M4, once per job. All staging and model spaces must be live. */
        assert(p && m*n==m4_encode_heap(j->slot.n));
        assert(j->live==PARENT+SLAB+j->slot.raw+j->slot.raw+TBL_SLACK(j->slot.raw)+64+
                        j->slot.bytes+j->plan.heap);
        assert(j->pool->held==j->pool->cap);
        meet(j->count);
    }
    return p;
}
void tracked_free(void *p) {
    if (!current || !p) { free(p); return; }
    Header *h=(Header *)p-1;
    assert(atomic_fetch_sub(&current->live,h->n)>=h->n);
    free(h);
}

static void save(const Fixture *f,const char *kind,const void *p,size_t n) {
    char name[96];
    int len=snprintf(name,sizeof name,"%s.%s",f->name,kind);
    assert(len>0 && (size_t)len<sizeof name);
    FILE *fp=fopen(name,"wb");
    assert(fp && fwrite(p,1,n,fp)==n && !fclose(fp));
}

static void generate(Fixture *f) {
    f->input=malloc(f->raw+1);
    assert(f->input);
    if (f->flag) {
        assert(f->raw==RAW_BYTES);
        for (unsigned i=0;i<ROWS;i++)
            assert(snprintf((char *)f->input+i*11,12,"%u,%u,%u,%u\n",
                            i%10,10+i%90,10+i*7%90,10+i*13%90)==11);
        f->stream=malloc(f->raw+TBL_SLACK(f->raw)+64);
        void *a=malloc(SLAB);
        assert(f->stream && a);
        table_start(a,SLAB);
        f->n=table_encode(f->input,f->raw,f->stream);
        size_t cache;
        size_t used=table_stop(&cache);
        assert(used>=cache && cache>0);
        free(a);
        assert(f->n==393324 && f->n>f->raw+TSLACK);
    } else {
        for (size_t i=0;i<f->raw;i++) f->input[i]=(uint8_t)(i%113);
        f->stream=f->input;
        f->n=f->raw;
    }
    f->frame=malloc(x4_preferred(f->n));
    assert(f->frame);
    f->z=x4_pack(f->stream,f->n,f->frame,x4_preferred(f->n),f->arm,1,SIZE_MAX);
    assert(f->z>X4_HEADER && f->z<x4_bound(f->n) && f->frame[4]==f->arm+1);
    save(f,"raw",f->input,f->raw);
    save(f,"stream",f->stream,f->n);
    save(f,"p4x1",f->frame,f->z);
}

/* Conservative single-job live total, including the outer worker stack.
 * Keep an enclosing buffer live for the entire nested private frame. */
static void plan(Job *j,Fixture *f,int read,int threads,size_t cap) {
    assert(threads>=1 && threads<=WORKERS);
    j->sample=f;
    j->slot=(RXSlot){read?RX_READ:RX_PACK,f->flag,f->arm,threads,
                     read?f->frame:f->stream,f->raw,f->n,read?f->z:cap};
    uint64_t extra=PARENT+(f->flag?SLAB:0)+threads*(STACK+CUSHION);
    RXPlan *p=&j->plan;
    assert(rx_admit(&j->slot,1,extra,UINT64_MAX,p)==RX_OK);
    uint64_t need=p->need;
    assert(rx_admit(&j->slot,1,extra,need-1,p)==RX_OVER);
    assert(rx_admit(&j->slot,1,extra,need,p)==RX_OK);
    j->declaration=kmem_declared(kmem_code(need));
    assert(j->declaration>=need);
}

/* Discard everything on failure, including any partial output. */
static int execute(Job *j,int save_result) {
    Fixture *f=j->sample;
    RXSlot s=j->slot;
    int rd=s.mode==RX_READ,ok=0;
    uint8_t *parent=NULL,*raw=NULL,*stream=NULL,*frame=NULL;
    void *slab=NULL;
    current=j;
    assert(!j->live);
    j->calls=j->peak=j->children=0;
    if (!(parent=tracked_malloc(PARENT))) goto done;
    memset(parent,0x5a,PARENT);
    if (!(raw=tracked_malloc(s.raw))) goto done;
    if (!(frame=tracked_malloc(s.bytes))) goto done;
    if (s.flag) {
        if (!(stream=tracked_malloc(s.raw+TBL_SLACK(s.raw)+64))) goto done;
        if (!(slab=tracked_malloc(SLAB))) goto done;
        table_start(slab,SLAB);
    } else stream=raw;
    if (rd) {
        memcpy(frame,s.src,s.bytes);
        if (x4_unpack(frame,s.bytes,stream,s.n,s.threads,j->plan.heap)) goto done;
        assert(!memcmp(stream,f->stream,s.n));
        if (s.flag) assert(!table_decode(stream,s.n,raw,s.raw));
        assert(!memcmp(raw,f->input,s.raw));
        if (save_result) save(f,"restored",raw,s.raw);
    } else {
        memcpy(raw,f->input,s.raw);
        if (s.flag) assert(table_encode(raw,s.raw,stream)==s.n);
        assert(!memcmp(stream,s.src,s.n));
        size_t z=x4_pack(stream,s.n,frame,s.bytes,s.arm,s.threads,j->plan.heap);
        if (!z) goto done;
        assert(z==f->z && !memcmp(frame,f->frame,z));
        if (save_result) {
            const char *kind=s.bytes==x4_bound(s.n)?"staged":s.bytes==f->z?"exact_frame":"direct";
            save(f,kind,frame,z);
        }
    }
    ok=1;
done:
    if (slab) j->slab=table_stop(&j->cache);
    tracked_free(slab);
    if (s.flag) tracked_free(stream);
    tracked_free(frame);
    tracked_free(raw);
    if (parent) assert(parent[0]==0x5a && parent[PARENT-1]==0x5a);
    tracked_free(parent);
    assert(!j->live);
    current=NULL;
    return ok;
}

static void *contest(void *arg) {
    Job *j=arg;
    background();
    uint64_t ticket=j->plan.need-STACK-CUSHION;
    Ticket t={0};
    meet(j->count);
    j->admitted=take(j->pool,ticket,&t);
    meet(j->count); /* No release until all contenders have tried. */
    if (j->admitted) {
        if (j->overlap) assert(execute(j,0));
        assert(give(&t));
    }
    meet(j->count);
    if (!j->admitted && j->count>1) {
        assert(take(j->pool,ticket,&t));
        assert(execute(j,0));
        assert(give(&t));
    }
    return NULL;
}

/* Reserve stacks for all submitters before starting them. In the short
 * case the winning tickets are held without running, then the denied job
 * retries after all peers retire. With one job retry requires the full cap. */
static void batch(Fixture *f,unsigned count,int pattern) {
    Job jobs[JOBS]={0};
    pthread_t th[JOBS];
    Pool pool={0};
    unsigned reads=0;
    uint64_t total=0,heap=0,buffers=0;
    for (unsigned i=0;i<count;i++) {
        int read=pattern==1 || (pattern==2 && (i&1));
        reads+=read;
        Job *j=jobs+i;
        plan(j,f,read,1,x4_bound(f->n));
        j->pool=&pool;
        j->count=count;
        assert(!rx_add(&total,j->plan.need) && !rx_add(&heap,j->plan.heap) &&
               !rx_add(&buffers,j->plan.buffers));
    }
    for (int short_by=1;short_by>=0;short_by--) {
        pool.cap=total-short_by;
        Ticket submitters={0};
        assert(take(&pool,count*(STACK+CUSHION),&submitters));
        for (unsigned i=0;i<count;i++) {
            jobs[i].overlap=!short_by;
            assert(!launch(th+i,contest,jobs+i));
        }
        unsigned granted=0;
        for (unsigned i=0;i<count;i++) {
            assert(!pthread_join(th[i],NULL));
            granted+=jobs[i].admitted;
        }
        assert(granted==count-short_by);
        assert(give(&submitters) && !pool.held);
    }
    uint64_t peak=0,slabs=0,cached=0;
    unsigned calls=0;
    for (unsigned i=0;i<count;i++) {
        peak+=jobs[i].peak;
        slabs+=jobs[i].slab;
        cached+=jobs[i].cache;
        calls+=jobs[i].calls;
    }
    printf("%s,race,%u,%u,1,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
           ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%u,0,0,%u\n",
           f->name,count-reads,reads,x4_bound(f->n),buffers,heap,total,
           kmem_declared(kmem_code(total)),peak,slabs,cached,calls,count-1);
}

static void *one(void *p) {
    Job *j=p;
    background();
    int success=execute(j,!j->fail && j->slot.bytes>=j->sample->z);
    assert(success==(!j->fail && j->slot.bytes>=j->sample->z));
    return NULL;
}
static void attempt(Job *j,unsigned fail) {
    Ticket t={0};
    pthread_t th;
    j->fail=fail;
    assert(take(j->pool,j->plan.need,&t));
    assert(!launch(&th,one,j));
    assert(!pthread_join(th,NULL));
    assert(give(&t) && !j->pool->held);
}

static void report(Job *j,const char *kind,unsigned faults) {
    int rd=j->slot.mode==RX_READ;
    assert(j->slot.threads==1 || j->children==(unsigned)j->slot.threads-1);
    /* The multiworker peak is schedule-dependent. Do not pin a sample. */
    printf("%s,%s,%d,%d,%d,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
           ",%zu,%zu,%zu,%u,%u,%u,0\n",j->sample->name,kind,!rd,rd,j->slot.threads,
           j->slot.bytes,j->plan.buffers,j->plan.heap,j->plan.need,j->declaration,
           j->slot.threads==1?(size_t)j->peak:0,j->slab,j->cache,
           (unsigned)j->calls,(unsigned)j->children,faults);
}

static void single(Fixture *f,int threads) {
    Job dec={0},enc={0},min={0};
    plan(&dec,f,1,threads,0);
    plan(&min,f,1,1,0);
    uint64_t extra=min.plan.need-min.plan.buffers-min.plan.heap;
    uint64_t d=0;
    assert(rx_declare(&min.slot,extra,min.declaration,&d)==RX_OK && d==min.declaration);
    assert(rx_declare(&min.slot,extra,d-1,&d)==RX_OVER);
    assert(rx_declare(&min.slot,kmem_declared(255),UINT64_MAX,&d)==RX_BAD);
    size_t n=f->n,z=f->z;
    size_t wide=x4_preferred(n),bound=x4_bound(n);
    size_t caps[]={bound,wide,z,z-1};
    const char *names[]={"staged","direct","exact_frame","short_frame"};
    for (unsigned k=0;k<(threads==1?4u:1u);k++) {
        plan(&enc,f,0,threads,caps[k]);
        uint64_t publish=enc.plan.need>min.declaration?enc.plan.need:min.declaration;
        assert(rx_publish(&enc.plan,&min.slot,extra,publish)==RX_OK);
        assert(rx_publish(&enc.plan,&min.slot,extra,publish-1)==RX_OVER);
        uint64_t cap=enc.declaration>dec.declaration?enc.declaration:dec.declaration;
        Pool pool={.cap=cap};
        dec.pool=enc.pool=&pool;
        attempt(&enc,0);
        unsigned faults=0;
        if (!k && threads==1) {
            faults=enc.calls;
            for (unsigned i=1;i<=faults;i++) {
                attempt(&enc,i);
                attempt(&enc,0);
            }
        }
        report(&enc,names[k],faults);
        if (caps[k]<z) continue;
        attempt(&dec,0);
        if (!k) {
            faults=0;
            if (threads==1) {
                faults=dec.calls;
                for (unsigned i=1;i<=faults;i++) {
                    attempt(&dec,i);
                    attempt(&dec,0);
                }
            }
            report(&dec,"decode",faults);
        }
    }
}

static void limits(void) {
    Pool p={.cap=UINT64_MAX};
    Ticket a={0},b={0};
    assert(!take(&p,0,&a) && take(&p,UINT64_MAX-1,&a));
    assert(!take(&p,1,&a) && !take(&p,2,&b) && take(&p,1,&b));
    assert(give(&a) && !give(&a) && give(&b) && !p.held);
    p.cap=0;
    assert(!take(&p,1,&a));
    assert(rx_length(4,119290084,X4_MAX)==RX_OK);
    assert(rx_length(4,119290084,X4_MAX+1)==RX_BAD);
    assert(rx_length(4,119290085,X4_MAX+1)==RX_SKIP);
    assert(rx_length(4,X4_MAX,151011328)==RX_SKIP);
    assert(rx_length(4,X4_MAX,151011329)==RX_BAD);
    assert(rx_length(0,RAW_BYTES,393324)==RX_BAD);
    assert(rx_length(0,X4_MAX,X4_MAX)==RX_OK);
}

int main(void) {
    background();
    limits();
    fprintf(stderr,"delta selector %s\n",e4_select(E4_BEST)->name);
    puts("fixture,case,packs,reads,threads_per_job,frame_capacity_or_bytes,buffers,heap_bound,"
         "live_need,rounded,tracked_peak_or_0,slab_used,cache_before_trim,calls,helpers,"
         "faults_recovered,grants_one_short");
    Fixture cases[]={
        {.name="table-model",.arm=X4_MODEL,.flag=4,.raw=RAW_BYTES},
        {.name="table-copy",.arm=B4_PREDICT,.flag=4,.raw=RAW_BYTES},
        {.name="blocks",.arm=B4_SMALL,.raw=4<<20}
    };
    for (unsigned i=0;i<sizeof cases/sizeof *cases;i++) {
        Fixture *f=cases+i;
        generate(f);
        single(f,i==2?WORKERS:1);
        if (!i) {
            unsigned counts[]={1,2,4,10};
            size_t schedules=getenv("G4_BOUNDED")?2:sizeof counts/sizeof *counts;
            for (size_t k=0;k<schedules;k++)
                for (int pattern=0;pattern<(k?3:2);pattern++) batch(f,counts[k],pattern);
        }
        free(f->input);
        if (f->flag) free(f->stream);
        free(f->frame);
    }
}

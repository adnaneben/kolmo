/* SPDX-License-Identifier: Apache-2.0 */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include <inttypes.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "constants.h"
#include "admission.h"
#include "probe.h"
#include "../../phase4c/model/model.h"
#include "../../phase4b/frame.h"

/* Checks stay compiled under NDEBUG: several carry the work under test (the
 * rendezvous counter, x4_pack, the probes). phase4d/probe.c, linked into
 * this binary, still counts inside assert(), so refuse NDEBUG outright. */
#ifdef NDEBUG
#error "phase4d/probe.c needs its assertions"
#endif
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"check.c/%d failed %s\n",__LINE__,#x); abort(); } } while(0)

/* Only enable this for two M4 calls with one scratch request each. The D
 * probe forces both first allocations to overlap. At the second barrier
 * both scratch areas and any output staging buffers are simultaneously live. */
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gate=PTHREAD_COND_INITIALIZER;
static int overlap,arrived;
void *rx_calloc(size_t count,size_t size) {
    void *p=trace_calloc(count,size);
    if(overlap) {
        CHECK(p);
        pthread_mutex_lock(&lock);
        CHECK(++arrived<=2);
        pthread_cond_broadcast(&gate);
        while(arrived<2) pthread_cond_wait(&gate,&lock);
        pthread_mutex_unlock(&lock);
    }
    return p;
}
static void background(void) {
#ifdef __APPLE__
    CHECK(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    CHECK(qos_class_self()==QOS_CLASS_BACKGROUND);
#endif
}

static void boundaries(void) {
    const size_t limit=119290084;
    CHECK(limit+TBL_SLACK(limit)==X4_MAX);
    CHECK(rx_length(4,limit,X4_MAX)==RX_OK);
    CHECK(rx_length(4,limit,X4_MAX+1)==RX_BAD);
    CHECK(rx_length(4,limit+1,X4_MAX)==RX_OK);
    CHECK(rx_length(4,limit+1,X4_MAX+1)==RX_SKIP);
    CHECK(rx_length(4,X4_MAX,151011328)==RX_SKIP);
    CHECK(rx_length(4,X4_MAX,151011329)==RX_BAD);
    CHECK(rx_length(4,X4_MAX,23)==RX_BAD);
    CHECK(rx_length(4,X4_MAX,SIZE_MAX)==RX_BAD);
    CHECK(rx_length(0,X4_MAX,X4_MAX)==RX_OK);
    CHECK(rx_length(0,42,43)==RX_BAD);
    CHECK(rx_length(3,42,42)==RX_SKIP);
    CHECK(rx_length(0,0,0)==RX_OK);
    /* The current table writer withholds 64 bytes of the format margin. */
    size_t last=limit;
    while(last+1+TBL_SLACK(last+1)-64<=X4_MAX) last++;
    fprintf(stderr,"last guaranteed raw size, format=%zu writer=%zu\n",limit,last);
    /* Unsupported must return before any table bytes are inspected. */
    const uint8_t tiny=0;
    RXSlot skip={RX_PACK,4,4,1,&tiny,limit+1,X4_MAX+1,20};
    RXPlan p;
    CHECK(rx_admit(&skip,1,0,UINT64_MAX,&p)==RX_SKIP);
    skip.raw=limit;
    CHECK(rx_admit(&skip,1,0,UINT64_MAX,&p)==RX_BAD);
    skip=(RXSlot){RX_PACK,0,X4_RAW,1,&tiny,1,1,21};
    CHECK(rx_admit(&skip,1,UINT64_MAX,UINT64_MAX,&p)==RX_BAD);
    CHECK(rx_admit(&skip,1,0,0,&p)==RX_OVER);
    skip.bytes=SIZE_MAX;
    if(sizeof(size_t)==8) CHECK(rx_admit(&skip,1,0,UINT64_MAX,&p)==RX_BAD);
    skip.bytes=20;
    CHECK(rx_admit(&skip,1,0,UINT64_MAX,&p)==RX_BAD);
}

typedef struct {
    RXSlot slot;
    uint8_t *out;
    const uint8_t *expected;
    size_t z,charge;
} Job;

static RXPlan verify(const RXSlot *s,size_t count,uint64_t extra) {
    RXPlan plan;
    CHECK(rx_admit(s,count,extra,UINT64_MAX,&plan)==RX_OK && plan.need);
    const uint64_t limit=plan.need;
    CHECK(rx_admit(s,count,extra,limit-1,&plan)==RX_OVER);
    CHECK(rx_admit(s,count,extra,limit,&plan)==RX_OK);
    CHECK(plan.need==limit && plan.need==extra+plan.buffers+plan.heap);
    return plan;
}

static void *exercise(void *ptr) {
    background();
    Job *j=ptr;
    const RXSlot c=j->slot;
    size_t room=c.mode==RX_PACK?c.bytes:c.n;
    j->out[room]=0x42;
    if(c.mode==RX_PACK)
        CHECK(x4_pack(c.src,c.n,j->out,c.bytes,c.arm,c.threads,j->charge)==j->z);
    else
        CHECK(!x4_unpack(c.src,c.bytes,j->out,c.n,c.threads,j->charge));
    CHECK(j->out[room]==0x42 && !memcmp(j->out,j->expected,c.mode==RX_PACK?j->z:c.n));
    return NULL;
}

static void row(const char *test,int arm,size_t capacity,RXPlan p,Usage obs,uint64_t declaration) {
    printf("%s,%d,%zu,%" PRIu64 ",%" PRIu64 ",%zu,%zu,%" PRIu64 ",%" PRIu64 "\n",
           test,arm,capacity,p.buffers,p.heap,obs.peak,obs.calls,p.need,declaration);
}

static void capacity(uint8_t *x,size_t raw,size_t n,int flag,int arm) {
    const size_t wide=x4_preferred(n);
    size_t nested=X4_HEADER+(arm==X4_MODEL?m4_bound(n):b4_bound(n));
    uint8_t *frame=malloc(wide);
    CHECK(frame);
    size_t z=x4_pack(x,n,frame,wide,arm,1,SIZE_MAX);
    CHECK(z>X4_HEADER && z<x4_bound(n) && frame[4]==arm+1);
    RXSlot dec={RX_READ,flag,arm,1,frame,raw,n,z};
    RXPlan dp=verify(&dec,1,0);
    uint64_t declared=0;
    CHECK(rx_declare(&dec,0,UINT64_MAX,&declared)==RX_OK && declared>=dp.need);
    CHECK(rx_declare(&dec,0,declared-1,&declared)==RX_OVER);
    CHECK(rx_declare(&dec,0,declared,&declared)==RX_OK);
    CHECK(rx_declare(&dec,kmem_declared(255),UINT64_MAX,&declared)==RX_BAD);
    CHECK(rx_declare(&dec,0,UINT64_MAX,&declared)==RX_OK);
    Job reader={dec,malloc(n+1),x,z,(size_t)dp.heap};
    CHECK(reader.out);
    begin_trace(0,0);
    exercise(&reader);
    Usage seen=end_trace((size_t)dp.heap);
    row("decode",arm,z,dp,seen,declared);
    if(dp.heap) CHECK(x4_unpack(frame,z,reader.out,n,1,(size_t)dp.heap-1));
    free(reader.out);
    dec.threads=4;
    CHECK(rx_declare(&dec,0,UINT64_MAX,&declared)==RX_BAD);
    dec.threads=1;

    const size_t caps[]={z,x4_bound(n)-1,x4_bound(n),nested-1,nested,wide+17};
    const char *names[]={"exact","below_raw","raw_bound","below_inner","inner_bound","extra"};
    const size_t base=x4_encode_heap(x,n,arm,1,wide);
    for(size_t i=0;i<sizeof(caps)/sizeof(*caps);i++) {
        size_t cap=caps[i];
        RXSlot slot={RX_PACK,flag,arm,1,x,raw,n,cap};
        RXPlan p=verify(&slot,1,0);
        size_t staging=cap>=x4_bound(n) && cap<nested?nested-X4_HEADER:0;
        CHECK(p.heap==base+staging);
        Job writer={slot,malloc(cap+1),frame,z,(size_t)p.heap};
        CHECK(writer.out);
        if(p.heap) CHECK(!x4_pack(x,n,writer.out,cap,arm,1,(size_t)p.heap-1));
        begin_trace(0,0);
        exercise(&writer);
        Usage u=end_trace((size_t)p.heap);
        CHECK(u.peak>=staging);
        uint64_t need=declared>p.need?declared:p.need;
        CHECK(rx_publish(&p,&dec,0,need-1)==RX_OVER);
        CHECK(rx_publish(&p,&dec,0,need)==RX_OK);
        row(names[i],arm,cap,p,u,declared);
        if(staging) {
            begin_trace(1,0);
            CHECK(!x4_pack(x,n,writer.out,cap,arm,1,p.heap));
            CHECK(end_trace((size_t)p.heap).calls==1);
        }
        free(writer.out);
    }
    uint8_t *shortbuf=malloc(z);
    CHECK(shortbuf);
    shortbuf[z-1]=0xba;
    CHECK(!x4_pack(x,n,shortbuf,z-1,arm,1,SIZE_MAX) && shortbuf[z-1]==0xba);
    free(shortbuf);
    free(frame);
}

static void pair(void) {
    const size_t n=8193,cap=x4_bound(n);
    size_t z[2];
    uint8_t *x[2],*frame[2];
    for(int i=0;i<2;i++) {
        x[i]=malloc(n);
        frame[i]=malloc(cap);
        CHECK(x[i] && frame[i]);
        for(size_t j=0;j<n;j++) x[i][j]=(uint8_t)((j%27)+65+i);
        z[i]=x4_pack(x[i],n,frame[i],cap,X4_MODEL,1,SIZE_MAX);
        CHECK(z[i] && frame[i][4]==7);
    }
    const char *names[]={"pack_pack","read_pack","pack_read","read_read"};
    for(int k=0;k<4;k++) {
        uint64_t extra=12345,retained=0;
        RXSlot slots[2];
        Job jobs[2];
        for(int i=0;i<2;i++) {
            int rd=(k>>i)&1;
            slots[i]=(RXSlot){rd?RX_READ:RX_PACK,0,X4_MODEL,1,
                              rd?frame[i]:x[i],n,n,rd?z[i]:cap};
            RXPlan single=verify(slots+i,1,0);
            if(rd) retained+=((cap+7)&~(size_t)7)-((z[i]+7)&~(size_t)7);
            jobs[i]=(Job){slots[i],malloc((rd?n:cap)+1),rd?x[i]:frame[i],z[i],single.heap};
            CHECK(jobs[i].out && single.heap);
        }
        RXPlan p=verify(slots,2,extra+retained);
        CHECK(p.heap==jobs[0].charge+jobs[1].charge);
        CHECK(p.need>verify(slots,1,extra+retained).need);
        pthread_t thread;
        arrived=0; overlap=1;
        begin_trace(0,1);
        CHECK(!pthread_create(&thread,NULL,exercise,jobs));
        exercise(jobs+1);
        CHECK(!pthread_join(thread,NULL));
        Usage seen=end_trace(p.heap);
        overlap=0;
        CHECK(arrived==2 && seen.peak==p.heap);
        row(names[k],X4_MODEL,cap,p,seen,0);
        free(jobs[0].out); free(jobs[1].out);
    }
    for(int i=0;i<2;i++) { free(x[i]);free(frame[i]); }
}

int main(int argc,char **argv) {
    CHECK(argc==2);
    background();
    boundaries();
    const size_t raw=32768*11;
    FILE *f=fopen(argv[1],"rb");
    CHECK(f && !fseek(f,0,SEEK_END));
    long extent=ftell(f);
    CHECK(extent>0 && !fseek(f,0,SEEK_SET));
    size_t n=(size_t)extent;
    CHECK(rx_length(4,raw,n)==RX_OK);
    uint8_t *x=malloc(raw+TBL_SLACK(raw)+64);
    CHECK(x && fread(x,1,n,f)==n && !fclose(f));
    puts("test,arm,frame_capacity_or_bytes,buffers,heap_bound,observed_heap,allocations,need,declared");
    capacity(x,raw,n,4,4);
    capacity(x,raw,n,4,X4_MODEL);
    free(x);
    pair();
}

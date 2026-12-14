/* SPDX-License-Identifier: Apache-2.0
 * Research only. Input must be immutable. No global reservation or I/O.
 * Include limits.h and stdint.h, then the production constants via check.sh. */
#ifndef KOLMO_P4X_RESOURCES_H
#define KOLMO_P4X_RESOURCES_H
#include "../exchange.h"

enum { RX_BAD=-1, RX_OK=0, RX_OVER=1, RX_SKIP=2 };
enum { RX_PACK, RX_READ };
typedef struct {
    int mode,flag,arm,threads;
    const uint8_t *src;
    size_t raw,n;        /* Trusted outer raw and verified transform length. */
    size_t bytes;        /* Output capacity on pack, actual frame size on read. */
} RXSlot;
typedef struct { uint64_t buffers,heap,need; } RXPlan;

/* Validation of the transform length field only. The caller validates the
 * outer frame, including its own trusted block limit, plan and checksum.
 * RX_SKIP means outside this experiment, not an invalid historical stream. */
static int rx_length(int flag,size_t raw,size_t n) {
    if(flag!=0 && flag!=4) return RX_SKIP;
    if(raw>X4_MAX) return RX_SKIP;
    if(!flag) return raw==n?RX_OK:RX_BAD;
    if(!raw || n<24 || n>raw+TBL_SLACK(raw)) return RX_BAD;
    return n>X4_MAX?RX_SKIP:RX_OK;
}

static int rx_add(uint64_t *sum,uint64_t n) {
    if(n>UINT64_MAX-*sum) return RX_BAD;
    *sum+=n;
    return RX_OK;
}
static int rx_buffer(uint64_t *sum,uint64_t n) {
    if(n>UINT64_MAX-7) return RX_BAD;
    return rx_add(sum,(n+7)&~UINT64_C(7));
}

/* Call with a resolved literal cap. Extra includes all coincident activity
 * outside the listed buffers and codec scratch. The plan is not an atomic
 * governor reservation. The caller must preserve the whole schedule. */
static int rx_admit(const RXSlot *jobs,size_t count,uint64_t extra,uint64_t cap,RXPlan *out) {
    if(!out) return RX_BAD;
    *out=(RXPlan){0};
    if(!jobs || !count) return RX_BAD;
    RXPlan plan={.need=extra};
    for(size_t i=0;i<count;i++) {
        const RXSlot *c=jobs+i;
        int rc=rx_length(c->flag,c->raw,c->n);
        if(rc!=RX_OK) return rc;
        if(!c->src || c->bytes<X4_HEADER) return RX_BAD;
        size_t h;
        if(c->mode==RX_PACK) {
            if(c->arm==X4_RAW && c->bytes<x4_bound(c->n)) return RX_BAD;
            h=x4_encode_heap(c->src,c->n,c->arm,c->threads,c->bytes);
        } else if(c->mode==RX_READ)
            h=x4_decode_heap(c->src,c->bytes,c->n,c->threads);
        else return RX_BAD;
        if(h==SIZE_MAX || rx_add(&plan.heap,h) ||
           rx_buffer(&plan.buffers,c->raw) || rx_buffer(&plan.buffers,c->bytes) ||
           (c->flag==4 && rx_buffer(&plan.buffers,c->raw+TBL_SLACK(c->raw)+64))) return RX_BAD;
    }
    if(rx_add(&plan.need,plan.buffers) || rx_add(&plan.need,plan.heap)) return RX_BAD;
    *out=plan;
    return plan.need>cap?RX_OVER:RX_OK;
}

/* The declaration covers a single fixed minimum T1 decode. A faster or
 * concurrent schedule must separately fit the live budget. No P4X1 bytes
 * are reinterpreted or changed. */
static int rx_declare(const RXSlot *dec,uint64_t extra,uint64_t cap,uint64_t *size) {
    if(!dec || dec->mode!=RX_READ || dec->threads!=1 || !size) return RX_BAD;
    RXPlan p;
    int rc=rx_admit(dec,1,extra,UINT64_MAX,&p);
    if(rc!=RX_OK) return rc;
    *size=kmem_declared(kmem_code(p.need));
    if(*size<p.need) return RX_BAD;
    return *size>cap?RX_OVER:RX_OK;
}
/* Postflight. A frame can only leave this caller if both the disjoint
 * encode run and the rounded minimal decode schedule fit the same cap. */
static int rx_publish(const RXPlan *pack,const RXSlot *dec,uint64_t extra,uint64_t cap) {
    if(!pack || !pack->need) return RX_BAD;
    uint64_t declared;
    int rc=rx_declare(dec,extra,cap,&declared);
    return rc==RX_OK && pack->need>cap?RX_OVER:rc;
}
#endif

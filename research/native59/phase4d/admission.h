/* SPDX-License-Identifier: Apache-2.0
 * Optional caller-side helper for a set of overlapping P4B1 invocations.
 * All byte counts are explicit reservations. See README.md for exclusions. */
#ifndef KOLMO_D4_ADMISSION_H
#define KOLMO_D4_ADMISSION_H
#include "frame.h"

enum d4_mode { D4_PACK, D4_UNPACK };
typedef struct {
    enum d4_mode mode;
    const uint8_t *src;
    size_t n;        /* trusted raw length */
    size_t bytes;    /* frame capacity (pack), actual length (unpack) */
    int policy,threads;
} D4Call;

typedef struct {
    uint64_t heap,io,required;
} D4Plan;

static int d4_add(uint64_t *sum,uint64_t n) {
    if(n>UINT64_MAX-*sum) return -1;
    *sum+=n;
    return 0;
}
static int d4_buffer(uint64_t *sum,uint64_t n) {
    if(n>UINT64_MAX-7) return -1;
    return d4_add(sum,(n+7)&~UINT64_C(7));
}
/* Each slot includes a raw and a frame allocation rounded up to eight
 * bytes. Charge any over-allocation, stacks, runtime and other costs
 * through extra. Zero is a literal cap. No allocations or output writes.
 * Returns -1 for invalid/overflow, 1 if over cap, 0 if admitted.
 * Admission alone cannot guarantee the encoded frame will fit. */
static int d4_admit(const D4Call *calls,size_t count,uint64_t extra,
                    uint64_t cap,D4Plan *out) {
    if(!out) return -1;
    *out=(D4Plan){0};
    if(!calls || !count) return -1;
    D4Plan p={.required=extra};
    for(size_t i=0;i<count;i++) {
        const D4Call *c=calls+i;
        if(c->bytes<16 || c->n>B4_MAX) return -1;
        size_t need;
        if(c->mode==D4_PACK) need=b4_encode_heap(c->src,c->n,c->policy,c->threads);
        else if(c->mode==D4_UNPACK) need=b4_decode_heap(c->src,c->bytes,c->n,c->threads);
        else return -1;
        if(need==SIZE_MAX || d4_add(&p.heap,need) ||
           d4_buffer(&p.io,c->n) || d4_buffer(&p.io,c->bytes)) return -1;
    }
    if(d4_add(&p.required,p.io) || d4_add(&p.required,p.heap)) return -1;
    *out=p;
    return p.required>cap;
}

#ifdef D4_ROUND
/* Optional postflight for separate encode and fixed decode schedules.
 * Include Kolmo's kmem_code and kmem_declared first. No field is written
 * to the research envelope. Mixed concurrent calls use d4_admit directly. */
typedef struct {
    uint8_t code;
    uint64_t declared,required;
} D4Envelope;
static int d4_round(const D4Plan *enc,const D4Plan *dec,uint64_t cap,D4Envelope *out) {
    if(!out) return -1;
    *out=(D4Envelope){0};
    if(!enc || !dec || !enc->required || !dec->required) return -1;
    D4Envelope p={.code=kmem_code(dec->required)};
    p.declared=kmem_declared(p.code);
    if(p.declared<dec->required) return -1;
    p.required=p.declared>enc->required?p.declared:enc->required;
    *out=p;
    return p.required>cap;
}
#endif
#endif

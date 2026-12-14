/* SPDX-License-Identifier: Apache-2.0
 * Private overlay included immediately after the pinned find_setting.
 * A fresh, zeroed table belongs to one forward call. No borrowed pointers. */
#ifndef REPEAT_WAYS
#define REPEAT_WAYS 1
#endif
_Static_assert(REPEAT_WAYS==1 || REPEAT_WAYS==2, "one or two ways");
enum { REPEAT_SLOTS = 16 };
typedef struct {
    size_t offset, length, un;
    uint64_t charge;
    uint32_t kinds, bs;
    uint8_t kind, level, strategy, mem, wbits, flevel, extra;
} repeat_slot;
typedef struct { repeat_slot entries[REPEAT_SLOTS]; } repeat_cache;

/* The mandatory zlib trailer is only an index. A collision cannot match. */
static unsigned repeat_index(const uint8_t *p, size_t n) {
    uint32_t h=(uint32_t)n;
    for (size_t j=n-4;j<n;j++) h=h*257u+p[j];
    return ((h^(h>>16))*2654435761u)>>28;
}

static int repeat_lookup(repeat_cache *cache, const uint8_t *base, size_t offset,
                         pd_ws *ws, const uint8_t *u, size_t un, size_t clen,
                         uint32_t kinds, const pd_shape *shape, pd_set *out, uint64_t *work) {
    const uint8_t *p=base+offset;
    unsigned first=repeat_index(p,clen)&~(unsigned)(REPEAT_WAYS-1);
    repeat_slot *bucket=cache->entries+first;
    for (unsigned i=0;i<REPEAT_WAYS;i++) {
        const repeat_slot *s=&bucket[i];
        if (s->length!=clen || s->un!=un || s->kinds!=kinds) continue;
        TRACE_COMPARE(clen);
        if (memcmp(base+s->offset,p,clen)!=0) continue;
        TRACE_HIT();
        *out=(pd_set){ .kind=s->kind, .level=s->level, .strategy=s->strategy,
                       .mem=s->mem, .wbits=s->wbits, .flevel=s->flevel,
                       .extra=s->extra, .bs=s->bs };
        *work+=s->charge;
        if (i) {
            repeat_slot saved=*s;
            bucket[i]=bucket[0];
            bucket[0]=saved;
        }
        return 1;
    }
    uint64_t before=*work;
    if (!find_setting(ws,u,un,p,clen,kinds,shape,out,work)) return 0;
    /* Only positive exact zlib/stored results, before any contextual rewrite. */
    if (out->kind==PDFD_KIND_STORED || out->kind==PDFD_KIND_ZLIB) {
        TRACE_STORE(bucket[REPEAT_WAYS-1].length);
#if REPEAT_WAYS==2
        bucket[1]=bucket[0];
#endif
        bucket[0]=(repeat_slot){ .offset=offset, .length=clen, .un=un, .charge=*work-before,
            .kinds=kinds, .bs=out->bs, .kind=(uint8_t)out->kind, .level=(uint8_t)out->level,
            .strategy=(uint8_t)out->strategy, .mem=(uint8_t)out->mem, .wbits=(uint8_t)out->wbits,
            .flevel=(uint8_t)out->flevel, .extra=(uint8_t)out->extra };
    }
    return 1;
}

/* SPDX-License-Identifier: Apache-2.0 */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define main original_selftest
#include "selftest.c"
#undef main

#ifdef CHECK_MAP
/* Check both directions of the mapping over the entire narrow-key domain. */
static void audit_map(size_t s) {
    Entry *map = malloc(MAP_SIZE * sizeof *map);
    uint32_t *last = calloc(4*s,sizeof *last);
    unsigned *forward = calloc(s,sizeof *forward);
    unsigned *reverse = calloc(narrow(s),sizeof *reverse);
    Page *pages = calloc(page_count(s),sizeof *pages);
    assert(map && last && forward && reverse && pages);
    make_map(map,last,s);
    for (size_t j=0; j<4*s; ++j) assert(last[j] == 0);
    unsigned distinct = 0;
    for (unsigned k=0; k<256; ++k) {
        for (unsigned q=0; q<17; ++q) {
            unsigned byte = q ? 15 + q : 1;
            uint32_t hash = scatter(33*k + byte);
            size_t index = hash & (s-1);
            Entry e = map[17*k + q];
            assert(e.slot < narrow(s) && e.tag == (hash >> 16));
            if (!forward[index]) {
                assert(!reverse[e.slot]);
                ++distinct;
                forward[index] = 1 + e.slot;
                reverse[e.slot] = 1 + index;
            }
            assert(reverse[e.slot] == 1 + index && forward[index] == (unsigned)e.slot + 1);
            uint16_t tag;
            if (!k) {
                assert(lookup(pages,map,s,0,0,byte,&tag) == pages + q);
                assert(tag == e.tag);
            }
            const unsigned banks[] = {1,8,9};
            for (unsigned i=0; i<3; ++i) {
                assert(lookup(pages,map,s,banks[i],k,byte,&tag) ==
                       pages + 17 + i*narrow(s) + e.slot);
                assert(tag == e.tag);
            }
        }
    }
    fprintf(stderr,"slots=%zu distinct=%u heap=%zu\n",s,distinct,scratch(s,M4_MIX));
    free(pages); free(reverse); free(forward); free(last); free(map);
}
#endif

int main(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    assert(m4_decode_heap(M4_MAX+1) == SIZE_MAX && !m4_bound(SIZE_MAX));
    assert(m4_unpack((const uint8_t *)"",0,NULL,0) != 0);
    uint8_t *x = malloc(262145);
    assert(x);
    for (unsigned i=0; i<262145; ++i) x[i] = (uint8_t)(number() & 63);
    for (size_t s=1024; s<=131072; s*=2) {
#ifdef CHECK_MAP
        audit_map(s);
#endif
        size_t n = 2*s+1;
        check(x,n,M4_MIX,0);
    }
    for (unsigned v=1; v<=2; ++v) {
        check(x,4,v,0);
        check(x,65,v,1);
        memset(x, 'k', 256);
        check(x,256,v,1);
    }
    assert(!live && trial[0] && trial[1] && trial[2]);
    fprintf(stderr,"raw=%u backoff=%u mix=%u malformed=%u resealed=%u allocation_failures=%u\n",
            trial[0],trial[1],trial[2],malformed,sealed,failures);
    free(x);
}

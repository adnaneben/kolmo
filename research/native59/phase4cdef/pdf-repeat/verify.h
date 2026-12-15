/* SPDX-License-Identifier: Apache-2.0
 * Record exact per-request trajectories from the reference, then compare
 * against the candidate. No oracle value participates in a lookup. */
typedef struct {
    size_t offset, clen, un;
    uint64_t start, end, trials;
    int matched;
} observation;
static observation events[4096];
static uint64_t ref_count;
static int audit_lookup(repeat_cache *cache, const uint8_t *base, size_t offset,
                        pd_ws *ws, const uint8_t *u, size_t un, size_t clen,
                        uint32_t kinds, const pd_shape *shape, pd_set *out, uint64_t *work) {
    CHECK(clen>=12);
    uint64_t before=*work, hits=t.hits, tries=t.trials;
    int result=enabled?repeat_lookup(cache,base,offset,ws,u,un,clen,kinds,shape,out,work):
                       find_setting(ws,u,un,base+offset,clen,kinds,shape,out,work);
    CHECK(t.requests<sizeof(events)/sizeof(*events));
    observation *e=&events[t.requests++];
    if (!enabled) *e=(observation){offset,clen,un,before,*work,t.trials-tries,result};
    else {
        CHECK(t.requests<=ref_count && e->offset==offset && e->clen==clen && e->un==un);
        CHECK(e->start==before && e->end==*work && e->matched==result);
        if (hits==t.hits) CHECK(t.trials-tries==e->trials);
        else CHECK(t.trials==tries && result && e->trials>0);
    }
    return result;
}

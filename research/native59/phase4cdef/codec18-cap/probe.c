/* SPDX-License-Identifier: Apache-2.0
 * Trace only the existing codec 18 encoder and QLFC allocations. One call
 * at a time. The encoder allocates the worker models before launching them. */
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>

typedef struct { void *ptr; size_t bytes; } allocation;
static allocation owned[1024];
static size_t live, peak;
static unsigned slots, tracing, fail_direct, refused;

static void *cap_malloc(size_t n, const char *unit) {
    if (tracing && fail_direct && strstr(unit,"bwt_stream.c")) {
        /* Wide capacity only. The suffix array comes from bigmem.h.
         * Thus the only direct malloc is the optional static retry. */
        refused++;
        return NULL;
    }
    void *p = malloc(n);
    if (p && tracing) {
        assert(slots < sizeof owned / sizeof owned[0]);
        owned[slots++] = (allocation){p,n};
        live += n;
        if (live > peak) peak = live;
    }
    return p;
}

static void cap_free(void *p) {
    if (tracing && p) {
        unsigned i = 0;
        while (i < slots && owned[i].ptr != p) i++;
        assert(i < slots);
        live -= owned[i].bytes;
        owned[i] = owned[--slots];
    }
    free(p);
}

#define malloc(n) cap_malloc(n,__FILE__)
#define free(p) cap_free(p)
#include "codecs/bwt_stream.c"
#include "algo/qlfc.c"
#undef malloc
#undef free

size_t model_size(void) { return sizeof(qlfc_model); }
size_t stage_peak(void) { return peak; }
size_t wide_extra(void) { return BWT_HEAD_MAX + 64; }

int cap_encode(const uint8_t *x, int n, uint8_t *y, size_t cap, int threads, int pct, int fail) {
    kolmo_bwt_params p = KOLMO_BWT_DEFAULTS;
    assert(!p.static_pct && p.min_block == (4<<20) && !slots && !live);
    assert(!fail || (pct && cap >= n + wide_extra()));
    if (pct == -1) p.coder = KOLMO_QLFC_STATIC;
    else p.static_pct = pct;
    peak = refused = 0;
    fail_direct = fail;
    tracing = 1;
    int r = kolmo_bwt_compress(x,y,cap,n,&p,threads);
    tracing = 0;
    assert(!live && !slots && refused == (unsigned)fail);
    return r;
}

/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code. macOS (and any linker) replacement for Codex's heap_probe.c,
 * which needs GNU ld's --wrap. It checks that phase4j's b4_encode_heap()/b4_decode_heap() bounds still cover
 * every byte that phase4j's frame, sorter, inverse and run coder request, now that the sorter keeps a second
 * bitmap (the defect of the sort_fast.c probe). Method: this one translation unit includes phase4j's frame.c,
 * sort.c and inverse.c with malloc/calloc/free renamed to counting versions, so exactly the codec's own
 * requests are counted (not the test's, not KRANS's and not the thread runtime's, as in Codex's probe: KRANS
 * is the stock src/algo/krans.c, unchanged and compiled separately). It provides begin_probe()/end_probe()
 * for Codex's phase4b/frame_test.c built with -DCHECK_HEAP, which asserts peak <= bound for every frame and
 * thread team and refuses one byte less (build.sh target "heap"). */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

typedef union { max_align_t align; size_t size; } Header;
static _Atomic size_t live,peak;
static size_t initial;
static void *hp_malloc(size_t n) {
    if(n>SIZE_MAX-sizeof(Header)) return NULL;
    Header *h=malloc(sizeof(Header)+n);
    if(!h) return NULL;
    h->size=n;
    size_t total=atomic_fetch_add(&live,n)+n,old=atomic_load(&peak);
    while(total>old && !atomic_compare_exchange_weak(&peak,&old,total)) {}
    return h+1;
}
static void *hp_calloc(size_t count,size_t width) {
    if(width && count>SIZE_MAX/width) return NULL;
    void *p=hp_malloc(count*width);
    if(p) memset(p,0,count*width);
    return p;
}
static void hp_free(void *p) {
    if(!p) return;
    Header *h=(Header *)p-1;
    atomic_fetch_sub(&live,h->size);
    free(h);
}
void begin_probe(void) {
    initial=atomic_load(&live);
    atomic_store(&peak,initial);
}
size_t end_probe(size_t bound) {
    size_t used=atomic_load(&peak)-initial;
    assert(live==initial && used<=bound);
    return used;
}
/* CLAUDE 2026-12-24 (lane M1) M1-2: sort.c's sx_alloc() and frame.c's fz_alloc() map buffers of 1 MiB and more
 * (anonymous mmap) instead of calling malloc; these two counting versions take the place of their mmap and munmap
 * (P4J_SX_MAP/UNMAP, P4J_FZ_MAP/UNMAP), so that the mapped bytes are counted exactly like allocated ones: the bound
 * must still cover them. (Lane RF's rg_alloc() maps its guard tables directly and stays uncounted, as before.)
 * [CLAUDE 2026-12-24 (lane R6): after lane G2 the guard's table is G2Mem from g2_alloc() (an mmap, 0.65 MiB, released
 * before any block is coded), likewise uncounted; rg_alloc() no longer exists.]
 * [CLAUDE 2026-12-25 (lane R7C): no longer uncounted: G2Mem and lane GT's gt_table_alloc() are counted below.] */
static _Atomic unsigned long hp_gmaps; /* CLAUDE 2026-12-25 (lane R7C): the guard's mappings counted (see below) */
#if !defined(_WIN32)
#include <sys/mman.h>
static void *hp_map(size_t n) {
    void *p=mmap(NULL,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    if(p==MAP_FAILED) return p;
    size_t total=atomic_fetch_add(&live,n)+n,old=atomic_load(&peak);
    while(total>old && !atomic_compare_exchange_weak(&peak,&old,total)) {}
    return p;
}
static int hp_unmap(void *p,size_t n) {
    atomic_fetch_sub(&live,n);
    return munmap(p,n);
}
#define P4J_SX_MAP(len) hp_map(len)
#define P4J_SX_UNMAP(p,len) hp_unmap((p),(len))
#define P4J_FZ_MAP(len) hp_map(len)
#define P4J_FZ_UNMAP(p,len) hp_unmap((p),(len))
/* CLAUDE 2026-12-25 (lane R7C): AND THE GUARD'S MAPPINGS. frame.c's g2_alloc() (G2Mem, 0.65 MiB) and lane GT's
 * gt_table_alloc() (rule 7's table on the thread team, 512 KiB) map through P4J_G2_MAP / P4J_G2_UNMAP, counted here as
 * the other mappings (lanes/R7-verify-review.md F4: before, `build.sh heap` could not see these 1.15 MiB). Every
 * mapping of the encoder and the decoder is now counted: frame.c and sort.c call mmap only through P4J_FZ_MAP,
 * P4J_SX_MAP and P4J_G2_MAP (inverse.c and model/pjm.c call none). hp_gmaps counts the guard's mappings (trial_heap
 * prints it, so the test shows that the guard ran). HP_G2_EXTRA (default 0) is the negative control: every guard
 * mapping is that many bytes larger (never touched), a deliberate over-allocation that the bound does not cover;
 * build.sh heap builds trial_heap once with it and requires the check to FAIL (lanes/R7C.md). */
#ifndef HP_G2_EXTRA
#define HP_G2_EXTRA 0
#endif
static void *hp_gmap(size_t n) { atomic_fetch_add(&hp_gmaps,1); return hp_map(n+(size_t)HP_G2_EXTRA); }
static int hp_gunmap(void *p,size_t n) { return hp_unmap(p,n+(size_t)HP_G2_EXTRA); }
#define P4J_G2_MAP(len) hp_gmap(len)
#define P4J_G2_UNMAP(p,len) hp_gunmap((p),(len))
#endif
#define malloc hp_malloc
#define calloc hp_calloc
#define free hp_free
#include "sort.c"
#include "inverse.c"
#include "frame.c"
/* CLAUDE 2026-12-17 (lane E): lane D's model too, so that the PJM state of the P4J2 policies is counted */
#include "model/pjm.c"

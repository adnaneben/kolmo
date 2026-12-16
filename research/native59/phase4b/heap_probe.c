/* SPDX-License-Identifier: Apache-2.0
 * GNU ld test only. Count requested bytes from linked objects, excluding
 * allocator headers and allocations made internally by dynamic libraries. */
#include <assert.h>
#ifdef NDEBUG
#error "Test assertions required: the checks and their CSV columns live inside assert()"
#endif
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>
typedef union { max_align_t align; size_t size; } Header;
static _Atomic size_t live,peak;
static size_t initial;
void *__real_malloc(size_t n);
void __real_free(void *ptr);
void *__wrap_malloc(size_t n) {
    if(n>SIZE_MAX-sizeof(Header)) return NULL;
    Header *h=__real_malloc(sizeof(Header)+n);
    if(!h) return NULL;
    h->size=n;
    size_t total=atomic_fetch_add(&live,n)+n,old=atomic_load(&peak);
    while(total>old && !atomic_compare_exchange_weak(&peak,&old,total)) {}
    return h+1;
}
void *__wrap_calloc(size_t count,size_t width) {
    if(width && count>SIZE_MAX/width) return NULL;
    void *p=__wrap_malloc(count*width);
    if(p) memset(p,0,count*width);
    return p;
}
void __wrap_free(void *p) {
    if(!p) return;
    Header *h=(Header *)p-1;
    atomic_fetch_sub(&live,h->size);
    __real_free(h);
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

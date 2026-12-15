/* SPDX-License-Identifier: Apache-2.0
 * Back the production TLS cache with a per-job bump arena. This bounded
 * fixture is the only supported table. Stop on unexpected growth because
 * the table writer cannot in general propagate failed suballocations. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
static _Thread_local uint8_t *arena;
static _Thread_local size_t limit, offset, outstanding;
static void *slab_alloc(size_t n) {
    size_t a = _Alignof(max_align_t);
    size_t pad = (a - offset % a) % a;
    assert(arena && pad <= limit - offset && n <= limit - offset - pad);
    void *p = arena + offset + pad;
    offset += pad + n;
    outstanding++;
    return p;
}
static void slab_free(void *p) {
    if (!p) return;
    assert((uint8_t *)p >= arena && (uint8_t *)p < arena + offset && outstanding);
    outstanding--;
}
#define malloc slab_alloc
#define free slab_free
#include "core/memory.c"
#undef free
#undef malloc

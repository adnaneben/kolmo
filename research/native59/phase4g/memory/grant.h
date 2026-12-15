/* SPDX-License-Identifier: Apache-2.0
 * Research only. One immutable, resolved cap. A zero cap admits nothing.
 * Caller owns tickets exclusively and retires all descendants before return.
 */
#ifndef G4_GRANT_H
#define G4_GRANT_H
#include <stdatomic.h>
#include <stdint.h>

typedef struct { uint64_t cap; _Atomic uint64_t held; } Pool;
typedef struct { Pool *pool; uint64_t bytes; } Ticket;

static int take(Pool *p, uint64_t n, Ticket *t) {
    if (!n || t->bytes || n > p->cap) return 0;
    uint64_t used = atomic_load(&p->held);
    do {
        if (used > p->cap - n) return 0;
    } while (!atomic_compare_exchange_weak(&p->held, &used, used + n));
    *t = (Ticket){p, n};
    return 1;
}

static int give(Ticket *t) {
    if (!t->bytes) return 0;
    uint64_t used = atomic_load(&t->pool->held);
    do {
        if (used < t->bytes) return 0;
    } while (!atomic_compare_exchange_weak(&t->pool->held, &used, used - t->bytes));
    *t = (Ticket){0};
    return 1;
}
#endif

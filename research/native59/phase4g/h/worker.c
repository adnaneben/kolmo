/* SPDX-License-Identifier: Apache-2.0
 * Reuse the untouched P4X1 worker and save its successful decoded bytes. */
#include "../../phase4cdef/exchange.h"
#include <stdio.h>
#include <stdlib.h>

static int restore(const uint8_t *y,size_t z,uint8_t *x,size_t n,int t,size_t budget) {
    int rc = x4_unpack(y,z,x,n,t,budget);
    if (!rc) {
        FILE *f = fopen(getenv("H_RESTORED"), "wb");
        if (!f || fwrite(x,1,n,f) != n || fclose(f)) abort();
    }
    return rc;
}
static size_t common_cap(size_t n) {
    size_t cap = 2 * n + 1024;
    if (cap < x4_preferred(n)) abort();
    return cap;
}
/* The "off" ablation must still veto the unsafe diffuse bypass. */
#include "../../phase4f/safe.h"
#define f4_plan(x,n,mix) f4_safe_plan(x,n,mix)
#define x4_preferred common_cap
#define x4_unpack restore
#include "../../phase4cdef/worker.c"

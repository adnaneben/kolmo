/* SPDX-License-Identifier: Apache-2.0 */
#include "lab.h"
static unsigned banks;
#include "instrument.c"

/* These are fixed-configuration research binaries. Omission masks are
 * supplied by the test harness, never a free adaptive per-file choice. */
size_t study(const uint8_t *x,size_t n,uint8_t *y,uint8_t *out,double *stats,
             unsigned mask, unsigned mode) {
    rawlen=n;
    banks=mask;
    trace=stats;
    size_t z=m4_pack_variant(x,n,y,2*n+4096,mode);
    trace=stats+CELLS;
    if (!z || m4_unpack(y,z,out,n) || memcmp(out,x,n)) FAIL();
    trace=NULL;
    if ((get32(y+4)>>30)!=M4_RAW) {
        if (memcmp(stats,stats+CELLS,CELLS*sizeof *stats)) FAIL();
        stats[NBYTES]=(double)z;
        stats[FINISH]=4;
    }
    stats[SIZE]=scratch(slots(n),mode);
    return z;
}

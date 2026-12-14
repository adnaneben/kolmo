/* SPDX-License-Identifier: Apache-2.0
 * Sparse, content-defined anchors for long, explicit-distance copies.
 * The serialized commands match the Phase 3 filter 1 grammar. */
#include "copies.h"
#include "../../phase3/filters.h"
#include <string.h>

static inline uint32_t fingerprint(const uint8_t *q)
{
    uint32_t w=(uint32_t)q[0] | ((uint32_t)q[1]<<8)
              | ((uint32_t)q[2]<<16) | ((uint32_t)q[3]<<24);
    w^=w>>13;
    w*=UINT32_C(0x7f4a7c15);
    return w^(w>>16);
}

static void emit(uint8_t *dst,size_t *cursor,size_t v)
{
    do {
        dst[--*cursor]=(uint8_t)((v&127) | ((v>=128)<<7));
        v>>=7;
    } while (v);
}

size_t p4_copies(const uint8_t *x,size_t n,uint8_t *res,void *table)
{
    if (n<=4096) return p3_copies(x,n,res,table);
    if (n>P3_LIMIT) return 0;
    enum { SPAN=128, MIN=192, MIN_WIRE=32 };
    size_t slots=256;
    while (slots<n/4 && slots<(1u<<20)) slots*=2;
    uint32_t *last=table;
    memset(last,0,slots*sizeof *last);
    size_t base=0,left=4,right=n;
    for (size_t i=0;i<=n-SPAN;) {
        uint32_t u=fingerprint(x+i);
        if (u&7) { i++; continue; }
        /* A second, distant fingerprint avoids collisions where the
         * prefix is common but the remainder is unrelated. */
        size_t h=((u>>3)^fingerprint(x+i+SPAN-4))&(slots-1);
        size_t hit=last[h];
        last[h]=(uint32_t)(i+1);
        if (!hit || memcmp(x+hit-1,x+i,SPAN)) { i++; continue; }
        size_t d=i-(hit-1),b=i,e=i+SPAN;
        while (b>base && b>d && x[b-1]==x[b-1-d]) b--;
        while (e<n && x[e]==x[e-d]) e++;
        if (e-b<MIN) { i++; continue; }
        /* An accepted span frees >=192 bytes for <=12 command bytes
         * and (once only) the 4-byte literal end pointer. */
        memcpy(res+left,x+base,b-base);
        left+=b-base;
        emit(res,&right,b-base);
        emit(res,&right,e-b-MIN_WIRE);
        emit(res,&right,d-1);
        base=e; i=e;
    }
    if (base==0) return 0;
    memcpy(res+left,x+base,n-base);
    left+=n-base;
    memmove(res+left,res+right,n-right);
    for (unsigned j=0;j<4;j++) res[j]=(uint8_t)(left>>(8*j));
    return left+n-right;
}

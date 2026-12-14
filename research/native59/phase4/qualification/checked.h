/* SPDX-License-Identifier: Apache-2.0
 * Optional test-only framing for automatic N3 blocks. An independently
 * supplied plain length and a 4-byte CRC32C over the whole native frame
 * allow detection of accidental changes before workspace admission.
 * This does not provide sender authentication or change the N3 wire image. */
#ifndef KOLMO_N59_P4_CHECKED_H
#define KOLMO_N59_P4_CHECKED_H
#include "pipeline.h"

enum { P4_CHECK_BYTES=4 };
uint32_t kolmo_crc32c(uint32_t crc,const void *buf,size_t len);

static inline void p4_append_crc(uint8_t *frame,size_t z) {
    uint32_t v=kolmo_crc32c(0,frame,z);
    for (size_t i=0;i<4;i++) frame[z+i]=(uint8_t)(v>>(8*i));
}

/* Accept only automatic filter-4 outcomes. Never use m, log, count or z
 * from a frame to allocate. The caller has already bounded n and len. */
static inline size_t p4_checked_need(const uint8_t *frame,size_t len,size_t n) {
    if (!frame || n>P3_LIMIT || len<P3_HEADER+P4_CHECK_BYTES ||
        len>n+P3_HEADER+P4_CHECK_BYTES) return SIZE_MAX;
    size_t z=len-P4_CHECK_BYTES;
    uint32_t want=kolmo_crc32c(0,frame,z);
    for (size_t i=0;i<4;i++) {
        if (frame[z+i]!=(uint8_t)(want>>(8*i)) ||
            frame[4+i]!=(uint8_t)(n>>(8*i)) ||
            frame[16+i]!=(uint8_t)((z-P3_HEADER)>>(8*i))) return SIZE_MAX;
    }
    if (frame[0]!='N' || frame[1]!='3') return SIZE_MAX;
    unsigned sample=frame[2]>>7,f=frame[2]&7,c=(frame[2]>>3)&15;
    uint32_t m=0;
    for (size_t i=0;i<4;i++) m|=(uint32_t)frame[8+i]<<(8*i);
    if ((f==0 && m!=n) || (f==1 && (!m || m>7*n/8)) ||
        (f==2 && (c!=6 || m<=n || m-n>9 || m>P3_LIMIT)) || f>2 ||
        (sample && c>2) || (c==6 && f!=2) || c>6 || c==5) return SIZE_MAX;
    return sample?p3_sampled_dec_bytes(n):p3_auto_dec_bytes(n);
}
#endif

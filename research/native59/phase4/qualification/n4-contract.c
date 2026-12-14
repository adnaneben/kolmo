/* SPDX-License-Identifier: Apache-2.0
 * The actual crew can be smaller than requested and smaller than a batch.
 * Compare exact outputs against serial with different scratch contents.
 * Recompute CRC with the production primitive rather than integrity.h. */
#include "parallel.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include "arch/x86_64/crc32c_sse42.c"
#include "arch/aarch64/crc32c_arm.c"
#include "arch/crc32c.c"

#ifdef NDEBUG
#error "Assertions must be enabled"
#endif

static uint32_t get(const uint8_t *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static unsigned trials;
static uint32_t digest;

static void exercise(kolmo_crew *crew,size_t n,unsigned coder,unsigned split) {
    const size_t a=p3_auto_enc_bytes(n),b=p3_sampled_dec_bytes(n);
    uint8_t *raw=malloc(n), *frame=malloc(n+24), *out=malloc(n+1);
    uint8_t *e=malloc(a), *d=malloc(b);
    assert(raw && frame && out && e && d);
    uint32_t r=0x0091ef45;
    for(size_t j=0;j<n;j++) {
        r^=r<<13; r^=r>>17; r^=r<<5;
        raw[j]=(uint8_t)(r&7);
    }
    size_t z,t;
    memset(e,0x91,a);
    assert(!p3_pack_sampled(raw,n,frame,n+24,&z,e,a,coder,split));
    assert(z<n && !memcmp(frame,"N4",2) && frame[2]==128+8*coder && frame[3]==split);
    assert(get(frame+8)==n && get(frame+16)==z-24);
    uint32_t crc=kolmo_crc32c(0,frame,20);
    crc=kolmo_crc32c(crc,frame+24,z-24);
    crc=kolmo_crc32c(crc,raw,n);
    assert(crc==get(frame+20));
    digest=kolmo_crc32c(digest,frame,z);

    uint8_t *other=malloc(z);
    assert(other);
    memset(e,0x0d,a);
    assert(!p4_pack_crew(raw,n,other,z,&t,e,a,coder,split,crew,16));
    assert(t==z && !memcmp(other,frame,z));
    free(other);
    other=malloc(z-1);
    assert(other && p4_pack_crew(raw,n,other,z-1,&t,e,a,coder,split,crew,16) && !t);
    out[n]=47;
    assert(!p3_unpack_crew(frame,z,out,n,d,b,crew,16));
    assert(!memcmp(out,raw,n) && out[n]==47);
    /* Correctly processed payload, wrong CRC must be refused. */
    frame[20]^=1;
    assert(p3_unpack_crew(frame,z,out,n,d,b,crew,16)!=0 && out[n]==47);
    ++trials;
    free(other); free(e); free(d); free(out); free(frame); free(raw);
}

int main(void) {
    kolmo_crew *crew=kolmo_crew_create(2);
    assert(kolmo_crew_size(crew)==2);
    /* Includes serial fallback, three-way batches and partial final chunks. */
    for(unsigned c=0;c<=1;c++) {
        exercise(crew,32769,c,14);
        exercise(crew,606211,c,14);
        exercise(crew,720907,c,16);
    }
    kolmo_crew_destroy(crew);
    printf("N4 crew=2 requested=16 cases=%u checksum=%08x\n",trials,digest);
    return 0;
}

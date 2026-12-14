/* SPDX-License-Identifier: Apache-2.0
 * Admission-only batch accounting over the generated expanding table stream.
 * No codec operation is timed and no allocation is presented as physical RSS. */
#include <assert.h>
#ifdef NDEBUG
#error "Test assertions required"
#endif
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include "constants.h"
#include "admission.h"
#include "probe.h"
#include "../../phase4c/model/model.h"
#include "../../phase4b/frame.h"

/* model.o is shared with the concurrent probe, which interposes this symbol. */
void *rx_calloc(size_t count,size_t size) {
    return trace_calloc(count,size);
}

static void row(const char *name,size_t count,size_t packs,size_t reads,size_t capacity,
                uint64_t extra,RXPlan p,uint64_t declared) {
    printf("%s,%zu,%zu,%zu,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64
           ",%" PRIu64 ",%" PRIu64 "\n",name,count,packs,reads,capacity,extra,
           p.buffers,p.heap,p.need,declared);
}

static void batch(const char *name,const uint8_t *x,size_t raw,size_t n,
                  const uint8_t *frame,size_t z,size_t count,int pattern) {
    enum { MAX=10 };
    const uint64_t extra=12345;
    const size_t capacity=x4_bound(n);
    RXSlot slots[MAX];
    uint64_t buffers=0,heap=0;
    size_t packs=0,reads=0;
    assert(count && count<=MAX);
    for(size_t i=0;i<count;i++) {
        int rd=pattern==1 || (pattern==2 && (i&1));
        slots[i]=(RXSlot){rd?RX_READ:RX_PACK,4,X4_MODEL,1,
                          rd?frame:x,raw,n,rd?z:capacity};
        RXPlan one;
        assert(rx_admit(slots+i,1,0,UINT64_MAX,&one)==RX_OK);
        assert(one.need==one.buffers+one.heap);
        assert(UINT64_MAX-buffers>=one.buffers && UINT64_MAX-heap>=one.heap);
        buffers+=one.buffers;
        heap+=one.heap;
        if(rd) reads++; else packs++;
    }
    RXPlan p;
    assert(rx_admit(slots,count,extra,UINT64_MAX,&p)==RX_OK);
    assert(p.buffers==buffers && p.heap==heap && p.need==extra+buffers+heap);
    assert(rx_admit(slots,count,extra,p.need-1,&p)==RX_OVER);
    assert(rx_admit(slots,count,extra,p.need,&p)==RX_OK);
    uint64_t declared=kmem_declared(kmem_code(p.need));
    assert(declared>=p.need);
    row(name,count,packs,reads,capacity,extra,p,declared);
}

int main(int argc,char **argv) {
    /* admission.h is shared with the broader probe. Keep its full API visible
     * under -Werror even though this executable exercises rx_admit directly. */
    (void)rx_publish;
    assert(argc==2);
    const size_t raw=32768*11;
    FILE *f=fopen(argv[1],"rb");
    assert(f && !fseek(f,0,SEEK_END));
    long extent=ftell(f);
    assert(extent>0 && !fseek(f,0,SEEK_SET));
    size_t n=(size_t)extent;
    assert(rx_length(4,raw,n)==RX_OK);
    uint8_t *x=malloc(n),*frame=malloc(x4_preferred(n));
    assert(x && frame && fread(x,1,n,f)==n && !fclose(f));
    size_t z=x4_pack(x,n,frame,x4_preferred(n),X4_MODEL,1,SIZE_MAX);
    assert(z>X4_HEADER && z<x4_bound(n) && frame[4]==X4_MODEL+1);
    puts("test,jobs,packs,reads,common_pack_capacity,extra,buffers,heap,need,rounded_declaration");
    const size_t counts[]={1,2,4,10};
    for(size_t i=0;i<sizeof(counts)/sizeof(*counts);i++) {
        batch("pack",x,raw,n,frame,z,counts[i],0);
        batch("read",x,raw,n,frame,z,counts[i],1);
        batch("mixed",x,raw,n,frame,z,counts[i],2);
    }
    free(x);free(frame);
}

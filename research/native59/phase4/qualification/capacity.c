/* SPDX-License-Identifier: Apache-2.0 */
#include "checked.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include "arch/x86_64/crc32c_sse42.c"
#include "arch/aarch64/crc32c_arm.c"
#include "arch/crc32c.c"

#ifdef NDEBUG
#error "The checks must run"
#endif

static unsigned checks,raw,stored,guarded,filters,coders,samples;
static uint32_t digest;

static void trial(size_t n,unsigned family,unsigned sampled,unsigned recipe) {
    const size_t cap=n+P3_HEADER;
    uint8_t *x=malloc(n+1),*frame=malloc(cap+4),*test=malloc(cap+65),*out=malloc(n+1);
    const size_t a=p3_auto_enc_bytes(n);
    uint8_t *arena=malloc(a?a:1);
    assert(x && frame && test && out && arena);
    uint32_t r=29971;
    for(size_t i=0;i<n;i++) {
        r^=r<<13; r^=r>>17; r^=r<<5;
        if (family==0) x[i]=(uint8_t)r;
        else if (family==1) x[i]=(uint8_t)(r&7);
        else if (family==2) x[i]=(uint8_t)i;
        else x[i]=i%4?(uint8_t)r:42;
    }

    size_t z=0,k=0;
    #define TRY(dst,limit,w) (sampled?p3_pack_sampled(x,n,dst,limit,w,arena,a,recipe,0): \
                             p3_pack(x,n,dst,limit,w,arena,a,4,recipe,0))
    memset(arena,0x16,a);
    assert(!TRY(frame,cap,&z) && z>=P3_HEADER && z<=cap);
    const size_t caps[]={z-1,z,cap,cap+64};
    for (size_t i=0;i<sizeof caps/sizeof *caps;i++) {
        size_t limit=caps[i];
        memset(arena,0xde,a);
        memset(test,0x71,cap+65);
        int rc=TRY(test,limit,&k);
        if (limit<z) assert(rc && !k);
        else assert(!rc && k==z && !memcmp(frame,test,z));
        assert(test[limit]==0x71);
    }
    free(arena);
    filters|=1u<<(frame[2]&7);
    coders|=1u<<((frame[2]>>3)&15);
    samples+=frame[2]>>7;
    if (z==cap) {
        assert(frame[2]==32 && !memcmp(frame+P3_HEADER,x,n));
        stored++;
    }
    if (z+4>=n) raw++; /* external store wins on equal price */
    p4_append_crc(frame,z);
    size_t need=p4_checked_need(frame,z+4,n);
    assert(need!=SIZE_MAX);
    uint8_t *work=malloc(need?need:1);
    assert(work);
    out[n]=0x6e;
    if (need) assert(p3_unpack(frame,z,out,n,work,need-1));
    assert(!p3_unpack(frame,z,out,n,work,need));
    assert(!memcmp(out,x,n) && out[n]==0x6e);
    digest=kolmo_crc32c(digest,frame,z);
    free(work);
    if (n<=512) {
        for(size_t i=0;i<z+4;i++) for(unsigned bit=0;bit<8;bit++) {
            frame[i]^=(uint8_t)(1u<<bit);
            assert(p4_checked_need(frame,z+4,n)==SIZE_MAX);
            frame[i]^=(uint8_t)(1u<<bit);
            ++guarded;
        }
    }
    assert(p4_checked_need(frame,z+4,n+1)==SIZE_MAX);
    assert(p4_checked_need(frame,z+3,n)==SIZE_MAX);
    assert(p4_checked_need(frame,z+4,P3_LIMIT+1)==SIZE_MAX);
    ++checks;
    free(x); free(frame); free(test); free(out);
}

int main(void) {
    assert(kolmo_crc32c(0,"123456789",9)==0xe3069283u);
    static const size_t sizes[]={0,1,2,32,33,64,257,512,513,2048,4096,4097,8192,65539};
    for(size_t i=0;i<sizeof sizes/sizeof *sizes;i++)
        for(unsigned family=0;family<4;family++)
            for(unsigned sampled=0;sampled<2;sampled++)
                for(unsigned c=5;c<=7;c+=2) trial(sizes[i],family,sampled,c);
    printf("checks=%u literal=%u external_raw=%u filters=%x coders=%x sampled=%u crc_flips=%u fingerprint=%08x\n",
           checks,stored,raw,filters,coders,samples,guarded,digest);
    assert(filters==7 && samples && raw && stored && guarded);
}

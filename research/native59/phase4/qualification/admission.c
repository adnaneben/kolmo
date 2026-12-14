/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include "main-memory.h"
#include "admission.h"

int main(void) {
    const size_t sizes[]={0,1,7,255,65535,1<<20,8<<20,32<<20,128<<20};
    const unsigned slots[]={1,2,4,8,10,16};
    struct p4_budget b,t;
    unsigned checked=0;
    puts("input_B,policy,encode_slots,decode_slots,enc_arena_B,dec_arena_B,enc_live_B,dec_live_B,code,declared_B,cap_B");
    for (size_t i=0;i<sizeof sizes/sizeof *sizes;i++)
    for (unsigned p=0;p<3;p++)
    for (size_t j=0;j<sizeof slots/sizeof *slots;j++)
    for (unsigned k=0;k<2;k++) {
        size_t n=sizes[i];
        uint64_t e=slots[j],d=k?e:1;
        if (k && d==1) continue;
        assert(!p4_admit(n,p,e,d,0,0,UINT64_MAX,&b));
        uint64_t io=2*n+24;
        assert(b.enc_peak==((io+b.enc_arena+7)/8)*8*e);
        assert(b.dec_peak==((io+b.dec_arena+7)/8)*8*d);
        assert(kmem_declared(b.code)>=b.dec_peak && kmem_declared(b.code-1)<b.dec_peak);
        assert(!p4_admit(n,p,e,d,0,0,b.required,&t));
        assert(p4_admit(n,p,e,d,0,0,b.required-1,&t)==1);
        assert(!p4_admit(n,p,e,d,123,456,UINT64_MAX,&t));
        assert(t.enc_peak==b.enc_peak+123 && t.dec_peak==b.dec_peak+456);
        if (n==P3_LIMIT) {
            assert(b.enc_arena==((uint64_t)686<<20)+(p==2?n+24:0));
            assert(b.dec_arena==((uint64_t)560<<20)+(p==1?17*1024:0));
        }
        printf("%zu,%u,%"PRIu64",%"PRIu64",%"PRIu64",%"PRIu64",%"PRIu64",%"PRIu64",%u,%"PRIu64",%"PRIu64"\n",
            n,p,e,d,b.enc_arena,b.dec_arena,b.enc_peak,b.dec_peak,b.code,b.declared,b.required);
        checked++;
    }
    assert(checked==297);
    uint64_t ignored=0;
    assert(p4_total(1,UINT64_MAX,1,0,&ignored)<0);
    assert(p4_admit(P3_LIMIT+1,0,1,1,0,0,UINT64_MAX,&b)<0);
    assert(p4_admit(1,3,1,1,0,0,UINT64_MAX,&b)<0);
    assert(p4_admit(1,0,0,1,0,0,UINT64_MAX,&b)<0);
    assert(p4_admit(1,0,1,0,0,0,UINT64_MAX,&b)<0);
    assert(p4_admit(1,0,UINT64_MAX,1,0,0,UINT64_MAX,&b)<0);
    assert(p4_admit(1,0,1,1,0,UINT64_MAX,UINT64_MAX,&b)<0);
    assert(p4_admit(1,0,1,1,0,kmem_declared(255),UINT64_MAX,&b)<0);
    assert(p4_admit(1,0,1,1,0,0,0,&b)==1);
    fprintf(stderr,"%u budget cases, nine invalid or zero-limit checks passed\n",checked);
}

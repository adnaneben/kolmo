/* SPDX-License-Identifier: Apache-2.0 */
#include "exchange.h"
#include "../phase4b/frame.h"
#include "../phase4c/model/model.h"
#include <string.h>
#include <stdlib.h>
uint32_t kolmo_crc32c(uint32_t,const void *,size_t);

static uint32_t get(const uint8_t *p) {
    uint32_t v=0;
    for(unsigned i=0;i<4;i++) v|=(uint32_t)p[i]<<(8*i);
    return v;
}
static void put(uint8_t *p,uint32_t v) {
    for(unsigned i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i));
}
static uint32_t crc(const uint8_t *y,size_t z) {
    return kolmo_crc32c(kolmo_crc32c(0,y,16),y+X4_HEADER,z-X4_HEADER);
}
size_t x4_bound(size_t n) {
    return n<=X4_MAX?n+X4_HEADER:0;
}
size_t x4_preferred(size_t n) {
    return n<=X4_MAX?X4_HEADER+b4_bound(n):0;
}
static size_t payload_bound(size_t n,int arm) {
    return arm==X4_RAW?n:arm==X4_MODEL?m4_bound(n):b4_bound(n);
}
int x4_tag(int arm) {
    if(arm<X4_RAW || arm>X4_MODEL) return -1;
    return arm==X4_RAW?0:arm==X4_MODEL?X4_MODEL+1:arm==B4_SMALL?B4_SMALL+1:B4_PREDICT+1;
}
size_t x4_encode_heap(const uint8_t *x,size_t n,int arm,int t,size_t cap) {
    if(!x || n>X4_MAX || arm<X4_RAW || arm>X4_MODEL || t<1 || t>16 || cap<X4_HEADER)
        return SIZE_MAX;
    if(arm==X4_RAW) return 0;
    size_t h=arm==X4_MODEL?m4_encode_heap(n):b4_encode_heap(x,n,arm,t);
    size_t b=payload_bound(n,arm);
    return h==SIZE_MAX?SIZE_MAX:h+(cap-X4_HEADER>=n && b>cap-X4_HEADER?b:0);
}
size_t x4_pack(const uint8_t *x,size_t n,uint8_t *y,size_t cap,int arm,int t,size_t budget) {
    size_t need=x4_encode_heap(x,n,arm,t,cap);
    if(!y || need==SIZE_MAX || need>budget) return 0;
    size_t b=payload_bound(n,arm),z=n;
    uint8_t *p=y+X4_HEADER,*tmp=NULL;
    if(arm!=X4_RAW) {
        /* Below n, raw cannot fit. Nested failure then never needs
         * disambiguation from raw fallback. For [n,b) stage the attempt. */
        if(cap-X4_HEADER<n) b=cap-X4_HEADER;
        else if(b>cap-X4_HEADER) {
            tmp=malloc(b);
            if(!tmp) return 0;
            p=tmp;
        }
        z=arm==X4_MODEL?m4_pack(x,n,p,b):b4_pack_limited(x,n,p,b,arm,t,need-(tmp?b:0));
        if(!z) { free(tmp); return 0; }
        if(z>=n) { arm=X4_RAW; z=n; }
    }
    if(z>cap-X4_HEADER) { free(tmp); return 0; }
    if(arm==X4_RAW) memcpy(y+X4_HEADER,x,n);
    else if(tmp) memcpy(y+X4_HEADER,tmp,z);
    free(tmp);
    memcpy(y,"P4X1",4);
    put(y+4,(uint32_t)x4_tag(arm));
    put(y+8,(uint32_t)n);
    put(y+12,(uint32_t)z);
    put(y+16,crc(y,X4_HEADER+z));
    return X4_HEADER+z;
}
size_t x4_decode_heap(const uint8_t *y,size_t z,size_t n,int t) {
    if(!y || n>X4_MAX || t<1 || t>16 || z<X4_HEADER || z>x4_bound(n) ||
       memcmp(y,"P4X1",4) || get(y+4)>7 || x4_tag((int)get(y+4)-1)!=(int)get(y+4) ||
       get(y+8)!=n || get(y+12)!=z-X4_HEADER || get(y+16)!=crc(y,z)) return SIZE_MAX;
    int arm=(int)get(y+4)-1;
    size_t k=z-X4_HEADER;
    const uint8_t *p=y+X4_HEADER;
    if(arm==X4_RAW) return k==n?0:SIZE_MAX;
    if(k>=n || k<16) return SIZE_MAX;
    if(arm==X4_MODEL) return memcmp(p,"M4C1",4) ||
        get(p+4)!=((uint32_t)M4_MIX<<30 | (uint32_t)n)?SIZE_MAX:m4_decode_heap(n);
    if(get(p+8)!=(arm==B4_SMALL?1u<<20:1u<<22)) return SIZE_MAX;
    return b4_decode_heap(p,k,n,t);
}
int x4_unpack(const uint8_t *y,size_t z,uint8_t *x,size_t n,int t,size_t budget) {
    size_t h=x4_decode_heap(y,z,n,t);
    if(!x || h==SIZE_MAX || h>budget) return -1;
    int arm=(int)get(y+4)-1;
    const uint8_t *p=y+X4_HEADER;
    if(arm==X4_RAW) { memcpy(x,p,n); return 0; }
    if(arm==X4_MODEL) return m4_unpack(p,z-X4_HEADER,x,n);
    return b4_unpack_limited(p,z-X4_HEADER,x,n,t,budget);
}

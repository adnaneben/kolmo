/* SPDX-License-Identifier: Apache-2.0
 * Research overlay only. Must be included after kg_encode_img8 in the
 * graph translation unit and decoded only in the private container.
 */
#include "residual.h"

static int ar_shape(size_t n, size_t W, unsigned C, size_t h) {
    return (C==1 || C==3) && W>=C && W<=8192 && W%C==0 && n<=(1u<<20) &&
           h<=8192 && h<=n && (n-h)%W==0 && (n-h)/W>=4;
}
static uint8_t *ar_prefix(uint8_t *p,int design,size_t W,unsigned C,size_t h,size_t m) {
    *p++='G'; *p++=design==14 ? 1 : 'A'; *p++=1;
    *p++=KG_IMG8; *p++=1; *p++=0; *p++=2;
    uint8_t *len=p++;
    p=kg_uvw(p,W); *p++=(uint8_t)C; p=kg_uvw(p,h);
    *len=(uint8_t)(p-len-1);
    *p++=2; *p++=1; *p++=(uint8_t)design;
    return kg_uvw(p,m);
}
static size_t a_graph(codec_ctx *x, int design, const uint8_t *src, size_t n,
                      size_t W, unsigned C, size_t h, uint8_t *dst, size_t cap) {
    if (!ar_shape(n,W,C,h) || (design!=1 && design!=2 && design!=14) ||
        !src || !dst || cap<=h+64) return 0;
    size_t m=n-h, limit=cap-h-64;
    if (limit>m) limit=m;
    uint8_t *r=malloc(m);
    if (!r) return 0;
    kg_img8_fwd(src+h,m,W,C,r);
    size_t z=design==14 ? codec_compress(x,C_RANS,0,r,m,dst+48,limit)
                        : ar_body(0,design,r,dst+48,limit,m,W,C);
    free(r);
    if (!z || z>limit) return 0;
    uint8_t *p=ar_prefix(dst,design,W,C,h,m);
    p=kg_uvw(p,z);
    /* Prefix <= 22 bytes. Suffix <= 6 bytes. Room for both reserved above. */
    memmove(p,dst+48,z); p+=z;
    *p++=2; *p++=0; p=kg_uvw(p,h); p=kg_uvw(p,h);
    memcpy(p,src,h); p+=h;
    return (size_t)(p-dst)<n ? (size_t)(p-dst) : 0;
}
static int a_decode(const uint8_t *p,size_t n,uint8_t *out,size_t len) {
    if (!p || !out || n<20 || n>=len || len>(1u<<20)) return -1;
    size_t i=8;
    uint64_t W,h,z;
    if (kg_getuv(p,n,&i,&W) || i>=n || W>8192) return -1;
    unsigned C=p[i++];
    if (kg_getuv(p,n,&i,&h) || n-i<3 || h>8192 || !ar_shape(len,W,C,h)) return -1;
    unsigned design=p[i+2];
    if (design!=1 && design!=2) return -1;
    size_t m=len-h;
    uint8_t tmp[48], *q=ar_prefix(tmp,design,W,C,h,m);
    i=(size_t)(q-tmp);
    if (i>=n || kg_getuv(p,n,&i,&z) || z>n-i || z<4) return -1;
    q=kg_uvw(q,z);
    if (i!=(size_t)(q-tmp) || memcmp(p,tmp,i)) return -1;
    q=tmp; *q++=2; *q++=0; q=kg_uvw(q,h); q=kg_uvw(q,h);
    size_t foot=(size_t)(q-tmp);
    if (n-i-z!=foot+h || memcmp(p+i+z,tmp,foot)) return -1;
    uint8_t *r=malloc(m);
    if (!r) return -1;
    size_t ok=ar_body(1,design,p+i,r,z,m,W,C);
    if (ok) {
        memcpy(out,p+n-h,h);
        kg_img8_back(r,m,W,C,out+h);
    }
    free(r);
    return ok ? 0 : -1;
}

/* SPDX-License-Identifier: Apache-2.0
 * Laboratory adapter for one generated file per call. No public format changes.
 * The caller must serialize entry. The codec may use its own workers. */
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>
#include <pthread.h>
#include "kolmo.h"
#include "codecs/bwt_stream.h"
#include "algo/klz.h"
#include "algo/klzma.h"

_Static_assert(!KOLMO_BWT_STATIC_PCT,"optional retry has to stay off");
#define NLOG 1024
struct event { uint64_t worker, codec, raw, size, cap, level; };
static struct event events[NLOG];
static atomic_uint used;

void i4_log(int codec, size_t raw, size_t z, size_t cap, int level) {
    unsigned at=atomic_fetch_add(&used,1);
    if(at<NLOG) events[at]=(struct event){(uintptr_t)pthread_self(),(unsigned)codec,raw,z,cap,(unsigned)level};
}
unsigned i4_events(struct event *dst){
    unsigned n=atomic_load(&used);
    if(n<=NLOG) memcpy(dst,events,n*sizeof *events);
    return n;
}
int64_t i4_size(const uint8_t *x,size_t n){return kolmo_frame_size(x,n);}
int64_t i4_decl(const uint8_t *x,size_t n){return kolmo_decode_memory(x,n);}
#ifdef I4_ALT
extern int64_t i4_system(const uint8_t*,size_t,uint8_t*,size_t,const kolmo_params*,int,int);
#endif
int64_t i4_encode(const uint8_t *x, size_t n, uint8_t *out, size_t cap, int l, int t,
                   uint64_t mem,int rebuild,int policy) {
    atomic_store(&used,0);
    kolmo_params p={0};
    if(kolmo_params_for_level(l,&p)||t<1||t>10||n>(128u<<20))return -100;
    p.threads=t; p.mem_limit=mem;
#ifdef KOLMO_T_REBUILD
    if(rebuild)p.transforms|=KOLMO_T_REBUILD;
#else
    if(rebuild)return -101;
#endif
#ifdef I4_ALT
    return i4_system(x,n,out,cap,&p,l,policy);
#else
    (void)policy;
    return kolmo_compress(x,n,out,cap,&p);
#endif
}
int64_t i4_decode(const uint8_t *x,size_t z,uint8_t *out,size_t cap,int t,uint64_t mem){
    kolmo_decode_limits lim={0};
    lim.max_output_bytes=cap; lim.max_memory=mem;
    if(kolmo_frame_size(x,z)!=(int64_t)z) return -102;
    return kolmo_decompress_limited(x,z,out,cap,t,&lim);
}
#ifndef I4_PRIVATE
static const kolmo_bwt_params defaults=KOLMO_BWT_DEFAULTS;
int64_t i4_direct(int id,int enc,const uint8_t *x,size_t len,uint8_t *out,size_t cap,int t){
    if(id==18) return enc ? kolmo_bwt_compress(x,out,cap,(int)len,&defaults,t)
                         : kolmo_bwt_decompress(x,len,out,(int)cap,t);
    if(enc){
#ifdef KOLMO_T_REBUILD
        if(id==28) return kolmo_klz_compress(x,len,out,cap,3);
        if(id==32) return kolmo_klzh2_compress_mt(x,len,out,cap,9,t,0);
        if(id==24) return kolmo_klzma_compress_mt(x,len,out,cap,8,t);
#endif
    }else{
        if(id==28) return kolmo_klz_decompress(x,len,out,cap);
        if(id==32) return kolmo_klzh2_decompress(x,len,out,cap);
        if(id==24) return kolmo_klzma_decompress(x,len,out,cap);
    }
    return -103;
}
#endif

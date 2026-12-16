/* SPDX-License-Identifier: Apache-2.0
 * Strict buffer/range test bridge. All buffers are disjoint, owned by Python. */
#include "kolmo.h"
#include <stdint.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
int setup(void) {
#ifdef __APPLE__
    if (pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0) ||
        qos_class_self()!=QOS_CLASS_BACKGROUND) return -1;
#endif
    kolmo_set_memlimit((uint64_t)1<<30);
    return 0;
}
int64_t pack_buffer(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,int level,int team) {
    kolmo_params p={0};
    if (n > ((64u<<20)+1) || kolmo_params_for_level(level,&p)) return -99;
    p.threads=team;
    p.mem_limit=(uint64_t)1<<30;
    return kolmo_compress(src,n,dst,cap,&p);
}
int64_t read_buffer(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,int team) {
    kolmo_decode_limits lim={0};
    lim.max_memory=(uint64_t)1<<30;
    lim.max_output_bytes=cap;
    if (kolmo_frame_size(src,n)!=(int64_t)n) return -99;
    return kolmo_decompress_limited(src,n,dst,cap,team,&lim);
}
int64_t slice_buffer(const uint8_t *src,size_t n,size_t off,size_t len,uint8_t *dst,int team) {
    return kolmo_read_range(src,n,off,len,dst,team);
}
void trim_buffers(void) { kolmo_release_buffers(); }

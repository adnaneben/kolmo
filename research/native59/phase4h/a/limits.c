/* SPDX-License-Identifier: Apache-2.0
 * Test exact caps, one byte below each cap, and repeated calls in one process. */
#include "kolmo.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

#define REQUIRE(ok) do { if (!(ok)) { fprintf(stderr, "check failed on line %d\n", __LINE__); return 1; } } while (0)

int main(void) {
#ifdef __APPLE__
    REQUIRE(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    REQUIRE(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    enum { n = 16387, cap = 2*n + 4096 };
    static uint8_t x[n], y[cap+1], again[cap+1], back[n+1];
    REQUIRE(fread(x,1,n,stdin)==n && fgetc(stdin)==EOF && !ferror(stdin));
    kolmo_params p = {0};
    REQUIRE(!kolmo_params_for_level(9,&p));
    p.threads = 1;
    uint64_t floor_bytes = kolmo_mem_floor(p.mode);
    REQUIRE(floor_bytes == (UINT64_C(1)<<30));
    y[cap] = again[cap] = back[n] = 0xa5;
    p.mem_limit = UINT64_C(512)<<20;
    int64_t h = kolmo_compress(x,n,y,cap,&p);
    REQUIRE(h == KOLMO_ERR_MEMORY);
    p.mem_limit = floor_bytes-1;
    int64_t s = kolmo_compress(x,n,y,cap,&p);
    REQUIRE(s == KOLMO_ERR_MEMORY);
    p.mem_limit = floor_bytes;
    int64_t z = kolmo_compress(x,n,y,cap,&p);
    REQUIRE(z > 0 && z <= cap);
    REQUIRE(kolmo_frame_size(y,z)==z);
    int64_t need = kolmo_decode_memory(y,z);
    REQUIRE(need > 1 && (uint64_t)need <= floor_bytes);
    kolmo_decode_limits lim = {0};
    lim.max_output_bytes = n;
    lim.max_memory = need-1;
    memset(back,0xc6,n);
    int64_t r = kolmo_decompress_limited(y,z,back,n,1,&lim);
    REQUIRE(r == KOLMO_ERR_MEMORY);
    for (size_t i=0;i<n;i++) REQUIRE(back[i]==0xc6);
    lim.max_memory = need;
    REQUIRE(kolmo_decompress_limited(y,z,back,n,1,&lim)==n && !memcmp(x,back,n));
    REQUIRE(kolmo_compress(x,n,again,cap,&p)==z && !memcmp(again,y,z));
    kolmo_release_buffers();
    REQUIRE(kolmo_compress(x,n,again,cap,&p)==z && !memcmp(again,y,z));
    REQUIRE(kolmo_decompress_limited(again,z,back,n,1,&lim)==n && !memcmp(x,back,n));
    REQUIRE(y[cap]==0xa5 && again[cap]==0xa5 && back[n]==0xa5);
    fprintf(stderr,"%" PRId64 " %" PRId64 " %" PRIu64 " %" PRId64 " %" PRId64 "\n", h,s,floor_bytes,need,r);
    REQUIRE(fwrite(y,1,(size_t)z,stdout)==(size_t)z && !fflush(stdout));
    return 0;
}

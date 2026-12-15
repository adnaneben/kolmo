/* SPDX-License-Identifier: Apache-2.0
 * Single process allocation and sanitizer checks. stdout is a transcript of
 * each original, packed and restored body for the driver to hash. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

static size_t budget=SIZE_MAX;
static void *limited(size_t count,size_t bytes) {
    assert(count==1);
    return bytes<=budget ? calloc(count,bytes) : NULL;
}
#define calloc limited
#include "d.c"
#undef calloc

static void clean(const uint8_t *out,size_t len) {
    while (len--) assert(*out++==0x8b);
}

static void log_bytes(const void *p,size_t n) {
    for (unsigned i=0;i<4;i++) assert(putchar((int)((n>>(8*i))&255))!=EOF);
    assert(fwrite(p,1,n,stdout)==n);
}

int main(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
#endif
    unsigned accepted=0, denied=0, bad=0, valid=0;
    uint32_t state=0x4d0e;
    size_t lengths[]={0,1,9,10,11,12,15,16,17,31,65,97,191,192,193,4095,
                      4096,4097,65535,65536,65537};
    for (unsigned t=0;t<sizeof lengths/sizeof *lengths;t++) {
        size_t n=lengths[t];
        for (unsigned pattern=0;pattern<4;pattern++) {
            size_t cap=2*n+4096;
            uint8_t *x=malloc(n+1), *y=malloc(cap), *r=malloc(n+1), *v=malloc(cap);
            assert(x && y && r && v);
            for (size_t i=0;i<n;i++) {
                state=state*UINT32_C(1664525)+UINT32_C(1013904223);
                x[i]=pattern==0 ? 0 : pattern==1 ? i%13 :
                     pattern==2 ? (state>>24)%6 : state>>24;
            }
            memset(y,0x8b,cap);
            size_t z=h4d_enc(x,n,y,cap);
            clean(y+z,cap-z);
            if (z) {
                accepted++;
                assert(z<n && z>=10);
                budget=sizeof(Model)+z-1;
                memset(v,0x8b,cap);
                assert(!h4d_enc(x,n,v,z));
                clean(v,cap);
                budget++;
                assert(!h4d_enc(x,n,v,z-1));
                clean(v,cap);
                assert(h4d_enc(x,n,v,z)==z && !memcmp(v,y,z));
                clean(v+z,cap-z);
                memset(r,0x8b,n+1);
                budget=sizeof(Model)+n-1;
                assert(h4d_dec(y,z,r,n));
                clean(r,n+1);
                budget++;
                assert(h4d_dec(y,z,r,n-1) && h4d_dec(y,z,r,n+1));
                assert(h4d_dec(y,z-1,r,n) && h4d_dec(y,z+1,r,n));
                clean(r,n+1);
                assert(!h4d_dec(y,z,r,n) && r[n]==0x8b && !memcmp(x,r,n));
                log_bytes(x,n);
                log_bytes(y,z);
                log_bytes(r,n);
                budget=SIZE_MAX;
                if (n==193 || n==4096) {
                    for (size_t i=0;i<z && i<28;i++) {
                        y[i]^=1u<<(i%8);
                        memset(r,0x8b,n+1);
                        if (h4d_dec(y,z,r,n)) {
                            bad++;
                            clean(r,n+1);
                        } else {
                            /* The envelope must check integrity. A canonical
                             * different message can be meaningful here. */
                            valid++;
                            assert(h4d_enc(r,n,v,z)==z && !memcmp(v,y,z));
                            log_bytes(r,n);
                            log_bytes(y,z);
                            log_bytes(r,n);
                        }
                        y[i]^=1u<<(i%8);
                    }
                }
            } else denied++;
            free(v); free(r); free(y); free(x);
        }
    }
    assert(!h4d_enc(NULL,MAX_RAW+1,NULL,1));
    fprintf(stderr,"model=%zu accepted=%u declined=%u malformed=%u alternate=%u\n",
            sizeof(Model),accepted,denied,bad,valid);
    return 0;
}

/* SPDX-License-Identifier: Apache-2.0
 * Pin the shipping APIs in a separate binary. No P4X1 objects here. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include "kolmo.h"
#include "codecs/bwt_stream.h"
#include "algo/bytes.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void save(const char *path, const uint8_t *p, size_t n) {
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(p,1,n,f) == n && !fclose(f));
}
int main(int argc,char **argv) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    assert(argc == 5);
    int main9 = !strcmp(argv[1],"main"), t = atoi(argv[2]);
    assert((main9 || !strcmp(argv[1],"c18")) && (t == 1 || t == 2 || t == 4 || t == 10));
    FILE *f = fopen(argv[3],"rb");
    assert(f && !fseek(f,0,SEEK_END));
    long bytes = ftell(f);
    assert(bytes >= 2 && bytes <= (128 << 20) && !fseek(f,0,SEEK_SET));
    size_t n = (size_t)bytes;
    uint8_t *x = malloc(n), *r = malloc(n + 1);
    assert(x && r && fread(x,1,n,f) == n && !fclose(f));
    kolmo_params p = {0};
    const kolmo_bwt_params bwt = KOLMO_BWT_DEFAULTS;
    if (main9) assert(!kolmo_params_for_level(9,&p));
    p.threads = t;
    size_t cap = 2*n + 1024;
    if (main9) assert(cap >= kolmo_bound(n,&p));
    assert(cap && cap <= 2*n + (32u << 20));
    uint8_t *y = malloc(cap + 1);
    assert(y);
    y[cap] = r[n] = 0xab;
    int64_t z = main9 ? kolmo_compress(x,n,y,cap,&p) :
        kolmo_bwt_compress(x,y,cap,(int)n,&bwt,t);
    assert(y[cap] == 0xab);
    if (!main9 && z == KB_NOT_COMPRESSIBLE) {
        printf("%zu decline\n",cap);
    } else {
        assert(z > 0 && (size_t)z <= cap);
        if (main9) assert(kolmo_decompress(y,z,r,n,t) == (int64_t)n);
        else assert(kolmo_bwt_decompress(y,z,r,(int)n,t) == KB_OK);
        assert(r[n] == 0xab && !memcmp(r,x,n));
        save(argv[4],y,(size_t)z);
        save(getenv("H_RESTORED"),r,n);
        printf("%zu %zu\n",cap,(size_t)z);
    }
    free(x); free(y); free(r);
}

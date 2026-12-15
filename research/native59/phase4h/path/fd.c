/* SPDX-License-Identifier: Apache-2.0
 * Untimed one-call adapter. Parent supplies regular files or actual pipes on fd 0/1. */
#include "kolmo.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

int main(int argc, char **argv) {
#ifdef __APPLE__
    if (pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0) ||
        qos_class_self()!=QOS_CLASS_BACKGROUND) return 9;
#endif
    if (argc!=6) return 2;
    int enc = !strcmp(argv[1],"encode");
    int stream = !strcmp(argv[2],"pipe");
    int level = atoi(argv[3]);
    uint64_t mem = strtoull(argv[4],NULL,10);
    uint64_t max = strtoull(argv[5],NULL,10);
    if ((!enc && strcmp(argv[1],"decode")) || (!stream && strcmp(argv[2],"file"))
        || (level!=1 && level!=9) || !mem || mem>(1u<<30)) return 2;
    struct stat in, out;
    if (fstat(0,&in) || fstat(1,&out)) return 3;
    if (stream) {
        if (!S_ISFIFO(in.st_mode) || !S_ISFIFO(out.st_mode)) return 4;
    } else if (!S_ISREG(in.st_mode) || !S_ISREG(out.st_mode) || out.st_size ||
               in.st_size<0 || in.st_size>(128<<20)) return 4;
    kolmo_params p = {0};
    if (kolmo_params_for_level(level,&p)) return 5;
    p.threads = 1;
    p.mem_limit = mem;
    kolmo_set_memlimit(mem);
    int64_t rc;
    if (stream) {
        kolmo_decode_limits lim = {0};
        lim.max_memory = mem;
        lim.max_output_bytes = max;
        rc = enc ? kolmo_stream_compress(0,1,&p,1)
                 : kolmo_stream_decompress_limited(0,1,1,&lim);
    } else {
        size_t n = (size_t)in.st_size;
        rc = enc ? kolmo_compress_file(0,1,n,&p,NULL,0)
                 : kolmo_decompress_file(0,1,n,1,NULL,0);
    }
    fprintf(stderr,"%" PRId64 "\n",rc);
    return 0;
}

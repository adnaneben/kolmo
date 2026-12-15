/* SPDX-License-Identifier: Apache-2.0
 * Untimed one-shot adapter to the exact pinned public APIs. The trace routine
 * is called only in a separate build with a scratch dispatch overlay. */
#include "kolmo.h"
#include "codecs/bwt_stream.h"
#include "algo/bytes.h"
#include "algo/klz.h"
#include "algo/klzma.h"
#include "algo/khash.h"
#include "arch/kernels.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

_Static_assert(KOLMO_BWT_STATIC_PCT == 0, "static retry must be off");
static const kolmo_bwt_params defaults = KOLMO_BWT_DEFAULTS;
static const uint64_t budget = UINT64_C(1024) << 20;

void p4_trace(int codec, int level, int t, size_t n, size_t cap, size_t z,
              const unsigned char *in, const unsigned char *out) {
    fprintf(stderr, "call %d %d %d %zu %zu %zu %016" PRIx64 " %016" PRIx64 "\n",
            codec, level, t, n, cap, z, kolmo_khash64(in, n, 0),
            z && z <= cap ? kolmo_khash64(out, z, 0) : UINT64_C(0));
}

static void probe(void) {
    printf("{\"dispatch\":\"%s\",\"cpu_max\":\"%s\",\"gpu\":%d,\"rebuild\":%d,",
           kolmo_isa_name(kolmo_cpu_level()), kolmo_isa_name(kolmo_cpu_max_level()),
           kolmo_set_gpu(0),
#ifdef KOLMO_T_REBUILD
           KOLMO_T_REBUILD
#else
           0
#endif
    );
    printf("\"bwt\":[%d,%d,%d,%d,%d,%d],\"levels\":[",
           defaults.lzp_hash, defaults.lzp_min, defaults.coder, defaults.index_log2,
           defaults.min_block, defaults.static_pct);
    for (int i = 1; i <= KOLMO_LEVEL_ULTRA; i++) {
        kolmo_params p = {0};
        if (kolmo_params_for_level(i, &p)) exit(3);
        printf("%s[%d,%d,%d,%d,%u,%" PRIu64 "]", i == 1 ? "" : ",", i, p.mode,
               p.level, p.transforms, p.block, kolmo_mem_floor(p.mode));
    }
    puts("]}");
}

int main(int argc, char **argv) {
#ifdef __APPLE__
    if (pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0) ||
        qos_class_self() != QOS_CLASS_BACKGROUND) return 9;
#endif
    if (argc == 2 && !strcmp(argv[1], "probe")) { probe(); return 0; }
    if (argc != 9) return 2;
    int enc = !strcmp(argv[1], "encode");
    int codec = atoi(argv[2]), level = atoi(argv[3]), threads = atoi(argv[4]);
    int rebuild = atoi(argv[5]);
    size_t n = strtoull(argv[6], NULL, 10), len = strtoull(argv[7], NULL, 10);
    size_t cap = strtoull(argv[8], NULL, 10);
    if ((!enc && strcmp(argv[1], "decode")) || threads < 1 || threads > 64 ||
        level < 1 || level > 10 || n > (128u << 20) || len > 2*n+4096 ||
        cap > 2*n+4096 || (enc && len != n) || (!enc && cap > n)) return 2;
    uint8_t *in = malloc(len+1), *out = malloc(cap+1);
    if (!in || !out || fread(in, 1, len, stdin) != len || fgetc(stdin) != EOF || ferror(stdin)) return 4;
    in[len] = 0xa9;
    out[cap] = 0xe1;
    int64_t rc;
    if (!codec) {
        if (enc) {
            kolmo_params p = {0};
            if (kolmo_params_for_level(level, &p)) return 2;
            p.threads = threads;
            p.mem_limit = budget;
#ifdef KOLMO_T_REBUILD
            if (rebuild) p.transforms |= KOLMO_T_REBUILD;
#else
            if (rebuild) return 2;
#endif
            rc = kolmo_compress(in, n, out, cap, &p);
            if (rc > 0 && (uint64_t)rc <= cap) {
                if (kolmo_frame_size(out, rc) != rc) return 5;
                fprintf(stderr, "declared %" PRId64 "\n", kolmo_decode_memory(out, rc));
            }
        } else {
            kolmo_decode_limits lim = {0};
            lim.max_output_bytes = n;
            lim.max_memory = budget;
            rc = kolmo_decompress_limited(in, len, out, cap, threads, &lim);
            if (rc >= 0) {
                if ((uint64_t)rc != n || kolmo_frame_size(in, len) != (int64_t)len) return 5;
                rc = 0;
            }
        }
    } else if (codec == 18) {
        if (n < 2 || cap < (!enc ? n : 0)) return 2;
        rc = enc ? kolmo_bwt_compress(in, out, cap, (int)n, &defaults, threads)
                 : kolmo_bwt_decompress(in, len, out, (int)n, threads);
    } else {
        if (!enc && cap != n) return 2;
        if (enc) {
#ifdef KOLMO_T_REBUILD
            if (codec == 28) rc = (int64_t)kolmo_klz_compress(in, n, out, cap, 3);
            else if (codec == 32) rc = (int64_t)kolmo_klzh2_compress_mt(in, n, out, cap, 9, threads, 0);
            else if (codec == 24) rc = (int64_t)kolmo_klzma_compress_mt(in, n, out, cap, 8, threads);
            else return 2;
#else
            return 2;
#endif
        } else {
            if (codec == 28) rc = kolmo_klz_decompress(in, len, out, n);
            else if (codec == 32) rc = kolmo_klzh2_decompress(in, len, out, n);
            else if (codec == 24) rc = kolmo_klzma_decompress(in, len, out, n);
            else return 2;
        }
    }
    if (out[cap] != 0xe1 || in[len] != 0xa9) return 6;
    fprintf(stderr, "rc %" PRId64 "\n", rc);
    size_t z = enc ? (rc > 0 ? (size_t)rc : 0) : (rc == 0 ? n : 0);
    if (z > cap || fwrite(out, 1, z, stdout) != z || fflush(stdout)) return 7;
    free(out);
    free(in);
    return 0;
}

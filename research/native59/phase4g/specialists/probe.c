/* Verification only. Build stock against unchanged libkolmo, experimental
 * against the traced, private TU. Each invocation encodes one input. */
#define _GNU_SOURCE
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "failed line %d %s\n", __LINE__, #x); exit(1); } } while (0)

#ifdef TRACED
static int skip_duplicates;
static void trace_cut(int mode, int cut, uint64_t limit, size_t tn, int64_t z, const uint8_t *frame) {
    printf("%d %d %" PRIu64 " %zu %" PRId64 "\n", mode, cut, limit, tn, z);
    if (z > 0) CHECK(fwrite(frame, 1, (size_t)z, stdout) == (size_t)z);
}
#include "kolmo_4g.c"
#else
#include "kolmo.h"
#include "algo/snappy.c"
#endif

static uint8_t *load_file(const char *name, size_t *n) {
    FILE *f = fopen(name, "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long l = ftell(f);
    CHECK(l > 0 && !fseek(f, 0, SEEK_SET));
    *n = (size_t)l;
    uint8_t *s = malloc(*n);
    CHECK(s && fread(s, 1, *n, f) == *n && !fclose(f));
    return s;
}

static void save_file(const char *name, const uint8_t *s, size_t n) {
    FILE *f = fopen(name, "wb");
    CHECK(f && fwrite(s, 1, n, f) == n && !fclose(f));
}

int main(int argc, char **argv) {
#ifdef __APPLE__
    CHECK(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
#endif
    CHECK(argc >= 4);
    size_t n;
    uint8_t *s = load_file(argv[2], &n);
    if (!strcmp(argv[1], "snappy")) {
        uint8_t *o = calloc(snp_bound(n), 1);
        CHECK(o);
        save_file(argv[3], o, snp_compress(s, n, o, 2));
        free(o);
    } else if (!strcmp(argv[1], "read")) {
        CHECK(argc == 7);
        uint64_t limit = strtoull(argv[4], NULL, 10);
        int threads = atoi(argv[5]);
        size_t z;
        uint8_t *frame = load_file(argv[3], &z), *o = malloc(n + 1);
        CHECK(o && kolmo_frame_size(frame, z) == (int64_t)z && kolmo_original_size(frame, z) == (int64_t)n);
        int64_t mem = kolmo_decode_memory(frame, z);
        CHECK(mem >= 0 && (!limit || (uint64_t)mem <= limit));
        kolmo_decode_limits lim = {.max_memory = limit, .max_output_bytes = n};
        o[n] = 0xa5;
        CHECK(kolmo_decompress_limited(frame, z, o, n, threads, &lim) == (int64_t)n);
        CHECK(!memcmp(s, o, n) && o[n] == 0xa5);
        save_file(argv[6], o, n);
        o[n - 1] = 0x5a;
        CHECK(kolmo_decompress_limited(frame, z, o, n-1, threads, &lim) == KOLMO_ERR_DSTSIZE);
        CHECK(o[n - 1] == 0x5a && o[n] == 0xa5);
        if (mem > 1) {
            lim.max_memory = (uint64_t)mem - 1;
            CHECK(kolmo_decompress_limited(frame, z, o, n, threads, &lim) == KOLMO_ERR_MEMORY);
        }
        printf("%" PRId64 "\n", mem);
        free(frame);
        free(o);
    } else {
        CHECK(argc == 10);
#ifdef TRACED
        skip_duplicates = atoi(argv[1]);
#endif
        kolmo_params p = {0};
        CHECK(!kolmo_params_for_level(atoi(argv[4]), &p));
        if (atoi(argv[5])) p.transforms |= KOLMO_T_REBUILD;
        p.mem_limit = strtoull(argv[6], NULL, 10);
        p.threads = atoi(argv[7]);
        size_t cap = strtoull(argv[8], NULL, 10);
        if (!cap) cap = kolmo_bound(n, &p);
        uint8_t *o = malloc(cap + 1);
        CHECK(o);
        o[cap] = 0xa5;
        int64_t z;
        if (atoi(argv[9])) {
            FILE *f = fopen(argv[2], "rb");
            CHECK(f);
            z = kolmo_compress_from_fd(fileno(f), n, o, cap, &p, NULL, 0);
            CHECK(!fclose(f));
        } else z = kolmo_compress(s, n, o, cap, &p);
        CHECK(o[cap] == 0xa5 && z <= (int64_t)cap);
        if (z > 0) save_file(argv[3], o, (size_t)z);
        printf("end %" PRId64 "\n", z);
        free(o);
    }
    free(s);
    kolmo_release_buffers();
    return 0;
}

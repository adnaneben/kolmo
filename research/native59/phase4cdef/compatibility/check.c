/* SPDX-License-Identifier: Apache-2.0
 * Only for the pinned small CZN1 rebuild fixtures and their reconstructed inputs. */
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "kolmo.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

#define TEST(x) do { if (!(x)) { fprintf(stderr, "check.c/%d failed %s\n", __LINE__, #x); exit(2); } } while (0)
enum { MAX = 8192 };
static size_t get(const char *path, uint8_t *p) {
    FILE *fp = fopen(path, "rb");
    TEST(fp);
    size_t n = fread(p, 1, MAX, fp);
    TEST(n && n < MAX && feof(fp) && !fclose(fp));
    return n;
}

struct output { size_t size; uint8_t bytes[MAX + 1]; };
static int collect(void *ctx, const uint8_t *p, size_t n) {
    struct output *o = ctx;
    TEST(n <= sizeof(o->bytes) - o->size);
    memcpy(o->bytes + o->size, p, n);
    o->size += n;
    return 0;
}

static void write_all(int fd, const uint8_t *p, size_t n) {
    while (n) {
        ssize_t z = write(fd, p, n);
        TEST(z > 0);
        p += z;
        n -= (size_t)z;
    }
}

static size_t read_all(int fd, uint8_t *p, size_t cap) {
    size_t n = 0;
    for (;;) {
        ssize_t z = read(fd, p + n, cap - n);
        TEST(z >= 0);
        if (!z) return n;
        n += (size_t)z;
        TEST(n < cap);
    }
}

/* Exercise the stream API with genuinely non-seekable endpoints. Failure at
 * either outer limit must happen before a byte is committed to the output. */
static void pipes(const uint8_t *f, size_t n, int t, const kolmo_decode_limits *lim,
                  const uint8_t *raw, size_t z) {
    for (int k = 0; k < 3; ++k) {
        int in[2], out[2];
        TEST(!pipe(in) && !pipe(out));
        write_all(in[1], f, n);
        TEST(!close(in[1]));
        kolmo_decode_limits use = *lim;
        if (k == 1) use.max_memory--;
        if (k == 2) use.max_output_bytes--;
        int64_t rc = kolmo_stream_decompress_limited(in[0], out[1], t, &use);
        TEST(!close(in[0]) && !close(out[1]));
        uint8_t b[MAX];
        size_t nr = read_all(out[0], b, sizeof(b));
        TEST(!close(out[0]));
        TEST(rc == (k == 0 ? (int64_t)z : k == 1 ? KOLMO_ERR_MEMORY : KOLMO_ERR_LIMIT));
        TEST(nr == (k == 0 ? z : 0));
        TEST(k || !memcmp(b, raw, z));
    }
}

static void files(const char *name, const uint8_t *f, size_t n, int t, const kolmo_decode_limits *lim,
                  const uint8_t *raw, size_t z) {
    for (int k = 0; k < 4; ++k) {
        FILE *in = fopen(name, "rb"), *out = tmpfile();
        TEST(in && out);
        int i = fileno(in), o = fileno(out);
        kolmo_decode_limits short_mem = *lim;
        short_mem.max_memory--;
        int64_t rc = k == 0 ? kolmo_decompress_to_fd(f, n, o, t, NULL, 0)
                   : k == 1 ? kolmo_decompress_file(i, o, n, t, NULL, 0)
                   : kolmo_stream_decompress_limited(i, o, t, k == 2 ? lim : &short_mem);
        TEST(rc == (k == 3 ? KOLMO_ERR_MEMORY : (int64_t)z));
        rewind(out);
        uint8_t b[MAX];
        size_t nr = fread(b, 1, MAX, out);
        TEST(feof(out) && nr == (k == 3 ? 0 : z) && !memcmp(b, raw, nr));
        TEST(!fclose(in) && !fclose(out));
    }
}

int main(int argc, char **argv) {
#ifdef __APPLE__
    TEST(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
    TEST(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    TEST(argc == 3);
    uint8_t f[MAX], raw[MAX], b[MAX];
    size_t n = get(argv[1], f), z = get(argv[2], raw);
    TEST(n > 96 && f[44] == 58 && f[96] == 18 && z > 256);
    TEST(kolmo_frame_size(f, n) == (int64_t)n && kolmo_original_size(f, n) == (int64_t)z);
    TEST(kolmo_frame_size(f + 52, n - 52) == (int64_t)n - 52);
    int64_t mem = kolmo_decode_memory(f, n);
    TEST(mem > 1);
    kolmo_decode_limits lim = { .max_memory = (uint64_t)mem, .max_output_bytes = z };
    TEST(!kolmo_check_frame(f, n, &lim));
    int threads[] = {1,4,10};
    for (int k = 0; k < 3; ++k) {
        int t = threads[k];
        memset(b, 0xa5, sizeof(b));
        TEST(kolmo_decompress_limited(f, n, b, z, t, &lim) == (int64_t)z);
        TEST(!memcmp(b, raw, z) && b[z] == 0xa5);
        memset(b, 0xa5, sizeof(b));
        TEST(kolmo_decompress(f, n, b, z - 1, t) == KOLMO_ERR_DSTSIZE && b[z-1] == 0xa5);
        kolmo_decode_limits below = lim;
        below.max_memory--;
        TEST(kolmo_check_frame(f, n, &below) == KOLMO_ERR_MEMORY);
        TEST(kolmo_decompress_limited(f, n, b, z, t, &below) == KOLMO_ERR_MEMORY);
        below = lim;
        below.max_output_bytes--;
        TEST(kolmo_check_frame(f, n, &below) == KOLMO_ERR_LIMIT);
        TEST(kolmo_decompress_limited(f, n, b, z, t, &below) == KOLMO_ERR_LIMIT);
        TEST(kolmo_read_range(f, n, 121, 129, b, t) == 129 && !memcmp(b, raw + 121, 129));
        files(argv[1], f, n, t, &lim, raw, z);
        pipes(f, n, t, &lim, raw, z);
        kolmo_query q = { .flags = KOLMO_Q_NOINDEX, .threads = t };
        struct output o = {0};
        int64_t lines = (raw[z - 1] != '\n');
        for (size_t i = 0; i < z; ++i) lines += raw[i] == '\n';
        TEST(kolmo_query_run(f, n, &q, collect, &o, NULL) == lines);
        TEST(o.size == z + (raw[z-1] != '\n') && !memcmp(o.bytes, raw, z) && o.bytes[o.size-1] == '\n');
        printf("%d\t%" PRId64 "\t%" PRId64 "\t%zu\n", t, mem, lines, o.size);
    }
    return 0;
}

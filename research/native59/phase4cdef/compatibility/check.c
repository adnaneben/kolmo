/* SPDX-License-Identifier: Apache-2.0
 * For the pinned small CZN1 rebuild fixtures and their reconstructed inputs,
 * plus two generated frames whose output exceeds a pipe's buffer. */
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "kolmo.h"
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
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

static void pause_ms(long ms) {
    struct timespec ts = { 0, ms * 1000000L };
    while (nanosleep(&ts, &ts) && errno == EINTR) {}
}

/* Feeds the frame in 1-byte writes, then in 1 byte to 4 KiB, after a pause,
 * so the decoder reads an empty pipe, sees short reads and must wait. When
 * the decoder stops early the test closes the read end: the writer then sees
 * EPIPE (SIGPIPE is ignored). */
struct feed { int fd; const uint8_t *p; size_t n, sent; uint32_t seed; int err; };
static void *feeder(void *arg) {
    struct feed *w = arg;
    pause_ms(20);
    while (w->sent < w->n) {
        w->seed = w->seed * 1103515245u + 12345u;
        size_t c = w->sent < 64 ? 1 : 1 + (w->seed >> 8) % 4096;
        if (c > w->n - w->sent) c = w->n - w->sent;
        ssize_t z = write(w->fd, w->p + w->sent, c);
        if (z < 0 && errno == EINTR) continue;
        if (z <= 0) { w->err = z < 0 ? errno : EIO; break; }
        w->sent += (size_t)z;
    }
    TEST(!close(w->fd));
    return NULL;
}

/* Starts reading only after a longer pause, then in 1 byte to 8 KiB, so an
 * output larger than the pipe buffer makes the decoder block on its writes.
 * The pause depends on no other thread, so neither side can deadlock. One
 * spare byte of room detects any output beyond the expected size. */
struct drain { int fd; uint8_t *p; size_t cap, got; uint32_t seed; };
static void *drainer(void *arg) {
    struct drain *d = arg;
    pause_ms(100);
    for (;;) {
        TEST(d->got < d->cap);
        d->seed = d->seed * 1103515245u + 12345u;
        size_t want = 1 + (d->seed >> 8) % 8192;
        if (want > d->cap - d->got) want = d->cap - d->got;
        ssize_t z = read(d->fd, d->p + d->got, want);
        if (z < 0 && errno == EINTR) continue;
        TEST(z >= 0);
        if (!z) return NULL;
        d->got += (size_t)z;
    }
}

/* Exercise the stream API with genuinely non-seekable, blocking endpoints:
 * a writer thread and a reader thread run while the decoder works. Failure
 * at either outer limit must happen before a byte is committed. */
static void pipes(const uint8_t *f, size_t n, int t, const kolmo_decode_limits *lim,
                  const uint8_t *raw, size_t z) {
    uint8_t *b = malloc(z + 1);
    TEST(b);
    for (int k = 0; k < 3; ++k) {
        int in[2], out[2];
        TEST(!pipe(in) && !pipe(out));
        struct feed w = { in[1], f, n, 0, (uint32_t)(n * 31u + (size_t)t * 7u + (size_t)k), 0 };
        struct drain d = { out[0], b, z + 1, 0, (uint32_t)(z * 17u + (size_t)t + (size_t)k) };
        pthread_t wt, rt;
        TEST(!pthread_create(&wt, NULL, feeder, &w) && !pthread_create(&rt, NULL, drainer, &d));
        kolmo_decode_limits use = *lim;
        if (k == 1) use.max_memory--;
        if (k == 2) use.max_output_bytes--;
        int64_t rc = kolmo_stream_decompress_limited(in[0], out[1], t, &use);
        TEST(!close(out[1]) && !close(in[0]));
        TEST(!pthread_join(wt, NULL) && !pthread_join(rt, NULL));
        TEST(!close(out[0]));
        TEST(rc == (k == 0 ? (int64_t)z : k == 1 ? KOLMO_ERR_MEMORY : KOLMO_ERR_LIMIT));
        TEST(d.got == (k == 0 ? z : 0));
        TEST(k || (!w.err && w.sent == n && !memcmp(b, raw, z)));
    }
    free(b);
    fprintf(stderr, "pipes\t%d\t%zu\t%zu\tpass\n", t, n, z);
}

/* Two generated frames from the same pinned library, one block and many,
 * whose 300,000-byte output exceeds the 64 KiB default pipe buffer. */
static void large_pipes(void) {
    const size_t z = 300000;
    uint8_t *raw = malloc(z);
    TEST(raw);
    uint32_t s = 5;
    for (size_t i = 0; i < z; ++i) {
        s = s * 1103515245u + 12345u;
        raw[i] = (uint8_t)"abcdefghij klmnop\nqrstuv,wxyz."[(s >> 16) % 30];
    }
    const uint32_t blocks[] = {0, 65536};
    for (int j = 0; j < 2; ++j) {
        kolmo_params p;
        memset(&p, 0, sizeof p);
        TEST(!kolmo_params_for_level(KOLMO_LEVEL_DEFAULT, &p));
        p.threads = 1;
        p.block = blocks[j];
        size_t cap = kolmo_bound(z, &p);
        uint8_t *f = malloc(cap);
        TEST(cap && f);
        int64_t n = kolmo_compress(raw, z, f, cap, &p);
        TEST(n > 0 && kolmo_original_size(f, (size_t)n) == (int64_t)z);
        int64_t mem = kolmo_decode_memory(f, (size_t)n);
        TEST(mem > 1);
        kolmo_decode_limits lim = { .max_memory = (uint64_t)mem, .max_output_bytes = z };
        int threads[] = {1,4,10};
        for (int k = 0; k < 3; ++k) pipes(f, (size_t)n, threads[k], &lim, raw, z);
        free(f);
    }
    free(raw);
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
    signal(SIGPIPE, SIG_IGN);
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
    large_pipes();
    return 0;
}

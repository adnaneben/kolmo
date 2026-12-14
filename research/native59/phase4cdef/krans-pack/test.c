/* SPDX-License-Identifier: Apache-2.0
 * Sequential generated-input differential. No clock or holdout. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include <assert.h>
#ifdef NDEBUG
#error "Test assertions required"
#endif
#include <stdio.h>
#include <string.h>
#include "indep.h"
#include "krans.h"
#include "klz.h"
#include "frame.h"
#include "probe.h"

size_t kp_limit(const uint8_t *, size_t, uint8_t *, size_t, size_t);
static FILE *stream;
static size_t comparisons, accepted, injected, rejected;
static void *alloc(size_t n) { void *p = malloc(n ? n : 1); assert(p); return p; }

static size_t direct(const uint8_t *x, size_t n, size_t cap, size_t limit, int fault) {
    uint8_t *a = alloc(cap + 2), *b = alloc(cap + 2), *r = alloc(n);
    memset(a, 0x55, cap + 2);
    memset(b, 0xaa, cap + 2);
    begin_trace(0, 0);
    size_t z = kolmo_krans_compress_lim(x, n, a + 1, cap, limit);
    Usage old = end_trace(SIZE_MAX);
    begin_trace(0, 0);
    size_t w = kp_limit(x, n, b + 1, cap, limit);
    assert(!end_trace(0).calls);
    assert(z == w && z <= cap && !memcmp(a + 1, b + 1, z));
    assert(a[0] == 0x55 && a[cap + 1] == 0x55 && b[0] == 0xaa && b[cap + 1] == 0xaa);
    assert(old.calls <= 1 && old.peak == old.calls * 16 * (n / 8 + 2));
    comparisons++;
    if (z) {
        accepted++;
        assert(!kolmo_krans_decompress(b + 1, z, r, n) && !memcmp(x, r, n));
    } else rejected++;
    if (fault && old.calls) {
        begin_trace(1, 0);
        assert(!kolmo_krans_compress_lim(x, n, a + 1, cap, limit));
        assert(end_trace(0).calls == 1);
        memset(b + 1, 0, cap);
        begin_trace(1, 0);
        assert(z && kp_limit(x, n, b + 1, cap, limit) == z);
        assert(!end_trace(0).calls);
        assert(!kolmo_krans_decompress(b + 1, z, r, n) && !memcmp(r, x, n));
        injected++;
    }
    free(a); free(b); free(r);
    return z;
}
static void edges(const uint8_t *x, size_t n) {
    size_t bound = kolmo_krans_bound(n);
    size_t z = direct(x, n, bound, SIZE_MAX, 1);
    assert(!!z == !!n);
    assert(!direct(x, n, bound - 1, SIZE_MAX, 0));
    assert(z == direct(x, n, bound + 17, SIZE_MAX, 0));
    direct(x, n, bound, 0, 0);
    if (z) for (size_t limit = z - 1; limit <= z + 1; limit++)
        direct(x, n, bound, limit, 0);
}

/* Preserve even rejected and losing inner trials for byte comparison. */
typedef struct { size_t n, cap, limit, z; uint8_t *bytes; } Trial;
static Trial trials[8];
static size_t calls;
static int packed;
static size_t route(const uint8_t *x, size_t n, uint8_t *out, size_t cap, size_t limit) {
    assert(calls < 8);
    Trial *t = &trials[calls++];
    if (!packed) {
        size_t z = kolmo_krans_compress_lim(x, n, out, cap, limit);
        *t = (Trial){n, cap, limit, z, alloc(z)};
        memcpy(t->bytes, out, z);
        return z;
    }
    size_t z = kp_limit(x, n, out, cap, limit);
    assert(t->n == n && t->cap == cap && t->limit == limit);
    assert(z == t->z && !memcmp(t->bytes, out, z));
    if (z) {
        uint8_t *r = alloc(n);
        assert(!kolmo_krans_decompress(out, z, r, n) && !memcmp(r, x, n));
        free(r);
    }
    return z;
}
size_t kp_klz_route(const uint8_t *x, size_t n, uint8_t *out, size_t cap, size_t limit) {
    return route(x, n, out, cap, limit);
}
size_t kp_frame_route(const uint8_t *x, size_t n, uint8_t *out, size_t cap) {
    return route(x, n, out, cap, SIZE_MAX);
}
static size_t uv(const uint8_t *p, size_t *offset, size_t n) {
    size_t v = 0;
    for (unsigned s = 0; ; s += 7) {
        assert(*offset < n && s < 32);
        unsigned ch = p[(*offset)++];
        v |= (size_t)(ch & 127) << s;
        if (ch < 128) return v;
    }
}
static size_t count_rans(const uint8_t *p, size_t n) {
    size_t i = 0, count = 0;
    uv(p, &i, n); uv(p, &i, n);
    for (int j = 0; j < 4; j++) {
        assert(i < n && p[i] <= 1);
        count += p[i++];
        size_t len = uv(p, &i, n);
        assert(len <= n - i);
        i += len;
    }
    return count;
}
static void frame(const char *spec, const uint8_t *x, size_t n, int level) {
    int d = level < 0;
    size_t cap = d ? b4_bound(n) : kolmo_klzh_bound(n);
    size_t bound = d ? b4_encode_heap(x, n, B4_PREDICT, 1) : SIZE_MAX;
    uint8_t *p[2] = {alloc(cap), alloc(cap)}, *r = alloc(n);
    Usage u[2];
    size_t z[2], nt = 0;
    for (packed = 0; packed < 2; packed++) {
        calls = 0;
        begin_trace(0, 0);
        z[packed] = d ? b4_pack_limited(x, n, p[packed], cap, B4_PREDICT, 1, bound)
                      : kolmo_klzh2_compress(x, n, p[packed], cap, level);
        u[packed] = end_trace(bound);
        if (!packed) nt = calls;
        assert(nt == calls && z[packed] <= cap);
    }
    assert(z[0] == z[1] && !memcmp(p[0], p[1], z[0]));
    assert(u[1].peak <= u[0].peak && (d || !u[1].calls));
    if (z[1]) {
        int rc = d ? b4_unpack(p[1], z[1], r, n, 1)
                   : kolmo_klzh2_decompress(p[1], z[1], r, n);
        assert(!rc && !memcmp(x, r, n));
    } else assert(!d);
    size_t declines = 0, maxcap = 0;
    for (size_t i = 0; i < nt; i++) {
        declines += !trials[i].z;
        if (maxcap < trials[i].cap) maxcap = trials[i].cap;
        free(trials[i].bytes);
    }
    assert(fwrite(x, 1, n, stream) == n);
    assert(fwrite(p[1], 1, z[1], stream) == z[1]);
    printf("%s,%s,%d,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n",
        d ? "P4B1" : "KLZH2", spec, d ? B4_PREDICT : level, z[0],
        nt, declines,
        d || !z[0] ? 0 : count_rans(p[0], z[0]), maxcap,
        u[0].peak, u[1].peak, d ? bound : 0);
    free(p[0]); free(p[1]); free(r);
}
int main(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    uint8_t x[4128] = {0};
    for (unsigned n = 0; n <= 9; n++)
        for (unsigned bits = 0; bits < (1u << n); bits++) {
            for (unsigned i = 0; i < n; i++) x[i] = (bits >> i & 1) ? 255 : 0;
            edges(x, n);
        }
    for (unsigned lane = 0; lane < 8; lane++) {
        memset(x, 0, sizeof x);
        for (unsigned i = lane; i < sizeof x; i += 8) x[i] = (uint8_t)(i / 8);
        for (int n = 4088; n <= 4104; n++) edges(x, n);
    }
    const char *specs[] = {"skew:8192:20","text:65536:17","binary:131072:14",
        "random:65536:13","lzp:65536:19","runs:65536:16","period:65536:37",
        "alpha:131073:15","skew:3000000:20"};
    stream = fopen("build/krans-pack/vectors.raw", "wb");
    assert(stream);
    puts("format,input,policy_or_level,bytes,trials,declines,klzh2_stored_rans,max_inner_cap,stock_peak,packed_peak,p4_declared");
    for (size_t i = 0; i < sizeof specs / sizeof *specs; i++) {
        int n;
        uint8_t *p = indep_make_input(specs[i], &n);
        assert(p);
        edges(p, n);
        frame(specs[i], p, n, -1);
        if (n < 200000) {
            frame(specs[i], p, n, 0);
            frame(specs[i], p, n, 3);
            frame(specs[i], p, n, 7);
        }
        free(p);
    }
    assert(!fclose(stream));
    fprintf(stderr, "direct=%zu accepted=%zu refused=%zu stock_alloc_faults=%zu\n",
        comparisons, accepted, rejected, injected);
}

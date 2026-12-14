/* SPDX-License-Identifier: Apache-2.0 */
#include "kernels.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "test.c:%d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint8_t *alloc_bytes(size_t n) {
    uint8_t *p = malloc(n);
    CHECK(p);
    return p;
}

static void fill(uint8_t *p, size_t n, unsigned seed) {
    uint32_t x = 0x7354abc1u + seed;
    for (size_t i = 0; i < n; ++i) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        p[i] = (uint8_t)(x >> 24);
    }
}

/* Independent oracle. Work backwards on a copy, with no prefix state. */
static void difference(const uint8_t *src, uint8_t *dest, size_t n) {
    memcpy(dest, src, n);
    while (n > 1) {
        --n;
        dest[n] = (uint8_t)(256u + dest[n] - dest[n-1]);
    }
}

static void one(const struct e4_ops *ops, size_t n, unsigned offset) {
    /* Exact ends expose vector overreads and overwrites to ASan. */
    size_t left = (offset * 37 + n) % 64;
    uint8_t *a = alloc_bytes(n + offset), *b = alloc_bytes(n + left);
    uint8_t *in = a + offset, *out = b + left, *ref = alloc_bytes(n);
    memset(b, 0xa7, left);
    fill(in, n, offset);
    if (n == 131072) {
        /* Every possible ordered pair of neighbouring bytes. */
        for (size_t i = 0; i < 65536; ++i) {
            in[2*i] = (uint8_t)(i >> 8);
            in[2*i+1] = (uint8_t)i;
        }
    }
    if (offset == 1) memset(in, 0xff, n);
    if (offset == 2) for (size_t i = 0; i < n; ++i) in[i] = (i & 1) ? 0 : 255;
    difference(in, ref, n);
    ops->delta(in, out, n);
    CHECK(memcmp(out, ref, n) == 0);
    ops->restore(out, n);
    CHECK(memcmp(out, in, n) == 0);
    /* Also decode arbitrary bytes, independently of forward output. */
    memcpy(out, in, n);
    ops->restore(out, n);
    unsigned sum = 0;
    for (size_t i = 0; i < n; ++i) {
        sum += in[i];
        CHECK(out[i] == (uint8_t)sum);
    }
    for (size_t i = 0; i < left; ++i) CHECK(b[i] == 0xa7);
    free(ref);
    free(b);
    free(a);
}

static unsigned prefixes(const struct e4_ops *ops) {
    unsigned count = 0;
    /* Exhaust each mismatch position across three 64-byte groups and a tail. */
    for (size_t offset = 0; offset < 64; ++offset) {
        size_t n = 193 + offset;
        uint8_t *a = alloc_bytes(n + offset), *b = alloc_bytes(n + 63 - offset);
        uint8_t *x = a + offset, *y = b + 63 - offset;
        fill(x, n, 17);
        memcpy(y, x, n);
        for (size_t k = 0; k < n; ++k) {
            y[k] ^= (uint8_t)(1u << ((k+offset) & 7));
            CHECK(ops->prefix(x, y, n) == k);
            CHECK(ops->prefix(x, y, k) == k);
            y[k] ^= (uint8_t)(1u << ((k+offset) & 7));
            count += 2;
        }
        CHECK(ops->prefix(x, y, n) == n);
        CHECK(ops->prefix(x, x, n) == n);
        count += 2;
        memset(a, 9, n + offset);
        a[n + offset - 1] = 8;
        CHECK(ops->prefix(a, x, n) == (offset ? n - 1 : n));
        ++count;
        free(a);
        free(b);
    }
    return count;
}

static void suite(const struct e4_ops *ops, const char *build, const char *backend) {
    ops->delta(NULL, NULL, 0);
    ops->restore(NULL, 0);
    CHECK(ops->prefix(NULL, NULL, 0) == 0);
    unsigned cases = 1;
    for (size_t n = 1; n <= 257; ++n)
        for (unsigned offset = 0; offset < 64; ++offset) {
            one(ops, n, offset);
            ++cases;
        }
    const size_t sizes[] = {4095,4096,4097,65535,65536,65537,131072,1048575,1048576,1048577,4194307};
    for (unsigned j = 0; j < sizeof sizes / sizeof *sizes; ++j) {
        one(ops, sizes[j], 5 + j);
        ++cases;
    }
    printf("%s,%s,%s,1,%u,%u,pass\n", build, backend, ops->name, cases, prefixes(ops)+1);
}

/* No state crosses a worker boundary until every worker has joined.
 * The decoder computes a local prefix, then applies exclusive shard sums. */
struct job {
    const uint8_t *in;
    uint8_t *out;
    size_t at, n;
    uint8_t carry;
    unsigned phase;
};

static void *worker(void *arg) {
    struct job *j = arg;
    const uint8_t *x = j->in + j->at;
    uint8_t *p = j->out + j->at;
    if (j->phase == 0) {
        e4_delta(x, p, j->n);
        if (j->at && j->n) p[0] = (uint8_t)(p[0] - x[-1]);
    } else if (j->phase == 1) {
        e4_restore(p, j->n);
        j->carry = j->n ? p[j->n-1] : 0;
    } else {
        for (size_t i = 0; i < j->n; ++i) p[i] = (uint8_t)(p[i] + j->carry);
    }
    return NULL;
}

static void parallel(unsigned workers, size_t n) {
    pthread_t thread[10];
    struct job job[10];
    uint8_t *in = alloc_bytes(n), *out = alloc_bytes(n), *ref = alloc_bytes(n);
    fill(in, n, 19);
    difference(in, ref, n);
    for (unsigned k = 0; k < workers; ++k) {
        size_t start = k*n/workers, end = (k+1)*n/workers;
        job[k] = (struct job){in, out, start, end-start, 0, 0};
    }
    for (unsigned phase = 0; phase < 3; ++phase) {
        for (unsigned k = 0; k < workers; ++k) {
            job[k].phase = phase;
            CHECK(!pthread_create(thread+k, NULL, worker, job+k));
        }
        for (unsigned k = 0; k < workers; ++k) CHECK(!pthread_join(thread[k], NULL));
        if (!phase) CHECK(memcmp(out, ref, n) == 0);
        if (phase == 1) {
            uint8_t base = 0;
            for (unsigned k = 0; k < workers; ++k) {
                uint8_t sum = job[k].carry;
                job[k].carry = base;
                base = (uint8_t)(base + sum);
            }
        }
    }
    CHECK(memcmp(in, out, n) == 0);
    free(ref);
    free(out);
    free(in);
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    const char *build = argv[1];
    const char *names[] = {"best", "c", "neon", "sse2", "avx2", "avx512bw"};
    const struct e4_ops *chosen = e4_select(E4_BEST);
    CHECK(chosen && e4_select(E4_C) && !e4_select(E4_COUNT));
    const struct e4_ops *last = NULL;
    for (int i = E4_C; i < E4_COUNT; ++i) {
        const struct e4_ops *ops = e4_select((enum e4_kind)i);
        if (!ops) {
            printf("%s,%s,,0,0,0,unavailable\n", build, names[i]);
            continue;
        }
        CHECK(!strcmp(names[i], ops->name));
        last = ops;
        suite(ops, build, names[i]);
    }
    CHECK(last == chosen);
#ifdef E4_PORTABLE
    CHECK(chosen == e4_select(E4_C));
#endif
    const struct e4_ops automatic = {chosen->name, e4_delta, e4_restore, e4_prefix};
    suite(&automatic, build, "dispatch");
    const unsigned teams[] = {1,4,10};
    const size_t sizes[] = {3,63,64,65,4097,1048583};
    for (unsigned i = 0; i < sizeof teams / sizeof *teams; ++i) {
        unsigned count = sizeof sizes / sizeof *sizes;
        for (unsigned j = 0; j < count; ++j) parallel(teams[i], sizes[j]);
        printf("%s,shards,%s,%u,%u,0,pass\n", build, chosen->name, teams[i], count);
    }
    return 0;
}

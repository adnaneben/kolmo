/* SPDX-License-Identifier: Apache-2.0
 * Untimed generated-input check for simultaneous calls with disjoint buffers. */
#include <assert.h>
#ifdef NDEBUG
#error "Test assertions required"
#endif
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "indep.h"
#include "krans.h"
#include "probe.h"

size_t kp_limit(const uint8_t *, size_t, uint8_t *, size_t, size_t);

typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t ready;
    int arrived, total, release;
} Gate;

typedef struct {
    Gate *gate;
    const uint8_t *input, *expected;
    uint8_t *output, *decoded;
    size_t n, cap, z;
} Job;

static void gate_wait(Gate *g) {
    assert(!pthread_mutex_lock(&g->lock));
    g->arrived++;
    pthread_cond_broadcast(&g->ready);
    while (!g->release) assert(!pthread_cond_wait(&g->ready, &g->lock));
    assert(!pthread_mutex_unlock(&g->lock));
}

static void *worker(void *opaque) {
    Job *j = opaque;
    gate_wait(j->gate);
    size_t z = kp_limit(j->input, j->n, j->output + 1, j->cap, SIZE_MAX);
    assert(z == j->z && !memcmp(j->output + 1, j->expected, z));
    assert(j->output[0] == 0x3c && j->output[j->cap + 1] == 0xc3);
    assert(!kolmo_krans_decompress(j->output + 1, z, j->decoded, j->n));
    assert(!memcmp(j->decoded, j->input, j->n));
    return NULL;
}

static void exercise(int count) {
    static const char *specs[] = {
        "skew:8192:20", "text:65536:17", "binary:131072:14",
        "lzp:65536:19", "runs:65536:16", "period:65536:37",
        "alpha:131073:15", "skew:65536:21", "text:131072:22",
        "binary:65536:23"
    };
    Gate gate = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0, count, 0};
    Job jobs[10] = {0};
    pthread_t threads[10];
    size_t capacities = 0, stock_scratch = 0;
    assert(count > 0 && count <= 10);
    for (int i = 0; i < count; i++) {
        int n;
        uint8_t *input = indep_make_input(specs[i], &n);
        assert(input && n > 0);
        size_t cap = kolmo_krans_bound((size_t)n);
        uint8_t *expected = malloc(cap), *output = malloc(cap + 2), *decoded = malloc((size_t)n);
        assert(expected && output && decoded);
        size_t z = kolmo_krans_compress_lim(input, (size_t)n, expected, cap, SIZE_MAX);
        assert(z && z <= cap);
        memset(output, 0x3c, cap + 2);
        output[cap + 1] = 0xc3;
        jobs[i] = (Job){&gate, input, expected, output, decoded, (size_t)n, cap, z};
        capacities += cap;
        stock_scratch += 16 * ((size_t)n / 8 + 2);
        assert(!pthread_create(&threads[i], NULL, worker, &jobs[i]));
    }
    assert(!pthread_mutex_lock(&gate.lock));
    while (gate.arrived != gate.total) assert(!pthread_cond_wait(&gate.ready, &gate.lock));
    begin_trace(0, 0);
    gate.release = 1;
    pthread_cond_broadcast(&gate.ready);
    assert(!pthread_mutex_unlock(&gate.lock));
    for (int i = 0; i < count; i++) assert(!pthread_join(threads[i], NULL));
    Usage u = end_trace(0);
    assert(!u.calls && !u.peak);
    printf("%d,%d,%d,%zu,%zu,%zu\n", count, count, count, u.peak, capacities, stock_scratch);
    for (int i = 0; i < count; i++) {
        free((void *)jobs[i].input);
        free((void *)jobs[i].expected);
        free(jobs[i].output);
        free(jobs[i].decoded);
    }
    assert(!pthread_cond_destroy(&gate.ready));
    assert(!pthread_mutex_destroy(&gate.lock));
}

int main(void) {
    puts("threads,exact_outputs,exact_decodes,packed_internal_peak,caller_capacity_sum,stock_scratch_sum");
    exercise(2);
    exercise(4);
    exercise(10);
}

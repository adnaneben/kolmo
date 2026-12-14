/* SPDX-License-Identifier: Apache-2.0 */
#include "route.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

static unsigned cases;
static uint32_t state = 5719;
static uint32_t draw(void) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void check(const uint8_t *x, size_t n) {
    struct f4_plan a = f4_plan(x, n, 0);
    struct f4_plan b = f4_plan(x, n, 1);
    assert(a.arm >= -1 && a.arm <= 5);
    assert(a.arm == b.arm || b.arm == 6);
    assert(b.arm != 6 || (n >= F4_SAMPLE_MAX && n <= F4_MODEL_MAX));
    assert(a.arm == f4_select(x, n, 0) && b.arm == f4_select(x, n, 1));
    assert(a.sample == b.sample && a.sample == (n < F4_SAMPLE_MAX ? 0 : F4_SAMPLE_MAX));
    assert(a.probes == b.probes && a.probes <= F4_PROBE_MAX);
    assert(a.live <= 256 && a.live <= a.sample && a.energy <= a.sample*a.sample);
    assert(a.plain + a.zeros <= a.sample && a.drift <= a.sample);
    assert(a.distance <= 128*a.sample && a.equal <= a.sample);
    assert(a.delta_sq <= 128*128*a.sample && a.mean_sq <= 128*128*a.sample);
    cases++;
}

int main(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    uint8_t one = 0;
    assert(f4_select(NULL, 4096, 1) == -1);
    assert(f4_select(&one, SIZE_MAX, 1) == -1);
    assert(f4_select(&one, F4_MAX+1u, 0) == -1);
    /* Allocate only the specified span so sanitizer builds can detect an
     * overread. Alternate patterns, byte alignment and boundary lengths. */
    for (unsigned i = 0; i < 4096; i++) {
        size_t n = i < 128 ? i : i < 256 ? i-128+4032 : draw()%32769;
        unsigned offset = i & 7;
        uint8_t *mem = malloc(n+offset+!n);
        assert(mem);
        uint8_t *x = mem + offset;
        for (size_t j = 0; j < n; j++)
            x[j] = (uint8_t)(i%3 == 0 ? draw() : i%3 == 1 ? j : j/512);
        check(x, n);
        free(mem);
    }
    /* Large zero allocation only touches sampled pages. */
    uint8_t *x = calloc(F4_MAX, 1);
    assert(x);
    check(x, F4_MAX);
    for (size_t i = 0; i < F4_MODEL_MAX + 1u; i++)
        x[i] = i%7 ? (uint8_t)('a' + draw()%26) : ' ';
    check(x, F4_MODEL_MAX);
    check(x, F4_MODEL_MAX+1u);
    assert(f4_select(x, F4_MODEL_MAX, 1) == 6);
    assert(f4_select(x, F4_MODEL_MAX+1u, 1) != 6);
    for (size_t i = 0; i < F4_MODEL_MAX; i++) x[i] = (uint8_t)draw();
    check(x, F4_MODEL_MAX);
    assert(f4_plan(x, F4_MODEL_MAX, 0).probes == F4_PROBE_MAX);
    memcpy(x + F4_MODEL_MAX/2, x, F4_MODEL_MAX/2);
    check(x, F4_MODEL_MAX);
    assert(f4_select(x, F4_MODEL_MAX, 0) != F4_RAW);
    free(x);
    printf("selector checks=%u sample_cap=%u probe_cap=%u\n",
           cases, F4_SAMPLE_MAX, F4_PROBE_MAX);
    return 0;
}

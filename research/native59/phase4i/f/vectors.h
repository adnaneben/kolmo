/* SPDX-License-Identifier: Apache-2.0
 * F, exposed deterministic development data. Worker ids start at zero. */
#include <stdint.h>
#include <stddef.h>
typedef struct { unsigned level, n, period; } Step;
static const Step steps[] = {
    {1,4097,257}, {1,4096,251}, {2,8192,61}, {5,8192,97},
    {1,750,37}, {2,8192,89}, {5,8192,0}, {5,8192,97}
};
enum { NSTEPS = sizeof steps / sizeof *steps, MAX_N = 8192 };
static void generate(uint8_t *p, Step s, unsigned id) {
    uint32_t x = 0x49f17c03u ^ (id * 0x9e3779b9u) ^ s.period;
    for (unsigned i = 0; i < s.n; ++i) {
        x = 1664525u * x + 1013904223u;
        p[i] = s.period && i >= s.period ? p[i-s.period] : (uint8_t)(x >> 24);
    }
}

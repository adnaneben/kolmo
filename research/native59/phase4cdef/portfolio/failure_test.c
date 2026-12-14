/* SPDX-License-Identifier: Apache-2.0
 * Two synthetic providers isolate the selection and failure contracts.
 * Never linked into the real test worker. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include "portfolio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef NDEBUG
#error Assertions required
#endif
static int calls, fail;
static size_t a_bytes, b_bytes;
size_t x4_preferred(size_t n) {
    return n <= X4_MAX ? n + 64 : 0;
}
size_t x4_encode_heap(const uint8_t *x, size_t n, int arm, int t, size_t cap) {
    assert(x && n == 100 && t == 1 && cap == 164);
    if (fail == -arm) return SIZE_MAX;
    return arm == X4_MODEL ? 999 : 1777;
}
size_t x4_pack(const uint8_t *x, size_t n, uint8_t *out, size_t cap,
               int arm, int t, size_t budget) {
    assert(x && n == 100 && cap == 164 && t == 1 && budget == 1777);
    assert(arm == (calls ? X4_MODEL : 4));
    ++calls;
    memset(out, arm, cap);
    if (fail == arm) return 0;
    return arm == 4 ? a_bytes : b_bytes;
}

int main(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    uint8_t x[100] = {0}, out[121];
    unsigned checks = 0;
    for (int mode = 0; mode < 3; ++mode) {
        a_bytes = 63;
        b_bytes = 62 + mode;
        size_t z = a_bytes <= b_bytes ? a_bytes : b_bytes;
        int winner = a_bytes <= b_bytes ? 4 : X4_MODEL;
        const int failures[] = {0, 4, X4_MODEL, -4, -X4_MODEL};
        for (unsigned i = 0; i < 5; ++i) {
            fail = failures[i];
            for (unsigned j = 0; j < 3; ++j) {
                ++checks;
                calls = 0;
                memset(out, 97, sizeof out);
                size_t cap = j == 1 ? z - 1 : z;
                size_t budget = 2 * 164 + 1777 - (j == 2);
                size_t produced = x4_portfolio_pack(x, sizeof x, out, cap, 1, budget);
                assert(produced == (!fail && !j ? z : 0));
                assert(calls == (fail < 0 || j == 2 ? 0 : fail == 4 ? 1 : 2));
                for (size_t k = 0; k < sizeof out; ++k)
                    assert(out[k] == (k < produced ? winner : 97));
            }
        }
    }
    printf("checks=%u decisions=3 failures=4 capacities_and_budgets=3 result=pass\n", checks);
}

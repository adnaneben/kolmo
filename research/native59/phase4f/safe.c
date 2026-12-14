/* SPDX-License-Identifier: Apache-2.0 */
#include "safe.h"

struct f4_plan f4_safe_plan(const uint8_t *x, size_t n, int allow_model) {
    struct f4_plan p = f4_plan(x, n, allow_model);
    if (p.reason == F4_DIFFUSE) {
        /* A flat sample cannot exclude long distant copies. Retain the
         * original measurements but pay for one full policy-4 attempt. */
        p.arm = 4;
        p.confidence = F4_LOW;
    }
    return p;
}

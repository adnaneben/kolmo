/* SPDX-License-Identifier: Apache-2.0 */
#include "indep.h"
#include "transform.h"
const indep_impl *indep_candidate(void) {
    static const indep_impl b={.name="Phase 4B transform",.sa=b4_sa,
        .bwt_aux=b4_forward,.unbwt_aux=b4_inverse};
    return &b;
}

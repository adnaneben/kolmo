/* SPDX-License-Identifier: Apache-2.0
 * Harness-only bridge to #149. T arguments exercise the same scalar kernels.
 * The in-place copy and sample extraction are test conventions only. */
#include "indep.h"
#include "ksa/ksa.h"
#include "kbwt/kbwt.h"
#include <stdlib.h>
#include <string.h>

static int candidate_sa(const uint8_t *src, int32_t *sa, int32_t n, int threads)
{
    (void)threads;
    if (!src || !sa || n < 0) return -1;
    size_t need = ksa_induced_bytes((uint32_t)n);
    if (need == SIZE_MAX) return -2;
    void *work = need ? malloc(need) : NULL;
    if (need && !work) return -2;
    int result = ksa_induced(src, (uint32_t)n, (uint32_t *)sa, work, need);
    free(work);
    return result;
}

static int stride_ok(int32_t r) { return r >= 2 && !(r & (r-1)); }

static int32_t candidate_forward(const uint8_t *src, uint8_t *dst, int32_t *sa,
                                 int32_t n, int32_t r, int32_t *rows, int32_t threads)
{
    if (!dst || !rows || !stride_ok(r)) return -1;
    int rc = candidate_sa(src, sa, n, threads);
    if (rc) return rc;
    if (!n) { rows[0] = 0; return 0; }
    uint8_t *out = src == dst ? malloc((size_t)n) : dst;
    if (!out) return -2;
    uint32_t primary;
    rc = kbwt_forward(src, (uint32_t)n, (const uint32_t *)sa, out, &primary);
    if (!rc) {
        rows[0] = (int32_t)primary;
        for (int32_t i = 0; i < n; ++i)
            if (sa[i] && !(sa[i] & (r-1))) rows[sa[i]/r] = i+1;
        if (out != dst) memcpy(dst, out, (size_t)n);
    }
    if (out != dst) free(out);
    return rc;
}

static int32_t candidate_inverse(const uint8_t *src, uint8_t *dst, int32_t *scratch,
                                 int32_t n, int32_t r, const int32_t *rows, int32_t threads)
{
    (void)threads;
    if (!src || !dst || !scratch || !rows || n < 0 || (r != n && !stride_ok(r))) return -1;
    if (!n) return rows[0] == 0 ? 0 : -1;
    for (int32_t i = 0; i <= (n-1)/r; ++i)
        if (rows[i] < 1 || rows[i] > n) return -1;
    size_t need = kbwt_inverse_bytes((uint32_t)n);
    if (need == SIZE_MAX || need > (size_t)n * sizeof(*scratch)) return -2;
    uint8_t *out = src == dst ? malloc((size_t)n) : dst;
    if (!out) return -2;
    int rc = kbwt_inverse_work(src, (uint32_t)n, (uint32_t)rows[0], out, scratch, need);
    if (out != dst) {
        if (!rc) memcpy(dst, out, (size_t)n);
        free(out);
    }
    return rc;
}

const indep_impl *indep_candidate(void)
{
    static const indep_impl impl = {
        .name = "KSA induced + KBWT (scalar, threads ignored)",
        .sa = candidate_sa, .bwt_aux = candidate_forward, .unbwt_aux = candidate_inverse
    };
    return &impl;
}

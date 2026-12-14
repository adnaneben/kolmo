/* Parallel projection from sorted byte suffixes to the KBWT column.
 * SPDX-License-Identifier: Apache-2.0 */
#include "forward.h"
#include "kbwt/kbwt.h"
#if !defined(N59_PORTABLE) && defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#define N59_NEON 1
#endif

enum { WORKERS = 64, THRESHOLD = 65536 };
typedef struct {
    const uint8_t *src;
    const uint32_t *sa;
    uint8_t *out;
    uint32_t n, primary;
    /* 0 = no gap, 1..n = gap, n+1 = invalid (including duplicate zero). */
    uint64_t gap[WORKERS];
} projection;

/* Fast path classifies 16 non-primary suffixes at a time. Subtracting
 * one maps the zero offset to UINT32_MAX, hence an exceptional group.
 * Unaligned vector loads stay entirely within this worker's slice. */
static uint64_t find_gap(const uint32_t *sa, uint32_t n, uint32_t lo, uint32_t hi)
{
    uint32_t gap = 0;
    while (lo < hi) {
        uint32_t end = hi;
#ifdef N59_NEON
        if (hi - lo >= 16) {
            const uint32x4_t one = vdupq_n_u32(1);
            uint32x4_t a = vsubq_u32(vld1q_u32(sa+lo), one);
            uint32x4_t b = vsubq_u32(vld1q_u32(sa+lo+4), one);
            uint32x4_t c = vsubq_u32(vld1q_u32(sa+lo+8), one);
            uint32x4_t d = vsubq_u32(vld1q_u32(sa+lo+12), one);
            if (vmaxvq_u32(vmaxq_u32(vmaxq_u32(a,b), vmaxq_u32(c,d))) < n-1) {
                lo += 16;
                continue;
            }
            end = lo + 16;
        }
#endif
        for (; lo < end; ++lo) {
            if (sa[lo] >= n || (!sa[lo] && gap)) return (uint64_t)n + 1;
            if (!sa[lo]) gap = lo + 1;
        }
    }
    return gap;
}

static void project(void *ctx, int id, int count, kolmo_team *team)
{
    projection *p = ctx;
    const uint32_t n = p->n;
    uint32_t lo = (uint32_t)((uint64_t)n * id / count);
    uint32_t hi = (uint32_t)((uint64_t)n * (id+1) / count);
    p->gap[id] = find_gap(p->sa, n, lo, hi);
    kolmo_team_barrier(team);
    /* Every worker sees the same bounded, immutable table. No output
     * has been written yet. Exactly one zero must exist across slices. */
    uint32_t gap = 0;
    for (int j = 0; j < count; ++j) {
        uint64_t g = p->gap[j];
        if (!g) continue;
        if (g > n || gap) return;
        gap = (uint32_t)g;
    }
    if (!gap) return;
    if (!id) {
        p->primary = gap;
        p->out[0] = p->src[n-1];
    }
    /* Omit SA[gap-1]. Earlier entries map to output [1,gap), later
     * entries to [gap,n). No shared slots, including at slice edges. */
    uint32_t stop = hi < gap-1 ? hi : gap-1;
    for (uint32_t i = lo; i < stop; ++i) p->out[i+1] = p->src[p->sa[i]-1];
    for (uint32_t i = lo > gap ? lo : gap; i < hi; ++i)
        p->out[i] = p->src[p->sa[i]-1];
}

int n59_forward(kolmo_crew *crew, int workers, const uint8_t *src,
                uint32_t n, const uint32_t *sa, uint8_t *out, uint32_t *primary)
{
    if (!crew || workers <= 1 || n < THRESHOLD)
        return kbwt_forward(src, n, sa, out, primary);
    if (!src || !sa || !out || !primary) return -1;
    projection p = { .src=src, .sa=sa, .out=out, .n=n };
    kolmo_crew_run(crew, workers > WORKERS ? WORKERS : workers, project, &p);
    if (!p.primary) return -1;
    *primary = p.primary;
    return 0;
}

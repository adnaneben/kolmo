/* SPDX-License-Identifier: Apache-2.0 */
enum { FIRST, RESERVE, REPEAT, HALF, FIT, PROVED };
typedef struct {
    uint64_t scans, extra_census, skipped_layout, attempts, swaps;
    uint64_t calls, trials, exact_hits, krf_calls, diff_hits, compares, compare_bound;
    uint64_t work, limit, waste, layout, allocated, ceiling, filtered;
    uint64_t inflated_streams, inflated_bytes, state_bytes, pdx, scratch;
    kolmo_pdfd_stats st;
} counters;
static counters meters;
static int policy;

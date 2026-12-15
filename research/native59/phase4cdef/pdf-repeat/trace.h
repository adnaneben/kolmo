/* SPDX-License-Identifier: Apache-2.0
 * Single-worker test instrumentation, outside the cache. */
#include <stdio.h>
#include <inttypes.h>
#define CHECK(e) do { if (!(e)) { fprintf(stderr,"check failed at %d: %s\n",__LINE__,#e); exit(1); } } while(0)
typedef struct {
    uint64_t requests, calls, trials, work, limit, layout, waste, fills;
    uint64_t hits, compares, compare_bound, evictions, trial_keeps;
} telemetry;
static telemetry t;
static int enabled;
#define TRACE_HIT() (++t.hits)
#define TRACE_COMPARE(n) do { t.compares++; t.compare_bound+=(n); } while(0)
#define TRACE_STORE(length) do { t.fills++; t.evictions+=((length)!=0); } while(0)

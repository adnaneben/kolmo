/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17 (lane H): new file, not Codex code. Stage probe of the suffix sort (sort.c). Compiled in only
 * with -DP4J_SORT_PROBE (probes-h/stage_probe.c); in every other build the PROBE* macros are empty, so the bench
 * binaries and the test builds contain no probe code. Lane A's probe (sort_fast.c -DSORT_PROBE) counted
 * instructions; this one reads the monotonic clock (CLOCK_UPTIME_RAW, ns) at the end of every stage and charges
 * the time since the previous mark to (level, stage). Level 0 is the byte level, 1.. the integer levels; calls
 * of b4_sa() on fewer than 1 MiB (the mode trial's samples) are charged to row P_SMALL instead, so the table
 * separates the block sorts from the trial. Not a timing tool: development hints only (BRIEF rule 4). */
#ifndef KOLMO_P4J_SORT_PROBE_H
#define KOLMO_P4J_SORT_PROBE_H
#include <stdint.h>
enum { P_ALLOC, P_CLASSIFY, P_LMSBITS, P_SEED, P_IND_L, P_IND_S, P_COMPACT, P_LENGTHS, P_NAMING, P_REDUCED,
       P_RECOUNT, P_MAPBACK, P_FSEED, P_FIND_L, P_FIND_S, P_FREE, P_COLUMN, P_STAGES };
enum { P_LEVELS=8, P_SMALL=7 };
#ifdef P4J_SORT_PROBE
#include <time.h>
extern uint64_t p4j_probe_ns[P_LEVELS][P_STAGES], p4j_probe_last;
extern int p4j_probe_depth, p4j_probe_small;
static inline void p4j_probe_mark(int stage) {
    uint64_t t=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    int row=p4j_probe_small?P_SMALL:p4j_probe_depth<P_SMALL-1?p4j_probe_depth:P_SMALL-1;
    p4j_probe_ns[row][stage]+=t-p4j_probe_last;
    p4j_probe_last=t;
}
#define PROBE(stage) p4j_probe_mark(stage)
#define PROBE_RESUME() ((void)0)
#define PROBE_DOWN() (p4j_probe_depth++)
#define PROBE_UP() (p4j_probe_depth--)
#define PROBE_ENTER(n) (p4j_probe_small=(n)<(1<<20),p4j_probe_depth=0,p4j_probe_last=clock_gettime_nsec_np(CLOCK_UPTIME_RAW))
#define PROBE_LEAVE() ((void)0)
#else
#define PROBE(stage) ((void)0)
#define PROBE_RESUME() ((void)0)
#define PROBE_DOWN() ((void)0)
#define PROBE_UP() ((void)0)
#define PROBE_ENTER(n) ((void)0)
#define PROBE_LEAVE() ((void)0)
#endif
#endif

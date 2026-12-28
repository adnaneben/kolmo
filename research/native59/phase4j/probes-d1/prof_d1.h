/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane D1): new file, probe only (never linked into a bench binary). Stage timers for the
 * DECODER's inverse and model (plan/ROUND6.md lane D1 step 0): ns per stage, accumulated over the process and
 * printed at exit, one "D1 stage ns" line each, plus one "D1INV" line per b4_inverse() call (column length, mode,
 * the call's stages). CLOCK_UPTIME_RAW (24 MHz ticks on Apple silicon: fine for stages of 0.1 ms and more). */
#ifndef P4J_PROF_D1_H
#define P4J_PROF_D1_H
#include <stdio.h>
#include <stdint.h>
#include <time.h>
enum { D1_MODEL, D1_HIST, D1_PREFIX, D1_LINKS, D1_WALKRUN, D1_RANK, D1_SAVE, D1_PLACE, D1_CHAINS, D1_TOTAL, D1_N };
static const char *const d1_name[D1_N]={"model","hist","prefix","links","walkrun","rank","save","place","chains",
                                        "inverse"};
extern uint64_t d1_ns[D1_N];
static inline uint64_t d1_now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
#endif

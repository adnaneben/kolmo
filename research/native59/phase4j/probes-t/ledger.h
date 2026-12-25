/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane T): new file, not Codex code. THE ENCODER MEMORY LEDGER (ROUND5.md, lane T step 0a), a
 * measurement build only; no codec file is changed and no bench binary contains it.
 *
 * How it is used: ledger.sh compiles the command line (cli.c + kwrap.h) and the codec (frame.c, sort.c, inverse.c,
 * model/pjm.c, krans.c, par.c) with `-include probes-t/ledger.h`, and links probes-t/ledger.c. This header is then
 * read before anything else in every translation unit and:
 *  - takes the place of phase4j/prof.h (it defines prof.h's include guard and the same stage names, so prof.h's own
 *    text is skipped; prof.h is not edited): every P4J_PROF_IN/OUT of frame.c becomes a ledger event;
 *  - routes malloc, calloc, realloc and free through ledger.c, which records every live allocation with its call
 *    site (file:line).
 * At every event (stage boundary, allocation, free) ledger.c reads the task's phys_footprint and its lifetime peak
 * (task_info TASK_VM_INFO) and ru_maxrss. When the lifetime peak has risen since the previous event, the peak was
 * reached inside the interval that just ended; over that interval the set of live allocations was the set as it is
 * before this event is applied (allocations and frees are events themselves), so ledger.c saves it as the "peak
 * snapshot": for every live allocation of at least 64 KiB its resident bytes (mincore()) by call site, the total of
 * the smaller ones, and the stage stack. At exit it prints that snapshot: every MiB of the peak by owner. */
#ifndef KOLMO_P4J_LEDGER_H
#define KOLMO_P4J_LEDGER_H
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <pthread.h>
void *ledger_malloc(size_t n, const char *file, int line);
void *ledger_calloc(size_t k, size_t n, const char *file, int line);
void *ledger_realloc(void *p, size_t n, const char *file, int line);
void ledger_free(void *p, const char *file, int line);
void ledger_stage(int stage, int in);
#ifndef LEDGER_IMPL
#define malloc(n) ledger_malloc((n), __FILE__, __LINE__)
#define calloc(k, n) ledger_calloc((k), (n), __FILE__, __LINE__)
#define realloc(p, n) ledger_realloc((p), (n), __FILE__, __LINE__)
#define free(p) ledger_free((p), __FILE__, __LINE__)
#endif
/* prof.h's guard and stage names (the same values as phase4j/prof.h) */
#define KOLMO_P4J_PROF_H
enum { PS_SHELL, PS_FRAME, PS_TRIAL, PS_SORT, PS_MODEL, PS_TRIALRUN, PS_PREFILTER, PS_COPYTRIAL, PS_CRC, PS_MOVE,
       PS_ALLOC, PS_LANE, PS_KRANS, PS_AUTO, PS_EXACT, PS_TRIALSORT, PS_N };
#define P4J_PROF_IN(s) ledger_stage((s), 1)
#define P4J_PROF_OUT() ledger_stage(0, 0)
#endif

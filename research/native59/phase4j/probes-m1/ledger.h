/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane M1): copy of probes-t/ledger.h (lane T) with three additions, marked "lane M1": mmap and
 * munmap are recorded too (lane M1's sx_alloc()/fz_alloc() take buffers of 1 MiB and more from mmap), and the
 * sort.c probe copy's level log (M1_LEVEL, M1_TRYLS; ledger.sh SORTPROBE=1). Original header follows.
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
#include <sys/mman.h> /* lane M1: before the macros below, so that its prototypes are not rewritten */
void *ledger_malloc(size_t n, const char *file, int line);
void *ledger_calloc(size_t k, size_t n, const char *file, int line);
void *ledger_realloc(void *p, size_t n, const char *file, int line);
void ledger_free(void *p, const char *file, int line);
void ledger_stage(int stage, int in);
void *ledger_mmap(void *a, size_t n, int prot, int flags, int fd, off_t off, const char *file, int line); /* lane M1 */
int ledger_munmap(void *p, size_t n, const char *file, int line); /* lane M1 */
#ifndef LEDGER_IMPL
#define malloc(n) ledger_malloc((n), __FILE__, __LINE__)
#define calloc(k, n) ledger_calloc((k), (n), __FILE__, __LINE__)
#define realloc(p, n) ledger_realloc((p), (n), __FILE__, __LINE__)
#define free(p) ledger_free((p), __FILE__, __LINE__)
#define mmap(a, n, p, f, d, o) ledger_mmap((a), (n), (p), (f), (d), (o), __FILE__, __LINE__) /* lane M1 */
#define munmap(p, n) ledger_munmap((p), (n), __FILE__, __LINE__) /* lane M1 */
#endif
/* lane M1: the level log of the sort.c probe copy (stderr, when M1_LEVELS is set in the environment) */
#define M1_LEVEL(s, n, m, classes, wide) do { if (getenv("M1_LEVELS")) fprintf(stderr, "M1LEVEL wide %d n %d alphabet %d m %d classes %d own_free %lld spare %zu count_bytes %zu bitmap_bytes %zu\n", (wide), (n), (s).alphabet, (m), (classes), (long long)(n) - 2LL * (m), (s).nspare, (size_t)(s).alphabet * 8, 2 * 8 * (((size_t)(n) + 63) / 64)); } while (0)
#define M1_TRYLS(rc, m, classes) do { if (getenv("M1_LEVELS")) fprintf(stderr, "M1TRYLS m %d classes %d doubling %d\n", (m), (classes), !(rc)); } while (0)
/* prof.h's guard and stage names (the same values as phase4j/prof.h) */
#define KOLMO_P4J_PROF_H
enum { PS_SHELL, PS_FRAME, PS_TRIAL, PS_SORT, PS_MODEL, PS_TRIALRUN, PS_PREFILTER, PS_COPYTRIAL, PS_CRC, PS_MOVE,
       PS_ALLOC, PS_LANE, PS_KRANS, PS_AUTO, PS_EXACT, PS_TRIALSORT, PS_EXPAND, PS_N }; /* lane M1: PS_EXPAND (lane W) */
#define P4J_PROF_IN(s) ledger_stage((s), 1)
#define P4J_PROF_OUT() ledger_stage(0, 0)
#endif

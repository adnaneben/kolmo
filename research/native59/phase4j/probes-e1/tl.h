/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane E1): new file, not Codex code. THE FOUR-THREAD TIMELINE PROBE (plan/ROUND6.md, lane E1 step
 * 0). Measurement build only: no codec file is changed and no bench binary contains it.
 *
 * How it is used: probes-e1/tl.sh compiles the command line (cli.c + kwrap_p4j.h) and the codec with
 * `-include probes-e1/tl.h` and links probes-e1/tl.c. src/algo/par.c is compiled WITHOUT this header (it is the
 * real crew). This header, read before anything else in every translation unit:
 *  - takes the place of phase4j/prof.h (same include guard, same stage names; prof.h is not edited): every
 *    P4J_PROF_IN/OUT of frame.c becomes a timeline event of the calling thread;
 *  - takes the place of phase4j/sort_probe.h (same guard and stage names): every PROBE(stage) of sort.c becomes a
 *    "stage ended" mark with the recursion depth (a thread-local depth, so the trial's sample sorts are told apart
 *    by their n: PROBE_ENTER records it);
 *  - wraps kolmo_crew_run(), kolmo_team_barrier() and kolmo_par_for() (par.h) so that every thread's time inside a
 *    team function, every barrier wait and every kolmo_par_for task (the PJM segments, the blocks) is recorded with
 *    its thread;
 *  - TL_B(k)/TL_E(k): named spans that tl.sh inserts into scratch copies of frame.c and sort.c (P5's prefilter
 *    thread, its join, the CRC thread, thread 0's one-thread windows inside the threaded sweeps, the decoder's
 *    phases).
 * The events go to a fixed array (atomic index) and are written as TSV to $TL_OUT at exit; probes-e1/tl.py turns
 * them into the per-stage table of E1.md. Clock: CLOCK_UPTIME_RAW (ns). */
#ifndef KOLMO_P4J_TL_H
#define KOLMO_P4J_TL_H
#include <stdint.h>
#include <stddef.h>
/* event kinds */
enum { TL_IN=1, TL_OUT=2, TL_MARK=3, TL_ENTER=4, TL_B=5, TL_E=6, TL_BAR_B=7, TL_BAR_E=8, TL_RUN_B=9, TL_RUN_E=10,
       TL_TASK_B=11, TL_TASK_E=12, TL_CREW_B=13, TL_CREW_E=14 };
/* named spans (TL_B / TL_E argument a) */
enum { K_SEQL=1, K_SEQR=2, K_PRERUN=3, K_JOIN=4, K_CRCTH=5, K_DCOL=6, K_DINV=7, K_DCRC=8, K_PIND=9, K_PCLS=10,
       K_PNAME=11, K_PMAP=12, K_PACK=13, K_UNPACK=14, K_IWIN=15 };
void tl_ev(int kind,int a,int64_t b);
int tl_depth_get(void);
void tl_depth_add(int d);
#define TL_BEGIN(k) tl_ev(TL_B,(k),0)
#define TL_END(k) tl_ev(TL_E,(k),0)
#define TL_BEGINV(k,v) tl_ev(TL_B,(k),(int64_t)(v))
/* prof.h replacement (frame.c's stages) */
#define KOLMO_P4J_PROF_H
enum { PS_SHELL, PS_FRAME, PS_TRIAL, PS_SORT, PS_MODEL, PS_TRIALRUN, PS_PREFILTER, PS_COPYTRIAL, PS_CRC, PS_MOVE,
       PS_ALLOC, PS_LANE, PS_KRANS, PS_AUTO, PS_EXACT, PS_TRIALSORT, PS_EXPAND, PS_N };
#define P4J_PROF_IN(s) tl_ev(TL_IN,(s),0)
#define P4J_PROF_OUT() tl_ev(TL_OUT,0,0)
/* sort_probe.h replacement (sort.c's stages; the same values as sort_probe.h) */
#define KOLMO_P4J_SORT_PROBE_H
enum { P_ALLOC, P_CLASSIFY, P_LMSBITS, P_SEED, P_IND_L, P_IND_S, P_COMPACT, P_LENGTHS, P_NAMING, P_REDUCED,
       P_RECOUNT, P_MAPBACK, P_FSEED, P_FIND_L, P_FIND_S, P_FREE, P_COLUMN, P_STAGES };
enum { P_LEVELS=8, P_SMALL=7 };
#define PROBE(stage) tl_ev(TL_MARK,(stage),tl_depth_get())
#define PROBE_RESUME() ((void)0)
#define PROBE_DOWN() tl_depth_add(1)
#define PROBE_UP() tl_depth_add(-1)
#define PROBE_ENTER(n) (tl_depth_add(-tl_depth_get()),tl_ev(TL_ENTER,0,(int64_t)(n)))
#define PROBE_LEAVE() ((void)0)
/* par.h wrappers (par.h is included after this header; the names are renamed, so par.h's prototypes declare the
 * wrappers; par.c is compiled without this header) */
#ifndef TL_IMPL
#define kolmo_crew_run tl_crew_run
#define kolmo_team_barrier tl_barrier
#define kolmo_par_for tl_par_for
#endif
#endif

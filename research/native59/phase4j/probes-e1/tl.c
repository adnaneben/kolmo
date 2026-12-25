/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane E1): new file, not Codex code. The recorder of probes-e1/tl.h (see there). Measurement only.
 * Events: (ns since start, thread number, kind, a, b) in a fixed array; written to $TL_OUT (TSV) at exit. Thread
 * numbers are given in order of first event (the main thread is 0: the constructor records first). */
#define TL_IMPL
#include "tl.h"
#include "algo/par.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef struct { uint64_t t; int32_t tid,kind,a; int64_t b; } Ev;
enum { TL_CAP=1<<21 };
static Ev ev[TL_CAP];
static atomic_int nev, ntid;
static uint64_t t0;
static _Thread_local int my=-1, depth;

static inline uint64_t now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
void tl_ev(int kind,int a,int64_t b) {
    uint64_t t=now();
    if(my<0) my=atomic_fetch_add(&ntid,1);
    int i=atomic_fetch_add_explicit(&nev,1,memory_order_relaxed);
    if(i>=TL_CAP) return;
    ev[i]=(Ev){t-t0,my,kind,a,b};
}
int tl_depth_get(void) { return depth; }
void tl_depth_add(int d) { depth+=d; }

/* crew: every worker's time inside fn is a TL_RUN_B/E pair on its own thread; the caller's whole run is TL_CREW_B/E */
typedef struct { kolmo_team_fn fn; void *ctx; } Tramp;
static void tramp(void *ctx,int w,int n,kolmo_team *tm) {
    Tramp *p=ctx;
    tl_ev(TL_RUN_B,w,n);
    p->fn(p->ctx,w,n,tm);
    tl_ev(TL_RUN_E,w,n);
}
void tl_crew_run(kolmo_crew *c,int n,kolmo_team_fn fn,void *ctx) {
    Tramp p={fn,ctx};
    tl_ev(TL_CREW_B,n,0);
    kolmo_crew_run(c,n,tramp,&p);
    tl_ev(TL_CREW_E,n,0);
}
void tl_barrier(kolmo_team *t) {
    tl_ev(TL_BAR_B,0,0);
    kolmo_team_barrier(t);
    tl_ev(TL_BAR_E,0,0);
}
/* kolmo_par_for: every task is a TL_TASK_B/E pair (a = task, b = ntasks) on the thread that ran it */
typedef struct { kolmo_par_fn fn; void *ctx; int nt; } PTramp;
static void ptramp(void *ctx,int task,int worker) {
    PTramp *p=ctx;
    tl_ev(TL_TASK_B,task,p->nt);
    p->fn(p->ctx,task,worker);
    tl_ev(TL_TASK_E,task,p->nt);
}
void tl_par_for(int threads,int ntasks,kolmo_par_fn fn,void *ctx) {
    PTramp p={fn,ctx,ntasks};
    kolmo_par_for(threads,ntasks,ptramp,&p);
}
__attribute__((constructor)) static void tl_start(void) { t0=now(); tl_ev(TL_IN,PS_SHELL,0); }
__attribute__((destructor)) static void tl_end(void) {
    tl_ev(TL_OUT,PS_SHELL,0);
    const char *path=getenv("TL_OUT");
    if(!path) return;
    FILE *f=fopen(path,"w");
    if(!f) return;
    int k=atomic_load(&nev);
    if(k>TL_CAP) { fprintf(stderr,"tl: %d events, %d kept\n",k,TL_CAP); k=TL_CAP; }
    fprintf(f,"t\ttid\tkind\ta\tb\n");
    for(int i=0;i<k;i++) fprintf(f,"%llu\t%d\t%d\t%d\t%lld\n",(unsigned long long)ev[i].t,ev[i].tid,ev[i].kind,ev[i].a,(long long)ev[i].b);
    fclose(f);
}

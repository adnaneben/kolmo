/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane L): new file, not Codex code. A stage profiler for the ENCODER of the phase4j frame, for
 * measurements only (lanes/L.md, "What the encoder spends outside the sort and the model"). It exists only in a
 * build with -DP4J_PROF; without it every macro below is empty, so the bench binaries have no extra instruction.
 *
 * How it works: exclusive accounting by stage. P4J_PROF_IN(stage) charges the time since the last event to the stage
 * that was running and makes `stage` the running one (a stack of depth 16, so a sort inside the trial is charged to
 * SORT, not to TRIAL); P4J_PROF_OUT() charges and returns to the caller's stage. Time is CLOCK_UPTIME_RAW in ns
 * (24 MHz ticks on Apple silicon: fine for stages of more than a few microseconds), and minor page faults
 * (getrusage ru_minflt) are charged the same way, so a stage that first touches a fresh buffer shows its faults.
 * At exit (destructor) one line per stage goes to stderr, prefixed "PROF": name, ns, faults. Stage 0 (SHELL) is everything outside the frame code: the command-line shell (reading the file, its own
 * CRC, writing the output) and process exit; process start-up before the constructor is not seen here and is the
 * difference to /usr/bin/time's total. One thread only: the stack is a plain global (measure with KW_THREADS=1). */
#ifndef KOLMO_P4J_PROF_H
#define KOLMO_P4J_PROF_H
/* CLAUDE 2026-12-24 (lane W): PS_EXPAND added, the copy prefilter's DECODER (copy.h expand(), which charges itself:
 * the decoder's other stages are not hooked and fall to PS_SHELL / PS_FRAME). Was: ... PS_TRIALSORT, PS_N. */
enum { PS_SHELL, PS_FRAME, PS_TRIAL, PS_SORT, PS_MODEL, PS_TRIALRUN, PS_PREFILTER, PS_COPYTRIAL, PS_CRC, PS_MOVE,
       PS_ALLOC, PS_LANE, PS_KRANS, PS_AUTO, PS_EXACT, PS_TRIALSORT, PS_EXPAND, PS_N };
#ifdef P4J_PROF
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include <sys/resource.h>
static const char *const prof_name[PS_N]={"shell","frame","trial","sort","model","trialrun","prefilter","copytrial",
                                          "crc","move","alloc","lane","krans","autocount","exacttrial","trialsort",
                                          "expand"}; /* CLAUDE 2026-12-24 (lane W): "expand" */
static uint64_t prof_ns[PS_N],prof_flt[PS_N],prof_t,prof_f;
static int prof_stack[16],prof_top,prof_cur;
static void prof_tick(void) {
    struct rusage u;
    getrusage(RUSAGE_SELF,&u);
    uint64_t t=clock_gettime_nsec_np(CLOCK_UPTIME_RAW),f=(uint64_t)u.ru_minflt;
    prof_ns[prof_cur]+=t-prof_t; prof_flt[prof_cur]+=f-prof_f;
    prof_t=t; prof_f=f;
}
static void prof_in(int s) { prof_tick(); if(prof_top<16) prof_stack[prof_top++]=prof_cur; prof_cur=s; }
static void prof_out(void) { prof_tick(); prof_cur=prof_top?prof_stack[--prof_top]:PS_SHELL; }
__attribute__((constructor)) static void prof_start(void) { prof_cur=PS_SHELL; prof_t=0; prof_tick(); prof_ns[0]=prof_flt[0]=0; }
__attribute__((destructor)) static void prof_end(void) {
    prof_tick();
    uint64_t t=0,f=0;
    for(int s=0;s<PS_N;s++) { t+=prof_ns[s]; f+=prof_flt[s]; }
    fprintf(stderr,"PROF total_ns %llu faults %llu\n",(unsigned long long)t,(unsigned long long)f);
    for(int s=0;s<PS_N;s++) if(prof_ns[s] || prof_flt[s])
        fprintf(stderr,"PROF %s %llu %llu\n",prof_name[s],(unsigned long long)prof_ns[s],(unsigned long long)prof_flt[s]);
}
#define P4J_PROF_IN(s) prof_in(s)
#define P4J_PROF_OUT() prof_out()
#else
#define P4J_PROF_IN(s) ((void)0)
#define P4J_PROF_OUT() ((void)0)
#endif
#endif

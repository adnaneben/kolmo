/* SPDX-License-Identifier: Apache-2.0
 * Development-only single-caller telemetry. Never part of d.a. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define FAIL() do { fprintf(stderr, "check failed %s line %d\n", __FILE__, __LINE__); exit(1); } while(0)

enum { STEPS, DOT, BINARY, HITS, HIGH, LOW, STARTUP, TAIL, BRIER,
       HISTORIES, NBYTES, SIZE, FINISH, BINS, CELLS=BINS+30 };
static double *trace;
static size_t rawlen;
static void note(unsigned kind, unsigned start, unsigned mass,
                 unsigned total, size_t index) {
    if (!trace) return;
    double score=log2((double)total/mass);
    trace[STEPS]++;
    trace[BINARY+kind]+=score;
    if (index<256) trace[STARTUP]+=score;
    if (index>=rawlen/2) trace[TAIL]+=score;
    if (kind<=1) {
        unsigned one=start ? kind : !kind; /* H upper interval means 0. */
        unsigned prob=one ? mass : total-mass;
        double p=(double)prob/total, d=p-one;
        unsigned bin=BINS+3*(unsigned)(10*p);
        trace[bin]++;
        trace[bin+1]+=p;
        trace[bin+2]+=one;
        trace[BRIER]+=d*d;
    }
}

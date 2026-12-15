/* SPDX-License-Identifier: Apache-2.0
 * Test translation unit. No test globals or floating point in the codec. */
#include <math.h>
#include <assert.h>
#include <stddef.h>

static int fixed;
static size_t result[14], bytes[2][3], decisions;
static double loss[2], startup[2], chosen[2];

static void tally(unsigned kind, unsigned p, unsigned val, unsigned alt, size_t emitted) {
    if (!p) p = 1;
    double debt = 12.0 - log2(val ? 4096-p : p);
    loss[alt] += debt;
    if (decisions < 1024) startup[alt] += debt;
    decisions += alt;
    bytes[alt][kind] += emitted;
}

static void record(unsigned pos, size_t s, size_t l, int sb, int lb, unsigned pick) {
    ++result[0];
    result[1] += pick;
    result[2] += s;
    result[3] += l;
    result[4] += sb;
    result[5] += lb;
    result[6] = pos;
    for (int k = 0; k < 3; ++k) result[7+k] += bytes[pick][k];
    chosen[0] += loss[pick];
    chosen[1] += startup[pick];
    for (int t = 0; t < 2; ++t) {
        loss[t] = startup[t] = 0;
        for (int k = 0; k < 3; ++k) bytes[t][k] = 0;
    }
}

#define H4B_TRIAL
#define h4b_enc trial_enc
#define h4b_dec trial_dec
#include "sort.c"

size_t study(Byte *x, unsigned n, Byte *dst, int arm, size_t *report, double *losses) {
    memset(result,0,sizeof result);
    memset(bytes,0,sizeof bytes);
    loss[0] = loss[1] = chosen[0] = chosen[1] = startup[0] = startup[1] = 0;
    decisions = 0;
    fixed = arm;
    size_t z = trial_enc(x,n,dst,n);
    result[10] = decisions;
    result[11] = bytes[0][0]+bytes[0][1]+bytes[0][2];
    result[12] = bytes[1][0]+bytes[1][1]+bytes[1][2];
    memcpy(report,result,sizeof result);
    memcpy(losses,chosen,sizeof chosen);
    return z;
}

unsigned sorted(const Byte *x, unsigned n, Byte *last) {
    Word *scratch = malloc(3*(n+1)*sizeof *scratch), primary;
    assert(scratch);
    column(x,n,scratch,last,&primary,n);
    free(scratch);
    return primary;
}

/* Price a segment after replaying exactly its prefix. The choice of
 * predictor never feeds back into the symbol history or count banks.
 * Each later run boundary sees the same prefix update path. */
unsigned segment(Byte *col, unsigned n, unsigned first, unsigned last,
                 Word *cost, Byte *dest) {
    Model *m = calloc(1,sizeof *m);
    Byte *buf = malloc(2*(n*64+4));
    assert(n <= 65537 && m && buf && first < last && last <= 256);
    unsigned pos = 0;
    size_t cap = n*64+4;
    Range a = {.hi=UINT32_MAX,.dst=buf,.limit=cap};
    Range b = {.hi=UINT32_MAX,.dst=buf+cap,.limit=cap};
    start(m,0);
    m->r[0] = a;
    for (unsigned i = 0; i < first; ++i) assert(run(m,col,&pos,n,1));
    start(m,2);
    m->r[0] = a;
    m->r[1] = b;
    for (unsigned i = first; i < last; ++i) {
        assert(pos < n && run(m,col,&pos,n,1));
        size_t u = m->r[0].pos, v = m->r[1].pos;
        cost[i] = (Word)(7 + (u < v ? u : v));
    }
    unsigned local = m->r[0].pos > m->r[1].pos;
    Range *r = m->r+local;
    for (unsigned j = 4; j--;) transfer(r,r->lo >> (8*j));
    assert(!r->bad && r->pos+3 == cost[last-1]);
    dest[0] = (Byte)(last-first);
    dest[1] = (Byte)((last-first)>>8);
    dest[2] = (Byte)local;
    memcpy(dest+3,r->dst,r->pos);
    free(buf);
    free(m);
    return cost[last-1];
}

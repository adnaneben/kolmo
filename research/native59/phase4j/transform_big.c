/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane R5): new file, not Codex code. "ttest big" for phase4j.
 *
 * Why: Codex's phase4b/transform_test.c run with an argument ("ttest big") checks five large ramps (16 MiB - 1 to
 * 128 MiB, 2 to 16 threads). After the correct inverse it also asserts a[rows[0]] == a[0]: a WHITE-BOX check of
 * P4B1's inverse work array (one 32-bit link per row, the primary slot holding a copy). phase4j's inverse no longer
 * keeps that layout: lane M (round 4) introduced compact links and the ruling-set walk, lane S the multi-start walk,
 * and the work array holds other data. The assertion has failed since lane M merged (built and run at claude/p4j-m,
 * p4j-r4g, p4j-s and p4j-sf: abort at the first ramp, (2^24 - 1, period 2, 2 threads); at p4j-a, p4j-r2 and p4j-r3
 * all five pass; lanes/R5.md). The decode itself was correct at every one of those builds: the assertion before it
 * (exact output) passed.
 *
 * This file keeps every BEHAVIOURAL check of Codex's large(): the forward transform's column and sampled rows
 * against the ramp's known order (no reference sorter), the inverse into a separate buffer, and the inverse IN
 * PLACE (src == out) on the same work array after a first inverse has left arbitrary data in it (which is what the
 * dropped assertion was protecting). Only the layout assertion is left out. Same five cases and thread counts as
 * Codex's main(), plus each one again at 1 thread (the one-thread multi-start walk, lane S) and at 4.
 * phase4b/transform_test.c is not edited (sealed folder).
 *   transform_big            all cases
 * Build: build.sh ttest (this file is built and run after Codex's exhaustive part). */
#include "transform.h"
#include "inverse.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Codex's large() (phase4b/transform_test.c), less the white-box line; comments there. */
static void large(int n,int period,int threads) {
    size_t sc=b4_inverse_scratch(n),fw=4*(size_t)(n+1);
    int32_t *a=malloc(sc>fw?sc:fw),rows[130];
    uint8_t *x=malloc(n),*u=malloc(n),*d=malloc(n);
    assert(a && x && u && d);
    int step=1<<20;
    for(int k=0;k<n;k++) x[k]=(uint8_t)(k%period);
    assert(!b4_forward(x,u,a,n,step,rows,threads));
    int rank=0,pos=1;
    assert(u[0]==x[n-1]);
    for(int c=0;c<period;c++) for(int p=c+period*((n-1-c)/period);p>=0;p-=period) {
        rank++;
        if(p) assert(u[pos++]==x[p-1]);
        if(!(p&(step-1))) assert(rows[p/step]==rank);
    }
    assert(rank==n && pos==n);
    assert(!b4_inverse(u,d,a,n,step,rows,threads) && !memcmp(x,d,n));
    /* Codex: assert(a[rows[0]]==a[0]); left out (layout of P4B1's work array, see the header) */
    assert(!b4_inverse(u,u,a,n,step,rows,threads) && !memcmp(x,u,n));
    printf("ramp%d,%d,%d,2,pass\n",period,n,threads);
    free(a); free(x); free(u); free(d);
}
int main(void) {
    puts("fixture,bytes,threads,checks,result");
    static const int cases[5][3]={{(1<<24)-1,2,2},{1<<24,7,4},{(1<<24)+1,3,8},{(1<<24)+1,1,10},{B4_MAX,256,16}};
    for(int i=0;i<5;i++) {
        large(cases[i][0],cases[i][1],cases[i][2]); /* Codex's thread count */
        large(cases[i][0],cases[i][1],1);
        large(cases[i][0],cases[i][1],4);
    }
    puts("transform_big: all pass");
    return 0;
}

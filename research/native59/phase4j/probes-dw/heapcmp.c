// SPDX-License-Identifier: Apache-2.0
/* CLAUDE 2026-12-25 (lane DW): the one-thread walk's heap bound, this tree against the base. Includes this tree's
 * inverse.c and the base's (p4j-r6fix b56dd3a4, written to OLD_INV by build: git show) with every external name
 * renamed, and compares b4_inverse_heap(n, 1) for EVERY n from 1 to B4_MAX, plus the actual allocation of the walk
 * (mw_size(n, count).bytes, count 1..64 at a sample of n). Also prints pjm_state_bytes() + sizeof(PjmLinks) and the
 * smallest m >= 1 that frame.c's j_fusable() memory test admits (held = 0), before and after: the fusion rule reads
 * b4_inverse_heap(m, 1), so a smaller heap figure could change which blocks fuse.
 *   cc ... heapcmp.c model/pjm.c (see probes-dw/build.sh heapcmp) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../inverse.c"
#include "../model/pjm.h"
size_t old_b4_inverse_heap(int n,int threads);
int main(void) {
    size_t worst_new_over=0,smallest_slack=SIZE_MAX;
    long over=0;
    int at=0;
    for(int n=1;n<=B4_MAX;n++) {
        size_t a=b4_inverse_heap(n,1),b=old_b4_inverse_heap(n,1);
        if(a>b) { over++; if(a-b>worst_new_over) { worst_new_over=a-b; at=n; } }
        else if(b-a<smallest_slack && n>=MW_MIN) smallest_slack=b-a;
    }
    printf("b4_inverse_heap(n,1), n = 1..%d: new above old at %ld sizes (worst +%zu at n=%d); smallest saving %zu\n",
           B4_MAX,over,worst_new_over,at,smallest_slack);
    long bad=0;
    for(int n=MW_MIN;n<=B4_MAX;n+=n/97+1)
        for(int c=1;c<=RULE_ROWS;c++) if(mw_size(n,c).bytes>b4_inverse_heap(n,1)) bad++;
    printf("mw_size(n,count).bytes above b4_inverse_heap(n,1): %ld cases\n",bad);
    size_t st=pjm_state_bytes()+sizeof(PjmLinks);
    int mn=-1,mo=-1;
    for(int m=1;m<=B4_MAX && (mn<0 || mo<0);m++) {
        if(mn<0 && st<=(size_t)m+b4_inverse_heap(m,1)) mn=m;
        if(mo<0 && st<=(size_t)m+old_b4_inverse_heap(m,1)) mo=m;
    }
    printf("pjm_state_bytes + sizeof(PjmLinks) = %zu; smallest fusable m: new %d, old %d\n",st,mn,mo);
    for(int n=1<<21;n<=B4_MAX;n*=2)
        printf("n=%d heap new %zu old %zu (%+ld)\n",n,b4_inverse_heap(n,1),old_b4_inverse_heap(n,1),
               (long)b4_inverse_heap(n,1)-(long)old_b4_inverse_heap(n,1));
    /* CLAUDE 2026-12-25 (lane DW): two or more threads must be unchanged (the ruling-set walk is not touched) */
    long tdiff=0,tcases=0;
    for(int t=2;t<=MAX_TEAM+1;t++)
        for(int n=1;n<=B4_MAX;n+=n/251+1) { tcases++; if(b4_inverse_heap(n,t)!=old_b4_inverse_heap(n,t)) tdiff++; }
    printf("b4_inverse_heap(n,T), T = 2..%d: %ld cases, %ld differ\n",MAX_TEAM+1,tcases,tdiff);
    return 0;
}

/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane R6FIX): new file, a probe, not codec code. Runs the copy prefilter's first step with the ring
 * (copy.h) and H helper threads on one file (first min(size, 64 MiB) bytes, frame.c's check and cap) and prints the
 * ring's event counts (copy.h P4J_RING_COUNT): chunks filled, chunks marked without filling, sleeps, broadcasts, lazy
 * flips, waits ended in the spin.
 *   cc -O2 -std=c11 -DP4J_RING_COUNT -I. -I../../src probes-r6fix/ringcount.c -lpthread -o ringcount
 *   ringcount FILE H */
#include "copy.h"
#include <stdio.h>
static void *helper(void *g) { pre_ring_help((PreRing *)g); return NULL; }
int main(int argc,char **argv) {
    if(argc<3) return 2;
    FILE *fp=fopen(argv[1],"rb"); if(!fp) return 2;
    size_t cap=(size_t)64<<20;
    uint8_t *x=malloc(cap+64),*z=malloc(cap+64);
    unsigned n=(unsigned)fread(x,1,cap,fp); fclose(fp);
    uint32_t *dict=calloc(DICT,4),*e=malloc((size_t)PRE_CHUNKS*PRE_CHUNK*4);
    ReduceAt at={.check=n>=(1u<<18)?n/8:UINT32_MAX};
    PreRing g; pre_ring_init(&g,x,n,e);
    pthread_t th[8]; int H=atoi(argv[2]),nh=0;
    for(int h=0;h<H && h<8;h++) if(!pthread_create(&th[nh],NULL,helper,&g)) nh++;
    int r=reduce_step_ring(&at,x,n,z,dict,n*7/8-4,UINT32_MAX,&g);
    pre_ring_stop(&g);
    for(int h=0;h<nh;h++) pthread_join(th[h],NULL);
    pre_ring_free(&g);
#ifdef P4J_RING_COUNT
    printf("ret %d used %u chunks %u | fills %lu skips %lu sleeps %lu bcast %lu flips %lu spinok %lu entered ready %lu not %lu\n",r,at.used,
           n/PRE_CHUNK,pre_ring_count[0],pre_ring_count[1],pre_ring_count[2],pre_ring_count[3],pre_ring_count[6],
           pre_ring_count[7],pre_ring_count[4],pre_ring_count[5]);
#endif
    return 0;
}

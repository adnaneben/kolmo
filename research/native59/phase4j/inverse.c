/* CLAUDE 2026-12-17: copied from research/native59/phase4b/inverse.c at commit e998066d
 * (Codex, Phase 4B, P4B1) into phase4j, Claude's performance work on P4B1.
 * Unchanged unless a CLAUDE 2026-12-17 comment below says otherwise. */
/* SPDX-License-Identifier: Apache-2.0
 * Build LF in dense stripes. Each row can carry its byte and the low
 * 24 bits of the rank. Recover high bits from disjoint symbol ranges. */
#include "transform.h"
#include "algo/par.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* CLAUDE 2026-12-17 (lane C): LANES=4 (Codex's group size) replaced by MAX_LANES=16, the most chains one task
 * walks in lockstep (chains() below). */
enum { MOD=1<<24, MAX_TEAM=16, MAX_LANES=16 };
typedef struct {
    const uint8_t *src;
    const int32_t *rows;
    uint8_t *out;
    uint32_t *map;
    int n,step,count,tiles,wide,tasks; /* CLAUDE 2026-12-17 (lane C): tasks = number of chain groups */
    uint32_t starts[256],bins[MAX_TEAM][256];
    int bad[MAX_TEAM];
} Jobs;

static void histogram(void *ctx,int id,int worker) {
    (void)worker;
    Jobs *j=ctx;
    int lo=(int)((int64_t)j->n*id/j->tiles);
    int hi=(int)((int64_t)j->n*(id+1)/j->tiles);
    uint32_t *h=j->bins[id];
    for(int i=lo;i<hi;i++) h[j->src[i]]++;
}
static void links(void *ctx,int id,int worker) {
    (void)worker;
    Jobs *j=ctx;
    int lo=(int)((int64_t)j->n*id/j->tiles);
    int hi=(int)((int64_t)j->n*(id+1)/j->tiles);
    uint32_t *h=j->bins[id];
    for(int i=lo;i<hi;i++) {
        uint32_t c=j->src[i], rank=h[c]++;
        j->map[i+(i>=j->rows[0])]=j->wide?rank+1:(rank<<8)|c;
    }
}
static inline uint32_t visit(const Jobs *j,uint32_t row,uint8_t *out,int mode) {
    uint32_t v=j->map[row],c=(uint8_t)v;
    if(mode==2) {
        *out=j->src[row-(row>=(uint32_t)j->rows[0])];
        return v;
    }
    *out=(uint8_t)c;
    if(!mode) return (v>>8)+1;
    uint32_t first=j->starts[c];
    return first+(((v>>8)-first)&(MOD-1))+1;
}
/* CLAUDE 2026-12-17 (lane C): the chain walk is rewritten so that all sampled rows are walked interleaved, also
 * with one thread. Codex's group() took LANES=4 chains per task and only interleaved a task that had exactly
 * four; the P4B1 frame passed one row per block, so every block was one dependent chain (one cache miss after
 * another: 44-75 cycles per byte at 4 MiB and 250-290 at 32 MiB in the p4b probe, understand/p4b.md 3.8).
 * Lane C's P4J1 frame stores R = 8 or 16 rows per block (frame.c, FORMAT.md); chains() walks up to MAX_LANES = 16
 * chains of one task in lockstep, so 8 or 16 independent loads are in flight. Published background: the inverse
 * BWT is a chain of dependent random accesses, and starting several chains at sampled positions to overlap their
 * cache misses is the standard remedy (Karkkainen, Kempa and Puglisi, "Slashing the time for BWT inversion",
 * DCC 2012, "multi-start" inversion; native-perf-20261217/understand/LITERATURE-PERF.md section 4).
 *
 * Tasks: chains are split into contiguous groups of at most MAX_LANES; with T threads there are at least T tasks
 * when there are at least T chains, so threads still share a block. The output does not depend on the split:
 * every chain writes its own disjoint range out[k*step .. end_k), and the check at the end of each chain
 * (row == rows[k]) is the same as Codex's.
 *
 * Unequal chains (the last chain of a block is shorter when step does not divide n; Codex's frame passed a step
 * larger than n): the lanes are walked in rounds; each round advances every live lane by the shortest remaining
 * length, then retires the finished lanes (checking their rows) and continues with the rest. With P4J1's
 * step = ceil(n/R) the last chain is at most R-1 bytes shorter, so practically all bytes go through the full
 * round. run_lanes() is always inlined with a literal lane count (16, 8, 4) so the inner loop is unrolled. */
#define INV_INLINE static inline __attribute__((always_inline))
INV_INLINE void run_lanes(const Jobs *j,uint32_t *row,uint8_t **ptr,const int lanes,size_t common,const int mode) {
    for(size_t t=0;t<common;t++)
        for(int i=0;i<lanes;i++) row[i]=visit(j,row[i],--ptr[i],mode);
}
INV_INLINE void chains(Jobs *j,int first,int last,int worker,const int mode) {
    uint32_t row[MAX_LANES];
    uint8_t *ptr[MAX_LANES],*lo[MAX_LANES];
    int id[MAX_LANES],lanes=0;
    for(int k=first;k<last;k++) {
        size_t end=k+1==j->count?(size_t)j->n:(size_t)(k+1)*(size_t)j->step;
        row[lanes]=k+1==j->count?0u:(uint32_t)j->rows[k+1];
        ptr[lanes]=j->out+end;
        lo[lanes]=j->out+(size_t)k*(size_t)j->step;
        id[lanes++]=k;
    }
    while(lanes) {
        size_t common=SIZE_MAX;
        for(int i=0;i<lanes;i++) if((size_t)(ptr[i]-lo[i])<common) common=(size_t)(ptr[i]-lo[i]);
        switch(lanes) {
            case 16: run_lanes(j,row,ptr,16,common,mode); break;
            case 8: run_lanes(j,row,ptr,8,common,mode); break;
            case 4: run_lanes(j,row,ptr,4,common,mode); break;
            default:
                for(size_t t=0;t<common;t++)
                    for(int i=0;i<lanes;i++) row[i]=visit(j,row[i],--ptr[i],mode);
        }
        int keep=0;
        for(int i=0;i<lanes;i++) {
            if(ptr[i]==lo[i]) {
                if(row[i]!=(uint32_t)j->rows[id[i]]) j->bad[worker]=1;
                continue;
            }
            row[keep]=row[i]; ptr[keep]=ptr[i]; lo[keep]=lo[i]; id[keep]=id[i]; keep++;
        }
        lanes=keep;
    }
}
static void walk(void *ctx,int id,int worker) {
    Jobs *j=ctx;
    /* chains of task id: a contiguous share of 0..count-1, at most MAX_LANES of them (see b4_inverse) */
    int first=(int)((int64_t)j->count*id/j->tasks),last=(int)((int64_t)j->count*(id+1)/j->tasks);
    if(j->wide) chains(j,first,last,worker,2);
    else if(j->n>MOD) chains(j,first,last,worker,1);
    else chains(j,first,last,worker,0);
}
int b4_inverse(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads) {
    /* CLAUDE 2026-12-17 (lane C): any step >= 1 (Codex: step == n or a power of two >= 2). P4J1 passes
     * step = ceil(n/R); the rows are at text positions k*step, k = 0..count-1, as before. */
    if(!src || !out || !a || !rows || n<0 || n>B4_MAX || step<1) return -1;
    if(!n) return rows[0]?-1:0;
    int count=1+(n-1)/step;
    for(int i=0;i<count;i++) if(rows[i]<1 || rows[i]>n) return -1;
    threads=threads<1?1:threads>MAX_TEAM?MAX_TEAM:threads;
    if(n<65536) threads=1;
    Jobs j={.src=src,.out=out,.map=(uint32_t *)a,.rows=rows,.n=n,
            .step=step,.count=count,.tiles=threads};
    kolmo_par_for(threads,j.tiles,histogram,&j);
    uint32_t base=0;
    for(int c=0;c<256;c++) {
        j.starts[c]=base;
        for(int id=0;id<j.tiles;id++) {
            uint32_t x=j.bins[id][c];
            j.bins[id][c]=base;
            base+=x;
        }
        if(base-j.starts[c]>MOD) j.wide=1;
    }
    /* Even for inconsistent in-range samples, the hole maps to a valid
     * rank. Never read uninitialised scratch during the bounded walk. */
    kolmo_par_for(threads,j.tiles,links,&j);
    j.map[rows[0]]=j.map[0];
    uint8_t *copy=NULL;
    if(j.wide && src==out) {
        copy=malloc((size_t)n);
        if(!copy) return -2;
        j.src=memcpy(copy,src,(size_t)n);
    }
    /* CLAUDE 2026-12-17 (lane C): one task per thread when there are enough chains, never more than MAX_LANES
     * chains in a task (Codex: one task per LANES=4 chains). With one thread and R <= 16 rows, one task walks
     * all R chains interleaved. */
    j.tasks=threads<count?threads:count;
    if(j.tasks<(count+MAX_LANES-1)/MAX_LANES) j.tasks=(count+MAX_LANES-1)/MAX_LANES;
    kolmo_par_for(threads,j.tasks,walk,&j);
    free(copy);
    for(int i=0;i<threads;i++) if(j.bad[i]) return -1;
    return 0;
}

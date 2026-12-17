/* CLAUDE 2026-12-17: copied from research/native59/phase4b/inverse.c at commit e998066d
 * (Codex, Phase 4B, P4B1) into phase4j, Claude's performance work on P4B1.
 * Unchanged unless a CLAUDE 2026-12-17 comment below says otherwise. */
/* SPDX-License-Identifier: Apache-2.0
 * Build LF in dense stripes. Each row can carry its byte and the low
 * 24 bits of the rank. Recover high bits from disjoint symbol ranges. */
#include "transform.h"
#include "algo/par.h"
#include <stdlib.h>
#include <string.h>
enum { MOD=1<<24, MAX_TEAM=16, LANES=4 };
typedef struct {
    const uint8_t *src;
    const int32_t *rows;
    uint8_t *out;
    uint32_t *map;
    int n,step,count,tiles,wide;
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
static inline void group(Jobs *j,int task,int worker,int mode) {
    int start=task*LANES, lanes=j->count-start;
    if(lanes>LANES) lanes=LANES;
    uint32_t row[LANES];
    uint8_t *ptr[LANES];
    int common=j->step;
    for(int i=0;i<lanes;i++) {
        int k=start+i;
        int end=k+1==j->count?j->n:(k+1)*j->step;
        row[i]=k+1==j->count?0u:(uint32_t)j->rows[k+1];
        ptr[i]=j->out+end;
        common=end-k*j->step;
    }
    if(lanes==LANES) {
        for(int t=0;t<common;t++) {
            for(int i=0;i<LANES;i++) row[i]=visit(j,row[i],--ptr[i],mode);
        }
    }
    for(int i=0;i<lanes;i++) {
        int k=start+i;
        uint8_t *lo=j->out+k*j->step;
        while(ptr[i]>lo) row[i]=visit(j,row[i],--ptr[i],mode);
        if(row[i]!=(uint32_t)j->rows[k]) j->bad[worker]=1;
    }
}
static void walk(void *ctx,int id,int worker) {
    Jobs *j=ctx;
    if(j->wide) group(j,id,worker,2);
    else if(j->n>MOD) group(j,id,worker,1);
    else group(j,id,worker,0);
}
int b4_inverse(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads) {
    if(!src || !out || !a || !rows || n<0 || n>B4_MAX ||
        (step!=n && (step<2 || (step&(step-1))))) return -1;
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
    kolmo_par_for(threads,(count+LANES-1)/LANES,walk,&j);
    free(copy);
    for(int i=0;i<threads;i++) if(j.bad[i]) return -1;
    return 0;
}

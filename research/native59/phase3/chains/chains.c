/* SPDX-License-Identifier: Apache-2.0
 * Sampled parallel variant of Kolmo's native compact inverse. */
#include "chains.h"
#include <string.h>

enum { LIMIT=1u<<27, ROWS=256, LANES=16 };
uint32_t p3_row_step(uint32_t n) {
    if (n>LIMIT) return 0;
    uint32_t step=4096;
    while (n>64*step) step*=2;
    return step;
}
size_t p3_row_count(uint32_t n,uint32_t step) {
    if (n>LIMIT || !step || step>LIMIT || (step & (step-1))) return SIZE_MAX;
    size_t count=(n+step-1)/step;
    return count<=ROWS?count:SIZE_MAX;
}
int p3_rows(const uint32_t *sa,uint32_t n,uint32_t step,uint32_t *rows,size_t count) {
    if (count>ROWS || count!=p3_row_count(n,step)) return -1;
    if (!n) return 0;
    if (!sa || !rows) return -1;
    /* SA is trusted sorted input. A power-of-two mask avoids dividing in
     * the hot loop. Only sampled suffixes need an inverse rank. */
    memset(rows,0,count*sizeof *rows);
    for (uint32_t i=0;i<n;i++) {
        uint32_t x=sa[i];
        if (x>=n) return -1;
        if (!(x&(step-1))) {
            if (rows[x/step]) return -1;
            rows[x/step]=i+1;
        }
    }
    for (size_t j=0;j<count;j++) if (!rows[j]) return -1;
    return 0;
}

size_t p3_chain_bytes(uint32_t n,int workers) {
    if (n>LIMIT || workers<1) return SIZE_MAX;
    if (!n) return 0;
    size_t lanes=workers>LANES?LANES:workers;
    return sizeof(uint32_t)*(n+256*(1+lanes));
}

typedef struct {
    const uint8_t *column;
    uint8_t *output;
    const uint32_t *rows;
    uint32_t *ends,*cursor,*link;
    uint32_t n,step,count;
    unsigned failed[LANES];
} map;

/* table[row-1] carries compact L position and symbol. Above 16 MiB,
 * a five-bit symbol prefix plus three comparisons with cumulative
 * counts reconstructs the byte. Upper bounds can coincide. */
static inline uint32_t advance(const map *m,uint32_t row,uint8_t *dst,int wide) {
    uint32_t entry=m->link[row-1];
    uint32_t c=entry&255u;
    if (wide) {
        c=(entry&31u)<<3;
        c+=4*(row>m->ends[c+3]);
        c+=2*(row>m->ends[c+1]);
        c+=row>m->ends[c];
    }
    *dst=(uint8_t)c;
    uint32_t pos=entry>>(wide?5:8);
    return pos+(pos>=m->rows[0]);
}

/* Interleave four independent full chains to expose memory parallelism
 * even with one worker. Unpaired chains include the final partial one. */
static int follow(const map *m,uint32_t id,uint32_t lanes,int wide) {
    uint32_t k=id,step=m->step;
    for (;k+3*lanes<m->n/step;k+=4*lanes) {
        uint32_t a=k,b=k+lanes,c=b+lanes,d=c+lanes;
        uint32_t x=m->rows[a],y=m->rows[b],z=m->rows[c],w=m->rows[d];
        for (uint32_t i=0;i<step;i++) {
            if (!x || !y || !z || !w) return -1;
            x=advance(m,x,m->output+a*step+i,wide);
            y=advance(m,y,m->output+b*step+i,wide);
            z=advance(m,z,m->output+c*step+i,wide);
            w=advance(m,w,m->output+d*step+i,wide);
        }
        if (x!=m->rows[a+1] || y!=m->rows[b+1] || z!=m->rows[c+1] ||
            w!=(d+1<m->count?m->rows[d+1]:0)) return -1;
    }
    for (;k<m->count;k+=lanes) {
        uint32_t row=m->rows[k],i=k*step,stop=i+step;
        if (stop>m->n) stop=m->n;
        for (;i<stop;i++) {
            if (!row) return -1;
            row=advance(m,row,m->output+i,wide);
        }
        if (row!=(k+1<m->count?m->rows[k+1]:0)) return -1;
    }
    return 0;
}

static void build_and_follow(void *context,int id,int lanes,kolmo_team *team) {
    map *m=context;
    uint32_t lo=(uint32_t)((uint64_t)m->n*id/lanes);
    uint32_t hi=(uint32_t)((uint64_t)m->n*(id+1)/lanes);
    uint32_t *cur=m->cursor+256*id;
    memset(cur,0,256*sizeof *cur);
    for (uint32_t i=lo;i<hi;i++) cur[m->column[i]]++;
    kolmo_team_barrier(team);
    if (!id) {
        /* Exclusive starts in (symbol, worker) order preserve stability. */
        uint32_t sum=0;
        for (unsigned c=0;c<256;c++) {
            for (int t=0;t<lanes;t++) {
                uint32_t *slot=m->cursor+256*t+c;
                uint32_t freq=*slot;
                *slot=sum;
                sum+=freq;
            }
            m->ends[c]=sum;
        }
    }
    kolmo_team_barrier(team);
    int wide=m->n>(1u<<24);
#ifdef P3_CHAINS_FORCE_WIDE
    wide=1;
#endif
    for (uint32_t i=lo;i<hi;i++) {
        unsigned c=m->column[i];
        m->link[cur[c]++]=wide?(i<<5)|(c>>3):(i<<8)|c;
    }
    kolmo_team_barrier(team);  /* all column reads complete before any output */
    m->failed[id]=wide?follow(m,id,lanes,1)!=0:follow(m,id,lanes,0)!=0;
}

int p3_chain_inverse(kolmo_crew *crew,int workers,const uint8_t *column,
                     uint32_t n,uint32_t step,const uint32_t *rows,size_t count,
                     uint8_t *output,void *work,size_t bytes) {
    size_t need=p3_chain_bytes(n,workers);
    if (need==SIZE_MAX || bytes<need || count>ROWS ||
        count!=p3_row_count(n,step)) return -1;
    if (!n) return 0;
    if (!column || !output || !work || !rows || ((uintptr_t)work&7)) return -1;
    for (size_t j=0;j<count;j++) if (!rows[j] || rows[j]>n) return -1;
    if (workers>LANES) workers=LANES;
    if (workers>(int)count) workers=(int)count;
    uint32_t *block=work;
    map m={.column=column,.output=output,.rows=rows,.ends=block,
           .cursor=block+256,.link=block+256*(1+workers),
           .n=n,.step=step,.count=(uint32_t)count};
    kolmo_crew_run(crew,workers,build_and_follow,&m);
    for (int i=0;i<workers;i++) if (m.failed[i]) return -1;
    return 0;
}

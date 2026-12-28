/* CLAUDE 2026-12-25 (lane DW): PROBE COPY, not codec code. Lanes S / SF's one-thread multi-start walk (inverse.c
 * mw_size() .. mask_walk()) copied with every name renamed (mw_ -> dw_, MWalk -> DWalk, MW_LANES -> DW_LANES, MW_C ->
 * DW_C), so that one probe binary holds the base walk and this variant side by side (dwbench.c). The only change of
 * the variant is in the full-width round: after a lane's step computes its next row r, dw_pf() issues a software
 * prefetch of r's link entry, which the lane loads one round (DW_LANES lane steps) later: group / software-pipelined
 * prefetching (Chen, Ailamaki, Gibbons and Mowry, "Improving hash join performance through prefetching", ACM TODS
 * 2007; Kocberber, Falsafi and Grot, "Asynchronous memory access chaining", VLDB 2015), applied to the multi-start
 * inversion (Karkkainen, Kempa and Puglisi, DCC 2012) with ruling-set starts (Reid-Miller, SPAA 1994). Knobs:
 *   DW_LANES  lanes in lockstep (base: 32)       DW_C   chunk bytes (base: MW_C = 16 KiB + 128)
 *   DW_PFK    0 none, 1 the next row's entry      DW_LOC __builtin_prefetch locality (3: keep in L1, 0: streaming)
 *   DW_UNROLL3 1: unroll the compact-link round too */
#ifndef DW_LANES
#define DW_LANES 64
#endif
#ifndef DW_C
#define DW_C MW_C
#endif
#ifndef DW_PFK
#define DW_PFK 1
#endif
#ifndef DW_LOC
#define DW_LOC 3
#endif
#ifndef DW_OFF
#define DW_OFF MW_OFF
#endif
#ifndef DW_SMAX
#define DW_SMAX MW_SMAX
#endif
#ifndef DW_ST
#define DW_ST 32 /* mw_steal(): rooms of at least DW_C / DW_ST bytes */
#endif
#ifndef DW_UNROLL3
#define DW_UNROLL3 0
#endif
INV_INLINE void dw_pf(const uint32_t *map,const uint8_t *pk,uint32_t r,const int mode) {
#if DW_PFK==1
    if(mode==3) __builtin_prefetch(pk+(size_t)r*3,0,DW_LOC);
    else if(mode!=2) __builtin_prefetch(map+r,0,DW_LOC);
#else
    (void)map; (void)pk; (void)r; (void)mode;
#endif
}
typedef struct { uint32_t at,sub,t0,len; } DFrag;
typedef struct { int s,np,nv,nsub,maxfrag; size_t nco,nchunk,bytes; } DSize;
static DSize dw_size(int n,int count) {
    DSize z;
    int b=0;
    while(b<30 && ((uint32_t)n>>(b+1))) b++; /* floor(log2 n) */
    z.s=b-DW_OFF<MW_SMIN?MW_SMIN:b-DW_OFF>DW_SMAX?DW_SMAX:b-DW_OFF;
    z.np=(int)((uint32_t)n>>z.s)+2;          /* slot m < np-1: the ruler in rows m << s .. (m+1) << s; np-1: row 0 */
    z.nv=count-1;                             /* one check walk per sampled row rows[1..count-1] */
    z.nsub=z.np+z.nv;
    z.nco=((size_t)n+DW_C-1)/DW_C;
    /* CLAUDE 2026-12-23 (lane SF): the output buffer's chunks, then a pool of DW_LANES + 2 (was + nv more); the
     * ruler pieces of a valid frame never need more than DW_LANES of it (dw_mask_walk(), "Pool") */
    z.nchunk=z.nco+DW_LANES+2;
    /* CLAUDE 2026-12-23 (lane SF): was nchunk + nsub + 1. A fragment ends at a piece's end (np) or where its room is
     * full: a chunk (nchunk) or a room from dw_steal() (only once the output buffer's chunks are all taken: less than
     * DW_LANES chunks' room is then free in the lanes' rooms, plus the pool's DW_LANES + 2, and every room it hands
     * out is a disjoint part of that, at least DW_C / 32: at most 32 (2 DW_LANES + 2) of them). Too few would only
     * send the block to the chains (dw_frag() sets abort). */
    z.maxfrag=(int)z.nchunk+z.np+1+DW_ST*(2*DW_LANES+2);
    /* CLAUDE 2026-12-23 (lane SF): + DW_C for the check walks' sink */
    z.bytes=(z.nchunk-z.nco+1)*DW_C+(size_t)z.nsub*3*sizeof(uint32_t)+(size_t)z.np*sizeof(uint32_t)+
            (size_t)z.maxfrag*sizeof(DFrag)+64;
    return z;
}
typedef struct {
    int s,np,nv,nsub,nfrag,maxfrag,next,abort;
    int rul,done,nleft;                 /* CLAUDE 2026-12-23 (lane SF) */
    uint32_t mask,prim;
    uint32_t step;                      /* CLAUDE 2026-12-23 (lane SF) */
    uint32_t *start,*end,*len,*pos;
    DFrag *frag;
    uint8_t *pool,*out;
    uint8_t *sink;                      /* CLAUDE 2026-12-23 (lane SF) */
    size_t n,nco,nchunk,chunk;
    uint32_t lrow[DW_LANES],llen[DW_LANES]; /* CLAUDE 2026-12-23 (lane SF) */
    int lsid[DW_LANES];                 /* CLAUDE 2026-12-23 (lane SF) */
    /* CLAUDE 2026-12-23 (lane SF): the free rooms retired ruler lanes left (dw_steal()) */
    uint8_t *flo[DW_LANES],*fhi[DW_LANES];
    int nfree;                          /* CLAUDE 2026-12-23 (lane SF) */
} DWalk;
/* CLAUDE 2026-12-19 (lane S): dw_chunk(): the next chunk (the output buffer's, then the pool's) for a ruler piece */
static int dw_chunk(DWalk *W,uint8_t **lo,uint8_t **hi) {
    size_t q=W->chunk++;
    if(q>=W->nchunk) { W->abort=1; return 0; }
    if(q<W->nco) { *lo=W->out+q*DW_C; *hi=q+1==W->nco?W->out+W->n:*lo+DW_C; }
    else { *lo=W->pool+(q-W->nco)*DW_C; *hi=*lo+DW_C; }
    return 1;
}
/* CLAUDE 2026-12-19 (lane S): dw_frag(): a ruler piece's bytes in one chunk (placed after the ranking) */
static void dw_frag(DWalk *W,uint8_t *lo,int sub,uint32_t t0,uint32_t len) {
    if(!len) return;
    if(W->nfrag>=W->maxfrag) { W->abort=1; return; }
    /* CLAUDE 2026-12-23 (lane SF): an offset (DFrag.at), was the pointer lo */
    uint32_t at=lo>=W->out && lo<W->out+W->n?(uint32_t)(lo-W->out):(uint32_t)(W->n+(size_t)(lo-W->pool));
    W->frag[W->nfrag++]=(DFrag){at,(uint32_t)sub,t0,len};
}
/* CLAUDE 2026-12-23 (lane SF): dw_steal(): room for a ruler lane whose chunk is full once the output buffer's chunks
 * are all taken: the free room [lo, ptr) a retired ruler lane left (whole), else the lower half of the largest free
 * room [lo, ptr) another ruler lane holds (that lane fills its room downwards from ptr, so it keeps the upper half),
 * if that half is at least DW_C / 32 bytes; 0 if neither is there. Why: without it, the lanes' partly filled chunks
 * near the end of the walk sent about 20 lanes to the pool (20 chunks of 16 KiB + 128 freshly touched, about 0.3 MiB
 * of decode memory on tar__canterbury, lanes/SF.md), while the output buffer still had that much room in other or
 * retired lanes' chunks. Lanes [0, keep) are the ones already kept in this round of dw_run()'s bookkeeping, lanes
 * [from, lanes) the ones not yet looked at; the sink (check walks) is never used. Each lane still holds at most one
 * partly filled room, and a retired lane's room is either left as it was or held by one lane, so the pool bound
 * ("Pool" above) is unchanged. */
static int dw_steal(DWalk *W,uint8_t **lo,uint8_t *const *ptr,int keep,int from,int lanes,uint8_t **nlo,uint8_t **nhi) {
    if(W->nfree) { W->nfree--; *nlo=W->flo[W->nfree]; *nhi=W->fhi[W->nfree]; return 1; }
    int best=-1;
    size_t most=0;
    for(int v=0;v<lanes;v++) {
        if(v==keep) v=from;
        if(v>=lanes) break;
        if(lo[v]!=W->sink && (size_t)(ptr[v]-lo[v])>most) { most=(size_t)(ptr[v]-lo[v]); best=v; }
    }
    if(best<0 || most/2<DW_C/DW_ST) return 0;
    *nlo=lo[best]; *nhi=lo[best]+most/2;
    lo[best]+=most/2;
    return 1;
}
/* CLAUDE 2026-12-19 (lane S): dw_next(): the next piece to walk: the check walks first (short), then the rulers; -1
 * when none is left. CLAUDE 2026-12-23 (lane SF): this order is what keeps a lane from leaving a ruler chunk for a
 * check walk (the pool's bound, "Pool" above); `done` is set once none is left. */
static int dw_next(DWalk *W) {
    while(W->next<W->nsub) {
        int q=W->next++,id=q<W->nv?W->np+q:q-W->nv;
        if(W->start[id]!=UINT32_MAX) return id;
    }
    W->done=1; /* CLAUDE 2026-12-23 (lane SF) */
    return -1;
}
/* CLAUDE 2026-12-19 (lane S): dw_stop(): is r a ruler or the primary row (r = primary mod 2^s)? */
INV_INLINE uint32_t dw_stop(const DWalk *W,uint32_t r) { return (uint32_t)(((r^W->prim)&W->mask)==0); }
/* CLAUDE 2026-12-23 (lane SF): the most steps a valid check walk of piece v (from rows[v - np + 1]) can take */
static inline uint64_t dw_cap(const DWalk *W,int v) { return (uint64_t)(uint32_t)(v-W->np+1)*W->step; }
/* CLAUDE 2026-12-19 (lane S): visit() with the table addresses in locals. In visit() every byte store through `out`
 * may alias the Jobs record (a char store), so the compiler reloaded j->pk, j->chk or j->map at every step: two loads
 * more per step in the hot loop below, whose speed depends on how many steps fit in the core's window. Same values. */
INV_INLINE uint32_t dw_visit(const Jobs *j,const uint32_t *map,const uint8_t *pk,const uint32_t *chk,
                             const uint32_t *starts,uint32_t row,uint8_t *out,const int mode) {
    if(mode==3) {
        uint32_t e=inv_entry(pk,row);
        *out=(uint8_t)e;
        return chk[(row>>INV_K)<<8|(e&255)]+(e>>8);
    }
    if(mode==2) return visit(j,row,out,2);
    uint32_t v=map[row],c=(uint8_t)v;
    *out=(uint8_t)c;
    if(!mode) return (v>>8)+1;
    if(mode==4) return starts[c]+(v>>8)+1; /* CLAUDE 2026-12-24 (lane D1): links without the starts (Jobs.lf) */
    uint32_t first=starts[c];
    return first+(((v>>8)-first)&(MOD-1))+1;
}
INV_INLINE void dw_run(Jobs *j,DWalk *W,const int mode) {
    uint32_t row[DW_LANES],t0[DW_LANES];
    uint8_t *ptr[DW_LANES],*lo[DW_LANES],*ph[DW_LANES];
    int sid[DW_LANES],lanes=0;
    /* CLAUDE 2026-12-23 (lane SF): a check walk writes into the sink [sink, sh) and takes no chunk; rul counts the
     * lanes on a ruler piece */
    uint8_t *const sh=W->sink+DW_C;
    while(lanes<DW_LANES) {
        int s=dw_next(W);
        if(s<0) break;
        if(s>=W->np) { lo[lanes]=W->sink; ptr[lanes]=ph[lanes]=sh; } /* CLAUDE 2026-12-23 (lane SF): a check walk */
        else {
            uint8_t *hi;
            if(!dw_chunk(W,&lo[lanes],&hi)) return;
            ptr[lanes]=ph[lanes]=hi;
            W->rul++;
        }
        row[lanes]=W->start[s]; sid[lanes]=s; t0[lanes]=0;
        lanes++;
    }
    /* CLAUDE 2026-12-23 (lane SF): and until every ruler piece is walked (was: until every piece is); check walks
     * still running then are left to dw_finish() */
    while(lanes && !W->abort && (W->rul || !W->done)) {
        size_t common=SIZE_MAX,t=0;
        for(int i=0;i<lanes;i++) if((size_t)(ptr[i]-lo[i])<common) common=(size_t)(ptr[i]-lo[i]);
        if(lanes==DW_LANES) {
            /* CLAUDE 2026-12-19 (lane S): the full-width rounds, unrolled, with the tables and the stop test's two
             * values in locals; lane i writes at ptr[i] - 1 - t and ptr[] moves once after the rounds (was --ptr[i]
             * per step: a load and a store more per step) */
            const uint32_t *map=j->map,*chk=j->chk,*starts=j->starts;
            const uint8_t *pk=j->pk;
            const uint32_t prim=W->prim,mask=W->mask;
            /* unrolled for the 32-bit links; not for compact links (mode 3), where the unrolled loop measured about
             * 4% slower than the rolled one (inv_bench, webster 41 MB; lanes/S.md) */
#define DW_ROUND(UNROLL) \
            while(t<common) { \
                uint32_t hit=0; \
                const size_t t1=t+1; \
                UNROLL \
                for(int i=0;i<DW_LANES;i++) { \
                    const uint32_t r=dw_visit(j,map,pk,chk,starts,row[i],ptr[i]-t1,mode); \
                    row[i]=r; \
                    dw_pf(map,pk,r,mode); \
                    hit=(r^prim)&mask?hit:1u; \
                } \
                t=t1; \
                if(hit) break; \
            }
#if defined(__clang__) && DW_UNROLL3
            if(mode==3) { DW_ROUND(_Pragma("clang loop unroll(full)")) }
            else { DW_ROUND(_Pragma("clang loop unroll(full)")) }
#elif defined(__clang__)
            if(mode==3) { DW_ROUND(_Pragma("clang loop unroll(disable)")) }
            else { DW_ROUND(_Pragma("clang loop unroll(full)")) }
#else
            DW_ROUND()
#endif
#undef DW_ROUND
            for(int i=0;i<DW_LANES;i++) ptr[i]-=t;
        } else {
            while(t<common) {
                uint32_t hit=0;
                for(int i=0;i<lanes;i++) { row[i]=visit(j,row[i],--ptr[i],mode); hit|=dw_stop(W,row[i]); }
                t++;
                if(hit) break;
            }
        }
        int keep=0;
        for(int i=0;i<lanes;i++) {
            int live=1,chk=sid[i]>=W->np; /* CLAUDE 2026-12-23 (lane SF): chk: a check walk (in the sink) */
            if(dw_stop(W,row[i])) { /* the piece ends at a ruler or at the primary row */
                uint32_t len=(uint32_t)(ph[i]-ptr[i]);
                if(!chk) dw_frag(W,ptr[i],sid[i],t0[i],len); /* CLAUDE 2026-12-23 (lane SF): ruler pieces only */
                W->end[sid[i]]=row[i]; W->len[sid[i]]=t0[i]+len;
                int s=dw_next(W);
                if(s<0) {
                    live=0; W->rul-=!chk;
                    /* CLAUDE 2026-12-23 (lane SF): a retired ruler lane's free room, for dw_steal() */
                    if(!chk && (size_t)(ptr[i]-lo[i])>=DW_C/DW_ST && W->nfree<DW_LANES) {
                        W->flo[W->nfree]=lo[i]; W->fhi[W->nfree]=ptr[i]; W->nfree++;
                    }
                }
                else {
                    row[i]=W->start[s]; sid[i]=s; t0[i]=0;
                    /* CLAUDE 2026-12-23 (lane SF): a check walk goes on in the sink. A lane that leaves a check walk
                     * for a ruler piece takes a chunk; a ruler lane keeps its chunk (it never gets a check walk:
                     * dw_next() hands them out first; were it to, it would leave its chunk, so it is counted out). */
                    if(s>=W->np) { W->rul-=!chk; chk=1; lo[i]=W->sink; ptr[i]=ph[i]=sh; }
                    else if(chk) {
                        uint8_t *hi;
                        if(!dw_chunk(W,&lo[i],&hi)) return;
                        ptr[i]=ph[i]=hi;
                        W->rul++; chk=0;
                    } else ph[i]=ptr[i];
                }
            }
            if(live && ptr[i]==lo[i]) { /* the chunk is full: the piece goes on in a new chunk */
                uint32_t len=(uint32_t)(ph[i]-ptr[i]);
                if(chk) {
                    /* CLAUDE 2026-12-23 (lane SF): a check walk: the sink again; longer than k*step: not valid */
                    t0[i]+=len;
                    if(t0[i]>dw_cap(W,sid[i])) { W->abort=1; return; }
                    ptr[i]=ph[i]=sh;
                } else {
                    dw_frag(W,ptr[i],sid[i],t0[i],len);
                    t0[i]+=len;
                    uint8_t *hi;
                    /* CLAUDE 2026-12-23 (lane SF): once the output buffer's chunks are all taken, room from another
                     * lane first (dw_steal()), a pool chunk only if none has enough; was dw_chunk() alone */
                    if(W->chunk>=W->nco && dw_steal(W,lo,ptr,keep,i+1,lanes,&lo[i],&hi)) {}
                    else if(!dw_chunk(W,&lo[i],&hi)) return;
                    ptr[i]=ph[i]=hi;
                }
            }
            if(!live) continue;
            row[keep]=row[i]; t0[keep]=t0[i]; ptr[keep]=ptr[i]; lo[keep]=lo[i]; ph[keep]=ph[i]; sid[keep]=sid[i];
            keep++;
        }
        lanes=keep;
    }
    /* CLAUDE 2026-12-23 (lane SF): the check walks still running (all lanes left are check walks: rul == 0) */
    if(!W->abort)
        for(int i=0;i<lanes;i++) {
            W->lrow[W->nleft]=row[i]; W->lsid[W->nleft]=sid[i]; W->llen[W->nleft]=t0[i]+(uint32_t)(ph[i]-ptr[i]);
            W->nleft++;
        }
}
/* CLAUDE 2026-12-23 (lane SF): dw_finish(): the check walks dw_run() left, after a successful ranking (every row
 * 0..n is then on the path, so each reaches a ruler or the primary row); 0 if one exceeds k*step steps (a guard: it
 * cannot on a path). One step at a time: this runs only for walks of more than DW_LANES sampled rows (no P4J frame)
 * or on damaged rows. */
static int dw_finish(const Jobs *j,DWalk *W,const int mode) {
    for(int q=0;q<W->nleft;q++) {
        uint32_t r=W->lrow[q];
        uint64_t l=W->llen[q],cap=dw_cap(W,W->lsid[q]);
        while(!dw_stop(W,r)) {
            if(l>=cap) return 0;
            r=visit(j,r,W->sink,mode);
            l++;
        }
        W->end[W->lsid[q]]=r; W->len[W->lsid[q]]=(uint32_t)l;
    }
    return 1;
}
/* CLAUDE 2026-12-19 (lane S): dw_mask_walk(): 1 if it inverted the block, 0 if the caller must run the chains instead
 * (nothing of the links is changed then) */
static int dw_mask_walk(Jobs *j) {
    DSize z=dw_size(j->n,j->count);
    uint8_t *mem=malloc(z.bytes);
    if(!mem) return 0;
    DWalk W;
    memset(&W,0,sizeof W);
    uint8_t *m=mem;
    W.pool=m; m+=(z.nchunk-z.nco)*DW_C;
    W.sink=m; m+=DW_C; /* CLAUDE 2026-12-23 (lane SF) */
    W.start=(uint32_t *)(void *)m; m+=(size_t)z.nsub*sizeof(uint32_t);
    W.end=(uint32_t *)(void *)m; m+=(size_t)z.nsub*sizeof(uint32_t);
    W.len=(uint32_t *)(void *)m; m+=(size_t)z.nsub*sizeof(uint32_t);
    W.pos=(uint32_t *)(void *)m; m+=(size_t)z.np*sizeof(uint32_t);
    W.frag=(DFrag *)(void *)(((uintptr_t)m+15)&~(uintptr_t)15);
    W.s=z.s; W.np=z.np; W.nv=z.nv; W.nsub=z.nsub; W.maxfrag=z.maxfrag;
    W.mask=(1u<<z.s)-1u; W.prim=(uint32_t)j->rows[0];
    W.out=j->out; W.n=(size_t)j->n; W.nco=z.nco; W.nchunk=z.nchunk;
    W.step=(uint32_t)j->step; /* CLAUDE 2026-12-23 (lane SF): dw_cap() */
    /* rulers: the rows r = m 2^s + (primary mod 2^s), 1 <= r <= n, r != primary, in slot m; row 0 in slot np-1 */
    for(int i=0;i<z.np-1;i++) {
        uint32_t r=(uint32_t)i<<z.s|(W.prim&W.mask);
        W.start[i]=r>=1 && r<=(uint32_t)j->n && r!=W.prim?r:UINT32_MAX;
    }
    W.start[z.np-1]=0;
    int good=1;
    for(int k=1;k<j->count;k++) {
        uint32_t r=(uint32_t)j->rows[k];
        if(r==W.prim) good=0;
        W.start[z.np+k-1]=(r^W.prim)&W.mask?r:UINT32_MAX; /* a ruler row is checked by its own piece's position */
    }
    for(int i=0;i<z.nsub;i++) W.len[i]=UINT32_MAX;
    if(good) {
        if(j->pk) dw_run(j,&W,3);
        else if(j->wide) dw_run(j,&W,2);
        else if(j->lf) dw_run(j,&W,4); /* CLAUDE 2026-12-24 (lane D1) */
        else if(j->n>MOD) dw_run(j,&W,1);
        else dw_run(j,&W,0);
        good=!W.abort;
    }
    /* rank the pieces from piece 0 (position n) along their ends: one path through every ruler to position 0 */
    if(good) {
        int live=0,seen=0,cur=z.np-1;
        for(int i=0;i<z.np;i++) { W.pos[i]=UINT32_MAX; live+=W.start[i]!=UINT32_MAX; }
        uint32_t at=(uint32_t)j->n;
        for(;;) {
            if(cur<0 || cur>=z.np || W.start[cur]==UINT32_MAX || W.pos[cur]!=UINT32_MAX || W.len[cur]==UINT32_MAX ||
               W.len[cur]>at) { good=0; break; }
            W.pos[cur]=at; seen++;
            at-=W.len[cur];
            uint32_t e=W.end[cur];
            if(e==W.prim) { good=at==0 && seen==live; break; }
            if((e^W.prim)&W.mask) { good=0; break; }
            cur=(int)(e>>z.s); /* < np-1 (e <= n + 1 and the rulers' slots cover 0..n >> s; n + 1 fails below) */
        }
    }
    /* CLAUDE 2026-12-23 (lane SF): the check walks the ruler phase left (none on a valid P4J frame) */
    if(good && W.nleft) good=dw_finish(j,&W,j->pk?3:j->wide?2:j->lf?4:j->n>MOD?1:0); /* (lane D1): + lf */
    /* the sampled rows: rows[k] must be the row at text position k*step */
    for(int k=1;good && k<j->count;k++) {
        uint32_t r=(uint32_t)j->rows[k],want=(uint32_t)k*(uint32_t)j->step;
        if(!((r^W.prim)&W.mask)) { good=W.pos[r>>z.s]==want; continue; } /* r <= n, r != primary: a ruler */
        int v=z.np+k-1;
        uint32_t e=W.end[v],l=W.len[v],pe;
        if(l==UINT32_MAX) { good=0; break; }
        if(e==W.prim) pe=0;
        else if((e^W.prim)&W.mask || (e>>z.s)>=(uint32_t)z.np-1 || W.pos[e>>z.s]==UINT32_MAX) { good=0; break; }
        else pe=W.pos[e>>z.s];
        good=(uint64_t)pe+l==want;
    }
    if(good) {
        uint8_t *scr=(uint8_t *)j->map; /* the links are dead now; they hold at least n bytes */
        memcpy(scr,W.out,W.n);
        for(int k=0;k<W.nfrag;k++) {
            const DFrag *f=W.frag+k;
            /* a check walk: its bytes are not part of the output (CLAUDE 2026-12-23 (lane SF): no longer recorded) */
            if(f->sub>=(uint32_t)z.np) continue;
            /* CLAUDE 2026-12-23 (lane SF): from the offset f->at (was the pointer f->lo) */
            const uint8_t *from=f->at<W.n?scr+f->at:W.pool+(f->at-W.n);
            memcpy(W.out+(W.pos[f->sub]-f->t0-f->len),from,f->len);
        }
    }
    free(mem);
    return good;
}

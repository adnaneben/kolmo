/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane V): NOT COMPILED. The record of lane V's dropped routes V4 and V5 (two-phase induction
 * sweeps of the integer levels, on the team and on one thread), cut verbatim out of sort.c so that nobody has to
 * rebuild them to see what was measured. They gave the same suffix array (vab check passed at 1 and 4 threads) but
 * were slower: V5 (one thread) doubled the integer levels' sweep time; V4 (4 threads) made the whole 32-64 MiB sort
 * 16-39% slower. Numbers and the reason (phase 2, the ordered cursor and slot writes, costs about as much as the whole
 * fused sweep, while only 0.1-1% of the slots had to be re-read) are in lanes/V.md. To try again: paste the block
 * after pind() in sort.c, add 'int32_t *buf; int W;' to Ind, and call pindw() for integer levels before induce() at
 * both induction sites (`else if(wide && pindw(...)) {}`). */
/* ====================================================================================================================
 * CLAUDE 2026-12-24 (lane V) V4: the induction sweeps of the INTEGER levels on the block sort's team, same result.
 *
 * Why: lane K threaded the byte level only; the integer levels (level 1 is 2.3-6.6 ns per input byte of a 32 MiB
 * block, lanes/N.md) ran on the calling thread while the other threads waited, which capped one block's 4T/1T speedup
 * at 1.06-1.35. Lane K's byte-level scheme does not carry over: it needs per-thread counts per bucket (256 buckets)
 * and a window bounded by every bucket cursor, and an integer level has up to millions of buckets.
 *
 * Scheme (both sweeps; windows of W = P->win/2 slots, so the window arrays fit in lane K's buffer P->cw):
 *  - Phase 1, on every thread, its share of the window: for each slot, the suffix it would induce (word with FLAG,
 *    as induce()) and that suffix's bucket x, i.e. the sweep's random reads of the reduced string (R[q-1], and R[q-2]
 *    for the flag), into the window arrays cw (word; -1 nothing) and cx (bucket). The right-to-left sweep's clean
 *    (strip FLAG from the slot) is done here too: only this thread touches its slots in phase 1.
 *  - Phase 2, on thread 0 alone, in the sweep's order: every insertion order[cur[x]++] = w (left to right) or
 *    order[--cur[x]] = w (right to left), as induce() does. The buckets' order is therefore the one-thread order by
 *    construction; no per-thread counts are needed. Thread 0 knows x for slots ahead (cx), so it prefetches the
 *    cursor cur[x] exactly, and the slot it will write, a fixed distance ahead (Mowry, Lam and Gupta 1992, as H3).
 *  - A slot whose content changes inside its own window (an insertion from an earlier slot of the same window lands
 *    in it) was read too early by phase 1. Left to right: an insertion only ever fills an empty slot (L-type suffixes
 *    go to the heads of their buckets, which hold no seed), so phase 1 marks every slot it found empty (-2), and phase
 *    2 re-reads such a slot when it gets there and, if it is now filled, does that slot's induction itself (the same
 *    statements as induce()). Right to left: an insertion may overwrite a seed (S-type suffixes go to the tails, where
 *    the seeds are), so phase 2 marks every slot of the window it writes (bitmap `dirty`, W bits) and recomputes a
 *    marked slot when it reaches it, from the slot's new content. Insertions land strictly after the slot that
 *    induces them (left to right) or strictly before it (right to left), as in every induced sort, so when phase 2
 *    reaches a slot, all writes to it have been made, and phase 2 sees exactly what the one-thread sweep sees.
 *    Every insertion, flag and clean is then the one-thread sweep's, in the same order: the same suffix array.
 *  - The threads meet at two barriers per window; phase 1 of the next window starts after phase 2 of this one, so
 *    no slot is read while it may be written.
 * This is the deferred-write, block-wise induction of Labeit, Shun and Blelloch (J. Discrete Algorithms 43, 2017) and
 * Lao, Nong, Chan and Xie (PPAM 2017), already cited for K1, with the writes kept on one thread instead of per-thread
 * bucket offsets; the re-read of slots written inside the window is this lane's.
 * Memory: none beyond b4_sort_par_heap(): 8 bytes per window slot plus W/8 bytes of bitmap, inside P->cw's 5*win
 * (W = win/2: 4.06*win bytes).
 * ==================================================================================================================== */
#ifndef V_PD
#define V_PD 32    /* phase 2's look-ahead in slots: cursor prefetch at V_PD, slot prefetch at V_PD/2 */
#endif
static void pindw_job(void *ctx,int t,int T,kolmo_team *tm) {
    Ind *c=ctx;
    Level *s=c->s;
    int32_t *order=c->order,*cur=s->cursor;
    const int n=s->n,W=c->W,D=H_DIST,clean=c->clean;
    int32_t *cw=c->buf,*cx=c->buf+W;
    uint64_t *dirty=(uint64_t *)(void *)(c->buf+2*W);
    const int32_t *X=s->ids;
    /* left-to-right sweep; the first insertion (suffix n-1) was made by the caller */
    for(int lo=0;lo<n;lo+=W) {
        const int hi=lo+W<n?lo+W:n;
        const int a=ksplit(lo,hi,t,T),b=ksplit(lo,hi,t+1,T);
        for(int j=a;j<b;j++) {
            int k=j+D<b?j+D:b-1,pa=(order[k]&~FLAG)-1;
            __builtin_prefetch(&X[clamp0(pa)]);
            int v=order[j];
            if(v<0) { cw[j-lo]=-2; continue; }      /* empty now; phase 2 looks again */
            if(v&FLAG) { cw[j-lo]=-1; continue; }
            int p=v-1,x=X[p];
            cx[j-lo]=x; cw[j-lo]=p|predflag(s,p,x,1,0);
        }
        kolmo_team_barrier(tm);
        if(!t) {
            for(int j=lo;j<hi;j++) {
                int f=j+V_PD;
                if(f<hi && cw[f-lo]>=0) __builtin_prefetch(&cur[cx[f-lo]]);
                f=j+V_PD/2;
                if(f<hi && cw[f-lo]>=0) prefetch_w(order,cur[cx[f-lo]]);
                int w=cw[j-lo],x;
                if(w==-1) continue;
                if(w==-2) {
                    int v=order[j];
                    if(v<0 || (v&FLAG)) continue;
                    int p=v-1;
                    x=X[p]; w=p|predflag(s,p,x,1,0);
                } else x=cx[j-lo];
                order[cur[x]++]=w;
            }
        }
        kolmo_team_barrier(tm);
    }
    if(!t) { PROBE(c->stage); buckets(s,1); }
    kolmo_team_barrier(tm);
    /* right-to-left sweep (induces small suffixes; clean: strip FLAG) */
    for(int hi=n;hi>0;hi-=W) {
        const int lo=hi-W>0?hi-W:0;
        const int b=hi-(int)((int64_t)(hi-lo)*t/T),a=hi-(int)((int64_t)(hi-lo)*(t+1)/T);
        for(int j=b-1;j>=a;j--) {
            int k=j-D>=a?j-D:a,pa=(order[k]&~FLAG)-1;
            __builtin_prefetch(&X[clamp0(pa)]);
            int v=order[j];
            if(v<0 || !(v&FLAG)) { cw[j-lo]=-1; continue; }
            int q=v&~FLAG;
            if(clean) order[j]=q;
            if(!q) { cw[j-lo]=-1; continue; }
            int x=X[q-1];
            cx[j-lo]=x; cw[j-lo]=(q-1)|predflag(s,q-1,x,1,1);
        }
        kolmo_team_barrier(tm);
        if(!t) {
            memset(dirty,0,(((size_t)(hi-lo)+63)/64)*sizeof *dirty);
            for(int j=hi-1;j>=lo;j--) {
                int f=j-V_PD;
                if(f>=lo && cw[f-lo]>=0) __builtin_prefetch(&cur[cx[f-lo]]);
                f=j-V_PD/2;
                if(f>=lo && cw[f-lo]>=0) prefetch_w(order,cur[cx[f-lo]]-1);
                int w,x,r=j-lo;
                if(dirty[r>>6]>>(r&63)&1) {
                    /* written by this window's phase 2 after phase 1 read it: induce() on its new content */
                    int v=order[j];
                    if(v<0 || !(v&FLAG)) continue;
                    int q=v&~FLAG;
                    if(clean) order[j]=q;
                    if(!q) continue;
                    x=X[q-1]; w=(q-1)|predflag(s,q-1,x,1,1);
                } else {
                    w=cw[r];
                    if(w<0) continue;
                    x=cx[r];
                }
                int at=--cur[x];
                order[at]=w;
                if(at>=lo) { int u=at-lo; dirty[u>>6]|=(uint64_t)1<<(u&63); }
            }
        }
        kolmo_team_barrier(tm);
    }
    if(!t) PROBE(c->stage+1);
}
/* CLAUDE 2026-12-24 (lane V) V5: the same two-phase sweep on ONE thread, for the integer levels of a one-thread sort.
 * Why it is faster alone: induce()'s step at an integer level is a chain of three dependent random accesses: R[q-1]
 * (prefetched H_DIST slots ahead since lane H), then the bucket cursor cur[R[q-1]] (a table of up to millions of
 * entries, never prefetched: its index is known only after the first read), then the slot order[cur] that is written
 * (lane H's write prefetch, H_PW slots past the cursor, helps at the byte level, where buckets are long, but not here,
 * where most buckets hold a few suffixes). Split into the two phases of V4, phase 1 does only the first access, and
 * phase 2 knows every bucket V_PD slots in advance and prefetches the cursor and the slot exactly. Same insertions in
 * the same order (the argument of V4 with one thread).
 * Memory: the window arrays go into the level's inherited free region (Level.spare, lane N's N1: slots of an
 * ancestor's order array that nothing reads or writes while this level sorts; this level's sweeps run before its
 * descendants and after they return). When that region is too small, induce() runs as before. No allocation. */
#ifndef V_SOLO
#define V_SOLO 1          /* 0: one-thread sorts keep induce() at the integer levels (for A/B measurements) */
#endif
#ifndef V_W1
#define V_W1 16384        /* window of the one-thread split sweep, in slots */
#endif
#ifndef V_MIN1
#define V_MIN1 (1<<16)    /* integer levels shorter than this keep induce() on one thread */
#endif
/* the induce() of an integer level by phases (V4 with the team, V5 alone): same arguments as induce() with wide = 1,
 * same result. Returns 0, having done nothing, when neither a team nor room for the window arrays is available. */
static int pindw(Level *s,int32_t *order,const int stage,const int clean) {
    Ind c={.s=s,.order=order,.stage=stage,.clean=clean};
    if(s->par) { c.buf=s->par->cw; c.W=s->par->win/2; }
    else {
        if(!V_SOLO || s->n<V_MIN1 || !s->spare) return 0;
        /* 8-byte aligned start (the bitmap is read as 64-bit words); W slots each for cw and cx, W/32 for the bitmap */
        int32_t *b=s->spare;
        size_t room=s->nspare;
        if(((uintptr_t)b&7) && room) { b++; room--; }
        int W=V_W1;
        if(room<2*(size_t)W+(size_t)W/32+2) return 0;
        c.buf=b; c.W=W;
    }
    buckets(s,0);
    { int x=s->ids[s->n-1]; order[s->cursor[x]++]=(s->n-1)|predflag(s,s->n-1,x,1,0); }
    kolmo_crew_run(s->par?s->par->crew:NULL,s->par?s->par->T:1,pindw_job,&c);
    return 1;
}

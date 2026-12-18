/* CLAUDE 2026-12-17: derived from research/native59/phase4b/sort.c at commit e998066d (Codex, Phase 4B, P4B1),
 * through Claude's probe phase4j/probes-p4b/sort_fast.c (an untracked experiment of the stopped p4b lane in
 * worktree wf_e0e10f65-484-3, sha256 786884909d8366ab64a68be2a2f1aea74d2bc89590a719f089828b3413558e68; it is
 * not in the repository, CHANGES.md says what differs from it). This is the P4B1 sorter of
 * phase4j: SAME ALGORITHM, SAME INTERFACE, SAME SUFFIX ORDER, therefore the same BWT column and the same frames
 * (proved in phase4j/equiv_test.c against phase4b/sort.c, and by cmp of whole frames, see CHANGES.md).
 *
 * Codex's original header follows. */
/* SPDX-License-Identifier: Apache-2.0
 * Induce suffix order with an implicit smallest terminal. Reduced text
 * and its suffixes share opposite ends of the caller's output. */
/* CLAUDE 2026-12-17: why this file differs from phase4b/sort.c. The algorithm is textbook induced sorting
 * (SA-IS, Nong, Zhang and Chan, "Two efficient algorithms for linear time suffix array construction", IEEE
 * Trans. Computers 2011; DCC 2009). Measured on 4 MiB blocks (instructions retired, understand/p4b.md 3.5),
 * Codex's code spent 27% of the sort in naming and 30% in the recursion, and only 19% in the two induction
 * sweeps that do the real work. Only the bookkeeping around the sweeps is changed. Each change is marked
 * where it is made:
 *
 *  C1  Naming no longer walks two substrings symbol by symbol with four bitmap lookups per step (same()).
 *      The length of every LMS substring (distance to the next boundary, inclusive) is written once into
 *      the slot that later receives its name (order[m + p/2], free at that moment); two substrings are
 *      equal iff their lengths are equal and their symbols are equal. Why the types need not be compared:
 *      inside a substring the type of position i follows from symbol(i) vs symbol(i+1), and from the type
 *      of i+1 when they are equal; both substrings end at a boundary, which is small (S) type, so equal
 *      symbols and equal lengths give equal types at every offset, and so equal inner boundaries too.
 *      The last substring runs into the implicit terminal; it gets length 0 and is never equal to another,
 *      exactly as same() returned 0 when a scan reached n.
 *  C2  A second bitmap marks the boundaries themselves (small with a large predecessor, position > 0).
 *      The four text-order scans over boundaries walk its set bits instead of testing two type bits per
 *      position, and the compaction after the first sweep tests one bit instead of two.
 *  C3  The compaction visits only the small-type tail of each bucket. The right-to-left sweep leaves
 *      cursor[c] at the first small suffix of bucket c; boundaries are small, so the large-type heads
 *      (about half of all suffixes) are skipped without being read.
 *  C4  Type bits are built in a register and stored once per 64 positions instead of one read-modify-write
 *      of memory per position; both bitmaps are arrays of uint64_t.
 *  C5  The byte level and the integer levels are two instantiations of one always-inlined body (wide is a
 *      compile-time constant), so symbol() carries no per-access test of s->bytes.
 *
 * Extra memory over phase4b/sort.c: the boundary bitmap, 8*ceil(n/64) bytes per recursion level, and the
 * type bitmap rounded up to whole words. phase4j/frame.c encode_task() counts both (it did not in the probe;
 * that was the probe's known defect). The instruction-accounting hooks of the probe (-DSORT_PROBE) are left
 * out here; the probe file keeps them.
 *
 * Portability: only integer arithmetic and the GCC/Clang builtins popcount, clz and ctz on 64-bit words
 * (defined on every target). No SIMD, so there is no separate scalar fallback to keep in step. */
/* CLAUDE 2026-12-17 (lane H): "the suffix sort, cheap in cycles, same output". Lane A's C1-C8 lowered the
 * instructions; this lane lowers the CYCLES of the same algorithm. The suffix array is unique for a given text
 * (implicit smallest terminal), so any correct change gives the same order; every change below also keeps every
 * intermediate result of SA-IS (same seeds, same names, same reduced texts), so the work done is Codex's, only
 * cheaper per step. Measured per stage with probes-h/stage_ab.c (sort_probe.h) on 32 MiB blocks of four large
 * panel files; lanes/H.md has the tables, CHANGES-H.md the before/after numbers (CLAUDE 2026-12-17, lane R2: now CHANGES.md "Lane H"). The changes, marked H1-H7:
 *
 *  H1  Fused column. The last right-to-left induction sweep of the byte level already reads, for every slot j,
 *      the byte before the suffix in it (x = T[SA[j]-1], to induce SA[j]-1); that byte IS the BWT column at j.
 *      b4_forward_col() now writes it there, together with the sampled rows, instead of a separate column pass
 *      over the finished suffix array (which re-read the whole 32 MiB text at random: 1.0-2.6 ns per byte of a
 *      32 MiB block). See induce() (emit) and b4_forward_col().
 *  H2  The type of the suffix before each slot travels in the slot. Bit 30 of a slot holding suffix q (FLAG) is
 *      set iff q-1 is small (S type) or q == 0; positions are < 2^27 (B4_MAX), so the bit is free. It is computed
 *      when q is inserted, from y = T[q-1] and x = T[q]: x has just been read to find q's bucket, and y lies on the
 *      same cache line except when q starts a line (1 in 128 on Apple cores). q inserted as large: q-1 is small
 *      iff y < x; q inserted as small: iff y <= x (the type rule of Nong, Zhang and Chan 2009/2011). The seeds are
 *      boundaries, whose predecessors are large by definition: FLAG clear, no work. Then the left-to-right sweep
 *      skips every slot with FLAG set and the right-to-left sweep every slot with FLAG clear WITHOUT reading the
 *      text: Codex's sweeps read T[q-1] at a random place for every slot (and the type bitmap for every suffix),
 *      and the branch on the type waited for that read; now about half the slots are passed over on a bit that is
 *      already in a register. The suffix order is not touched: the same suffixes are inserted in the same order.
 *      The last right-to-left sweep strips the flags (b4_sa() and the integer levels; with H1 the order is consumed
 *      by the column instead). An earlier version of H2 (type from the bucket region, cursor[c] vs j) saved the
 *      bitmap read but not the text read: 8-13% slower than this one on the four files.
 *  H3  Software prefetch with a fixed look-ahead in the four sweeps (Mowry, Lam and Gupta 1992; Chen, Ailamaki,
 *      Gibbons and Mowry 2007, "Improving hash join performance through prefetching", ACM TODS 32(3)): the slot
 *      H_DIST ahead is read and the symbol its suffix will need is prefetched (the text byte at the byte level,
 *      the name at the integer levels), and every insertion prefetches for writing the line H_PW slots further
 *      along its bucket (the bucket's next line; the 256 bucket write streams are too many for the hardware
 *      stream prefetcher). The slot ahead may still change before the sweep gets there (it is then a wasted hint);
 *      the sweep always re-reads it, so the prefetches cannot change any result.
 *  H4  The compaction after the first induction (C2/C3) takes the boundaries from the flags of H2: a small suffix q
 *      in a bucket tail is a boundary iff its FLAG is clear, so the boundary bitmap is no longer read at a random
 *      place per small suffix.
 *  H5  Naming: the substring length comes from the boundary bitmap (next set bit after y, a 4 MiB array that stays
 *      in the L2 cache) instead of a random read of the length slot written in a separate pass (C1's lengths are
 *      unchanged in value, only where they come from); equal() compares 8 bytes per step at the byte level.
 *  H6  Prefetch with look-ahead (H_PFN) in the other random-access loops: naming (text and name slot), the map-back
 *      of the reduced suffix array to text positions, and the seeding of the final induction.
 *  H7  Measured and dropped (kept here so that nobody repeats them; numbers in lanes/H.md): a branch-free insertion
 *      (write to a sink when the suffix is of the other type): 5-30% slower; the bucket-region type test at the
 *      integer levels (buckets of 2-3 slots, the bucket walk mispredicts): level 1 of webster 7.2 vs 6.4 ns/B; a
 *      two-stage prefetch at the integer levels (name, then the bucket cursor): no better than one stage; the
 *      type in the sign bit of the names at the integer levels: within the noise; batching the reads of up to 64
 *      slots inside one bucket region before writing them (a first draft of this lane): no gain; prefetching the
 *      boundary bitmap word in naming: no gain; look-ahead 16-128 slots: 64 is on the plateau (16 and 24 are
 *      3-8% slower on 32 MiB blocks); writing the column byte into the slot (as -2-x) wherever the last
 *      induction already knows it (left-to-right sweep, and small suffixes whose predecessor is large), so that
 *      the last sweep reads the text only where it induces: 1-2% faster on webster, 2-5% slower on fastq,
 *      akiyo and owid_co2.db (the extra stores and row checks cost more than the reads they save). */
#include "transform.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sort_probe.h"

typedef struct {
    const uint8_t *bytes;
    const int32_t *ids;
    uint64_t *types;   /* CLAUDE 2026-12-17 C4: 64-bit words instead of bytes */
    uint64_t *lms;     /* CLAUDE 2026-12-17 C2: bit p set iff p is a boundary (LMS position) */
    int n,alphabet;
    int32_t *count, *cursor;
    struct Col *col;   /* CLAUDE 2026-12-17 (lane H) H1: set at the byte level of b4_forward_col() only */
} Level;

#define INLINE static inline __attribute__((always_inline))
/* CLAUDE 2026-12-17 C5: wide is a literal at every call site after inlining. */
INLINE int symbol(const Level *s,int i,const int wide) {
    return wide ? s->ids[i] : s->bytes[i];
}
/* CLAUDE 2026-12-17 (lane H): small(), Codex's type test, had its only callers in induce(); the sweeps now take
 * the type from the slot (H2). The type bitmap stays: the boundaries are computed from it. */
/* CLAUDE 2026-12-17 C2: one bit test instead of small(i) && !small(i-1). */
/* CLAUDE 2026-12-17 (lane H): boundary(), its only caller (the compaction) now tests the flag of H4; the
 * boundary bitmap itself stays (the bit walks over boundaries and sublen() read it). Removed so that -Werror
 * builds do not stop on an unused function. */
INLINE void buckets(Level *s,int end) {
    int k=0;
    for(int c=0;c<s->alphabet;c++) {
        s->cursor[c]=k+(end?s->count[c]:0);
        k+=s->count[c];
    }
}
/* CLAUDE 2026-12-17 (lane H) H1: where the fused column goes. bytes is the order array seen as bytes; the column
 * byte of slot j is written to bytes[3n+j] during the last sweep (byte 3n+j lies in slot (3n+j)/4 >= j, which
 * the right-to-left sweep has already read, and the sweep writes only below j), and b4_forward_col() moves it
 * to the front afterwards. rows[p/step] = j+1 for the suffixes p that are multiples of step, as column() did;
 * "p is a multiple of step" is one multiplication by the inverse of step's odd part modulo 2^32, a rotation by
 * the power of two in it and one comparison (Granlund and Montgomery, "Division by invariant integers using
 * multiplication", PLDI 1994, section 9), instead of a division per slot. */
typedef struct Col {
    uint8_t *bytes;
    int32_t *rows;
    uint32_t step,inv,lim;
    int shift;
} Col;
INLINE int divides(const Col *k,uint32_t q) {
    uint32_t r=q*k->inv;
    if(k->shift) r=(r>>k->shift)|(r<<(32-k->shift));
    return r<=k->lim;
}
/* CLAUDE 2026-12-17 (lane H) H3: look-ahead of the sweeps in slots (H_DIST) and of the bucket write prefetch
 * (H_PW, slots = one 128-byte line of int32 on Apple cores). Tried on webster, fastq, akiyo, owid_co2.db with
 * H2 in place: H_DIST 16, 24, 40, 64, 96, 128; 64 to 128 are on a plateau, 16 and 24 are 3-8% slower on 32 MiB
 * blocks; H_PW 64 is no better than 32. The values change no result (prefetches are hints). */
#ifndef H_DIST
#define H_DIST 64
#endif
#ifndef H_PW
#define H_PW 32
#endif
/* An address computed in integers and only given to the prefetch instruction: it may lie outside the array (a
 * prefetch never faults), and no out-of-bounds pointer is formed in C. */
INLINE void prefetch_w(const int32_t *base,int at) {
    __builtin_prefetch((const void *)((uintptr_t)base+(uintptr_t)(intptr_t)at*sizeof *base),1);
}
INLINE int clamp0(int q) { return q<0?0:q; }
enum { FLAG=1<<30 };
/* CLAUDE 2026-12-17 (lane H) H2: FLAG for a suffix p that is being inserted: set iff p-1 is small or p == 0.
 * y = T[p-1] is read here, right after x = T[p]: the same cache line except when p is the first byte of a line. */
INLINE int predflag(const Level *s,int p,int x,const int wide,const int sweep_small) {
    int y=symbol(s,p?p-1:0,wide);
    /* p large: p-1 small iff T[p-1] < T[p]; p small: iff T[p-1] <= T[p]; p == 0: flag set */
    return (p==0 || (sweep_small?y<=x:y<x))?FLAG:0;
}
/* Empty slots are -1. Induction reads a suffix only after its final
 * predecessor of the same type sorts in the direction of the scan. */
/* CLAUDE 2026-12-17 (lane H): Codex's two sweeps, the same insertions in the same order, with H1 (emit: write the
 * column and the rows during the right-to-left sweep), H2 (every slot holds q | FLAG(q-1 small); a sweep reads the
 * text only for the slots that induce: the left-to-right sweep for FLAG clear, the right-to-left one for FLAG set;
 * Codex read T[q-1] and the type bitmap for every slot) and H3 (prefetch). clean: strip FLAG from every slot in the
 * right-to-left sweep, which reads every slot once, so that the suffix array leaves the last induction without
 * flags (b4_sa(), and the integer levels, whose caller maps the order back to positions). The first induction is
 * not cleaned: its compaction reads the flags (H4). The suffix n-1 is large (the terminal is smaller). */
INLINE void induce(Level *s,int32_t *order,const int wide,const int stage,const int emit,const int clean) {
    (void)stage;
    const int n=s->n,D=H_DIST;
    int32_t *cur=s->cursor;
    buckets(s,0);
    { int x=symbol(s,n-1,wide); order[cur[x]++]=(n-1)|predflag(s,n-1,x,wide,0); }
    for(int j=0;j<n;j++) {
        int a=j+D<n?j+D:n-1;
        int pa=(order[a]&~FLAG)-1;
        __builtin_prefetch(wide?(const void *)&s->ids[clamp0(pa)]:(const void *)&s->bytes[clamp0(pa)]);
        int v=order[j];
        /* empty (-1 is negative), or q-1 small, or q == 0 (FLAG set): nothing to induce, no text read */
        if(v<0 || (v&FLAG)) continue;
        int p=v-1,x=symbol(s,p,wide);
        prefetch_w(order,cur[x]+H_PW);
        order[cur[x]++]=p|predflag(s,p,x,wide,0);
    }
    PROBE(stage);
    buckets(s,1);
    Col *col=s->col;
    uint8_t *cb=emit?col->bytes+3*(size_t)n:NULL;
    for(int j=n-1;j>=0;j--) {
        int a=j-D>=0?j-D:0;
        int pa=(order[a]&~FLAG)-1;
        __builtin_prefetch(wide?(const void *)&s->ids[clamp0(pa)]:(const void *)&s->bytes[clamp0(pa)]);
        int v=order[j];
        if(emit) {
            /* H1: every slot of the last sweep is filled and read here; x = T[q-1] is the column byte of slot j.
             * The slot of q == 0 is the primary row; its byte (T[0], a placeholder) is skipped by b4_forward_col(). */
            int q=v&~FLAG,x=symbol(s,clamp0(q-1),wide);
            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); order[--cur[x]]=(q-1)|predflag(s,q-1,x,wide,1); }
            cb[j]=(uint8_t)x;
            if(q>=0 && divides(col,(uint32_t)q)) col->rows[(uint32_t)q/col->step]=j+1;
            continue;
        }
        /* empty, or q-1 large: nothing to induce, no text read */
        if(v<0 || !(v&FLAG)) continue;
        int q=v&~FLAG;
        if(clean) order[j]=q;
        if(!q) continue;
        int p=q-1,x=symbol(s,p,wide);
        prefetch_w(order,cur[x]-H_PW);
        order[--cur[x]]=p|predflag(s,p,x,wide,1);
    }
    PROBE(stage+1);
}
/* CLAUDE 2026-12-17 C1: replaces Codex's same(). x and y are distinct boundaries with the same recorded
 * length len>0; the substrings cover x..x+len-1 and y..y+len-1, both closing boundaries included. */
INLINE int equal(const Level *s,int x,int y,int len,const int wide) {
    int d=0;
    /* CLAUDE 2026-12-17 (lane H) H5: 8 bytes per step at the byte level while both 8-byte loads stay inside the
     * text (d <= n-8-max(x,y)); the rest byte by byte, as before. */
    if(!wide) {
        int top=s->n-(x>y?x:y)-8;
        for(;d+8<=len && d<=top;d+=8) {
            uint64_t u,v;
            memcpy(&u,s->bytes+x+d,8); memcpy(&v,s->bytes+y+d,8);
            if(u!=v) return 0;
        }
    }
    for(;d<len;d++) if(symbol(s,x+d,wide)!=symbol(s,y+d,wide)) return 0;
    return 1;
}
/* CLAUDE 2026-12-17 (lane H) H5: length of the substring at boundary y: distance to the next boundary, inclusive,
 * or 0 if there is none (the last substring runs into the terminal), the value C1 stored in order[m+y/2]. */
INLINE int sublen(const Level *s,int y,size_t words) {
    size_t w=(size_t)(y+1)>>6;
    uint64_t b=w<words?s->lms[w]&(~(uint64_t)0<<((y+1)&63)):0;
    while(!b) { if(++w>=words) return 0; b=s->lms[w]; }
    return (int)((w<<6)+(size_t)__builtin_ctzll(b))-y+1;
}
/* CLAUDE 2026-12-17 (lane H) H6: look-ahead of the other random-access loops, in slots */
#ifndef H_PFN
#define H_PFN 32
#endif
INLINE void pf_sym(const Level *s,int q,const int wide) {
    if(wide) __builtin_prefetch(&s->ids[q]); else __builtin_prefetch(&s->bytes[q]);
}
static int sort_ids(Level s,int32_t *order);
INLINE int sort_level(Level s,int32_t *order,const int wide) {
    int n=s.n;
    if(n<=1) { if(n) order[0]=0; return 0; }
    /* CLAUDE 2026-12-17 C2/C4: two word bitmaps; frame.c encode_task() counts 2*8*ceil(n/64) bytes. */
    size_t words=((size_t)n+63)/64;
    s.types=calloc(words,sizeof *s.types);
    s.lms=calloc(words,sizeof *s.lms);
    s.count=calloc((size_t)s.alphabet,2*sizeof(int32_t));
    int result=-2;
    if(!s.types || !s.lms || !s.count) goto done;
    s.cursor=s.count+s.alphabet;
    PROBE(P_ALLOC);
    int next=-1,kind=0;
    uint64_t word=0;
    for(int i=n;i--;) {
        int x=symbol(&s,i,wide);
        s.count[x]++;
        if(x!=next) kind=x<next;
        /* CLAUDE 2026-12-17 C4: one store per 64 positions; i reaches 0, so every word is stored. */
        word|=(uint64_t)kind<<(i&63);
        if(!(i&63)) { s.types[i>>6]=word; word=0; }
        next=x;
    }
    /* CLAUDE 2026-12-17 C2: boundary = small with a large predecessor; bit 0 of `before` is forced to 1 so
     * position 0 is never a boundary (Codex: i>0 in boundary()). Bits at and above n are 0 in types, so
     * they are 0 in lms as well. */
    PROBE(P_CLASSIFY);
    int m=0;
    for(size_t w=0;w<words;w++) {
        uint64_t before=(s.types[w]<<1)|(w?s.types[w-1]>>63:1);
        s.lms[w]=s.types[w]&~before;
        m+=__builtin_popcountll(s.lms[w]);
    }
    PROBE(P_LMSBITS);
    memset(order,0xff,(size_t)n*sizeof *order);
    buckets(&s,1);
    /* CLAUDE 2026-12-17 C2: the seeds go in the same descending text order as Codex's loop
     * for(i=n-1;i>0;i--) if(boundary(i)), so every bucket is filled identically. */
    for(size_t w=words;w--;) for(uint64_t b=s.lms[w];b;) {
        int bit=63-__builtin_clzll(b);
        b^=(uint64_t)1<<bit;
        int i=(int)(w<<6)+bit;
        order[--s.cursor[symbol(&s,i,wide)]]=i;
    }
    PROBE(P_SEED);
    /* CLAUDE 2026-12-17 (lane H): with m <= 1 this first induction is the last one (H1 emit, or clean);
     * otherwise its flags stay for the compaction (H4) */
    if(m>1) induce(&s,order,wide,P_IND_L,0,0);
    else if(!wide && s.col) induce(&s,order,0,P_IND_L,1,0);
    else induce(&s,order,wide,P_IND_L,0,1);
    if(m>1) {
        /* CLAUDE 2026-12-17 C3: after the right-to-left sweep cursor[c] is the first small suffix of
         * bucket c; boundaries are small, so only the tails need to be looked at. The boundaries come out
         * in the same (sorted) order as Codex's full scan. k never passes the read position. */
        int k=0,end=0;
        for(int c=0;c<s.alphabet;c++) {
            end+=s.count[c];
            /* CLAUDE 2026-12-17 (lane H) H4: was if(boundary(&s,p)) order[k++]=p, a random read of the boundary
             * bitmap per small suffix. The slots of these tails hold small suffixes q with FLAG = (q-1 small or
             * q == 0) (H2), so q is a boundary (small, q > 0, q-1 large) iff FLAG is clear; a clear FLAG also
             * means the slot is not -1 (which has bit 30 set). Same slots, same order; the k!=m check stays. */
            for(int i=s.cursor[c];i<end;i++) {
                int v=order[i];
                if(!(v&FLAG)) order[k++]=v;
            }
        }
        PROBE(P_COMPACT);
        if(k!=m) { result=-1; goto done; }
        /* Adjacent boundary positions differ by at least two. Consequently
         * floor(p/2) is unique. A backwards compaction cannot clobber
         * any unread name, even at the maximum density. */
        /* CLAUDE 2026-12-17 C1: the same slot first holds the substring length (distance to the next
         * boundary, inclusive; 0 for the last one, which runs into the terminal). */
        /* CLAUDE 2026-12-17 (lane H) H5: the lengths are no longer written into order[m+y/2] in a pass of their
         * own and read back at random; sublen() takes them from the boundary bitmap (same values). The slot
         * receives the name as before. */
        PROBE(P_LENGTHS);
        int classes=0,prev=0,prevlen=0;
        for(int j=0;j<m;j++) {
            /* H6: the text (or names) of the boundary H_PFN slots ahead, and its name slot (for writing) */
            if(j+H_PFN<m) { int z=order[j+H_PFN]; pf_sym(&s,z,wide); prefetch_w(order,m+z/2); }
            int y=order[j],len=sublen(&s,y,words);
            if(!(j && len && len==prevlen && equal(&s,prev,y,len,wide))) classes++;
            order[m+y/2]=classes-1;
            prev=y; prevlen=len;
        }
        PROBE(P_NAMING);
        if(classes<m) {
            int32_t *ids=order+n-m;
            k=m;
            /* CLAUDE 2026-12-17 C2: descending bit walk, same reduced text as Codex's loop. */
            for(size_t w=words;w--;) for(uint64_t b=s.lms[w];b;) {
                int bit=63-__builtin_clzll(b);
                b^=(uint64_t)1<<bit;
                int i=(int)(w<<6)+bit;
                ids[--k]=order[m+i/2];
            }
            /* CLAUDE 2026-12-17 C8 (lane C): on the integer levels the bucket array (count and cursor, 8 bytes per
             * class) is freed while the next level sorts, and counted again afterwards. Before, every level's
             * array stayed live during all deeper levels, so the sorter's peak was the sum of them; now it is the
             * largest single level plus the bitmaps. Measured with heap_check.c on P4J1 blocks (one block per
             * file), the sorter's part of the encoder heap was 1.5n to 3.2n (AppleGothic.ttf, the parquet file);
             * lane C's 32 MiB blocks make it count. The recount is exact: this level's text (s.ids, at the top of
             * the parent's order array, order[N-n..N)) is not written by the deeper levels, which only use
             * order[0..m) with m <= n/2 <= N-n; so the buckets, and the suffix order, are the same as before
             * (equiv_test part 1 compares the suffix array with Codex's sorter). Cost: one pass over this
             * level's text (at most n/2 + n/4 + ... symbols in all). Byte level (alphabet 256): unchanged. */
            if(wide) { free(s.count); s.count=NULL; s.cursor=NULL; }
            PROBE(P_REDUCED);
            int rc=sort_ids((Level){.ids=ids,.n=m,.alphabet=classes},order);
            if(rc) { result=rc; goto done; }
            if(wide) {
                s.count=calloc((size_t)s.alphabet,2*sizeof(int32_t));
                if(!s.count) { result=-2; goto done; }
                s.cursor=s.count+s.alphabet;
                for(int i=0;i<n;i++) s.count[symbol(&s,i,1)]++;
            }
            PROBE(P_RECOUNT);
            /* CLAUDE 2026-12-17 C2: ascending bit walk (Codex: for(i=1;i<n;i++) if(boundary(i))). */
            for(size_t w=0;w<words;w++) for(uint64_t b=s.lms[w];b;b&=b-1)
                ids[k++]=(int)(w<<6)+__builtin_ctzll(b);
            /* CLAUDE 2026-12-17 (lane H) H6: prefetch the position H_PFN slots ahead */
            for(int j=0;j<m;j++) {
                if(j+H_PFN<m) __builtin_prefetch(&ids[order[j+H_PFN]]);
                order[j]=ids[order[j]];
            }
        }
        PROBE(P_MAPBACK);
        memset(order+m,0xff,(size_t)(n-m)*sizeof *order);
        buckets(&s,1);
        for(int j=m;j--;) {
            /* CLAUDE 2026-12-17 (lane H) H6: prefetch the symbol of the seed H_PFN slots ahead */
            if(j>=H_PFN) pf_sym(&s,order[j-H_PFN],wide);
            int p=order[j];
            order[j]=-1;
            order[--s.cursor[symbol(&s,p,wide)]]=p;
        }
        PROBE(P_FSEED);
        /* CLAUDE 2026-12-17 (lane H): the last induction; at the byte level of b4_forward_col() it also writes
         * the column and the rows (H1) */
        if(!wide && s.col) induce(&s,order,0,P_FIND_L,1,0);
        else induce(&s,order,wide,P_FIND_L,0,1);
    }
    result=0;
done:
    PROBE(P_FREE);
    free(s.types);
    free(s.lms);
    free(s.count);
    return result;
}
/* CLAUDE 2026-12-17 C5: the integer levels; the recursion goes through this out-of-line function so that
 * the always-inlined body is instantiated exactly twice (bytes and ids). */
static int sort_ids(Level s,int32_t *order) {
    PROBE_DOWN();
    int rc=sort_level(s,order,1);
    PROBE_UP();
    return rc;
}
/* CLAUDE 2026-12-17 (lane H): b4_sa()'s body, with the column target of b4_forward_col() (H1; NULL: none) */
static int sort_bytes(const uint8_t *src,int32_t *a,int n,Col *col) {
    if(!a || !src || n<0 || n>B4_MAX) return -1;
    PROBE_ENTER(n);
    return sort_level((Level){.bytes=src,.n=n,.alphabet=256,.col=col},a,0);
}
int b4_sa(const uint8_t *src,int32_t *a,int n,int threads) {
    (void)threads;
    return sort_bytes(src,a,n,NULL);
}
/* CLAUDE 2026-12-17 (lane C): the column loop of Codex's b4_forward(), factored out so that two entry points
 * share it, and with sampled rows for any step >= 1. Codex's frame sampled one row per block (step = 4 MiB, a
 * power of two, tested with a mask); lane C's P4J1 frame samples R = 8 or 16 rows per block at text positions
 * k*step with step = ceil(n/R), which is not a power of two, so the chains of the inverse have equal lengths.
 * A power-of-two step keeps Codex's mask test (same instructions, same rows as before); any other step uses one
 * division per suffix. rows[p/step] = 1 + rank of the suffix at p, exactly as before. dest may be the byte view
 * of a itself: byte j is written after a[0..j-1] have been read and j <= i+1 <= 4i for i >= 1 (byte 1 is
 * written after a[0] was read), so no unread suffix is overwritten (Codex used the same trick for out==src). */
static void column(const uint8_t *src,uint8_t *dest,const int32_t *a,int n,int step,int32_t *rows) {
    uint8_t last=src[n-1];
    int j=1;
    if(!(step&(step-1))) {
        for(int i=0;i<n;i++) {
            int p=a[i];
            if(!(p&(step-1))) rows[p/step]=i+1;
            if(p) dest[j++]=src[p-1];
        }
    } else {
        unsigned st=(unsigned)step;
        for(int i=0;i<n;i++) {
            int p=a[i];
            if(!((unsigned)p%st)) rows[(unsigned)p/st]=i+1;
            if(p) dest[j++]=src[p-1];
        }
    }
    dest[0]=last;
}
/* CLAUDE 2026-12-17 (lane C): step may now be any value >= 1 (was: a power of two >= 2); see column(). */
int b4_forward(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,int32_t *rows,int threads) {
    if(!out || !rows || step<1) return -1;
    int rc=b4_sa(src,a,n,threads);
    if(rc) return rc;
    if(!n) { rows[0]=0; return 0; }
    uint8_t *dest=out==src?(uint8_t *)a:out;
    column(src,dest,a,n,step,rows);
    if(out==src) memcpy(out,dest,(size_t)n);
    return 0;
}
/* CLAUDE 2026-12-17 (lane C): new entry point for the P4J1 frame. Same sort, column and rows as b4_forward(),
 * but the column is left in the first n bytes of a (the suffix array is consumed as the column is written),
 * so the encoder needs no separate n-byte column buffer: a P4J1 block of n bytes costs 4n (a) instead of
 * Codex's 5n (a and the column), which matters for 32 MiB blocks. The caller may use bytes n..4n-1 of a as
 * scratch afterwards. */
/* CLAUDE 2026-12-17 (lane H) H1: the column and the rows are written by the last induction sweep (see Col and
 * induce()); what is left here is to move the column from bytes 3n.. of a to the front, without the primary
 * slot: column[0] = T[n-1], then the bytes of slots 0..n-1 except the primary one (rows[0]-1, the slot of
 * suffix 0), exactly as column() wrote them. Inputs of fewer than 2 bytes take column() as before. */
int b4_forward_col(const uint8_t *src,int32_t *a,int n,int step,int32_t *rows,int threads) {
    if(!a || !rows || step<1) return -1;
    if(n<2) {
        int rc=b4_sa(src,a,n,threads);
        if(rc) return rc;
        if(!n) { rows[0]=0; return 0; }
        column(src,(uint8_t *)a,a,n,step,rows);
        return 0;
    }
    Col col={.bytes=(uint8_t *)a,.rows=rows,.step=(uint32_t)step};
    /* step = d * 2^shift with d odd; inv = d^-1 mod 2^32 (Newton: each step doubles the correct low bits, 5 steps
     * from 3 bits); q is a multiple of step iff rotr(q*inv, shift) <= floor((2^32-1)/step) */
    uint32_t d=(uint32_t)step;
    while(!(d&1)) { d>>=1; col.shift++; }
    uint32_t inv=d;
    for(int t=0;t<5;t++) inv*=2-d*inv;
    col.inv=inv; col.lim=UINT32_MAX/(uint32_t)step;
    (void)threads;
    int rc=sort_bytes(src,a,n,&col);
    if(rc) return rc;
    uint8_t *b=(uint8_t *)a;
    size_t primary=(size_t)rows[0]-1,N=(size_t)n;
    memmove(b+1,b+3*N,primary);
    memmove(b+1+primary,b+3*N+primary+1,N-1-primary);
    b[0]=src[n-1];
    PROBE(P_COLUMN);
    return 0;
}

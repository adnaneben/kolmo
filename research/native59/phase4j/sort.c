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
#include "transform.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *bytes;
    const int32_t *ids;
    uint64_t *types;   /* CLAUDE 2026-12-17 C4: 64-bit words instead of bytes */
    uint64_t *lms;     /* CLAUDE 2026-12-17 C2: bit p set iff p is a boundary (LMS position) */
    int n,alphabet;
    int32_t *count, *cursor;
} Level;

#define INLINE static inline __attribute__((always_inline))
/* CLAUDE 2026-12-17 C5: wide is a literal at every call site after inlining. */
INLINE int symbol(const Level *s,int i,const int wide) {
    return wide ? s->ids[i] : s->bytes[i];
}
INLINE int small(const Level *s,int i) {
    return (int)((s->types[i>>6]>>(i&63))&1);
}
/* CLAUDE 2026-12-17 C2: one bit test instead of small(i) && !small(i-1). */
INLINE int boundary(const Level *s,int i) {
    return i>0 && ((s->lms[i>>6]>>(i&63))&1);
}
INLINE void buckets(Level *s,int end) {
    int k=0;
    for(int c=0;c<s->alphabet;c++) {
        s->cursor[c]=k+(end?s->count[c]:0);
        k+=s->count[c];
    }
}
/* Empty slots are -1. Induction reads a suffix only after its final
 * predecessor of the same type sorts in the direction of the scan. */
INLINE void induce(Level *s,int32_t *order,const int wide) {
    buckets(s,0);
    int last=s->n-1;
    order[s->cursor[symbol(s,last,wide)]++]=last;
    for(int j=0;j<s->n;j++) {
        int p=order[j]-1;
        if(p>=0 && !small(s,p)) order[s->cursor[symbol(s,p,wide)]++]=p;
    }
    buckets(s,1);
    for(int j=s->n;j--;) {
        int p=order[j]-1;
        if(p>=0 && small(s,p)) order[--s->cursor[symbol(s,p,wide)]]=p;
    }
}
/* CLAUDE 2026-12-17 C1: replaces Codex's same(). x and y are distinct boundaries with the same recorded
 * length len>0; the substrings cover x..x+len-1 and y..y+len-1, both closing boundaries included. */
INLINE int equal(const Level *s,int x,int y,int len,const int wide) {
    for(int d=0;d<len;d++) if(symbol(s,x+d,wide)!=symbol(s,y+d,wide)) return 0;
    return 1;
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
    int m=0;
    for(size_t w=0;w<words;w++) {
        uint64_t before=(s.types[w]<<1)|(w?s.types[w-1]>>63:1);
        s.lms[w]=s.types[w]&~before;
        m+=__builtin_popcountll(s.lms[w]);
    }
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
    induce(&s,order,wide);
    if(m>1) {
        /* CLAUDE 2026-12-17 C3: after the right-to-left sweep cursor[c] is the first small suffix of
         * bucket c; boundaries are small, so only the tails need to be looked at. The boundaries come out
         * in the same (sorted) order as Codex's full scan. k never passes the read position. */
        int k=0,end=0;
        for(int c=0;c<s.alphabet;c++) {
            end+=s.count[c];
            for(int i=s.cursor[c];i<end;i++) {
                int p=order[i];
                if(boundary(&s,p)) order[k++]=p;
            }
        }
        if(k!=m) { result=-1; goto done; }
        /* Adjacent boundary positions differ by at least two. Consequently
         * floor(p/2) is unique. A backwards compaction cannot clobber
         * any unread name, even at the maximum density. */
        /* CLAUDE 2026-12-17 C1: the same slot first holds the substring length (distance to the next
         * boundary, inclusive; 0 for the last one, which runs into the terminal). */
        int after=-1;
        for(size_t w=words;w--;) for(uint64_t b=s.lms[w];b;) {
            int bit=63-__builtin_clzll(b);
            b^=(uint64_t)1<<bit;
            int i=(int)(w<<6)+bit;
            order[m+i/2]=after<0?0:after-i+1;
            after=i;
        }
        int classes=0,prev=0,prevlen=0;
        for(int j=0;j<m;j++) {
            int y=order[j],len=order[m+y/2];
            if(!(j && len && len==prevlen && equal(&s,prev,y,len,wide))) classes++;
            order[m+y/2]=classes-1;
            prev=y; prevlen=len;
        }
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
            int rc=sort_ids((Level){.ids=ids,.n=m,.alphabet=classes},order);
            if(rc) { result=rc; goto done; }
            if(wide) {
                s.count=calloc((size_t)s.alphabet,2*sizeof(int32_t));
                if(!s.count) { result=-2; goto done; }
                s.cursor=s.count+s.alphabet;
                for(int i=0;i<n;i++) s.count[symbol(&s,i,1)]++;
            }
            /* CLAUDE 2026-12-17 C2: ascending bit walk (Codex: for(i=1;i<n;i++) if(boundary(i))). */
            for(size_t w=0;w<words;w++) for(uint64_t b=s.lms[w];b;b&=b-1)
                ids[k++]=(int)(w<<6)+__builtin_ctzll(b);
            for(int j=0;j<m;j++) order[j]=ids[order[j]];
        }
        memset(order+m,0xff,(size_t)(n-m)*sizeof *order);
        buckets(&s,1);
        for(int j=m;j--;) {
            int p=order[j];
            order[j]=-1;
            order[--s.cursor[symbol(&s,p,wide)]]=p;
        }
        induce(&s,order,wide);
    }
    result=0;
done:
    free(s.types);
    free(s.lms);
    free(s.count);
    return result;
}
/* CLAUDE 2026-12-17 C5: the integer levels; the recursion goes through this out-of-line function so that
 * the always-inlined body is instantiated exactly twice (bytes and ids). */
static int sort_ids(Level s,int32_t *order) {
    return sort_level(s,order,1);
}
int b4_sa(const uint8_t *src,int32_t *a,int n,int threads) {
    (void)threads;
    if(!a || !src || n<0 || n>B4_MAX) return -1;
    return sort_level((Level){.bytes=src,.n=n,.alphabet=256},a,0);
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
int b4_forward_col(const uint8_t *src,int32_t *a,int n,int step,int32_t *rows,int threads) {
    if(!a || !rows || step<1) return -1;
    int rc=b4_sa(src,a,n,threads);
    if(rc) return rc;
    if(!n) { rows[0]=0; return 0; }
    column(src,(uint8_t *)a,a,n,step,rows);
    return 0;
}

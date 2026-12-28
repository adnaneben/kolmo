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
#include "algo/par.h"   /* CLAUDE 2026-12-18 (lane K): Kolmo's crew (src/algo/par.c) for the threaded sort (K1) */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sort_probe.h"

typedef struct {
    const uint8_t *bytes;
    const int32_t *ids;
    uint64_t *types;   /* CLAUDE 2026-12-17 C4: 64-bit words instead of bytes */
                       /* CLAUDE 2026-12-24 (lane RF): TWO MEANINGS, IN TURN (R5-verify-review nit N3/7). Until the
                        * level's boundaries are named, bit p is the type of position p (1 = S, the classification).
                        * From the naming on (sort_level(): pname() or the one-thread naming loop) the same words
                        * are overwritten with the CLASS-HEAD bitmap: bit j set iff the j-th boundary in sorted
                        * order starts a new class; that is what the child level reads as Level.heads, also after it
                        * returns (the recount). A reader must therefore not use `types` as position types after
                        * the naming has started (no reader does today: pcls_job() and the boundary pass run
                        * before it; induce(), pind(), pmap_job(), sublen(), newclass(), equal() and try_ls() do not
                        * read it), and must not write it while a child level may still read its heads. Kept as one
                        * buffer because a separate heads bitmap would cost n/64 words more per level; no time or
                        * memory is gained by a second name for the same words. */
    uint64_t *lms;     /* CLAUDE 2026-12-17 C2: bit p set iff p is a boundary (LMS position) */
    int n,alphabet;
    int32_t *count, *cursor;
    struct Col *col;   /* CLAUDE 2026-12-17 (lane H) H1: set at the byte level of b4_forward_col() only */
    struct Par *par;   /* CLAUDE 2026-12-18 (lane K) K1: the thread team of one block sort; NULL = one thread (the
                        * code of lanes A and H, unchanged). Inherited by the integer levels. See "K1" below. */
    int32_t *spare;    /* CLAUDE 2026-12-18 (lane N) N1: a free region of an ancestor's order array (slots that no
                        * deeper level writes), nspare slots; NULL at the byte level. Used by ls_sort() only. */
    size_t nspare;
    const uint64_t *heads; /* CLAUDE 2026-12-24 (lane V) V1: integer levels only: bit j set iff the j-th boundary in
                        * the parent's sorted order starts a new class (the parent's naming test), j < n. The parent
                        * keeps it in its own type bitmap, which it no longer reads after its boundaries are found.
                        * This level's symbol counts are read from it (counts_from_heads()); NULL at the byte level. */
    unsigned placed;   /* CLAUDE 2026-12-24 (lane M1) M1-1: which of this level's arrays lvl_alloc() placed inside the
                        * inherited free region (spare) instead of allocating them: L_BITS (types and lms), L_COUNT
                        * (count and cursor). lvl_count_drop(), lvl_count_again() and lvl_free() release only what
                        * was allocated. 0 at the byte level (no spare) and whenever nothing fits. */
} Level;

#define INLINE static inline __attribute__((always_inline))
/* CLAUDE 2026-12-24 (lane P0): ALLOCATION HELPERS OF THE SORTER, NO CHANGE OF BEHAVIOUR. Round 6 (plan/ROUND6.md,
 * section 4) gives lane M1 the sorter's memory and lane E1 the threaded steps of sort_level(); both edit sort.c. So
 * that neither has to touch the other's functions, every heap allocation of the sorter now goes through the helpers
 * below, which call exactly what the code called before (calloc with the same total size, malloc, free):
 *  - sx_alloc(bytes, zero) / sx_free(p, bytes): one buffer; zero = 1 is calloc(1, bytes), 0 is malloc(bytes). sx_free()
 *    takes the buffer's byte count, unused today (free()), so that a later body (M1: mmap for large buffers) can
 *    release it without a size table. Used for ls_sort()'s bucket starts `st` and par_new()'s window buffer `cw`.
 *  - lvl_alloc(): a level's two bitmaps (types, lms) and its bucket array (count and cursor);
 *  - lvl_count_drop() / lvl_count_again(): the integer levels free their bucket array while the child level sorts and
 *    count it again afterwards (lane C's C8);
 *  - lvl_free(): the three buffers at the end of sort_level();
 *  - lvl_child_spare(): the free region handed to the child level (lane N's N1).
 * Was: the same calls written out in sort_level(), ls_sort() and par_new()/par_free(). The helpers are always inlined;
 * the sizes are those of the old calls (calloc(words, 8) is now calloc(1, 8 * words): the same bytes, zeroed; words
 * <= 2^25 and alphabet < 2^31, so no product here can wrap a 64-bit size_t). M1 owns the helpers' bodies this round;
 * their call sites stay where they are (ROUND6.md, "Rules common to all briefs"). */
/* CLAUDE 2026-12-24 (lane M1) M1-2: NO STALE PAGES. A sorter buffer of SX_MAP bytes or more (1 MiB) is mapped
 * (anonymous mmap: zero pages, so calloc's contract holds) and unmapped by sx_free(), whose byte count P0 added for this.
 * Why: freed large blocks stay resident in the macOS allocator's cache (lanes/T.md, "tried and dropped"; T measured
 * that malloc_zone_pressure_relief() releases nothing), and a later request of another size cannot reuse them, so
 * every level array that a block freed was still counted in the process's peak (lane M1's ledger: devstral, the
 * byte level's bitmaps 2 x 2.4 MiB per block and the fallback level arrays). munmap returns the pages at once. Smaller
 * buffers (the byte level's 2 KiB count, ls_sort()'s small st, the threaded sort's window arrays below 1 MiB) keep
 * malloc. Windows (no mmap): malloc as before. P4J_SX_MAP / P4J_SX_UNMAP may be predefined by a test that counts the
 * mapped bytes too (heap_check.c). The bytes of the sort do not depend on where its buffers are. */
#if defined(_WIN32)
INLINE void *sx_alloc(size_t bytes,int zero) { return zero?calloc(1,bytes):malloc(bytes); }
INLINE void sx_free(void *p,size_t bytes) { (void)bytes; free(p); }
#else
#include <sys/mman.h>
#ifndef SX_MAP
#define SX_MAP ((size_t)1<<20)
#endif
#ifndef P4J_SX_MAP
#define P4J_SX_MAP(len) mmap(NULL,(len),PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0)
#define P4J_SX_UNMAP(p,len) munmap((p),(len))
#endif
INLINE void *sx_alloc(size_t bytes,int zero) {
    if(bytes>=SX_MAP) { void *p=P4J_SX_MAP(bytes); return p==MAP_FAILED?NULL:p; }
    return zero?calloc(1,bytes):malloc(bytes);
}
INLINE void sx_free(void *p,size_t bytes) {
    if(!p) return;
    if(bytes>=SX_MAP) P4J_SX_UNMAP(p,bytes); else free(p);
}
#endif
/* the bucket array's bytes: count and cursor, alphabet entries each (as calloc(alphabet, 2*sizeof(int32_t)) did) */
INLINE size_t lvl_count_bytes(const Level *s) { return (size_t)s->alphabet*2*sizeof(int32_t); }
INLINE size_t lvl_words(const Level *s) { return ((size_t)s->n+63)/64; }
/* ====================================================================================================================
 * CLAUDE 2026-12-24 (lane M1) M1-1: THE INTEGER LEVELS' ARRAYS INSIDE THE ORDER ARRAY (same suffix array, same frames).
 *
 * Measured (plan/ROUND6.md lane M1; lanes/M1.md step 0b, probes-m1/ledger.sh): the largest heap buffer of the sorter
 * after the order array is level 1's bucket array, count and cursor, 8 bytes per class: 18.7 and 19.8 MiB for the two
 * blocks of the devstral gguf (2.45 and 2.60 million classes), 5-8 MiB on owid_co2.db, fastq, akiyo, AppleGothic and
 * webster. It was a calloc, live during the level's own work, so it sat on top of the order array (4 bytes per input
 * byte) in the encoder's peak; and after its free the macOS allocator kept its pages resident (its large-block cache),
 * where block 1 of a two-block frame could not reuse them (another size): the devstral peak was 48 MiB above x + y +
 * order, lanes/T.md.
 *
 * Where it goes now. An integer level L inherits a FREE REGION of an ancestor's order array (Level.spare, nspare
 * slots; lane N's N1): the slots [m, n-m) of an ancestor level are unused while its descendants run, as a descendant
 * only uses the ancestor's [0, m) (its own order array) and [n-m, n) (its text). lvl_alloc() puts
 *  - count/cursor (2*alphabet slots) at the START of that region when it fits, and
 *  - the two bitmaps (types and lms, 2*words 64-bit words) at its END (8-byte aligned) when both fit;
 * and calloc remains the fallback for whatever does not fit (the old code path, same sizes). The bitmaps are then
 * CARVED out of the region: s->nspare is shortened to end before them, so neither lvl_child_spare() (the region handed
 * to the child level) nor try_ls() (lane N's doubling, which works in the larger of [m, n-m) and the inherited region)
 * can hand those slots on while they are live: the bitmaps are live until this level ends (types holds the class
 * heads that the child reads as Level.heads; lms is read by the map-back after the child). The count/cursor area is
 * NOT carved: it is dead while the child level sorts (lane C's C8: lvl_count_drop() before the recursion), so the child
 * (or try_ls()) may use those slots, and lvl_count_again() puts the recount's array at the same place once the child
 * has returned (everything the child placed or allocated is dead by then: its result is in order[0..m)).
 * Why the region is free for exactly this level's life: L's region is either its parent P's carved region (P's own
 * bitmaps excluded) or P's [mP, nP-mP), which neither P's live arrays (allocated, or in P's region) nor L's order array
 * (P's [0, mP)) nor L's text (P's [nP-mP, nP)) overlap; L's own order array and text lie in [0, n) of L, i.e. in P's
 * [0, mP) and [nP-mP, nP); and the byte level's column (lane H's H1: bytes 3N+j) is written only by the byte level's
 * last sweep, after every integer level has ended. Placed arrays are zeroed with memset (calloc's contract, which the
 * classification's histogram path relies on; counts_from_heads() and the bitmap passes overwrite every word anyway).
 * The suffix array is unique, so the placement cannot change it; every intermediate value is also the same (same
 * names, same reduced strings): only the addresses of three arrays change. One indirect effect: the carved bitmaps make
 * the inherited region 2*words 64-bit words shorter for the child and try_ls(), which may (rarely) change WHICH of the
 * two equivalent sorters a deeper level uses (doubling or SA-IS: same result) or send a deeper array to the calloc
 * fallback; probes-m1 logs try_ls()'s decisions before and after (lanes/M1.md).
 * Literature: induced sorting (Nong, Zhang and Chan, "Linear suffix array construction by almost pure induced-sorting",
 * DCC 2009; "Two efficient algorithms for linear time suffix array construction", IEEE Trans. Computers 60(10), 2011);
 * the reuse of the order array's free part for the recursion's working arrays follows the free-region argument of
 * Nong, "Practical linear-time O(1)-workspace suffix sorting for constant alphabets", ACM TOIS 31(3), 2013 (no code
 * of it is used; its point that the reduced problem leaves most of the array free is the one used here).
 * frame.c's sorter_heap() is unchanged: it counts every array as allocated, which is still the worst case (the
 * fallback); see lanes/M1.md, step 4.
 * ==================================================================================================================== */
enum { L_BITS=1, L_COUNT=2 };
/* bytes of the two bitmaps together (types, then lms; each words 64-bit words) */
INLINE size_t lvl_bits_bytes(size_t words) { return 2*words*sizeof(uint64_t); }
/* types, lms (words 64-bit words each, zeroed) and count (zeroed); the caller tests the three pointers (was
 * sort_level(): s.types=calloc(words,...); s.lms=calloc(words,...); s.count=calloc(alphabet,8)) */
INLINE void lvl_alloc(Level *s,size_t words) {
    /* CLAUDE 2026-12-24 (lane M1) M1-1: placed in the inherited free region when they fit (see above) */
    s->placed=0;
    size_t cb=lvl_count_bytes(s),bb=lvl_bits_bytes(words);
    if(s->spare && s->nspare) {
        uintptr_t lo=(uintptr_t)s->spare,hi=(uintptr_t)(s->spare+s->nspare);
        uintptr_t bits=(hi&~(uintptr_t)7)-bb; /* the bitmaps' start: 8-aligned, ending at or below hi */
        if(hi-lo>=bb+cb+8 && bits>=lo+cb) {
            s->types=(uint64_t *)(void *)bits;
            s->lms=s->types+words;
            memset(s->types,0,bb);
            s->nspare=(size_t)(bits-lo)/sizeof *s->spare; /* carved: the region now ends before the bitmaps */
            s->placed|=L_BITS;
        }
        if(cb<=s->nspare*sizeof *s->spare) {
            s->count=s->spare;
            memset(s->count,0,cb);
            s->placed|=L_COUNT;
        }
    }
    if(!(s->placed&L_BITS)) {
        s->types=sx_alloc(words*sizeof *s->types,1);
        s->lms=sx_alloc(words*sizeof *s->lms,1);
    }
    if(!(s->placed&L_COUNT)) s->count=sx_alloc(cb,1);
}
/* the integer level's bucket array is dropped while the child level sorts (was: free(s.count); s.count=NULL;
 * s.cursor=NULL;) */
/* CLAUDE 2026-12-24 (lane M1) M1-1: a placed array is not freed (its slots are free for the child level) */
INLINE void lvl_count_drop(Level *s) {
    if(!(s->placed&L_COUNT)) sx_free(s->count,lvl_count_bytes(s));
    s->count=NULL; s->cursor=NULL;
}
/* and allocated again, zeroed, for the recount; 0 when done, -1 when the allocation failed (was: s.count=calloc(...);
 * if(!s.count) fail; s.cursor=s.count+s.alphabet;) */
/* CLAUDE 2026-12-24 (lane M1) M1-1: a placed array goes back to the start of the region (the child has returned) */
INLINE int lvl_count_again(Level *s) {
    if(s->placed&L_COUNT) { s->count=s->spare; memset(s->count,0,lvl_count_bytes(s)); }
    else s->count=sx_alloc(lvl_count_bytes(s),1);
    if(!s->count) return -1;
    s->cursor=s->count+s->alphabet;
    return 0;
}
/* the end of sort_level() (was: free(s.types); free(s.lms); free(s.count);); any of them may be NULL */
/* CLAUDE 2026-12-24 (lane M1) M1-1: only what was allocated is freed */
INLINE void lvl_free(Level *s) {
    size_t words=lvl_words(s);
    if(!(s->placed&L_BITS)) {
        sx_free(s->types,words*sizeof *s->types);
        sx_free(s->lms,words*sizeof *s->lms);
    }
    if(!(s->placed&L_COUNT)) sx_free(s->count,lvl_count_bytes(s));
}
/* the free region the child level inherits: this level's [m, n-m) of the order array when it is larger than the one
 * this level inherited, else the inherited one (was in sort_level(): int32_t *csp=s.spare; size_t cns=s.nspare;
 * if((size_t)(n-2*m)>cns) { csp=order+m; cns=(size_t)(n-2*m); }) */
INLINE void lvl_child_spare(const Level *s,int32_t *order,int n,int m,int32_t **csp,size_t *cns) {
    *csp=s->spare;
    *cns=s->nspare;
    if((size_t)(n-2*m)>*cns) { *csp=order+m; *cns=(size_t)(n-2*m); }
}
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
    /* CLAUDE 2026-12-26 (lane BF): run-head counts of the column, filled by the one-thread last sweep (bf_emit_counted())
     * for b4_forward_col_counted(); cnt NULL (b4_forward_col(), b4_sa()) leaves induce() as it was. cnt[k][c] = number of
     * runs of byte c in segment k of the finished column (k < K, segment k = column[n*k/K .. n*(k+1)/K), its first byte
     * heading a run: pjm.c's segments and choose_depths()'s w[]). counted is set to 1 when the counts are complete
     * (they are not when the byte level ran on the thread team: pind() does not count). */
    uint32_t (*cnt)[256];
    int K,counted;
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
/* ====================================================================================================================
 * CLAUDE 2026-12-26 (lane BF) (a): THE LAST SWEEP COUNTS THE COLUMN'S RUN HEADS (byte level, one thread; same suffix
 * array, same column, same rows, same frames).
 *
 * Why. The PJM encoder shapes each segment's head tree from w[c], the number of runs of byte c in the segment
 * (model/pjm.c choose_depths()). It counted them in a separate pass over the column: 1.43 c/B of lite's model encode,
 * 6.75 instructions per byte (lanes/BF.md step 0, probes-bf/bfcyc.c, the 33 block-sorted strings). This sweep already
 * produces every column byte (lane H's H1), so it can count the runs as it writes them.
 *
 * Which column. b4_forward_col() turns the slot bytes cb[j] (slot j, written at bytes 3n + j) into the column c[0..n):
 * c[0] = T[n-1], then the slots in order without the primary slot P (the slot of suffix 0): c[i] = cb[i-1] for
 * 1 <= i <= P, c[i] = cb[i] for i > P. The sweep runs j = n-1 down to 0, so it meets the column from its end: slot j
 * is index i = j while j > P and i = j + 1 once P has been passed (q == 0 marks P; slot P itself is not in the
 * column). Every index 1..n-1 is met exactly once, in descending order.
 *
 * What is counted. h(i) = (c[i] != c[i-1]) for i >= 1. At index i the sweep holds x = c[i] and xp = c[i+1] (the byte
 * of the index met before), and adds h(i+1) to the cell of xp. Segment k (k < K) is [lo_k, lo_{k+1}), lo_k = n*k/K;
 * its count of byte c is w_k[c] = #{i in segment k: c[i] = c and (i == lo_k or h(i))}. The adds are CUMULATIVE over the
 * sweep; just after the pair (lo_k - 1, lo_k) has been added (at index i = lo_k - 1, for k = K-1 down to 1), the running
 * totals are copied into cnt[k]: they then hold every h(i) with i >= lo_k. After the sweep: h(1) and the head at index
 * 0 are added (c[0] = T[n-1] is known from the start), the totals become cnt[0], and cnt[k] - cnt[k+1] gives each
 * segment's own adds. Three corrections make them w_k: the first add of the sweep (index n-1) used xp = 0 as a stand-in
 * for the missing c[n]: subtract (c[n-1] != 0) from byte 0 of the last segment; at each segment start lo_k (k >= 1)
 * the head is 1 whatever h says: add (c[lo_k] == c[lo_k - 1]) to byte c[lo_k] of segment k.
 *
 * Cost per slot: one add of 0 or 1 to a 256-entry table (no branch per run, as lane W's W3a in choose_depths()), the
 * tables used in turn (j mod BF_WAYS) so that the adds inside a run do not wait on one another's stores (W3a's
 * argument), and one test for the primary slot (well predicted). The copies at segment starts cost no test per slot
 * (see the loop). The tables are BF_WAYS KiB on the stack (2 KiB). Everything else is induce()'s emit loop, statement for statement: the same insertions in the
 * same order, the same column bytes and rows. */
#ifndef BF_WAYS
#define BF_WAYS 2   /* tables used in turn; a power of two. probes-bf measured 1, 2 and 4 (lanes/BF.md step 0): 2 is kept */
#endif
INLINE uint32_t bf_lo(int n,int K,int k) { return (uint32_t)((uint64_t)(uint32_t)n*(uint32_t)k/(uint32_t)K); }
INLINE void bf_total(const uint32_t (*t)[256],uint32_t *dst) {
    for(int c=0;c<256;c++) { uint32_t v=0; for(int w=0;w<BF_WAYS;w++) v+=t[w][c]; dst[c]=v; }
}
/* CLAUDE 2026-12-26 (lane R8): out of line (was INLINE, i.e. always_inline). Lane BF measured the option and left it
 * to the integrator (lanes/BF.md "Memory"): inlined, this loop was copied into several induce() instances and sort.c's
 * text grew by 9,892 bytes; out of line it is one copy (+2,968 bytes), called once per final sweep. In the integrated
 * build this takes one 16 KiB image page off the encoder's ru_maxrss preset maxima (+48..80 -> +32..48 KiB against the
 * base) and 16-48 KiB off the decoder's (+16..64 -> +0..32), at the same instructions (lite 358.9 / 358.8 i/B) and
 * no measurable speed change (two 1T sessions: lite +0.04%, mix -0.29%, fast +0.14% encode; lanes/R8.md). */
static __attribute__((noinline)) void bf_emit_counted(Level *s,int32_t *order) {
    const int n=s->n,D=H_DIST,K=s->col->K;
    int32_t *cur=s->cursor;
    Col *col=s->col;
    uint8_t *cb=col->bytes+3*(size_t)n;
    uint32_t (*cnt)[256]=col->cnt;
    uint32_t t[BF_WAYS][256];
    memset(t,0,sizeof t);
    int xp=0,sh=0,k=K-1,P=-1;
    /* The copies into cnt[k] are made between two pieces of the sweep, not tested for in every slot: the inner loop
     * runs down to the slot jt of index lo_k - 2 (exclusive) and its exit test replaces induce()'s j >= 0. When it stops
     * there, every index >= lo_k - 1 has been met (or the primary slot sits between: it adds nothing), so the totals hold
     * every h(i) with i >= lo_k. jt is computed as if i = j and lowered by one when the primary slot is passed (sh). With
     * no copy left, jt = -1: the loop ends after slot 0. b4_forward_col_counted() makes lo_1 >= 4, so jt >= 1 while
     * copies are left. */
    int jt=k>=1?(int)bf_lo(n,K,k)-2:-1;
    int j=n-1;
    for(;;) {
        for(;j>jt;j--) {
            int a=j-D>=0?j-D:0;
            int pa=(order[a]&~FLAG)-1;
            __builtin_prefetch(&s->bytes[clamp0(pa)]);
            int v=order[j];
            int q=v&~FLAG,x=s->bytes[clamp0(q-1)];
            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); order[--cur[x]]=(q-1)|predflag(s,q-1,x,0,1); }
            cb[j]=(uint8_t)x;
            if(q>=0 && divides(col,(uint32_t)q)) col->rows[(uint32_t)q/col->step]=j+1;
            /* the primary slot: not in the column; later indices sit one slot lower (a pending stop slot jt < j too) */
            if(__builtin_expect(q==0,0)) { P=j; sh=1; jt-=k>=1; continue; }
            t[j&(BF_WAYS-1)][xp]+=x!=xp;
            xp=x;
        }
        if(k<1) break;
        bf_total((const uint32_t (*)[256])t,cnt[k]);
        k--;
        jt=k>=1?(int)bf_lo(n,K,k)-2-sh:-1;
    }
    /* xp = c[1] now; c[0] = T[n-1]; h(1) and the head at 0 (segment 0) */
    int c0=s->bytes[n-1];
    t[0][xp]+=xp!=c0;
    t[0][c0]+=1;
    bf_total((const uint32_t (*)[256])t,cnt[0]);
    for(int kk=0;kk+1<K;kk++) for(int c=0;c<256;c++) cnt[kk][c]-=cnt[kk+1][c];
    /* the column byte at index i (1 <= i < n), from the slot bytes and the primary slot P */
#define BF_C(i) ((i)==0?c0:cb[(i)-1<P?(i)-1:(i)])
    cnt[K-1][0]-=BF_C(n-1)!=0;
    for(int kk=1;kk<K;kk++) {
        int lo=(int)bf_lo(n,K,kk);
        cnt[kk][BF_C(lo)]+=BF_C(lo)==BF_C(lo-1);
    }
#undef BF_C
    col->counted=1;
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
    /* CLAUDE 2026-12-26 (lane BF): the last sweep with run-head counts (b4_forward_col_counted(), byte level, one thread) */
    if(emit && !wide && col->cnt) { bf_emit_counted(s,order); PROBE(stage+1); return; }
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
/* ====================================================================================================================
 * CLAUDE 2026-12-25 (lane EN) EN1: THE BYTE LEVEL'S FIRST INDUCTION NAMES THE LMS SUBSTRINGS AS IT SORTS THEM (one
 * thread; same suffix array, same names, same frames).
 *
 * Before: the first induction (induce(), stage P_IND_L, m > 1) sorted the LMS substrings; the compaction gathered the
 * boundaries in sorted order; then the naming loop compared each boundary's substring with the previous one's: its
 * length from the boundary bitmap (sublen()) and its bytes read from the TEXT at two random places (newclass() /
 * equal()). Lane V measured that text read as about half of the byte level's naming (lanes/V.md section 3, V2's
 * timing build), and the naming as 17% of the sort (2.76 of 15.65 ns/B on webster).
 * Now: the induction already orders the substrings by comparing them one symbol at a time, so it can also record
 * WHERE two neighbours differ (difference-bit naming during induced sorting, as in eSAIS: Timo Bingmann, Johannes
 * Fischer and Vitaly Osipov, "Inducing suffix and LCP arrays in external memory", ALENEX 2013, and ACM Journal of
 * Experimental Algorithmics 21, 2016; written here from that description; naming during induction may also be done by
 * libsais, whose source was not opened). The naming loop then reads one bit per boundary and no text.
 *
 * The key of a slot. In this first induction every suffix i is placed by key(i): for a seed (a boundary placed at the
 * end of its bucket before the sweeps) key = T[i] alone, so all seeds of one bucket have the same key (their order
 * there is arbitrary: descending text order); for any other suffix, key(i) = T[i] key(i+1), where i+1 is the suffix
 * that induced i. Following the chain, key(j) of a boundary j is T[j..j'] (j' the next boundary) ended by the seed's
 * end mark, i.e. exactly the LMS substring with its length; the last substring runs into the terminal through the
 * suffix n-1 (key T[n-1] followed by the terminal), which no other key equals. So two boundaries get the same name
 * in the old loop (same length, same bytes: C1's test) iff their keys are equal. The sweeps place the suffixes in key
 * order (Nong, Zhang and Chan 2009/2011: that is why SA-IS's first induction sorts the LMS substrings), so slots with
 * equal keys are contiguous, and a slot is read only once it is final.
 *
 * What is recorded. A running class number `cid` counts, along each sweep's scan, the places where the key changes
 * between two consecutively scanned slots. When slot j induces suffix p into bucket x = T[p], the new entry's key
 * equals that of the previous entry inserted into bucket x in this sweep (its neighbour in the bucket) iff their
 * inducers had the same key, i.e. the same cid (they were scanned in key order with no change in between); last[x]
 * keeps the cid of bucket x's previous inducer. One bit per slot carries it, EN_CB (bit 29: positions are below 2^27 =
 * B4_MAX, FLAG is bit 30, so bits 27-29 are free, as lane H's H2 argued for FLAG):
 *  - left-to-right sweep (large suffixes, inserted upwards from the bucket's head): CB = "differs from the entry to
 *    my LEFT" (the previous insertion into the bucket; the first insertion into a bucket always differs: the slot to
 *    its left is in a lower bucket). The seeds: CB on the lowest seed of each bucket only (a large entry or a lower
 *    bucket is to its left; the other seeds of the bucket share its key). The suffix n-1: CB, and last[] = -2, so the
 *    next entry of its bucket differs too.
 *  - right-to-left sweep (small suffixes, inserted downwards from the bucket's end; they are marked EN_SB, bit 28):
 *    CB = "differs from the entry to my RIGHT" (the previous insertion into the bucket; the first one sits at the
 *    bucket's top, whose right neighbour is in a higher bucket). This sweep reads the large entries of the first sweep
 *    as they are; it never reads a seed (every small slot is filled again before the scan reaches it).
 *    When the scan moves from slot j+1 to slot j, the key changes iff: j+1 large and its CB set (it differs from j,
 *    its left neighbour; if j is in a lower bucket, j+1 is the first large entry of its bucket, CB set), or j+1 small
 *    and (j small with its CB set, or j large: large and small suffixes of one bucket never share a key, and a large
 *    j is in the same or a lower bucket).
 *  - boundaries: a small entry with FLAG clear (its predecessor is large; q = 0 has FLAG set) is a boundary. When the
 *    scan reaches one, its CB is replaced by d = "my cid differs from that of the previous boundary scanned", i.e.
 *    from the next boundary to its RIGHT in sorted order. The compaction (unchanged) gathers the boundaries in sorted
 *    order with their bits, and the naming loop takes "new class" of the k-th boundary from the d of the (k-1)-th
 *    (the first boundary always starts a class) and strips the bits (order[0..m) is used as positions afterwards:
 *    the reduced suffix array overwrites it, or, when every name is distinct, lane N's N2 seeding moves it).
 * The bits and the cid change no insertion: the same suffixes go to the same slots in the same order as induce()'s
 * (the prefetch address masks the bits off). Extra work: in the first sweep one add per filled slot and one compare
 * plus one store into last[] (256 entries, L1) per insertion; in the second, a few register operations per slot and
 * one store per boundary. Saved: sublen()'s bitmap walk and newclass()'s two random text reads per boundary.
 * Only the byte level of a one-thread level sort (s->par == NULL, which includes levels below K_MIN of a threaded
 * sort and sort_bytes()'s one-thread retry); the threaded path (pind(), pcomp(), pname()) and the integer levels
 * (newclass() on names) are unchanged. ROUND7.md lane EN; numbers in lanes/EN.md.
 * Measured (stage tables, 32 MiB prefixes of six panel files, lanes/EN.md): the byte level's naming 1.27 -> 0.51 ns/B,
 * the two sweeps +0.17 and +0.34 ns/B, the whole one-thread sort -1.8% to -2.2%; instructions +6% (the sweeps' extra
 * work is ALU, the saved work was random reads). Tried and dropped, kept as patches in probes-en/: v3 ("differs from
 * the right" bits in both sweeps, the left-to-right sweep clearing the previous slot's bit, names finished in the
 * compaction: sort -0.6% to -1.2%) and v4 (these sweeps without the boundary store, v3's compaction: -1.2%).
 * ==================================================================================================================== */
enum { EN_CB=1<<29, EN_SB=1<<28, EN_KEEP=~(FLAG|EN_CB|EN_SB) };
INLINE void induce_name(Level *s,int32_t *order) {
    const int n=s->n,D=H_DIST;
    const uint8_t *X=s->bytes;
    int32_t *cur=s->cursor,last[256];
    /* the seeding (sort_level) left cursor[c] at bucket c's lowest seed, or at the bucket's end if it has none */
    { int k=0; for(int c=0;c<256;c++) { k+=s->count[c]; if(cur[c]<k) order[cur[c]]|=EN_CB; last[c]=-1; } }
    buckets(s,0);
    { int x=X[n-1]; order[cur[x]++]=(n-1)|predflag(s,n-1,x,0,0)|EN_CB; last[x]=-2; }
    int cid=0;
    for(int j=0;j<n;j++) {
        int a=j+D<n?j+D:n-1;
        int pa=(order[a]&EN_KEEP)-1;   /* -1 keeps its sign bit: pa < 0, clamped */
        __builtin_prefetch(&X[clamp0(pa)]);
        int v=order[j];
        if(v<0) continue;
        cid+=(v>>29)&1;                /* CB of a filled slot */
        if(v&FLAG) continue;
        int p=(v&EN_KEEP)-1,x=X[p];
        int h=last[x]!=cid;
        last[x]=cid;
        prefetch_w(order,cur[x]+H_PW);
        order[cur[x]++]=p|predflag(s,p,x,0,0)|(h<<29);
    }
    PROBE(P_IND_L);
    buckets(s,1);
    for(int c=0;c<256;c++) last[c]=-1;
    int ps=1,pb=1,lm=-1;  /* the previous scanned slot: small?, its CB; the cid of the previous boundary */
    cid=0;
    for(int j=n-1;j>=0;j--) {
        int a=j-D>=0?j-D:0;
        int pa=(order[a]&EN_KEEP)-1;
        __builtin_prefetch(&X[clamp0(pa)]);
        int v=order[j];
        if(v<0) continue;              /* not reached: every slot is filled when this sweep reads it (as induce()) */
        int is=(v>>28)&1,b=(v>>29)&1;
        cid+=ps?(b|!is):pb;
        ps=is; pb=b;
        if(!(v&FLAG)) {
            /* a large entry with a large predecessor (nothing to induce), or a boundary (small, predecessor large) */
            /* a branch: measured 0.3% faster on the sort than the branch-free form (store every such slot), within the
             * A/A spread (lanes/EN.md) */
            if(is) { order[j]=(v&~EN_CB)|((cid!=lm)<<29); lm=cid; }
            continue;
        }
        int q=v&EN_KEEP;
        if(!q) continue;
        int p=q-1,x=X[p];
        int h=last[x]!=cid;
        last[x]=cid;
        prefetch_w(order,cur[x]-H_PW);
        order[--cur[x]]=p|predflag(s,p,x,0,1)|EN_SB|(h<<29);
    }
    PROBE(P_IND_S);
}
/* ====================================================================================================================
 * CLAUDE 2026-12-26 (lane IL) IL-a: THE INTEGER LEVELS' FIRST INDUCTION NAMES THE LMS SUBSTRINGS AS IT SORTS THEM (one
 * thread; same suffix array, same names, same frames).
 *
 * Lane EN's EN1 (induce_name() above; read its comment first) applied one level down. The argument is EN's word for
 * word: it never used that the symbols are bytes, only that the first induction places every suffix by its key (the
 * LMS substring, ended by the seed's mark) and that slots with equal keys are contiguous. Here the symbols are the
 * names of the level above (s->ids); positions are below 2^26 (a level has at most half the symbols of the level above
 * it, B4_MAX = 2^27), so EN's bits 28 (EN_SB) and 29 (EN_CB) are free as at the byte level.
 *
 * What differs is EN's `last[256]`: one entry per bucket, the class number of the bucket's previous inducer. Integer
 * levels have up to millions of buckets, so last[] cannot live in registers or the L1 cache, and as a separate array it
 * would add a second cache miss to every insertion (the cursor's is already the integer sweeps' main cost: lanes/IL.md
 * step 0). So the bucket array is used INTERLEAVED for the length of this induction: CL[2c] = cursor of bucket c,
 * CL[2c+1] = last[c], in the same 8 bytes per class that count[] and cursor[] occupy (count then cursor, A entries
 * each; s->count is the start of both). The cursor and last[] of one bucket then share a cache line, and the sweeps
 * touch nothing more than induce()'s did. count[] is not needed meanwhile: an integer level's buckets are the class
 * intervals of the level above (lane V's V1: bucket c = [h_c, h_{c+1}) where h_c is the c-th set bit of s->heads,
 * h_A = n), so the bucket starts and ends are read from s->heads by a bit walk (IL_HEADS_WALK below). After the
 * induction CL[2c] is the first small suffix of bucket c, as cursor[c] after induce(); the compaction reads it from CL
 * (il_compact()), and count[] is written again from s->heads only where it is read later (the final seeding of a level
 * whose names are all distinct; a level that recurses counts again after its child, as before: lvl_count_again()).
 *
 * The seeds: EN sets CB on the lowest seed of each bucket from cursor[c] after the seeding (the seeding leaves it at the
 * bucket's lowest seed, or at the bucket's end if it has none); here that pass also builds CL in place. Ascending c,
 * reading cursor[c] = s->count[A+c] before writing CL[2c] and CL[2c+1] = s->count[2c], s->count[2c+1]: an entry
 * cursor[c'] is overwritten only at class (A+c')/2 > c' (c' < A), i.e. after it has been read; count[] is not read.
 *
 * Only for one-thread levels (s->par == NULL: one-thread sorts and the levels below K_MIN of a threaded sort) with the
 * parent's class bitmap (s->heads; every integer level today). On a team, pname() names on all threads; the integer
 * inductions run on thread 0 alone there, so EN's extra sweep work would land on the critical path while the naming
 * it saves is shared: not done (ROUND8.md lane IL: "candidate (a) gives nothing at 4T").
 * -DIL_CHECK (probes-il/build.sh vab_ilc) recomputes the old test (sublen(), newclass()) for every boundary in the
 * naming loop and aborts on the first difference, as EN_CHECK.
 * Literature: Nong, Zhang and Chan, "Two efficient algorithms for linear time suffix array construction", IEEE Trans.
 * Computers 60(10), 2011 (SA-IS: the first induction sorts the LMS substrings at every level); difference-bit naming
 * during induction after eSAIS: Bingmann, Fischer and Osipov, "Inducing suffix and LCP arrays in external memory",
 * ALENEX 2013 / ACM JEA 21, 2016 (written from that description, as lane EN did).
 * ==================================================================================================================== */
/* Which levels: the interleaved array takes 8 bytes per class; above about 2^18 classes (2 MiB) the sweeps' bucket
 * accesses miss the core's caches and the extra last[] work eats what the naming saves (lanes/IL.md, IL-a on every
 * one-thread integer level, 32 MiB prefixes: webster's level 1 with 162,690 classes gains 0.7 ns/B; the levels of
 * akiyo, devstral, the fastq, owid and AppleGothic with 0.6 to 3.9 million classes move -0.15 to +0.07 ns/B, inside the
 * A/A arm, for 1.1 to 2.4% more instructions); a level with at most IL_AMAX classes takes induce_name_ids(), larger
 * ones keep induce() and the naming loop. Tests may set -DIL_AMAX. */
#ifndef IL_AMAX
#define IL_AMAX (1<<18)
#endif
/* the classes of an integer level from the parent's class bitmap: calls body(c, lo, hi) for c = 0, 1, ... with bucket
 * c = [lo, hi) = [h_c, h_{c+1}); returns the number of classes (A on a valid level) */
#define IL_HEADS_WALK(hd,n,body) do { \
        const size_t il_w_=((size_t)(n)+63)/64; int c=-1,lo=0; \
        for(size_t w_=0;w_<il_w_;w_++) for(uint64_t b_=(hd)[w_];b_;b_&=b_-1) { \
            int hi=(int)(w_<<6)+__builtin_ctzll(b_); \
            if(c>=0) { body; } \
            c++; lo=hi; \
        } \
        if(c>=0) { int hi=(n); body; c++; } \
        (void)lo; il_classes_=c; \
    } while(0)
INLINE void induce_name_ids(Level *s,int32_t *order) {
    const int n=s->n,D=H_DIST;
    const int32_t *X=s->ids;
    const int32_t *cur0=s->cursor;
    int32_t *CL=s->count;
#define IL_CUR(x) CL[2*(x)]
#define IL_LST(x) CL[2*(x)+1]
    int il_classes_=0;
    /* the lowest seed of each bucket gets CB (EN); CL = (bucket start, last = -1); see the overlap argument above */
    IL_HEADS_WALK(s->heads,n,{ int sc=cur0[c]; if(sc<hi) order[sc]|=EN_CB; IL_CUR(c)=lo; IL_LST(c)=-1; });
#ifdef IL_CHECK
    if(il_classes_!=s->alphabet) abort();
#endif
    (void)il_classes_;
    { int x=X[n-1],k=IL_CUR(x)++; order[k]=(n-1)|predflag(s,n-1,x,1,0)|EN_CB; IL_LST(x)=-2; }
    int cid=0;
    for(int j=0;j<n;j++) {
        int a=j+D<n?j+D:n-1;
        int pa=(order[a]&EN_KEEP)-1;   /* -1 keeps its sign bit: pa < 0, clamped */
        __builtin_prefetch(&X[clamp0(pa)]);
        int v=order[j];
        if(v<0) continue;
        cid+=(v>>29)&1;                /* CB of a filled slot */
        if(v&FLAG) continue;
        int p=(v&EN_KEEP)-1,x=X[p];
        int h=IL_LST(x)!=cid;
        IL_LST(x)=cid;
        int k=IL_CUR(x)++;
        prefetch_w(order,k+H_PW);
        order[k]=p|predflag(s,p,x,1,0)|(h<<29);
    }
    PROBE(P_IND_L);
    /* CL = (bucket end, last = -1) */
    IL_HEADS_WALK(s->heads,n,{ IL_CUR(c)=hi; IL_LST(c)=-1; });
    int ps=1,pb=1,lm=-1;  /* the previous scanned slot: small?, its CB; the cid of the previous boundary */
    cid=0;
    for(int j=n-1;j>=0;j--) {
        int a=j-D>=0?j-D:0;
        int pa=(order[a]&EN_KEEP)-1;
        __builtin_prefetch(&X[clamp0(pa)]);
        int v=order[j];
        if(v<0) continue;              /* not reached: every slot is filled when this sweep reads it (as induce()) */
        int is=(v>>28)&1,b=(v>>29)&1;
        cid+=ps?(b|!is):pb;
        ps=is; pb=b;
        if(!(v&FLAG)) {
            /* a large entry with a large predecessor (nothing to induce), or a boundary (small, predecessor large) */
            if(is) { order[j]=(v&~EN_CB)|((cid!=lm)<<29); lm=cid; }
            continue;
        }
        int q=v&EN_KEEP;
        if(!q) continue;
        int p=q-1,x=X[p];
        int h=IL_LST(x)!=cid;
        IL_LST(x)=cid;
        int k=--IL_CUR(x);
        prefetch_w(order,k-H_PW);
        order[k]=p|predflag(s,p,x,1,1)|EN_SB|(h<<29);
    }
    PROBE(P_IND_S);
#undef IL_CUR
#undef IL_LST
}
/* CLAUDE 2026-12-26 (lane IL) IL-a: the compaction after induce_name_ids(): the one-thread loop of sort_level() (lane
 * H's H4, lane N's N6: the small tail of bucket c, from its first small suffix to the bucket's end, boundaries kept in
 * order), with the first small suffix from CL[2c] and the bucket's end from s->heads. Same slots, same order, same k. */
INLINE int il_compact(Level *s,int32_t *order) {
    const int32_t *CL=s->count;
#define IL_CUR(x) CL[2*(x)]
    int k=0,il_classes_=0;
    IL_HEADS_WALK(s->heads,s->n,{
        for(int i=IL_CUR(c);i<hi;i++) { int v=order[i]; order[k]=v; k+=!(v&FLAG); }
    });
#undef IL_CUR
    (void)il_classes_;
    return k;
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
/* CLAUDE 2026-12-18 (lane N) N4: the naming test without data-dependent branches in the common case. Naming asks,
 * for each boundary y in sorted order, whether its substring equals the previous one's (x): equal lengths, a length
 * of 0 never equal (the last substring), and equal symbols. Written as `len && len==prevlen && equal()`, this is two
 * or three branches per boundary whose outcome follows the data (on text about half of the neighbours differ), so a
 * good share of naming's time was branch mispredictions; the stage runs at about 3 instructions per cycle, it is
 * not waiting for memory. Here, when both substrings fit in one 8-byte load (at most 8 bytes at the byte level, 2
 * names at the integer levels) and both loads stay inside the text, the test is one masked comparison combined
 * with the length tests by bit operations; the compiler turns the remaining conditions into selects. Longer
 * substrings, and those near the end of the text, take equal() as before. Same result as the old test for every
 * input: it is the same predicate. The byte mask assumes little-endian loads (the first symbol in the low byte),
 * so big-endian targets use equal() always. */
INLINE int newclass(const Level *s,int x,int prevlen,int y,int len,const int wide) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__
    const int per=wide?2:8;                                   /* symbols per 8-byte load */
    const int hi=x>y?x:y;
    if(len<=per && hi<=s->n-per) {
        uint64_t u,v;
        if(wide) { memcpy(&u,s->ids+x,8); memcpy(&v,s->ids+y,8); }
        else { memcpy(&u,s->bytes+x,8); memcpy(&v,s->bytes+y,8); }
        const int sh=(wide?32:8)*len;                         /* bits of the substring, 1..64 when len >= 1 */
        uint64_t mask=sh>=64?~(uint64_t)0:(((uint64_t)1<<(sh&63))-1);
        int same=((u^v)&mask)==0;
        return !(same & (len==prevlen) & (len!=0));
    }
#endif
    return !(len && len==prevlen && equal(s,x,y,len,wide));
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
/* ====================================================================================================================
 * CLAUDE 2026-12-18 (lane K) K1: the sort of ONE block on several threads, same suffix array.
 *
 * Why the bytes cannot change: the suffix array of a text (with the implicit smallest terminal) is unique, so any
 * correct sort gives the same order, hence the same column, rows and frames, at any thread count. The code below
 * goes further and keeps every intermediate result of the one-thread code (same seeds in the same slots, same
 * names, same reduced texts, same insertion order inside every bucket), so the work is the same, only spread over
 * threads. Integer arithmetic only; no SIMD.
 *
 * What runs on the team (Kolmo's crew, src/algo/par.c: workers started once per block sort, barriers between
 * phases), at every level of at least K_MIN symbols:
 *  - the four induction sweeps of the byte level (pind(), the bulk of the work), by windows of slots. Thread 0
 *    picks the next window so that no insertion can land inside it: left to right, the window [lo,hi) ends at
 *    lo + win (kwin()) or at the lowest bucket cursor above lo, whichever comes first (right to left: mirrored),
 *    so every slot of the window is final when it is read. Phase 1, parallel: every thread reads its share of the
 *    window and computes, for each slot, the suffix it induces (word w, FLAG included) and that suffix's bucket x,
 *    i.e. the random text reads T[q-1], T[q-2] of the sequential sweep, into two window-sized arrays (cw = word or
 *    -1, cx = bucket; 5 bytes per slot of the window), and counts its insertions per bucket; the clean writes and
 *    the column/row writes of the last sweep (lane H's H1) are also done there, as they only touch the thread's
 *    own slots. Phase 2: each thread inserts its own share at cursors offset by the counts of the threads before
 *    it in scan order (a prefix sum per bucket, plan_block()), which is exactly the sequential insertion order.
 *    A window shorter than K_MINW (cursors close together, e.g. inside long runs) is swept by thread 0 alone
 *    (seq_L/seq_S, the one-thread loops on a slot range). plan_block() re-checks that nothing lands inside the
 *    window; if it ever did, P->bad is set and the sort is redone on one thread (sort_bytes()).
 *    This is block-wise induction with deferred writes as in Labeit, Shun and Blelloch, "Parallel lightweight
 *    wavelet tree, suffix array and FM-index construction", J. Discrete Algorithms 43 (2017) (parallel
 *    read/compute phase, then writes at offsets from per-bucket prefix sums), and Lao, Nong, Chan and Xie,
 *    "Parallel suffix sorting for large string analytics", PPAM 2017 / 2018 (block-wise pipelined induction);
 *    the window bounded by the bucket cursors is this lane's (the papers use fixed blocks and handle a block
 *    that feeds itself separately). Parallel induced sorting is also publicly known as a feature of libsais; its
 *    source was not read.
 *  - at the byte level: classification, boundary bitmap, and seeding (pclassify(): per-thread histograms and
 *    per-thread bucket cursors; the type at each chunk's end is resolved from the next chunk, so the type bits
 *    are those of the sequential right-to-left scan);
 *  - naming (pname(): pass 1 marks, for every sorted boundary, whether it starts a new class, in a bitmap; a
 *    prefix sum of the per-thread counts; pass 2 writes the names);
 *  - the map-back of the reduced suffix array and the clearing before the final seeding (pmap()).
 * Still on one thread: compaction, reduced text, final seeding, and the classification, seeding and induction of
 * the integer levels (bucket arrays of up to millions of classes per thread would cost too much memory).
 *
 * Memory beyond the one-thread sort: b4_sort_par_heap() (transform.h): the window arrays (5 bytes per slot of
 * kwin(n), at most 2.5 MiB), the naming bitmap (n/16 bytes, reused by every level) and the team's struct. The
 * one-thread path (par == NULL) is unchanged and allocates nothing more.
 * [CLAUDE 2026-12-24 (lane V) V1: the naming bitmap is no longer allocated: pname() keeps its bits in the level's
 * type bitmap, see Level.heads.]
 * ==================================================================================================================== */
#ifndef K_MIN
#define K_MIN (1<<18)    /* a level shorter than this runs the one-thread code, also inside a threaded sort */
#endif
#ifndef K_MINW
#define K_MINW (1<<14)   /* a sweep window shorter than this is run on one thread (seq_L/seq_S) */
#endif
enum { K_MAXT=16 };
typedef struct Par {
    kolmo_crew *crew;
    int T,win;                                 /* threads of the crew (caller included); window size, kwin() */
    int32_t *cw; uint8_t *cx;                  /* win each: word to insert (-1: none), its bucket (pind_job) */
    /* CLAUDE 2026-12-24 (lane V) V1: `uint64_t *diff` (naming: bit j set iff sorted boundary j starts a new class) was
     * here; pname() now keeps those bits in the level's type bitmap */
    int32_t cnt[K_MAXT][256],off[K_MAXT][256]; /* byte level: per-thread counts and cursors per bucket */
    int64_t part[K_MAXT],base[K_MAXT];         /* per-thread counts and their exclusive prefix sums */
    int kind[K_MAXT],run[K_MAXT];              /* pclassify(): type at each chunk's end, end of the run there */
    int classes,m,bad;                         /* written by thread 0 between two barriers, read after */
    /* CLAUDE 2026-12-24 (lane E1) E1b: the threaded compaction (pcomp_job()): slots per group of buckets, each thread's
     * first group (gb[t] .. gb[t+1]-1 are thread t's), the start of its slot range (w0), and the wave in which it
     * moves its boundaries down to their final place */
    int64_t gsum[64],gstart[65],w0[K_MAXT];
    int gb[K_MAXT+1],wave[K_MAXT],waves;
} Par;
INLINE int ksplit(int lo,int hi,int t,int T) { return lo+(int)((int64_t)(hi-lo)*t/T); }
/* the largest window of a threaded sweep: n/64 slots, at least 64 Ki and at most 512 Ki (measured: windows of 64 Ki
 * slots on 32-64 MiB blocks spent more time in barriers and in cache lines shared between threads at the edges of
 * their bucket ranges than they saved) */
#ifdef K_WIN
INLINE int kwin(int n) { (void)n; return K_WIN; }  /* tests: tiny windows (probes-k/build.sh) */
#else
INLINE int kwin(int n) { int b=n/64; return b<(1<<16)?(1<<16):b>(1<<19)?(1<<19):b; }
#endif
/* CLAUDE 2026-12-24 (lane V) V1: the naming bitmap P->diff (n/16 bytes) is gone: pname() now writes its bits into the
 * level's type bitmap (see Level.heads), so its term is dropped from the bound too. */
size_t b4_sort_par_heap(int n,int threads) {
    if(threads<2 || n<K_MIN) return 0;
    return sizeof(Par)+5*(size_t)kwin(n);
}
static void par_free(Par *P) {
    if(!P) return;
    kolmo_crew_destroy(P->crew);
    sx_free(P->cw,5*(size_t)P->win); free(P); /* CLAUDE 2026-12-24 (lane P0): was free(P->cw) */
}
/* NULL (one-thread sort) when threads < 2, n < K_MIN or anything cannot be allocated or started: the bytes are
 * the same either way. */
static Par *par_new(int n,int threads) {
    if(threads<2 || n<K_MIN) return NULL;
    Par *P=calloc(1,sizeof *P);
    if(!P) return NULL;
    P->win=kwin(n);
    P->cw=sx_alloc(5*(size_t)P->win,0); /* CLAUDE 2026-12-24 (lane P0): was malloc(5*(size_t)P->win) */
    P->crew=kolmo_crew_create(threads<K_MAXT?threads:K_MAXT);
    if(!P->cw || !P->crew) { par_free(P); return NULL; }
    P->cx=(uint8_t *)(P->cw+P->win);
    P->T=kolmo_crew_size(P->crew);
    return P;
}
/* ---- the threaded induction at the byte level (both sweeps of one induce() call) ---- */
/* seq_L / seq_S: induce()'s two loops on the slots [lo,hi) only, at the current cursors: the one-thread sweep cut
 * into pieces (same insertions, same order). Used by thread 0 for windows too short to share. */
INLINE void seq_L(Level *s,int32_t *order,int lo,int hi) {
    int32_t *cur=s->cursor;
    const int n=s->n,D=H_DIST;
    for(int j=lo;j<hi;j++) {
        int a=j+D<n?j+D:n-1,pa=(order[a]&~FLAG)-1;
        __builtin_prefetch(&s->bytes[clamp0(pa)]);
        int v=order[j];
        if(v<0 || (v&FLAG)) continue;
        int p=v-1,x=s->bytes[p];
        prefetch_w(order,cur[x]+H_PW);
        order[cur[x]++]=p|predflag(s,p,x,0,0);
    }
}
INLINE void seq_S(Level *s,int32_t *order,int lo,int hi,const int emit,const int clean) {
    int32_t *cur=s->cursor;
    const int n=s->n,D=H_DIST;
    Col *col=s->col;
    uint8_t *cb=emit?col->bytes+3*(size_t)n:NULL;
    for(int j=hi-1;j>=lo;j--) {
        int a=j-D>=0?j-D:0,pa=(order[a]&~FLAG)-1;
        __builtin_prefetch(&s->bytes[clamp0(pa)]);
        int v=order[j];
        if(emit) {
            int q=v&~FLAG,x=s->bytes[clamp0(q-1)];
            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); order[--cur[x]]=(q-1)|predflag(s,q-1,x,0,1); }
            cb[j]=(uint8_t)x;
            if(q>=0 && divides(col,(uint32_t)q)) col->rows[(uint32_t)q/col->step]=j+1;
            continue;
        }
        if(v<0 || !(v&FLAG)) continue;
        int q=v&~FLAG;
        if(clean) order[j]=q;
        if(!q) continue;
        int p=q-1,x=s->bytes[p];
        prefetch_w(order,cur[x]-H_PW);
        order[--cur[x]]=p|predflag(s,p,x,0,1);
    }
}
typedef struct { Level *s; int32_t *order; int stage,emit,clean,safe,lo,hi; } Ind;
/* thread 0: give each thread its cursors for the window [lo,hi): thread order = scan order (thread 0 owns the
 * share it scans first), so the insertions into every bucket keep the one-thread order. dir 0: left-to-right
 * sweep (cursors grow), 1: right-to-left (cursors shrink). Returns 0 if an insertion could land inside the window,
 * which the window's choice (pind_job) rules out; pind_job() then sets P->bad and sort_bytes() redoes the whole
 * sort on one thread. */
static int plan_block(Par *P,int32_t *cur,int T,int lo,int hi,int dir) {
    for(int x=0;x<256;x++) {
        int tot=0;
        for(int t=0;t<T;t++) tot+=P->cnt[t][x];
        if(tot && (dir?cur[x]>lo:cur[x]<hi)) return 0;
    }
    for(int x=0;x<256;x++) {
        int k=cur[x];
        for(int t=0;t<T;t++) { P->off[t][x]=k; k+=dir?-P->cnt[t][x]:P->cnt[t][x]; }
        cur[x]=k;
    }
    return 1;
}
/* The window. Left-to-right: an insertion made while slot j is read lands at cur[x] > j; a bucket whose cursor is
 * at or below lo receives nothing from [lo,hi), and a cursor at or above hi stays there unless the bucket receives
 * (its first insertion would land at hi or above). So [lo,hi) with no cursor strictly between lo and hi is safe:
 * all its insertions land at hi or above, every slot of it is final before the window starts, and the threads can
 * read it at once. Right-to-left, mirrored: no cursor strictly between lo and hi, insertions land below lo. A window
 * clipped below K_MINW slots (a bucket that feeds itself, e.g. a long run, or many small buckets) is swept on
 * thread 0 in pieces of K_MINW slots instead. */
static void pind_job(void *ctx,int t,int T,kolmo_team *tm) {
    Ind *c=ctx;
    Level *s=c->s;
    Par *P=s->par;
    int32_t *order=c->order,*cur=s->cursor,*cw=P->cw;
    uint8_t *cx=P->cx;
    const int n=s->n,B=P->win,D=H_DIST,emit=c->emit,clean=c->clean;
    const uint8_t *X=s->bytes;
    /* left-to-right sweep (induces large suffixes); the first insertion (suffix n-1) was made by the caller */
    if(!t) c->lo=0;
    for(;;) {
        if(!t) {
            int lo=c->lo,hi=lo;
            while(lo<n) {
                hi=lo+B<n?lo+B:n;
                for(int x=0;x<256;x++) if(cur[x]>lo && cur[x]<hi) hi=cur[x];
                if(hi-lo>=K_MINW) break;
                hi=lo+K_MINW<n?lo+K_MINW:n;
                seq_L(s,order,lo,hi);
                lo=hi;
            }
            c->lo=lo; c->hi=hi;
        }
        kolmo_team_barrier(tm);
        const int lo=c->lo,hi=c->hi;
        if(lo>=n) break;
        int a=ksplit(lo,hi,t,T),b=ksplit(lo,hi,t+1,T);
        int32_t *cnt=P->cnt[t];
        memset(cnt,0,256*sizeof *cnt);
        /* phase 1: this thread's share of the window: what each slot inserts (cw, -1 for nothing) and into which
         * bucket (cx): the random text reads of the sweep */
        for(int j=a;j<b;j++) {
            int k=j+D<b?j+D:b-1,pa=(order[k]&~FLAG)-1;
            __builtin_prefetch(&X[clamp0(pa)]);
            int v=order[j];
            if(v<0 || (v&FLAG)) { cw[j-lo]=-1; continue; }
            int p=v-1,x=X[p];
            cx[j-lo]=(uint8_t)x; cw[j-lo]=p|predflag(s,p,x,0,0);
            cnt[x]++;
        }
        kolmo_team_barrier(tm);
        if(!t && !plan_block(P,cur,T,lo,hi,0)) P->bad=1;
        kolmo_team_barrier(tm);
        /* phase 2: this thread's insertions at its own cursors; they all land at hi or above */
        if(!P->bad) {
            int32_t *off=P->off[t];
            for(int j=a;j<b;j++) {
                int w=cw[j-lo];
                if(w<0) continue;
                int x=cx[j-lo];
                prefetch_w(order,off[x]+H_PW);
                order[off[x]++]=w;
            }
        }
        if(!t) c->lo=P->bad?n:hi;
        kolmo_team_barrier(tm);
    }
    /* CLAUDE 2026-12-18 (lane K): every thread has read the last window's bounds before thread 0 sets the next sweep's (TSan found
     * the write of c->hi below racing with the read above without this barrier) */
    kolmo_team_barrier(tm);
    if(!t) { PROBE(c->stage); buckets(s,1); c->hi=P->bad?0:n; }
    kolmo_team_barrier(tm);
    /* right-to-left sweep (induces small suffixes; emit: column and rows, H1; clean: strip FLAG) */
    Col *col=s->col;
    uint8_t *cb=emit?col->bytes+3*(size_t)n:NULL;
    for(;;) {
        if(!t) {
            int hi=c->hi,lo=hi;
            while(hi>0) {
                lo=hi-B>0?hi-B:0;
                for(int x=0;x<256;x++) if(cur[x]<hi && cur[x]>lo) lo=cur[x];
                if(hi-lo>=K_MINW) break;
                lo=hi-K_MINW>0?hi-K_MINW:0;
                seq_S(s,order,lo,hi,emit,clean);
                hi=lo;
            }
            c->lo=lo; c->hi=hi;
        }
        kolmo_team_barrier(tm);
        const int lo=c->lo,hi=c->hi;
        if(hi<=0) break;
        /* thread 0 takes the top share (it is scanned first) */
        int b=hi-(int)((int64_t)(hi-lo)*t/T),a=hi-(int)((int64_t)(hi-lo)*(t+1)/T);
        int32_t *cnt=P->cnt[t];
        memset(cnt,0,256*sizeof *cnt);
        /* phase 1; the slot's own writes (clean: the slot itself; emit: the sampled row) are made here, as no other
         * thread reads this thread's slots or rows; the column byte waits for phase 2 (it lands in a slot above j,
         * which may belong to another thread's share of this window) */
        for(int j=b-1;j>=a;j--) {
            int k=j-D>=a?j-D:a,pa=(order[k]&~FLAG)-1;
            __builtin_prefetch(&X[clamp0(pa)]);
            int v=order[j];
            if(emit) {
                int q=v&~FLAG,x=X[clamp0(q-1)];
                cx[j-lo]=(uint8_t)x;
                if((v&FLAG) && q>0) { cw[j-lo]=(q-1)|predflag(s,q-1,x,0,1); cnt[x]++; }
                else cw[j-lo]=-1;
                if(q>=0 && divides(col,(uint32_t)q)) col->rows[(uint32_t)q/col->step]=j+1;
                continue;
            }
            if(v<0 || !(v&FLAG)) { cw[j-lo]=-1; continue; }
            int q=v&~FLAG;
            if(clean) order[j]=q;
            if(!q) { cw[j-lo]=-1; continue; }
            int x=X[q-1];
            cx[j-lo]=(uint8_t)x; cw[j-lo]=(q-1)|predflag(s,q-1,x,0,1);
            cnt[x]++;
        }
        kolmo_team_barrier(tm);
        if(!t && !plan_block(P,cur,T,lo,hi,1)) P->bad=1;
        kolmo_team_barrier(tm);
        if(!P->bad) {
            /* every slot of the window was final in phase 1; this thread's share, in scan order, at its own
             * cursors. The column bytes (emit) go to bytes 3n+j, which lie in slots above j (see Col) and are not
             * read again; the insertions all land below lo: no two writes meet, and none hits a slot still read. */
            int32_t *off=P->off[t];
            for(int j=b-1;j>=a;j--) {
                if(emit) cb[j]=cx[j-lo];
                int w=cw[j-lo];
                if(w<0) continue;
                int x=cx[j-lo];
                prefetch_w(order,off[x]-H_PW);
                order[--off[x]]=w;
            }
        }
        if(!t) c->hi=P->bad?0:lo;
        kolmo_team_barrier(tm);
    }
    if(!t) PROBE(c->stage+1);
}
/* the threaded induce() of the byte level: same arguments, same result */
static void pind(Level *s,int32_t *order,const int stage,const int emit,const int clean) {
    Ind c={.s=s,.order=order,.stage=stage,.emit=emit,.clean=clean};
    buckets(s,0);
    { int x=s->bytes[s->n-1]; order[s->cursor[x]++]=(s->n-1)|predflag(s,s->n-1,x,0,0); }
    kolmo_crew_run(s->par->crew,s->par->T,pind_job,&c);
}
static void classify_range(const uint8_t *,int,uint64_t *,size_t,size_t,uint64_t,int32_t *); /* lane N, N3 */
/* ---- byte level: classification, boundary bitmap, clearing and seeding (pclassify) ---- */
typedef struct { Level *s; int32_t *order; size_t words; } Cls;
static void pcls_job(void *ctx,int t,int T,kolmo_team *tm) {
    Cls *c=ctx;
    Level *s=c->s;
    Par *P=s->par;
    const uint8_t *X=s->bytes;
    const int n=s->n,W=(int)c->words;
    int wa=ksplit(0,W,t,T),wb=ksplit(0,W,t+1,T);
    int e=wb*64<n?wb*64:n,lim=ksplit(0,W,t+2>T?T:t+2,T)*64;
    if(lim>n) lim=n;
    /* the run of equal bytes that starts this chunk's end, followed inside the next chunk */
    if(e<n) { int j=e+1; while(j<lim && X[j]==X[e]) j++; P->run[t]=j; }
    kolmo_team_barrier(tm);
    if(!t) for(int u=T-1;u>=0;u--) {
        int eu=ksplit(0,W,u+1,T)*64,lu=ksplit(0,W,u+2>T?T:u+2,T)*64;
        if(eu>=n) { P->kind[u]=0; continue; }      /* chunk ends at the text's end: next is the terminal */
        if(lu>n) lu=n;
        int j=P->run[u];
        if(j<lu) P->kind[u]=X[eu]<X[j];           /* the run ends inside the next chunk */
        else if(lu>=n) P->kind[u]=0;                /* runs into the terminal: large */
        else P->kind[u]=X[eu]==X[lu]?P->kind[u+1]:X[eu]<X[lu];
    }
    kolmo_team_barrier(tm);
    /* the sequential right-to-left classification (sort_level), on this chunk */
    int32_t *cnt=P->cnt[t];
    memset(cnt,0,256*sizeof *cnt);
    /* CLAUDE 2026-12-18 (lane N) N3: the chunk is classified word-parallel (classify_range(), same bits and counts
     * as the loop it replaces); P->kind[t] is the type of position e, the carry-in of the chunk's last word */
    classify_range(X,n,s->types,(size_t)wa,(size_t)wb,e<n?(uint64_t)P->kind[t]:0,cnt);
    kolmo_team_barrier(tm);
    if(!t) {
        PROBE(P_CLASSIFY);
        for(int x=0;x<256;x++) { int k=0; for(int u=0;u<T;u++) k+=P->cnt[u][x]; s->count[x]=k; }
    }
    kolmo_team_barrier(tm);
    /* boundary bitmap (as sort_level), clearing of this chunk's slots, boundaries per bucket */
    memset(cnt,0,256*sizeof *cnt);
    int64_t m=0;
    for(int w=wa;w<wb;w++) {
        uint64_t before=(s->types[w]<<1)|(w?s->types[w-1]>>63:1);
        uint64_t b=s->types[w]&~before;
        s->lms[w]=b;
        m+=__builtin_popcountll(b);
        for(;b;b&=b-1) cnt[X[(w<<6)+__builtin_ctzll(b)]]++;
    }
    P->part[t]=m;
    memset(c->order+wa*64,0xff,(size_t)(e-wa*64)*sizeof *c->order);
    kolmo_team_barrier(tm);
    if(!t) {
        PROBE(P_LMSBITS);
        int64_t mm=0;
        for(int u=0;u<T;u++) mm+=P->part[u];
        P->m=(int)mm;
        /* the sequential seeding fills each bucket from its end in descending text order: the last chunk's
         * boundaries take the top of the bucket, the chunk before it the slots below, and so on */
        int k=0;
        for(int x=0;x<256;x++) {
            k+=s->count[x];
            int top=k;
            for(int u=T-1;u>=0;u--) { P->off[u][x]=top; top-=P->cnt[u][x]; }
        }
    }
    kolmo_team_barrier(tm);
    int32_t *off=P->off[t];
    for(int w=wb;w-->wa;) for(uint64_t b=s->lms[w];b;) {
        int bit=63-__builtin_clzll(b);
        b^=(uint64_t)1<<bit;
        int i=(w<<6)+bit;
        c->order[--off[X[i]]]=i;
    }
}
static int pclassify(Level *s,int32_t *order,size_t words) {
    Cls c={.s=s,.order=order,.words=words};
    kolmo_crew_run(s->par->crew,s->par->T,pcls_job,&c);
    return s->par->m;
}
/* ---- naming (pname) ---- */
typedef struct { Level *s; int32_t *order; int m; size_t words; } Nam;
INLINE void pname_body(Nam *c,int t,int T,kolmo_team *tm,const int wide) {
    Level *s=c->s;
    Par *P=s->par;
    int32_t *order=c->order;
    const int m=c->m,MW=(m+63)/64;
    int ja=ksplit(0,MW,t,T)*64,jb=ksplit(0,MW,t+1,T)*64;
    if(jb>m) jb=m;
    if(ja>m) ja=m;
    /* pass 1: the test of the one-thread naming loop, as a bit per sorted boundary */
    int64_t news=0;
    {
        int prev=ja?order[ja-1]:0,prevlen=ja?sublen(s,prev,c->words):0;
        uint64_t word=0;
        for(int j=ja;j<jb;j++) {
            if(j+H_PFN<jb) pf_sym(s,order[j+H_PFN],wide);
            int y=order[j],len=sublen(s,y,c->words);
            int nc=!j || newclass(s,prev,prevlen,y,len,wide); /* CLAUDE 2026-12-18 (lane N) N4 */
            word|=(uint64_t)nc<<(j&63);
            news+=nc;
            if((j&63)==63 || j==jb-1) { s->types[j>>6]=word; word=0; } /* CLAUDE 2026-12-24 (lane V) V1: was P->diff */
            prev=y; prevlen=len;
        }
    }
    P->part[t]=news;
    kolmo_team_barrier(tm);
    if(!t) { int64_t k=0; for(int u=0;u<T;u++) { P->base[u]=k; k+=P->part[u]; } P->classes=(int)k; }
    kolmo_team_barrier(tm);
    /* pass 2: the names, from this thread's first class on */
    int cls=(int)P->base[t];
    for(int j=ja;j<jb;j++) {
        if(j+H_PFN<jb) prefetch_w(order,m+order[j+H_PFN]/2);
        cls+=(int)(s->types[j>>6]>>(j&63)&1); /* CLAUDE 2026-12-24 (lane V) V1: was P->diff */
        order[m+order[j]/2]=cls-1;
    }
}
static void pname_b(void *ctx,int t,int T,kolmo_team *tm) { pname_body(ctx,t,T,tm,0); }
static void pname_w(void *ctx,int t,int T,kolmo_team *tm) { pname_body(ctx,t,T,tm,1); }
static int pname(Level *s,int32_t *order,int m,size_t words,const int wide) {
    Nam c={.s=s,.order=order,.m=m,.words=words};
    kolmo_crew_run(s->par->crew,s->par->T,wide?pname_w:pname_b,&c);
    return s->par->classes;
}
/* ---- map-back of the reduced suffix array, then the clearing of order[m..n) (pmap) ---- */
typedef struct { Level *s; int32_t *order; int m; size_t words; int mapback; } Map;
static void pmap_job(void *ctx,int t,int T,kolmo_team *tm) {
    Map *c=ctx;
    Level *s=c->s;
    Par *P=s->par;
    int32_t *order=c->order;
    const int n=s->n,m=c->m,W=(int)c->words;
    if(c->mapback) {
        int32_t *ids=order+n-m;
        int wa=ksplit(0,W,t,T),wb=ksplit(0,W,t+1,T);
        int64_t k=0;
        for(int w=wa;w<wb;w++) k+=__builtin_popcountll(s->lms[w]);
        P->part[t]=k;
        kolmo_team_barrier(tm);
        if(!t) { int64_t z=0; for(int u=0;u<T;u++) { P->base[u]=z; z+=P->part[u]; } }
        kolmo_team_barrier(tm);
        /* the ascending bit walk of sort_level: ids[k] = the k-th boundary position */
        int kk=(int)P->base[t];
        for(int w=wa;w<wb;w++) for(uint64_t b=s->lms[w];b;b&=b-1) ids[kk++]=(w<<6)+__builtin_ctzll(b);
        kolmo_team_barrier(tm);
        int ja=ksplit(0,m,t,T),jb=ksplit(0,m,t+1,T);
        for(int j=ja;j<jb;j++) {
            if(j+H_PFN<jb) __builtin_prefetch(&ids[order[j+H_PFN]]);
            order[j]=ids[order[j]];
        }
        kolmo_team_barrier(tm);  /* ids lies in order[m..n), cleared next */
    }
    int ca=ksplit(m,n,t,T),cbnd=ksplit(m,n,t+1,T);
    memset(order+ca,0xff,(size_t)(cbnd-ca)*sizeof *order);
}
static void pmap(Level *s,int32_t *order,int m,size_t words,int mapback) {
    Map c={.s=s,.order=order,.m=m,.words=words,.mapback=mapback};
    kolmo_crew_run(s->par->crew,s->par->T,pmap_job,&c);
}
/* ---- CLAUDE 2026-12-24 (lane E1) E1a: the reduced text on the team (pred) ----
 * Why: at four threads the reduced text (the names of the boundaries in text order, written to order[n-m..n) for the
 * level below) was built by thread 0 alone while the team waited: 68 ms of the 30 panel files' fast encode at the byte
 * level and 24 ms at the integer levels (timeline probe, lanes/E1.md step 0; machine under load). The one-thread code
 * walks the boundary bitmap from the top and writes ids[--k] = order[m + i/2] in place: name slots (order[m..m+n/2))
 * and the destination (order[n-m..n)) can overlap when m > n/4, and the descending order is what makes the in-place
 * walk safe; split over threads it would not be. So two passes, with a barrier between them:
 *  1. each thread takes a range of bitmap words, counts its boundaries (popcount), and after a prefix sum of the
 *     per-thread counts (the boundaries' ranks, as pmap_job() does for the map-back) writes the name of its k-th
 *     boundary to order[k]. order[0..m) is free at this point: it held the sorted boundaries, which only the naming
 *     read, and the level below (or try_ls()) overwrites it with the reduced suffix array before reading it. Reads
 *     (order[m..m+n/2)) and writes (order[0..m)) do not meet;
 *  2. each thread copies its share of order[0..m) to order[n-m..n) (disjoint ranges: m <= n/2).
 * Same reduced text, same values everywhere the level below or the map-back reads (order[0..m) is garbage either way
 * when the child starts). Cost: m more 4-byte writes and reads than the one-thread walk, on T threads. The reduced
 * text is SA-IS's (G. Nong, S. Zhang, W. H. Chan, "Two efficient algorithms for linear time suffix array
 * construction", IEEE Trans. Computers 2011); the per-thread count and exclusive prefix sum is the usual parallel
 * pack, as in lane K's pmap_job(). */
typedef struct { Level *s; int32_t *order; int m; size_t words; } Red;
static void pred_job(void *ctx,int t,int T,kolmo_team *tm) {
    Red *c=ctx;
    Level *s=c->s;
    Par *P=s->par;
    int32_t *order=c->order;
    const int n=s->n,m=c->m,W=(int)c->words;
    int wa=ksplit(0,W,t,T),wb=ksplit(0,W,t+1,T);
    int64_t k=0;
    for(int w=wa;w<wb;w++) k+=__builtin_popcountll(s->lms[w]);
    P->part[t]=k;
    kolmo_team_barrier(tm);
    if(!t) { int64_t z=0; for(int u=0;u<T;u++) { P->base[u]=z; z+=P->part[u]; } }
    kolmo_team_barrier(tm);
    int kk=(int)P->base[t];
    for(int w=wa;w<wb;w++) for(uint64_t b=s->lms[w];b;b&=b-1) {
        int i=(w<<6)+__builtin_ctzll(b);
        order[kk++]=order[m+i/2];
    }
    kolmo_team_barrier(tm);  /* every name is read before order[n-m..n) is written */
    int ja=ksplit(0,m,t,T),jb=ksplit(0,m,t+1,T);
    memcpy(order+n-m+ja,order+ja,(size_t)(jb-ja)*sizeof *order);
}
static void pred(Level *s,int32_t *order,int m,size_t words) {
    Red c={.s=s,.order=order,.m=m,.words=words};
    kolmo_crew_run(s->par->crew,s->par->T,pred_job,&c);
}
/* ---- CLAUDE 2026-12-24 (lane E1) E1b: the compaction after the first induction on the team (pcomp) ----
 * Why: at four threads the compaction (C3/H4/N6: the small-type tail of every bucket is scanned and the boundaries,
 * FLAG clear, are packed to order[0..m) in bucket order) ran on thread 0 alone: 28 ms of the 30 panel files' fast
 * encode at the byte level and 39 ms at the integer levels (lanes/E1.md step 0, machine under load). The one-thread
 * loop compacts in place (k <= i); cut into thread ranges, a thread's writes could land on slots that a thread with
 * a lower range has not read yet. So:
 *  0. the buckets are cut into G = 64 groups of equal bucket count; each thread sums the slots (count[c]) of its share
 *     of the groups; thread 0 turns the sums into group starts and gives each thread a run of whole groups holding
 *     about n/T slots (slot ranges [w0_t, w0_{t+1}) in bucket order);
 *  1. each thread runs the one-thread loop on its own buckets, compacting into the start of its own range (k starts
 *     at w0_t <= every slot it reads, so it never overtakes its reads, and it touches no other thread's slots), and
 *     counts its boundaries cnt_t (and lc[c] per bucket at the byte level, as the one-thread loop);
 *  2. thread 0 sets base_t = cnt_0 + .. + cnt_{t-1} (the final place of thread t's run; base_{t+1} <= w0_{t+1}, as
 *     every boundary is a slot) and a WAVE per thread: wave_t = 1 + the largest wave of a lower thread u whose run
 *     [w0_u, w0_u + cnt_u) meets thread t's destination [base_t, base_t + cnt_t), else 0. A higher thread's run never
 *     meets it (it starts at or above base_{t+1}). The threads then move their runs down (memmove) wave by wave, with
 *     a barrier after each wave: a run is read before any destination that meets it is written.
 * Result: order[0..m) holds the same boundaries in the same order, lc[] the same counts, k == m is checked as before;
 * the slots above m hold other garbage than the one-thread loop leaves there, which nothing reads (the naming writes
 * the name slots, and order[m..n) is cleared before the final seeding). Typically only the first wave or two move
 * anything (on text the first thread's run meets the second's destination). */
typedef struct { Level *s; int32_t *order; int32_t *lc; int wide; } Cmp;
static void pcomp_job(void *ctx,int t,int T,kolmo_team *tm) {
    Cmp *c=ctx;
    Level *s=c->s;
    Par *P=s->par;
    int32_t *order=c->order,*cnt=s->count,*cur=s->cursor,*lc=c->lc;
    const int A=s->alphabet,G=64;
    /* 0. slots per group, then the threads' group runs */
    for(int g=ksplit(0,G,t,T);g<ksplit(0,G,t+1,T);g++) {
        int64_t z=0;
        for(int x=ksplit(0,A,g,G);x<ksplit(0,A,g+1,G);x++) z+=cnt[x];
        P->gsum[g]=z;
    }
    kolmo_team_barrier(tm);
    if(!t) {
        int64_t z=0;
        for(int g=0;g<G;g++) { P->gstart[g]=z; z+=P->gsum[g]; }
        P->gstart[G]=z;
        int g=0;
        P->gb[0]=0;
        for(int u=1;u<T;u++) {
            int64_t want=z*u/T;
            while(g<G && P->gstart[g]<want) g++;
            P->gb[u]=g;
        }
        P->gb[T]=G;
    }
    kolmo_team_barrier(tm);
    /* 1. the one-thread loop on this thread's buckets, compacting into the start of its own range */
    int ca=ksplit(0,A,P->gb[t],G),cb=ksplit(0,A,P->gb[t+1],G);
    int64_t w0=P->gstart[P->gb[t]];
    int k=(int)w0,end=(int)w0;
    for(int x=ca;x<cb;x++) {
        end+=cnt[x];
        int k0=k;
        for(int i=cur[x];i<end;i++) {
            int v=order[i];
            order[k]=v;
            k+=!(v&FLAG);
        }
        if(!c->wide) lc[x]=k-k0;
    }
    P->w0[t]=w0;
    P->part[t]=k-w0;
    kolmo_team_barrier(tm);
    /* 2. destinations and waves */
    if(!t) {
        int64_t z=0;
        P->waves=0;
        for(int u=0;u<T;u++) {
            P->base[u]=z;
            int w=0;
            for(int v=0;v<u;v++)
                if(P->part[u] && P->part[v] && P->w0[v]<z+P->part[u] && z<P->w0[v]+P->part[v] && P->wave[v]+1>w)
                    w=P->wave[v]+1;
            P->wave[u]=w;
            if(w+1>P->waves) P->waves=w+1;
            z+=P->part[u];
        }
        P->m=(int)z;
    }
    kolmo_team_barrier(tm);
    for(int w=0;w<P->waves;w++) {
        if(P->wave[t]==w && P->part[t] && P->base[t]!=P->w0[t])
            memmove(order+P->base[t],order+P->w0[t],(size_t)P->part[t]*sizeof *order);
        kolmo_team_barrier(tm);
    }
}
/* returns the number of boundaries found (the caller checks it against m) */
static int pcomp(Level *s,int32_t *order,int32_t *lc,int wide) {
    Cmp c={.s=s,.order=order,.lc=lc,.wide=wide};
    kolmo_crew_run(s->par->crew,s->par->T,pcomp_job,&c);
    return s->par->m;
}
/* CLAUDE 2026-12-18 (lane K) K1: end of the threaded section. */
/* ====================================================================================================================
 * CLAUDE 2026-12-18 (lane N) N1: the reduced problem by prefix doubling when its symbols are nearly unique.
 *
 * Measured (lanes/N.md, 32 MiB blocks): below the byte level SA-IS recurses through 4 to 7 integer levels, and the
 * deeper ones have almost no repeated symbols (webster: the reduced strings of levels 3, 4, 5 have 91%, 99.7%,
 * 99.7% distinct names; devstral gguf level 2: 94.6%), yet each level pays the whole SA-IS pipeline again
 * (classification, two inductions, naming, its own recursion, map-back, two more inductions): 25-45% of the sort.
 * When most symbols are distinct, sorting the suffixes of the reduced string R is almost only a bucket sort by the
 * first symbol; the few groups of equal symbols are then refined by prefix doubling. This is Larsson and Sadakane,
 * "Faster suffix sorting", Theoretical Computer Science 387(3):258-272 (2007): V[i] = group number of suffix i (the
 * index of the last slot of its group in I), each pass sorts every unsorted group by the key V[i+h] and splits it
 * into subgroups of equal key, h doubles, sorted runs of I are skipped through negative lengths. Written here from
 * the paper's description; one deliberate difference: the keys of a group are read into a buffer before the group
 * is sorted and its subgroups renumbered (the paper renumbers parts of a group while it is still being split), so
 * that no key read for a group depends on the order in which that group's parts are processed.
 *
 * Why the bytes cannot change: R's suffix array is unique (implicit smallest terminal; R's last symbol is unique,
 * as the last LMS substring runs into the terminal and gets a name of its own, C1), so prefix doubling returns
 * exactly the array that the SA-IS recursion returns; the caller maps it back as before. Proved by equiv_test and
 * probes-k/sa_par against the p4j-f sorter, and by whole frames (lanes/N.md).
 *
 * When: classes >= N_LS_PERMILLE/1000 of m (the share of distinct symbols in R), and there is room for V (m slots)
 * and for the largest group's sort buffer (8 bytes per element beyond N_BUF elements) in a free region of an
 * ancestor's order array (Level.spare: the slots [m, n-m) of a level are free while its descendants run, as they only
 * use [0, m) and R sits at [n-m, n)). The bucket array of the first symbol (4 bytes per class, dead before the
 * refinement) goes into the buffer's part of that free region; only when it does not fit is it allocated, and that is
 * less than the SA-IS level it replaces allocates (count and cursor, 8 bytes per class, and two bitmaps), so frame.c's
 * heap bound still holds. (The first version always allocated it: devstral's encoder peak rose 8.8 MiB, measured.) R itself is read only by the initial bucket sort and
 * stays intact; if the refinement needs more than N_LS_BUDGET*m element visits in all (long repeats in R: doubling
 * then costs O(m log m)), ls_sort() gives up and the caller runs the SA-IS recursion on the intact R, so the worst
 * case stays linear plus the bounded wasted work. Measured on the 12 larger panel files: 0.01 to 1.34 visits per
 * symbol (lanes/N.md), so the budget of 4 is never reached there.
 * The threshold: doubling at a share of 0.36 distinct symbols (devstral gguf, level 1) made the whole 32 MiB sort
 * 4.1 times slower, at 0.44 (webster, level 2) 9-20% slower; from 0.6 up it was faster on every file tried; the
 * thresholds 0.45 and 0.60 measured alike on five files, 0.55 lies between them.
 * Integer arithmetic only; one thread (the threaded sort runs it on its calling thread).
 * ==================================================================================================================== */
#ifndef N_LS_PERMILLE
#define N_LS_PERMILLE 550
#endif
#ifndef N_LS_BUDGET
#define N_LS_BUDGET 4
#endif
/* N_BUF: groups up to this size are sorted in a buffer on the stack, larger ones in the free region. The three
 * N_* values change only the speed, never the result; probes-n/build.sh sets them to extremes so that the tests
 * reach every path (doubling at every level, frequent give-ups, the large-group buffer). */
#ifndef N_LS_ST_CALLOC
#define N_LS_ST_CALLOC 0 /* CLAUDE 2026-12-18 (lane N): 1 in probes-n's ls_check_stc, to test the allocated bucket array */
#endif
#ifndef N_BUF
#define N_BUF 1024
#endif
enum { N_SMALL=16 };
/* ascending sort of distinct 64-bit values: quicksort (median of three, smaller side first by recursion, larger
 * side by the loop: depth O(log k)) with insertion sort below N_SMALL. The values are distinct (the low 32 bits are
 * distinct positions), so the result does not depend on the pivots. */
static void u64_sort(uint64_t *a,int k) {
    while(k>N_SMALL) {
        uint64_t x=a[0],y=a[k/2],z=a[k-1];
        uint64_t piv=x<y?(y<z?y:(x<z?z:x)):(x<z?x:(y<z?z:y));
        int i=0,j=k-1;
        for(;;) {
            while(a[i]<piv) i++;
            while(a[j]>piv) j--;
            if(i>=j) break;
            uint64_t t=a[i]; a[i]=a[j]; a[j]=t;
            i++; j--;
        }
        /* [0, j] <= piv <= [j+1, k) (Hoare); both sides are non-empty and shorter than k */
        int left=j+1;
        if(left<k-left) { u64_sort(a,left); a+=left; k-=left; }
        else { u64_sort(a+left,k-left); k=left; }
    }
    for(int i=1;i<k;i++) {
        uint64_t v=a[i];
        int j=i;
        for(;j>0 && a[j-1]>v;j--) a[j]=a[j-1];
        a[j]=v;
    }
}
/* the suffix array of R[0..m) (names 0..classes-1) into I[0..m); V: m free slots, big: room for `nbig` 64-bit
 * values (the sort buffer of groups larger than N_BUF). Returns 0 when done, 1 when it gave up (I and V are then
 * garbage, R is untouched) or could not allocate. */
static int ls_sort(const int32_t *R,int m,int classes,int32_t *I,int32_t *V,uint64_t *big,size_t nbig) {
    /* CLAUDE 2026-12-18 (lane N) N1: st lives in the free region of the 64-bit buffer when it fits (it is dead before
     * the buffer is first used); a calloc here raised devstral's encoder peak by 8.8 MiB (the replaced SA-IS level
     * allocates nothing). The calloc stays only for a region too small. */
    int32_t *st;
    int own=N_LS_ST_CALLOC || (size_t)classes+1>2*nbig;
    /* CLAUDE 2026-12-24 (lane P0): calloc and free of st through sx_alloc()/sx_free(), same size (was calloc(classes+1,4)) */
    if(own) { st=sx_alloc(((size_t)classes+1)*sizeof *st,1); if(!st) return 1; }
    else { st=(int32_t *)(void *)big; memset(st,0,((size_t)classes+1)*sizeof *st); }
    /* bucket sort by the first symbol: st[c] = start of bucket c, then (after the placement) the start of c+1 */
    for(int i=0;i<m;i++) { if(i+H_PFN<m) __builtin_prefetch(&st[R[i+H_PFN]+1],1); st[R[i]+1]++; }
    int maxg=0;
    for(int c=0;c<classes;c++) { if(st[c+1]>maxg) maxg=st[c+1]; st[c+1]+=st[c]; }
    if(maxg>N_BUF && (size_t)maxg>nbig) { if(own) sx_free(st,((size_t)classes+1)*sizeof *st); return 1; }
    for(int i=0;i<m;i++) {
        if(i+H_PFN<m) __builtin_prefetch(&st[R[i+H_PFN]]);
        I[st[R[i]]++]=i;
    }
    /* V[i] = last slot of i's group; a group of one is sorted: its slot becomes -1 (a sorted run of length 1) */
    for(int i=0;i<m;i++) {
        if(i+H_PFN<m) __builtin_prefetch(&st[R[i+H_PFN]]);
        int c=R[i],e=st[c],b=c?st[c-1]:0;
        V[i]=e-1;
        if(e-b==1) I[b]=-1;
    }
    if(own) sx_free(st,((size_t)classes+1)*sizeof *st);
    PROBE(P_CLASSIFY);
    uint64_t small[N_BUF];
    long long work=0,budget=(long long)N_LS_BUDGET*m;
    for(int h=1;;h*=2) {
        int j=0,sl=0;
        while(j<m) {
            int v=I[j];
            if(v<0) { j-=v; sl-=v; continue; }
            if(sl) { I[j-sl]=-sl; sl=0; }
            int g=V[v],k=g-j+1;
            work+=k;
            if(work>budget) return 1;
            uint64_t *buf=k<=N_BUF?small:big;
            /* the keys: V[p+h], read before anything of this group changes; p+h < m for every member of a group of
             * two or more (a suffix whose h-prefix reaches R's unique last symbol is alone in its group), the test
             * only guards the read. Key+1 so that the out-of-range key -1 sorts first, as the terminal would. */
            for(int t=0;t<k;t++) {
                if(t+8<k) { int q=I[j+t+8]+h; if(q<m) __builtin_prefetch(&V[q]); }
                int p=I[j+t];
                uint32_t key=p+h<m?(uint32_t)V[p+h]+1u:0u;
                buf[t]=(uint64_t)key<<32|(uint32_t)p;
            }
            if(k==2) { if(buf[0]>buf[1]) { uint64_t x=buf[0]; buf[0]=buf[1]; buf[1]=x; } }
            else u64_sort(buf,k);
            /* the subgroups of equal key, in order; each gets the number of its last slot */
            for(int a=0;a<k;) {
                int b=a;
                uint32_t key=(uint32_t)(buf[a]>>32);
                while(b+1<k && (uint32_t)(buf[b+1]>>32)==key) b++;
                if(a==b) { int p=(int)(uint32_t)buf[a]; V[p]=j+a; I[j+a]=-1; }
                else for(int t=a;t<=b;t++) { int p=(int)(uint32_t)buf[t]; V[p]=j+b; I[j+t]=p; }
                a=b+1;
            }
            j=g+1;
        }
        if(sl) I[m-sl]=-sl;
        if(I[0]==-m) break;
        if(h>=m) return 1; /* cannot happen (R's last symbol is unique); a guard against an endless loop */
    }
    PROBE(P_IND_L);
    /* every group is a single suffix: V[i] is its rank */
    for(int i=0;i<m;i++) I[V[i]]=i;
    PROBE(P_FIND_S);
    return 0;
}
/* CLAUDE 2026-12-18 (lane N) N1: try ls_sort() on the reduced string ids[0..m) of a level whose order array is
 * order[0..n); spare/nspare: the inherited free region (see Level.spare). Returns 0 when order[0..m) holds R's
 * suffix array, 1 when the caller must run the SA-IS recursion instead (R intact). */
static int try_ls(const int32_t *ids,int m,int classes,int32_t *order,int n,int32_t *spare,size_t nspare) {
    if((long long)classes*1000<(long long)N_LS_PERMILLE*m) return 1;
    /* the larger free region: this level's [m, n-m) or the inherited one */
    int32_t *f=order+m;
    size_t nf=(size_t)(n-2*m);
    if(spare && nspare>nf) { f=spare; nf=nspare; }
    if(nf<(size_t)m) return 1;
    /* V in the first m slots, the 64-bit buffer after them (8-byte aligned) */
    uintptr_t b=((uintptr_t)(f+m)+7)&~(uintptr_t)7;
    uintptr_t e=(uintptr_t)(f+nf);
    size_t nbig=e>b?(e-b)/8:0;
    PROBE_DOWN();
    int rc=ls_sort(ids,m,classes,order,f,(uint64_t *)b,nbig);
    PROBE_UP();
    return rc;
}
/* CLAUDE 2026-12-18 (lane N) N3: classification of the byte level, word-parallel. Same type bits and counts as the
 * one-thread loop in sort_level() (kept for the integer levels): position i is small (S) iff T[i] < T[i+1], or
 * T[i] == T[i+1] and i+1 is small; n-1 is large (the terminal is smaller). That loop carries `kind` from one
 * position to the next (a dependency of one select per byte) and counts with one histogram, whose increments of the
 * same counter wait for each other on runs of equal bytes. Here, per 64 positions: the masks lt (T[i] < T[i+1]) and
 * eq (T[i] == T[i+1]) have no dependency between positions; the recurrence S_k = lt_k | (eq_k & S_{k+1}) is a carry
 * chain running from bit 63 down to bit 0, solved by one addition after the bit order is reversed (generate = lt,
 * propagate = eq, carry-in = the type of the next word's first position; the carries of (lt|eq) + lt + cin are the
 * types): the carry-lookahead identity of binary adders, used for bit-parallel string algorithms since Baeza-Yates
 * and Gonnet, "A new approach to text searching", CACM 35(10), 1992, and Myers, "A fast bit-vector algorithm for
 * approximate string matching based on dynamic programming", JACM 46(3), 1999. The counts use four histograms
 * (position mod 4) added at the end, so that a run of equal bytes no longer serialises the increments.
 * CLAUDE 2026-12-18 (lane R4F): provenance of the four histograms (comment only; lanes/R4-verify.md section 8): the
 * same folklore technique lane M names in inverse.c (several count tables against the store-to-load dependency of
 * one counter); zstd's histogram code is publicly known to use four tables. zstd's source was not opened by lane N
 * or by this lane; the code here is lane N's own.
 * Integer arithmetic only; the bit reversal is the compiler's builtin where it exists, else a portable swap
 * network with the same result. */
INLINE uint64_t rev64(uint64_t x) {
#if defined(__has_builtin)
#if __has_builtin(__builtin_bitreverse64)
    return __builtin_bitreverse64(x);
#endif
#endif
    x=((x>>1)&0x5555555555555555ull)|((x&0x5555555555555555ull)<<1);
    x=((x>>2)&0x3333333333333333ull)|((x&0x3333333333333333ull)<<2);
    x=((x>>4)&0x0f0f0f0f0f0f0f0full)|((x&0x0f0f0f0f0f0f0f0full)<<4);
    return __builtin_bswap64(x);
}
/* words [wlo, whi) of the type bitmap of T[0..n); cin = type of position 64*whi (0 at or past n); the byte counts
 * of those positions are added to count[0..255]. Used by classify_bytes() (one thread, all words) and by lane K's
 * threaded classification (pcls_job(), one chunk of words per thread, cin from the next chunk). */
static void classify_range(const uint8_t *T,int n,uint64_t *typ,size_t wlo,size_t whi,uint64_t cin,int32_t *count) {
    uint32_t h[4][256];
    memset(h,0,sizeof h);
    for(size_t w=whi;w-->wlo;) {
        const int base=(int)(w<<6);
        const uint8_t *a=T+base;
        uint64_t lt=0,eq=0;  /* bit 63-k: position base+k */
        if(base+64<n) {
            for(int k=0;k<64;k++) {
                lt|=(uint64_t)(a[k]<a[k+1])<<(63-k);
                eq|=(uint64_t)(a[k]==a[k+1])<<(63-k);
            }
            for(int k=0;k<64;k+=4) { h[0][a[k]]++; h[1][a[k+1]]++; h[2][a[k+2]]++; h[3][a[k+3]]++; }
        } else {
            /* the last word: positions base .. n-1; n-1 compares with the terminal (neither < nor ==) */
            for(int k=0;base+k<n;k++) {
                if(base+k+1<n) {
                    lt|=(uint64_t)(a[k]<a[k+1])<<(63-k);
                    eq|=(uint64_t)(a[k]==a[k+1])<<(63-k);
                }
                h[k&3][a[k]]++;
            }
        }
        /* reversed: carry into bit r = type of position base+64-r (bit 0: cin) */
        uint64_t A=lt|eq,X=A+lt;
        uint64_t co=X<A;
        uint64_t Y=X+cin;
        co|=Y<X;
        uint64_t into=Y^A^lt;
        uint64_t types=rev64((into>>1)|(co<<63));
        typ[w]=types;
        cin=types&1;
    }
    for(int c=0;c<256;c++) count[c]+=(int32_t)(h[0][c]+h[1][c]+h[2][c]+h[3][c]);
}
static void classify_bytes(Level *s,size_t words) {
    memset(s->count,0,256*sizeof *s->count);
    classify_range(s->bytes,s->n,s->types,0,words,0,s->count);
}
/* ====================================================================================================================
 * CLAUDE 2026-12-24 (lane V) V1: the integer levels classify without a histogram, and take their symbol counts from
 * the parent's naming.
 *
 * Before (Codex's loop, kept by lanes A-N for the integer levels): one right-to-left pass over the reduced string R
 * that carried the type from position to position (one select per symbol, serial) and incremented count[R[i]] for
 * every i. R's symbols are class numbers (up to millions), so count[] is a table of up to tens of MiB and every
 * increment was a random access that the core could not prefetch; and after the recursion the same histogram was
 * built a second time (lane C's C8 recount: count[] is freed while the deeper levels run). Both are m random
 * read-modify-writes per level.
 *
 * Now:
 *  - the types come from classify_ids(): lane N's word-parallel carry-chain classification (N3, classify_range())
 *    with 32-bit compares and no histogram. Same bits: position i is small iff R[i] < R[i+1], or R[i] == R[i+1] and
 *    i+1 is small; position n-1 is large.
 *  - the counts come from counts_from_heads(). R is the list of the parent's boundaries in text order, each replaced
 *    by its class (name), and names are given in sorted order: the j-th boundary in sorted order gets the number of
 *    classes started at or before j, minus 1. So the occurrences of class c in R are exactly the boundaries at sorted
 *    positions h_c .. h_{c+1}-1, where h_c is the c-th position whose naming test said "new class" (h_classes = n);
 *    count[c] = h_{c+1} - h_c. The parent records those tests as a bitmap (Level.heads, one bit per sorted boundary)
 *    in its own type bitmap, which it no longer reads once its boundaries are known (types is read only by the
 *    boundary computation; the sweeps use FLAG, lane H's H2). Walking the set bits writes count[] in order: no random
 *    access. This is the bucket arithmetic of induced sorting applied one level down: the reduced string's bucket of
 *    symbol c is the c-th class's interval of the parent's sorted boundaries (Nong, Zhang and Chan 2011, section on
 *    the reduced problem; Nong, "Practical linear-time O(1)-workspace suffix sorting for constant alphabets", ACM TOIS
 *    31(3), 2013, goes further and names each class by its bucket's position; here the names are unchanged, so the
 *    reduced strings, the suffix arrays and lane N's doubling threshold are exactly as before).
 *  - the recount after the recursion (C8) reads the same bitmap again instead of R.
 * Memory: none added (the bitmap lives in an array the parent already holds; the count arrays are unchanged).
 * ==================================================================================================================== */
/* CLAUDE 2026-12-26 (lane IL) IL-b: the loop on the words [wlo, whi) with the carry-in cin = the type of position
 * 64*whi (0 at or past n), as classify_range() at the byte level, so that the team can classify chunks of words
 * (pcls_ids_job()); classify_ids() is this on all words with cin = 0 (was: the loop below with words and cin = 0) */
static void classify_ids_range(const int32_t *T,int n,uint64_t *typ,size_t wlo,size_t whi,uint64_t cin) {
    for(size_t w=whi;w-->wlo;) {
        const int base=(int)(w<<6);
        const int32_t *a=T+base;
        uint64_t lt=0,eq=0;  /* bit 63-k: position base+k (as classify_range()) */
        if(base+64<n) {
            for(int k=0;k<64;k++) {
                lt|=(uint64_t)(a[k]<a[k+1])<<(63-k);
                eq|=(uint64_t)(a[k]==a[k+1])<<(63-k);
            }
        } else {
            for(int k=0;base+k+1<n;k++) {
                lt|=(uint64_t)(a[k]<a[k+1])<<(63-k);
                eq|=(uint64_t)(a[k]==a[k+1])<<(63-k);
            }
        }
        uint64_t A=lt|eq,X=A+lt;
        uint64_t co=X<A;
        uint64_t Y=X+cin;
        co|=Y<X;
        uint64_t into=Y^A^lt;
        uint64_t types=rev64((into>>1)|(co<<63));
        typ[w]=types;
        cin=types&1;
    }
}
static void classify_ids(const int32_t *T,int n,uint64_t *typ,size_t words) { classify_ids_range(T,n,typ,0,words,0); }
/* count[c] = h_{c+1} - h_c over the set bits h_0 < h_1 < ... of heads[0..n) (h_0 = 0: the first sorted boundary always
 * starts a class), with h_classes = n. Returns the number of set bits, which the caller checks against its alphabet. */
static int counts_from_heads(const uint64_t *heads,int n,int32_t *count,int classes) {
    size_t words=((size_t)n+63)/64;
    int c=-1,prev=0;
    for(size_t w=0;w<words;w++) for(uint64_t b=heads[w];b;b&=b-1) {
        int h=(int)(w<<6)+__builtin_ctzll(b);
        if(h>=n) break;
        if(c>=0 && c<classes) count[c]=h-prev;
        c++;
        prev=h;
    }
    if(c>=0 && c<classes) count[c]=n-prev;
    return c+1;
}
/* ====================================================================================================================
 * CLAUDE 2026-12-26 (lane IL) IL-b: AN INTEGER LEVEL'S CLASSIFICATION AND COUNTS ON THE TEAM (pcls_ids), and the recount
 * after its child the same way (same bits, same counts, same suffix array).
 *
 * Why: at four threads the integer levels of a block sort run on thread 0 while the other threads wait (lane K's team
 * shares only the byte level's sweeps; lanes/E1.md "Serial pieces"; lanes/IL.md step 0 at p4j-r7c: 793 ms of the 30
 * panel files' fast 4T encode, of it 79 ms classify, 11 ms recount, 49 ms final seeding). Classification (lane V's
 * classify_ids()) and the counts from the parent's class bitmap (counts_from_heads()) read and write words and classes
 * in order, so they split by word ranges:
 *  - types: each thread classifies its words [wa, wb) with classify_ids_range(); the carry-in, the type of position
 *    e = 64*wb, is resolved as lane K's pcls_job() does at the byte level: each thread follows the run of equal symbols
 *    that starts at e into the next chunk (P->run[t]); thread 0 then sets P->kind[t] from the last chunk down (the run
 *    ends inside the next chunk: R[e] < R[j]; it runs to the end of the text: large; it covers the next chunk: R[e]
 *    against the symbol after it, or the next chunk's own kind when they are equal). Same bits as the one-thread scan
 *    (the type rule of Nong, Zhang and Chan 2009/2011: i is small iff R[i] < R[i+1], or equal and i+1 small).
 *  - counts: count[c] = h_{c+1} - h_c over the set bits h_c of s->heads (V1). Each thread counts the heads in its words
 *    (popcount, P->part); an exclusive prefix sum (P->base) gives the class number of its first head; P->run[t] holds the
 *    position of its first head (or -1); each thread writes the counts of its own classes, the last one up to the first
 *    head of a later thread (or n). The total is the number of classes, which the caller checks as before.
 * Only for levels with a team (s->par: integer levels of at least K_MIN symbols in a threaded sort); the one-thread code
 * is unchanged. Uses Par's existing per-thread fields (run, kind, part, base, classes); no memory added.
 * ==================================================================================================================== */
typedef struct { Level *s; size_t words; int types; } ClsI;
static void pcls_ids_job(void *ctx,int t,int T,kolmo_team *tm) {
    ClsI *c=ctx;
    Level *s=c->s;
    Par *P=s->par;
    const int32_t *X=s->ids;
    const int n=s->n,W=(int)c->words;
    const int wa=ksplit(0,W,t,T),wb=ksplit(0,W,t+1,T);
    if(c->types) {
        int e=wb*64<n?wb*64:n,lim=ksplit(0,W,t+2>T?T:t+2,T)*64;
        if(lim>n) lim=n;
        /* the run of equal symbols that starts at this chunk's end, followed inside the next chunk */
        if(e<n) { int j=e+1; while(j<lim && X[j]==X[e]) j++; P->run[t]=j; }
        kolmo_team_barrier(tm);
        if(!t) for(int u=T-1;u>=0;u--) {
            int eu=ksplit(0,W,u+1,T)*64,lu=ksplit(0,W,u+2>T?T:u+2,T)*64;
            if(eu>=n) { P->kind[u]=0; continue; }      /* chunk ends at the text's end: next is the terminal */
            if(lu>n) lu=n;
            int j=P->run[u];
            if(j<lu) P->kind[u]=X[eu]<X[j];           /* the run ends inside the next chunk */
            else if(lu>=n) P->kind[u]=0;                /* runs into the terminal: large */
            else P->kind[u]=X[eu]==X[lu]?P->kind[u+1]:X[eu]<X[lu];
        }
        kolmo_team_barrier(tm);
        classify_ids_range(X,n,s->types,(size_t)wa,(size_t)wb,e<n?(uint64_t)P->kind[t]:0);
        kolmo_team_barrier(tm);  /* P->run is reused below */
    }
    /* the counts: this thread's heads (bits at or above n are 0 in s->heads, see counts_from_heads()) */
    const uint64_t *hd=s->heads;
    int64_t k=0;
    int first=-1;
    for(int w=wa;w<wb;w++) if(hd[w]) { if(first<0) first=(w<<6)+__builtin_ctzll(hd[w]); k+=__builtin_popcountll(hd[w]); }
    P->part[t]=k;
    P->run[t]=first;
    kolmo_team_barrier(tm);
    if(!t) { int64_t z=0; for(int u=0;u<T;u++) { P->base[u]=z; z+=P->part[u]; } P->classes=(int)z; }
    kolmo_team_barrier(tm);
    int next=n;
    for(int u=t+1;u<T;u++) if(P->run[u]>=0) { next=P->run[u]; break; }
    int cl=(int)P->base[t],prev=-1;
    const int A=s->alphabet;
    int32_t *count=s->count;
    for(int w=wa;w<wb;w++) for(uint64_t b=hd[w];b;b&=b-1) {
        int h=(w<<6)+__builtin_ctzll(b);
        if(prev>=0 && cl-1<A) count[cl-1]=h-prev;
        cl++;
        prev=h;
    }
    if(prev>=0 && cl-1<A) count[cl-1]=next-prev;
}
/* classification (types = 1) and counts of an integer level on the team; returns the number of classes (the set bits of
 * s->heads), which must equal s->alphabet */
static int pcls_ids(Level *s,size_t words,int types) {
    ClsI c={.s=s,.words=words,.types=types};
    kolmo_crew_run(s->par->crew,s->par->T,pcls_ids_job,&c);
    return s->par->classes;
}
static int sort_ids(Level s,int32_t *order);
INLINE int sort_level(Level s,int32_t *order,const int wide) {
    int n=s.n;
    if(n<=1) { if(n) order[0]=0; return 0; }
    /* CLAUDE 2026-12-17 C2/C4: two word bitmaps; frame.c encode_task() counts 2*8*ceil(n/64) bytes. */
    size_t words=((size_t)n+63)/64;
    lvl_alloc(&s,words); /* CLAUDE 2026-12-24 (lane P0): was the three callocs of types, lms and count (see lvl_alloc()) */
    int result=-2;
    if(!s.types || !s.lms || !s.count) goto done;
    s.cursor=s.count+s.alphabet;
    PROBE(P_ALLOC);
    /* CLAUDE 2026-12-18 (lane K) K1: with a thread team (s.par) a level of at least K_MIN symbols runs the threaded
     * steps; shorter levels, and every level of a one-thread sort, run the code below unchanged. */
    if(s.par && n<K_MIN) s.par=NULL;
    /* CLAUDE 2026-12-26 (lane IL) IL-a: an integer level on one thread with the parent's class bitmap names during its
     * first induction (induce_name_ids()); 0 at the byte level (a constant there: its code is unchanged) */
    /* CLAUDE 2026-12-26 (lane IL) IL-a: integer levels on one thread whose alphabet is at most IL_AMAX classes
     * (induce_name_ids(); see there) */
    const int fw=wide && !s.par && s.heads && s.alphabet<=IL_AMAX;
    int m=0;
    if(s.par && !wide) m=pclassify(&s,order,words);  /* K1: classification, bitmap, clearing, seeding */
    else {
    /* CLAUDE 2026-12-18 (lane N) N3: the byte level classifies word-parallel (classify_bytes(), same bits and counts) */
    if(!wide) classify_bytes(&s,words);
    /* CLAUDE 2026-12-24 (lane V) V1: integer levels: word-parallel types and counts from the parent's class bitmap
     * (see classify_ids()); Codex's loop below stays for an integer level without that bitmap (none today) */
    /* CLAUDE 2026-12-26 (lane IL) IL-b: with a team, both on the team (pcls_ids(); same bits and counts) */
    else if(s.heads && s.par) { if(pcls_ids(&s,words,1)!=s.alphabet) { result=-1; goto done; } }
    else if(s.heads) {
        classify_ids(s.ids,n,s.types,words);
        if(counts_from_heads(s.heads,n,s.count,s.alphabet)!=s.alphabet) { result=-1; goto done; }
    }
    else {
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
    } /* CLAUDE 2026-12-18 (lane N) N3: end of the integer levels' classification */
    /* CLAUDE 2026-12-17 C2: boundary = small with a large predecessor; bit 0 of `before` is forced to 1 so
     * position 0 is never a boundary (Codex: i>0 in boundary()). Bits at and above n are 0 in types, so
     * they are 0 in lms as well. */
    PROBE(P_CLASSIFY);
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
    } /* CLAUDE 2026-12-18 (lane K): end of the one-thread classification and seeding */
    PROBE(P_SEED);
    /* CLAUDE 2026-12-17 (lane H): with m <= 1 this first induction is the last one (H1 emit, or clean);
     * otherwise its flags stay for the compaction (H4) */
    /* CLAUDE 2026-12-18 (lane K) K1: pind() is the threaded induce() of the byte level, same result */
    if(s.par && !wide) {
        if(m>1) pind(&s,order,P_IND_L,0,0);
        else if(s.col) pind(&s,order,P_IND_L,1,0);
        else pind(&s,order,P_IND_L,0,1);
    }
    /* CLAUDE 2026-12-25 (lane EN) EN1: the byte level's first induction on one thread also names (induce_name()); was
     * induce(&s,order,0,P_IND_L,0,0) as at the integer levels */
    else if(m>1 && !wide) induce_name(&s,order);
    /* CLAUDE 2026-12-26 (lane IL) IL-a: the integer levels on one thread too (induce_name_ids()); was induce() below */
    else if(m>1 && fw) induce_name_ids(&s,order);
    else if(m>1) induce(&s,order,wide,P_IND_L,0,0);
    else if(!wide && s.col) induce(&s,order,0,P_IND_L,1,0);
    else induce(&s,order,wide,P_IND_L,0,1);
    if(s.par && s.par->bad) { result=-1; goto done; } /* CLAUDE 2026-12-18 (lane K): a failed window check */
    if(m>1) {
        /* CLAUDE 2026-12-17 C3: after the right-to-left sweep cursor[c] is the first small suffix of
         * bucket c; boundaries are small, so only the tails need to be looked at. The boundaries come out
         * in the same (sorted) order as Codex's full scan. k never passes the read position. */
        int k=0,end=0;
        /* CLAUDE 2026-12-18 (lane N) N2: lc[c] = number of boundaries whose first byte is c (byte level only), for
         * the block seeding of the final induction below */
        int32_t lc[256];
        /* CLAUDE 2026-12-24 (lane E1) E1b: with a thread team the compaction runs on it (pcomp(): same boundaries in
         * the same order in order[0..m), same lc[]); was always the one-thread loop below */
        if(s.par) k=pcomp(&s,order,lc,wide);
        /* CLAUDE 2026-12-26 (lane IL) IL-a: after induce_name_ids() the cursors are in CL (il_compact()); same result */
        else if(fw) k=il_compact(&s,order);
        else
        for(int c=0;c<s.alphabet;c++) {
            end+=s.count[c];
            if(!wide) lc[c]=k;
            /* CLAUDE 2026-12-17 (lane H) H4: was if(boundary(&s,p)) order[k++]=p, a random read of the boundary
             * bitmap per small suffix. The slots of these tails hold small suffixes q with FLAG = (q-1 small or
             * q == 0) (H2), so q is a boundary (small, q > 0, q-1 large) iff FLAG is clear; a clear FLAG also
             * means the slot is not -1 (which has bit 30 set). Same slots, same order; the k!=m check stays. */
            /* CLAUDE 2026-12-18 (lane N) N6: branch-free (store always, advance by the test): the test follows the
             * data (about half of the small suffixes are boundaries), so the branch mispredicted often. k <= i, so
             * the store never reaches a slot that is still to be read; the kept values and their order are the same. */
            for(int i=s.cursor[c];i<end;i++) {
                int v=order[i];
                order[k]=v;
                k+=!(v&FLAG);
            }
            if(!wide) lc[c]=k-lc[c];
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
        /* CLAUDE 2026-12-18 (lane K) K1: threaded naming, same names (pname()) */
        /* CLAUDE 2026-12-24 (lane V) V1: both namings also store their "new class" bits in s.types (bit j for the
         * j-th sorted boundary), which the integer level below reads as Level.heads; s.types is no longer read here */
        /* CLAUDE 2026-12-24 (lane RF): from here on s.types holds CLASS HEADS, not position types (see Level.types):
         * do not read it as types below this line, and do not reuse its words while sort_ids() (the child) runs or
         * before the recount after it has read them. */
        if(s.par) classes=pname(&s,order,m,words,wide);
        else if(!wide) {
        /* CLAUDE 2026-12-25 (lane EN) EN1: the byte level on one thread takes "new class" from the bits that
         * induce_name() left on the boundaries (see there): the k-th boundary in sorted order starts a class iff the
         * (k-1)-th one's d bit (EN_CB) is set; the first one always does. No sublen(), no text read. The same names
         * and head bits as the loop below (which the integer levels keep); the bits are stripped from order[j]. */
        uint64_t hw=0;
        int nc=1;
#ifdef EN_CHECK
        /* probes-en: the old test beside the new bits, abort on the first boundary whose "new class" differs */
        int ck_prev=0,ck_len=0;
#endif
        for(int j=0;j<m;j++) {
            if(j+H_PFN<m) prefetch_w(order,m+(order[j+H_PFN]&EN_KEEP)/2);
            int v=order[j],y=v&EN_KEEP;
#ifdef EN_CHECK
            { int len=sublen(&s,y,words); if(nc!=(!j || newclass(&s,ck_prev,ck_len,y,len,0))) abort(); ck_prev=y; ck_len=len; }
#endif
            order[j]=y;
            classes+=nc;
            hw|=(uint64_t)nc<<(j&63);
            if((j&63)==63) { s.types[j>>6]=hw; hw=0; }
            order[m+y/2]=classes-1;
            nc=(v>>29)&1;
        }
        if(m&63) s.types[(m-1)>>6]=hw;
        }
        else if(fw) {
        /* CLAUDE 2026-12-26 (lane IL) IL-a: lane EN's loop above for an integer level named by induce_name_ids(): "new
         * class" from the d bit (EN_CB) of the previous sorted boundary, no sublen(), no read of the names. The same
         * names and head bits as the loop below; the bits are stripped from order[j]. */
        uint64_t hw=0;
        int nc=1;
#ifdef IL_CHECK
        int ck_prev=0,ck_len=0;
#endif
        for(int j=0;j<m;j++) {
            if(j+H_PFN<m) prefetch_w(order,m+(order[j+H_PFN]&EN_KEEP)/2);
            int v=order[j],y=v&EN_KEEP;
#ifdef IL_CHECK
            { int len=sublen(&s,y,words); if(nc!=(!j || newclass(&s,ck_prev,ck_len,y,len,wide))) abort(); ck_prev=y; ck_len=len; }
#endif
            order[j]=y;
            classes+=nc;
            hw|=(uint64_t)nc<<(j&63);
            if((j&63)==63) { s.types[j>>6]=hw; hw=0; }
            order[m+y/2]=classes-1;
            nc=(v>>29)&1;
        }
        if(m&63) s.types[(m-1)>>6]=hw;
        }
        else {
        uint64_t hw=0;
        for(int j=0;j<m;j++) {
            /* H6: the text (or names) of the boundary H_PFN slots ahead, and its name slot (for writing) */
            if(j+H_PFN<m) { int z=order[j+H_PFN]; pf_sym(&s,z,wide); prefetch_w(order,m+z/2); }
            int y=order[j],len=sublen(&s,y,words);
            /* CLAUDE 2026-12-18 (lane N) N4: the same test, branch-free for short substrings (newclass()) */
            int nc=!j || newclass(&s,prev,prevlen,y,len,wide);
            classes+=nc;
            hw|=(uint64_t)nc<<(j&63);
            if((j&63)==63) { s.types[j>>6]=hw; hw=0; }
            order[m+y/2]=classes-1;
            prev=y; prevlen=len;
        }
        if(m&63) s.types[(m-1)>>6]=hw;
        }
        PROBE(P_NAMING);
        if(classes<m) {
            int32_t *ids=order+n-m;
            /* CLAUDE 2026-12-24 (lane E1) E1a: with a thread team the reduced text is built by pred() (two passes on
             * the team, same text; see pred_job()). Was: always the one-thread walk below. */
            if(s.par) { pred(&s,order,m,words); k=0; }
            else {
            k=m;
            /* CLAUDE 2026-12-17 C2: descending bit walk, same reduced text as Codex's loop. */
            for(size_t w=words;w--;) for(uint64_t b=s.lms[w];b;) {
                int bit=63-__builtin_clzll(b);
                b^=(uint64_t)1<<bit;
                int i=(int)(w<<6)+bit;
                ids[--k]=order[m+i/2];
            }
            } /* CLAUDE 2026-12-24 (lane E1): end of the one-thread walk */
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
            if(wide) lvl_count_drop(&s); /* CLAUDE 2026-12-24 (lane P0): was free(s.count); s.count=NULL; s.cursor=NULL; */
            PROBE(P_REDUCED);
            /* CLAUDE 2026-12-18 (lane K) K1: the team goes down to the integer levels (.par) */
            /* CLAUDE 2026-12-18 (lane N) N1: prefix doubling instead of the recursion when R's symbols are nearly
             * unique (try_ls(); same suffix array). Otherwise the recursion as before, which now also inherits the
             * larger free region (this level's [m, n-m) or the inherited one) for the levels below it. */
            int32_t *csp;
            size_t cns;
            lvl_child_spare(&s,order,n,m,&csp,&cns); /* CLAUDE 2026-12-24 (lane P0): the same three lines, in a helper */
            int rc=try_ls(ids,m,classes,order,n,s.spare,s.nspare);
            /* CLAUDE 2026-12-24 (lane V) V1: .heads = this level's class bitmap (written by the naming above) */
            if(rc) rc=sort_ids((Level){.ids=ids,.n=m,.alphabet=classes,.par=s.par,.spare=csp,.nspare=cns,.heads=s.types},order);
            if(rc) { result=rc; goto done; }
            if(wide) {
                /* CLAUDE 2026-12-24 (lane P0): was s.count=calloc(...); if(!s.count) fail; s.cursor=s.count+s.alphabet; */
                if(lvl_count_again(&s)) { result=-2; goto done; }
                /* CLAUDE 2026-12-24 (lane V) V1: the recount reads the parent's class bitmap (counts_from_heads()), as
                 * the classification did; Codex's histogram of R stays for a level without it */
                /* CLAUDE 2026-12-26 (lane IL) IL-b: with a team, on the team (pcls_ids() without the types) */
                if(s.heads && s.par) pcls_ids(&s,words,0);
                else if(s.heads) counts_from_heads(s.heads,n,s.count,s.alphabet);
                else for(int i=0;i<n;i++) s.count[symbol(&s,i,1)]++;
            }
            PROBE(P_RECOUNT);
            /* CLAUDE 2026-12-18 (lane K) K1: threaded bit walk, map-back and clearing of order[m..n) (pmap()) */
            if(s.par) pmap(&s,order,m,words,1);
            else {
            /* CLAUDE 2026-12-17 C2: ascending bit walk (Codex: for(i=1;i<n;i++) if(boundary(i))). */
            for(size_t w=0;w<words;w++) for(uint64_t b=s.lms[w];b;b&=b-1)
                ids[k++]=(int)(w<<6)+__builtin_ctzll(b);
            /* CLAUDE 2026-12-17 (lane H) H6: prefetch the position H_PFN slots ahead */
            for(int j=0;j<m;j++) {
                if(j+H_PFN<m) __builtin_prefetch(&ids[order[j+H_PFN]]);
                order[j]=ids[order[j]];
            }
            }
        } else if(s.par) pmap(&s,order,m,words,0); /* CLAUDE 2026-12-18 (lane K) K1: threaded clearing only */
        /* CLAUDE 2026-12-26 (lane IL) IL-a: induce_name_ids() used count[] as CL; a level without a child (all names
         * distinct) reads count[] in its final seeding below, so it is written again from the parent's class bitmap
         * (the same values classify gave it; a level with a child did this in its recount above) */
        else if(fw) counts_from_heads(s.heads,n,s.count,s.alphabet);
        PROBE(P_MAPBACK);
        /* CLAUDE 2026-12-18 (lane N) N2: the final seeding of the byte level without reading the text. order[0..m)
         * holds the boundaries in sorted order, so those with first byte c form one block, the c-th in byte order,
         * of lc[c] slots (counted by the compaction above). Codex's loop below (j from m-1 down: the boundary p is
         * put at --cursor[T[p]]) puts that block, in the same order, at the end of bucket c; so does one memmove per
         * bucket, from the highest byte down (bucket c's block moves up or stays: its end-of-bucket target starts
         * at or above its source, and the sources of lower bytes lie below it, so nothing unread is overwritten).
         * Every other slot of bucket c is cleared to -1 right after the move, as the loop and the memset left them
         * (the sources of lower bytes end at or below the bucket's start, so the clearing cannot reach them either);
         * the pass ends at the low end of the array, where the next sweep begins. Same array, no random reads of
         * the text (the loop's T[p] was 0.4-0.65 ns per input byte of a 32 MiB block, now 0.05). */
        if(!wide) {
            int src=m,top=n;
            for(int c=256;c--;) {
                int L=lc[c];
                src-=L;
                if(L && top-L!=src) memmove(order+top-L,order+src,(size_t)L*sizeof *order);
                top-=s.count[c];
                memset(order+top,0xff,(size_t)(s.count[c]-L)*sizeof *order);
            }
        } else {
        if(!s.par) memset(order+m,0xff,(size_t)(n-m)*sizeof *order); /* CLAUDE 2026-12-18 (lane K): pmap() did it */
        buckets(&s,1);
        for(int j=m;j--;) {
            /* CLAUDE 2026-12-17 (lane H) H6: prefetch the symbol of the seed H_PFN slots ahead */
            if(j>=H_PFN) pf_sym(&s,order[j-H_PFN],wide);
            int p=order[j];
            order[j]=-1;
            order[--s.cursor[symbol(&s,p,wide)]]=p;
        }
        } /* CLAUDE 2026-12-18 (lane N) N2: end of the integer levels' seeding */
        PROBE(P_FSEED);
        /* CLAUDE 2026-12-17 (lane H): the last induction; at the byte level of b4_forward_col() it also writes
         * the column and the rows (H1) */
        /* CLAUDE 2026-12-18 (lane K) K1: threaded when there is a team */
        if(s.par && !wide) { if(s.col) pind(&s,order,P_FIND_L,1,0); else pind(&s,order,P_FIND_L,0,1); }
        else if(!wide && s.col) induce(&s,order,0,P_FIND_L,1,0);
        else induce(&s,order,wide,P_FIND_L,0,1);
    }
    /* CLAUDE 2026-12-18 (lane K) K1: pind_job() found a window into which its own insertions could land, which the
     * window rule excludes (an internal check, like k != m above): the order is incomplete, report failure, and
     * sort_bytes() redoes the sort on one thread */
    if(s.par && s.par->bad) { result=-1; goto done; }
    result=0;
done:
    PROBE(P_FREE);
    lvl_free(&s); /* CLAUDE 2026-12-24 (lane P0): was free(s.types); free(s.lms); free(s.count); */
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
/* CLAUDE 2026-12-18 (lane K) K1: `threads` added. With threads >= 2 and n >= K_MIN the block is sorted by a team of
 * that many threads (at most K_MAXT; par_new()); otherwise, or if the team cannot be set up, by the one-thread code.
 * The suffix array is the same in every case. */
static int sort_bytes(const uint8_t *src,int32_t *a,int n,Col *col,int threads) {
    if(!a || !src || n<0 || n>B4_MAX) return -1;
    Par *P=par_new(n,threads);
    PROBE_ENTER(n);
    int rc=sort_level((Level){.bytes=src,.n=n,.alphabet=256,.col=col,.par=P},a,0);
    /* CLAUDE 2026-12-18 (lane K): a threaded sort that reported failure (P->bad, excluded by construction) is redone on one thread, which
     * rewrites the whole order and column: the result never depends on the team */
    if(rc && P && P->bad) { PROBE_ENTER(n); rc=sort_level((Level){.bytes=src,.n=n,.alphabet=256,.col=col},a,0); }
    par_free(P);
    return rc;
}
/* CLAUDE 2026-12-18 (lane K) K1: `threads` is now used (was ignored, as in Codex's phase4b/sort.c) */
int b4_sa(const uint8_t *src,int32_t *a,int n,int threads) {
    return sort_bytes(src,a,n,NULL,threads);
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
    int rc=sort_bytes(src,a,n,&col,threads); /* CLAUDE 2026-12-18 (lane K) K1: threads passed (was ignored) */
    if(rc) return rc;
    uint8_t *b=(uint8_t *)a;
    size_t primary=(size_t)rows[0]-1,N=(size_t)n;
    memmove(b+1,b+3*N,primary);
    memmove(b+1+primary,b+3*N+primary+1,N-1-primary);
    b[0]=src[n-1];
    PROBE(P_COLUMN);
    return 0;
}
/* CLAUDE 2026-12-26 (lane BF): b4_forward_col() that also returns the column's run-head counts per PJM segment (see
 * bf_emit_counted()): cnt[k][c] for k < K (K = pjm_segments(n), 1..8, given by the caller; segment k = column[n*k/K ..
 * n*(k+1)/K)). Returns as b4_forward_col() (same sort, column and rows, the same bytes left in a), and sets *counted to
 * 1 when the counts are complete: the byte level's last sweep ran on one thread (threads 1, or a block below K_MIN, or
 * sort_bytes()'s one-thread retry). Otherwise (*counted 0: the threaded sweep, pind(), does not count; n < 2) cnt is
 * unspecified and the caller counts as before. b4_forward_col() is left as it is: this is its body with the counts
 * added to the Col. */
int b4_forward_col_counted(const uint8_t *src,int32_t *a,int n,int step,int32_t *rows,int threads,uint32_t (*cnt)[256],
                           int K,int *counted) {
    *counted=0;
    if(!a || !rows || step<1 || !cnt || K<1 || K>8) return -1;
    /* every segment start lo_k (k >= 1) must be at least 4, so that the sweep's stop slots stay at or above 1 (see
     * bf_emit_counted(); pjm_segments() gives K > 1 only from 8 MiB on) */
    if(n<2 || n<4*K) return b4_forward_col(src,a,n,step,rows,threads);
    Col col={.bytes=(uint8_t *)a,.rows=rows,.step=(uint32_t)step,.cnt=cnt,.K=K};
    uint32_t d=(uint32_t)step;
    while(!(d&1)) { d>>=1; col.shift++; }
    uint32_t inv=d;
    for(int t=0;t<5;t++) inv*=2-d*inv;
    col.inv=inv; col.lim=UINT32_MAX/(uint32_t)step;
    int rc=sort_bytes(src,a,n,&col,threads);
    if(rc) return rc;
    uint8_t *b=(uint8_t *)a;
    size_t primary=(size_t)rows[0]-1,N=(size_t)n;
    memmove(b+1,b+3*N,primary);
    memmove(b+1+primary,b+3*N+primary+1,N-1-primary);
    b[0]=src[n-1];
    PROBE(P_COLUMN);
    *counted=col.counted;
    return 0;
}

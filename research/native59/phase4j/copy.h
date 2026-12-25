/* CLAUDE 2026-12-17: copied from research/native59/phase4b/copy.h at commit e998066d
 * (Codex, Phase 4B, P4B1) into phase4j, Claude's performance work on P4B1.
 * Unchanged unless a CLAUDE 2026-12-17 comment below says otherwise. */
/* SPDX-License-Identifier: Apache-2.0
 * Both sides insert only token starts. A hash collision can cost a match
 * but cannot change its meaning. Source positions are always in the past. */
/* CLAUDE 2026-12-17: two changes, both with the same bytes and the same verdicts (equiv_test.c compares
 * reduce() and expand() with phase4b/copy.h on every test input, on damaged streams too):
 *
 *  C6  Rolling hash. Codex's slot() recomputes a 6-byte polynomial hash, a = sum s[k]*33^(5-k) mod 2^32, at
 *      every token start. After a literal the next window differs by one byte, so the same value follows
 *      exactly from the previous one: a' = (a - s[0]*33^5)*33 + s[6] (mod 2^32, unsigned arithmetic, so the
 *      identity is exact). After a copy the window jumps, and the hash is recomputed in full, as before.
 *      Applies to reduce() (encoder) and expand() (decoder).
 *  C7  reduce() takes `cap`, the largest output its caller can accept, and gives up (returns 0, which the
 *      caller already treats as "no reduction") as soon as its output exceeds it. The output only grows, so
 *      the result would have been rejected anyway. frame.c passes n*7/8-4, the acceptance test it applies
 *      afterwards (z+4 <= n*7/8). On data with few long repeats (most of the panel under policy 4) the
 *      prefilter then stops at about 7/8 of the block instead of running to the end. */
#ifndef KOLMO_P4J_COPY_H /* CLAUDE 2026-12-17: own guard, so a test can include phase4b/copy.h beside it */
#define KOLMO_P4J_COPY_H
#include <stdint.h>
#include <stdlib.h>
enum { DICT=1<<17, MIN_COPY=64, ESCAPE=253 };
/* CLAUDE 2026-12-17 C6: the hash of the six bytes before a position, and its table slot. hash6() is Codex's
 * slot() loop; slot_of() is Codex's final multiply and shift. 33^5 = 39135393. */
static inline uint32_t hash6(const uint8_t *s) {
    uint32_t a=0;
    for(unsigned k=0;k<6;k++) a=(a<<5)+a+s[k];
    return a;
}
static inline unsigned slot_of(uint32_t a) {
    return (a*UINT32_C(2654435761))>>15;
}
/* CLAUDE 2026-12-18 (lane P): the same value written as a*33 + (in - out*33^6): the second term does not depend on
 * a, so the loop-carried chain is one shift-add and one add instead of a subtract, a multiply and an add
 * ((a - out*33^5)*33 = a*33 - out*33^6 mod 2^32; 33^6 mod 2^32 = 1291467969). Was:
 * (a-(uint32_t)out*UINT32_C(39135393))*33u+in. */
static inline uint32_t roll6(uint32_t a,uint8_t out,uint8_t in) {
    return a*33u+((uint32_t)in-(uint32_t)out*UINT32_C(1291467969));
}
/* CLAUDE 2026-12-18 (lane L): helpers of the encoder's tagged slots (reduce_step(), L1). ld64() is an unaligned
 * 8-byte load (memcpy; the value's byte order does not matter for tag8() and for equality tests). tag8() is a 6-bit
 * hash of 8 bytes in bits 26-31 (TAG_SHIFT) of a slot. match_len(p, q, lim) is the number of equal leading bytes of
 * p and q, at most lim: 8 bytes at a time, the first difference located by counting trailing zero bits of the xor
 * on little-endian machines (byte by byte elsewhere). Exactly the old `while(len<lim && p[len]==q[len]) len++`. */
#include <string.h>
enum { TAG_SHIFT=26 };
static inline uint64_t ld64(const uint8_t *p) { uint64_t v; memcpy(&v,p,8); return v; }
static inline uint32_t tag8(const uint8_t *p) {
    return (uint32_t)((ld64(p)*UINT64_C(0x9E3779B97F4A7C15))>>(64-(32-TAG_SHIFT)))<<TAG_SHIFT;
}
static inline unsigned match_len(const uint8_t *p,const uint8_t *q,unsigned lim) {
    unsigned len=0;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__
    for(;len+8<=lim;len+=8) {
        uint64_t d=ld64(p+len)^ld64(q+len);
        if(d) return len+((unsigned)__builtin_ctzll(d)>>3);
    }
#endif
    while(len<lim && p[len]==q[len]) len++;
    return len;
}
/* CLAUDE 2026-12-17 B3 (lane B): reduce_until() is reduce() with one more early stop, the prefix test of
 * understand/p4b.md opportunity p4b.6(a). Once the input position reaches `check` (once only), it gives up
 * (returns 0, "no reduction", as C7 does) if the output so far is more than 31/32 of the input so far, that is,
 * if the first `check` bytes shrank by less than about 3%. The frame passes check = n/8 for blocks of at least
 * 256 KiB under the trial policy (B4_TRIAL) and check = UINT_MAX (never) everywhere else, so reduce() and the
 * policies 0-5 keep their bytes exactly. Why 31/32 at n/8 (measured on the 30-file panel, 4 MiB blocks,
 * research probe probes-b/prefix_ratio.c, lanes/B.md): every block that later passes the 7/8 test and gains from the copy had
 * shrunk by at least 5% at n/8 (hold_highway.ttf 0.949, the closest), while webster, the gguf weights, ooffice,
 * the parquet file and the zip were at 0.97-1.00 and never reach 7/8. Blocks the test stops wrongly lose only
 * the copy (they are then coded as COLUMN, which the decoder accepts as before). The decision depends only on
 * the block's bytes, so it is the same for every thread count. */
/* CLAUDE 2026-12-17 (lane I): reduce_until() can now PAUSE and be resumed, with exactly the same output. Why: in the
 * P4J frame a block of 256 KiB to 1 MiB ran the prefilter over the whole block and only then lane B's copy trial
 * (B2, copy_pays()), which on loghub-1m and silesia-xml-1m says "no copy": the full prefilter, about a quarter of
 * those files' encode time, was wasted. frame.c (encode_column_j()) now pauses the prefilter right after B3's
 * prefix test at n/8 has passed, runs B2, and resumes only when B2 says the copy pays. The decisions and bytes are
 * those of the uninterrupted run: the state below is the loop's whole state, and a resumed iteration re-runs the
 * two failure tests at the top of the loop, which passed with the same values before the pause.
 * ReduceAt holds the loop state (i, used, a, valid, check as in Codex's/lane B's loop). reduce_step() runs the
 * loop from that state; it stops at the top of the first iteration with i >= pause, AFTER the B3 test of that
 * iteration (so pausing at pause = check means "B3 has just passed"). Returns 1 when finished (the result is
 * r->used, 0 meaning "no reduction" as before), 0 when paused, -1 when the loop gave up (C7, B3 or the 6-byte
 * room test: the result is 0, "no reduction"). reduce_until() is the uninterrupted run, unchanged in behaviour. */
/* CLAUDE 2026-12-18 (lane R4G): lane P's comment on its P1 (a field `strict` in ReduceAt: strict prefix tests, 7/8
 * at n/8 and again at n/4 instead of B3's single 31/32 test at n/8) is rewritten here, because the field no longer
 * exists (removed by lane R4F, next note) and the old text read as a description of the current code. For the record,
 * lane P's measurement (probes-p/traj.c, lanes/P.md): every panel block whose copy is taken had shrunk to at most
 * 0.783 at n/8 and n/4; the two that ran the prefilter to the 7/8 cap and then gave up were at 0.946/0.971
 * (users_noindex_16k.db) and 0.864/0.927 (AppleGothic.ttf). Was: "ReduceAt has one more field, `strict` ...". */
/* CLAUDE 2026-12-18 (lane R4F): P1 REMOVED; the `strict` field and its two 7/8 tests are gone, and the prefix test is
 * again lane B's single B3 test (31/32 at `check`, once), exactly as in round 3. Why: the independent verification of
 * round 4 (lanes/R4-verify.md, section 3) built inputs whose first quarter repeats little and whose later quarters
 * repeat it (verify-r4/p1gen.py): round 3 took the copy there, P1 stopped at n/8 or n/4 and dropped it, and the frames
 * came out 3.3-6.2% larger with 2.3-2.9x the encode and 2.0-2.5x the decode cycles. A test that looks only at the
 * prefix cannot be sound: whatever has been written so far, the rest of the block can still be ONE copy (2 to 5
 * output bytes for any length >= MIN_COPY), so the only give-up that never changes a round-3 decision is the one
 * already in the loop, C7's `used > cap` (cap = n*7/8-4 is the acceptance test itself, z+4 <= n*7/8). Cost: the
 * two panel files P1 was written for (users_noindex_16k.db, AppleGothic.ttf) run the prefilter to the cap again, as
 * in round 3 (lanes/R4F.md has the measurement). Was:
 *     typedef struct { unsigned i,used,check; uint32_t a; int valid; unsigned strict; } ReduceAt; */
typedef struct { unsigned i,used,check; uint32_t a; int valid; } ReduceAt;
/* CLAUDE 2026-12-18 (lane P): the tag of the 64 bytes x[i..i+63] that a copy needs, from their first and last 8 bytes
 * (lane L's tag8() used x[i..i+7] only). Equal 64-byte windows give equal tags, so no copy of MIN_COPY = 64 or more
 * bytes is ever rejected; a candidate whose tag differs differs within its first 64 bytes, so it could not have been
 * a copy. Why: on data with many repeats shorter than 64 bytes (sqlite pages, fastq headers, logs) lane L's tag
 * matched often, and each such candidate then read x[back+56..63] (often a cache miss) and took an unpredictable
 * branch; with the last 8 bytes in the tag most of those candidates are rejected from the slot alone. */
/* CLAUDE 2026-12-18 (lane R4F): the two constants of tag64(), named (comment only; lanes/R4-verify.md section 8):
 * 0xff51afd7ed558ccd is the first multiplier of the 64-bit finaliser fmix64 of MurmurHash3 (Austin Appleby, public
 * domain); 0x9E3779B97F4A7C15 is 2^64 divided by the golden ratio (floor(2^64/phi), Fibonacci hashing as in Knuth,
 * TAOCP vol. 3, section 6.4; lane L's tag8() above uses the same constant). Only the constants are taken: tag64()
 * mixes the two 8-byte words with one xor and two multiplies and keeps the top 6 bits; it is not fmix64. */
static inline uint32_t tag64(const uint8_t *p) {
    uint64_t v=(ld64(p)^ld64(p+MIN_COPY-8)*UINT64_C(0xff51afd7ed558ccd))*UINT64_C(0x9E3779B97F4A7C15);
    return (uint32_t)(v>>(64-(32-TAG_SHIFT)))<<TAG_SHIFT;
}
/* CLAUDE 2026-12-24 (lane E1) E1c: THE PREFILTER RING (ROUND6.md lane E1 step 2; same output). The copy prefilter is
 * the context-hash prefilter of an LZP-like coder (C. Bloom, "LZP: a new data compression algorithm", DCC 1996): at
 * every position the slot of the 6 bytes before it (hash6(), with the multiplicative hashing of slot_of(): Knuth,
 * TAOCP vol. 3, section 6.4) and the tag of the 64 bytes at it (tag64()) are computed, then the slot is read and
 * written. Slot and tag are pure functions of the input bytes; only the dictionary is sequential. At four threads
 * P5 runs the prefilter's first step on its own thread during the trial, and on several panel files the trial ends
 * long before it (AppleGothic: trial 0.5 ms, prefilter 22 ms), so thread 0 waits (lanes/E1.md step 0: 157 ms over
 * the 30 files) while the other threads of the block's share are idle. Now helper threads (frame.c, encode(): up to
 * two, and thread 0 after its trial) compute slot | tag for chunks of PRE_CHUNK positions ahead of the prefilter
 * into a ring of PRE_CHUNKS chunks; reduce_step_ring() reads them instead of computing them (probes-e1/ring.c: that
 * loop is 29-47% faster on the panel). An entry is slot_of(hash6(x+p-6)) | tag64(x+p): the slot (< 2^17 = DICT) in
 * the low bits, the tag in bits 26-31, exactly the values the fast loop computes, so every slot read and write,
 * every candidate and every output byte is the same.
 * Protocol (C11 atomics; the consumer never waits):
 *  - a helper claims chunk k (next, fetch-add; each chunk is claimed once), waits until the ring slot k % PRE_CHUNKS
 *    is free (the chunk k - PRE_CHUNKS before it marked done, ready[s] == k - PRE_CHUNKS + 1, and the prefilter past
 *    it, cur > k - PRE_CHUNKS), fills it unless the prefilter is already past chunk k, and marks it done:
 *    ready[s] = k + 1 (release). Waits give up when stop is set;
 *  - the prefilter, on entering chunk k, publishes cur = k (release: it reads no lower chunk again), and uses the
 *    chunk only if ready[s] == k + 1 (acquire); otherwise it runs lane P's loop on that chunk as before, computing
 *    the values itself. So a slow or absent helper costs nothing but the chunk-end exits, and no thread count can
 *    change a value. A chunk marked done but skipped (the prefilter had passed it) is never read: cur only grows.
 *  - frame.c sets stop when the prefilter step has returned, then joins the helpers and frees the ring. */
/* CLAUDE 2026-12-25 (lane R6FIX): THE RING WITHOUT WASTED WORK (lanes/R6-verify-frames.md finding 2: at four threads
 * the helpers raised the encoder's instructions on copy-heavy inputs, period1M_48M +88%, pf_h_rand +33%, with the same
 * frames). Two causes, two changes; the values, the protocol above and every output byte stay as they were:
 *  - the helpers filled chunks the prefilter then hardly read: inside long copies (it jumps over them) and where copies
 *    cover most positions (it reads only the entries of its literals). Now the prefilter, on entering a chunk, says
 *    whether the stretch since it last did so was mostly copies (`lazy`: set when fewer than 1/8 of its positions
 *    were output as literals, cleared when more than 1/2 were);
 *    [CLAUDE 2026-12-25 (lane GT): precisely, the measure is OUTPUT BYTES, not literals (reduce_step_ring(): used - lu
 *    against i - li): lazy is set when the output grew by fewer bytes than 1/8 of the positions passed since the last
 *    chunk change, and cleared when it grew by more than 1/2 of them. Copy tokens count with the literals, so the
 *    measure is "how much of the stretch was not covered by copies", up to the tokens' bytes.]
 *    while lazy is set the helpers sleep and the prefilter computes the values itself, as without a ring; when it
 *    clears lazy it wakes them, and they mark the chunks it passed meanwhile done without filling them
 *    (ready = (k + 1) | PRE_SKIP, which the prefilter never takes for k + 1). And a helper fills chunk
 *    k only once the prefilter is less than PRE_AHEAD = 16 chunks behind it (was 32, the ring's size): at most 16
 *    chunks can be filled ahead of a jump;
 *  - a helper that had to wait spun on sched_yield() (a system call per turn, for as long as the prefilter worked on
 *    one chunk). Now it spins at most PRE_SPIN turns on the processor's spin-wait hint, then sleeps on a condition
 *    variable (POSIX threads; a timed wait of at most 1 ms, so a stop set without pre_ring_stop() is seen). The prefilter wakes the sleepers only when it reaches the chunk they wait for, which
 *    is set PRE_AHEAD / 2 chunks past the first one that would let them go on, so it wakes them at most once per 8
 *    chunks; a helper that marks a chunk wakes those that wait for the slot. No lost wake-up: a sleeper publishes its
 *    target and then the count of sleepers, and then tests its condition, all sequentially consistent, under the
 *    mutex; the prefilter stores cur, then reads the count and the target (Dekker's pattern), and broadcasts under the
 *    mutex. */
/* CLAUDE 2026-12-25 (lane GT): CORRECTION of "No lost wake-up" above (lanes/R6FIX-verify.md section 2, nit): it held for
 * the cur and lazy hand-offs, not for the SLOT hand-off. There a helper marked ready[s] with a RELEASE store and then
 * loaded slotwait; a sleeper adds to slotwait (sequentially consistent) and then loads ready[s]. A release store
 * followed by a load of another object is not a store-load (Dekker) pair in C11: the two may be reordered (x86-64
 * does; arm64 does not, its STLR is ordered before a later LDAR), so a helper could read slotwait == 0 while the
 * sleeper read the old ready[s], and the sleeper then slept until its 1 ms timed wait ended: time lost, never a value.
 * Now the mark is a sequentially consistent store (pre_ring_help()). With both the store of ready[s] and the load of
 * slotwait in the single total order S of sequentially consistent operations (C11 7.17.3, the "S" of section 29.3 of
 * C++11), either the store precedes the sleeper's increment in S, and the sleeper's later load of ready[s] sees the
 * mark, or the increment precedes the store, and the helper's later load of slotwait sees the sleeper and
 * broadcasts under the mutex, which the sleeper holds from its test until pthread_cond_timedwait() releases it. The
 * three hand-offs are now the same pattern (Dekker's mutual exclusion, E. W. Dijkstra, "Cooperating sequential
 * processes", 1965, where it is credited to T. J. Dekker): store your flag, then load the other's, both sequentially
 * consistent. The 1 ms timed wait stays as a backstop for a stop set without pre_ring_stop() (probes-e1/ringtest.c). */
#include <stdatomic.h>
#include <sched.h>
#include <pthread.h>
#include <time.h>
enum { PRE_CHUNK=4096, PRE_CHUNKS=32 };
enum { PRE_AHEAD=16, PRE_SPIN=128, PRE_PIECE=512 }; /* CLAUDE 2026-12-25 (lane R6FIX) */
#define PRE_SKIP 0x80000000u /* CLAUDE 2026-12-25 (lane R6FIX): ready[] bit: chunk done, not filled */
#ifdef P4J_RING_COUNT /* CLAUDE 2026-12-25 (lane R6FIX): probes-r6fix only: event counts of the ring */
static atomic_ulong pre_ring_count[8]; /* fills, skips, sleeps, broadcasts, -, -, lazy flips, spins ok */
#define PRE_COUNT(i) atomic_fetch_add_explicit(&pre_ring_count[i],1,memory_order_relaxed)
#else
#define PRE_COUNT(i) ((void)0)
#endif
typedef struct {
    const uint8_t *x;
    unsigned n,fast_end;                /* positions p with 6 <= p < fast_end have entries (the fast loop's range) */
    uint32_t *e;                        /* PRE_CHUNKS * PRE_CHUNK entries (frame.c, pre_ring_heap()) */
    atomic_uint next,cur;               /* next chunk to claim; the prefilter's current chunk */
    atomic_int stop;
    atomic_uint ready[PRE_CHUNKS];      /* k + 1 once chunk k is done with ring slot k % PRE_CHUNKS; 0 at the start */
    /* CLAUDE 2026-12-25 (lane R6FIX): lazy (see above); sleepers and the lowest cur one of them waits for (UINT_MAX:
     * none waits for the prefilter); their mutex and condition variable */
    atomic_uint lazy,sleepers,wake,slotwait; /* slotwait: sleepers whose slot's previous chunk is not yet marked */
    pthread_mutex_t mu;
    pthread_cond_t cv;
} PreRing;
static inline void pre_ring_init(PreRing *g,const uint8_t *x,unsigned n,uint32_t *e) {
    g->x=x; g->n=n; g->fast_end=n>=MIN_COPY?n-MIN_COPY+1:0; g->e=e;
    atomic_init(&g->next,0); atomic_init(&g->cur,0); atomic_init(&g->stop,0);
    for(int s=0;s<PRE_CHUNKS;s++) atomic_init(&g->ready[s],0);
    /* CLAUDE 2026-12-25 (lane R6FIX) */
    atomic_init(&g->lazy,0); atomic_init(&g->sleepers,0); atomic_init(&g->wake,UINT32_MAX); atomic_init(&g->slotwait,0);
    pthread_mutex_init(&g->mu,NULL); pthread_cond_init(&g->cv,NULL);
}
/* CLAUDE 2026-12-25 (lane R6FIX): after the helpers are joined */
static inline void pre_ring_free(PreRing *g) { pthread_mutex_destroy(&g->mu); pthread_cond_destroy(&g->cv); }
static inline void pre_ring_cpu_relax(void) {
#if defined(__aarch64__)
    __asm__ __volatile__("yield");
#elif defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#endif
}
static inline void pre_ring_broadcast(PreRing *g) {
    PRE_COUNT(3);
    pthread_mutex_lock(&g->mu);
    atomic_store(&g->wake,UINT32_MAX);
    pthread_cond_broadcast(&g->cv);
    pthread_mutex_unlock(&g->mu);
}
/* the prefilter: stop the helpers (wakes the sleepers) */
static inline void pre_ring_stop(PreRing *g) {
    atomic_store(&g->stop,1);
    pre_ring_broadcast(g);
}
/* the prefilter, having stored cur = k: wake the sleepers that wait for it */
static inline void pre_ring_kick(PreRing *g,unsigned k) {
    if(atomic_load(&g->sleepers) && k>=atomic_load(&g->wake)) pre_ring_broadcast(g);
}
/* a helper with chunk k: may its slot be written (the slot's previous chunk marked done) and is the prefilter less
 * than PRE_AHEAD chunks behind k (which implies that it is past the slot's previous chunk)? */
static inline int pre_ring_slot_free(PreRing *g,unsigned k) {
    return k<PRE_CHUNKS || (atomic_load(&g->ready[k%PRE_CHUNKS])&~PRE_SKIP)==k-PRE_CHUNKS+1;
}
static inline int pre_ring_near(PreRing *g,unsigned k) { return k<PRE_AHEAD || atomic_load(&g->cur)>k-PRE_AHEAD; }
/* may the helper go on with chunk k: slot free, near, and lazy not set (while it is set the helpers sleep and the
 * prefilter computes every value itself; when it clears them they catch up, marking the chunks passed meanwhile) */
static inline int pre_ring_go(PreRing *g,unsigned k) {
    return pre_ring_slot_free(g,k) && pre_ring_near(g,k) && !atomic_load(&g->lazy);
}
/* wait until chunk k may be written; 0 when stop was set */
static inline int pre_ring_wait(PreRing *g,unsigned k) {
    for(unsigned t=0;t<PRE_SPIN;t++) {
        if(atomic_load_explicit(&g->stop,memory_order_relaxed)) return 0;
        if(pre_ring_go(g,k)) { PRE_COUNT(7); return 1; }
        pre_ring_cpu_relax();
    }
    pthread_mutex_lock(&g->mu);
    for(;;) {
        if(!pre_ring_near(g,k) && !atomic_load(&g->lazy)) { /* wait for the prefilter: until cur >= k - PRE_AHEAD + 1 + PRE_AHEAD/2 */
            unsigned want=k-PRE_AHEAD+1+PRE_AHEAD/2,w=atomic_load(&g->wake);
            while(want<w && !atomic_compare_exchange_weak(&g->wake,&w,want)) {}
        }
        atomic_fetch_add(&g->sleepers,1); atomic_fetch_add(&g->slotwait,1);
        int sf=pre_ring_slot_free(g,k);
        if(sf) atomic_fetch_sub(&g->slotwait,1);
        int go=atomic_load(&g->stop) || (sf && pre_ring_near(g,k) && !atomic_load(&g->lazy));
        if(!go) { PRE_COUNT(2); /* at most 1 ms: a caller that sets stop without pre_ring_stop() (probes-e1/ringtest.c) is seen too */
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME,&ts);
            ts.tv_nsec+=1000000; if(ts.tv_nsec>=1000000000) { ts.tv_sec++; ts.tv_nsec-=1000000000; }
            pthread_cond_timedwait(&g->cv,&g->mu,&ts);
        }
        atomic_fetch_sub(&g->sleepers,1);
        if(!sf) atomic_fetch_sub(&g->slotwait,1);
        if(go) break;
    }
    pthread_mutex_unlock(&g->mu);
    return !atomic_load(&g->stop);
}
/* a helper: fill chunks until they run out or stop is set */
static inline void pre_ring_help(PreRing *g) {
    const uint8_t *x=g->x;
    for(;;) {
        unsigned k=atomic_fetch_add_explicit(&g->next,1,memory_order_relaxed);
        if((uint64_t)k*PRE_CHUNK>=g->fast_end) return;
        unsigned s=k%PRE_CHUNKS;
        /* CLAUDE 2026-12-25 (lane R6FIX): pre_ring_wait() (bounded spin, then sleep; PRE_AHEAD); was a sched_yield()
         * loop until the slot's previous chunk was done and the prefilter past it */
        if(!pre_ring_wait(g,k)) return;
        unsigned mark=PRE_SKIP;
        /* CLAUDE 2026-12-25 (lane R6FIX): only a chunk the prefilter has not entered (cur < k; was cur <= k), filled in
         * pieces of PRE_PIECE positions, given up (marked PRE_SKIP) as soon as the prefilter enters it: it then computes
         * the chunk's values itself and would not use the rest (lanes/R6FIX.md: on pf_h_rand most filled chunks were
         * entered before they were done) */
        if(k==0 || atomic_load_explicit(&g->cur,memory_order_relaxed)<k) {
            unsigned lo=k*PRE_CHUNK,hi=lo+PRE_CHUNK,off=lo;
            if(hi>g->fast_end) hi=g->fast_end;
            if(lo<6) lo=6;
            uint32_t *pb=g->e+(size_t)s*PRE_CHUNK;
            mark=0;
            if(lo<hi) {
                uint32_t a=hash6(x+lo-6);
                for(unsigned p=lo;p<hi;) {
                    unsigned pe=p+PRE_PIECE<hi?p+PRE_PIECE:hi;
                    for(;p<pe;p++) {
                        pb[p-off]=slot_of(a)|tag64(x+p);
                        a=roll6(a,x[p-6],x[p]);
                    }
                    if(p<hi && k && atomic_load_explicit(&g->cur,memory_order_relaxed)>=k) { mark=PRE_SKIP; break; }
                }
            }
            PRE_COUNT(mark?1:0);
        } else PRE_COUNT(1);
        /* CLAUDE 2026-12-25 (lane GT): sequentially consistent, so that this store and the load of slotwait below are a
         * Dekker pair with pre_ring_wait()'s increment of slotwait and its load of ready[s] (see the correction above
         * PRE_CHUNK); it still releases the entries to the prefilter's acquire load. Was memory_order_release. */
        atomic_store(&g->ready[s],(k+1)|mark);
        /* CLAUDE 2026-12-25 (lane R6FIX): a helper may sleep on this slot (the chunk k + PRE_CHUNKS) */
        if(atomic_load(&g->slotwait)) pre_ring_broadcast(g);
    }
}
/* CLAUDE 2026-12-24 (lane E1) E1c: reduce_step() is now reduce_step_ring() without a ring (ring = NULL: the code of
 * the ring is not compiled into that copy); the prefilter thread of P5 passes its ring. */
static inline __attribute__((always_inline)) int reduce_step_ring(ReduceAt *r,const uint8_t *x,unsigned n,uint8_t *z,
                                                                  uint32_t *dict,unsigned cap,unsigned pause,PreRing *ring);
static int reduce_step(ReduceAt *r,const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,unsigned cap,unsigned pause) {
    return reduce_step_ring(r,x,n,z,dict,cap,pause,NULL);
}
static inline __attribute__((always_inline)) int reduce_step_ring(ReduceAt *r,const uint8_t *x,unsigned n,uint8_t *z,
                                                                  uint32_t *dict,unsigned cap,unsigned pause,PreRing *ring) {
    unsigned rk=UINT32_MAX; /* CLAUDE 2026-12-24 (lane E1) E1c: the chunk last published as cur */
    unsigned li=r->i,lu=r->used,lazy=ring?atomic_load_explicit(&ring->lazy,memory_order_relaxed):0; /* CLAUDE 2026-12-25 (lane R6FIX) */
    unsigned i=r->i,used=r->used,check=r->check; /* CLAUDE 2026-12-18 (lane R4F): strict removed (P1, see ReduceAt) */
    uint32_t a=r->a;
    int valid=r->valid;
    /* CLAUDE 2026-12-18 (lane L): tagged slots (L1 below) when every position fits below bit TAG_SHIFT */
    int tags=n<=(1u<<TAG_SHIFT);
    uint32_t pmask=tags?(1u<<TAG_SHIFT)-1:UINT32_MAX;
    /* CLAUDE 2026-12-18 (lane P): bounds of the fast literal loop (P2 below): positions with n-i >= MIN_COPY, and an
     * output of at most lim bytes at the top of an iteration (then used <= cap and n-used >= 6, the two failure tests
     * of the loop, hold, and z[used+1] is inside z: every caller's z holds at least n bytes) */
    unsigned fast_end=n>=MIN_COPY?n-MIN_COPY+1:0,lim=n>6?(cap<n-6?cap:n-6):0;
    for(;i<n;) {
        if(n-used<6) return -1;
        if(used>cap) return -1; /* CLAUDE 2026-12-17 C7: the caller would reject this result */
        if(i>=check) { /* CLAUDE 2026-12-17 B3: the prefix test, once */
            /* CLAUDE 2026-12-18 (lane R4F): lane B's test again, as in round 3 (P1's 7/8 tests at check and 2*check
             * removed, see ReduceAt). Was (lane P):
             *     if(strict?(uint64_t)used*8>(uint64_t)i*7:(uint64_t)used*32>(uint64_t)i*31) return -1;
             *     if(strict) strict--;
             *     check=strict?2*check:UINT32_MAX; */
            if((uint64_t)used*32>(uint64_t)i*31) return -1;
            check=UINT32_MAX;
        }
        if(i>=pause) { /* CLAUDE 2026-12-17 (lane I): pause here; a resumed call starts this iteration again */
            r->i=i; r->used=used; r->check=check; r->a=a; r->valid=valid; /* CLAUDE 2026-12-18 (lane R4F): strict removed */
            return 0;
        }
        if(i>=6) {
            if(!valid) { a=hash6(x+i-6); valid=1; }
            /* CLAUDE 2026-12-18 (lane P): P2, THE FAST LITERAL LOOP (same output, fewer cycles). Every iteration of
             * this loop tests n-used, used against cap, check, pause, i >= 6, valid, the tags and the room for the tag
             * and for a copy; inside a stretch where none of them can change its answer they are replaced by two
             * tests: i < stop (the first position where check, pause or the end of the room acts) and used <= lim
             * (both failure tests pass). A literal is written without a branch (z[used+1] = 0 always; the output
             * grows by 2 only for the ESCAPE byte). Slot, tag, candidate test, copy and rolling hash are those of the
             * code below (with tag64()). After a copy, or at a bound, control returns to the top of the loop, which
             * runs its tests as before; the loop below handles every position the fast loop does not. */
            unsigned stop=fast_end<check?fast_end:check;
            if(stop>pause) stop=pause;
            /* CLAUDE 2026-12-24 (lane E1) E1c: with a ring, one chunk at a time: publish the chunk, and if a helper
             * has filled it, run the loop below with the slot and tag read from the ring (the same values); else
             * lane P's loop runs to the chunk's end as before. Positions, outputs and exits as in lane P's loop. */
            if(ring) {
                unsigned k=i/PRE_CHUNK,ce=(k+1)*PRE_CHUNK;
                /* CLAUDE 2026-12-25 (lane R6FIX): sequentially consistent (pre_ring_kick()'s pairing), the sleepers
                 * woken, and lazy set when fewer than 1/8 of the positions since the last chunk change were literals.
                 * Was: atomic_store_explicit(&ring->cur,k,memory_order_release); rk=k; */
                if(k!=rk) {
                    atomic_store(&ring->cur,k); rk=k;
                    pre_ring_kick(ring,k);
                    /* set below 1/8 literals, cleared above 1/2 (hysteresis: copy-heavy data alternates) */
                    unsigned lz=lazy?(uint64_t)(used-lu)*2<=(uint64_t)(i-li):(uint64_t)(used-lu)*8<(uint64_t)(i-li);
                    PRE_COUNT(k<PRE_CHUNKS || atomic_load_explicit(&ring->ready[k%PRE_CHUNKS],memory_order_relaxed)==k+1?4:5);
                    if(lz!=lazy) { /* cleared: wake the helpers (sequentially consistent: pre_ring_wait()'s pairing) */
                        atomic_store(&ring->lazy,lz); lazy=lz; PRE_COUNT(6);
                        if(!lz && atomic_load(&ring->sleepers)) pre_ring_broadcast(ring);
                    }
                    li=i; lu=used;
                }
                if(stop>ce) stop=ce;
                if(tags && i<stop && used<=lim &&
                   atomic_load_explicit(&ring->ready[k%PRE_CHUNKS],memory_order_acquire)==k+1) {
                    const uint32_t *pb=ring->e+(size_t)(k%PRE_CHUNKS)*PRE_CHUNK;
                    const unsigned off=k*PRE_CHUNK;
                    unsigned delta=used-i,end=stop-i<=lim-used?stop:i+(lim-used)+1;
                    int copied=0;
                    for(;;) {
                        uint32_t en=pb[i-off];
                        unsigned h=en&(DICT-1);
                        uint32_t e=dict[h],t=en&~pmask;
                        dict[h]=i|t;
                        unsigned back=e&pmask;
                        if(back && (e&~pmask)==t && ld64(x+back+MIN_COPY-8)==ld64(x+i+MIN_COPY-8) && x[back]==x[i]) {
                            unsigned len=match_len(x+back,x+i,n-i);
                            if(len>=MIN_COPY) {
                                used=i+delta;
                                z[used++]=ESCAPE;
                                unsigned v=len-MIN_COPY+1;
                                while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                                z[used++]=(uint8_t)v;
                                i+=len;
                                copied=1;
                                break;
                            }
                        }
                        uint8_t c=x[i];
                        z[i+delta]=c;
                        i++;
                        if(c==ESCAPE) {
                            z[i+delta]=0;
                            delta++;
                            unsigned u=i+delta;
                            end=u>lim?i:stop-i<=lim-u?stop:i+(lim-u)+1;
                        }
                        if(i>=end) break;
                    }
                    if(!copied) used=i+delta;
                    valid=0; /* the rolling hash was not kept here: the top of the loop recomputes it */
                    continue;
                }
            }
            if(tags && i<stop && used<=lim) {
                /* CLAUDE 2026-12-24 (lane W): W2, FEWER INSTRUCTIONS PER LITERAL in lane P's loop (same slots, tags,
                 * candidates, copies and output bytes; same exits). Lane P's loop kept `used` and tested i < stop and
                 * used <= lim after every byte, and wrote every literal as two stores and a compare-add (z[used] = c,
                 * z[used+1] = 0, used += 1 + (c == ESCAPE)). A plain literal adds 1 to both i and used, so between
                 * two ESCAPE bytes used = i + delta with delta fixed, and "used <= lim at the top of the next
                 * iteration" is "i < i0 + (lim - used0) + 1". So the loop now writes z[i + delta] = c, keeps one bound
                 * end = min(stop, i + (lim - used) + 1), and recomputes delta and end only after an ESCAPE byte (rare
                 * outside binary data; its second output byte 0 is written there). used = i + delta again on every
                 * exit. Bytes at and above z[used] are not part of the result (lane P's loop left a 0 there that the
                 * next byte overwrote); every caller reads z[0..used) only. Unsigned arithmetic: delta = used - i
                 * wraps, and i + delta = used exactly. Was the do { ... } while(i<stop && used<=lim) loop with
                 * z[used]=c; z[used+1]=0; used+=1u+(c==ESCAPE); in place of the literal part below. */
                unsigned delta=used-i,end=stop-i<=lim-used?stop:i+(lim-used)+1;
                int copied=0;
                for(;;) {
                    unsigned h=slot_of(a);
                    uint32_t e=dict[h],t=tag64(x+i);
                    dict[h]=i|t;
                    unsigned back=e&pmask;
                    if(back && (e&~pmask)==t && ld64(x+back+MIN_COPY-8)==ld64(x+i+MIN_COPY-8) && x[back]==x[i]) {
                        unsigned len=match_len(x+back,x+i,n-i);
                        if(len>=MIN_COPY) {
                            used=i+delta;
                            z[used++]=ESCAPE;
                            unsigned v=len-MIN_COPY+1;
                            while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                            z[used++]=(uint8_t)v;
                            i+=len;
                            valid=0;
                            copied=1;
                            break;
                        }
                    }
                    uint8_t c=x[i];
                    z[i+delta]=c;
                    a=roll6(a,x[i-6],c);
                    i++;
                    if(c==ESCAPE) { /* the escaped literal's 0; then used = i + delta and the bound again */
                        z[i+delta]=0;
                        delta++;
                        unsigned u=i+delta;
                        end=u>lim?i:stop-i<=lim-u?stop:i+(lim-u)+1;
                    }
                    if(i>=end) break;
                }
                if(!copied) used=i+delta;
                continue;
            }
            /* CLAUDE 2026-12-18 (lane L): L1 TAGGED SLOTS AND WORD COMPARES (same output, fewer cycles). Was:
             *     back=dict[h]; dict[h]=i;
             *     if(back && n-i>=MIN_COPY && x[back]==x[i]) { len=1; while(len<n-i && x[back+len]==x[i+len]) len++;
             * The encoder's profile (lanes/L.md) put this prefilter at 13-20 cycles per byte on the files where it
             * runs through (owid_co2.db, the fastq, AppleGothic, users_noindex, the logs): nearly every slot holds
             * a candidate, and testing it read x[back], a random access into the block (a cache miss on blocks
             * larger than the caches), then compared byte by byte up to the first mismatch, usually after a few
             * bytes of a shorter repeat that can never reach MIN_COPY = 64. Now:
             *  - each slot also keeps a 6-bit tag of the 8 bytes AT the stored position (x[i..i+7]) in its bits
             *    26-31 (TAG_SHIFT; positions are below 2^26 = 64 MiB, the largest block; for a longer input tags
             *    are off and slots hold plain positions). A candidate whose tag differs from the tag of x[i..i+7]
             *    differs from x[i] within 8 bytes, so its len would be below 8 < MIN_COPY: rejected without
             *    touching x[back]. The tag is a pure function of the bytes, so equal bytes always give equal tags.
             *  - a candidate with an equal tag is first checked at bytes 56..63 (both inside the block: n-i >=
             *    MIN_COPY and back < i), then len is found 8 bytes at a time (xor, count trailing zero bits).
             * len, and so every decision and output byte, is exactly the old one. The decoder (expand() below)
             * keeps its own table of plain positions and is unchanged: the encoder's back is the position part of
             * the slot, the same value the decoder's slot holds. A slot written near the end of the block (fewer
             * than 8 bytes left) gets tag 0; it can never be a candidate (a candidate needs n - i' >= MIN_COPY
             * with back < i', so n - back > MIN_COPY). The equivalence test (equiv_test.c) compares reduce() with
             * Codex's phase4b/copy.h on every input. */
            /* CLAUDE 2026-12-18 (lane P): the tag is now tag64() (x[i..i+7] and x[i+56..i+63]), so a slot gets tag 0
             * when fewer than MIN_COPY bytes are left (was: fewer than 8); by the argument above such a slot can never
             * be a candidate either. This code now runs only where the fast loop above does not: the last 63
             * positions, at check and pause, and blocks above 64 MiB (no tags). Was: t = tags && n-i >= 8 ?
             * tag8(x+i) : 0. */
            unsigned h=slot_of(a);
            uint32_t e=dict[h],t=tags && n-i>=MIN_COPY?tag64(x+i):0;
            dict[h]=i|t;
            unsigned back=e&pmask;
            if(back && n-i>=MIN_COPY && (e&~pmask)==t && ld64(x+back+MIN_COPY-8)==ld64(x+i+MIN_COPY-8) &&
               x[back]==x[i]) {
                unsigned len=match_len(x+back,x+i,n-i);
                if(len>=MIN_COPY) {
                    z[used++]=ESCAPE;
                    unsigned v=len-MIN_COPY+1;
                    while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                    z[used++]=(uint8_t)v;
                    i+=len;
                    valid=0; /* CLAUDE 2026-12-17 C6: the window jumped */
                    continue;
                }
            }
        }
        z[used++]=x[i];
        if(x[i]==ESCAPE) z[used++]=0;
        if(valid) a=roll6(a,x[i-6],x[i]); /* CLAUDE 2026-12-17 C6: now hash6(x+i-5), the next window */
        i++;
    }
    r->i=i; r->used=used; r->check=check; r->a=a; r->valid=valid; /* CLAUDE 2026-12-18 (lane R4F): strict removed */
    return 1;
}
/* CLAUDE 2026-12-17 (lane I): the uninterrupted run (lane B's reduce_until(), now a wrapper of reduce_step()) */
static unsigned reduce_until(const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,unsigned cap,unsigned check) {
    ReduceAt r={.check=check};
    return reduce_step(&r,x,n,z,dict,cap,UINT32_MAX)==1?r.used:0;
}
/* CLAUDE 2026-12-17 B3: Codex's reduce() (with C6 and C7) is reduce_until() without the prefix test. */
static unsigned reduce(const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,unsigned cap) {
    return reduce_until(x,n,z,dict,cap,UINT32_MAX);
}
/* CLAUDE 2026-12-24 (lane W): expand() is now a wrapper that charges the decoder's copy stage to the profiler's
 * PS_EXPAND (prof.h; no code at all unless built with -DP4J_PROF). expand_body() is the decoder itself. */
#include "prof.h"
static int expand_body(const uint8_t *z,unsigned m,uint8_t *x,unsigned n,uint32_t *dict);
static int expand(const uint8_t *z,unsigned m,uint8_t *x,unsigned n,uint32_t *dict) {
    P4J_PROF_IN(PS_EXPAND);
    int r=expand_body(z,m,x,n,dict);
    P4J_PROF_OUT();
    return r;
}
/* CLAUDE 2026-12-24 (lane W): W1, THE DECODER'S COPY AND LITERAL LOOPS (same verdicts in the same order, same bytes;
 * equiv_test part 3 compares expand() with Codex's phase4b/copy.h on every input and on damaged streams, and
 * probes-w/expcheck.c on copies of every distance 1..80 and lengths 64..300).
 *  1. Copies (copy_back() below). Codex's loop copied one byte at a time, x[i++] = x[back++]. At a distance d = i -
 *     back below 8 every byte is read from a byte stored d steps earlier (a store-to-load forwarding wait, several
 *     cycles per byte at d = 1, which is how the encoder codes a run of one byte value: the slot of six equal bytes
 *     holds the previous position); at any distance it costs about a cycle per byte. copy_back() writes the same
 *     bytes 16 at a time.
 *  2. Literals. A run of plain literals (bytes other than ESCAPE) now goes through a loop of its own: per byte only
 *     the slot store dict[slot] = i, the output byte and the rolling hash. The slot's old value (the copy source) is
 *     loaded only for an ESCAPE token, the only place it is used; the tests at the top of the main loop (i < n, i
 *     >= 6, valid, at < m) are replaced by one count, run = min(m - at, n - i), checked against the same two bounds
 *     afterwards in Codex's order (at == m ends the loop, then i >= n refuses).
 * Was: the main loop below handled every token, with back = dict[h] loaded at every position i >= 6. */
static inline void copy_back(uint8_t *dst,unsigned d,unsigned L) {
    /* dst[k] = dst[k-d] for k = 0 .. L-1 in increasing order (Codex's byte loop), d >= 1, L >= MIN_COPY = 64. The
     * result is periodic: dst[j] = dst[j-d] for every j in [0, L), hence dst[j] = dst[j-D] for every multiple D of d
     * once j - D + d >= 0. Choose D = d when d >= 16, else the smallest multiple of d that is at least 16 (16..30),
     * and s = D - d (0..15). Bytes 0 .. s-1 are written one at a time from the d source bytes before dst (their
     * values, dst[k] = dst[(k mod d) - d], need no byte written by this copy). From k = s on, 16-byte chunks: chunk
     * k reads dst[k-D .. k-D+16), which lies below dst+k (D >= 16, so the two ranges never overlap and memcpy is
     * defined) and at or above dst-d (k >= s), all final already; the value is right because k >= s. The last chunk
     * ends exactly at L (it may rewrite bytes with the same values), so nothing is written past dst+L and nothing is
     * read before dst-d. The scalar build (-DP4J_SCALAR) keeps Codex's byte loop, so both forms are tested.
     * CLAUDE 2026-12-24 (lane RF): PROVENANCE (R5-verify-review nit 5). This construction is lane W's own: it follows
     * from the periodicity argument above and was written for this file; no published source and no library code was
     * used (lanes/W.md: nothing on the provenance list was opened), and no published source is claimed for it.
     * Why it is correct, in short: Codex's loop defines dst[k] = dst[k-d] for k = 0..L-1, so the output repeats with
     * period d and therefore with any multiple D of d; with D >= 16 a 16-byte chunk at k reads only bytes at or below
     * dst+k-D+15 < dst+k, which are final when the chunks go in increasing k, and its first s = D - d bytes, written
     * singly, read only the d bytes before dst. R5-verify-review's copydiff.c compared it with Codex's loop on
     * distances 1..40 and far (1,273,123 cases, 0 differences). */
#ifdef P4J_SCALAR
    const uint8_t *src=dst-d;
    for(unsigned k=0;k<L;k++) dst[k]=src[k]; /* the byte loop */
#else
    unsigned D=d,k=0;
    if(d<16) {
        const uint8_t *src=dst-d;
        D=d*((15+d)/d);
        for(unsigned j=0;k<D-d;k++) { dst[k]=src[j]; j=j+1==d?0:j+1; }
    }
    for(;k+16<=L;k+=16) memcpy(dst+k,dst+k-D,16);
    if(k<L) memcpy(dst+L-16,dst+L-16-D,16);
#endif
}
static int expand_body(const uint8_t *z,unsigned m,uint8_t *x,unsigned n,uint32_t *dict) {
    unsigned i=0;
    uint32_t a=0;
    int valid=0; /* CLAUDE 2026-12-17 C6: a == hash6(x+i-6) whenever valid */
    for(unsigned at=0;at<m;) {
        if(i>=n) return -1;
        unsigned back=0;
        if(i>=6) {
            if(!valid) { a=hash6(x+i-6); valid=1; }
            /* CLAUDE 2026-12-24 (lane W): W1 item 2, the literal loop (see above). Each pass is one iteration of
             * Codex's loop for a plain literal: slot of the hash, slot = i, x[i] = c, rolling hash, i++, at++. */
            unsigned run=m-at<n-i?m-at:n-i,k=0;
            while(k<run) {
                unsigned c=z[at+k];
                if(c==ESCAPE) break;
                dict[slot_of(a)]=i+k;
                x[i+k]=(uint8_t)c;
                a=roll6(a,x[i+k-6],(uint8_t)c);
                k++;
            }
            i+=k; at+=k;
            if(at==m) break;     /* Codex's loop ends here: the result is i == n ? 0 : -1 below */
            if(i>=n) return -1;  /* Codex's test at the top of the next iteration */
            /* z[at] is ESCAPE: the token goes on as in Codex's loop */
            unsigned h=slot_of(a);
            back=dict[h];
            dict[h]=i;
        }
        unsigned c=z[at++];
        if(c!=ESCAPE) {
            x[i]=(uint8_t)c;
            if(valid) a=roll6(a,x[i-6],x[i]); /* CLAUDE 2026-12-17 C6 */
            i++;
            continue;
        }
        if(at==m) return -1;
        if(!z[at]) {
            at++;
            x[i]=ESCAPE;
            if(valid) a=roll6(a,x[i-6],x[i]); /* CLAUDE 2026-12-17 C6 */
            i++;
            continue;
        }
        if(!back || back>=i) return -1;
        unsigned v=0,shift=0,last;
        do {
            if(at==m || shift>21) return -1;
            last=z[at++];
            v|=(last&127)<<shift;
            shift+=7;
        } while(last&128);
        if(!last || v+MIN_COPY-1>n-i) return -1;
        /* CLAUDE 2026-12-24 (lane W): W1 item 1, copy_back(). Was: for(j < v+MIN_COPY-1) x[i++] = x[back++]; */
        copy_back(x+i,i-back,v+MIN_COPY-1);
        i+=v+MIN_COPY-1;
        valid=0; /* CLAUDE 2026-12-17 C6: the window jumped */
    }
    return i==n?0:-1;
}
#endif

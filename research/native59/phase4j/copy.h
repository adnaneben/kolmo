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
/* CLAUDE 2026-12-18 (lane P): ReduceAt has one more field, `strict` (0 in every caller of lanes B to L, which keeps
 * their behaviour): the number of STRICT PREFIX TESTS (P1) still to come. With strict = 2 (encode_column_j(), every
 * P4J block of at least 256 KiB under the trial) the prefix test at `check` (n/8) compares with 7/8 instead of B3's
 * 31/32, and a second test with 7/8 follows at 2*check (n/4). Why: the panel's blocks fall into two clear groups
 * (probes-p/traj.c, prefilter output/input at n/16 steps on all 30 files, lanes/P.md): every block whose copy is
 * finally taken had shrunk to at most 0.783 at n/8 and at n/4 (genomics 0.779/0.783, fastq 0.769/0.706, owid_co2.db
 * 0.716/0.724, loghub_all 0.587/0.720, akiyo 0.580, feather 0.392, xml-1m and loghub-1m below 0.65), while the
 * two blocks that ran the prefilter to the 7/8 cap and then gave up were at 0.946/0.971 (users_noindex_16k.db) and
 * 0.864/0.927 (AppleGothic.ttf) - about 90% of the prefilter wasted on each (users_noindex: 7.9 cycles per input
 * byte of its 118). 7/8 is the acceptance test itself (z+4 <= n*7/8): a block whose first quarter has not reached
 * it needs the rest to shrink more than the whole has to. On the panel this test changes no decision and no byte;
 * elsewhere it can drop a copy that only starts paying after the first quarter (the decoder reads either). */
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
static int reduce_step(ReduceAt *r,const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,unsigned cap,unsigned pause) {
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
            if(tags && i<stop && used<=lim) {
                do {
                    unsigned h=slot_of(a);
                    uint32_t e=dict[h],t=tag64(x+i);
                    dict[h]=i|t;
                    unsigned back=e&pmask;
                    if(back && (e&~pmask)==t && ld64(x+back+MIN_COPY-8)==ld64(x+i+MIN_COPY-8) && x[back]==x[i]) {
                        unsigned len=match_len(x+back,x+i,n-i);
                        if(len>=MIN_COPY) {
                            z[used++]=ESCAPE;
                            unsigned v=len-MIN_COPY+1;
                            while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                            z[used++]=(uint8_t)v;
                            i+=len;
                            valid=0;
                            break;
                        }
                    }
                    uint8_t c=x[i];
                    z[used]=c; z[used+1]=0;
                    used+=1u+(c==ESCAPE);
                    a=roll6(a,x[i-6],c);
                    i++;
                } while(i<stop && used<=lim);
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
static int expand(const uint8_t *z,unsigned m,uint8_t *x,unsigned n,uint32_t *dict) {
    unsigned i=0;
    uint32_t a=0;
    int valid=0; /* CLAUDE 2026-12-17 C6: a == hash6(x+i-6) whenever valid */
    for(unsigned at=0;at<m;) {
        if(i>=n) return -1;
        unsigned back=0;
        if(i>=6) {
            if(!valid) { a=hash6(x+i-6); valid=1; }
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
        for(unsigned j=0;j<v+MIN_COPY-1;j++) x[i++]=x[back++];
        valid=0; /* CLAUDE 2026-12-17 C6: the window jumped */
    }
    return i==n?0:-1;
}
#endif

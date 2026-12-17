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
static inline uint32_t roll6(uint32_t a,uint8_t out,uint8_t in) {
    return (a-(uint32_t)out*UINT32_C(39135393))*33u+in;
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
static unsigned reduce_until(const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,unsigned cap,unsigned check) {
    unsigned used=0;
    uint32_t a=0;
    int valid=0; /* CLAUDE 2026-12-17 C6: a == hash6(x+i-6) whenever valid */
    for(unsigned i=0;i<n;) {
        if(n-used<6) return 0;
        if(used>cap) return 0; /* CLAUDE 2026-12-17 C7: the caller would reject this result */
        if(i>=check) { /* CLAUDE 2026-12-17 B3: the prefix test, once */
            if((uint64_t)used*32>(uint64_t)i*31) return 0;
            check=UINT32_MAX;
        }
        if(i>=6) {
            if(!valid) { a=hash6(x+i-6); valid=1; }
            unsigned h=slot_of(a),back=dict[h];
            dict[h]=i;
            if(back && n-i>=MIN_COPY && x[back]==x[i]) {
                unsigned len=1;
                while(len<n-i && x[back+len]==x[i+len]) len++;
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
    return used;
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

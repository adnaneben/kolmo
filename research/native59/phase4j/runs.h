/* CLAUDE 2026-12-17: derived from research/native59/phase4b/runs.h at commit e998066d (Codex, Phase 4B, P4B1),
 * through Claude's probe phase4j/probes-p4b/runs_fast.h (an untracked experiment of the stopped p4b lane in
 * worktree wf_e0e10f65-484-3, sha256 29f76e7300059ac615d056dee9c6737f94e407470657e5e3b16d7581eeac39bd; not in
 * the repository). This is the run coder of phase4j. THE MODEL AND THE BYTES ARE CODEX'S: same binary events in
 * the same order, same 12-bit probabilities and adaptation rate, same 32-bit interval arithmetic, same
 * termination and the same failure verdicts (phase4j/equiv_test.c compares every output byte and every verdict
 * with phase4b/runs.h, and decodes each stream with the other implementation). The entry point is renamed
 * runs_fast() so that a test can include both headers; phase4j/frame.c calls runs_fast() where Codex's frame
 * called runs().
 *
 * Codex's original header follows. */
/* SPDX-License-Identifier: Apache-2.0
 * Per-block order of distinct run heads plus positive run lengths.
 * Explicit 32-bit integer interval. No shared adaptive state. */
/* CLAUDE 2026-12-17: why this file differs from phase4b/runs.h. A stage probe measured about 60 instructions
 * per coded binary event, of which the interval arithmetic is a minority; on binary data the linear
 * move-to-front search took 12 to 19 steps per input byte (understand/p4b.md 3.3, 3.4). Only the work around
 * the events is changed:
 *
 *  R1  Encoder and decoder are two functions. Codex's single event() tests a->src twice per event to pick the
 *      direction and keeps the interval in a struct both directions share; here each direction has its own
 *      small state struct that the compiler keeps in registers.
 *  R2  The decoder writes short runs (length 1 is 68-90% of all runs) with one 16-byte store when 16 bytes of
 *      room remain, instead of calling memset per run. The store stays inside out[0..n); later runs
 *      overwrite its tail.
 *  R3  Move-to-front: the encoder finds the rank with a 16-byte vector compare instead of a byte loop, and
 *      both directions shift the queue with one vector blend when the rank is below 16 instead of memmove.
 *  R4  The two small classifiers (length class, rank category) come from a leading-zero count instead of
 *      7 + 3 comparisons.
 *  R5  The encoder measures a run eight bytes at a time once it is longer than four bytes.
 *
 * CLAUDE 2026-12-17: vector paths. The probe had NEON only. This file adds SSE2 versions of R2 and R3 (SSE2 is
 * part of every x86-64 CPU), and a portable scalar path for every other target. Compile with -DP4J_SCALAR to
 * force the scalar path anywhere; the bytes are the same on every path (equiv_test.c is run on the NEON, SSE2
 * (x86-64 under Rosetta) and scalar builds, and whole frames are compared with cmp, see CHANGES.md). R5 reads
 * eight bytes as one integer and finds the first differing byte with ctz on little-endian targets and clz on
 * big-endian ones, so it is exact on both. Everything that decides a byte is integer arithmetic. */
#ifndef KOLMO_P4J_RUNS_H
#define KOLMO_P4J_RUNS_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* CLAUDE 2026-12-17: one switch picks the path; P4J_SCALAR wins over any vector unit. */
#if !defined(P4J_SCALAR) && defined(__ARM_NEON)
#define RF_NEON 1
#include <arm_neon.h>
#elif !defined(P4J_SCALAR) && defined(__SSE2__)
#define RF_SSE2 1
#include <emmintrin.h>
#endif

#define RF_INLINE static inline __attribute__((always_inline))
/* CLAUDE 2026-12-17 (lane C): longest run one length event can carry (rf_put_number with top=22). */
#define RF_RUN_MAX ((1u<<23)-1)
/* CLAUDE 2026-12-17 (lane F): THE LONG-RUN ESCAPE. Lane C coded a run longer than RF_RUN_MAX as RF_RUN_MAX bytes
 * followed by a "continuation" with move-to-front rank 0. That cannot work: rf_put_number() codes a positive
 * integer, and x = 0 is written with the same bits as x = 1 (the first stop bit is 0, there is no tail), so the
 * decoder read rank 1 and went on with a different byte. Every P4J1/P4J2 frame with such a run was written
 * (exit 0) and refused by every decoder (lanes/E-verify.md, finding 1). Ranks 1..255 and lengths 1..RF_RUN_MAX
 * use the whole code space, so a continuation needs a mark that the old streams do not have. Two modes:
 *
 *  - plain (runs_fast(), runs_fast_encode/decode: Codex's P4B1, and P4J frames of versions 1 and 2): exactly the
 *    old coder. A length RF_RUN_MAX is just a run of RF_RUN_MAX bytes. The encoder now refuses a run longer than
 *    RF_RUN_MAX (returns 0, "does not fit", so the caller falls back as for any stream that does not fit)
 *    instead of writing a stream nobody can decode. P4B1 blocks (at most 4 MiB) never reach it, so their bytes
 *    are unchanged.
 *  - escape (runs_j_encode/decode: P4J frames of versions 3 and 4, FORMAT.md "Long runs"): a run of
 *    L >= RF_RUN_MAX bytes is coded as the length RF_RUN_MAX in its usual context, then E = L - RF_RUN_MAX + 1
 *    (1 <= E <= 2^32 - RF_RUN_MAX) with rf_put_wide() below: one stop bit per bit length up to 32 bits, then the
 *    bits below the leading 1, in a model of its own (RfWide) that starts at p = 1/2 at the first escape of the
 *    stream. The decoder reads L = RF_RUN_MAX - 1 + E (64-bit, checked against the bytes left). A run shorter
 *    than RF_RUN_MAX is coded exactly as in plain mode, so a stream without such a run has the same bytes in both
 *    modes. The contexts after the run (previous[], rankctx) use the full L, as for every run.
 * The frame (frame.c) codes every P4J block in escape mode and writes version 3 (P4J1 layout) or 4 (P4J2 layout)
 * when at least one stream of the frame used the escape, version 1 or 2 otherwise; the decoder reads versions 1
 * and 2 in plain mode, so every frame that lanes C and E could write and decode keeps its bytes and meaning. */
typedef struct { uint16_t stop[31],tail[31]; } RfWide;

/* Same layout as runs.h (Positive, Models), renamed so that both headers can be included by a checker. */
typedef struct { uint16_t stop[23],tail[6][22]; } RfPositive;
typedef struct { RfPositive rank[16],run[32]; } RfModels;
/* CLAUDE 2026-12-17 R1: one state per direction. */
typedef struct { uint32_t lo,hi; unsigned at,limit; uint8_t *dst; int failed; } RfEnc;
typedef struct { uint32_t lo,hi,code; unsigned at,limit; const uint8_t *src; int failed; } RfDec;

static void rf_init(RfModels *m) {
    for(unsigned i=0;i<16+32;i++) {
        RfPositive *p=i<16?&m->rank[i]:&m->run[i-16];
        for(int j=0;j<23;j++) p->stop[j]=2048;
        for(int j=0;j<6;j++) for(int k=0;k<22;k++) p->tail[j][k]=2048;
    }
}
/* CLAUDE 2026-12-17 R1: Codex's event() with a->src==NULL (encoder half). Same cut, same update, same
 * renormalisation, same failure rule (keep going after the output is full; the caller tests failed). */
RF_INLINE void rf_put(RfEnc *a,uint16_t *p,int bit) {
    uint32_t pr=*p,cut=a->lo+(uint32_t)(((uint64_t)(a->hi-a->lo)*pr)>>12);
    if(bit) {
        a->lo=cut+1;
        *p=(uint16_t)(pr-(pr>>5));
    } else {
        a->hi=cut;
        *p=(uint16_t)(pr+((4096-pr)>>5));
    }
    while((a->lo>>24)==(a->hi>>24)) {
        if(a->at==a->limit) { a->failed=1; break; }
        a->dst[a->at++]=(uint8_t)(a->lo>>24);
        a->lo<<=8; a->hi=(a->hi<<8)|255u;
    }
}
/* CLAUDE 2026-12-17 R1: Codex's event() with a->src set (decoder half). */
RF_INLINE int rf_get(RfDec *a,uint16_t *p) {
    uint32_t pr=*p,cut=a->lo+(uint32_t)(((uint64_t)(a->hi-a->lo)*pr)>>12);
    int bit=a->code>cut;
    if(bit) {
        a->lo=cut+1;
        *p=(uint16_t)(pr-(pr>>5));
    } else {
        a->hi=cut;
        *p=(uint16_t)(pr+((4096-pr)>>5));
    }
    while((a->lo>>24)==(a->hi>>24)) {
        if(a->at==a->limit) { a->failed=1; break; }
        a->code=(a->code<<8)|a->src[a->at++];
        a->lo<<=8; a->hi=(a->hi<<8)|255u;
    }
    return bit;
}
/* A positive integer in [1,2^(top+1)-1]. Code its bit length, then
 * suffix digits with a bounded model shared across large exponents. */
RF_INLINE void rf_put_number(RfEnc *a,RfPositive *model,unsigned x,unsigned top) {
    unsigned k=0;
    while(k<top) {
        int more=(x>>(k+1))!=0;
        rf_put(a,model->stop+k,more);
        if(!more) break;
        k++;
    }
    uint16_t *p=model->tail[k<5?k:5];
    while(k) {
        k--;
        rf_put(a,p+k,(x>>k)&1);
    }
}
RF_INLINE unsigned rf_get_number(RfDec *a,RfPositive *model,unsigned top) {
    unsigned k=0;
    while(k<top && rf_get(a,model->stop+k)) k++;
    uint16_t *p=model->tail[k<5?k:5];
    unsigned v=1;
    while(k) {
        k--;
        v=2*v+(unsigned)rf_get(a,p+k);
    }
    return v;
}
/* CLAUDE 2026-12-17 (lane F): the escape's number, x in [1, 2^32-1]: stop bits stop[0..30] ("is x >= 2^(k+1)?",
 * none after the 31st), then the k bits below the leading 1, most significant first, in tail[k-1..0]. The
 * largest shift is x>>31 (k = 30), so nothing shifts by 32. */
static inline void rf_wide_init(RfWide *w) {
    for(int j=0;j<31;j++) w->stop[j]=w->tail[j]=2048;
}
static inline void rf_put_wide(RfEnc *a,RfWide *w,uint32_t x) {
    unsigned k=0;
    while(k<31) {
        int more=(x>>(k+1))!=0;
        rf_put(a,w->stop+k,more);
        if(!more) break;
        k++;
    }
    while(k) {
        k--;
        rf_put(a,w->tail+k,(int)((x>>k)&1));
    }
}
static inline uint32_t rf_get_wide(RfDec *a,RfWide *w) {
    unsigned k=0;
    while(k<31 && rf_get(a,w->stop+k)) k++;
    uint32_t v=1;
    while(k) {
        k--;
        v=2*v+(uint32_t)rf_get(a,w->tail+k);
    }
    return v;
}
/* CLAUDE 2026-12-17 R3: rank of c in the queue. c is always present (q is a permutation of 0..255), so the
 * vector loops stop at or before the last 16-byte group and never read past q[255]. */
RF_INLINE unsigned rf_find(const uint8_t *q,uint8_t c) {
#if defined(RF_NEON)
    uint8x16_t key=vdupq_n_u8(c);
    for(unsigned i=0;;i+=16) {
        uint8x16_t eq=vceqq_u8(vld1q_u8(q+i),key);
        /* 4 bits per byte lane, lowest lane in the lowest bits */
        uint64_t mask=vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(eq),4)),0);
        if(mask) return i+((unsigned)__builtin_ctzll(mask)>>2);
    }
#elif defined(RF_SSE2)
    /* CLAUDE 2026-12-17: SSE2 twin of the NEON loop; movemask gives one bit per byte lane. */
    __m128i key=_mm_set1_epi8((char)c);
    for(unsigned i=0;;i+=16) {
        unsigned mask=(unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(_mm_loadu_si128((const __m128i *)(q+i)),key));
        if(mask) return i+(unsigned)__builtin_ctz(mask);
    }
#else
    unsigned r=0;
    while(q[r]!=c) r++;
    return r;
#endif
}
/* CLAUDE 2026-12-17 R3: q[1..r]=q[0..r-1], q[0]=c (Codex: memmove(q+1,q,r); q[0]=c). */
RF_INLINE void rf_front(uint8_t *q,unsigned r,uint8_t c) {
#if defined(RF_NEON)
    if(r<16) {
        static const uint8_t iota[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
        uint8x16_t v=vld1q_u8(q);
        uint8x16_t moved=vextq_u8(vdupq_n_u8(c),v,15);                  /* c, v0 .. v14 */
        uint8x16_t take=vcleq_u8(vld1q_u8(iota),vdupq_n_u8((uint8_t)r)); /* lanes 0..r */
        vst1q_u8(q,vbslq_u8(take,moved,v));
        return;
    }
#elif defined(RF_SSE2)
    /* CLAUDE 2026-12-17: SSE2 twin. Byte shift by one lane gives v0..v14 in lanes 1..15, c goes into lane 0;
     * lanes 0..r take the shifted vector (signed compare is exact: lane index and r+1 are at most 16). */
    if(r<16) {
        __m128i v=_mm_loadu_si128((const __m128i *)q);
        __m128i moved=_mm_or_si128(_mm_slli_si128(v,1),_mm_cvtsi32_si128((int)c));
        __m128i take=_mm_cmplt_epi8(_mm_setr_epi8(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15),_mm_set1_epi8((char)(r+1)));
        _mm_storeu_si128((__m128i *)q,_mm_or_si128(_mm_and_si128(take,moved),_mm_andnot_si128(take,v)));
        return;
    }
#endif
    memmove(q+1,q,r);
    q[0]=c;
}
/* CLAUDE 2026-12-17 R4: (len>1)+(len>2)+(len>4)+(len>8)+(len>16)+(len>32)+(len>64) = min(7, bit length
 * of len-1) for len >= 2, 0 for len 1. */
RF_INLINE unsigned rf_length_class(unsigned len) {
    if(len<2) return 0;
    unsigned bits=32u-(unsigned)__builtin_clz(len-1);
    return bits<7?bits:7;
}
/* CLAUDE 2026-12-17 R4: (r>1)+(r>3)+(r>15) for r in 0..255. */
RF_INLINE unsigned rf_category(unsigned r) {
    return (r>1)+(r>3)+(r>15);
}
/* CLAUDE 2026-12-17 R5: index of the first nonzero byte of w in memory order (w != 0). */
RF_INLINE unsigned rf_first_byte(uint64_t w) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__
    return (unsigned)__builtin_clzll(w)>>3;
#else
    return (unsigned)__builtin_ctzll(w)>>3;
#endif
}
/* Encoder: x holds n bytes, dst receives at most limit bytes. Returns the encoded length or 0. Same contract
 * as Codex's runs(x,NULL,n,dst,NULL,limit). */
/* CLAUDE 2026-12-17 (lane F): one body for both modes (see "THE LONG-RUN ESCAPE" above); `wide` is a constant in
 * each caller below, so each mode is compiled on its own. *escapes (wide mode) receives the number of escapes
 * written. Was: runs_fast_encode() with lane C's rank-0 split. */
RF_INLINE int rf_encode(const uint8_t *x,unsigned n,uint8_t *dst,unsigned limit,int wide,unsigned *escapes) {
    if(!n || limit<5) return 0;
    RfWide w;
    unsigned esc=0;
    RfModels m;
    rf_init(&m);
    RfEnc a={.hi=UINT32_MAX,.at=1,.limit=limit,.dst=dst};
    uint8_t q[256];
    for(int i=0;i<256;i++) q[i]=(uint8_t)i;
    dst[0]=x[0];
    unsigned rankctx=0;
    uint8_t previous[256]={0};
    for(unsigned at=0;at<n;) {
        uint8_t c=x[at];
        /* At at==0 the queue is the identity, so the rank of x[0] is x[0], as Codex's r=x[0]. */
        unsigned r=rf_find(q,c);
        if(at) rf_put_number(&a,m.rank+rankctx,r,7);
        if(a.failed) return 0;
        rf_front(q,r,c);
        unsigned cat=rf_category(r);
        unsigned ctx=cat*8+previous[c];
        unsigned len=1,room=n-at;
        while(len<room && len<4 && x[at+len]==c) len++;
        if(len==4) {
            /* CLAUDE 2026-12-17 R5: eight bytes per step for the rest of a long run. */
            uint64_t all=UINT64_C(0x0101010101010101)*c;
            while(len+8<=room) {
                uint64_t w;
                memcpy(&w,x+at+len,8);
                w^=all;
                if(w) { len+=rf_first_byte(w); goto measured; }
                len+=8;
            }
            while(len<room && x[at+len]==c) len++;
        }
measured:
        /* CLAUDE 2026-12-17 (lane C): the run length is coded as a number with top=22, i.e. at most 2^23-1 =
         * 8,388,607. Codex's blocks were at most 4 MiB, so no run could be longer; lane C's P4J1 frame has
         * column blocks up to 32 MiB (and DIRECT_RUN blocks up to 32 MiB), where a run of one byte can be
         * longer (a 32 MiB block of zeros). */
        /* CLAUDE 2026-12-17 (lane F): lane C capped len at RF_RUN_MAX here and coded the rest as a new run with
         * rank 0, which the number coder cannot express (see "THE LONG-RUN ESCAPE" above). Now: plain mode
         * refuses a longer run (0 = does not fit; unreachable in P4B1's 4 MiB blocks); escape mode writes
         * RF_RUN_MAX, then E = len - RF_RUN_MAX + 1 in the escape's own model. len < RF_RUN_MAX: unchanged. */
        if(len>=RF_RUN_MAX) {
            if(!wide) {
                if(len>RF_RUN_MAX) return 0;
                rf_put_number(&a,m.run+ctx,len,22);
            } else {
                if(!esc) rf_wide_init(&w);
                rf_put_number(&a,m.run+ctx,RF_RUN_MAX,22);
                rf_put_wide(&a,&w,len-RF_RUN_MAX+1);
                esc++;
            }
        } else rf_put_number(&a,m.run+ctx,len,22);
        if(a.failed) return 0;
        previous[c]=(uint8_t)rf_length_class(len);
        rankctx=4*cat+(len>1)+(len>3)+(len>15);
        at+=len;
    }
    if(limit-a.at<4) return 0;
    for(int i=3;i>=0;i--) dst[a.at++]=(uint8_t)(a.lo>>(8*i));
    if(escapes) *escapes=esc;
    return (int)a.at;
}
/* CLAUDE 2026-12-17 (lane F): the two encoders. runs_fast_encode() is the old entry point (plain mode); a run
 * longer than RF_RUN_MAX now returns 0 instead of an undecodable stream. runs_j_encode() is the escape mode of
 * the P4J frames; *escapes (may be NULL) receives the number of escapes, 0 when the stream does not fit. */
static int runs_fast_encode(const uint8_t *x,unsigned n,uint8_t *dst,unsigned limit) {
    return rf_encode(x,n,dst,limit,0,NULL);
}
static inline int runs_j_encode(const uint8_t *x,unsigned n,uint8_t *dst,unsigned limit,unsigned *escapes) {
    if(escapes) *escapes=0;
    return rf_encode(x,n,dst,limit,1,escapes);
}
/* Decoder: src holds exactly limit bytes, out receives n bytes. Returns n or 0. Same contract as Codex's
 * runs(NULL,out,n,NULL,src,limit). */
/* CLAUDE 2026-12-17 (lane F): one body for both modes, as rf_encode(); *escapes (wide mode) receives the number
 * of escapes read. */
RF_INLINE int rf_decode(uint8_t *out,unsigned n,const uint8_t *src,unsigned limit,int wide,unsigned *escapes) {
    if(!n || limit<5) return 0;
    RfWide w;
    unsigned esc=0;
    RfModels m;
    rf_init(&m);
    RfDec a={.hi=UINT32_MAX,.at=1,.limit=limit,.src=src};
    uint8_t q[256];
    for(int i=0;i<256;i++) q[i]=(uint8_t)i;
    for(int i=0;i<4;i++) a.code=(a.code<<8)|src[a.at++];
    unsigned rankctx=0;
    uint8_t previous[256]={0};
    for(unsigned at=0;at<n;) {
        unsigned r=at?rf_get_number(&a,m.rank+rankctx,7):src[0];
        if(a.failed || r>=256) return 0;
        uint8_t c=q[r];
        rf_front(q,r,c);
        unsigned cat=rf_category(r);
        unsigned ctx=cat*8+previous[c];
        unsigned len=rf_get_number(&a,m.run+ctx,22);
        /* CLAUDE 2026-12-17 (lane F): in escape mode the length RF_RUN_MAX is followed by E >= 1, and the run is
         * RF_RUN_MAX - 1 + E bytes (64-bit sum: E can be up to 2^32-1), checked against the bytes left. */
        /* CLAUDE 2026-12-17 (lane I): wide == 2 is the plain mode of a P4J frame (versions 1 and 2): a run of
         * exactly RF_RUN_MAX bytes is refused there. Since lane F the encoder writes every P4J stream that holds
         * a run of RF_RUN_MAX bytes or more in escape mode (version 3 or 4), so no frame it writes has one in
         * plain mode; refusing it removes the last case with two valid encodings (lanes/F-verify.md, finding 1:
         * a stream whose only escape is its last run with E = 1 can have the same bytes in both modes, so the
         * version 3/4 frame relabelled 1/2 also decoded). wide == 0 (P4B1, Codex's decoder) is unchanged; a
         * P4B1 block is at most 4 MiB, so no run there can reach RF_RUN_MAX anyway. */
        if(wide==2 && len==RF_RUN_MAX) return 0;
        if(wide==1 && len==RF_RUN_MAX) { /* CLAUDE 2026-12-17 (lane I): was `wide &&` (wide is 0, 1 or 2 now) */
            if(!esc) rf_wide_init(&w);
            uint64_t full=(uint64_t)RF_RUN_MAX-1+rf_get_wide(&a,&w);
            esc++;
            if(full>n-at) return 0;
            len=(unsigned)full;
        }
        if(a.failed || len>n-at) return 0;
        /* CLAUDE 2026-12-17 R2: no library call for the common short runs. The wide store stays inside
         * out[0..n) because n-at >= 16, and later runs overwrite its tail. */
        if(len<=16 && n-at>=16) {
#if defined(RF_NEON)
            vst1q_u8(out+at,vdupq_n_u8(c));
#elif defined(RF_SSE2)
            _mm_storeu_si128((__m128i *)(out+at),_mm_set1_epi8((char)c));
#else
            /* CLAUDE 2026-12-17: portable form, two 8-byte stores of the replicated byte. */
            uint64_t w=UINT64_C(0x0101010101010101)*c;
            memcpy(out+at,&w,8);
            memcpy(out+at+8,&w,8);
#endif
        } else memset(out+at,c,len);
        previous[c]=(uint8_t)rf_length_class(len);
        rankctx=4*cat+(len>1)+(len>3)+(len>15);
        at+=len;
    }
    if(escapes) *escapes=esc;
    return a.at==limit && a.code==a.lo?(int)n:0;
}
/* CLAUDE 2026-12-17 (lane F): the two decoders. runs_fast_decode(): plain mode, exactly the old decoder (P4B1 and
 * P4J versions 1 and 2). runs_j_decode(): escape mode (P4J versions 3 and 4); *escapes may be NULL. */
static int runs_fast_decode(uint8_t *out,unsigned n,const uint8_t *src,unsigned limit) {
    return rf_decode(out,n,src,limit,0,NULL);
}
static inline int runs_j_decode(uint8_t *out,unsigned n,const uint8_t *src,unsigned limit,unsigned *escapes) {
    if(escapes) *escapes=0;
    return rf_decode(out,n,src,limit,1,escapes);
}
/* CLAUDE 2026-12-17 (lane I): plain mode for the run-coded streams of P4J versions 1 and 2: the old decoder, except
 * that a run of exactly RF_RUN_MAX bytes is refused (see rf_decode(), wide == 2). */
static inline int runs_j_plain_decode(uint8_t *out,unsigned n,const uint8_t *src,unsigned limit) {
    return rf_decode(out,n,src,limit,2,NULL);
}
/* Drop-in for Codex's single entry point runs() of phase4b/runs.h, same arguments and results. */
static inline int runs_fast(const uint8_t *x,uint8_t *out,unsigned n,uint8_t *dst,const uint8_t *src,unsigned limit) {
    return src?runs_fast_decode(out,n,src,limit):runs_fast_encode(x,n,dst,limit);
}
#endif

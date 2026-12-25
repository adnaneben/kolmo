/* SPDX-License-Identifier: Apache-2.0 AND Zlib
 * CLAUDE 2026-12-18 (round-3 verification): licence. This file is Copyright 2026 Adnane Aqartit and contributors,
 * Apache-2.0, except the parts marked below as following zlib, which keep zlib's licence (notice at the end of this
 * comment). lanes/R3-verify.md (section 7) found that p4j_multmodp() is, statement for statement, multmodp() of
 * zlib's crc32.c, and that p4j_x8nmodp() follows zlib's x2nmodp(); lane L had credited only "the combination step,
 * as in zlib's crc32_combine". Comments only: no code line changed, and the binary is bit-identical.
 *
 * ALTERED SOURCE VERSION. These parts follow zlib code and are marked as altered versions of it, not the original
 * software:
 *   - p4j_multmodp(): multmodp() of zlib's crc32.c (zlib 1.2.12, Copyright (C) 1995-2022 Jean-loup Gailly and Mark
 *     Adler; crc32.c by Mark Adler), renamed, with the CRC-32C (Castagnoli) polynomial 0x82f63b78 in place of
 *     zlib's CRC-32 polynomial;
 *   - p4j_x8nmodp(): follows x2nmodp() of the same file (square-and-multiply on x^(2^k)), renamed, CRC-32C
 *     polynomial, and the powers x^(2^k) computed directly by squaring instead of read from zlib's x2n_table;
 *   - CLAUDE 2026-12-18 (lane R4F): p4j_crc32c_cat() (lane P, end of file): its combination step
 *     ~(multmodp(x8nmodp(len), ~h) ^ raw) follows crc32_combine() of the same file (crc32_combine_op(crc1, crc2,
 *     op) = multmodp(op, crc1) ^ crc2 with op = x2nmodp(len2, 3)), with the pre- and post-inversion of h written
 *     out because the second part is passed as a raw register; lanes/R4-verify.md section 8 found it labelled
 *     "Kolmo's own". Comment only.
 * The changes are Kolmo's contributors' (2026). Everything else in this file (the three-stream CRC, p4j_crc_step,
 * p4j_crc32c, p4j_crc_raw and the build switches) is Kolmo's own (CLAUDE 2026-12-18 (lane R4F): p4j_crc_raw added
 * to this list; p4j_crc32c_cat moved to the zlib list above). The repository's NOTICE does not list this file because it
 * is research code outside src/; it must be listed there (section "zlib licence") if the file moves into src/.
 *
 * Lane L's original description follows.
 *
 * CLAUDE 2026-12-18 (lane L): new file, not Codex code. p4j_crc32c(crc, p, n): the same value as Kolmo's
 * kolmo_crc32c(crc, p, n) (CRC-32C, Castagnoli, reflected; crc is the previous value, 0 to start), computed in three
 * independent streams so that the CPU's CRC instruction is kept busy.
 *
 * Why: the encoder profile (lanes/L.md) charged 0.4-0.6 cycles per input byte to the frame's CRC on every file, and
 * the decoder pays it again on the output. kolmo_crc32c() runs one dependent chain of the 8-byte CRC instruction
 * (latency about 3 cycles: 0.375 cycles per byte at best); three chains over three thirds of the buffer reach about
 * one 8-byte step per cycle.
 *
 * How (the method of Gopal et al., "Fast CRC computation for iSCSI polynomial using CRC32 instruction", Intel white
 * paper, 2011; the combination step is textbook GF(2) arithmetic, as in zlib's crc32_combine): the buffer is cut into
 * A, B, C of L bytes each (plus a tail). With r(c, D) the raw register update over D (no inversions),
 *     r(c, A B C) = shift(shift(r(c, A), L) ^ r(0, B), L) ^ r(0, C),
 * where shift(v, L) multiplies v by x^(8L) modulo the polynomial: the CRC is linear in the register and the data.
 * shift() is computed by square-and-multiply on x^(2^k), bit by bit (multmodp(), x2nmodp(); about 40 us at most per
 * call, so it is used only for buffers of at least P4J_CRC_MIN bytes). Integer arithmetic only: the value is the
 * same on every CPU, and builds without the CRC instruction (or with -DP4J_SCALAR) call kolmo_crc32c() itself.
 *
 * zlib (crc32.c), from zlib.h of zlib 1.2.12, reproduced unaltered as in the repository's NOTICE:
 *
 *  Copyright (C) 1995-2022 Jean-loup Gailly and Mark Adler
 *
 *  This software is provided 'as-is', without any express or implied
 *  warranty.  In no event will the authors be held liable for any damages
 *  arising from the use of this software.
 *
 *  Permission is granted to anyone to use this software for any purpose,
 *  including commercial applications, and to alter it and redistribute it
 *  freely, subject to the following restrictions:
 *
 *  1. The origin of this software must not be misrepresented; you must not
 *     claim that you wrote the original software. If you use this software
 *     in a product, an acknowledgment in the product documentation would be
 *     appreciated but is not required.
 *  2. Altered source versions must be plainly marked as such, and must not be
 *     misrepresented as being the original software.
 *  3. This notice may not be removed or altered from any source distribution.
 *
 *  Jean-loup Gailly        Mark Adler
 *  jloup@gzip.org          madler@alumni.caltech.edu
 */
#ifndef KOLMO_P4J_CRC_H
#define KOLMO_P4J_CRC_H
#include <stdint.h>
#include <string.h>
uint32_t kolmo_crc32c(uint32_t crc,const void *buf,size_t len); /* src/arch/crc32c.c (frame.c includes it) */
#if !defined(P4J_SCALAR) && defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#define P4J_CRC_HW 1
static inline uint32_t p4j_crc_step(uint32_t c,uint64_t v) { return __crc32cd(c,v); }
#elif !defined(P4J_SCALAR) && defined(__x86_64__) && defined(__SSE4_2__)
#include <nmmintrin.h>
#define P4J_CRC_HW 1
static inline uint32_t p4j_crc_step(uint32_t c,uint64_t v) { return (uint32_t)_mm_crc32_u64(c,v); }
#endif
/* CLAUDE 2026-12-18 (lane P): the polynomial arithmetic below (p4j_multmodp(), p4j_x8nmodp(), unchanged) is now
 * compiled in every build, not only with the CRC instruction: p4j_crc32c_cat() (end of file) needs it in the scalar
 * build too. Was: inside #ifdef P4J_CRC_HW. */
#define P4J_CRC_POLY 0x82f63b78u
/* a * b modulo the polynomial, reflected (bit 31 is x^0)
 * CLAUDE 2026-12-18 (round-3 verification): ALTERED VERSION of multmodp() in zlib's crc32.c (zlib 1.2.12, Mark
 * Adler; zlib licence, see the file header): renamed, CRC-32C polynomial. */
static uint32_t p4j_multmodp(uint32_t a,uint32_t b) {
    uint32_t m=1u<<31,p=0;
    for(;;) {
        if(a&m) { p^=b; if(!(a&(m-1))) break; }
        m>>=1;
        b=b&1?(b>>1)^P4J_CRC_POLY:b>>1;
    }
    return p;
}
/* x^(8 * len) modulo the polynomial
 * CLAUDE 2026-12-18 (round-3 verification): follows x2nmodp() in zlib's crc32.c (zlib 1.2.12, Mark Adler; zlib
 * licence, see the file header), ALTERED: renamed, CRC-32C polynomial, exponent 8 * len taken directly and x^(2^k)
 * squared on the way instead of read from zlib's table x2n_table. */
static uint32_t p4j_x8nmodp(size_t len) {
    uint32_t p=1u<<31,x=1u<<30; /* p = 1, x = x^1 */
    size_t e=len*8;
    while(e) { if(e&1) p=p4j_multmodp(x,p); x=p4j_multmodp(x,x); e>>=1; }
    return p;
}
#ifdef P4J_CRC_HW
enum { P4J_CRC_MIN=1<<16 };
static uint32_t p4j_crc32c(uint32_t crc,const void *buf,size_t len) {
    if(len<P4J_CRC_MIN) return kolmo_crc32c(crc,buf,len);
    const uint8_t *p=buf;
    size_t L=len/24*8; /* three streams of L bytes (a multiple of 8), then the tail */
    uint32_t a=~crc,b=0,c=0;
    const uint8_t *A=p,*B=p+L,*C=p+2*L;
    for(size_t i=0;i<L;i+=8) {
        uint64_t u,v,w;
        memcpy(&u,A+i,8); memcpy(&v,B+i,8); memcpy(&w,C+i,8);
        a=p4j_crc_step(a,u); b=p4j_crc_step(b,v); c=p4j_crc_step(c,w);
    }
    uint32_t s=p4j_x8nmodp(L);
    a=p4j_multmodp(s,a)^b;
    a=p4j_multmodp(s,a)^c;
    return kolmo_crc32c(~a,p+3*L,len-3*L);
}
#else
static inline uint32_t p4j_crc32c(uint32_t crc,const void *buf,size_t len) { return kolmo_crc32c(crc,buf,len); }
#endif
/* CLAUDE 2026-12-18 (lane R4F): ATTRIBUTION CORRECTED. p4j_crc32c_cat() is not Kolmo's own: its one line follows
 * zlib's crc32_combine() (crc32.c, zlib 1.2.12, Mark Adler; zlib licence, see the file header; ALTERED: CRC-32C
 * polynomial, the second CRC passed as a raw register, so the inversions of h are written out). p4j_crc_raw() is
 * Kolmo's own. Comment only. Lane P's original text follows; "(Kolmo's own; ...)" in it is superseded by this note.
 * CLAUDE 2026-12-18 (lane P): THE CRC OF A BUFFER COMPUTED BEFORE THE BYTES THAT PRECEDE IT (Kolmo's own; the same
 * linearity as the three-stream form above). The frame's check value is crc32c over the header and entries, then over
 * the input; the input is known from the start, the header only at the end. With r(c, S) the raw register update over
 * S (no inversions), crc32c(h, S) = ~r(~h, S) = ~(shift(~h, |S|) ^ r(0, S)), shift(v, L) = v * x^(8L) mod P. So:
 *   p4j_crc_raw(S)            = r(0, S) = ~p4j_crc32c(0xffffffff, S), which a second thread can compute at any time;
 *   p4j_crc32c_cat(h, raw, L) = crc32c(h, S) from h and raw = r(0, S), L = |S|.
 * Same value as p4j_crc32c(h, S) on every CPU and in the scalar build (integer arithmetic). frame.c pack_j() uses it to
 * run the input's CRC beside the encoder when it has more than one thread. */
static inline uint32_t p4j_crc_raw(const void *buf,size_t len) { return ~p4j_crc32c(0xffffffffu,buf,len); }
static inline uint32_t p4j_crc32c_cat(uint32_t h,uint32_t raw,size_t len) {
    return ~(p4j_multmodp(p4j_x8nmodp(len),~h)^raw);
}
#endif

/* bzip2 streams: a decoder, and an encoder that writes what libbzip2 1.0.x writes (kbz2.h).
 *
 * The encoder follows the design of libbzip2 1.0.x (Julian Seward; bzlib.c, compress.c, huffman.c): blocks of
 * 100 000 x level - 19 bytes after the first run-length stage, runs of 4-255 equal bytes as four bytes and a count, a
 * pending run carried into the next block when a block fills, the move-to-front stage with RUNA/RUNB zero runs, 2-6
 * coding tables chosen by the number of symbols, four refinement passes over groups of 50 symbols, code lengths of at
 * most 17 bits (20 before 1.0.3) by halving the counts, canonical codes in symbol order, and the bit layout of the
 * format. It uses libbzip2's internal names (nblock, nblockMAX, mtfv, mtfFreq, nMTF, inUse, nInUse, seqToUnseq,
 * unseqToSeq, yy, wr, zPend, nGroups, nSelectors, selMtf, nPart, remF, tFreq, aFreq, minLen, maxLen, blockCRC,
 * combinedCRC, BZ_G_SIZE, BZ_N_GROUPS, BZ_N_ITERS, BZ_MAX_SELECTORS, ...), and its functions correspond to libbzip2's:
 * bz_add_char and bz_add_pair to ADD_CHAR_TO_BLOCK and add_pair_to_block (bzlib.c); bz_compress_block to
 * BZ2_compressBlock, and bz_send_block to the block header it writes, generateMTFValues and sendMTFValues
 * (compress.c); bz_make_lengths and bz_assign_codes to BZ2_hbMakeCodeLengths and BZ2_hbAssignCodes (huffman.c). The
 * decoder (bz_decode) uses the names of decompress.c and of huffman.c's decode tables (tt, cftab, tPos, origPtr, perm,
 * limit, base). The parts that follow libbzip2 are altered versions of it, not the original software, and keep its
 * licence: its notice follows, unaltered. The changes are Kolmo's contributors' (2026); Kolmo's own parts are
 * Apache-2.0. See also NOTICE.
 *
 * The block sort is any exact sort of the block's rotations; it is done here by the suffix sort of the block written
 * twice (libsais BWT, then the suffix array recovered by walking the LF mapping). Rotations that are equal sort in an
 * order libbzip2 does not share, so for blocks that repeat a period the original pointer is carried as a parameter.
 *
 * libbzip2, from the LICENSE file of bzip2 1.0.8 (the release Python's bz2 module links, the oracle of the tests; the
 * terms are those of every 1.0.x release):
 *
 *  This program, "bzip2", the associated library "libbzip2", and all
 *  documentation, are copyright (C) 1996-2019 Julian R Seward.  All
 *  rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions
 *  are met:
 *
 *  1. Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *
 *  2. The origin of this software must not be misrepresented; you must
 *     not claim that you wrote the original software.  If you use this
 *     software in a product, an acknowledgment in the product
 *     documentation would be appreciated but is not required.
 *
 *  3. Altered source versions must be plainly marked as such, and must
 *     not be misrepresented as being the original software.
 *
 *  4. The name of the author may not be used to endorse or promote
 *     products derived from this software without specific prior written
 *     permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS
 *  OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 *  WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 *  ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
 *  DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 *  DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
 *  GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 *  WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
 *  NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 *  SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *  Julian Seward, jseward@acm.org
 *  bzip2/libbzip2 version 1.0.8 of 13 July 2019
 */
#include "algo/kbz2.h"
#include "algo/sais/sais.h"
#include <stdlib.h>
#include <string.h>

#define BZ_G_SIZE 50
#define BZ_N_GROUPS 6
#define BZ_N_ITERS 4
#define BZ_MAX_ALPHA 258
#define BZ_MAX_SELECTORS 18002
#define BZ_MAX_CODE_LEN 23
#define BZ_LUT 10   /* decoding: codes of up to this many bits are looked up, longer ones read bit by bit */

/* CRC-32 of bzip2: polynomial 0x04c11db7, most significant bit first. A constant table, so threads share no state. */
static const uint32_t bz_crc_table[256] = {
    0x00000000u, 0x04c11db7u, 0x09823b6eu, 0x0d4326d9u, 0x130476dcu, 0x17c56b6bu,
    0x1a864db2u, 0x1e475005u, 0x2608edb8u, 0x22c9f00fu, 0x2f8ad6d6u, 0x2b4bcb61u,
    0x350c9b64u, 0x31cd86d3u, 0x3c8ea00au, 0x384fbdbdu, 0x4c11db70u, 0x48d0c6c7u,
    0x4593e01eu, 0x4152fda9u, 0x5f15adacu, 0x5bd4b01bu, 0x569796c2u, 0x52568b75u,
    0x6a1936c8u, 0x6ed82b7fu, 0x639b0da6u, 0x675a1011u, 0x791d4014u, 0x7ddc5da3u,
    0x709f7b7au, 0x745e66cdu, 0x9823b6e0u, 0x9ce2ab57u, 0x91a18d8eu, 0x95609039u,
    0x8b27c03cu, 0x8fe6dd8bu, 0x82a5fb52u, 0x8664e6e5u, 0xbe2b5b58u, 0xbaea46efu,
    0xb7a96036u, 0xb3687d81u, 0xad2f2d84u, 0xa9ee3033u, 0xa4ad16eau, 0xa06c0b5du,
    0xd4326d90u, 0xd0f37027u, 0xddb056feu, 0xd9714b49u, 0xc7361b4cu, 0xc3f706fbu,
    0xceb42022u, 0xca753d95u, 0xf23a8028u, 0xf6fb9d9fu, 0xfbb8bb46u, 0xff79a6f1u,
    0xe13ef6f4u, 0xe5ffeb43u, 0xe8bccd9au, 0xec7dd02du, 0x34867077u, 0x30476dc0u,
    0x3d044b19u, 0x39c556aeu, 0x278206abu, 0x23431b1cu, 0x2e003dc5u, 0x2ac12072u,
    0x128e9dcfu, 0x164f8078u, 0x1b0ca6a1u, 0x1fcdbb16u, 0x018aeb13u, 0x054bf6a4u,
    0x0808d07du, 0x0cc9cdcau, 0x7897ab07u, 0x7c56b6b0u, 0x71159069u, 0x75d48ddeu,
    0x6b93dddbu, 0x6f52c06cu, 0x6211e6b5u, 0x66d0fb02u, 0x5e9f46bfu, 0x5a5e5b08u,
    0x571d7dd1u, 0x53dc6066u, 0x4d9b3063u, 0x495a2dd4u, 0x44190b0du, 0x40d816bau,
    0xaca5c697u, 0xa864db20u, 0xa527fdf9u, 0xa1e6e04eu, 0xbfa1b04bu, 0xbb60adfcu,
    0xb6238b25u, 0xb2e29692u, 0x8aad2b2fu, 0x8e6c3698u, 0x832f1041u, 0x87ee0df6u,
    0x99a95df3u, 0x9d684044u, 0x902b669du, 0x94ea7b2au, 0xe0b41de7u, 0xe4750050u,
    0xe9362689u, 0xedf73b3eu, 0xf3b06b3bu, 0xf771768cu, 0xfa325055u, 0xfef34de2u,
    0xc6bcf05fu, 0xc27dede8u, 0xcf3ecb31u, 0xcbffd686u, 0xd5b88683u, 0xd1799b34u,
    0xdc3abdedu, 0xd8fba05au, 0x690ce0eeu, 0x6dcdfd59u, 0x608edb80u, 0x644fc637u,
    0x7a089632u, 0x7ec98b85u, 0x738aad5cu, 0x774bb0ebu, 0x4f040d56u, 0x4bc510e1u,
    0x46863638u, 0x42472b8fu, 0x5c007b8au, 0x58c1663du, 0x558240e4u, 0x51435d53u,
    0x251d3b9eu, 0x21dc2629u, 0x2c9f00f0u, 0x285e1d47u, 0x36194d42u, 0x32d850f5u,
    0x3f9b762cu, 0x3b5a6b9bu, 0x0315d626u, 0x07d4cb91u, 0x0a97ed48u, 0x0e56f0ffu,
    0x1011a0fau, 0x14d0bd4du, 0x19939b94u, 0x1d528623u, 0xf12f560eu, 0xf5ee4bb9u,
    0xf8ad6d60u, 0xfc6c70d7u, 0xe22b20d2u, 0xe6ea3d65u, 0xeba91bbcu, 0xef68060bu,
    0xd727bbb6u, 0xd3e6a601u, 0xdea580d8u, 0xda649d6fu, 0xc423cd6au, 0xc0e2d0ddu,
    0xcda1f604u, 0xc960ebb3u, 0xbd3e8d7eu, 0xb9ff90c9u, 0xb4bcb610u, 0xb07daba7u,
    0xae3afba2u, 0xaafbe615u, 0xa7b8c0ccu, 0xa379dd7bu, 0x9b3660c6u, 0x9ff77d71u,
    0x92b45ba8u, 0x9675461fu, 0x8832161au, 0x8cf30badu, 0x81b02d74u, 0x857130c3u,
    0x5d8a9099u, 0x594b8d2eu, 0x5408abf7u, 0x50c9b640u, 0x4e8ee645u, 0x4a4ffbf2u,
    0x470cdd2bu, 0x43cdc09cu, 0x7b827d21u, 0x7f436096u, 0x7200464fu, 0x76c15bf8u,
    0x68860bfdu, 0x6c47164au, 0x61043093u, 0x65c52d24u, 0x119b4be9u, 0x155a565eu,
    0x18197087u, 0x1cd86d30u, 0x029f3d35u, 0x065e2082u, 0x0b1d065bu, 0x0fdc1becu,
    0x3793a651u, 0x3352bbe6u, 0x3e119d3fu, 0x3ad08088u, 0x2497d08du, 0x2056cd3au,
    0x2d15ebe3u, 0x29d4f654u, 0xc5a92679u, 0xc1683bceu, 0xcc2b1d17u, 0xc8ea00a0u,
    0xd6ad50a5u, 0xd26c4d12u, 0xdf2f6bcbu, 0xdbee767cu, 0xe3a1cbc1u, 0xe760d676u,
    0xea23f0afu, 0xeee2ed18u, 0xf0a5bd1du, 0xf464a0aau, 0xf9278673u, 0xfde69bc4u,
    0x89b8fd09u, 0x8d79e0beu, 0x803ac667u, 0x84fbdbd0u, 0x9abc8bd5u, 0x9e7d9662u,
    0x933eb0bbu, 0x97ffad0cu, 0xafb010b1u, 0xab710d06u, 0xa6322bdfu, 0xa2f33668u,
    0xbcb4666du, 0xb8757bdau, 0xb5365d03u, 0xb1f740b4u,
};
#define BZ_CRC(c, b) ((c) = ((c) << 8) ^ bz_crc_table[((c) >> 24) ^ (uint8_t)(b)])

/* ---- bit writer (most significant bit first) ---- */
typedef struct {
    uint8_t *p; size_t n, cap, max; uint64_t bb; int bl; int oom, over;   /* max: 0 or the most bytes (then over, with oom) */
    const uint8_t *ref; size_t refn; int diff;   /* when ref is set: stop as soon as the output departs from ref */
} bzw;
static int bw_grow(bzw *w, size_t need) {
    if (w->n + need <= w->cap) return 0;
    if (w->max && w->n + need > w->max) { w->over = w->oom = 1; return -1; }
    size_t c = w->cap ? w->cap : 4096;
    while (c < w->n + need) c *= 2;
    if (w->max && c > w->max) c = w->max;
    uint8_t *q = realloc(w->p, c); if (!q) { w->oom = 1; return -1; }
    w->p = q; w->cap = c; return 0;
}
static inline void bw_byte(bzw *w, uint8_t b) {
    if (w->ref && !w->diff && (w->n >= w->refn || w->ref[w->n] != b)) w->diff = 1;
    if (w->n >= w->cap && bw_grow(w, 1)) return;
    w->p[w->n++] = b;
}
static inline void bw_bits(bzw *w, int nb, uint32_t v) {   /* nb <= 32 */
    w->bb = w->bb << nb | (v & (nb == 32 ? 0xffffffffu : ((1u << nb) - 1))); w->bl += nb;
    while (w->bl >= 8) { w->bl -= 8; bw_byte(w, (uint8_t)(w->bb >> w->bl)); }
}
static void bw_flush(bzw *w) { if (w->bl) bw_bits(w, 8 - w->bl, 0); }

/* ---- Huffman code lengths and codes, as huffman.c makes them ---- */
#define WEIGHTOF(z) ((z) & 0xffffff00)
#define DEPTHOF(z) ((z) & 0x000000ff)
#define ADDWEIGHTS(a, b) ((WEIGHTOF(a) + WEIGHTOF(b)) | (1 + (DEPTHOF(a) > DEPTHOF(b) ? DEPTHOF(a) : DEPTHOF(b))))
/* returns 1 when the counts had to be scaled (a code would have been longer than maxLen) */
static int bz_make_lengths(uint8_t *len, const int32_t *freq, int alpha, int maxLen) {
    int32_t heap[BZ_MAX_ALPHA + 2], weight[BZ_MAX_ALPHA * 2], parent[BZ_MAX_ALPHA * 2];
    int scaled = 0;
    for (int i = 0; i < alpha; i++) weight[i + 1] = (freq[i] == 0 ? 1 : freq[i]) << 8;
    for (;;) {
        int nNodes = alpha, nHeap = 0;
        heap[0] = 0; weight[0] = 0; parent[0] = -2;
        for (int i = 1; i <= alpha; i++) {
            parent[i] = -1; nHeap++; heap[nHeap] = i;
            int zz = nHeap, tmp = heap[zz];
            while (weight[tmp] < weight[heap[zz >> 1]]) { heap[zz] = heap[zz >> 1]; zz >>= 1; }
            heap[zz] = tmp;
        }
        while (nHeap > 1) {
            int n1, n2;
#define DOWNHEAP1() do { int zz = 1, yy, tmp = heap[1]; \
                for (;;) { yy = zz << 1; if (yy > nHeap) break; \
                    if (yy < nHeap && weight[heap[yy + 1]] < weight[heap[yy]]) yy++; \
                    if (weight[tmp] < weight[heap[yy]]) break; heap[zz] = heap[yy]; zz = yy; } \
                heap[zz] = tmp; } while (0)
            n1 = heap[1]; heap[1] = heap[nHeap]; nHeap--; DOWNHEAP1();
            n2 = heap[1]; heap[1] = heap[nHeap]; nHeap--; DOWNHEAP1();
#undef DOWNHEAP1
            nNodes++;
            parent[n1] = parent[n2] = nNodes;
            weight[nNodes] = ADDWEIGHTS(weight[n1], weight[n2]);
            parent[nNodes] = -1;
            nHeap++; heap[nHeap] = nNodes;
            int zz = nHeap, tmp = heap[zz];
            while (weight[tmp] < weight[heap[zz >> 1]]) { heap[zz] = heap[zz >> 1]; zz >>= 1; }
            heap[zz] = tmp;
        }
        int tooLong = 0;
        for (int i = 1; i <= alpha; i++) {
            int j = 0, k = i;
            while (parent[k] >= 0) { k = parent[k]; j++; }
            len[i - 1] = (uint8_t)j;
            if (j > maxLen) tooLong = 1;
        }
        if (!tooLong) return scaled;
        scaled = 1;
        for (int i = 1; i <= alpha; i++) { int j = weight[i] >> 8; j = 1 + j / 2; weight[i] = j << 8; }
    }
}
static void bz_assign_codes(int32_t *code, const uint8_t *len, int minLen, int maxLen, int alpha) {
    int32_t vec = 0;
    for (int n = minLen; n <= maxLen; n++) {
        for (int i = 0; i < alpha; i++) if (len[i] == n) code[i] = vec++;
        vec <<= 1;
    }
}

/* ---- the block sort: rotations of b[0..n) via the suffixes of b written twice ---- */
typedef struct {
    uint8_t *tt; int32_t *a, *sa; size_t cap;
} bz_sortws;
static void sortws_free(bz_sortws *s) { free(s->tt); free(s->a); free(s->sa); memset(s, 0, sizeof *s); }
/* ptr[i] = start of the i-th smallest rotation; returns origPtr (the rank of rotation 0), or -2 when out of memory */
static int32_t bz_sort(bz_sortws *s, const uint8_t *b, int32_t n, int32_t *ptr) {
    if (n == 1) { ptr[0] = 0; return 0; }
    size_t N = 2 * (size_t)n;
    if (s->cap < N + 1) {
        sortws_free(s);
        s->tt = malloc(N); s->a = malloc((N + 1) * sizeof(int32_t)); s->sa = malloc((N + 1) * sizeof(int32_t));
        if (!s->tt || !s->a || !s->sa) { sortws_free(s); return -2; }
        s->cap = N + 1;
    }
    memcpy(s->tt, b, (size_t)n); memcpy(s->tt + n, b, (size_t)n);
    int32_t r = 2; while ((size_t)r < N) r <<= 1;
    int32_t I[2];
    uint8_t *U = malloc(N); if (!U) return -2;
    if (kolmo_sais_bwt_aux(s->tt, U, s->a, (int32_t)N, r, I, 1) != 0) { free(U); return -2; }
    /* rows 0..N of the sorted suffixes of tt$ (row 0: the empty suffix); L[row] = U without the sentinel row I[0] */
    int32_t p0 = I[0];
    uint32_t C[257] = {0};
    for (size_t i = 0; i < N; i++) C[U[i] + 1]++;
    C[0] = 1; for (int c = 1; c <= 256; c++) C[c] += C[c - 1];   /* C[c] = 1 + number of bytes below c */
    int32_t *LF = s->a;
    for (size_t row = 0, ui = 0; row <= N; row++) {
        if ((int32_t)row == p0) { LF[row] = 0; continue; }
        LF[row] = (int32_t)C[U[ui++]]++;
    }
    free(U);
    /* walk from row 0 (suffix N) back to suffix 0 */
    int32_t row = 0;
    for (size_t pos = N; pos > 0; pos--) { row = LF[row]; s->sa[row] = (int32_t)(pos - 1); }
    s->sa[0] = (int32_t)N;
    int32_t k = 0, orig = -1;
    for (size_t i = 1; i <= N; i++) {
        int32_t st = s->sa[i];
        if (st < n) { if (st == 0) orig = k; ptr[k++] = st; }
    }
    return orig;
}

/* ---- the encoder ---- */
typedef struct {
    bzw w;
    int level, maxLen, finish;
    int32_t nblockMAX;
    uint8_t *block; int32_t nblock; uint8_t inUse[256];
    uint32_t blockCRC, combinedCRC; uint32_t blockNo;
    uint32_t in_ch, in_len;
    int32_t *ptr; uint16_t *mtfv; uint8_t *sel, *selMtf;
    const kbz2_params *p; uint32_t exc_i;
    uint32_t *got_ptr; uint32_t got_n, got_cap;   /* analysis: the original pointer this encoder computed, per block */
    const uint32_t *force_ptr; uint32_t force_n;  /* analysis: the decoded stream's original pointers */
    int scaled, edge;                              /* a table was scaled; a block filled on the last byte */
    bz_sortws sw;
} bzenc;

static void bz_add_pair(bzenc *s) {
    uint8_t ch = (uint8_t)s->in_ch;
    for (uint32_t i = 0; i < s->in_len; i++) BZ_CRC(s->blockCRC, ch);
    s->inUse[ch] = 1;
    switch (s->in_len) {
    case 1: s->block[s->nblock++] = ch; break;
    case 2: s->block[s->nblock++] = ch; s->block[s->nblock++] = ch; break;
    case 3: s->block[s->nblock++] = ch; s->block[s->nblock++] = ch; s->block[s->nblock++] = ch; break;
    default:
        s->inUse[s->in_len - 4] = 1;
        for (int i = 0; i < 4; i++) s->block[s->nblock++] = ch;
        s->block[s->nblock++] = (uint8_t)(s->in_len - 4);
    }
}
static inline void bz_add_char(bzenc *s, uint8_t c) {
    if (c != s->in_ch && s->in_len == 1) {
        uint8_t ch = (uint8_t)s->in_ch; BZ_CRC(s->blockCRC, ch);
        s->inUse[ch] = 1; s->block[s->nblock++] = ch; s->in_ch = c;
    } else if (c != s->in_ch || s->in_len == 255) {
        if (s->in_ch < 256) bz_add_pair(s);
        s->in_ch = c; s->in_len = 1;
    } else s->in_len++;
}

static int bz_send_block(bzenc *s) {
    /* block sort */
    int32_t n = s->nblock;
    int32_t orig = bz_sort(&s->sw, s->block, n, s->ptr);
    if (orig < 0) return -2;
    uint32_t bi = s->blockNo - 1;
    if (s->got_ptr) {
        if (s->got_n == s->got_cap) {
            uint32_t c = s->got_cap ? 2 * s->got_cap : 16; uint32_t *q = realloc(s->got_ptr, c * sizeof *q);
            if (!q) return -2; s->got_ptr = q; s->got_cap = c;
        }
        s->got_ptr[s->got_n++] = (uint32_t)orig;
    }
    if (s->force_ptr) { if (bi < s->force_n) orig = (int32_t)s->force_ptr[bi]; }
    else if (s->p) {
        while (s->exc_i < s->p->nexc && s->p->exc[s->exc_i].block < bi) s->exc_i++;
        if (s->exc_i < s->p->nexc && s->p->exc[s->exc_i].block == bi) orig = (int32_t)s->p->exc[s->exc_i].ptr;
    }
    if (orig < 0 || orig >= n) return -1;
    /* block header */
    bzw *w = &s->w;
    bw_bits(w, 24, 0x314159); bw_bits(w, 24, 0x265359);
    bw_bits(w, 32, s->blockCRC);
    bw_bits(w, 1, 0);
    bw_bits(w, 24, (uint32_t)orig);
    /* MTF values */
    uint8_t unseqToSeq[256]; int nInUse = 0;
    for (int i = 0; i < 256; i++) if (s->inUse[i]) unseqToSeq[i] = (uint8_t)nInUse++;
    int EOB = nInUse + 1, alpha = nInUse + 2;
    int32_t mtfFreq[BZ_MAX_ALPHA] = {0};
    uint8_t yy[256]; for (int i = 0; i < nInUse; i++) yy[i] = (uint8_t)i;
    int32_t wr = 0, zPend = 0;
    uint16_t *mtfv = s->mtfv;
    for (int32_t i = 0; i < n; i++) {
        int32_t j = s->ptr[i] - 1; if (j < 0) j += n;
        uint8_t ll_i = unseqToSeq[s->block[j]];
        if (yy[0] == ll_i) { zPend++; continue; }
        if (zPend > 0) {
            zPend--;
            for (;;) {
                if (zPend & 1) { mtfv[wr++] = 1; mtfFreq[1]++; } else { mtfv[wr++] = 0; mtfFreq[0]++; }
                if (zPend < 2) break;
                zPend = (zPend - 2) / 2;
            }
            zPend = 0;
        }
        uint8_t rtmp = yy[1]; yy[1] = yy[0];
        int k = 1;
        while (ll_i != rtmp) { k++; uint8_t r2 = rtmp; rtmp = yy[k]; yy[k] = r2; }
        yy[0] = rtmp;
        mtfv[wr++] = (uint16_t)(k + 1); mtfFreq[k + 1]++;
    }
    if (zPend > 0) {
        zPend--;
        for (;;) {
            if (zPend & 1) { mtfv[wr++] = 1; mtfFreq[1]++; } else { mtfv[wr++] = 0; mtfFreq[0]++; }
            if (zPend < 2) break;
            zPend = (zPend - 2) / 2;
        }
    }
    mtfv[wr++] = (uint16_t)EOB; mtfFreq[EOB]++;
    int32_t nMTF = wr;
    /* tables */
    uint8_t len[BZ_N_GROUPS][BZ_MAX_ALPHA]; int32_t code[BZ_N_GROUPS][BZ_MAX_ALPHA];
    int32_t rfreq[BZ_N_GROUPS][BZ_MAX_ALPHA];
    for (int t = 0; t < BZ_N_GROUPS; t++) for (int v = 0; v < alpha; v++) len[t][v] = 15;
    int nGroups = nMTF < 200 ? 2 : nMTF < 600 ? 3 : nMTF < 1200 ? 4 : nMTF < 2400 ? 5 : 6;
    {
        int nPart = nGroups, gs = 0, ge; int32_t remF = nMTF;
        while (nPart > 0) {
            int32_t tFreq = remF / nPart, aFreq = 0;
            ge = gs - 1;
            while (aFreq < tFreq && ge < alpha - 1) { ge++; aFreq += mtfFreq[ge]; }
            if (ge > gs && nPart != nGroups && nPart != 1 && ((nGroups - nPart) % 2 == 1)) { aFreq -= mtfFreq[ge]; ge--; }
            for (int v = 0; v < alpha; v++) len[nPart - 1][v] = (v >= gs && v <= ge) ? 0 : 15;
            nPart--; gs = ge + 1; remF -= aFreq;
        }
    }
    int32_t nSelectors = 0;
    for (int iter = 0; iter < BZ_N_ITERS; iter++) {
        for (int t = 0; t < nGroups; t++) memset(rfreq[t], 0, sizeof(int32_t) * (size_t)alpha);
        nSelectors = 0;
        for (int32_t gs = 0; gs < nMTF; gs += BZ_G_SIZE) {
            int32_t ge = gs + BZ_G_SIZE - 1; if (ge >= nMTF) ge = nMTF - 1;
            uint16_t cost[BZ_N_GROUPS] = {0};
            for (int32_t i = gs; i <= ge; i++) { uint16_t icv = mtfv[i]; for (int t = 0; t < nGroups; t++) cost[t] = (uint16_t)(cost[t] + len[t][icv]); }
            int32_t bc = 999999999; int bt = -1;
            for (int t = 0; t < nGroups; t++) if (cost[t] < bc) { bc = cost[t]; bt = t; }
            s->sel[nSelectors++] = (uint8_t)bt;
            for (int32_t i = gs; i <= ge; i++) rfreq[bt][mtfv[i]]++;
        }
        for (int t = 0; t < nGroups; t++) s->scaled |= bz_make_lengths(len[t], rfreq[t], alpha, s->maxLen);
    }
    if (nSelectors > BZ_MAX_SELECTORS) return -1;
    {
        uint8_t pos[BZ_N_GROUPS];
        for (int i = 0; i < nGroups; i++) pos[i] = (uint8_t)i;
        for (int32_t i = 0; i < nSelectors; i++) {
            uint8_t ll_i = s->sel[i], tmp = pos[0]; int j = 0;
            while (ll_i != tmp) { j++; uint8_t t2 = tmp; tmp = pos[j]; pos[j] = t2; }
            pos[0] = tmp; s->selMtf[i] = (uint8_t)j;
        }
    }
    for (int t = 0; t < nGroups; t++) {
        int minLen = 32, maxLen = 0;
        for (int i = 0; i < alpha; i++) { if (len[t][i] > maxLen) maxLen = len[t][i]; if (len[t][i] < minLen) minLen = len[t][i]; }
        if (maxLen > s->maxLen || minLen < 1) return -1;
        bz_assign_codes(code[t], len[t], minLen, maxLen, alpha);
    }
    /* mapping table */
    {
        int inUse16[16];
        for (int i = 0; i < 16; i++) { inUse16[i] = 0; for (int j = 0; j < 16; j++) if (s->inUse[i * 16 + j]) inUse16[i] = 1; }
        for (int i = 0; i < 16; i++) bw_bits(w, 1, (uint32_t)inUse16[i]);
        for (int i = 0; i < 16; i++) if (inUse16[i]) for (int j = 0; j < 16; j++) bw_bits(w, 1, s->inUse[i * 16 + j]);
    }
    bw_bits(w, 3, (uint32_t)nGroups);
    bw_bits(w, 15, (uint32_t)nSelectors);
    for (int32_t i = 0; i < nSelectors; i++) { for (int j = 0; j < s->selMtf[i]; j++) bw_bits(w, 1, 1); bw_bits(w, 1, 0); }
    for (int t = 0; t < nGroups; t++) {
        int curr = len[t][0];
        bw_bits(w, 5, (uint32_t)curr);
        for (int i = 0; i < alpha; i++) {
            while (curr < len[t][i]) { bw_bits(w, 2, 2); curr++; }
            while (curr > len[t][i]) { bw_bits(w, 2, 3); curr--; }
            bw_bits(w, 1, 0);
        }
    }
    int32_t selCtr = 0;
    for (int32_t gs = 0; gs < nMTF; gs += BZ_G_SIZE) {
        int32_t ge = gs + BZ_G_SIZE - 1; if (ge >= nMTF) ge = nMTF - 1;
        int t = s->sel[selCtr++];
        for (int32_t i = gs; i <= ge; i++) bw_bits(w, len[t][mtfv[i]], (uint32_t)code[t][mtfv[i]]);
        if (w->diff || w->oom) break;
    }
    return w->oom ? -2 : 0;
}

/* compressBlock: the block (if any), then the end of stream for the last one */
static int bz_compress_block(bzenc *s, int last) {
    if (s->nblock > 0) {
        s->blockCRC = ~s->blockCRC;
        s->combinedCRC = (s->combinedCRC << 1) | (s->combinedCRC >> 31);
        s->combinedCRC ^= s->blockCRC;
        int r = bz_send_block(s); if (r) return r;
    }
    if (last) {
        bw_bits(&s->w, 24, 0x177245); bw_bits(&s->w, 24, 0x385090);
        bw_bits(&s->w, 32, s->combinedCRC);
        bw_flush(&s->w);
    }
    return s->w.oom ? -2 : 0;
}
static void bz_new_block(bzenc *s) {
    s->nblock = 0; memset(s->inUse, 0, sizeof s->inUse); s->blockCRC = 0xffffffffu; s->blockNo++;
}

static void bzenc_free(bzenc *s) {
    free(s->block); free(s->ptr); free(s->mtfv); free(s->sel); free(s->selMtf); free(s->got_ptr); sortws_free(&s->sw);
}
/* the whole stream; with ref set, stops early once the output departs from it */
static int bz_encode_run(bzenc *s, const uint8_t *raw, size_t n) {
    s->nblockMAX = 100000 * s->level - 19;
    size_t bsz = (size_t)s->nblockMAX + 32;
    s->block = malloc(bsz); s->ptr = malloc(bsz * sizeof(int32_t)); s->mtfv = malloc((bsz + 2) * sizeof(uint16_t));
    s->sel = malloc(bsz / BZ_G_SIZE + 8); s->selMtf = malloc(bsz / BZ_G_SIZE + 8);
    if (!s->block || !s->ptr || !s->mtfv || !s->sel || !s->selMtf) return -2;
    bzw *w = &s->w;
    bw_bits(w, 8, 'B'); bw_bits(w, 8, 'Z'); bw_bits(w, 8, 'h'); bw_bits(w, 8, (uint32_t)('0' + s->level));
    s->in_ch = 256; s->in_len = 0; s->combinedCRC = 0; s->blockNo = 0;
    size_t pos = 0;
    bz_new_block(s);
    for (;;) {
        while (s->nblock < s->nblockMAX && pos < n) bz_add_char(s, raw[pos++]);
        if (pos == n) {
            if (s->nblock >= s->nblockMAX) s->edge = 1;
            if (s->nblock >= s->nblockMAX && !s->finish) {
                int r = bz_compress_block(s, 0); if (r) return r;
                if (w->diff) return 0;
                bz_new_block(s);
            }
            if (s->in_ch < 256) bz_add_pair(s);
            return bz_compress_block(s, 1);
        }
        int r = bz_compress_block(s, 0); if (r) return r;
        if (w->diff) return 0;
        bz_new_block(s);
    }
}

int kbz2_encode(const uint8_t *raw, size_t n, const kbz2_params *p, uint8_t **out, size_t *outn) {
    *out = NULL; *outn = 0;
    if (!p || p->level < 1 || p->level > 9 || (p->flags & ~3u)) return -1;
    bzenc s; memset(&s, 0, sizeof s);
    s.level = p->level; s.maxLen = p->flags & KBZ2_F_MAXLEN20 ? 20 : 17; s.finish = (p->flags & KBZ2_F_FINISH) != 0; s.p = p;
    s.w.max = p->max_out;
    int r = bz_encode_run(&s, raw, n);
    bzenc_free(&s);
    if (r) { free(s.w.p); return s.w.over ? -1 : r; }
    *out = s.w.p; *outn = s.w.n;
    return 0;
}

/* ---- the decoder ---- */
typedef struct { const uint8_t *p; size_t n, pos; uint64_t bb; int bl; } bzr;
static inline int br_bits(bzr *r, int nb, uint32_t *v) {   /* nb <= 32 */
    while (r->bl < nb) { if (r->pos >= r->n) return -1; r->bb = r->bb << 8 | r->p[r->pos++]; r->bl += 8; }
    r->bl -= nb; *v = (uint32_t)(r->bb >> r->bl) & (nb == 32 ? 0xffffffffu : ((1u << nb) - 1)); return 0;
}
static inline int br_bit(bzr *r) {
    if (!r->bl) { if (r->pos >= r->n) return -1; r->bb = r->p[r->pos++]; r->bl = 8; }
    r->bl--; return (int)((r->bb >> r->bl) & 1);
}

typedef struct { uint8_t *p; size_t n, cap, max; int over; } bzout;
static int bo_need(bzout *o, size_t k) {
    if (o->n + k <= o->cap) return 0;
    if (o->n + k > o->max) { o->over = 1; return -3; }
    size_t c = o->cap ? o->cap : 65536;
    while (c < o->n + k) c *= 2;
    if (c > o->max) c = o->max;
    uint8_t *q = realloc(o->p, c ? c : 1); if (!q) return -2;
    o->p = q; o->cap = c; return 0;
}

/* probe: stop after the symbols of the first block, with its length after the run-length stage in *nblocks and the
 * bytes read so far in *used (no output, no inverse BWT, no CRC) */
static int bz_decode(const uint8_t *in, size_t n, size_t max_out, uint8_t **out, size_t *outn, size_t *used, uint32_t **ptrs,
                     uint32_t *nblocks, int probe) {
    *out = NULL; *outn = 0; *used = 0; *ptrs = NULL; *nblocks = 0;
    if (n < 14 || in[0] != 'B' || in[1] != 'Z' || in[2] != 'h' || in[3] < '1' || in[3] > '9') return -1;
    int level = in[3] - '0';
    uint32_t nblockMAX = 100000u * (uint32_t)level;
    bzr r = {in, n, 4, 0, 0};
    bzout o = {NULL, 0, 0, max_out, 0};
    uint32_t *tt = NULL, *pv = NULL, pn = 0, pcap = 0, combined = 0; uint8_t *sel = NULL;
    int ret = -1;
    if (!probe) tt = malloc(nblockMAX * sizeof(uint32_t));   /* a probe counts the symbols and keeps none */
    sel = malloc(BZ_MAX_SELECTORS);
    if ((!probe && !tt) || !sel) { ret = -2; goto done; }
    for (;;) {
        uint32_t m1, m2, v;
        if (br_bits(&r, 24, &m1) || br_bits(&r, 24, &m2)) goto done;
        if (m1 == 0x177245 && m2 == 0x385090) {
            if (br_bits(&r, 32, &v) || v != combined) goto done;
            *used = r.pos - (size_t)(r.bl >> 3);   /* the stream ends at the byte boundary; whole bytes read ahead are not its */
            r.bl = 0; ret = 0; break;
        }
        if (m1 != 0x314159 || m2 != 0x265359) goto done;
        uint32_t bcrc, rnd, orig;
        if (br_bits(&r, 32, &bcrc) || br_bits(&r, 1, &rnd) || br_bits(&r, 24, &orig) || rnd) goto done;
        uint8_t inUse[256] = {0}, seqToUnseq[256]; int nInUse = 0;
        uint32_t u16;
        if (br_bits(&r, 16, &u16)) goto done;
        for (int i = 0; i < 16; i++) if (u16 & (0x8000u >> i)) {
            uint32_t u; if (br_bits(&r, 16, &u)) goto done;
            for (int j = 0; j < 16; j++) if (u & (0x8000u >> j)) inUse[i * 16 + j] = 1;
        }
        for (int i = 0; i < 256; i++) if (inUse[i]) seqToUnseq[nInUse++] = (uint8_t)i;
        if (nInUse == 0) goto done;
        int alpha = nInUse + 2, EOB = nInUse + 1;
        uint32_t nGroups, nSel;
        if (br_bits(&r, 3, &nGroups) || nGroups < 2 || nGroups > 6) goto done;
        if (br_bits(&r, 15, &nSel) || nSel < 1 || nSel > BZ_MAX_SELECTORS) goto done;
        for (uint32_t i = 0; i < nSel; i++) {
            uint32_t j = 0; int b;
            while ((b = br_bit(&r)) == 1) { j++; if (j >= nGroups) goto done; }
            if (b < 0) goto done;
            sel[i] = (uint8_t)j;
        }
        { uint8_t pos[6]; for (uint32_t i = 0; i < nGroups; i++) pos[i] = (uint8_t)i;
          for (uint32_t i = 0; i < nSel; i++) { uint8_t vv = sel[i], tmp = pos[vv]; while (vv > 0) { pos[vv] = pos[vv - 1]; vv--; } pos[0] = tmp; sel[i] = tmp; } }
        uint8_t len[6][BZ_MAX_ALPHA];
        int32_t limit[6][BZ_MAX_CODE_LEN], base[6][BZ_MAX_CODE_LEN], perm[6][BZ_MAX_ALPHA]; int minLens[6];
        uint16_t lut[6][1u << BZ_LUT];   /* code length << 9 | symbol for the first BZ_LUT bits; 0: read bit by bit */
        for (uint32_t t = 0; t < nGroups; t++) {
            uint32_t c; if (br_bits(&r, 5, &c)) goto done;
            int curr = (int)c;
            for (int i = 0; i < alpha; i++) {
                for (;;) {
                    if (curr < 1 || curr > 20) goto done;
                    int b = br_bit(&r); if (b < 0) goto done;
                    if (!b) break;
                    b = br_bit(&r); if (b < 0) goto done;
                    curr += b ? -1 : 1;
                }
                len[t][i] = (uint8_t)curr;
            }
            int minLen = 32, maxLen = 0;
            for (int i = 0; i < alpha; i++) { if (len[t][i] > maxLen) maxLen = len[t][i]; if (len[t][i] < minLen) minLen = len[t][i]; }
            int pp = 0;
            memset(perm[t], 0, sizeof perm[t]);
            for (int i = minLen; i <= maxLen; i++) for (int j = 0; j < alpha; j++) if (len[t][j] == i) perm[t][pp++] = j;
            int32_t *bs = base[t], *lm = limit[t];
            for (int i = 0; i < BZ_MAX_CODE_LEN; i++) bs[i] = lm[i] = 0;
            for (int i = 0; i < alpha; i++) bs[len[t][i] + 1]++;
            for (int i = 1; i < BZ_MAX_CODE_LEN; i++) bs[i] += bs[i - 1];
            int32_t vec = 0;
            for (int i = minLen; i <= maxLen; i++) { vec += bs[i + 1] - bs[i]; lm[i] = vec - 1; vec <<= 1; }
            for (int i = minLen + 1; i <= maxLen; i++) bs[i] = ((lm[i - 1] + 1) << 1) - bs[i];
            minLens[t] = minLen;
            /* the same comparisons as the bit-by-bit decode below, on the first BZ_LUT bits */
            for (uint32_t x = 0; x < (1u << BZ_LUT); x++) {
                uint16_t e = 0;
                for (int zn = minLen; zn <= BZ_LUT && zn <= maxLen; zn++) {
                    int32_t zv = (int32_t)(x >> (BZ_LUT - zn));
                    if (zv <= lm[zn]) { int32_t idx = zv - bs[zn]; if (idx >= 0 && idx < alpha) e = (uint16_t)(zn << 9 | perm[t][idx]); break; }
                }
                lut[t][x] = e;
            }
        }
        /* symbols */
        uint8_t yy[256]; for (int i = 0; i < 256; i++) yy[i] = (uint8_t)i;
        uint32_t unz[256] = {0}, nblock = 0;
        int32_t groupNo = -1, groupPos = 0; int gsel = 0;
        int32_t es = -1, N = 1; int inrun = 0;
        for (;;) {
            if (groupPos == 0) { groupNo++; if ((uint32_t)groupNo >= nSel) goto done; groupPos = BZ_G_SIZE; gsel = sel[groupNo]; }
            groupPos--;
            int sym;
            while (r.bl < BZ_LUT && r.pos < r.n) { r.bb = r.bb << 8 | r.p[r.pos++]; r.bl += 8; }
            uint16_t le = r.bl >= BZ_LUT ? lut[gsel][(r.bb >> (r.bl - BZ_LUT)) & ((1u << BZ_LUT) - 1)] : 0;
            if (le) { r.bl -= le >> 9; sym = le & 511; }
            else {
                int zn = minLens[gsel]; uint32_t zv;
                if (br_bits(&r, zn, &zv)) goto done;
                for (;;) {
                    if (zn > 20) goto done;
                    if ((int32_t)zv <= limit[gsel][zn]) break;
                    int b = br_bit(&r); if (b < 0) goto done;
                    zn++; zv = zv << 1 | (uint32_t)b;
                }
                int32_t idx = (int32_t)zv - base[gsel][zn];
                if (idx < 0 || idx >= alpha) goto done;
                sym = perm[gsel][idx];
            }
            if (sym <= 1) {
                if (!inrun) { inrun = 1; es = -1; N = 1; }
                es += (sym + 1) * N; N *= 2;
                if (N >= 2 * 1024 * 1024) goto done;
                continue;
            }
            if (inrun) {
                inrun = 0; es++;
                if ((uint32_t)es > nblockMAX - nblock) goto done;
                if (tt) { uint8_t uc = seqToUnseq[yy[0]]; unz[uc] += (uint32_t)es; while (es-- > 0) tt[nblock++] = uc; }
                else nblock += (uint32_t)es;   /* the probe counts the bytes and keeps none */
            }
            if (sym == EOB) break;
            if (nblock >= nblockMAX) goto done;
            int k = sym - 1;
            if (k >= nInUse) goto done;
            if (!tt) { nblock++; continue; }
            uint8_t vv = yy[k];
            memmove(yy + 1, yy, (size_t)k); yy[0] = vv;
            uint8_t uc = seqToUnseq[vv];
            unz[uc]++; tt[nblock++] = uc;
        }
        if (orig >= nblock) goto done;
        if (probe) { *used = r.pos - (size_t)(r.bl >> 3); pn = nblock; ret = 0; goto done; }
        /* inverse BWT */
        uint32_t cftab[257]; cftab[0] = 0;
        for (int i = 1; i <= 256; i++) cftab[i] = cftab[i - 1] + unz[i - 1];
        for (uint32_t i = 0; i < nblock; i++) { uint8_t uc = (uint8_t)(tt[i] & 0xff); tt[cftab[uc]] |= i << 8; cftab[uc]++; }
        uint32_t tPos = tt[orig] >> 8, crc = 0xffffffffu;
        int last = -1, run = 0;
        for (uint32_t k = 0; k < nblock; k++) {
            tPos = tt[tPos]; uint8_t ch = (uint8_t)(tPos & 0xff); tPos >>= 8;
            if (run == 4) {   /* a count after four equal bytes */
                int rr = bo_need(&o, ch); if (rr) { ret = rr; goto done; }
                for (int q = 0; q < ch; q++) { o.p[o.n++] = (uint8_t)last; BZ_CRC(crc, last); }
                run = 0; last = -1; continue;
            }
            int rr = bo_need(&o, 1); if (rr) { ret = rr; goto done; }
            o.p[o.n++] = ch; BZ_CRC(crc, ch);
            if (ch == last) run++; else { last = ch; run = 1; }
        }
        crc = ~crc;
        if (crc != bcrc) goto done;
        combined = ((combined << 1) | (combined >> 31)) ^ bcrc;
        if (pn == pcap) { uint32_t c = pcap ? 2 * pcap : 8; uint32_t *q = realloc(pv, c * sizeof *q); if (!q) { ret = -2; goto done; } pv = q; pcap = c; }
        pv[pn++] = orig;
    }
done:
    free(tt); free(sel);
    if (probe && !ret) { free(o.p); free(pv); *nblocks = pn; return 0; }
    if (ret) { free(o.p); free(pv); *used = 0; return ret; }
    *out = o.p ? o.p : malloc(1); *outn = o.n; *ptrs = pv; *nblocks = pn;
    if (!*out) { free(pv); *ptrs = NULL; return -2; }
    return 0;
}

int kbz2_decode(const uint8_t *in, size_t n, size_t max_out, uint8_t **out, size_t *outn, size_t *used, uint32_t **ptrs, uint32_t *nblocks) {
    return bz_decode(in, n, max_out, out, outn, used, ptrs, nblocks, 0);
}

int kbz2_probe(const uint8_t *in, size_t n, uint32_t *nblock, size_t *bytes) {
    uint8_t *o; size_t on; uint32_t *pv;
    *nblock = 0; *bytes = 0;
    return bz_decode(in, n, 0, &o, &on, bytes, &pv, nblock, 1);
}

int kbz2_analyse(const uint8_t *comp, size_t n, size_t max_out, uint8_t **raw, size_t *rawn, size_t *used, kbz2_params *p, uint64_t *work) {
    memset(p, 0, sizeof *p); *raw = NULL; *rawn = 0;
    uint32_t *ptrs = NULL, nb = 0;
    int r = kbz2_decode(comp, n, max_out, raw, rawn, used, &ptrs, &nb);
    if (r) return r;
    if (work) *work += *used + *rawn;
    int level = comp[3] - '0';
    /* flags to try: plain first; FINISH only when a block filled on the last byte; MAXLEN20 only when a table was scaled */
    unsigned tries[4] = {0, KBZ2_F_FINISH, KBZ2_F_MAXLEN20, KBZ2_F_FINISH | KBZ2_F_MAXLEN20};
    int edge = 0, scaled = 0; r = -1;
    for (int t = 0; t < 4; t++) {
        unsigned fl = tries[t];
        if ((fl & KBZ2_F_FINISH) && !edge) continue;
        if ((fl & KBZ2_F_MAXLEN20) && !scaled) continue;
        bzenc s; memset(&s, 0, sizeof s);
        s.level = level; s.maxLen = fl & KBZ2_F_MAXLEN20 ? 20 : 17; s.finish = (fl & KBZ2_F_FINISH) != 0;
        s.force_ptr = ptrs; s.force_n = nb; s.got_ptr = NULL;
        s.got_ptr = malloc(16 * sizeof(uint32_t)); s.got_cap = s.got_ptr ? 16 : 0;
        s.w.ref = comp; s.w.refn = *used;
        int e = s.got_ptr ? bz_encode_run(&s, *raw, *rawn) : -2;
        if (work) *work += *rawn;
        edge |= s.edge; scaled |= s.scaled;
        int same = !e && !s.w.diff && s.w.n == *used && s.got_n == nb;
        if (e == -2) { bzenc_free(&s); free(s.w.p); r = -2; break; }
        if (same) {
            uint32_t k = 0;
            for (uint32_t b = 0; b < nb; b++) if (s.got_ptr[b] != ptrs[b]) k++;
            p->level = level; p->flags = fl; p->nexc = k; p->exc = k ? malloc(k * sizeof(kbz2_exc)) : NULL;
            if (k && !p->exc) { bzenc_free(&s); free(s.w.p); r = -2; break; }
            k = 0;
            for (uint32_t b = 0; b < nb; b++) if (s.got_ptr[b] != ptrs[b]) { p->exc[k].block = b; p->exc[k].ptr = ptrs[b]; k++; }
            bzenc_free(&s); free(s.w.p); r = 0; break;
        }
        bzenc_free(&s); free(s.w.p);
    }
    free(ptrs);
    if (r) { free(*raw); *raw = NULL; *rawn = 0; kbz2_params_free(p); }
    return r;
}

static size_t uv_len(uint64_t v) { size_t k = 1; while (v >>= 7) k++; return k; }
static size_t uv_put(uint8_t *w, uint64_t v) { size_t k = 0; while (v >= 128) { w[k++] = (uint8_t)(v | 128); v >>= 7; } w[k++] = (uint8_t)v; return k; }
static int uv_get(const uint8_t *r, size_t n, size_t *pos, uint64_t *v) {
    uint64_t x = 0; int sh = 0;
    for (;;) {
        if (*pos >= n || sh > 63) return -1;
        uint8_t b = r[(*pos)++];
        if (sh == 63 && b > 1) return -1;
        x |= (uint64_t)(b & 127) << sh;
        if (!(b & 128)) { if (b == 0 && sh) return -1; *v = x; return 0; }   /* shortest form only */
        sh += 7;
    }
}
size_t kbz2_params_size(const kbz2_params *p) {
    size_t k = 1 + uv_len(p->nexc); uint32_t prev = 0;
    for (uint32_t i = 0; i < p->nexc; i++) { k += uv_len(p->exc[i].block - prev) + uv_len(p->exc[i].ptr); prev = p->exc[i].block; }
    return k;
}
size_t kbz2_params_put(uint8_t *w, const kbz2_params *p) {
    size_t k = 0; w[k++] = (uint8_t)(p->level | p->flags << 4);
    k += uv_put(w + k, p->nexc); uint32_t prev = 0;
    for (uint32_t i = 0; i < p->nexc; i++) { k += uv_put(w + k, p->exc[i].block - prev); k += uv_put(w + k, p->exc[i].ptr); prev = p->exc[i].block; }
    return k;
}
int kbz2_params_get(const uint8_t *r, size_t n, size_t *pos, kbz2_params *p) {
    memset(p, 0, sizeof *p);
    if (*pos >= n) return -1;
    uint8_t b = r[(*pos)++];
    p->level = b & 15; p->flags = b >> 4;
    if (p->level < 1 || p->level > 9 || (p->flags & ~3u)) return -1;
    uint64_t c; if (uv_get(r, n, pos, &c) || c > (n - *pos) / 2) return -1;
    p->nexc = (uint32_t)c;
    if (c) { p->exc = malloc((size_t)c * sizeof(kbz2_exc)); if (!p->exc) return -1; }
    uint64_t prev = 0;
    for (uint32_t i = 0; i < p->nexc; i++) {
        uint64_t d, v;
        if (uv_get(r, n, pos, &d) || uv_get(r, n, pos, &v) || (i && !d) || prev + d > UINT32_MAX || v > 900000) { kbz2_params_free(p); return -1; }
        prev += d; p->exc[i].block = (uint32_t)prev; p->exc[i].ptr = (uint32_t)v;
    }
    return 0;
}
void kbz2_params_free(kbz2_params *p) { free(p->exc); p->exc = NULL; p->nexc = 0; }

/* Codec 52: kjpg, lossless recompression of JPEG files (DCT, Huffman coded: baseline, extended sequential and
 * progressive, 8-bit, 1-4 components, any sampling, restart intervals, several scans).
 *
 * The encoder walks the marker segments, Huffman-decodes every scan into quantised DCT coefficients, and codes the
 * coefficients with an adaptive binary range coder under mixed context models. Per block: the AC coefficients in
 * zigzag order, each preceded (after a non-zero one, and at the start) by a flag "another non-zero coefficient
 * follows"; every coefficient outside the DC's row and column has two predictions from the continuity of the image
 * across the block edges (the blocks above and to the left, less what the block's coefficients already coded
 * account for), which drive both magnitude and sign; then the DC, predicted from the pixel gradients across the same
 * edges. Contexts also come from the same coefficient in the blocks above, left, above-left and above-right, from
 * the coefficients already coded in the block, and from the block at the same place in the component before. Every
 * counter feeds the mixer at two adaptation rates.
 * All arithmetic is integer, so every platform codes the same bytes. Everything that is not entropy-coded
 * scan data (the "metadata": markers, tables, EXIF, and whatever follows the last scan that was coded) is coded by a
 * small order-1..3 byte model primed with the standard tables.
 *
 * The decoder rebuilds the coefficients, walks the metadata again and Huffman-encodes each scan the way libjpeg does
 * (end-of-block runs up to 32767, correction bits as in jcphuff.c). The encoder runs the same emitter and keeps the
 * coding only when the bytes produced are a prefix of the input; the rest of the input is carried as metadata. So a
 * truncated or damaged file is coded up to the last whole MCU before the damage and stored from there; a file whose
 * scans another encoder wrote differently is not coded at all (kjpg_compress returns 0 and the caller keeps its
 * normal coding). With KJPG_VERIFY (default) the encoder also decodes its own output and compares.
 *
 * Stream, per part (a file holding several images is a chain of parts): version u8 (1) | flags u8 (bit 0: pad bit
 *         value, bit 1: the last scan stops early, bit 2: another part follows) | varints: metadata bytes, scans
 *         coded, blocks of the frame (all components), [MCUs of the last scan, when it stops early], [bytes of the
 *         file and of the stream this part covers, when another follows] | range-coded metadata, then coefficients
 *         (component by component, blocks in raster order).
 * Entry points: kjpg_compress, kjpg_decompress, kjpg_need (the decoder's working memory, from the stream header) and
 * kjpg_frame_need (the same before coding, from a file's own headers: for a caller that has a memory limit).
 * Memory: 132 bytes per 8x8 block of the picture (the coefficients, 128, and per-block state), whatever the size of
 * the file, and the model's tables. The large arrays are given back to the system when freed (kj_big).
 * A container route (PDF DCTDecode streams) calls the same three on the stored stream bytes.
 * Nothing copied from Lepton, packJPG, brunsli, libjxl or paq8px. The scan emitter reproduces the IJG encoder's
 * output, and its progressive half follows libjpeg's jcphuff.c step for step: the writing branches of kj_block for the
 * first AC pass and the AC refinement are encode_mcu_AC_first and encode_mcu_AC_refine (the pre-pass for the absolute
 * values and the last newly non-zero position, zero-run codes folded into the end-of-band run, the run flushed at
 * 0x7FFF bands or once the buffered correction bits pass MAX_CORR_BITS - DCTSIZE2 + 1 = 937), and kj_emit_eobrun is
 * emit_eobrun, with shortened forms of its names (eobrun, be, br, bb, av for EOBRUN, BE, BR, BR_buffer, absvalues).
 * Those parts are an altered version of the Independent JPEG Group's code (jcphuff.c, Copyright (C) 1995-1997,
 * Thomas G. Lane), not the original software: this software is based in part on the work of the Independent JPEG
 * Group. The IJG's terms (the legal section of libjpeg's README) are reproduced in NOTICE. The changes and the rest
 * of this file: Copyright 2026 Adnane Aqartit and contributors, Apache-2.0.
 * Part of the single translation unit built from src/kolmo.c; it uses nothing from the other parts. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef KJPG_VERIFY
#define KJPG_VERIFY 1
#endif
#ifdef KJPG_TRACK
/* Tests (tests/test_decoder_hardening.c): every allocation of the codec is counted, so that a test can hold the
 * memory a call takes against the figure declared for it. All of them are made and freed in this file, between here
 * and the #undef at its end; the large arrays are not mapped (KJPG_NO_MAP), so that they are counted too. */
#define KJPG_NO_MAP 1
static size_t kj_t_live, kj_t_peak;
static void *kj_t_alloc(size_t n, int zero) {
    size_t *p = n > SIZE_MAX - 16 ? NULL : zero ? calloc(1, n + 16) : malloc(n + 16);
    if (!p) return NULL;
    p[0] = n; kj_t_live += n; if (kj_t_live > kj_t_peak) kj_t_peak = kj_t_live;
    return p + 2;
}
static void kj_t_free(void *q) { if (q) { size_t *p = (size_t *)q - 2; kj_t_live -= p[0]; free(p); } }
#define malloc(n) kj_t_alloc((n), 0)
#define calloc(a, b) kj_t_alloc((size_t)(a) * (b), 1)
#define free(p) kj_t_free(p)
#endif
#define KJ_VERSION 1
#define KJPG_MIN 128                    /* bytes below which a block is not tried */
#define KJPG_MAX_BLOCKS (1u << 24)      /* 8x8 blocks of a frame, all components (about 2.1 GiB of working memory) */
#define KJ_ALL UINT32_MAX

/* The large arrays (the coefficients, the model's tables): zeroed, and given back to the system when freed. On macOS
 * and Linux they are mapped. With calloc the allocator kept the freed arrays of the encoding pass, and the tables of
 * the check decode that follows came on top of them: 5 MiB more at the peak on a 2822x2822 picture of 0.5 MB, whose
 * peak is the coefficients (132 bytes per block of the picture, whatever the size of the file). Builds under
 * AddressSanitizer keep calloc, which it tracks; so do other systems. The contents never depend on the path. */
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define KJ_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) && !defined(KJ_ASAN)
#define KJ_ASAN 1
#endif
#if (defined(__APPLE__) || defined(__linux__)) && !defined(KJ_ASAN) && !defined(KJPG_NO_MAP)
#include <sys/mman.h>
#endif
#if defined(MAP_ANONYMOUS) && !defined(KJ_ASAN) && !defined(KJPG_NO_MAP)
#define KJ_MAP_MIN ((size_t)256 << 10)             /* smaller arrays: calloc */
static void *kj_big(size_t n) {
    if (n < KJ_MAP_MIN) return calloc(1, n ? n : 1);
    void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}
static void kj_big_free(void *p, size_t n) { if (!p) return; if (n < KJ_MAP_MIN) free(p); else munmap(p, n); }   /* n: as allocated */
#else
static void *kj_big(size_t n) { return calloc(1, n ? n : 1); }
static void kj_big_free(void *p, size_t n) { (void)n; free(p); }
#endif
#ifdef KJPG_RESEARCH                   /* benchmark/jpeg/kjpg_tool.c: where the bits go */
static double kj_cost[16]; static int kj_cat;
#define KJ_CAT(c) (kj_cat = (c))
#else
#define KJ_CAT(c) ((void)0)
#endif

static const uint8_t kj_zz[64] = { 0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };
/* DCT basis, 8192 * c(u) * cos((2x + 1) u pi / 16), c(0) = 1 / (2 sqrt 2), c(u) = 1 / 2 */
static const int16_t kj_B[8][8] = {
    { 2896,  2896,  2896,  2896,  2896,  2896,  2896,  2896},
    { 4017,  3406,  2276,   799,  -799, -2276, -3406, -4017},
    { 3784,  1567, -1567, -3784, -3784, -1567,  1567,  3784},
    { 3406,  -799, -4017, -2276,  2276,  4017,   799, -3406},
    { 2896, -2896, -2896,  2896,  2896, -2896, -2896,  2896},
    { 2276, -4017,   799,  3406, -3406,  -799,  4017, -2276},
    { 1567, -3784,  3784, -1567, -1567,  3784, -3784,  1567},
    {  799, -2276,  3406, -4017,  4017, -3406,  2276,  -799},
};
static inline int kj_bitlen(uint32_t v) { int n = 0; while (v) { n++; v >>= 1; } return n; }
static inline int kj_abs(int v) { return v < 0 ? -v : v; }
static inline int kj_pop(uint64_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
/* magnitude buckets: 0 1 2 3 | 4-5 6-7 | 8-11 12-15 | 16-23 ... (two per octave), capped */
static inline int kj_bk(uint32_t m, int cap) {
    int b; if (m < 4) b = (int)m; else { int l = kj_bitlen(m); b = 2 * l - 2 + (int)((m >> (l - 2)) & 1); }
    return b > cap ? cap : b;
}
/* coarse buckets: 0 1 2 3-4 5-8 9-16 17-32 33+ */
static inline int kj_b8(uint32_t m) { int b = m ? kj_bitlen(m - 1) + 1 : 0; return b > 7 ? 7 : b; }
static inline int64_t kj_rdiv(int64_t a, int64_t b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }

/* ------------------------------------------------------------------ JPEG structure */
typedef struct { uint8_t ok, size[256], val[256]; uint16_t code[256], valptr[17]; int32_t maxcode[18], mincode[17]; } kj_huff;
typedef struct { uint8_t id, h, v, tq; uint32_t bw, bh, nbw, nbh; } kj_comp;   /* blocks: padded to whole MCUs, and of a scan of its own */
typedef struct {
    int sof, nc, hmax, vmax; uint32_t X, Y, mcux, mcuy; kj_comp cp[4];
    uint16_t q[4][64], mq[4][64]; int have_mq;                    /* quantisation (zigzag order); mq: as at the first scan (the model's) */
    kj_huff dc[4], ac[4]; uint32_t ri;
    int ns, sc[4], td[4], ta[4], Ss, Se, Ah, Al;                  /* the scan being read or written */
    uint64_t nblocks, limit;                                      /* blocks of all components; the input size (bounds) */
} kj_frame;

static int kj_huff_build(kj_huff *h, const uint8_t *bits, const uint8_t *val) {
    memset(h, 0, sizeof *h);
    int code = 0, k = 0;
    for (int l = 1; l <= 16; l++) {
        h->valptr[l] = (uint16_t)k; h->mincode[l] = code;
        for (int i = 0; i < bits[l - 1]; i++) { const int v = val[k]; h->val[k] = (uint8_t)v; if (!h->size[v]) { h->code[v] = (uint16_t)code; h->size[v] = (uint8_t)l; } k++; code++; }
        if (code > (1 << l)) return -1;                           /* more codes than the length holds */
        h->maxcode[l] = bits[l - 1] ? code - 1 : -1; code <<= 1;
    }
    h->maxcode[17] = INT32_MAX; h->ok = 1; return 0;
}
static uint32_t kj_scan_mcus(const kj_frame *F) {
    if (F->ns == 1) { const kj_comp *c = &F->cp[F->sc[0]]; return c->nbw * c->nbh; }
    return F->mcux * F->mcuy;
}
/* one marker segment (m, its sl payload bytes): 0 read or skipped, 1 a scan header we can code, -1 stop here */
static int kj_segment(kj_frame *F, int m, const uint8_t *s, size_t sl) {
    if (m == 0xDB) {                                              /* DQT */
        size_t p = 0;
        while (p < sl) {
            const int pq = s[p] >> 4, tq = s[p] & 15; const size_t need = 1 + 64 * (size_t)(pq + 1);
            if (tq > 3 || pq > 1 || sl - p < need) return -1;
            for (int i = 0; i < 64; i++) F->q[tq][i] = pq ? (uint16_t)(s[p + 1 + 2 * i] << 8 | s[p + 2 + 2 * i]) : s[p + 1 + i];
            p += need;
        }
        return 0;
    }
    if (m == 0xC4) {                                              /* DHT */
        size_t p = 0;
        while (p < sl) {
            if (sl - p < 17) return -1;
            const int tc = s[p] >> 4, th = s[p] & 15; int tot = 0;
            for (int i = 0; i < 16; i++) tot += s[p + 1 + i];
            if (tc > 1 || th > 3 || tot > 256 || sl - p < 17 + (size_t)tot) return -1;
            if (kj_huff_build(tc ? &F->ac[th] : &F->dc[th], s + p + 1, s + p + 17)) return -1;
            p += 17 + (size_t)tot;
        }
        return 0;
    }
    if (m == 0xDD) { if (sl != 2) return -1; F->ri = (uint32_t)(s[0] << 8 | s[1]); return 0; }
    if (m == 0xC0 || m == 0xC1 || m == 0xC2) {                    /* SOF: baseline, extended sequential, progressive (Huffman) */
        if (F->sof >= 0 || sl < 6 || s[0] != 8) return -1;
        const uint32_t Y = (uint32_t)(s[1] << 8 | s[2]), X = (uint32_t)(s[3] << 8 | s[4]); const int nc = s[5];
        if (!X || !Y || nc < 1 || nc > 4 || sl != 6 + 3 * (size_t)nc) return -1;   /* Y = 0: the height comes in a DNL segment (not coded) */
        int hmax = 0, vmax = 0;
        for (int i = 0; i < nc; i++) {
            kj_comp *c = &F->cp[i]; c->id = s[6 + 3 * i]; c->h = s[7 + 3 * i] >> 4; c->v = s[7 + 3 * i] & 15; c->tq = s[8 + 3 * i];
            if (c->h < 1 || c->h > 4 || c->v < 1 || c->v > 4 || c->tq > 3) return -1;
            for (int j = 0; j < i; j++) if (F->cp[j].id == c->id) return -1;
            if (c->h > hmax) hmax = c->h;
            if (c->v > vmax) vmax = c->v;
        }
        F->mcux = (X + 8 * (uint32_t)hmax - 1) / (8 * (uint32_t)hmax); F->mcuy = (Y + 8 * (uint32_t)vmax - 1) / (8 * (uint32_t)vmax);
        uint64_t nb = 0;
        for (int i = 0; i < nc; i++) {
            kj_comp *c = &F->cp[i]; c->bw = F->mcux * c->h; c->bh = F->mcuy * c->v;
            c->nbw = ((X * c->h + (uint32_t)hmax - 1) / (uint32_t)hmax + 7) / 8; c->nbh = ((Y * c->v + (uint32_t)vmax - 1) / (uint32_t)vmax + 7) / 8;
            nb += (uint64_t)c->bw * c->bh;
        }
        if (nb > 2 * F->limit + 65536 || nb > KJPG_MAX_BLOCKS) return -1;   /* the bound on the coefficient memory (kjpg_need) */
        F->sof = m - 0xC0; F->nc = nc; F->hmax = hmax; F->vmax = vmax; F->X = X; F->Y = Y; F->nblocks = nb;
        return 0;
    }
    if (m == 0xDA) {                                              /* SOS */
        if (F->sof < 0 || sl < 1) return -1;
        const int ns = s[0];
        if (ns < 1 || ns > 4 || sl != 4 + 2 * (size_t)ns) return -1;
        for (int i = 0; i < ns; i++) {
            int k; for (k = 0; k < F->nc; k++) if (F->cp[k].id == s[1 + 2 * i]) break;
            if (k == F->nc) return -1;
            for (int j = 0; j < i; j++) if (F->sc[j] == k) return -1;
            F->sc[i] = k; F->td[i] = s[2 + 2 * i] >> 4; F->ta[i] = s[2 + 2 * i] & 15;
            if (F->td[i] > 3 || F->ta[i] > 3) return -1;
        }
        F->ns = ns; F->Ss = s[1 + 2 * ns]; F->Se = s[2 + 2 * ns]; F->Ah = s[3 + 2 * ns] >> 4; F->Al = s[3 + 2 * ns] & 15;
        if (F->sof != 2) {
            if (F->Ss != 0 || F->Se != 63 || F->Ah || F->Al) return -1;
            for (int i = 0; i < ns; i++) if (!F->dc[F->td[i]].ok || !F->ac[F->ta[i]].ok) return -1;
        } else {
            if (F->Ss > F->Se || F->Se > 63 || F->Al > 13 || F->Ah > 13) return -1;
            if (F->Ss == 0) { if (F->Se != 0) return -1; if (!F->Ah) for (int i = 0; i < ns; i++) if (!F->dc[F->td[i]].ok) return -1; }
            else if (ns != 1 || !F->ac[F->ta[0]].ok) return -1;
        }
        if (!kj_scan_mcus(F)) return -1;
        return 1;
    }
    if ((m >= 0xC3 && m <= 0xCF) || m == 0xDC || m == 0xDE || m == 0xDF) return -1;   /* lossless, arithmetic, hierarchical, DNL */
    return 0;                                                     /* APPn, COM and the rest: carried as metadata */
}

/* ------------------------------------------------------------------ scans: Huffman bits in and out */
typedef struct {
    kj_frame *F; int16_t **coef; int emit;
    const uint8_t *b; size_t n, pos; uint32_t cur; int left, over;       /* reader; over: bits wanted past the data or a marker */
    uint8_t *o; size_t no, ocap; uint32_t acc; int nb;                    /* writer */
    int pred[4]; uint32_t eobrun; int be, err, pad;                       /* pad: -1 not seen yet, else the pad bit */
    const uint8_t *ref; int mism;                                         /* writer: the bytes expected (encoder), a byte differed */
    uint8_t corr[1024];                                                   /* buffered correction bits (refinement scans) */
} kj_scan;
static inline int kj_bit(kj_scan *S) {
    if (!S->left) {
        if (S->pos >= S->n) { S->over = 1; return 0; }
        const uint8_t c = S->b[S->pos];
        if (c == 0xFF) { if (S->pos + 1 < S->n && S->b[S->pos + 1] == 0) S->pos += 2; else { S->over = 1; return 0; } }
        else S->pos++;
        S->cur = c; S->left = 8;
    }
    S->left--; return (int)(S->cur >> S->left) & 1;
}
static inline int kj_bits(kj_scan *S, int s) { int v = 0; while (s-- > 0) v = (v << 1) | kj_bit(S); return v; }
static inline int kj_hdec(kj_scan *S, const kj_huff *h) {
    int code = kj_bit(S), l = 1;
    while (code > h->maxcode[l]) { if (++l > 16) return -1; code = (code << 1) | kj_bit(S); }
    return h->val[h->valptr[l] + code - h->mincode[l]];
}
static inline int kj_extend(int v, int s) { return s && v < (1 << (s - 1)) ? v - (1 << s) + 1 : v; }
/* the bits left in the current byte must all equal the pad bit */
static int kj_align(kj_scan *S) {
    if (S->left) {
        const uint32_t m = (1u << S->left) - 1, v = S->cur & m; S->left = 0;
        const int p = v == m ? 1 : v == 0 ? 0 : -1;
        if (p < 0 || (S->pad >= 0 && S->pad != p)) return -1;
        S->pad = p;
    }
    return 0;
}
static inline void kj_obyte(kj_scan *S, int c) {
    if (S->no >= S->ocap) { S->err = 1; return; }
    if (S->ref && S->ref[S->no] != (uint8_t)c) S->mism = 1;
    S->o[S->no++] = (uint8_t)c;
}
static inline void kj_put(kj_scan *S, uint32_t v, int s) {              /* s <= 16 bits, most significant first */
    S->acc = (S->acc << s) | (v & ((1u << s) - 1)); S->nb += s;
    while (S->nb >= 8) { const int c = (int)(S->acc >> (S->nb - 8)) & 255; kj_obyte(S, c); if (c == 255) kj_obyte(S, 0); S->nb -= 8; }
}
static inline void kj_hput(kj_scan *S, const kj_huff *h, int sym) { if (!h->size[sym]) S->err = 1; else kj_put(S, h->code[sym], h->size[sym]); }
static void kj_flush(kj_scan *S) { if (S->nb) kj_put(S, S->pad > 0 ? (1u << (8 - S->nb)) - 1 : 0, 8 - S->nb); }
static void kj_emit_eobrun(kj_scan *S, const kj_huff *h) {
    if (!S->eobrun) return;
    const int nb = kj_bitlen(S->eobrun) - 1;
    kj_hput(S, h, nb << 4); if (nb) kj_put(S, S->eobrun, nb);
    S->eobrun = 0;
    for (int i = 0; i < S->be; i++) kj_put(S, S->corr[i], 1);
    S->be = 0;
}
static inline int kj_dcshift(int v, int al) { return v >= 0 ? v >> al : -((-v + (1 << al) - 1) >> al); }   /* floor(v / 2^al) */

/* one block of the current scan: read from the file into z, or written from z */
static void kj_block(kj_scan *S, int si, int16_t *z) {
    kj_frame *F = S->F; const int ci = F->sc[si], Al = F->Al;
    const kj_huff *hd = &F->dc[F->td[si]], *ha = &F->ac[F->ta[si]];
    if (F->Ss == 0 && !F->Ah) {                                  /* DC: sequential, or the first DC scan */
        if (!S->emit) {
            const int s = kj_hdec(S, hd); if (s < 0 || s > 16) { S->err = 1; return; }
            S->pred[ci] += kj_extend(kj_bits(S, s), s);
            if (S->pred[ci] < -32767 || S->pred[ci] > 32767) { S->err = 1; return; }
            const int v = S->pred[ci] * (1 << Al); if (v < -32767 || v > 32767) { S->err = 1; return; }
            z[0] = (int16_t)v;
        } else {
            const int v = kj_dcshift(z[0], Al), d = v - S->pred[ci]; S->pred[ci] = v;
            const int s = kj_bitlen((uint32_t)kj_abs(d));
            kj_hput(S, hd, s); if (s) kj_put(S, (uint32_t)(d < 0 ? d - 1 : d), s);
        }
    } else if (F->Ss == 0) {                                     /* DC refinement: one bit */
        if (!S->emit) { if (kj_bit(S)) z[0] = (int16_t)(z[0] | (1 << Al)); }
        else kj_put(S, ((uint32_t)(int32_t)z[0] >> Al) & 1, 1);
        return;
    }
    if (F->sof != 2) {                                            /* sequential AC */
        if (!S->emit) {
            for (int k = 1; k < 64;) {
                const int rs = kj_hdec(S, ha); if (rs < 0) { S->err = 1; return; }
                const int r = rs >> 4, s = rs & 15;
                if (!s) { if (r == 15) { k += 16; continue; } break; }
                k += r; if (k > 63) { S->err = 1; return; }
                z[k++] = (int16_t)kj_extend(kj_bits(S, s), s);
            }
        } else {
            int run = 0;
            for (int k = 1; k < 64; k++) {
                const int v = z[k]; if (!v) { run++; continue; }
                while (run > 15) { kj_hput(S, ha, 0xF0); run -= 16; }
                const int s = kj_bitlen((uint32_t)kj_abs(v));
                kj_hput(S, ha, run << 4 | s); kj_put(S, (uint32_t)(v < 0 ? v - 1 : v), s); run = 0;
            }
            if (run) kj_hput(S, ha, 0);
        }
        return;
    }
    if (F->Ss == 0) return;
    const int Ss = F->Ss, Se = F->Se;
    if (!F->Ah) {                                                /* progressive AC, first pass of a band */
        if (!S->emit) {
            if (S->eobrun) { S->eobrun--; return; }
            for (int k = Ss; k <= Se; k++) {
                const int rs = kj_hdec(S, ha); if (rs < 0) { S->err = 1; return; }
                const int r = rs >> 4, s = rs & 15;
                if (s) {
                    k += r; if (k > Se) { S->err = 1; return; }
                    const int v = kj_extend(kj_bits(S, s), s) * (1 << Al); if (v < -32767 || v > 32767) { S->err = 1; return; }
                    z[k] = (int16_t)v;
                } else if (r == 15) k += 15;
                else { S->eobrun = (1u << r) - 1; if (r) S->eobrun += (uint32_t)kj_bits(S, r); break; }
            }
        } else {
            int r = 0;
            for (int k = Ss; k <= Se; k++) {
                const int a = kj_abs(z[k]) >> Al; if (!a) { r++; continue; }
                kj_emit_eobrun(S, ha);
                while (r > 15) { kj_hput(S, ha, 0xF0); r -= 16; }
                const int s = kj_bitlen((uint32_t)a);
                kj_hput(S, ha, r << 4 | s); kj_put(S, (uint32_t)(z[k] < 0 ? ~a : a), s); r = 0;
            }
            if (r > 0) { if (++S->eobrun == 0x7FFF) kj_emit_eobrun(S, ha); }
        }
        return;
    }
    const int p1 = 1 << Al;                                       /* progressive AC refinement */
    if (!S->emit) {
        int k = Ss;
        if (!S->eobrun) {
            for (; k <= Se; k++) {
                const int rs = kj_hdec(S, ha); if (rs < 0) { S->err = 1; return; }
                int r = rs >> 4, s = rs & 15, nv = 0;
                if (s) { if (s != 1) { S->err = 1; return; } nv = kj_bit(S) ? p1 : -p1; }
                else if (r != 15) { S->eobrun = 1u << r; if (r) S->eobrun += (uint32_t)kj_bits(S, r); break; }
                for (; k <= Se; k++) {
                    const int c = z[k];
                    if (c) { if (kj_bit(S) && !(kj_abs(c) & p1)) { const int v = c + (c > 0 ? p1 : -p1); if (v < -32767 || v > 32767) { S->err = 1; return; } z[k] = (int16_t)v; } }
                    else if (--r < 0) break;
                }
                if (nv) { if (k > Se) { S->err = 1; return; } z[k] = (int16_t)nv; }
            }
        }
        if (S->eobrun) {
            for (; k <= Se; k++) {
                const int c = z[k];
                if (c && kj_bit(S) && !(kj_abs(c) & p1)) { const int v = c + (c > 0 ? p1 : -p1); if (v < -32767 || v > 32767) { S->err = 1; return; } z[k] = (int16_t)v; }
            }
            S->eobrun--;
        }
    } else {
        int eob = 0, r = 0, br = 0; uint8_t *bb = S->corr + S->be; uint16_t av[64];
        for (int k = Ss; k <= Se; k++) { av[k] = (uint16_t)(kj_abs(z[k]) >> Al); if (av[k] == 1) eob = k; }
        for (int k = Ss; k <= Se; k++) {
            const int a = av[k]; if (!a) { r++; continue; }
            while (r > 15 && k <= eob) {
                kj_emit_eobrun(S, ha); kj_hput(S, ha, 0xF0); r -= 16;
                for (int i = 0; i < br; i++) kj_put(S, bb[i], 1);
                bb = S->corr; br = 0;
            }
            if (a > 1) { bb[br++] = (uint8_t)(a & 1); continue; }
            kj_emit_eobrun(S, ha);
            kj_hput(S, ha, (r << 4) + 1); kj_put(S, z[k] < 0 ? 0 : 1, 1);
            for (int i = 0; i < br; i++) kj_put(S, bb[i], 1);
            bb = S->corr; br = 0; r = 0;
        }
        if (r > 0 || br > 0) { S->eobrun++; S->be += br; if (S->eobrun == 0x7FFF || S->be > 937) kj_emit_eobrun(S, ha); }
    }
}
/* the MCUs [0, stop) of the current scan (KJ_ALL: the whole scan, with its final padding). Reading: *done = the whole
 * MCUs read before the data ended or stopped making sense (KJ_ALL when the scan is whole and stop is KJ_ALL).
 * Writing: -1 on an error (a symbol without a code, output full); with reference bytes, -3 when a byte differs or
 * the output is full, *done = the MCUs whose bytes are known to match. */
static int kj_scan_run(kj_scan *S, uint32_t stop, uint32_t *done) {
    kj_frame *F = S->F; const uint32_t nmcu = kj_scan_mcus(F);
    const kj_huff *ha = &F->ac[F->ta[0]]; const int acscan = F->sof == 2 && F->Ss > 0;
    uint32_t rstn = 0, m = 0;
    memset(S->pred, 0, sizeof S->pred); S->eobrun = 0; S->be = 0;
    if (S->emit && stop != KJ_ALL && stop > nmcu) return -1;
    const uint32_t end = stop != KJ_ALL && stop < nmcu ? stop : nmcu;
    for (; m < end; m++) {
        if (F->ri && m && m % F->ri == 0) {
            if (S->emit) {
                if (acscan) kj_emit_eobrun(S, ha);
                kj_flush(S); kj_obyte(S, 0xFF); kj_obyte(S, 0xD0 | (int)(rstn & 7));
            } else {
                if (S->eobrun || kj_align(S)) break;
                if (S->pos + 1 >= S->n || S->b[S->pos] != 0xFF || S->b[S->pos + 1] != (0xD0 | (rstn & 7))) break;
                S->pos += 2;
            }
            rstn++; memset(S->pred, 0, sizeof S->pred); S->eobrun = 0;
        }
        if (F->ns == 1) {
            const kj_comp *c = &F->cp[F->sc[0]];
            kj_block(S, 0, S->coef[F->sc[0]] + ((size_t)(m / c->nbw) * c->bw + m % c->nbw) * 64);
        } else {
            const uint32_t mx = m % F->mcux, my = m / F->mcux;
            for (int si = 0; si < F->ns; si++) {
                const kj_comp *c = &F->cp[F->sc[si]];
                for (uint32_t v = 0; v < c->v; v++) for (uint32_t h = 0; h < c->h; h++)
                    kj_block(S, si, S->coef[F->sc[si]] + ((size_t)(my * c->v + v) * c->bw + mx * c->h + h) * 64);
            }
        }
        if (S->emit && S->ref && (S->mism || S->err)) { *done = m; return -3; }
        if (S->err || S->over) { if (S->emit) return -1; break; }
    }
    if (S->emit) {
        if (stop == KJ_ALL) { if (acscan) kj_emit_eobrun(S, ha); kj_flush(S); }
        S->acc = 0; S->nb = 0;
        if (S->ref && (S->mism || S->err)) { *done = m; return -3; }
        return S->err ? -1 : 0;
    }
    *done = m;
    if (m == nmcu && stop == KJ_ALL && !S->eobrun && !kj_align(S)) *done = KJ_ALL;
    return 0;
}

/* ------------------------------------------------------------------ the walk over the marker segments
 * ingest: s is the file; scans are read into the coefficients, the bytes outside the scans are collected.
 * emit:   s is the metadata; it is copied out with every scan written in its place; after the last coded scan the
 *         rest is copied as it is.
 * probe:  s is the metadata; stops at the first scan header (the frame and the model's quantisation tables). */
enum { KJ_INGEST, KJ_EMIT, KJ_PROBE };
typedef struct {
    kj_frame F; int16_t *coef[4]; size_t csz[4]; int mode;         /* csz: bytes of each coefficient array */
    const uint8_t *s; size_t n;
    uint8_t *meta; size_t nmeta;                                  /* ingest: bytes outside the scans, up to the last scan header */
    uint8_t *out; size_t no, ocap;                                /* emit */
    uint32_t nscan, maxscan, stop; int pad;
    uint32_t lim_scan, lim_mcu;                                   /* ingest: read lim_mcu MCUs of scan lim_scan and stop (0: stop before it) */
    const uint8_t *ref; uint32_t bad_scan, bad_mcu;               /* emit: the input, to compare with; where the first difference shows */
    uint64_t work;
    uint64_t maxblocks;                                           /* ingest: a picture of more blocks is not read (the encoder's memory, the stream's bound) */
    uint64_t maxwork;                                             /* ingest, emit: the scan work left to the stream (kj_lim) */
} kj_walk;
static void kj_free_coef(kj_walk *W) { for (int i = 0; i < 4; i++) { kj_big_free(W->coef[i], W->csz[i]); W->coef[i] = NULL; W->csz[i] = 0; } }
/* 128 bytes per block; a frame has at most KJPG_MAX_BLOCKS blocks (kj_segment), so the sizes are at most 2^31 and
 * fit a 32-bit size_t: where the address space cannot hold them the allocation fails and the caller gives up */
static int kj_alloc_coef(kj_walk *W) {
    for (int i = 0; i < W->F.nc; i++) {
        const size_t nb = (size_t)W->F.cp[i].bw * W->F.cp[i].bh;
        W->csz[i] = (nb ? nb : 1) * 64 * sizeof(int16_t);
        if (!(W->coef[i] = kj_big(W->csz[i]))) { kj_free_coef(W); return -1; }
    }
    return 0;
}
/* 0: done; -1: not a JPEG we code, or (emit, probe) a stream that is not valid; -2: out of memory */
static int kj_walk_run(kj_walk *W) {
    kj_frame *F = &W->F; const uint8_t *s = W->s; const size_t n = W->n;
    const uint64_t limit = F->limit; memset(F, 0, sizeof *F); F->sof = -1; F->limit = limit;
    W->nscan = 0; W->nmeta = 0; W->no = 0;
    uint64_t work = 0; size_t p = 2, from = 0;
    W->work = 0;
    if (n < 4 || s[0] != 0xFF || s[1] != 0xD8) return -1;
    for (;;) {
        if (W->mode != KJ_INGEST && W->nscan == W->maxscan) break;
        if (p + 4 > n || s[p] != 0xFF) break;
        const int m = s[p + 1];
        if (m == 0xFF) { p++; continue; }                        /* fill byte */
        if (m == 0xD9 || m == 0xD8 || (m >= 0xD0 && m <= 0xD7) || m <= 0x01) break;
        const size_t L = (size_t)(s[p + 2] << 8 | s[p + 3]);
        if (L < 2 || L > n - p - 2) break;
        const int had_sof = F->sof >= 0;
        const int r = kj_segment(F, m, s + p + 4, L - 2);
        if (r < 0) break;
        p += 2 + L;
        if (!had_sof && F->sof >= 0 && W->mode == KJ_INGEST) {
            if (F->nblocks > W->maxblocks) return -1;            /* more memory than the caller has for it: before any of it is taken */
            if (kj_alloc_coef(W)) return -2;
        }
        if (r != 1) continue;
        if (W->mode == KJ_INGEST && W->nscan == W->lim_scan && !W->lim_mcu) break;
        if (!F->have_mq) { memcpy(F->mq, F->q, sizeof F->mq); F->have_mq = 1; }
        if (W->mode == KJ_PROBE) return 0;
        work += kj_scan_mcus(F);
        if (work > 64 * F->limit + (1u << 20) || work > W->maxwork) { if (W->mode == KJ_INGEST) break; return -1; }   /* bounds the decoder's time */
        W->work = work;
        kj_scan S; memset(&S, 0, offsetof(kj_scan, corr)); S.F = F; S.coef = W->coef; S.pad = W->pad;
        if (W->mode == KJ_INGEST) {
            uint32_t done = 0;
            S.b = s; S.n = n; S.pos = p;
            kj_scan_run(&S, W->nscan == W->lim_scan ? W->lim_mcu : KJ_ALL, &done);
            memcpy(W->meta + W->nmeta, s + from, p - from); W->nmeta += p - from;
            W->nscan++; W->pad = S.pad; W->stop = done;
            if (done != KJ_ALL) break;
            p = from = S.pos;
        } else {
            if (p - from > W->ocap - W->no) return -1;
            memcpy(W->out + W->no, s + from, p - from); W->no += p - from; from = p;
            S.emit = 1; S.o = W->out; S.no = W->no; S.ocap = W->ocap; S.ref = W->ref;
            W->nscan++;
            const int e = kj_scan_run(&S, W->nscan == W->maxscan ? W->stop : KJ_ALL, &W->bad_mcu);
            if (e) { W->bad_scan = W->nscan - 1; return e; }
            W->no = S.no;
        }
    }
    if (W->mode == KJ_INGEST) return W->nscan ? 0 : -1;
    if (W->nscan != W->maxscan || W->mode == KJ_PROBE) return -1;
    if (n - from > W->ocap - W->no) return -1;
    memcpy(W->out + W->no, s + from, n - from); W->no += n - from;
    return 0;
}

/* ------------------------------------------------------------------ the model */
typedef struct { uint16_t p, f; uint8_t n, pad; } kj_ctr;             /* p ^ 0x8000 = P(1) in 1/65536, n = updates (rate 1 / (n + 1.5)) */
enum { KJ_NN = 12,                                                /* magnitude nodes: zero flag, then "longer than i bits" */
       KJ_NI = 24,                                                /* mixer inputs at most (the last is the bias) */
       KJ_DN = 18 };                                              /* DC residual nodes */
#define KJ_W0 8000                                 /* initial weight (16.16), stored weights are offsets from it */
/* metadata bytes: orders 1-3, hashed with the bit position. A stream codes its metadata first, so these tables
 * (3.4 MiB) are allocated for that and freed before the first coefficient: they and the coefficient tables are never
 * both in memory. */
typedef struct {
    kj_ctr h1[1 << 16], h2[1 << 18], h3[1 << 18];
    int32_t hw[256 * 4 + 4];                                      /* the weights of node n are cells 4n .. 4n + 6: neighbouring nodes share three (the format, FORMAT.md 26.4) */
} kj_hmodel;
typedef struct {
    int enc; uint32_t x1, x2, x; const uint8_t *in, *end; uint8_t *out, *oend; int err;
    int16_t st[4096], sq[4096]; uint16_t dt[256];
    kj_hmodel *H;                                                 /* the metadata tables, while the metadata is coded */
    /* AC */
    kj_ctr z0[2][64][12][12][KJ_NN], z1[2][64][8][8][KJ_NN], z2[2][64][8][6][KJ_NN], z3[2][64][8][8][KJ_NN], z4[2][12][4][8][KJ_NN],
           z5[2][64][12][KJ_NN], z6[3][64][KJ_NN], z7[2][64][33][4][KJ_NN], z8[2][64][33][4][KJ_NN], z9[2][64][16][3][KJ_NN], z10[2][64][32][4][KJ_NN];
    int32_t zw[2][12][KJ_NN][KJ_NI], zw2[2][64][KJ_NN][KJ_NI]; uint16_t zap[2][64][KJ_NN][33];
    kj_ctr zsg[2][64][3][3][6], zma[2][64][16][16], zs0[2][64][33][4], zs1[2][64][33][4], zs2[2][64][3][3][3]; int32_t zsw[2][64][KJ_NI];
    kj_ctr zm0[2][64][12][8], zm1[2][64][8][8], zm2[2][64][12], zm3[3][64][8], zm4[2][64][65]; int32_t zmw[2][64][KJ_NI], zmw2[2][12][KJ_NI];
    /* DC */
    kj_ctr d0[2][20][KJ_DN], d1[2][12][12][KJ_DN], d2[2][12][6][KJ_DN], d3[3][12][KJ_DN], d4[2][33][KJ_DN]; int32_t dw[2][8][KJ_DN][KJ_NI]; uint16_t dap[2][KJ_DN][33];
    kj_ctr dsg[2][33][3], dma[2][18][18];
} kj_model;

static void kj_model_init(kj_model *M) {                           /* M zeroed (calloc): every probability 1/2 */
    for (int i = 0; i < 4096; i++) {                               /* integer squash: 4096 / (1 + e^-x), x = (i - 2048) / 256 */
        static const int t[33] = {1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047,
                                  2549, 2994, 3348, 3607, 3785, 3901, 3975, 4024, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094};
        const int d = i - 2048, w = d & 127, k = (d >> 7) + 16;
        M->sq[i] = (int16_t)(k >= 32 ? 4095 : (t[k] * (128 - w) + t[k + 1] * w + 64) >> 7);
    }
    int pi = 0;
    for (int x = -2047; x <= 2047; x++) { const int v = M->sq[x + 2048]; for (int j = pi; j <= v; j++) M->st[j] = (int16_t)x; pi = v + 1; }
    for (int j = pi; j < 4096; j++) M->st[j] = 2047;
    for (int i = 0; i < 256; i++) M->dt[i] = (uint16_t)(131072 / (2 * i + 3));
    {                                                             /* the adaptive maps start as the identity */
        uint16_t *a[2] = { &M->dap[0][0][0], &M->zap[0][0][0][0] }; const size_t na[2] = { sizeof M->dap / 66, sizeof M->zap / 66 };
        for (int t = 0; t < 2; t++) for (size_t i = 0; i < na[t]; i++) for (int j = 0; j < 33; j++) a[t][i * 33 + j] = (uint16_t)(M->sq[j == 32 ? 4095 : j * 128] * 16);
    }
}
/* binary range coder (carry-less, 32 bits, 12-bit probability of a 1) */
static inline int kj_code(kj_model *M, int p, int bit) {
    const uint32_t xm = M->x1 + ((M->x2 - M->x1) >> 12) * (uint32_t)p;
    if (!M->enc) bit = M->x <= xm;
#ifdef KJPG_RESEARCH
    { extern double log2(double); kj_cost[kj_cat] -= log2((bit ? p : 4096 - p) / 4096.0); }
#endif
    if (bit) M->x2 = xm; else M->x1 = xm + 1;
    while (((M->x1 ^ M->x2) & 0xff000000u) == 0) {
        if (M->enc) { if (M->out < M->oend) *M->out++ = (uint8_t)(M->x2 >> 24); else M->err = 1; }
        else M->x = (M->x << 8) | (M->in < M->end ? *M->in++ : (M->err++, 0));   /* err: bytes read past the end */
        M->x1 <<= 8; M->x2 = (M->x2 << 8) | 255;
    }
    return bit;
}
static void kj_code_start(kj_model *M, int enc, const uint8_t *in, size_t cn, uint8_t *out, size_t cap) {
    M->enc = enc; M->x1 = 0; M->x2 = 0xffffffffu; M->x = 0; M->err = 0; M->in = in; M->end = in + cn; M->out = out; M->oend = out + cap;
    if (!enc) for (int i = 0; i < 4; i++) M->x = (M->x << 8) | (M->in < M->end ? *M->in++ : 0);
}
static void kj_code_end(kj_model *M) { for (int i = 0; i < 4; i++) { if (M->out < M->oend) *M->out++ = (uint8_t)(M->x1 >> 24); else M->err = 1; M->x1 <<= 8; } }
static inline void kj_upd(kj_model *M, kj_ctr *c, int bit, int lim) {
    const int p = c->p ^ 0x8000, t = bit ? 65535 : 0;
    c->p = (uint16_t)((p + (((t - p) * (int)M->dt[c->n]) >> 16)) ^ 0x8000);
    if (c->n < lim) c->n++;
    { const int f = c->f ^ 0x8000; c->f = (uint16_t)((f + ((t - f) >> 4)) ^ 0x8000); }
}
/* one bit under a single counter */
static inline int kj_bit1(kj_model *M, kj_ctr *c, int bit) {
    int p = (c->p ^ 0x8000) >> 4; p = p < 1 ? 1 : p > 4094 ? 4094 : p;
    bit = kj_code(M, p, bit); kj_upd(M, c, bit, 250); return bit;
}
/* one bit under n counters mixed in the logistic domain by the weight set w (n + 1 weights, the last for the bias),
 * and by a second set w2 chosen by another context when given (the two are averaged in the logistic domain); the
 * result is then refined by the adaptive map ap (33 points over the logistic domain) when given */
static inline int kj_mix(kj_model *M, kj_ctr **c, int n0, int32_t *w, int32_t *w2, uint16_t *ap, int bit) {
    int st[KJ_NI]; int64_t dot = 0, dot2 = 0; const int n = 2 * n0;
    for (int i = 0; i < n0; i++) { st[2 * i] = M->st[(c[i]->p ^ 0x8000) >> 4]; st[2 * i + 1] = M->st[(c[i]->f ^ 0x8000) >> 4]; }
    for (int i = 0; i < n; i++) dot += (int64_t)(w[i] + KJ_W0) * st[i];
    dot += (int64_t)w[n] * 256;
    int d = (int)(dot >> 16); d = d > 2047 ? 2047 : d < -2047 ? -2047 : d;
    int p1 = M->sq[d + 2048], p2 = 0, d2 = 0;
    if (w2) {
        for (int i = 0; i < n; i++) dot2 += (int64_t)(w2[i] + KJ_W0) * st[i];
        dot2 += (int64_t)w2[n] * 256;
        d2 = (int)(dot2 >> 16); d2 = d2 > 2047 ? 2047 : d2 < -2047 ? -2047 : d2;
        p2 = M->sq[d2 + 2048]; d = (d + d2) >> 1;
    }
    int p = M->sq[d + 2048], ai = 0, aw = 0;
    if (ap) {
        const int x = d + 2048; ai = x >> 7; aw = x & 127;
        const int pa = (ap[ai] * (128 - aw) + ap[ai + 1] * aw) >> 11;
        p = (p + pa + 1) >> 1;
    }
    p = p < 1 ? 1 : p > 4094 ? 4094 : p;
    bit = kj_code(M, p, bit);
    const int err = ((bit << 12) - p1) * 12;
    for (int i = 0; i < n; i++) w[i] += (st[i] * err + 0x4000) >> 15;
    for (int i = 0; i < n0; i++) kj_upd(M, c[i], bit, 250);
    w[n] += (256 * err + 0x4000) >> 15;
    if (w2) {
        const int e2 = ((bit << 12) - p2) * 12;
        for (int i = 0; i < n; i++) w2[i] += (st[i] * e2 + 0x4000) >> 15;
        w2[n] += (256 * e2 + 0x4000) >> 15;
    }
    if (ap) {
        const int t = bit ? 65535 : 0, r = 6;
        ap[ai] = (uint16_t)(ap[ai] + ((t - ap[ai]) >> r)); ap[ai + 1] = (uint16_t)(ap[ai + 1] + ((t - ap[ai + 1]) >> r));
    }
    return bit;
}
/* a magnitude under n context sets (c[i]: KJ_NN counters), weight sets w[node] and w2[node] and maps ap[node]: zero
 * flag (unless nz), bit length in unary, then the bits below the top one under ma[length][position]. Returns the
 * magnitude (at most 32767). */
static inline int kj_mag(kj_model *M, kj_ctr **cs, int n, int32_t (*w)[KJ_NI], int32_t (*w2)[KJ_NI], uint16_t (*ap)[33], kj_ctr (*ma)[16], int a, int nz) {
    kj_ctr *c[KJ_NI]; int e;
    if (!nz) {
        for (int i = 0; i < n; i++) c[i] = cs[i];
        if (!kj_mix(M, c, n, w[0], w2[0], ap[0], a != 0)) return 0;
    }
    e = M->enc ? kj_bitlen((uint32_t)a) : 0;
    int ee = 1;
    for (; ee < 15; ee++) {
        const int nd = ee < KJ_NN ? ee : KJ_NN - 1;
        for (int i = 0; i < n; i++) c[i] = cs[i] + nd;
        if (!kj_mix(M, c, n, w[nd], w2[nd], ap[nd], e > ee)) break;
    }
    e = ee;
    int m = 1;
    for (int i = e - 2; i >= 0; i--) m = (m << 1) | kj_bit1(M, &ma[e][i], (a >> i) & 1);
    return m;
}

/* the block's coefficients times the quantisation steps, natural order, clamped (the predictions only) */
static inline void kj_deq(const int16_t *z, const uint16_t *q, int32_t *f) {
    for (int k = 0; k < 64; k++) { int32_t v = (int32_t)z[k] * q[k]; f[kj_zz[k]] = v > (1 << 20) ? (1 << 20) : v < -(1 << 20) ? -(1 << 20) : v; }
}
/* two pixel rows (cols = 0) or columns (cols = 1) a and b of a block from its dequantised coefficients, scale 2^26 */
static inline void kj_px(const int32_t *f, int cols, int a, int b, int64_t *oa, int64_t *ob) {
    for (int t = 0; t < 2; t++) {
        const int y = t ? b : a; int64_t V[8], *o = t ? ob : oa;
        for (int u = 0; u < 8; u++) { int64_t s = 0; for (int v = 0; v < 8; v++) s += (int64_t)(cols ? f[u * 8 + v] : f[v * 8 + u]) * kj_B[v][y]; V[u] = s; }
        for (int x = 0; x < 8; x++) { int64_t s = 0; for (int u = 0; u < 8; u++) s += V[u] * kj_B[u][x]; o[x] = s; }
    }
}

typedef struct {
    kj_model *M; kj_frame *F; int16_t **coef;
    uint8_t *nz[4];                                               /* per block: non-zero AC coefficients */
    int16_t *dcr[4];                                              /* per block: the DC residual (clamped) */
    uint8_t iz[64];                                               /* natural position -> zigzag index */
} kj_coder;
static void kj_coder_init(kj_coder *K) {
    for (int k = 0; k < 64; k++) K->iz[kj_zz[k]] = (uint8_t)k;
}
static inline int kj_sgn(int v) { return v > 0 ? 1 : v < 0 ? 2 : 0; }
/* signed bucket of a prediction: 0 none/zero .. 16 positive magnitudes, 17..32 negative */
static inline int kj_sbk(int v) { const int b = kj_bk((uint32_t)kj_abs(v), 16); return !v ? 0 : v > 0 ? b : 16 + b; }

typedef struct {                                                  /* one block and its neighbours */
    int ci, cls, c3, xc; size_t bi, xi; uint32_t bw;
    int16_t *z; const int16_t *A, *L, *AL, *AR, *X; const uint16_t *q;
} kj_blk;
/* the AC coefficients in zigzag order: the number of non-zero ones, then each until the count is used up. Every
 * coefficient (v, u) has up to two predictions from the continuity of the image across the block edges: along
 * column u with the block above (the above block's frequency-u amplitude at the shared edge, less what the
 * coefficients of the column already coded account for), and along row v with the block to the left. Returns the
 * count, or -1. */
static int kj_code_ac(kj_coder *K, const kj_blk *B) {
    kj_model *M = K->M; const int enc = M->enc, cls = B->cls, c3 = B->c3;
    int16_t *z = B->z; const int16_t *A = B->A, *L = B->L, *AL = B->AL, *AR = B->AR, *X = B->X; const uint16_t *q = B->q;
    uint8_t *nzb = K->nz[B->ci]; kj_ctr *cs[KJ_NI];
    KJ_CAT(1);
    int nz = 0;
    if (enc) for (int k = 1; k < 64; k++) nz += z[k] != 0;
    const int nA = A ? nzb[B->bi - B->bw] : -1, nL = L ? nzb[B->bi - 1] : -1;
    const int navg = nA >= 0 && nL >= 0 ? (nA + nL + 1) / 2 : nA >= 0 ? nA : nL >= 0 ? nL : 64;
    uint64_t mA = 0, mL = 0, mX = 0;                              /* where the neighbours have non-zero coefficients */
    for (int k = 1; k < 64; k++) { if (A && A[k]) mA |= (uint64_t)1 << k; if (L && L[k]) mL |= (uint64_t)1 << k; if (X && X[k]) mX |= (uint64_t)1 << k; }
    /* what the neighbours show at the shared edges, per frequency along the edge (half a sample past their last
     * row or column: the basis there is c(v) (-1)^v, and c(v) on this block's side) */
    int64_t RA[8], RL[8]; int32_t fn[64];
    if (A) { kj_deq(A, q, fn); for (int u = 0; u < 8; u++) { int64_t g = 0; for (int v = 0; v < 8; v++) g += (int64_t)fn[v * 8 + u] * (v ? (v & 1 ? -4096 : 4096) : 2896); RA[u] = g; } }
    if (L) { kj_deq(L, q, fn); for (int v = 0; v < 8; v++) { int64_t g = 0; for (int u = 0; u < 8; u++) g += (int64_t)fn[v * 8 + u] * (u ? (u & 1 ? -4096 : 4096) : 2896); RL[v] = g; } }
    int left = nz, zrun = 0, prev = 0, esum = 0, more = 1, sofar = 0, klast = 0;
    for (int k = 1; k < 64; k++) {
        const int nat = kj_zz[k], v = nat >> 3, u = nat & 7;
        const int pa = kj_pop(mA >> k), pl = kj_pop(mL >> k);
        if (more) {                                    /* is there another non-zero coefficient from here on? */
            KJ_CAT(1);
            cs[0] = &M->zm0[cls][klast][kj_bk((uint32_t)sofar, 11)][kj_b8((uint32_t)prev)];
            cs[1] = &M->zm1[cls][k][kj_b8((uint32_t)pa)][kj_b8((uint32_t)pl)];
            cs[2] = &M->zm2[cls][k][kj_bk((uint32_t)esum, 11)];
            cs[3] = &M->zm3[c3][k][kj_b8((uint32_t)kj_pop(mX >> k))];
            cs[4] = &M->zm4[cls][klast][navg];
            if (!kj_mix(M, cs, 5, M->zmw[cls][k], M->zmw2[cls][kj_bk((uint32_t)sofar, 11)], NULL, enc ? left > 0 : 0)) break;
            more = 0;
        }
        const int a = A ? kj_abs(A[k]) : 0, l = L ? kj_abs(L[k]) : 0, al = AL ? kj_abs(AL[k]) : 0, ar = AR ? kj_abs(AR[k]) : 0;
        const int s = A && L ? 3 * (a + l) + al + ar : A ? 6 * a + 2 * ar : 8 * l;
        const int m1 = kj_bk((uint32_t)(s + 1) >> 2, 11);
        const int up = nat > 8 ? kj_abs(z[K->iz[nat - 8]]) : 0, lf = u && nat > 1 ? kj_abs(z[K->iz[nat - 1]]) : 0, dg = u && v && nat > 9 ? kj_abs(z[K->iz[nat - 9]]) : 0;   /* never the DC */
        const int x = X ? kj_abs(X[k]) : 0, lb = kj_bk((uint32_t)(pa + pl), 11);
        const int64_t qk = q[k] ? q[k] : 1;
        int pA = 0, pL = 0; const int hA = A && u, hL = L && v;    /* column 0 and row 0 hold the DC, coded last */
        if (hA) { const int64_t pv = kj_rdiv(RA[u], (v ? 4096 : 2896) * qk); pA = pv > 2047 ? 2047 : pv < -2047 ? -2047 : (int)pv; }
        if (hL) { const int64_t pv = kj_rdiv(RL[v], (u ? 4096 : 2896) * qk); pL = pv > 2047 ? 2047 : pv < -2047 ? -2047 : (int)pv; }
        int uA = 0, uL = 0;
        if (hA) { int t = 0; for (int w = v + 1; w < 8; w++) t += kj_abs(A[K->iz[w * 8 + u]]); uA = t > 7 ? 3 : t > 2 ? 2 : t > 0; }
        if (hL) { int t = 0; for (int w = u + 1; w < 8; w++) t += kj_abs(L[K->iz[v * 8 + w]]); uL = t > 7 ? 3 : t > 2 ? 2 : t > 0; }
        const int pc = hA && hL ? (pA + pL) / 2 : hA ? pA : pL;
        const int pat = (a != 0) | (l != 0) << 1 | (al != 0) << 2 | (ar != 0) << 3 | (x != 0) << 4;
        const int agree = hA && hL ? (kj_sgn(pA) == kj_sgn(pL) ? 1 : 2) : 0;
        KJ_CAT(u && v ? 2 : 5);
        cs[0] = M->z0[cls][k][m1][lb];
        cs[1] = M->z1[cls][k][kj_b8((uint32_t)up)][kj_b8((uint32_t)lf)];
        cs[2] = M->z2[cls][k][kj_b8((uint32_t)x)][m1 > 5 ? 5 : m1];
        cs[3] = M->z3[cls][k][kj_b8((uint32_t)a)][kj_b8((uint32_t)l)];
        cs[4] = M->z4[cls][lb][zrun > 3 ? 3 : zrun][kj_b8((uint32_t)prev)];
        cs[5] = M->z5[cls][k][kj_bk((uint32_t)(esum + dg), 11)];
        cs[6] = M->z6[c3][k];
        cs[7] = M->z7[cls][k][hA ? kj_sbk(pA) : 0][uA];
        cs[8] = M->z8[cls][k][hL ? kj_sbk(pL) : 0][uL];
        cs[10] = M->z10[cls][k][pat][zrun > 3 ? 3 : zrun];
        cs[9] = M->z9[cls][k][kj_bk((uint32_t)kj_abs(pc), 15)][agree];
        const int c = z[k];
        const int mag = kj_mag(M, cs, 11, M->zw[cls][m1], M->zw2[cls][k], M->zap[cls][k], M->zma[cls][k], kj_abs(c), k == 63);
        if (!mag) { if (!enc) z[k] = 0; zrun++; prev = 0; continue; }
        KJ_CAT(u && v ? 3 : 6);
        cs[0] = &M->zs0[cls][k][hA ? kj_sbk(pA) : 0][uA]; cs[1] = &M->zs1[cls][k][hL ? kj_sbk(pL) : 0][uL];
        cs[2] = &M->zs2[cls][k][A ? kj_sgn(A[k]) : 0][L ? kj_sgn(L[k]) : 0][kj_sgn(pc)];
        cs[3] = &M->zsg[cls][k][kj_sgn(pA)][kj_sgn(pL)][kj_bk((uint32_t)kj_abs(pc), 5)];
        const int neg = kj_mix(M, cs, 4, M->zsw[cls][k], NULL, NULL, c < 0);
        const int val = neg ? -mag : mag;
        if (!enc) z[k] = (int16_t)val;
        { int64_t fq = (int64_t)val * q[k]; fq = fq > (1 << 20) ? (1 << 20) : fq < -(1 << 20) ? -(1 << 20) : fq; if (A) RA[u] -= fq * (v ? 4096 : 2896); if (L) RL[v] -= fq * (u ? 4096 : 2896); }
        left--; zrun = 0; prev = mag; esum += mag; more = 1; sofar++; klast = k;
    }
    nzb[B->bi] = (uint8_t)sofar;
    return sofar;
}

/* the DC, predicted from the pixel gradients across the edges to the blocks above and to the left (every AC
 * coefficient of the block is known); nzac: the block's non-zero AC coefficients */
static int kj_code_dc(kj_coder *K, const kj_blk *B, int nzac) {
    kj_model *M = K->M; const int enc = M->enc, ci = B->ci, cls = B->cls, c3 = B->c3, xc = B->xc; const size_t bi = B->bi, xi = B->xi;
    int16_t *z = B->z; const int16_t *A = B->A, *L = B->L, *AL = B->AL, *X = B->X; const uint16_t *q = B->q;
    const struct { uint32_t bw; } cpv = { B->bw }, *cp = &cpv;
    kj_ctr *cs[KJ_NI]; int32_t f[64], fn[64];
    {
        KJ_CAT(7);
        kj_deq(z, q, f); f[0] = 0;
        int64_t sum = 0, mn = INT64_MAX, mx = INT64_MIN, a0[8], a1[8], b0[8], b1[8]; int cnt = 0;
        const int64_t q0 = q[0] ? q[0] : 1, unit = 2 * q0 * 8386816;   /* 2 * q0 * B00^2: one DC step in doubled 2^26 pixels */
        for (int e = 0; e < 2; e++) {
            const int16_t *N = e ? L : A; if (!N) continue;
            kj_deq(N, q, fn);
            kj_px(fn, e, 6, 7, a0, a1); kj_px(f, e, 0, 1, b0, b1);
            for (int x = 0; x < 8; x++) { const int64_t d = 3 * a1[x] - a0[x] - 3 * b0[x] + b1[x]; sum += d; cnt++; if (d < mn) mn = d; if (d > mx) mx = d; }
        }
        int pred = 0, unc = 19, alt = 0;
        if (cnt) {
            const int64_t pv = kj_rdiv(sum, unit * cnt); pred = pv > 32767 ? 32767 : pv < -32767 ? -32767 : (int)pv;
            unc = kj_bk((uint32_t)((mx - mn) * 2 / unit > 65535 ? 65535 : (mx - mn) * 2 / unit), 18);
            const int da = A ? A[0] : L[0], dl = L ? L[0] : A[0], dal = AL ? AL[0] : da;
            const int hi = da > dl ? da : dl, lo = da < dl ? da : dl;
            alt = (dal >= hi ? lo : dal <= lo ? hi : da + dl - dal) - pred;
        }
        const int rA = A ? K->dcr[ci][bi - cp->bw] : 0, rL = L ? K->dcr[ci][bi - 1] : 0, rX = X ? K->dcr[xc][xi] : 0;
        const int act = kj_bk((uint32_t)nzac, 11);
        const int ub = unc > 18 ? 7 : unc / 3 > 6 ? 6 : unc / 3;
        cs[0] = M->d0[cls][unc];
        cs[1] = M->d1[cls][kj_bk((uint32_t)kj_abs(rA), 11)][kj_bk((uint32_t)kj_abs(rL), 11)];
        cs[2] = M->d2[cls][act][ub > 5 ? 5 : ub];
        cs[3] = M->d3[c3][kj_bk((uint32_t)kj_abs(rX), 11)];
        cs[4] = M->d4[cls][kj_sbk(alt)];
        const int r = enc ? z[0] - pred : 0;
        /* magnitude: as kj_mag, with KJ_DN nodes */
        kj_ctr *c[KJ_NI]; int res = 0;
        for (int i = 0; i < 5; i++) c[i] = cs[i];
        if (kj_mix(M, c, 5, M->dw[cls][ub][0], NULL, M->dap[cls][0], r != 0)) {
            int e = enc ? kj_bitlen((uint32_t)kj_abs(r)) : 0, ee = 1;
            for (; ee < 17; ee++) { for (int i = 0; i < 5; i++) c[i] = cs[i] + ee; if (!kj_mix(M, c, 5, M->dw[cls][ub][ee], NULL, M->dap[cls][ee], e > ee)) break; }
            e = ee;
            int m = 1;
            for (int i = e - 2; i >= 0; i--) m = (m << 1) | kj_bit1(M, &M->dma[cls][e][i], (kj_abs(r) >> i) & 1);
            const int sa = kj_sgn(alt), neg = kj_bit1(M, &M->dsg[cls][kj_sbk(alt)][sa == 0 ? kj_sgn(rL) : 0], r < 0);
            res = neg ? -m : m;
        }
        if (!enc) { const int v = pred + res; if (v < -32767 || v > 32767) return -1; z[0] = (int16_t)v; }
        K->dcr[ci][bi] = (int16_t)(res > 32767 ? 32767 : res < -32767 ? -32767 : res);
    }
    return 0;
}

/* one block of component ci at (bx, by): coded from, or decoded into, its coefficients. Returns -1 on a value that
 * cannot occur (decoder only). */
static int kj_code_block(kj_coder *K, int ci, uint32_t bx, uint32_t by) {
    kj_frame *F = K->F; const kj_comp *cp = &F->cp[ci]; kj_blk B;
    B.ci = ci; B.cls = ci > 0; B.c3 = ci > 2 ? 2 : ci; B.bw = cp->bw; B.bi = (size_t)by * cp->bw + bx;
    B.z = K->coef[ci] + B.bi * 64;
    B.A = by ? B.z - (size_t)cp->bw * 64 : NULL; B.L = bx ? B.z - 64 : NULL;
    B.AL = B.A && B.L ? B.A - 64 : NULL; B.AR = B.A && bx + 1 < cp->bw ? B.A + 64 : NULL;
    B.q = F->mq[cp->tq]; B.X = NULL; B.xi = 0; B.xc = 0;
    if (ci > 0) {                                                 /* the block at the same place in the component before */
        B.xc = ci - 1; const kj_comp *xp = &F->cp[B.xc];
        uint32_t x0 = (uint32_t)((uint64_t)bx * xp->h / cp->h), y0 = (uint32_t)((uint64_t)by * xp->v / cp->v);
        if (x0 >= xp->bw) x0 = xp->bw - 1;
        if (y0 >= xp->bh) y0 = xp->bh - 1;
        B.xi = (size_t)y0 * xp->bw + x0; B.X = K->coef[B.xc] + B.xi * 64;
    }
    const int nzac = kj_code_ac(K, &B);
    return nzac < 0 ? -1 : kj_code_dc(K, &B, nzac);
}

/* the metadata bytes: a typical header, seen by the model before the first byte is coded */
static const uint8_t kj_prime[] = {
#include "kjpg_prime.inc"
};
static inline uint32_t kj_h(uint32_t a, uint32_t b) { uint32_t h = a * 0x9E3779B1u + b * 0x85EBCA6Bu; return h ^ h >> 15; }
static void kj_meta_byte(kj_model *M, uint32_t *hist, uint8_t *b, int code) {
    const uint32_t c1 = *hist & 255, c2 = *hist & 0xffff, c3 = *hist & 0xffffff;
    int node = 1;
    for (int i = 7; i >= 0; i--) {
        kj_ctr *c[3] = { &M->H->h1[c1 << 8 | (uint32_t)node], &M->H->h2[kj_h(c2, (uint32_t)node) & 0x3ffff], &M->H->h3[kj_h(c3 + 0x1000000u, (uint32_t)node) & 0x3ffff] };
        int bit = (*b >> i) & 1;
        if (code) bit = kj_mix(M, c, 3, M->H->hw + 4 * node, NULL, NULL, bit);
        else for (int j = 0; j < 3; j++) kj_upd(M, c[j], bit, 250);
        node = node * 2 + bit;
    }
    *b = (uint8_t)node; *hist = *hist << 8 | (uint32_t)(node & 255);
}

/* ------------------------------------------------------------------ entry points
 * A stream is one part per image of the file (most files: one). A part: version u8 | flags u8 (bit 0 pad bit, bit 1
 * the last scan stops early, bit 2 another part follows) | varints: metadata bytes, scans, blocks, [MCUs of the last
 * scan], [bytes of the file this part holds, bytes of its coded data] | coded data. */
static size_t kj_putv(uint8_t *o, uint64_t v) { size_t n = 0; while (v >= 128) { o[n++] = (uint8_t)(v | 128); v >>= 7; } o[n++] = (uint8_t)v; return n; }
static int kj_getv(const uint8_t *in, size_t cn, size_t *p, uint64_t *v) {
    *v = 0;
    for (int s = 0; s < 63; s += 7) { if (*p >= cn) return -1; const uint8_t c = in[(*p)++]; *v |= (uint64_t)(c & 127) << s; if (!(c & 128)) return 0; }
    return -1;
}
typedef struct { int pad, more; uint64_t nmeta, nscan, nblocks, stop, raw, coded; size_t hdr; } kj_head;
/* the header of the part at in; n: the bytes of the file left for it and the parts after it */
static int kj_read_head(const uint8_t *in, size_t cn, uint64_t n, kj_head *h) {
    if (cn < 2 || in[0] != KJ_VERSION || (in[1] & ~7)) return -1;
    size_t p = 2; h->pad = in[1] & 1; h->more = in[1] >> 2 & 1; h->stop = KJ_ALL;
    if (kj_getv(in, cn, &p, &h->nmeta) || kj_getv(in, cn, &p, &h->nscan) || kj_getv(in, cn, &p, &h->nblocks)) return -1;
    if ((in[1] & 2) && (kj_getv(in, cn, &p, &h->stop) || h->stop >= KJ_ALL)) return -1;
    h->raw = n; h->coded = cn - p;
    if (h->more && (kj_getv(in, cn, &p, &h->raw) || kj_getv(in, cn, &p, &h->coded) || h->raw >= n || h->coded >= cn - p)) return -1;
    if (!h->nscan || h->nscan >= KJ_ALL || h->nmeta > h->raw || h->nmeta < 4 || !h->nblocks || h->nblocks > 2 * h->raw + 65536 || h->nblocks > KJPG_MAX_BLOCKS) return -1;
    h->hdr = p; return 0;
}
/* What the parts of a stream of n bytes of file may come to together, so that a stream of many parts costs a decoder
 * no more than one part of the same n bytes could, and a bounded time more:
 * - parts: 16, and one more for every 4096 bytes. Each part is decoded with tables of its own (11.8 MB, set up in 0.2
 *   to 0.4 ms) and may be a few bytes long: without a bound, that time for every 30 bytes of a stream;
 * - blocks: 2 n + 65536, and scan work (MCUs of all scans): 64 n + 2^20, the bounds of one part. Each allows a part
 *   of a few bytes a fixed 65536 blocks and 2^20 MCUs (20 ms and more of decoding), which the parts must not each
 *   have.
 * The encoder keeps to them: once one is reached, what follows the last part's picture is carried in that part as
 * it is. */
typedef struct { uint64_t parts, blocks, work; } kj_lim;
static kj_lim kj_lim_of(uint64_t n) { const kj_lim l = { 16 + n / 4096, 2 * n + 65536, 64 * n + (1u << 20) }; return l; }
/* the header of the next part against what is left: 0, or -1 when the stream passes a bound */
static int kj_lim_part(kj_lim *l, const kj_head *h) {
    if (!l->parts || h->nblocks > l->blocks) return -1;
    l->parts--; l->blocks -= h->nblocks; return 0;
}
/* Working memory of decoding one part: 132 bytes per block of the picture (the coefficients and the per-block state),
 * the metadata, and a fixed part for the model's tables, the walk and small buffers. The fixed part is a number, not
 * a sizeof: the figure is written in frame headers (core/memneed.c), so it is the same on every platform. It is what
 * the tables took when they were one array (11,797,128 bytes, of which the metadata tables, now freed before the
 * coefficients are coded, were 3.4 MiB), so frames declare what they declared before. */
#define KJ_NEED_FIXED ((uint64_t)11797128 + 10976 + (1u << 16))
typedef char kj_need_covers_model[sizeof(kj_model) + sizeof(kj_hmodel) <= 11797128 + 4096 ? 1 : -1];
typedef char kj_need_covers_walk[sizeof(kj_walk) <= 10976 + 4096 ? 1 : -1];
static uint64_t kj_need_of(uint64_t nblocks, uint64_t nmeta) { return nblocks * 132 + nmeta + KJ_NEED_FIXED; }
/* working memory of kjpg_decompress for this stream of n bytes of file (0: not a valid stream): that of its largest
 * part */
static uint64_t kjpg_need(const uint8_t *in, size_t cn, uint64_t n) {
    uint64_t need = 0; kj_lim lim = kj_lim_of(n);
    for (;;) {
        kj_head h; if (kj_read_head(in, cn, n, &h) || kj_lim_part(&lim, &h)) return 0;
        const uint64_t u = kj_need_of(h.nblocks, h.nmeta);
        if (u > need) need = u;
        if (!h.more) return need;
        in += h.hdr + h.coded; cn -= h.hdr + (size_t)h.coded; n -= h.raw;
    }
}
/* the metadata, then the coefficients of every component: coded (enc) or decoded. probe (the decoder): the frame is
 * read from the metadata just decoded and must have nblocks blocks, the count of the part's header: kjpg_need
 * answered from that count, and every allocation below that follows the picture (the coefficients, nz, dcr: 131
 * bytes per block) is made after the two are known to agree. The other allocations of a decoder are the model and
 * the metadata tables (their sizes are fixed), the walk and the coder (fixed), and the metadata (nmeta, from the
 * header): all in the figure. */
static int kj_code_all(kj_model *M, kj_walk *W, uint8_t *meta, size_t nmeta, int probe, uint64_t nblocks) {
    kj_coder *K = calloc(1, sizeof *K); int ret = -2;
    if (!K) return -2;
    K->M = M; K->F = &W->F; K->coef = W->coef; kj_coder_init(K);
    if (!(M->H = kj_big(sizeof *M->H))) goto done;
    uint32_t hist = 0;
    KJ_CAT(0);
    for (size_t i = 0; i < sizeof kj_prime; i++) { uint8_t b = kj_prime[i]; kj_meta_byte(M, &hist, &b, 0); }
    hist = 0;
    for (size_t i = 0; i < nmeta; i++) kj_meta_byte(M, &hist, &meta[i], 1);
    kj_big_free(M->H, sizeof *M->H); M->H = NULL;                 /* the metadata is done: its tables go before the coefficients' are touched */
    if (probe) {                                                  /* decoder: the frame from the metadata just decoded */
        W->mode = KJ_PROBE; W->s = meta; W->n = nmeta;
        if (kj_walk_run(W) || W->F.nblocks != nblocks) { ret = -1; goto done; }
        if (kj_alloc_coef(W)) goto done;
    }
    kj_frame *F = &W->F;
    for (int ci = 0; ci < F->nc; ci++) {
        const size_t nb = (size_t)F->cp[ci].bw * F->cp[ci].bh;
        K->nz[ci] = calloc(nb, 1); K->dcr[ci] = calloc(nb, sizeof(int16_t));
        if (!K->nz[ci] || !K->dcr[ci]) goto done;
    }
    ret = -1;
    for (int ci = 0; ci < F->nc; ci++)
        for (uint32_t by = 0; by < F->cp[ci].bh; by++) {
            for (uint32_t bx = 0; bx < F->cp[ci].bw; bx++) if (kj_code_block(K, ci, bx, by)) goto done;
            if (M->enc ? M->err : M->err > 8) goto done;          /* encoder: out of room; decoder: the stream ended long ago */
        }
    ret = 0;
done:
    kj_big_free(M->H, sizeof *M->H); M->H = NULL;
    for (int ci = 0; ci < 4; ci++) { free(K->nz[ci]); free(K->dcr[ci]); }
    free(K);
    return ret;
}

/* 0, or -1 when the stream is not valid (or memory ran out); out receives exactly n bytes */
static int kjpg_decompress(const uint8_t *in, size_t cn, uint8_t *out, size_t n) {
    kj_lim lim = kj_lim_of(n);
    for (;;) {
        kj_head h; if (kj_read_head(in, cn, n, &h) || kj_lim_part(&lim, &h)) return -1;
        kj_model *M = kj_big(sizeof *M); uint8_t *meta = malloc((size_t)h.nmeta);
        kj_walk *W = calloc(1, sizeof *W); int ret = -1;
        if (M && meta && W) {
            kj_model_init(M); kj_code_start(M, 0, in + h.hdr, (size_t)h.coded, NULL, 0);
            W->F.limit = h.raw; W->pad = h.pad; W->maxscan = (uint32_t)h.nscan; W->maxwork = lim.work;
            if (!kj_code_all(M, W, meta, (size_t)h.nmeta, 1, h.nblocks)) {
                W->mode = KJ_EMIT; W->s = meta; W->n = (size_t)h.nmeta; W->out = out; W->ocap = (size_t)h.raw;
                W->maxscan = (uint32_t)h.nscan; W->stop = (uint32_t)h.stop; W->pad = h.pad;
                if (!kj_walk_run(W) && W->no == h.raw) { ret = 0; lim.work -= W->work; }
            }
        }
        if (W) kj_free_coef(W);
        free(W); free(meta); kj_big_free(M, sizeof *M);
        if (ret || !h.more) return ret;
        in += h.hdr + h.coded; cn -= h.hdr + (size_t)h.coded; out += h.raw; n -= (size_t)h.raw;
    }
}

/* Reads the image at in (n bytes to the end of the file) and checks that the emitter reproduces it. On success the
 * walk holds the coefficients, meta the bytes outside the scans up to the last scan header (W->nmeta), and W->no is
 * the number of bytes of the input that the coefficients and those bytes stand for. NULL: not coded. */
static kj_walk *kj_plan(const uint8_t *in, size_t n, uint8_t *meta, uint8_t *chk, uint64_t maxblocks, uint64_t maxwork) {
    if (n < 16 || in[0] != 0xFF || in[1] != 0xD8) return NULL;
    kj_walk *W = calloc(1, sizeof *W); if (!W) return NULL;
    W->lim_scan = KJ_ALL; W->maxblocks = maxblocks; W->maxwork = maxwork;
    for (int attempt = 0; attempt < 2; attempt++) {
        W->mode = KJ_INGEST; W->s = in; W->n = n; W->meta = meta; W->F.limit = n; W->pad = -1; W->ref = NULL;
        if (kj_walk_run(W)) break;
        const uint32_t nscan = W->nscan, stop = W->stop; const int pad = W->pad < 0 ? 1 : W->pad; const size_t npre = W->nmeta;
        const kj_frame keep = W->F; const uint64_t work = W->work;
        W->mode = KJ_EMIT; W->s = meta; W->n = npre; W->out = chk; W->ocap = n; W->maxscan = nscan; W->stop = stop; W->pad = pad; W->ref = in;
        const int r = kj_walk_run(W);
        if (!r && !memcmp(chk, in, W->no)) { W->F = keep; W->work = work; W->nscan = nscan; W->nmeta = npre; return W; }
        if (r != -3 || attempt || (!W->bad_scan && !W->bad_mcu)) break;
        W->lim_scan = W->bad_scan; W->lim_mcu = W->bad_mcu;       /* another encoder's bits, or damage: keep what matched */
        kj_free_coef(W);
    }
    kj_free_coef(W); free(W);
    return NULL;
}
/* one part: the planned image and the bytes after it up to plen, coded to out. 0: not coded */
static size_t kj_part(kj_walk *W, const uint8_t *in, size_t plen, int more, uint8_t *meta, uint8_t *out, size_t cap) {
    const size_t nmeta = W->nmeta + (plen - W->no);
    if (cap < 64) return 0;
    kj_model *M = kj_big(sizeof *M); size_t ret = 0;
    if (!M) return 0;
    memcpy(meta + W->nmeta, in + W->no, plen - W->no);
    out[0] = KJ_VERSION; out[1] = (uint8_t)(W->pad | (W->stop != KJ_ALL ? 2 : 0) | (more ? 4 : 0));
    size_t hp = 2;
    hp += kj_putv(out + hp, nmeta); hp += kj_putv(out + hp, W->nscan); hp += kj_putv(out + hp, W->F.nblocks);
    if (W->stop != KJ_ALL) hp += kj_putv(out + hp, W->stop);
    const size_t lenat = hp;
    if (more) { hp += kj_putv(out + hp, plen); hp += 5; }         /* the coded length: five bytes, written below */
    W->F.limit = plen;
    kj_model_init(M); kj_code_start(M, 1, NULL, 0, out + hp, cap - hp);
    if (!kj_code_all(M, W, meta, nmeta, 0, 0)) {
        kj_code_end(M);
        if (!M->err) {
            ret = (size_t)(M->out - out);
            if (more) { uint64_t c = ret - hp; uint8_t *q = out + lenat + kj_putv(out + lenat, plen); for (int i = 0; i < 5; i++) { q[i] = (uint8_t)((c & 127) | (i < 4 ? 128 : 0)); c >>= 7; } }
        }
    }
    kj_big_free(M, sizeof *M);
    return ret;
}
static int kj_probe_first(kj_walk *W, const uint8_t *in, size_t n);
/* The working memory of coding n bytes of JPEG that a caller plans with (core/memneed.c), and the default for mem
 * below. The codec's memory follows the pictures' 8x8 blocks, which the bytes bound only loosely (2 n + 65536 blocks
 * a picture, FORMAT.md 26.1). What it takes: three copies of the file (the bytes outside the scans of the picture
 * being coded and of the one read after it, and the emitter's output for the check), 132 bytes per block of the
 * picture being coded, 128 per block of a picture that follows it in the file, which is read while the first is still
 * held, and the fixed part (kj_need_of). A picture is read only when that stays within mem (kj_enc_blocks). Of the
 * files measured, the photographs the block coder routes here take up to 0.84 of the figure. */
#define KJPG_ENC_NEED(n) (24 * (uint64_t)(n) + ((uint64_t)32 << 20))
static uint64_t kj_enc_blocks(uint64_t mem, uint64_t n) {          /* the blocks that may be held at once */
    const uint64_t fixed = 3 * n + KJ_NEED_FIXED;
    return mem > fixed ? (mem - fixed) / 132 : 0;
}
/* 0: not coded (not a JPEG this codec reproduces, more working memory than mem, no memory, or no room in out: the
 * stream is given up at the block row where it passes cap); else the bytes written to out. The caller decides
 * whether to keep them (kjpg_direct). mem: the working memory the call may take, beyond in and out (KJPG_ENC_NEED(n)
 * is what the block coder's planner counts). A first picture that needs more is refused from its headers, before
 * anything is allocated; a later picture that does not fit beside the one before it is not given a part of its own
 * and is carried as bytes of that part. */
static size_t kjpg_compress(const uint8_t *in, size_t n, uint8_t *out, size_t cap, uint64_t mem) {
    if (n < 16 || n > UINT32_MAX || in[0] != 0xFF || in[1] != 0xD8) return 0;
    const uint64_t room = kj_enc_blocks(mem, n);
    { kj_walk P; if (kj_probe_first(&P, in, n) || P.F.nblocks > room) return 0; }
    uint8_t *meta = malloc(n), *chk = malloc(n); size_t pos = 0, op = 0; kj_lim lim = kj_lim_of(n);
    kj_walk *W = meta && chk ? kj_plan(in, n, meta, chk, room, lim.work) : NULL;
    while (W) {
        lim.parts--; lim.blocks -= W->F.nblocks; lim.work -= W->work;   /* this part's share (a picture has at most 2 n + 65536 blocks, kj_segment) */
        const size_t rem = n - pos; kj_walk *W2 = NULL; uint8_t *m2 = NULL; size_t t = 0; int tries = 0;
        /* another image after this one (a preview, a gain map, a second frame): its own part */
        for (size_t q = W->no; q + 256 <= rem && tries < 16 && lim.parts; q++) {
            if (in[pos + q] != 0xFF || in[pos + q + 1] != 0xD8 || in[pos + q + 2] != 0xFF) continue;
            if (W->F.nblocks > 2 * (uint64_t)q + 65536 || W->work > 64 * (uint64_t)q + (1u << 20)) break;   /* the bounds, for a part of q bytes */
            if (!m2 && !(m2 = malloc(rem))) break;
            tries++;
            const uint64_t mb = room - W->F.nblocks;                /* beside the picture held, and within the stream's bound */
            if ((W2 = kj_plan(in + pos + q, rem - q, m2, chk, mb < lim.blocks ? mb : lim.blocks, lim.work))) { t = q; break; }
        }
        const size_t plen = W2 ? t : rem;
        const size_t z = kj_part(W, in + pos, plen, W2 != NULL, meta, out + op, cap - op);
        kj_free_coef(W); free(W); W = NULL;
        if (!z) { if (W2) { kj_free_coef(W2); free(W2); } free(m2); op = 0; break; }
        op += z; pos += plen;
        if (W2) { free(meta); meta = m2; W = W2; } else free(m2);
    }
#if KJPG_VERIFY
    if (op && (kjpg_decompress(out, op, chk, n) || memcmp(chk, in, n))) op = 0;
#endif
    free(meta); free(chk);
    return op;
}

/* The working memory of coding the first picture of a JPEG file of n bytes, from its headers up to the first scan
 * (0: no frame this codec reads): the decoder's figure for it, and the encoder's two copies of the file. The block
 * coder asks before it starts when the call has a memory limit (core/blocks.c): the figure follows the picture's
 * blocks, which the size of the file bounds only loosely (2 n + 65536 blocks, FORMAT.md 26.1). */
static int kj_probe_first(kj_walk *W, const uint8_t *in, size_t n) {   /* the frame of the first picture, from its headers; 0 or -1 */
    memset(W, 0, sizeof *W);
    W->mode = KJ_PROBE; W->s = in; W->n = n; W->maxscan = 1; W->F.limit = n;
    return kj_walk_run(W);
}
static uint64_t kjpg_frame_need(const uint8_t *in, size_t n) {
    kj_walk W;                                                    /* on the stack (11 KB): the answer must not depend on an allocation */
    const uint64_t nb = kj_probe_first(&W, in, n) ? 0 : W.F.nblocks;
    return nb ? kj_need_of(nb, n) + 2 * (uint64_t)n : 0;
}

/* 1 when every quantisation table the first picture's components use is all ones (what the IJG encoder writes at
 * quality 100), from the headers up to the first scan. The block coder's gate at ultra leaves such a file to the
 * normal path (core/blocks.c, with the reason). Headers only; the same on every thread count. */
static int kjpg_q_ones(const uint8_t *in, size_t n) {
    kj_walk W;
    if (kj_probe_first(&W, in, n) || W.F.nc < 1) return 0;
    for (int i = 0; i < W.F.nc; i++)
        for (int k = 0; k < 64; k++) if (W.F.mq[W.F.cp[i].tq & 3][k] != 1) return 0;
    return 1;
}

/* 1 when the file's headers, up to its first scan, define a restart interval. The block coder's gate at ultra
 * (core/blocks.c): cheap, from the first segments only, and the same on every thread count. */
static int kjpg_has_restart(const uint8_t *in, size_t n) {
    size_t p = 2; int ri = 0;
    if (n < 4 || in[0] != 0xFF || in[1] != 0xD8) return 0;
    while (p + 4 <= n) {
        if (in[p] != 0xFF) return 0;
        const int m = in[p + 1];
        if (m == 0xFF) { p++; continue; }                             /* fill byte */
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { p += 2; continue; }
        if (m == 0xD9) return 0;
        const size_t l = (size_t)in[p + 2] << 8 | in[p + 3];
        if (l < 2 || l > n - p - 2) return 0;
        if (m == 0xDD && l >= 4) ri = in[p + 4] << 8 | in[p + 5];
        if (m == 0xDA) return ri > 0;
        p += 2 + l;
    }
    return 0;
}

/* The direct path of a route (core/blocks.c at ultra; a container route applies the same test to a stored stream):
 * may a kjpg stream of kz bytes for n bytes of JPEG be kept, and the general coder not run on those bytes?
 * ref is the size of the same bytes through the quick reference, the fast LZ coder (KJPG_REF_CODEC at
 * KJPG_REF_LEVEL), taken as n when it is larger or fails. Yes only when both hold:
 *   ref >= 95% of n (kjpg_try): the reference finds almost nothing, as in a photograph. A JPEG that LZ shortens
 *     (flat or synthetic content, whose Huffman data repeats) is one the general model can code far below the
 *     reference (down to 34% of it on generated gradients and tiles), and on files of 1.5 to 2.3 KB it beat kjpg by
 *     up to 24%;
 *   kz <= 78% of ref: among the 174 files measured with ref >= 95% of n (the 296 of the JPEG corpus and 50
 *     generated smooth pictures, benchmark/jpeg/bar.py) the general coder at ultra was never below 85.3% of ref
 *     (next lowest 93.0%), so a stream at 78% or less is smaller than what that coder would have written, with 7
 *     points to spare. The 36 corpus files with a restart interval that meet the first condition are at 59% to 76%.
 * When the answer is no, the caller codes the bytes the general way alone, as if the codec did not exist. The first
 * condition does not need the stream, so the caller asks it (kjpg_try) before it runs the codec: a block that fails
 * it costs the reference pass and nothing more (0.45% of the general coder's time on such a block; a quarter of
 * that where kjpg_lost, below, settles it). (Coding such a block both ways and keeping the smaller saved 22 to
 * 25% on 12 corpus files and doubled their encode time, with more memory than the general coder alone: not at
 * ultra.) A block that passes the first condition and fails the second has cost the codec's coding pass for nothing:
 * none of the 48 corpus files with a restart interval; tests/jpeg/damaged_rst_number.jpg, where the codec stops at
 * the damage, and a generated quality-100 4:4:4 picture. */
#ifndef KJPG_DIRECT_BAR_PCT
#define KJPG_DIRECT_BAR_PCT 78   /* 0 (measurement builds): never direct, so that both sizes are known for every block */
#endif
#define KJPG_DIRECT_REF_PCT 95
#define KJPG_REF_CODEC R_LZH
#define KJPG_REF_LEVEL 3
static inline int kjpg_try(size_t ref, size_t n) { return (uint64_t)ref * 100 >= (uint64_t)n * KJPG_DIRECT_REF_PCT; }
/* The first condition, lost before the whole reference is known. The caller, on a block of KJPG_QUICK_MIN bytes or
 * more, first runs the reference coder over the block's first quarter alone (q bytes, giving refq). When that
 * quarter coded and the other three taken as they are come to less than 92% of n, the reference of the whole block
 * would be under 95% of n, and the whole pass is not run: the block goes the general way, as it would have. On the
 * six corpus files this applies to (logos of 85 to 115 KB that the reference brings to 64 to 77%) the count is 89.0
 * to 90.1%, and the pass over them is a quarter as long. The 3 points between 92 and 95 are for the reference coder,
 * which over the whole block need not code the first quarter as it does alone (the two differed by up to 1.3% of n
 * on these files). In every other case the whole pass runs as before: ref and all that is decided from it are the
 * same, for a quarter more of the reference pass (under 0.1% of the work on a file that goes on to the codec). */
#define KJPG_QUICK_MIN (64u << 10)
#define KJPG_QUICK_PCT 92
static inline int kjpg_lost(size_t refq, size_t q, size_t n) {
    return refq && refq < q && q < n && (uint64_t)(refq + (n - q)) * 100 < (uint64_t)n * KJPG_QUICK_PCT;
}
/* the largest stream that meets the second condition: given to the codec as its room, a stream above the bar is
 * given up at the block row where it gets there and is not decoded for the check (it would be dropped anyway) */
static inline size_t kjpg_direct_room(size_t ref) { return (size_t)((uint64_t)ref * KJPG_DIRECT_BAR_PCT / 100); }
static inline int kjpg_direct(size_t kz, size_t ref, size_t n) {
    return kjpg_try(ref, n) && (uint64_t)kz * 100 <= (uint64_t)ref * KJPG_DIRECT_BAR_PCT;
}

#ifdef KJPG_TRACK
#undef malloc
#undef calloc
#undef free
#endif

#ifdef KOLMO_CODEC_REGISTRY
/* the codec table carries the name only, as for GR6+: a graph leaf may name any codec that has a decompress function
 * there (transforms/graph.c has no allow-list), which would run kjpg in any mode and outside the memory the frame
 * declares (core/memneed.c). The block coder calls kjpg_compress (core/blocks.c) and the block decoder kjpg_decompress
 * (core/decode.c); a container route calls the same entry points and accounts for kjpg_need itself. */
static const kolmo_codec codec_kjpg = { C_KJPG, "kjpg", NULL, NULL, NULL, NULL };
#endif

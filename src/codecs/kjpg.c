/* Codec 52: kjpg, lossless recompression of JPEG files (DCT, Huffman coded: baseline, extended sequential and
 * progressive, 8-bit, 1-4 components, any sampling, restart intervals, several scans).
 *
 * The encoder walks the marker segments, Huffman-decodes every scan into quantised DCT coefficients, and codes the
 * coefficients with an adaptive binary range coder under mixed context models: per block the number of non-zero
 * coefficients of the 7x7 interior, the interior in zigzag order, the first row and the first column (each predicted
 * from the neighbouring block across the shared pixel edge), then the DC (predicted from the pixel gradients of the
 * blocks above and to the left). Contexts come from the same coefficient in the blocks above, left, above-left and
 * above-right, from the coefficients already coded in the block, and from the block at the same place in the earlier
 * component. All arithmetic is integer, so every platform codes the same bytes. Everything that is not entropy-coded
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
 * Stream: version u8 (1) | flags u8 (bit 0: pad bit value, bit 1: the last scan stops early) | varints: metadata
 *         bytes, scans coded, blocks of the frame (all components), [MCUs of the last scan, when it stops early] |
 *         range-coded metadata, then coefficients (component by component, blocks in raster order).
 * Entry points: kjpg_compress, kjpg_decompress, kjpg_need (the decoder's working memory, from the stream header).
 * A container route (PDF DCTDecode streams) calls the same three on the stored stream bytes.
 * Original code; nothing copied from Lepton, packJPG, brunsli, libjxl or paq8px. The scan emitter follows the
 * documented behaviour of the IJG encoder so that its output is reproduced.
 * Part of the single translation unit built from src/kolmo.c; it uses nothing from the other parts. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef KJPG_VERIFY
#define KJPG_VERIFY 1
#endif
#define KJ_VERSION 1
#define KJPG_MIN 128                    /* bytes below which a block is not tried */
#define KJPG_MAX_BLOCKS (1u << 24)      /* 8x8 blocks of a frame, all components (about 2.1 GiB of working memory) */
#define KJ_ALL UINT32_MAX
#ifdef KJPG_RESEARCH                   /* benchmark/jpeg/kjpg_tool.c: knobs and a cost breakdown */
static int kj_P[64];
static double kj_cost[16]; static int kj_cat;
#define KJ_KNOB(i, d) (kj_P[i])
#define KJ_CAT(c) (kj_cat = (c))
#else
#define KJ_KNOB(i, d) (d)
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
    kj_frame F; int16_t *coef[4]; int mode;
    const uint8_t *s; size_t n;
    uint8_t *meta; size_t nmeta;                                  /* ingest: bytes outside the scans, up to the last scan header */
    uint8_t *out; size_t no, ocap;                                /* emit */
    uint32_t nscan, maxscan, stop; int pad;
    uint32_t lim_scan, lim_mcu;                                   /* ingest: read lim_mcu MCUs of scan lim_scan and stop (0: stop before it) */
    const uint8_t *ref; uint32_t bad_scan, bad_mcu;               /* emit: the input, to compare with; where the first difference shows */
    uint64_t work;
} kj_walk;
static void kj_free_coef(kj_walk *W) { for (int i = 0; i < 4; i++) { free(W->coef[i]); W->coef[i] = NULL; } }
static int kj_alloc_coef(kj_walk *W) {
    for (int i = 0; i < W->F.nc; i++) {
        const size_t nb = (size_t)W->F.cp[i].bw * W->F.cp[i].bh;
        if (!(W->coef[i] = calloc(nb ? nb : 1, 64 * sizeof(int16_t)))) { kj_free_coef(W); return -1; }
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
        if (!had_sof && F->sof >= 0 && W->mode == KJ_INGEST && kj_alloc_coef(W)) return -2;
        if (r != 1) continue;
        if (W->mode == KJ_INGEST && W->nscan == W->lim_scan && !W->lim_mcu) break;
        if (!F->have_mq) { memcpy(F->mq, F->q, sizeof F->mq); F->have_mq = 1; }
        if (W->mode == KJ_PROBE) return 0;
        work += kj_scan_mcus(F);
        if (work > 64 * F->limit + (1u << 20)) { if (W->mode == KJ_INGEST) break; return -1; }   /* bounds the decoder's time */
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
typedef struct { uint16_t p; uint8_t n, pad; } kj_ctr;             /* p ^ 0x8000 = P(1) in 1/65536, n = updates (rate 1 / (n + 1.5)) */
enum { KJ_NN = 12,                                                /* magnitude nodes: zero flag, then "longer than i bits" */
       KJ_NI = 8,                                                 /* mixer inputs at most (the last is the bias) */
       KJ_DN = 18 };                                              /* DC residual nodes */
#define KJ_W0 (KJ_KNOB(0, 22000))                                  /* initial weight (16.16), stored weights are offsets from it */
typedef struct {
    int enc; uint32_t x1, x2, x; const uint8_t *in, *end; uint8_t *out, *oend; int err;
    int16_t st[4096], sq[4096]; uint16_t dt[256];
    /* metadata bytes: orders 1-3, hashed with the bit position */
    kj_ctr h1[1 << 16], h2[1 << 18], h3[1 << 18]; int32_t hw[256][4];
    /* interior */
    kj_ctr nz0[2][51][64], nz1[2][11][11][64], nz2[3][51][64]; int32_t nzw[2][6][KJ_NI];
    kj_ctr i0[2][49][12][12][KJ_NN], i1[2][49][8][8][KJ_NN], i2[2][49][8][6][KJ_NN], i3[2][49][8][8][KJ_NN],
           i4[2][12][4][8][KJ_NN], i5[2][49][12][KJ_NN], i6[3][49][KJ_NN];
    int32_t iw[2][12][KJ_NN][KJ_NI];
    kj_ctr isg[2][49][3][3], ima[2][8][16][16];
    /* first row and first column */
    kj_ctr ec0[2][2][12][9][8], ec1[2][2][9][9][8]; int32_t ecw[2][2][3][KJ_NI];
    kj_ctr e0[2][14][16][8][KJ_NN], e1[2][14][12][8][KJ_NN], e2[2][14][8][8][KJ_NN], e3[2][14][8][8][KJ_NN], e4[2][14][33][KJ_NN], e5[3][14][KJ_NN];
    int32_t ew[2][16][KJ_NN][KJ_NI];
    kj_ctr esg[2][14][3][8], ema[2][14][16][16];
    /* DC */
    kj_ctr d0[2][20][KJ_DN], d1[2][12][12][KJ_DN], d2[2][12][6][KJ_DN], d3[3][12][KJ_DN], d4[2][33][KJ_DN]; int32_t dw[2][8][KJ_DN][KJ_NI];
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
}
/* one bit under a single counter */
static inline int kj_bit1(kj_model *M, kj_ctr *c, int bit) {
    int p = (c->p ^ 0x8000) >> 4; p = p < 1 ? 1 : p > 4094 ? 4094 : p;
    bit = kj_code(M, p, bit); kj_upd(M, c, bit, KJ_KNOB(1, 250)); return bit;
}
/* one bit under n counters mixed in the logistic domain by the weight set w (n + 1 weights, the last for the bias) */
static inline int kj_mix(kj_model *M, kj_ctr **c, int n, int32_t *w, int bit) {
    int st[KJ_NI]; int64_t dot = 0;
    for (int i = 0; i < n; i++) { st[i] = M->st[(c[i]->p ^ 0x8000) >> 4]; dot += (int64_t)(w[i] + KJ_W0) * st[i]; }
    dot += (int64_t)w[n] * 256;
    int d = (int)(dot >> 16); d = d > 2047 ? 2047 : d < -2047 ? -2047 : d;
    int p = M->sq[d + 2048]; p = p < 1 ? 1 : p > 4094 ? 4094 : p;
    bit = kj_code(M, p, bit);
    const int err = ((bit << 12) - p) * KJ_KNOB(2, 10);
    for (int i = 0; i < n; i++) { w[i] += (st[i] * err + 0x4000) >> 15; kj_upd(M, c[i], bit, KJ_KNOB(3, 250)); }
    w[n] += (256 * err + 0x4000) >> 15;
    return bit;
}
/* a magnitude under n context sets (c[i]: KJ_NN counters) and weight sets w[node]: zero flag (unless nz), bit length in
 * unary, then the bits below the top one under ma[length][position]. Returns the magnitude (at most 32767). */
static inline int kj_mag(kj_model *M, kj_ctr **cs, int n, int32_t (*w)[KJ_NI], kj_ctr (*ma)[16], int a, int nz) {
    kj_ctr *c[KJ_NI]; int e;
    if (!nz) {
        for (int i = 0; i < n; i++) c[i] = cs[i];
        if (!kj_mix(M, c, n, w[0], a != 0)) return 0;
    }
    e = M->enc ? kj_bitlen((uint32_t)a) : 0;
    int ee = 1;
    for (; ee < 15; ee++) {
        const int nd = ee < KJ_NN ? ee : KJ_NN - 1;
        for (int i = 0; i < n; i++) c[i] = cs[i] + nd;
        if (!kj_mix(M, c, n, w[nd], e > ee)) break;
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
    uint8_t *nz[4];                                               /* per block: interior count, row count << 4 | column count */
    uint8_t *nze[4];
    int16_t *dcr[4];                                              /* per block: the DC residual (clamped) */
    uint8_t ik[49], iu[49], il[49], id[49];                       /* interior positions in zigzag order: index, and of the ones above / left / diagonal (0: none) */
    uint8_t iz[64];
} kj_coder;
static void kj_coder_init(kj_coder *K) {
    for (int k = 0; k < 64; k++) K->iz[kj_zz[k]] = (uint8_t)k;
    int n = 0;
    for (int k = 1; k < 64; k++) {
        const int r = kj_zz[k] >> 3, c = kj_zz[k] & 7; if (!r || !c) continue;
        K->ik[n] = (uint8_t)k; K->iu[n] = r > 1 ? K->iz[(r - 1) * 8 + c] : 0; K->il[n] = c > 1 ? K->iz[r * 8 + c - 1] : 0;
        K->id[n] = r > 1 && c > 1 ? K->iz[(r - 1) * 8 + c - 1] : 0; n++;
    }
}
static inline int kj_sgn(int v) { return v > 0 ? 1 : v < 0 ? 2 : 0; }
/* signed bucket of a prediction: 0 none/zero .. 16 positive magnitudes, 17..32 negative */
static inline int kj_sbk(int v) { const int b = kj_bk((uint32_t)kj_abs(v), 16); return !v ? 0 : v > 0 ? b : 16 + b; }

/* one block of component ci at (bx, by): coded from, or decoded into, its coefficients. Returns -1 on a value that
 * cannot occur (decoder only). */
static int kj_code_block(kj_coder *K, int ci, uint32_t bx, uint32_t by) {
    kj_model *M = K->M; kj_frame *F = K->F; const kj_comp *cp = &F->cp[ci];
    const int enc = M->enc, cls = ci > 0, c3 = ci > 2 ? 2 : ci;
    const size_t bi = (size_t)by * cp->bw + bx;
    int16_t *z = K->coef[ci] + bi * 64;
    const int16_t *A = by ? z - (size_t)cp->bw * 64 : NULL, *L = bx ? z - 64 : NULL;
    const int16_t *AL = A && L ? A - 64 : NULL, *AR = A && bx + 1 < cp->bw ? A + 64 : NULL;
    const uint16_t *q = F->mq[cp->tq];
    /* the block at the same place in the component before (the first component for the second) */
    const int16_t *X = NULL; size_t xi = 0; int xc = 0;
    if (ci > 0) {
        xc = ci - 1; const kj_comp *xp = &F->cp[xc];
        uint32_t x0 = (uint32_t)((uint64_t)bx * xp->h / cp->h), y0 = (uint32_t)((uint64_t)by * xp->v / cp->v);
        if (x0 >= xp->bw) x0 = xp->bw - 1;
        if (y0 >= xp->bh) y0 = xp->bh - 1;
        xi = (size_t)y0 * xp->bw + x0; X = K->coef[xc] + xi * 64;
    }
    uint8_t *nzb = K->nz[ci], *nzeb = K->nze[ci];
    kj_ctr *cs[KJ_NI];

    /* ---- the number of non-zero coefficients in the 7x7 interior */
    KJ_CAT(1);
    int nz77 = 0;
    if (enc) for (int i = 0; i < 49; i++) nz77 += z[K->ik[i]] != 0;
    {
        const int nA = A ? nzb[bi - cp->bw] : -1, nL = L ? nzb[bi - 1] : -1;
        const int avg = nA >= 0 && nL >= 0 ? (nA + nL + 1) / 2 : nA >= 0 ? nA : nL >= 0 ? nL : 50;
        const int bA = nA < 0 ? 10 : kj_bk((uint32_t)nA, 9), bL = nL < 0 ? 10 : kj_bk((uint32_t)nL, 9);
        const int nX = X ? K->nz[xc][xi] : (AL ? (nzb[bi - cp->bw - 1] + (AR ? nzb[bi - cp->bw + 1] : nzb[bi - cp->bw - 1]) + 1) / 2 : 50);
        int node = 1;
        for (int i = 5; i >= 0; i--) {
            cs[0] = &M->nz0[cls][avg][node]; cs[1] = &M->nz1[cls][bA][bL][node]; cs[2] = &M->nz2[c3][nX][node];
            const int bit = kj_mix(M, cs, 3, M->nzw[cls][5 - i], enc ? (nz77 >> i) & 1 : 0);
            node = node * 2 + bit;
        }
        if (!enc) nz77 = node - 64;
        if (nz77 > 49) return -1;
        nzb[bi] = (uint8_t)nz77;
    }
    /* ---- the interior, zigzag order, until the count is used up */
    {
        int left = nz77, zrun = 0, prev = 0, esum = 0;
        const int nzb10 = kj_bk((uint32_t)nz77, 11);
        (void)nzb10;
        for (int i = 0; i < 49 && left > 0; i++) {
            const int k = K->ik[i];
            const int a = A ? kj_abs(A[k]) : 0, l = L ? kj_abs(L[k]) : 0, al = AL ? kj_abs(AL[k]) : 0, ar = AR ? kj_abs(AR[k]) : 0;
            const int s = A && L ? 3 * (a + l) + al + ar : A ? 6 * a + 2 * ar : 8 * l;
            const int m1 = kj_bk((uint32_t)(s + 1) >> 2, 11);
            const int u = K->iu[i] ? kj_abs(z[K->iu[i]]) : 0, lf = K->il[i] ? kj_abs(z[K->il[i]]) : 0, dg = K->id[i] ? kj_abs(z[K->id[i]]) : 0;
            const int x = X ? kj_abs(X[k]) : 0;
            const int lb = kj_bk((uint32_t)left, 11);
            KJ_CAT(2);
            cs[0] = M->i0[cls][i][m1][lb];
            cs[1] = M->i1[cls][i][kj_b8((uint32_t)u)][kj_b8((uint32_t)lf)];
            cs[2] = M->i2[cls][i][kj_b8((uint32_t)x)][m1 > 5 ? 5 : m1];
            cs[3] = M->i3[cls][i][kj_b8((uint32_t)a)][kj_b8((uint32_t)l)];
            cs[4] = M->i4[cls][lb][zrun > 3 ? 3 : zrun][kj_b8((uint32_t)prev)];
            cs[5] = M->i5[cls][i][kj_bk((uint32_t)(esum + dg), 11)];
            cs[6] = M->i6[c3][i];
            const int v = z[k];
            const int forced = left == 49 - i;                    /* as many positions as coefficients left: all non-zero */
            const int mag = kj_mag(M, cs, 7, M->iw[cls][m1], M->ima[cls][((kj_zz[k] >> 3) + (kj_zz[k] & 7)) >> 1], kj_abs(v), forced);
            if (!mag) { if (!enc) z[k] = 0; zrun++; prev = 0; continue; }
            KJ_CAT(3);
            const int neg = kj_bit1(M, &M->isg[cls][i][A ? kj_sgn(A[k]) : 0][L ? kj_sgn(L[k]) : 0], v < 0);
            if (!enc) z[k] = (int16_t)(neg ? -mag : mag);
            left--; zrun = 0; prev = mag; esum += mag;
        }
        if (left) return -1;
    }
    /* ---- the first row (horizontal frequencies, edge shared with the block above) and the first column */
    int32_t f[64], fn[64];
    kj_deq(z, q, f);                                              /* interior known; the edges are zero (decoder) or skipped below */
    int nzrc = 0;
    for (int e = 0; e < 2; e++) {
        const int16_t *N = e ? L : A, *O = e ? A : L;             /* the neighbour across the edge, and the other one */
        int cnt = 0;
        if (enc) for (int j = 1; j < 8; j++) cnt += z[K->iz[e ? j * 8 : j]] != 0;
        KJ_CAT(4);
        {
            const int nN = N ? (e ? nzeb[bi - 1] & 15 : nzeb[bi - cp->bw] >> 4) : 8, nO = O ? (e ? nzeb[bi - cp->bw] & 15 : nzeb[bi - 1] >> 4) : 8;
            const int nX = X ? (e ? K->nze[xc][xi] & 15 : K->nze[xc][xi] >> 4) : 8;
            int node = 1;
            for (int i = 2; i >= 0; i--) {
                cs[0] = &M->ec0[cls][e][kj_bk((uint32_t)nz77, 11)][nN][node]; cs[1] = &M->ec1[cls][e][nO][nX][node];
                const int bit = kj_mix(M, cs, 2, M->ecw[cls][e][2 - i], enc ? (cnt >> i) & 1 : 0);
                node = node * 2 + bit;
            }
            if (!enc) cnt = node - 8;
        }
        nzrc = nzrc << 4 | cnt;
        if (N) kj_deq(N, q, fn);
        int left = cnt, prev = 0;
        for (int j = 1; j < 8 && left > 0; j++) {
            const int nat = e ? j * 8 : j, k = K->iz[nat], ei = e * 7 + j - 1;
            int pred = 0, hasp = 0;
            if (N) {                                              /* continuity of the frequency-j component across the edge */
                int64_t g = 0, h = 0;
                if (KJ_KNOB(4, 0)) {                              /* half a sample past the edge: c(v) (-1)^v and c(v) */
                    for (int v = 0; v < 8; v++) g += (int64_t)(e ? fn[j * 8 + v] : fn[v * 8 + j]) * (v ? (v & 1 ? -4096 : 4096) : 2896);
                    for (int v = 1; v < 8; v++) h += (int64_t)(e ? f[j * 8 + v] : f[v * 8 + j]) * 4096;
                } else {
                    for (int v = 0; v < 8; v++) g += (int64_t)(e ? fn[j * 8 + v] : fn[v * 8 + j]) * kj_B[v][7];
                    for (int v = 1; v < 8; v++) h += (int64_t)(e ? f[j * 8 + v] : f[v * 8 + j]) * kj_B[v][0];
                }
                const int64_t pv = kj_rdiv(g - h, (int64_t)2896 * (q[k] ? q[k] : 1));
                pred = pv > 2047 ? 2047 : pv < -2047 ? -2047 : (int)pv; hasp = 1;
            }
            const int a = N ? kj_abs(N[k]) : 0, o = O ? kj_abs(O[k]) : 0, x = X ? kj_abs(X[k]) : 0;
            const int in1 = kj_abs(z[K->iz[e ? j * 8 + 1 : 8 + j]]), in2 = kj_abs(z[K->iz[e ? j * 8 + 2 : 16 + j]]);
            const int pb = hasp ? kj_bk((uint32_t)kj_abs(pred), 14) : 15;
            const int m1 = kj_bk((uint32_t)(N && O ? a + o : 2 * (a + o)), 11);
            KJ_CAT(5);
            cs[0] = M->e0[cls][ei][pb][left];
            cs[1] = M->e1[cls][ei][m1][kj_b8((uint32_t)prev)];
            cs[2] = M->e2[cls][ei][kj_b8((uint32_t)(in1 * 2 + in2))][kj_b8((uint32_t)x)];
            cs[3] = M->e3[cls][ei][kj_b8((uint32_t)a)][kj_b8((uint32_t)o)];
            cs[4] = M->e4[cls][ei][hasp ? kj_sbk(pred) : 0];
            cs[5] = M->e5[c3][ei];
            const int v = z[k];
            const int mag = kj_mag(M, cs, 6, M->ew[cls][pb], M->ema[cls][ei], kj_abs(v), left == 8 - j);
            if (!mag) { if (!enc) z[k] = 0; prev = 0; continue; }
            KJ_CAT(6);
            const int neg = kj_bit1(M, &M->esg[cls][ei][kj_sgn(pred)][hasp ? kj_bk((uint32_t)kj_abs(pred), 7) : 0], v < 0);
            if (!enc) z[k] = (int16_t)(neg ? -mag : mag);
            left--; prev = mag;
        }
        if (left) return -1;
    }
    nzeb[bi] = (uint8_t)nzrc;
    /* ---- the DC, predicted from the pixel gradients across the edges to the blocks above and to the left */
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
        const int act = kj_bk((uint32_t)(nz77 + (nzrc >> 4) + (nzrc & 15)), 11);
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
        if (kj_mix(M, c, 5, M->dw[cls][ub][0], r != 0)) {
            int e = enc ? kj_bitlen((uint32_t)kj_abs(r)) : 0, ee = 1;
            for (; ee < 17; ee++) { for (int i = 0; i < 5; i++) c[i] = cs[i] + ee; if (!kj_mix(M, c, 5, M->dw[cls][ub][ee], e > ee)) break; }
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

/* the metadata bytes: a typical header, seen by the model before the first byte is coded */
static const uint8_t kj_prime[] = {
#include "kjpg_prime.inc"
};
static inline uint32_t kj_h(uint32_t a, uint32_t b) { uint32_t h = a * 0x9E3779B1u + b * 0x85EBCA6Bu; return h ^ h >> 15; }
static void kj_meta_byte(kj_model *M, uint32_t *hist, uint8_t *b, int code) {
    const uint32_t c1 = *hist & 255, c2 = *hist & 0xffff, c3 = *hist & 0xffffff;
    int node = 1;
    for (int i = 7; i >= 0; i--) {
        kj_ctr *c[3] = { &M->h1[c1 << 8 | (uint32_t)node], &M->h2[kj_h(c2, (uint32_t)node) & 0x3ffff], &M->h3[kj_h(c3 + 0x1000000u, (uint32_t)node) & 0x3ffff] };
        int bit = (*b >> i) & 1;
        if (code) bit = kj_mix(M, c, 3, M->hw[node], bit);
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
    if (!h->nscan || h->nscan >= KJ_ALL || h->nmeta > h->raw || h->nmeta < 4 || h->nblocks > 2 * h->raw + 65536 || h->nblocks > KJPG_MAX_BLOCKS) return -1;
    h->hdr = p; return 0;
}
/* working memory of kjpg_decompress for this stream of n bytes of file (0: not a valid stream): coefficients,
 * per-block state, the model and the metadata of its largest part */
static uint64_t kjpg_need(const uint8_t *in, size_t cn, uint64_t n) {
    uint64_t need = 0;
    for (;;) {
        kj_head h; if (kj_read_head(in, cn, n, &h)) return 0;
        const uint64_t u = h.nblocks * 132 + h.nmeta + sizeof(kj_model) + sizeof(kj_walk) + (1u << 16);
        if (u > need) need = u;
        if (!h.more) return need;
        in += h.hdr + h.coded; cn -= h.hdr + (size_t)h.coded; n -= h.raw;
    }
}
/* the metadata, then the coefficients of every component: coded (enc) or decoded */
static int kj_code_all(kj_model *M, kj_walk *W, uint8_t *meta, size_t nmeta, int probe) {
    kj_coder *K = calloc(1, sizeof *K); int ret = -2;
    if (!K) return -2;
    K->M = M; K->F = &W->F; K->coef = W->coef; kj_coder_init(K);
    uint32_t hist = 0;
    KJ_CAT(0);
    for (size_t i = 0; i < sizeof kj_prime; i++) { uint8_t b = kj_prime[i]; kj_meta_byte(M, &hist, &b, 0); }
    hist = 0;
    for (size_t i = 0; i < nmeta; i++) kj_meta_byte(M, &hist, &meta[i], 1);
    if (probe) {                                                  /* decoder: the frame from the metadata just decoded */
        W->mode = KJ_PROBE; W->s = meta; W->n = nmeta;
        if (kj_walk_run(W)) { ret = -1; goto done; }
        if (kj_alloc_coef(W)) goto done;
    }
    kj_frame *F = &W->F;
    for (int ci = 0; ci < F->nc; ci++) {
        const size_t nb = (size_t)F->cp[ci].bw * F->cp[ci].bh;
        K->nz[ci] = calloc(nb, 1); K->nze[ci] = calloc(nb, 1); K->dcr[ci] = calloc(nb, sizeof(int16_t));
        if (!K->nz[ci] || !K->nze[ci] || !K->dcr[ci]) goto done;
    }
    ret = -1;
    for (int ci = 0; ci < F->nc; ci++)
        for (uint32_t by = 0; by < F->cp[ci].bh; by++) {
            for (uint32_t bx = 0; bx < F->cp[ci].bw; bx++) if (kj_code_block(K, ci, bx, by)) goto done;
            if (M->err > 8) goto done;                            /* decoder: the stream ended long ago */
        }
    ret = 0;
done:
    for (int ci = 0; ci < 4; ci++) { free(K->nz[ci]); free(K->nze[ci]); free(K->dcr[ci]); }
    free(K);
    return ret;
}

/* 0, or -1 when the stream is not valid (or memory ran out); out receives exactly n bytes */
static int kjpg_decompress(const uint8_t *in, size_t cn, uint8_t *out, size_t n) {
    for (;;) {
        kj_head h; if (kj_read_head(in, cn, n, &h)) return -1;
        kj_model *M = calloc(1, sizeof *M); uint8_t *meta = malloc((size_t)h.nmeta);
        kj_walk *W = calloc(1, sizeof *W); int ret = -1;
        if (M && meta && W) {
            kj_model_init(M); kj_code_start(M, 0, in + h.hdr, (size_t)h.coded, NULL, 0);
            W->F.limit = h.raw; W->pad = h.pad; W->maxscan = (uint32_t)h.nscan;
            if (!kj_code_all(M, W, meta, (size_t)h.nmeta, 1) && W->F.nblocks == h.nblocks) {
                W->mode = KJ_EMIT; W->s = meta; W->n = (size_t)h.nmeta; W->out = out; W->ocap = (size_t)h.raw;
                W->maxscan = (uint32_t)h.nscan; W->stop = (uint32_t)h.stop; W->pad = h.pad;
                if (!kj_walk_run(W) && W->no == h.raw) ret = 0;
            }
        }
        if (W) kj_free_coef(W);
        free(W); free(meta); free(M);
        if (ret || !h.more) return ret;
        in += h.hdr + h.coded; cn -= h.hdr + (size_t)h.coded; out += h.raw; n -= (size_t)h.raw;
    }
}

/* Reads the image at in (n bytes to the end of the file) and checks that the emitter reproduces it. On success the
 * walk holds the coefficients, meta the bytes outside the scans up to the last scan header (W->nmeta), and W->no is
 * the number of bytes of the input that the coefficients and those bytes stand for. NULL: not coded. */
static kj_walk *kj_plan(const uint8_t *in, size_t n, uint8_t *meta, uint8_t *chk) {
    if (n < 16 || in[0] != 0xFF || in[1] != 0xD8) return NULL;
    kj_walk *W = calloc(1, sizeof *W); if (!W) return NULL;
    W->lim_scan = KJ_ALL;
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
    kj_model *M = calloc(1, sizeof *M); size_t ret = 0;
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
    if (!kj_code_all(M, W, meta, nmeta, 0)) {
        kj_code_end(M);
        if (!M->err) {
            ret = (size_t)(M->out - out);
            if (more) { uint64_t c = ret - hp; uint8_t *q = out + lenat + kj_putv(out + lenat, plen); for (int i = 0; i < 5; i++) { q[i] = (uint8_t)((c & 127) | (i < 4 ? 128 : 0)); c >>= 7; } }
        }
    }
    free(M);
    return ret;
}
/* 0: not coded (not a JPEG this codec reproduces, or no memory); else the bytes written to out. The caller compares
 * the size with its own coding and keeps the smaller. */
static size_t kjpg_compress(const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    if (n < 16 || n > UINT32_MAX || in[0] != 0xFF || in[1] != 0xD8) return 0;
    uint8_t *meta = malloc(n), *chk = malloc(n); size_t pos = 0, op = 0;
    kj_walk *W = meta && chk ? kj_plan(in, n, meta, chk) : NULL;
    while (W) {
        const size_t rem = n - pos; kj_walk *W2 = NULL; uint8_t *m2 = NULL; size_t t = 0; int tries = 0;
        /* another image after this one (a preview, a gain map, a second frame): its own part */
        for (size_t q = W->no; q + 256 <= rem && tries < 16; q++) {
            if (in[pos + q] != 0xFF || in[pos + q + 1] != 0xD8 || in[pos + q + 2] != 0xFF) continue;
            if (W->F.nblocks > 2 * (uint64_t)q + 65536 || W->work > 64 * (uint64_t)q + (1u << 20)) break;   /* the bounds, for a part of q bytes */
            if (!m2 && !(m2 = malloc(rem))) break;
            tries++;
            if ((W2 = kj_plan(in + pos + q, rem - q, m2, chk))) { t = q; break; }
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

#ifdef KOLMO_CODEC_REGISTRY
/* the codec table: the block coder calls kjpg_compress itself (core/blocks.c); a container route may go through
 * codec_compress(x, C_KJPG, ...) / codec_decompress with a stored DCT stream */
static size_t kjpg_block_bound(size_t n) { return n + n / 8 + 1024; }
static size_t kjpg_block_compress(codec_ctx *x, int level, const uint8_t *in, size_t n, uint8_t *out, size_t cap) { (void)x; (void)level; return kjpg_compress(in, n, out, cap); }
static int kjpg_block_decompress(codec_ctx *x, const uint8_t *in, size_t cn, uint8_t *out, size_t n) { (void)x; return kjpg_decompress(in, cn, out, n); }
static const kolmo_codec codec_kjpg = { C_KJPG, "kjpg", kjpg_block_bound, kjpg_block_compress, kjpg_block_decompress, NULL };
#endif

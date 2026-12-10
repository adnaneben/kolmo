/* Codec 56: kmp3, lossless recoding of MPEG-1, MPEG-2 and MPEG-2.5 Layer III audio (route R18, packMP3 class;
 * container version 12, written at block level like kimg). The block is split into runs of chained Layer III frames
 * and the bytes between them (ID3v1/ID3v2/APE tags, junk, cut frames). Inside a run the frame payloads after the side
 * information form the bit-reservoir stream R. Each frame whose main data lies inside R, starts after the main data of
 * the previous decoded frame and parses cleanly (scale factors, big-value pairs, count1 quadruples) is "decoded": its
 * quantised lines are coded with a context-mixing model (neighbouring lines, the same line of the previous granule,
 * the other channel, the band, the Huffman table, the step size), and the decoder writes the Huffman bits back. The
 * values an encoder chose that are not implied by the lines are kept: table selection, region counts, count1 table,
 * the count1 quadruple count, stuffing bits inside part2_3_length, the pad bits after the last granule, and the gaps
 * in R (ancillary data, Xing/LAME/Info payloads) as raw bytes. Other frames ("opaque": main data outside the run, a
 * failed parse) keep their side information as fields and their payload bytes as raw R bytes. Free-format runs carry
 * their frame length in the control stream. Raw bytes (gaps, R gaps) are coded by KLZMA when that is smaller.
 * Every encode is decoded and compared before it is used; a block that does not come back exactly is not written
 * with this codec (the caller keeps its normal coding).
 *
 * Payload: version u8 (1) | raw coder u8 (0 stored, 24 KLZMA) | reserved u16 (0) | ctrl bytes u32 | raw bytes u32 |
 *          raw coded bytes u32 | ctrl (varints: runs, then per run gap, frames, free length; then the tail gap) |
 *          raw (coded) | arithmetic-coded frames.
 * The Huffman tables are ISO/IEC 11172-3 Annex B (mp3_tables.inc). Part of the single translation unit built from
 * src/kolmo.c. */
#include "mp3_tables.inc"
#define K3_HDR 16
#define KMP3_BLOCK (8u << 20)           /* largest block for MP3 inputs (core/compress.c) */
/* ultra only (core/blocks.c): kmp3 is kept, without the stock ultra coders, when kmp3 <= NUM/DEN x a quick stock
 * reference (codec, level below); otherwise the block is coded exactly as without kmp3 (keeping the smaller of both is
 * for a slower tier). The bar sits below the lowest stock-ultra / reference ratio measured, with margin, so a block
 * kept is not larger than stock ultra would have made it: on the lane corpus (formats/mp3, 69 files) stock ultra /
 * reference was 0.928 to 1.0 and kmp3 / reference 0.69 to 0.953 where it wins (one loss, 1.095); at 0.90, 61 files
 * take kmp3 and the other 8 are coded as on main */
#ifndef KMP3_DIRECT_NUM
#define KMP3_DIRECT_NUM 9
#endif
#define KMP3_DIRECT_DEN 10
#define KMP3_REF_CODEC R_LZH
#define KMP3_REF_LEVEL 3
#ifdef K3_REFLOG
#define k3_ref_log 1
#else
#define k3_ref_log 0
#endif
#define K3_MINRUN 2                     /* chained frames for a run */
#define K3_MINFR 48                     /* shortest frame (MPEG-2.5, 8 kbit/s at 12 kHz); free format below it is left raw */
#define K3_HBITS 22                     /* context slots: 2^22 x 4 bytes */
#define K3_NI 12                        /* model inputs (9 contexts + bias) */
#ifdef K3_DEBUG
#define K3_FAIL do { fprintf(stderr, "kmp3 fail line %d\n", __LINE__); goto done; } while (0)
#define K3_DBG fprintf(stderr, "kmp3 frame fail line %d\n", __LINE__)
#else
#define K3_FAIL goto done
#define K3_DBG (void)0
#endif
#define K3_AI __attribute__((always_inline)) static inline

/* ---------------------------------------------------------------- tables */
static const uint16_t k3_brt[2][16] = { { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 },
                                        { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 } };
static const uint32_t k3_srt[9] = { 44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000 };
static const uint8_t k3_slen[2][16] = { { 0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4 }, { 0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3 } };
static const uint8_t k3_lsfn[6][3][4] = {
    { { 6, 5, 5, 5 }, { 9, 9, 9, 9 }, { 6, 9, 9, 9 } },     { { 6, 5, 7, 3 }, { 9, 9, 12, 6 }, { 6, 9, 12, 6 } },
    { { 11, 10, 0, 0 }, { 18, 18, 0, 0 }, { 15, 18, 0, 0 } }, { { 7, 7, 7, 0 }, { 12, 12, 12, 0 }, { 6, 15, 12, 0 } },
    { { 6, 6, 6, 3 }, { 12, 9, 9, 6 }, { 6, 12, 9, 6 } },     { { 8, 8, 5, 0 }, { 15, 12, 9, 0 }, { 6, 18, 9, 0 } } };
static const uint8_t k3_bsl[9][22] = {
    { 4, 4, 4, 4, 4, 4, 6, 6, 8, 8, 10, 12, 16, 20, 24, 28, 34, 42, 50, 54, 76, 158 },
    { 4, 4, 4, 4, 4, 4, 6, 6, 6, 8, 10, 12, 16, 18, 22, 28, 34, 40, 46, 54, 54, 192 },
    { 4, 4, 4, 4, 4, 4, 6, 6, 8, 10, 12, 16, 20, 24, 30, 38, 46, 56, 68, 84, 102, 26 },
    { 6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54 },
    { 6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 18, 22, 26, 32, 38, 46, 54, 62, 70, 76, 36 },
    { 6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54 },
    { 6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54 },
    { 6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54 },
    { 12, 12, 12, 12, 12, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 76, 90, 2, 2, 2, 2, 2 } };
static const uint8_t k3_bss[9][13] = {
    { 4, 4, 4, 4, 6, 8, 10, 12, 14, 18, 22, 30, 56 }, { 4, 4, 4, 4, 6, 6, 10, 12, 14, 16, 20, 26, 66 },
    { 4, 4, 4, 4, 6, 8, 12, 16, 20, 26, 34, 42, 12 }, { 4, 4, 4, 6, 6, 8, 10, 14, 18, 26, 32, 42, 18 },
    { 4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 32, 44, 12 }, { 4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18 },
    { 4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18 }, { 4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18 },
    { 8, 8, 8, 12, 16, 20, 24, 28, 36, 2, 2, 2, 26 } };
static const uint8_t k3_pretab[22] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0 };
/* ISO table number -> code table (0: no bits, values 0; 4 and 14 are unused and read as 0, as FFmpeg does) and linbits */
static const uint8_t k3_tc[32] = { 0, 1, 2, 3, 0, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0, 13, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15 };
static const uint8_t k3_lb[32] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 8, 10, 13, 4, 5, 6, 7, 8, 9, 11, 13 };
static const uint8_t k3_qa_code[16] = { 1, 5, 4, 5, 6, 5, 4, 4, 7, 3, 6, 0, 7, 2, 3, 1 };
static const uint8_t k3_qa_bits[16] = { 1, 4, 4, 5, 4, 6, 5, 6, 4, 5, 5, 6, 5, 6, 6, 6 };

/* code tables 1-15 (pairs, symbol x << 4 | y) and 16-17 (count1 A and B, symbol vwxy): codes and decode trees */
typedef struct { uint32_t code; uint8_t len; } k3_hc;
static k3_hc k3_enc[18][256];
static int16_t k3_tree[18][512][2];    /* > 0: next node; <= 0: leaf -(symbol); unused children are 0x7fff */
static uint8_t k3_tmax[18];            /* values per coordinate (table dimension) */
static int k3_ready;
static int16_t k3_st[4096], k3_sq[4096];
static uint16_t k3_rate[1024];
static int16_t k3_lg[1024];   /* 16 log2(x), x < 1024 (k3_lg[0] = -16) */
static int k3_tins(int t, int *nn, uint32_t code, int len, int sym) {
    int nd = 0;
    for (int b = len - 1; b >= 0; b--) {
        int bit = (int)(code >> b) & 1;
        if (b == 0) { if (k3_tree[t][nd][bit] != 0x7fff) return -1; k3_tree[t][nd][bit] = (int16_t)-sym; return 0; }
        int nx = k3_tree[t][nd][bit];
        if (nx == 0x7fff) { if (*nn >= 511) return -1; nx = ++*nn; k3_tree[t][nd][bit] = (int16_t)nx; }
        else if (nx <= 0) return -1;
        nd = nx;
    }
    return -1;
}
static int k3_squash(int d) { if (d > 2047) d = 2047; if (d < -2047) d = -2047; return k3_sq[d + 2048]; }
static void k3_init(void) {
    if (__atomic_load_n(&k3_ready, __ATOMIC_ACQUIRE)) return;
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&mu);
    if (!k3_ready) {
        for (int t = 0; t < 18; t++) for (int i = 0; i < 512; i++) k3_tree[t][i][0] = k3_tree[t][i][1] = 0x7fff;
        for (int t = 1; t <= 15; t++) {
            uint64_t c = 0; int nn = 0, mx = 0;
            for (int j = k3_hoff[t - 1]; j < k3_hoff[t]; j++) {
                int len = k3_hlen[j], sym = k3_hsym[j];
                uint32_t code = (uint32_t)(c >> (32 - len));
                k3_enc[t][sym].code = code; k3_enc[t][sym].len = (uint8_t)len;
                k3_tins(t, &nn, code, len, sym);
                if ((sym >> 4) > mx) mx = sym >> 4;
                if ((sym & 15) > mx) mx = sym & 15;
                c += (uint64_t)1 << (32 - len);
            }
            k3_tmax[t] = (uint8_t)(mx + 1);
        }
        for (int q = 0; q < 2; q++) {
            int nn = 0, t = 16 + q;
            for (int s = 0; s < 16; s++) {
                uint32_t code = q ? (uint32_t)(15 - s) : k3_qa_code[s]; int len = q ? 4 : k3_qa_bits[s];
                k3_enc[t][s].code = code; k3_enc[t][s].len = (uint8_t)len; k3_tins(t, &nn, code, len, s);
            }
            k3_tmax[t] = 2;
        }
        for (int i = 0; i < 4096; i++) {   /* squash: 4096 / (1 + e^-x), x = (i - 2048) / 256, interpolated (as kimg) */
            static const int tt[33] = { 1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047,
                                        2549, 2994, 3348, 3607, 3785, 3901, 3975, 4024, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094 };
            int d = i - 2048, w = d & 127, k = (d >> 7) + 16;
            k3_sq[i] = (int16_t)(k >= 32 ? 4095 : (tt[k] * (128 - w) + tt[k + 1] * w + 64) >> 7);
        }
        int pi = 0;
        for (int x = -2047; x <= 2047; x++) { int v = k3_squash(x); for (int j = pi; j <= v; j++) k3_st[j] = (int16_t)x; pi = v + 1; }
        for (int j = pi; j < 4096; j++) k3_st[j] = 2047;
        for (int i = 0; i < 1024; i++) k3_rate[i] = (uint16_t)(65536 * 2 / (2 * i + 3));
        k3_lg[0] = -16; for (int i = 1; i < 1024; i++) { int l = 0; while ((2 << l) <= i) l++; k3_lg[i] = (int16_t)(16 * l + (16 * (i - (1 << l)) + (1 << l) / 2) / (1 << l)); }
        __atomic_store_n(&k3_ready, 1, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&mu);
}

/* ---------------------------------------------------------------- binary range coder (as kimg: 32-bit, 12-bit p of a 1) */
typedef struct { uint32_t x1, x2, x; const uint8_t *in, *end; uint8_t *out, *oend; int err; } k3_rc;
K3_AI void k3_put(k3_rc *r, int p, int bit) {
    uint32_t xm = r->x1 + ((r->x2 - r->x1) >> 12) * (uint32_t)p;
    if (bit) r->x2 = xm; else r->x1 = xm + 1;
    while (((r->x1 ^ r->x2) & 0xff000000u) == 0) {
        if (r->out < r->oend) *r->out++ = (uint8_t)(r->x2 >> 24); else r->err = 1;
        r->x1 <<= 8; r->x2 = (r->x2 << 8) | 255;
    }
}
K3_AI int k3_get(k3_rc *r, int p) {
    uint32_t xm = r->x1 + ((r->x2 - r->x1) >> 12) * (uint32_t)p;
    int bit = r->x <= xm;
    if (bit) r->x2 = xm; else r->x1 = xm + 1;
    while (((r->x1 ^ r->x2) & 0xff000000u) == 0) {
        r->x1 <<= 8; r->x2 = (r->x2 << 8) | 255; r->x = (r->x << 8) | (r->in < r->end ? *r->in++ : (r->err++, 0));
    }
    return bit;
}

/* ---------------------------------------------------------------- model: hashed counters, a gated mixer, an APM */
#define K3_NSET 1024
#ifndef K3_LR
#define K3_LR 1
#endif
#ifndef K3_LS
#define K3_LS 12
#endif
#ifndef K3_W0
#define K3_W0 8
#endif
#ifndef K3_LIM
#define K3_LIM 400
#endif
#ifndef K3_APW
#define K3_APW 2
#endif
#ifdef K3_COST
#include <math.h>
static double k3_cost[K3_NSET];
#endif
typedef struct {
    uint32_t *t;                    /* p16 << 16 | count */
    int32_t w[K3_NSET][K3_NI], w2[K3_NSET][K3_NI];
    int ms2;                        /* second mixer's set for the next decision (-1: none) */
    uint16_t apm[1024][33];
    k3_rc rc; int dec, hb;          /* hb: log2 of the context slots, from the block length */
} k3_m;
K3_AI uint32_t k3_h(uint32_t a, uint32_t b) { uint32_t h = (a ^ 0x5bd1e995u) * 0x9E3779B1u; h ^= h >> 15; h = (h ^ b) * 0x85EBCA77u; h ^= h >> 13; return h; }
#define K3_H2(a, b) k3_h(a, b)
#define K3_H3(a, b, c) k3_h(k3_h(a, b), c)
#define K3_H4(a, b, c, d) k3_h(k3_h(k3_h(a, b), c), d)
static int k3_m_init(k3_m *m, size_t n) {
    memset(m, 0, sizeof *m);
    m->hb = 16; while (m->hb < K3_HBITS && ((size_t)1 << m->hb) < 4 * n) m->hb++;
    m->t = malloc(sizeof(uint32_t) << m->hb);
    if (!m->t) return -1;
    for (size_t i = 0; i < (size_t)1 << m->hb; i++) m->t[i] = 0x80000000u;
    for (int s = 0; s < K3_NSET; s++) for (int i = 0; i < K3_NI; i++) m->w[s][i] = m->w2[s][i] = (1 << 16) / K3_W0;
    m->ms2 = -1;
    for (int c = 0; c < 1024; c++) for (int j = 0; j < 33; j++) m->apm[c][j] = (uint16_t)(k3_squash((j - 16) * 128) * 16);
    return 0;
}
/* one binary decision under n context hashes (n <= K3_NI - 1), mixer set ms, APM context ac; *bit in (encode) or out */
static int k3_code(k3_m *m, int bit, const uint32_t *h, int n, int ms, int ac) {
    uint32_t *sl[K3_NI]; int st[K3_NI]; int64_t dot = 0, dot2 = 0;
    int32_t *w = m->w[ms & (K3_NSET - 1)], *w2 = m->ms2 >= 0 ? m->w2[m->ms2 & (K3_NSET - 1)] : NULL;
    for (int i = 0; i < n; i++) {
        sl[i] = &m->t[(h[i] + (uint32_t)i * 0x3C6EF372u) >> (32 - m->hb)];
        st[i] = k3_st[*sl[i] >> 20];
        dot += (int64_t)w[i] * st[i];
    }
    st[n] = 256; dot += (int64_t)w[n] * 256;
    int pm1 = k3_squash((int)(dot >> 16)), pm2 = pm1, pm = pm1;
    if (w2) { for (int i = 0; i <= n; i++) dot2 += (int64_t)w2[i] * st[i]; pm2 = k3_squash((int)(dot2 >> 16)); pm = k3_squash((int)((dot + dot2) >> 17)); }
    /* APM: interpolate on the stretched mixer output */
    int s = k3_st[pm] + 2048, lo = s >> 7, wt = s & 127; uint16_t *a = m->apm[ac & 1023];
    int pa = (a[lo] * (128 - wt) + a[lo + 1] * wt) >> 11;
    int p = (pm * (4 - K3_APW) + K3_APW * pa) >> 2;
    if (p < 1) p = 1; if (p > 4095) p = 4095;
    if (m->dec) bit = k3_get(&m->rc, p); else k3_put(&m->rc, p, bit);
#ifdef K3_COST
    if (!m->dec) k3_cost[ms & (K3_NSET - 1)] += -log2((bit ? p : 4096 - p) / 4096.0);
#endif
#ifdef K3_DEBUG
    if (getenv("K3_BITS")) fprintf(stderr, "%c %d %d %d %d\n", m->dec ? 'D' : 'E', bit, p, ms, ac);
#endif
    int err = ((bit << 12) - pm1) * K3_LR;
    /* weights wrap as signed 32-bit numbers (FORMAT.md 25.3): the sum is taken in uint32 (no signed overflow) */
    for (int i = 0; i <= n; i++) w[i] = (int32_t)((uint32_t)w[i] + (uint32_t)((st[i] * err) >> K3_LS));
    if (w2) {
        int e2 = ((bit << 12) - pm2) * K3_LR;
        for (int i = 0; i <= n; i++) w2[i] = (int32_t)((uint32_t)w2[i] + (uint32_t)((st[i] * e2) >> K3_LS));
        m->ms2 = -1;
    }
    for (int i = 0; i < n; i++) {
        uint32_t v = *sl[i], cnt = v & 0xffff, pv = v >> 16;
        int r = k3_rate[cnt < 1023 ? cnt : 1023];
        if (r < 65536 / K3_LIM) r = 65536 / K3_LIM;
        if (bit) pv += (uint32_t)(((65535 - pv) * (uint32_t)r) >> 16); else pv -= (uint32_t)((pv * (uint32_t)r) >> 16);
        if (cnt < 1023) cnt++;
        *sl[i] = pv << 16 | cnt;
    }
    int tg = bit << 16;
    a[lo] += (int16_t)((tg - a[lo]) * (128 - wt) >> 13) ? (uint16_t)((tg - (int)a[lo]) * (128 - wt) >> 13) : 0;
    a[lo + 1] += (uint16_t)((tg - (int)a[lo + 1]) * wt >> 13);
    return bit;
}
/* nbits-bit number, MSB first: contexts ha and hb (each with the prefix), mixer set ms */
static uint32_t k3_num(k3_m *m, uint32_t v, int nbits, uint32_t ha, uint32_t hb, int ms) {
    uint32_t pre = 1;
    for (int b = nbits - 1; b >= 0; b--) {
        uint32_t h[2] = { K3_H2(ha, pre), K3_H2(hb, pre) };
        int bit = k3_code(m, (int)(v >> b) & 1, h, 2, ms, (int)(pre & 63) | 64);
        pre = pre << 1 | (uint32_t)bit;
    }
    return pre & ((nbits >= 32 ? 0 : (1u << nbits)) - 1u);
}

/* a number of any size up to 2^31: its bit length (unary), then the bits below the top one */
static uint32_t k3_big(k3_m *m, uint32_t v, uint32_t ctx) {
    int nb = 0; if (!m->dec) { uint32_t t = v + 1; while (t) { nb++; t >>= 1; } }
    int k = 1;
    for (; k < 32; k++) { uint32_t h[1] = { K3_H2(ctx, (uint32_t)k) }; if (!k3_code(m, nb > k, h, 1, 180 + (k & 15), 32 + k)) break; }
    uint32_t x = 1;
    for (int b = k - 2; b >= 0; b--) { uint32_t h[1] = { K3_H3(ctx + 1, (uint32_t)k, (uint32_t)(b < 4 ? x : b)) }; x = x << 1 | (uint32_t)k3_code(m, (int)((v + 1) >> b) & 1, h, 1, 196, 256 + (b & 31)); }
    return x - 1;
}
/* ---------------------------------------------------------------- bit I/O on byte buffers (MSB first) */
typedef struct { const uint8_t *p; size_t pos, end; int err; } k3_bi;
K3_AI uint32_t k3_rd(k3_bi *b, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++) {
        if (b->pos >= b->end) { b->err = 1; return 0; }
        v = v << 1 | ((b->p[b->pos >> 3] >> (7 - (b->pos & 7))) & 1); b->pos++;
    }
    return v;
}
typedef struct { uint8_t *p; size_t pos, end; int err; } k3_bo;
K3_AI void k3_wr(k3_bo *b, uint32_t v, int n) {
    for (int i = n - 1; i >= 0; i--) {
        if (b->pos >= b->end) { b->err = 1; return; }
        uint8_t msk = (uint8_t)(0x80 >> (b->pos & 7));
        if ((v >> i) & 1) b->p[b->pos >> 3] |= msk; else b->p[b->pos >> 3] &= (uint8_t)~msk;
        b->pos++;
    }
}
static int k3_hdec(k3_bi *b, int t) {   /* walk the tree of code table t; -1 on an invalid code or the end */
    int nd = 0;
    for (int d = 0; d < 24; d++) {
        if (b->pos >= b->end) { b->err = 1; return -1; }
        int bit = (b->p[b->pos >> 3] >> (7 - (b->pos & 7))) & 1; b->pos++;
        int nx = k3_tree[t][nd][bit];
        if (nx == 0x7fff) return -1;
        if (nx <= 0) return -nx;
        nd = nx;
    }
    return -1;
}

/* ---------------------------------------------------------------- frames */
typedef struct {
    uint16_t p23, bv, sfc; uint8_t gg, ws, bt, mx, ts[3], sbg[3], r0, r1, pre, sfs, c1;
} k3_gi;
typedef struct {
    uint32_t len, plen; uint8_t h[4];
    uint8_t lsf, nch, sr9, mode, mxt, prot, ngr, silen, opq, crcok;
    uint16_t crc, mdb; uint8_t priv, scfsi[2];
    k3_gi g[2][2];
} k3_fr;
typedef struct { int16_t ix[576]; uint8_t sf[40]; int nsf; int q; int st; } k3_gd;   /* one decoded granule / channel */

static int k3_hparse(const uint8_t *p, k3_fr *f, uint32_t freelen) {   /* 0: a Layer III header with a usable length */
    uint32_t b = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    if ((b >> 21) != 0x7FF) return -1;
    int ver = (int)(b >> 19) & 3, lay = (int)(b >> 17) & 3, bri = (int)(b >> 12) & 15, sri = (int)(b >> 10) & 3;
    if (ver == 1 || lay != 1 || bri == 15 || sri == 3) return -1;
    memcpy(f->h, p, 4);
    f->lsf = ver != 3; f->prot = !((b >> 16) & 1); f->mode = (uint8_t)((b >> 6) & 3); f->mxt = (uint8_t)((b >> 4) & 3);
    f->nch = f->mode == 3 ? 1 : 2; f->ngr = f->lsf ? 1 : 2;
    f->sr9 = (uint8_t)((ver == 3 ? 0 : ver == 2 ? 3 : 6) + sri);
    f->silen = (uint8_t)(f->lsf ? (f->nch == 1 ? 9 : 17) : (f->nch == 1 ? 17 : 32));
    uint32_t pad = (b >> 9) & 1;
    if (bri) f->len = (f->lsf ? 72u : 144u) * k3_brt[f->lsf][bri] * 1000u / k3_srt[f->sr9] + pad;
    else { if (!freelen) return -1; f->len = freelen + pad; }
    if (f->len < K3_MINFR || f->len < 4u + 2u * f->prot + f->silen) return -1;
    f->plen = f->len - 4 - 2 * f->prot - f->silen;
    return 0;
}
/* same stream: version, layer, sample rate and free format agree */
static int k3_hsame(const uint8_t *a, const uint8_t *b) { return a[1] == b[1] && (a[2] & 0x0C) == (b[2] & 0x0C) && ((a[2] >> 4) == 0) == ((b[2] >> 4) == 0); }
static uint16_t k3_crc16(const uint8_t *h, const uint8_t *si, int silen) {
    uint32_t c = 0xffff;
    for (int i = 0; i < 2 + silen; i++) {
        uint8_t v = i < 2 ? h[2 + i] : si[i - 2];
        for (int k = 7; k >= 0; k--) { int x = (int)((c >> 15) ^ (uint32_t)(v >> k)) & 1; c = (c << 1) & 0xffff; if (x) c ^= 0x8005; }
    }
    return (uint16_t)c;
}
static int k3_siparse(const uint8_t *s, k3_fr *f) {
    k3_bi b = { s, 0, (size_t)f->silen * 8, 0 };
    f->mdb = (uint16_t)k3_rd(&b, f->lsf ? 8 : 9);
    f->priv = (uint8_t)k3_rd(&b, f->lsf ? (f->nch == 1 ? 1 : 2) : (f->nch == 1 ? 5 : 3));
    f->scfsi[0] = f->scfsi[1] = 0;
    if (!f->lsf) for (int c = 0; c < f->nch && c < 2; c++) f->scfsi[c] = (uint8_t)k3_rd(&b, 4);
    for (int g = 0; g < f->ngr; g++) for (int c = 0; c < f->nch; c++) {
        k3_gi *q = &f->g[g][c]; memset(q, 0, sizeof *q);
        q->p23 = (uint16_t)k3_rd(&b, 12); q->bv = (uint16_t)k3_rd(&b, 9); q->gg = (uint8_t)k3_rd(&b, 8);
        q->sfc = (uint16_t)k3_rd(&b, f->lsf ? 9 : 4); q->ws = (uint8_t)k3_rd(&b, 1);
        if (q->ws) {
            q->bt = (uint8_t)k3_rd(&b, 2); q->mx = (uint8_t)k3_rd(&b, 1);
            for (int i = 0; i < 2; i++) q->ts[i] = (uint8_t)k3_rd(&b, 5);
            for (int i = 0; i < 3; i++) q->sbg[i] = (uint8_t)k3_rd(&b, 3);
        } else {
            for (int i = 0; i < 3; i++) q->ts[i] = (uint8_t)k3_rd(&b, 5);
            q->r0 = (uint8_t)k3_rd(&b, 4); q->r1 = (uint8_t)k3_rd(&b, 3);
        }
        if (!f->lsf) q->pre = (uint8_t)k3_rd(&b, 1);
        q->sfs = (uint8_t)k3_rd(&b, 1); q->c1 = (uint8_t)k3_rd(&b, 1);
    }
    return b.err || b.pos != b.end ? -1 : 0;
}
static void k3_siwrite(uint8_t *s, const k3_fr *f) {
    k3_bo b = { s, 0, (size_t)f->silen * 8, 0 };
    k3_wr(&b, f->mdb, f->lsf ? 8 : 9);
    k3_wr(&b, f->priv, f->lsf ? (f->nch == 1 ? 1 : 2) : (f->nch == 1 ? 5 : 3));
    if (!f->lsf) for (int c = 0; c < f->nch; c++) k3_wr(&b, f->scfsi[c], 4);
    for (int g = 0; g < f->ngr; g++) for (int c = 0; c < f->nch; c++) {
        const k3_gi *q = &f->g[g][c];
        k3_wr(&b, q->p23, 12); k3_wr(&b, q->bv, 9); k3_wr(&b, q->gg, 8); k3_wr(&b, q->sfc, f->lsf ? 9 : 4); k3_wr(&b, q->ws, 1);
        if (q->ws) { k3_wr(&b, q->bt, 2); k3_wr(&b, q->mx, 1); for (int i = 0; i < 2; i++) k3_wr(&b, q->ts[i], 5); for (int i = 0; i < 3; i++) k3_wr(&b, q->sbg[i], 3); }
        else { for (int i = 0; i < 3; i++) k3_wr(&b, q->ts[i], 5); k3_wr(&b, q->r0, 4); k3_wr(&b, q->r1, 3); }
        if (!f->lsf) k3_wr(&b, q->pre, 1);
        k3_wr(&b, q->sfs, 1); k3_wr(&b, q->c1, 1);
    }
}
/* scale factor layout of one granule / channel: count and widths (MPEG-1 with scfsi, or MPEG-2 LSF) */
static int k3_sflayout(const k3_fr *f, int g, int c, uint8_t *w, int *pre) {
    const k3_gi *q = &f->g[g][c]; int n = 0; *pre = q->pre;
    if (!f->lsf) {
        int s1 = k3_slen[0][q->sfc & 15], s2 = k3_slen[1][q->sfc & 15];
        if (q->ws && q->bt == 2) {
            int a = q->mx ? 17 : 18;
            for (int i = 0; i < a; i++) w[n++] = (uint8_t)s1;
            for (int i = 0; i < 18; i++) w[n++] = (uint8_t)s2;
        } else {
            for (int k = 0; k < 4; k++) {
                int m = k == 0 ? 6 : 5, sl = k < 2 ? s1 : s2;
                int copy = g == 1 && (f->scfsi[c] & (0x8 >> k));
                for (int i = 0; i < m; i++) w[n++] = copy ? 0xff : (uint8_t)sl;   /* 0xff: copied from granule 0 */
            }
        }
    } else {
        int ti = q->ws && q->bt == 2 ? (q->mx ? 2 : 1) : 0, t2, sl[4] = { 0, 0, 0, 0 }, sf = q->sfc;
        if ((f->mxt & 1) && c == 1 && f->mode == 1) {
            sf >>= 1;
            if (sf < 180) { sl[0] = sf / 36; sl[1] = sf % 36 / 6; sl[2] = sf % 6; t2 = 3; }
            else if (sf < 244) { sf -= 180; sl[0] = sf >> 4; sl[1] = (sf >> 2) & 3; sl[2] = sf & 3; t2 = 4; }
            else { sf -= 244; sl[0] = sf / 3; sl[1] = sf % 3; t2 = 5; }
        } else if (sf < 400) { sl[0] = (sf >> 4) / 5; sl[1] = (sf >> 4) % 5; sl[2] = (sf & 15) >> 2; sl[3] = sf & 3; t2 = 0; }
        else if (sf < 500) { sf -= 400; sl[0] = (sf >> 2) / 5; sl[1] = (sf >> 2) % 5; sl[2] = sf & 3; t2 = 1; }
        else { sf -= 500; sl[0] = sf / 3; sl[1] = sf % 3; t2 = 2; *pre = 1; }
        for (int k = 0; k < 4; k++) for (int i = 0; i < k3_lsfn[t2][ti][k]; i++) w[n++] = (uint8_t)sl[k];
    }
    return n;
}
/* region ends (in lines) of the big values, FFmpeg's rules */
static void k3_regions(const k3_fr *f, const k3_gi *q, int *e) {
    int bv2 = q->bv > 288 ? 576 : 2 * q->bv, r0, r1;
    if (q->ws) {
        if (q->bt == 2) r0 = f->sr9 != 8 ? 36 : 72; else r0 = f->sr9 <= 2 ? 36 : f->sr9 != 8 ? 54 : 108;
        r1 = 576;
    } else {
        int a = 0, l = q->r0 + q->r1 + 2; if (l > 22) l = 22;
        for (int i = 0; i <= q->r0 && i < 22; i++) a += k3_bsl[f->sr9][i];
        r0 = a; a = 0;
        for (int i = 0; i < l; i++) a += k3_bsl[f->sr9][i];
        r1 = a;
    }
    e[0] = r0 < bv2 ? r0 : bv2; e[1] = r1 < bv2 ? r1 : bv2; e[2] = bv2;
    if (e[1] < e[0]) e[1] = e[0];
}
/* parse one granule / channel from the reservoir bits [b->pos, b->pos + p23): scale factors, pairs, quadruples */
static int k3_gparse(const k3_fr *f, int g, int c, k3_bi *b, k3_gd *d, uint8_t *stuff) {
    const k3_gi *q = &f->g[g][c]; size_t end = b->pos + q->p23, oend = b->end; uint8_t w[40]; int pre;
    if (end > oend) return -1;
    if (q->bv > 288 || (q->ws && q->bt == 0)) return -1;
    d->nsf = k3_sflayout(f, g, c, w, &pre);
    for (int i = 0; i < d->nsf; i++) d->sf[i] = w[i] == 0xff ? 0 : (uint8_t)k3_rd(b, w[i]);
    if (b->err || b->pos > end) return -1;
    memset(d->ix, 0, sizeof d->ix);
    int e[3]; k3_regions(f, q, e); int i = 0;
    for (int r = 0; r < 3; r++) {
        int t = k3_tc[q->ts[r]], lb = k3_lb[q->ts[r]];
        for (; i < e[r]; i += 2) {
            if (!t) continue;
            int s = k3_hdec(b, t); if (s < 0) return -1;
            int x = s >> 4, y = s & 15;
            if (lb && x == 15) x += (int)k3_rd(b, lb);
            if (x && k3_rd(b, 1)) x = -x;
            if (lb && y == 15) y += (int)k3_rd(b, lb);
            if (y && k3_rd(b, 1)) y = -y;
            if (b->err || b->pos > end) return -1;
            d->ix[i] = (int16_t)x; d->ix[i + 1] = (int16_t)y;
        }
    }
    int nq = 0;
    while (i + 4 <= 576 && b->pos < end) {
        k3_bi t = *b; t.end = end;
        int s = k3_hdec(&t, 16 + q->c1); if (s < 0) break;
        int v[4];
        for (int k = 0; k < 4; k++) { v[k] = (s >> (3 - k)) & 1; if (v[k] && k3_rd(&t, 1)) v[k] = -1; }
        if (t.err) break;
        for (int k = 0; k < 4; k++) d->ix[i + k] = (int16_t)v[k];
        *b = t; b->end = oend; i += 4; nq++;
    }
    d->q = nq;
    if (b->pos > end) return -1;
    d->st = (int)(end - b->pos);
    for (int k = 0; k < d->st; k++) stuff[k] = (uint8_t)k3_rd(b, 1);
    return b->err ? -1 : 0;
}
/* write one granule / channel; returns bits written (part2_3_length) or -1 */
static int k3_gwrite(const k3_fr *f, int g, int c, k3_bo *b, const k3_gd *d, const uint8_t *stuff) {
    const k3_gi *q = &f->g[g][c]; size_t p0 = b->pos; uint8_t w[40]; int pre;
    int nsf = k3_sflayout(f, g, c, w, &pre);
    for (int i = 0; i < nsf; i++) if (w[i] != 0xff) k3_wr(b, d->sf[i], w[i]);
    int e[3]; k3_regions(f, q, e); int i = 0;
    for (int r = 0; r < 3; r++) {
        int t = k3_tc[q->ts[r]], lb = k3_lb[q->ts[r]];
        for (; i < e[r]; i += 2) {
            if (!t) continue;
            int x = d->ix[i], y = d->ix[i + 1], ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
            int cx = lb && ax >= 15 ? 15 : ax, cy = lb && ay >= 15 ? 15 : ay;
            if (cx >= k3_tmax[t] || cy >= k3_tmax[t]) return -1;
            const k3_hc *h = &k3_enc[t][cx << 4 | cy]; if (!h->len) return -1;
            k3_wr(b, h->code, h->len);
            if (lb && cx == 15) { if (ax - 15 >= (1 << lb)) return -1; k3_wr(b, (uint32_t)(ax - 15), lb); }
            if (ax) k3_wr(b, x < 0, 1);
            if (lb && cy == 15) { if (ay - 15 >= (1 << lb)) return -1; k3_wr(b, (uint32_t)(ay - 15), lb); }
            if (ay) k3_wr(b, y < 0, 1);
        }
    }
    for (int k = 0; k < d->q; k++, i += 4) {
        if (i + 4 > 576) return -1;
        int s = 0; for (int j = 0; j < 4; j++) { int v = d->ix[i + j]; if (v < -1 || v > 1) return -1; s = s << 1 | (v != 0); }
        const k3_hc *h = &k3_enc[16 + q->c1][s]; k3_wr(b, h->code, h->len);
        for (int j = 0; j < 4; j++) if (d->ix[i + j]) k3_wr(b, d->ix[i + j] < 0, 1);
    }
    for (int k = 0; k < d->st; k++) k3_wr(b, stuff[k], 1);
    if (b->err) return -1;
    size_t bits = b->pos - p0;
    return bits > 4095 ? -1 : (int)bits;
}

/* ---------------------------------------------------------------- the model over frames */
typedef struct {
    k3_m m;
    uint8_t ph[4];                   /* previous header */
    int16_t prev[2][576];            /* the previous granule's lines per channel */
    int pq[2], pend[2];              /* previous granule: quadruple count, end of the coded lines */
    uint8_t psf[2][40];
    k3_gi pg[2];                     /* previous granule's side information per channel */
    int pgg[2];
    int16_t pex[2][576];             /* the previous granule's step exponents per channel */
    int pgap, popq;                  /* previous frame: a gap before its main data, opaque */
} k3_st_t;
static inline int k3_qz(int x) { return x < 3 ? x : x < 5 ? 3 : x < 8 ? 4 : x < 14 ? 5 : x < 24 ? 6 : 7; }
static inline int k3_abs(int x) { return x < 0 ? -x : x; }
/* side information fields (p23 only for opaque frames) */
static void k3_side(k3_st_t *S, k3_fr *f, int full) {
    k3_m *m = &S->m;
#define K3F(fld, nb, id, pv) (fld) = (__typeof__(fld))k3_num(m, (uint32_t)(fld), nb, K3_H3(0x100 + (id), g, c), K3_H4(0x200 + (id), c, (uint32_t)(pv), full), 2 + (id))
    int g = 0, c = 0;
    K3F(f->priv, f->lsf ? (f->nch == 1 ? 1 : 2) : (f->nch == 1 ? 5 : 3), 0, 0);
    if (!f->lsf) for (c = 0; c < f->nch; c++) K3F(f->scfsi[c], 4, 1, S->pg[c].ws);
    for (g = 0; g < f->ngr; g++) for (c = 0; c < f->nch; c++) {
        k3_gi *q = &f->g[g][c], *pq = &S->pg[c];
        if (full) K3F(q->p23, 12, 2, pq->p23 >> 6);
        K3F(q->bv, 9, 3, pq->bv >> 2);
        K3F(q->gg, 8, 4, pq->gg);
        K3F(q->sfc, f->lsf ? 9 : 4, 5, pq->sfc);
        K3F(q->ws, 1, 6, pq->ws);
        if (q->ws) {
            K3F(q->bt, 2, 7, pq->bt); K3F(q->mx, 1, 8, pq->mx);
            K3F(q->ts[0], 5, 9, pq->ts[0]); K3F(q->ts[1], 5, 10, q->ts[0]);
            for (int i = 0; i < 3; i++) K3F(q->sbg[i], 3, 11 + i, i ? q->sbg[i - 1] : pq->sbg[0]);
        } else {
            K3F(q->ts[0], 5, 14, pq->ts[0]); K3F(q->ts[1], 5, 15, q->ts[0] << 5 | pq->ts[1]); K3F(q->ts[2], 5, 16, q->ts[1] << 5 | pq->ts[2]);
            K3F(q->r0, 4, 17, pq->r0); K3F(q->r1, 3, 18, q->r0 << 3 | pq->r1);
        }
        if (!f->lsf) K3F(q->pre, 1, 19, pq->pre);
        K3F(q->sfs, 1, 20, pq->sfs); K3F(q->c1, 1, 21, pq->c1);
        S->pg[c] = *q; if (!full) S->pg[c].p23 = 0;   /* a decoded frame's p23 is rebuilt later: not a context */
    }
#undef K3F
}
/* step exponent per line (FFmpeg's exponents_from_scale_factors, in quarter steps of log2): a larger exponent, a
 * coarser quantiser, so smaller lines; a model context only */
static void k3_exps(const k3_fr *f, const k3_gi *q, const uint8_t *sf, int pre, int16_t *ex) {
    int gain = q->gg - 210, sh = q->sfs + 1, le, ss;
    if (q->ws && q->bt == 2) { if (q->mx) { le = f->sr9 <= 2 ? 8 : 6; ss = 3; } else { le = 0; ss = 0; } } else { le = 22; ss = 13; }
    int i = 0;
    for (int b = 0; b < le && i < 576; b++) {
        int v = gain - ((sf[b < 21 ? b : 21 - 1] * (b < 21) + (pre ? k3_pretab[b] : 0)) << sh);
        for (int j = 0; j < k3_bsl[f->sr9][b] && i < 576; j++) ex[i++] = (int16_t)v;
    }
    int k = le;
    for (int b = ss; b < 13 && i < 576; b++) for (int w = 0; w < 3; w++) {
        int v = gain - (q->sbg[w] << 3) - ((k < 39 ? sf[k] : 0) << sh); k++;
        for (int j = 0; j < k3_bss[f->sr9][b] && i < 576; j++) ex[i++] = (int16_t)v;
    }
    for (; i < 576; i++) ex[i] = (int16_t)gain;
}
static inline int k3_log(int x) { if (x < 1024) return k3_lg[x]; int s = 0; while (x >= 1024) { x >>= 1; s += 16; } return k3_lg[x] + s; }
/* the lines and the rest of one decoded granule / channel */
static void k3_lines(k3_st_t *S, const k3_fr *f, int g, int c, k3_gd *d, uint8_t *stuff) {
    k3_m *m = &S->m; const k3_gi *q = &f->g[g][c];
    uint8_t w[40]; int pre;
    d->nsf = k3_sflayout(f, g, c, w, &pre);
    memset(d->sf + d->nsf, 0, sizeof d->sf - (size_t)d->nsf);
    for (int i = 0; i < d->nsf; i++) {
        if (w[i] == 0xff) continue;
        if (!w[i]) { d->sf[i] = 0; continue; }
        d->sf[i] = (uint8_t)k3_num(m, d->sf[i], w[i], K3_H4(0x300, w[i], i, S->psf[c][i]), K3_H4(0x301, w[i], i, i ? d->sf[i - 1] : 99), 30 + (i & 7));
    }
    for (int i = 0; i < d->nsf; i++) if (w[i] == 0xff) d->sf[i] = S->psf[c][i];   /* copied (scfsi): the model's view only */
    int16_t ex[576]; k3_exps(f, q, d->sf, pre, ex);
    const int16_t *pex = S->pex[c];
    int e[3]; k3_regions(f, q, e);
    const int16_t *pv = S->prev[c];
    const int16_t *oc = c == 1 ? (const int16_t *)S->prev[0] : NULL;   /* channel 0 of this granule (already coded) */
    int bt = q->ws ? (q->bt == 2 ? (q->mx ? 3 : 2) : 1) : 0;
    int ggd = (int)q->gg - S->pgg[c]; int ggq = ggd < -6 ? 0 : ggd < -2 ? 1 : ggd < 0 ? 2 : ggd == 0 ? 3 : ggd <= 2 ? 4 : ggd <= 6 ? 5 : 6;
    int i = 0, band = 0, bend = k3_bsl[f->sr9][0];
    for (int r = 0; r < 4; r++) {
        int lim, tmax, lb;
        if (r < 3) { int t = k3_tc[q->ts[r]]; lb = k3_lb[q->ts[r]]; lim = e[r]; tmax = t ? k3_tmax[t] : 0; if (!t) { for (; i < lim; i++) d->ix[i] = 0; } }
        else { lim = 576; tmax = 2; lb = 0; }
        int qi = 0;
        for (; i < lim; i++) {
            if (r == 3) {
                if (((i - e[2]) & 3) == 0) {   /* another quadruple? */
                    int more = qi < d->q;
                    if (i + 4 > 576) more = 0;
                    else {
                        int lastnz = i >= 4 ? (d->ix[i - 1] | d->ix[i - 2] | d->ix[i - 3] | d->ix[i - 4]) != 0 : 1;
                        int pe = S->pend[c] - i; int pq = pe <= -8 ? 0 : pe < 0 ? 1 : pe == 0 ? 2 : pe < 8 ? 3 : pe < 32 ? 4 : 5;
                        uint32_t h[3] = { K3_H4(0x400, lastnz, pq, q->c1), K3_H3(0x401, k3_qz(k3_abs(pv[i]) + k3_abs(pv[i + 1]) + k3_abs(pv[i + 2]) + k3_abs(pv[i + 3])), lastnz),
                                          K3_H3(0x402, i >> 4, lastnz) };
                        more = k3_code(m, more, h, 3, 40 + lastnz, 200 + pq);
                    }
                    if (!more) { d->q = qi; break; }
                    qi++;
                }
            }
            while (i >= bend && band < 21) { band++; bend += k3_bsl[f->sr9][band]; }
            if (tmax == 0) { d->ix[i] = 0; continue; }
            int v = d->ix[i], a = k3_abs(v);
            int A = i ? k3_abs(d->ix[i - 1]) : 0, B = i > 1 ? k3_abs(d->ix[i - 2]) : 0, P = k3_abs(pv[i]);
            int Pn = (i ? k3_abs(pv[i - 1]) : 0) + (i < 575 ? k3_abs(pv[i + 1]) : 0), O = oc ? k3_abs(oc[i]) : 0;
            int pos = i < 8 ? i : i < 64 ? 8 + (i >> 3) : i < 256 ? 16 + (i >> 5) : 24 + (i >> 6);
            int cap = lb ? 16 : tmax - 1;   /* largest magnitude before the escape */
            int dend = (e[2] - i) >> 1;
            int run8 = 0, prun8 = 0;
            for (int j = 1; j <= 8 && j <= i; j++) run8 += k3_abs(d->ix[i - j]);
            for (int j = -3; j <= 4; j++) if (i + j >= 0 && i + j < 576) prun8 += k3_abs(pv[i + j]);
            /* the previous granule's line, rescaled to this granule's step: 16 log2 of the expected magnitude */
            int dex = pex[i] - ex[i]; if (dex > 80) dex = 80; if (dex < -80) dex = -80;
            int lp = P + (Pn >> 1) ? k3_log(2 * P + (Pn >> 1)) + 3 * dex - 16 : -64;
            int lq = lp < -24 ? 0 : lp > 72 ? 13 : (lp + 32) >> 3;
            int ln = A + B ? k3_log(2 * A + B) - 16 : -64; int lnq = ln < -24 ? 0 : ln > 72 ? 13 : (ln + 32) >> 3;
            int k = 0;
            for (;;) {
                if (k >= cap) break;
                int kk = k < 15 ? k : 15;
                uint32_t h[11] = {
                    K3_H4(0x500 + kk, k3_qz(A), k3_qz(B), r == 3),
                    K3_H4(0x510 + kk, k3_qz(P), k3_qz(Pn), bt),
                    K3_H4(0x520 + kk, k3_qz(A), k3_qz(P), oc ? k3_qz(O) + 1 : 0),
                    K3_H4(0x530 + kk, band, q->ts[r < 3 ? r : 0] | r << 5, c),
                    K3_H4(0x540 + kk, k3_qz(A + B + P), ggq, bt),
                    K3_H4(0x550 + kk, pos, k3_qz((A + B + 1) >> 1), tmax),
                    K3_H3(0x560 + kk, k3_qz(A + B + P + Pn + O), q->gg >> 2),
                    K3_H4(0x570 + kk, lq, k3_qz(A), r == 3),
                    K3_H4(0x580 + kk, lq, lnq, oc ? k3_qz(O) + 1 : 0),
                    K3_H4(0x590 + kk, k3_qz(A), (uint32_t)(dend < 0 ? 15 : dend < 8 ? dend : 8 + k3_qz(dend >> 3)), r == 3),
                    K3_H4(0x5A0 + kk, (uint32_t)(k3_log(run8 + 1) >> 2), (uint32_t)(k3_log(prun8 + 1) >> 2), (uint32_t)k3_qz(A)) };
                m->ms2 = kk * 64 + (r == 3 ? 63 : band * 2 + (bt == 2));
                int bit = k3_code(m, a > k, h, 11, 512 + (kk < 7 ? kk : 7) * 16 + lq, 512 + kk * 16 + lnq);
                if (!bit) break;
                k++;
            }
            a = k;
            if (lb && a >= 15) {   /* escape: (|v| - 15) in lb bits, as a bit length then the bits below the top */
                if (k >= 16) {   /* |v| >= 16: code |v| - 16 + 1 in [1, 2^lb - 1] */
                    uint32_t x = (uint32_t)(k3_abs(v) - 15), nb = 0;
                    if (!m->dec) { uint32_t t = x; while (t) { nb++; t >>= 1; } }
                    uint32_t nbo = 1;
                    for (; nbo < (uint32_t)lb; nbo++) {
                        int la = k3_log(A + 1) >> 3, lpp = k3_log(P + 1) >> 3;
                        uint32_t h[4] = { K3_H3(0x600, nbo, lb), K3_H3(0x601, nbo, (uint32_t)la), K3_H3(0x602, nbo, (uint32_t)lq), K3_H4(0x603, nbo, (uint32_t)lpp, (uint32_t)(k3_log(B + 1) >> 3)) };
                        if (!k3_code(m, nb > nbo, h, 4, 100 + (int)nbo, 210 + (int)nbo)) break;
                    }
                    nb = nbo;
                    uint32_t xv = 1;
                    for (int bb = (int)nb - 2; bb >= 0; bb--) {
                        uint32_t h[3] = { K3_H3(0x610, nb, (uint32_t)bb), K3_H4(0x611, nb, (uint32_t)bb, xv), K3_H4(0x612, nb, (uint32_t)bb, (uint32_t)(k3_log(A + P + 1) >> 2)) };
                        xv = xv << 1 | (uint32_t)k3_code(m, (int)(x >> bb) & 1, h, 3, 120 + bb, 230 + bb);
                    }
                    a = 15 + (int)xv;
                } else a = 15;
            }
            int sg = 0;
            if (a) {
                int ps = i ? (d->ix[i - 1] > 0) - (d->ix[i - 1] < 0) + 1 : 1;
                int pps = (pv[i] > 0) - (pv[i] < 0) + 1;
                uint32_t h[2] = { K3_H3(0x700, ps, pos), K3_H3(0x701, pps, oc ? (oc[i] > 0) - (oc[i] < 0) + 1 : 3) };
                sg = k3_code(m, v < 0, h, 2, 140 + ps, 300 + pps);
            }
            d->ix[i] = (int16_t)(sg ? -a : a);
        }
        if (r == 3 && i >= lim) d->q = qi;
    }
    for (; i < 576; i++) d->ix[i] = 0;
    /* stuffing bits inside part2_3_length */
    {
        uint32_t h[2] = { K3_H2(0x800, c), K3_H2(0x801, S->pq[c] == 0) };
        int any = k3_code(m, d->st > 0, h, 2, 150, 250);
        if (any) {
            d->st = (int)k3_num(m, (uint32_t)d->st - 1, 12, K3_H2(0x802, c), 0x803, 151) + 1;
            uint32_t ctx = 0;
            for (int k = 0; k < d->st && k < 4096; k++) {
                uint32_t hh[2] = { K3_H3(0x804, k < 16 ? k : 16, ctx & 0xff), K3_H2(0x805, ctx & 1) };
                stuff[k] = (uint8_t)k3_code(m, stuff[k], hh, 2, 152, 251);
                ctx = ctx << 1 | stuff[k];
            }
        } else d->st = 0;
    }
    int endl = e[2] + 4 * d->q;
    S->pend[c] = endl; S->pq[c] = d->q; S->pgg[c] = q->gg;
    memcpy(S->psf[c], d->sf, sizeof d->sf);
    memcpy(S->prev[c], d->ix, sizeof d->ix);
    memcpy(S->pex[c], ex, sizeof ex);
}

/* ---------------------------------------------------------------- run finder */
typedef struct { size_t gap, start, end, nfr; uint32_t freelen; } k3_run;
static uint32_t k3_freelen(const uint8_t *in, size_t n, size_t p) {
    k3_fr f, g; if (k3_hparse(in + p, &f, 1 << 20)) return 0;
    int pad = (in[p + 2] >> 1) & 1;
    for (size_t q = p + 4 + 2 * f.prot + f.silen; q + 4 <= n && q - p <= 8192; q++)
        if (in[q] == 0xFF && !k3_hparse(in + q, &g, 1 << 20) && k3_hsame(in + p, in + q) && (in[q + 2] >> 4) == 0) {
            size_t l = q - p - (size_t)pad;
            return l >= K3_MINFR && l >= 4u + 2u * f.prot + f.silen ? (uint32_t)l : 0;
        }
    return 0;
}
static size_t k3_runs(const uint8_t *in, size_t n, k3_run **out) {
    size_t cap = 16, nr = 0, last = 0, p = 0; k3_run *r = malloc(cap * sizeof *r);
    if (!r) return (size_t)-1;
    while (p + 4 <= n) {
        if (in[p] != 0xFF || (in[p + 1] & 0xE0) != 0xE0) { p++; continue; }
        k3_fr f; uint32_t fl = 0;
        if ((in[p + 2] >> 4) == 0) fl = k3_freelen(in, n, p);
        if (k3_hparse(in + p, &f, fl)) { p++; continue; }
        size_t q = p, cnt = 0;
        while (q + 4 <= n) {
            k3_fr g;
            if (k3_hparse(in + q, &g, fl) || !k3_hsame(in + p, in + q) || g.len > n - q) break;
            q += g.len; cnt++;
        }
        int chained = cnt >= K3_MINRUN || (cnt == 1 && q == n && p == 0);
        if (!chained) { p++; continue; }
        if (nr == cap) { k3_run *t = realloc(r, (cap *= 2) * sizeof *r); if (!t) { free(r); return (size_t)-1; } r = t; }
        r[nr].gap = p - last; r[nr].start = p; r[nr].end = q; r[nr].nfr = cnt; r[nr].freelen = fl; nr++;
        p = last = q;
    }
    *out = r;
    return nr;
}

/* the input holds chained Layer III frames (a run of at least 8, or one that fills the sample) */
static int kmp3_detect(const uint8_t *in, size_t n) {
    k3_run *r = NULL; size_t nr = k3_runs(in, n, &r); int ok = 0;
    if (nr != (size_t)-1) { for (size_t i = 0; i < nr; i++) if (r[i].nfr >= 8 || r[i].end - r[i].start >= n / 2) ok = 1; free(r); }
    return ok;
}
/* ultra (core/compress.c): MP3 blocks kmp3 is not tried on, decided from headers before any trial encode (the -U
 * format-route rule). Per run of frames, from its first 64 frames: no frame after the first uses the bit
 * reservoir (main_data_begin 0; a one-frame run: that frame), the first frame is mono at 22.05 kHz or less, or it is
 * CRC-protected. On the MP3 lane corpus (formats/mp3, rows/gate_analysis.md, rule R6; picked on dev, checked on holdout
 * and edge) these were all 8 files where kmp3 does not reach 90% of the quick reference, and 1 of the 61 where it does
 * (0.18% of kmp3's gain). Gated blocks are coded exactly as without kmp3. */
static int k3_gate_run(const uint8_t *in, size_t n, const k3_run *r) {
    int gate = 0, rsv = 0, mdb0 = 0; size_t k = 0, p = r->start; k3_fr f;
    while (k < 64 && p + 4 <= r->end && !k3_hparse(in + p, &f, r->freelen) && f.len <= r->end - p) {
        const size_t s = p + 4 + 2u * f.prot;                         /* side information: main_data_begin first */
        const unsigned mdb = s + 2 > n ? 0 : f.lsf ? in[s] : (unsigned)(in[s] << 1 | in[s + 1] >> 7);
        if (!k) { gate = (f.nch == 1 && k3_srt[f.sr9] <= 22050) || f.prot; mdb0 = mdb > 0; }
        else if (mdb) rsv = 1;
        p += f.len; k++;
    }
    if (k && !(k > 1 ? rsv : mdb0)) gate = 1;                         /* no reservoir */
    return gate;
}
/* A block (or input) is gated when the runs the rule above gates hold more than half of its frame bytes: a block that
 * starts with a few gated files and goes on with others (MP3 files joined) still takes kmp3. No frames: not gated. */
static int kmp3_gate(const uint8_t *in, size_t n) {
    k3_run *r = NULL; size_t nr = k3_runs(in, n, &r);
    if (nr == (size_t)-1) return 0;
    uint64_t gb = 0, tb = 0;
    for (size_t i = 0; i < nr; i++) { const uint64_t b = r[i].end - r[i].start; tb += b; if (k3_gate_run(in, n, &r[i])) gb += b; }
    free(r);
    return tb && gb * 2 > tb;
}
/* ---------------------------------------------------------------- varints */
static size_t k3_pv(uint8_t *p, uint64_t v) { size_t i = 0; while (v >= 128) { p[i++] = (uint8_t)(v | 128); v >>= 7; } p[i++] = (uint8_t)v; return i; }
static int k3_gv(const uint8_t *p, size_t n, size_t *i, uint64_t *v) {
    uint64_t x = 0; int s = 0;
    while (*i < n && s < 63) { uint8_t b = p[(*i)++]; x |= (uint64_t)(b & 127) << s; if (!(b & 128)) { *v = x; return 0; } s += 7; }
    return -1;
}

/* ---------------------------------------------------------------- one frame, both directions */
static void k3_header(k3_st_t *S, uint8_t *h) {
    k3_m *m = &S->m; int same = 1;
    for (int b = 0; b < 32; b++) {
        int pb = (S->ph[b >> 3] >> (7 - (b & 7))) & 1;
        uint32_t hh[2] = { K3_H4(0x900, (uint32_t)b, (uint32_t)pb, (uint32_t)same), K3_H3(0x901, (uint32_t)b, (uint32_t)(h[b >> 3] >> (8 - (b & 7))) & 0xff) };
        int bit = k3_code(m, (h[b >> 3] >> (7 - (b & 7))) & 1, hh, 2, 200 + (b & 31), (b & 31) | (same << 5) | 128);
        if (m->dec) { if (bit) h[b >> 3] |= (uint8_t)(0x80 >> (b & 7)); else h[b >> 3] &= (uint8_t)~(0x80 >> (b & 7)); }
        same &= bit == pb;
    }
    memcpy(S->ph, h, 4);
}
/* Code one frame. Encoder: f parsed (opq set), gd/stuff parsed, *sb the main data start in R; decoder: f->h holds the
 * previous header on entry and everything is decoded, the main data written into R. P: the payload's offset in R,
 * *E: end of the last decoded main data in R (bytes), updated. Returns 0, or -1 on a corrupt stream (decoder). */
static int k3_frame(k3_st_t *S, k3_fr *f, uint32_t fl, k3_gd *gd, uint8_t *stuff, uint8_t *R, size_t rcap, size_t P, size_t *E, size_t *sb) {
    k3_m *m = &S->m; const int dec = m->dec;
    k3_header(S, f->h);
    if (dec && (k3_hparse(f->h, f, fl) || f->plen > rcap - P)) { K3_DBG; return -1; }
    { uint32_t h[1] = { K3_H2(0xA00, f->prot) }; if (f->prot) f->crcok = (uint8_t)k3_code(m, f->crcok, h, 1, 170, 252); else f->crcok = 0; }
    if (f->prot && !f->crcok) f->crc = (uint16_t)k3_num(m, f->crc, 16, 0xA01, 0xA02, 171);
    { uint32_t h[2] = { 0xA10, K3_H2(0xA11, (uint32_t)S->popq) }; f->opq = (uint8_t)k3_code(m, f->opq, h, 2, 172, 253); }
    if (dec) { memset(f->g, 0, sizeof f->g); f->priv = 0; f->scfsi[0] = f->scfsi[1] = 0; }
    k3_side(S, f, f->opq);
    S->popq = f->opq;
    if (f->opq) {
        f->mdb = (uint16_t)k3_num(m, f->mdb, f->lsf ? 8 : 9, K3_H2(0xA20, f->lsf), 0xA21, 173);
        memset(S->prev, 0, sizeof S->prev);
        return 0;
    }
    for (int g = 0; g < f->ngr; g++) for (int c = 0; c < f->nch; c++)   /* as k3_gparse requires (decoder: a corrupt stream) */
        if (f->g[g][c].bv > 288 || (f->g[g][c].ws && f->g[g][c].bt == 0)) { K3_DBG; return -1; }
    size_t gap = dec ? 0 : *sb - *E;
    {
        uint32_t h[2] = { 0xA30, K3_H2(0xA31, (uint32_t)S->pgap) };
        int any = k3_code(m, gap > 0, h, 2, 174, 254);
        if (any) gap = k3_big(m, (uint32_t)(gap - 1), 0xA32) + 1;
        else gap = 0;
        S->pgap = any;
    }
    size_t Sb = *E + gap;
#ifdef K3_DEBUG
    if (getenv("K3_TRACE")) fprintf(stderr, "%s E %zu gap %zu P %zu T", dec ? "D" : "E", *E, gap, P);
#endif
    if (dec) {
        if (Sb > P || P - Sb >= (f->lsf ? 256u : 512u)) { K3_DBG; return -1; }
        f->mdb = (uint16_t)(P - Sb); *sb = Sb;
    }
    int gi = 0;
    for (int g = 0; g < f->ngr; g++) for (int c = 0; c < f->nch; c++, gi++) {
        if (dec) memset(&gd[gi], 0, sizeof gd[gi]);
        k3_lines(S, f, g, c, &gd[gi], stuff + gi * 4096);
#ifdef K3_DEBUG
        if (getenv("K3_TRACE")) { const k3_gi *q = &f->g[g][c]; uint32_t hs = 0; for (int i = 0; i < 576; i++) hs = hs * 31 + (uint32_t)gd[gi].ix[i];
            uint32_t hf = 0; for (int i = 0; i < gd[gi].nsf; i++) hf = hf * 31 + gd[gi].sf[i];
            fprintf(stderr, "%s g%d c%d bv %d gg %d sfc %d ws %d ts %d %d %d r %d %d q %d st %d nsf %d hs %08x hf %08x\n", dec ? "D" : "E", g, c, q->bv, q->gg, q->sfc, q->ws, q->ts[0], q->ts[1], q->ts[2], q->r0, q->r1, gd[gi].q, gd[gi].st, gd[gi].nsf, hs, hf); }
#endif
    }
    size_t T = 0;
    if (dec) {   /* rebuild the Huffman bits into R */
        k3_bo b = { R, Sb * 8, (P + f->plen) * 8, 0 }; gi = 0;
        for (int g = 0; g < f->ngr; g++) for (int c = 0; c < f->nch; c++, gi++) {
            int nb = k3_gwrite(f, g, c, &b, &gd[gi], stuff + gi * 4096);
            if (nb < 0) { K3_DBG; return -1; }
            f->g[g][c].p23 = (uint16_t)nb;
        }
    }
    for (int g = 0; g < f->ngr; g++) for (int c = 0; c < f->nch; c++) T += f->g[g][c].p23;
    size_t endb = Sb * 8 + T, eB = (endb + 7) / 8;
#ifdef K3_DEBUG
    if (getenv("K3_TRACE")) fprintf(stderr, " %zu\n", T);
#endif
    if (eB > P + f->plen) { K3_DBG; return -1; }
    for (size_t b = endb; b < eB * 8; b++) {   /* pad bits of the last byte */
        uint32_t h2[1] = { K3_H2(0xA40, (uint32_t)(b & 7)) };
        uint8_t msk = (uint8_t)(0x80 >> (b & 7));
        int bit = k3_code(m, (R[b >> 3] & msk) != 0, h2, 1, 176, 255);
        if (dec) { if (bit) R[b >> 3] |= msk; else R[b >> 3] &= (uint8_t)~msk; }
    }
    *E = eB;
    return 0;
}

/* ---------------------------------------------------------------- encoder */
typedef struct { uint8_t *p; size_t n, cap; int err; } k3_buf;
static void k3_app(k3_buf *b, const uint8_t *s, size_t n) {
    if (b->err) return;
    if (b->n + n > b->cap) { size_t c = b->cap ? b->cap : 4096; while (c < b->n + n) c *= 2; uint8_t *t = realloc(b->p, c); if (!t) { b->err = 1; return; } b->p = t; b->cap = c; }
    if (n) memcpy(b->p + b->n, s, n);
    b->n += n;
}
static int kmp3_decompress(const uint8_t *in, size_t cn, uint8_t *out, size_t n);
static _Thread_local size_t k3_stats[4];   /* (tests; per thread) frames decoded, frames opaque, raw bytes, coded bytes of the last encode */
static size_t kmp3_encode(const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    k3_init();
    k3_run *runs = NULL; size_t nr = k3_runs(in, n, &runs);
    if (nr == (size_t)-1) return 0;
    size_t fb = 0, mf = 0; for (size_t i = 0; i < nr; i++) { fb += runs[i].end - runs[i].start; if (runs[i].nfr > mf) mf = runs[i].nfr; }
    if (!nr || fb < n / 4 || fb < 2048) { free(runs); return 0; }
    k3_st_t *S = calloc(1, sizeof *S); k3_buf ctrl = { 0 }, raw = { 0 };
    uint8_t *ac = malloc(n + 65536), *R = malloc(n + 8), *stuff = malloc(4096 * 4);
    k3_fr *fr = malloc(sizeof(k3_fr) * mf); k3_gd *gd = malloc(sizeof(k3_gd) * 4);
    size_t res = 0, ndec = 0, nopq = 0;
    if (!S || !ac || !R || !stuff || !fr || !gd || k3_m_init(&S->m, n)) goto done;
    S->m.rc = (k3_rc){ 0, 0xffffffffu, 0, NULL, NULL, ac, ac + n + 65536, 0 };
    uint8_t vb[16]; k3_app(&ctrl, vb, k3_pv(vb, nr));
    size_t pos = 0;
    for (size_t ri = 0; ri < nr; ri++) {
        const k3_run *ru = &runs[ri];
        k3_app(&raw, in + pos, ru->gap); pos += ru->gap;
        k3_app(&ctrl, vb, k3_pv(vb, ru->gap)); k3_app(&ctrl, vb, k3_pv(vb, ru->nfr)); k3_app(&ctrl, vb, k3_pv(vb, ru->freelen));
        size_t rl = 0, p = pos;
        for (size_t k = 0; k < ru->nfr; k++) {
            k3_fr *f = &fr[k]; k3_hparse(in + p, f, ru->freelen);
            const uint8_t *si = in + p + 4 + 2 * f->prot;
            f->crc = f->prot ? (uint16_t)(in[p + 4] << 8 | in[p + 5]) : 0;
            f->crcok = f->prot && k3_crc16(f->h, si, f->silen) == f->crc;
            k3_siparse(si, f);
            memcpy(R + rl, si + f->silen, f->plen); rl += f->plen; p += f->len;
        }
        size_t E = 0, P = 0;
        for (size_t k = 0; k < ru->nfr; k++) {
            k3_fr *f = &fr[k];
            int ok = P >= f->mdb && P - f->mdb >= E;
            size_t Sb = ok ? P - f->mdb : 0, T = 0;
            for (int g = 0; g < f->ngr; g++) for (int c = 0; c < f->nch; c++) T += f->g[g][c].p23;
            if (ok && Sb * 8 + T > (P + f->plen) * 8) ok = 0;
            if (ok) {
                k3_bi b = { R, Sb * 8, (P + f->plen) * 8, 0 }; int gi = 0;
                for (int g = 0; g < f->ngr && ok; g++) for (int c = 0; c < f->nch && ok; c++, gi++)
                    if (k3_gparse(f, g, c, &b, &gd[gi], stuff + gi * 4096)) ok = 0;
#ifdef K3_DEBUG
                    else { static uint8_t tb[1024]; k3_bo o = { tb, 0, 8192, 0 }; int nb = k3_gwrite(f, g, c, &o, &gd[gi], stuff + gi * 4096);
                           if (nb != f->g[g][c].p23) fprintf(stderr, "gwrite %d vs p23 %d frame %zu q %d st %d\n", nb, f->g[g][c].p23, k, gd[gi].q, gd[gi].st); }
#endif
            }
            f->opq = !ok; ndec += ok; nopq += !ok;
            size_t E0 = E;
            uint8_t hsave[4]; memcpy(hsave, f->h, 4);
            k3_frame(S, f, ru->freelen, gd, stuff, R, n, P, &E, &Sb);
            memcpy(f->h, hsave, 4);
            if (ok) k3_app(&raw, R + E0, Sb - E0);
            P += f->plen;
        }
        k3_app(&raw, R + E, rl - E);
        pos = p;
    }
    k3_app(&raw, in + pos, n - pos);
    k3_app(&ctrl, vb, k3_pv(vb, n - pos));
    { k3_rc *r = &S->m.rc; for (int i = 0; i < 4; i++) { if (r->out < r->oend) *r->out++ = (uint8_t)(r->x1 >> 24); else r->err = 1; r->x1 <<= 8; } }
    if (S->m.rc.err || ctrl.err || raw.err) goto done;
    size_t acn = (size_t)(S->m.rc.out - ac);
    uint8_t rc_id = 0; size_t rzn = raw.n; uint8_t *rz = NULL;
    if (raw.n > 64) {   /* raw bytes: KLZMA when smaller */
        codec_ctx x; memset(&x, 0, sizeof x);
        size_t bc = codec_bound(R_LZMA, raw.n) + 64; rz = malloc(bc);
        size_t z = rz ? codec_compress(&x, R_LZMA, 9, raw.p, raw.n, rz, bc) : 0;
        if (z && z < raw.n) { rc_id = C_KLZMA; rzn = z; }
    }
    size_t tot = K3_HDR + ctrl.n + rzn + acn;
    if (tot <= cap && tot < n) {
        out[0] = 1; out[1] = rc_id; out[2] = out[3] = 0;
        kimg_p32(out + 4, (uint32_t)ctrl.n); kimg_p32(out + 8, (uint32_t)raw.n); kimg_p32(out + 12, (uint32_t)rzn);
        memcpy(out + K3_HDR, ctrl.p, ctrl.n);
        memcpy(out + K3_HDR + ctrl.n, rc_id ? rz : raw.p, rzn);
        memcpy(out + K3_HDR + ctrl.n + rzn, ac, acn);
        res = tot;
    }
    k3_stats[0] = ndec; k3_stats[1] = nopq; k3_stats[2] = raw.n; k3_stats[3] = acn;
    free(rz);
done:
    if (S) free(S->m.t);
    free(S); free(ctrl.p); free(raw.p); free(ac); free(R); free(stuff); free(fr); free(gd); free(runs);
    return res;
}
/* encode, then decode and compare: a block that does not come back exactly is not written with this codec */
/* kmp3_compress with the direct bar (core/blocks.c): 0 unless the payload is at most NUM/DEN of ref, the check decode
 * run only then */
static size_t kmp3_compress_bar(const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t ref) {
    if (n < 2048 || n > ((size_t)1 << 31)) return 0;
    size_t z = kmp3_encode(in, n, out, cap);
    if (!z || (uint64_t)z * KMP3_DIRECT_DEN > (uint64_t)ref * KMP3_DIRECT_NUM) return 0;
    uint8_t *chk = malloc(n);
    if (!chk) return 0;
    int bad = kmp3_decompress(out, z, chk, n) || memcmp(chk, in, n);
    free(chk);
    return bad ? 0 : z;
}
static size_t kmp3_compress(const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    if (n < 2048 || n > ((size_t)1 << 31)) return 0;
    size_t z = kmp3_encode(in, n, out, cap);
    if (!z) return 0;
    uint8_t *chk = malloc(n);
    if (!chk) return 0;
    int bad = kmp3_decompress(out, z, chk, n) || memcmp(chk, in, n);
#ifdef K3_DEBUG
    if (bad) { size_t i = 0; int r = kmp3_decompress(out, z, chk, n); while (i < n && chk[i] == in[i]) i++; fprintf(stderr, "kmp3 verify: ret %d first diff %zu of %zu\n", r, i, n); }
#endif
    free(chk);
    return bad ? 0 : z;
}
/* ultra, an input larger than KMP3_BLOCK that sniffs as MP3 (core/compress.c): whether kmp3 is used on it, in
 * KMP3_BLOCK blocks. Smaller blocks pay only when kmp3 codes them; for stock ultra the mode's larger block is as small
 * or smaller (a 21 MB file of 0.8 MB MP3 then text and binaries came out 2.5% larger in 8 MiB blocks), and a kmp3
 * attempt on a large block of other data costs time and memory for nothing. So kmp3 needs chained frames over at least
 * 7/8 of the input, and passing the direct bar (core/blocks.c) on the first KMP3_PROBE bytes of the first KMP3_BLOCK
 * stretch whose headers pass the gate (kmp3_gate on the stretch; the blocks themselves are gated in
 * core/compress.c); otherwise the input is coded as without kmp3. Depends on the input only (the block size is a
 * format decision). */
#define KMP3_PROBE (1u << 20)
static int kmp3_split(const uint8_t *in, size_t n) {
    k3_run *r = NULL; size_t nr = k3_runs(in, n, &r), cov = 0;
    if (nr == (size_t)-1) return 0;
    for (size_t i = 0; i < nr; i++) cov += r[i].end - r[i].start;
    free(r);
    if (cov < n - n / 8) return 0;
    size_t o = 0;
    while (o < n && kmp3_gate(in + o, n - o < KMP3_BLOCK ? n - o : KMP3_BLOCK)) o += KMP3_BLOCK;
    if (o >= n) return 0;                                  /* every stretch gated: no kmp3, no probe */
    in += o; n -= o;
    size_t pn = n < KMP3_PROBE ? n : KMP3_PROBE, cap = pn + pn / 8 + 65536, kz = 0, ref = 0;
    uint8_t *a = malloc(cap), *b = malloc(cap);
    if (a && b && (kz = kmp3_compress(in, pn, a, cap))) {
        codec_ctx x; memset(&x, 0, sizeof x);
        ref = codec_compress(&x, KMP3_REF_CODEC, KMP3_REF_LEVEL, in, pn, b, cap);
    }
    free(a); free(b);
    if (!ref || ref >= pn) ref = pn;
    return kz && (uint64_t)kz * KMP3_DIRECT_DEN <= (uint64_t)ref * KMP3_DIRECT_NUM;
}

/* ---------------------------------------------------------------- decoder */
static int kmp3_decompress(const uint8_t *in, size_t cn, uint8_t *out, size_t n) {
    k3_init();
    if (cn < K3_HDR || in[0] != 1 || (in[1] != 0 && in[1] != C_KLZMA) || in[2] || in[3]) return -1;
    size_t cl = kimg_g32(in + 4), rn = kimg_g32(in + 8), rzn = kimg_g32(in + 12);
    if (cl > cn - K3_HDR || rzn > cn - K3_HDR - cl || rn > n || (!in[1] && rzn != rn)) return -1;
    const uint8_t *ctl = in + K3_HDR, *rz = ctl + cl, *acp = rz + rzn;
    uint8_t *raw = malloc(rn ? rn : 1); if (!raw) return -1;
    if (in[1]) { codec_ctx x; memset(&x, 0, sizeof x); if (codec_decompress(&x, C_KLZMA, rz, rzn, raw, rn)) { free(raw); return -1; } }
    else memcpy(raw, rz, rn);
    int ret = -1; size_t ci = 0, rp = 0, pos = 0; uint64_t nr;
    k3_st_t *S = calloc(1, sizeof *S); uint8_t *R = malloc(n + 8), *stuff = malloc(4096 * 4);
    k3_fr *fr = NULL; k3_gd *gd = malloc(sizeof(k3_gd) * 4);
    if (!S || !R || !stuff || !gd || k3_m_init(&S->m, n)) K3_FAIL;
    S->m.dec = 1; S->m.rc = (k3_rc){ 0, 0xffffffffu, 0, acp, in + cn, NULL, NULL, 0 };
    for (int i = 0; i < 4; i++) S->m.rc.x = (S->m.rc.x << 8) | (S->m.rc.in < S->m.rc.end ? *S->m.rc.in++ : 0);
    if (k3_gv(ctl, cl, &ci, &nr) || nr > n) K3_FAIL;
    for (uint64_t ri = 0; ri < nr; ri++) {
        uint64_t gap, nf, fl;
        if (k3_gv(ctl, cl, &ci, &gap) || k3_gv(ctl, cl, &ci, &nf) || k3_gv(ctl, cl, &ci, &fl)) K3_FAIL;
        if (gap > n - pos || gap > rn - rp || nf == 0 || nf > (n - pos - gap) / K3_MINFR || fl > 65536) K3_FAIL;
        memcpy(out + pos, raw + rp, gap); pos += gap; rp += gap;
        k3_fr *t = realloc(fr, sizeof(k3_fr) * nf); if (!t) K3_FAIL; fr = t;
        size_t E = 0, P = 0, fend = pos;
        for (uint64_t k = 0; k < nf; k++) {
            k3_fr *f = &fr[k]; memcpy(f->h, S->ph, 4);
            size_t Sb = 0, E0 = E;
            if (P > n || k3_frame(S, f, (uint32_t)fl, gd, stuff, R, n, P, &E, &Sb)) K3_FAIL;
            if (k && !k3_hsame(fr[0].h, f->h)) K3_FAIL;
            if (f->len > n - fend) K3_FAIL;
            fend += f->len;
            if (!f->opq) {   /* the gap before this main data: raw bytes */
                if (Sb - E0 > rn - rp) K3_FAIL;
                memcpy(R + E0, raw + rp, Sb - E0); rp += Sb - E0;
            }
            P += f->plen;
            if (S->m.rc.err > 8) K3_FAIL;
        }
        if (P - E > rn - rp) K3_FAIL;
        memcpy(R + E, raw + rp, P - E); rp += P - E;
        size_t rq = 0;
        for (uint64_t k = 0; k < nf; k++) {   /* write the frames */
            k3_fr *f = &fr[k]; uint8_t *o = out + pos;
            memcpy(o, f->h, 4);
            uint8_t *si = o + 4 + 2 * f->prot;
            memset(si, 0, f->silen); k3_siwrite(si, f);
            if (f->prot) { uint16_t c = f->crcok ? k3_crc16(f->h, si, f->silen) : f->crc; o[4] = (uint8_t)(c >> 8); o[5] = (uint8_t)c; }
            memcpy(si + f->silen, R + rq, f->plen); rq += f->plen;
            pos += f->len;
        }
    }
    {
        uint64_t tail;
        if (k3_gv(ctl, cl, &ci, &tail) || tail != n - pos || tail != rn - rp || ci != cl) K3_FAIL;
        memcpy(out + pos, raw + rp, tail);
    }
    ret = 0;
done:
    if (S) free(S->m.t);
    free(S); free(R); free(stuff); free(fr); free(gd); free(raw);
    return ret;
}
#ifdef KOLMO_CODEC_REGISTRY
/* no decompress entry: kmp3 is decoded at block level only (core/decode.c), so a graph leaf (transforms/graph.c) that
 * names codec 56 is refused, as for gr6: a leaf is bounded by the graph's memory figure and by the frame's mode */
static const kolmo_codec codec_mp3 = { C_MP3, "kmp3", NULL, NULL, NULL, NULL };   /* written and decoded at block level */
#endif

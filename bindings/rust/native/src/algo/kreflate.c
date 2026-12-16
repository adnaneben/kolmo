/* Kolmo reflate (kreflate): exact reconstruction of DEFLATE streams. Copyright 2026 Adnane Aqartit and contributors,
 * Apache-2.0, except the parts marked below as following zlib, which keep zlib's licence. API in kreflate.h.
 *
 * Provenance. The approach (inflate the stream, predict the encoder's choices with a reference encoder, code only the
 * mispredictions with an adaptive arithmetic coder) is the published design of preflate (Dirk Steinke) and preflate-rs
 * (Microsoft), both Apache-2.0. This module was written from that design as their documentation describes it; their
 * source code was not consulted, nothing was copied or translated, and the format below is Kolmo's own (not
 * compatible with theirs). The reference encoder reproduces the decisions of zlib's deflate (Jean-loup Gailly and Mark
 * Adler): hash chains over three-byte hashes, the lazy and greedy parsers with their good/lazy/nice/chain parameters
 * and level table, the heap Huffman construction with its depth tie-break and length repair, and the run-length coding
 * of the code lengths. The parser (rf_predict, rf_pick and the candidate lists) is organised differently from zlib's
 * deflate.c. The range coder is the carry-propagating binary coder of the LZMA family, written for this module, with
 * count-based adaptive probabilities.
 *
 * ALTERED SOURCE VERSION. These parts follow zlib code closely, step for step and with zlib's names or shortened forms
 * of them, and are marked here as altered versions of it, not the original software:
 *   - rf_build_tree, rf_down and rf_smaller: trees.c's build_tree, gen_bitlen, pqdownheap and smaller() (zlib 1.2.x),
 *     reduced to the code lengths (no opt_len/static_len accounting, one structure instead of the tree arrays);
 *   - rf_ops_zlib: trees.c's scan_tree/send_tree run-length choice, writing operations instead of bits;
 *   - rf_presets: the values of deflate.c's configuration_table for levels 1-9;
 *   - rf_hd_build and rf_hd_sym: puff.c's construct() and decode() (Mark Adler, zlib 1.2.12 contrib/puff, version
 *     2.3), with a 9-bit lookup table added in front of the canonical decode; the length and distance tables
 *     (rf_lbase, rf_lext, rf_dbase, rf_dext) are puff's (RFC 1951's values).
 * The changes are Kolmo's contributors' (2026). The notices of zlib and puff follow unaltered; see also NOTICE.
 *
 * zlib (trees.c, deflate.c), from zlib.h of zlib 1.2.12:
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
 *
 * puff (contrib/puff/puff.c), from puff.h of zlib 1.2.12:
 *
 *  Copyright (C) 2002-2013 Mark Adler, all rights reserved
 *  version 2.3, 21 Jan 2013
 *
 *  This software is provided 'as-is', without any express or implied
 *  warranty.  In no event will the author be held liable for any damages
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
 *  Mark Adler    madler@alumni.caltech.edu
 *
 * Diff layout: three header bytes, the stream length, then one range-coded stream.
 *
 *   0xD1 | reference preset (0-10, rf_presets; bit 7: deep candidate search) | hash bits - 8 (low nibble), window
 *   bits - 8 (high nibble) | uvarint deflate length in bytes | range coder bytes
 *
 * Range-coded, per block: last-block flag; type; then
 *   stored:     the padding bits before LEN when not zero; LEN (or "as the previous stored block")
 *   compressed: the token count (not for the last block, which ends with the content); the tokens; for a dynamic
 *               block the code lengths against the predicted ones, the run-length coding of the lengths (one of three
 *               known schemes, or the operations one by one), and the code-length code lengths against the predicted
 * and after the last block the padding bits of the last byte when not zero.
 *
 * A token is coded at content position p from the candidate list of p: for each match length available there, the
 * nearest distance that gives it, found by walking a zlib-shaped hash chain (three-byte hash, newest first) up to a
 * depth limit. The reference encoder chooses from that list as zlib would (chain limit, nice length, lazy evaluation
 * against position p + 1, the greedy parser's insert limit), and the coder writes: literal or match (context: the
 * reference's decision); for a match, "the reference's choice", else "the longest candidate", else "the nearest
 * candidate", else the length explicitly and "the nearest distance for that length", else the rank of the chosen
 * position among the chain nodes that match at least that long, else the distance explicitly. So any token of any
 * encoder can be coded: a zlib stream costs well under a hundredth of a bit per token, an encoder with other
 * heuristics a fraction of a bit to a few bits per match.
 *
 * The analysis picks the reference parameters by coding the first RF_TRIAL_TOKENS tokens with each preset (zlib's
 * nine levels, an exhaustive lazy parser, an exhaustive greedy parser), then with other hash sizes and the deep
 * search, and keeps the cheapest; a long stream whose runner-up was close is coded with both.
 *
 * Both directions run the same routine (rf_run): each decision goes through rf_bit, which encodes the known value or
 * decodes it, so the encoder and the decoder cannot drift apart. The decoder never trusts the diff: lengths, counts
 * and positions are checked against the raw bytes and the output bound, and the candidate search has a work budget
 * that the analysis also obeys (a stream that would exceed it is refused at analysis). */
#include "kreflate.h"
#include <stdlib.h>
#include <string.h>

#define RF_MAGIC     0xD1
#define RF_WSIZE     32768u
#define RF_WMASK     32767u
#define RF_MAXDEEP   4096u
#define RF_HARD_MAXRAW ((size_t)0x7fff0000u)
#define RF_TRIAL_TOKENS 40000u

static const uint16_t rf_lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t  rf_lext[29]  = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t rf_dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t  rf_dext[30]  = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static const uint8_t  rf_clord[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

static inline int rf_bsr(uint32_t x) { return 31 ^ __builtin_clz(x); }   /* x != 0 */
static inline int rf_lsym(int len) {   /* length 3..258 -> index into rf_lbase */
    if (len == 258) return 28;
    if (len <= 10) return len - 3;
    const int nb = rf_bsr((uint32_t)len - 3) - 2;   /* extra bits: 1..5 */
    return 4 + 4 * nb + (((len - 3) >> nb) & 3);
}
static inline int rf_dsym(uint32_t dist) {   /* distance 1..32768 -> 0..29 */
    const uint32_t d = dist - 1;
    if (d < 4) return (int)d;
    const int nb = rf_bsr(d);
    return 2 * nb + (int)((d >> (nb - 1)) & 1);
}

/* ---------------------------------------------------------------- range coder ---------------------------------- */
/* P(bit = 0) as a 32-bit fraction and the number of bits seen (saturating): the estimate moves by 1/(n + 2) of the
 * distance to the observed bit, so a context that always answers the same costs about log2(n) bits in total, and an
 * old context still adapts at 1/256. Integer arithmetic only. */
typedef struct { uint32_t p, n; } rfp;
#define RF_PINIT(m, prob, cnt) do { (m).p = (uint32_t)((prob) * 65536.0) << 16; (m).n = (cnt); } while (0)
typedef struct {
    int enc, err;
    uint64_t low; uint32_t range; uint8_t cache; uint64_t csize;
    uint8_t *buf; size_t len, cap;
    uint32_t code; const uint8_t *in; size_t inn, inpos, over;
} rf_rc;

static void rc_putb(rf_rc *c, uint8_t v) {
    if (c->len == c->cap) {
        const size_t nc = c->cap ? c->cap * 2 : 256;
        uint8_t *nb = realloc(c->buf, nc);
        if (!nb) { c->err = KRF_E_NOMEM; return; }
        c->buf = nb; c->cap = nc;
    }
    c->buf[c->len++] = v;
}
static void rc_shift(rf_rc *c) {
    if ((uint32_t)c->low < 0xFF000000u || (c->low >> 32) != 0) {
        const uint8_t carry = (uint8_t)(c->low >> 32);
        uint8_t t = c->cache;
        do { rc_putb(c, (uint8_t)(t + carry)); t = 0xFF; } while (--c->csize != 0);
        c->cache = (uint8_t)((uint32_t)c->low >> 24);
    }
    c->csize++;
    c->low = (uint64_t)((uint32_t)c->low << 8);
}
static inline uint32_t rc_getb(rf_rc *c) {
    if (c->inpos < c->inn) return c->in[c->inpos++];
    if (++c->over > 16) c->err = KRF_E_INVALID;   /* far past the end: no valid diff reads this much */
    return 0;
}
static void rc_enc_init(rf_rc *c) { memset(c, 0, sizeof *c); c->enc = 1; c->range = 0xFFFFFFFFu; c->csize = 1; }
/* Ends the stream on the value in [low, low + range) with the most trailing zero bits: the decoder reads zeros past
 * the end, so the trailing zero bytes are not stored. The first byte the coder emits is always 0 and is not stored. */
static void rc_enc_flush(rf_rc *c) {
    for (int k = 31; k >= 0; k--) {
        const uint64_t m = ((uint64_t)1 << k) - 1, v = (c->low + m) & ~m;
        if (v < c->low + c->range) { c->low = v; break; }
    }
    for (int i = 0; i < 5; i++) rc_shift(c);
    while (c->len > 1 && c->buf[c->len - 1] == 0) c->len--;
}
static void rc_dec_init(rf_rc *c, const uint8_t *in, size_t n) {
    memset(c, 0, sizeof *c); c->range = 0xFFFFFFFFu; c->in = in; c->inn = n;
    for (int i = 0; i < 4; i++) c->code = (c->code << 8) | rc_getb(c);
}
static inline void rf_adapt(rfp *p, int bit) {
    const int64_t d = ((int64_t)(bit ? 0 : 0xFFFFFFFFu) - (int64_t)p->p) / (int64_t)(p->n + 2);
    p->p = (uint32_t)((int64_t)p->p + d);
    if (p->n < 254) p->n++;
}
static inline uint32_t rf_p15(const rfp *p) { const uint32_t q = p->p >> 17; return q < 16 ? 16 : q > 32752 ? 32752 : q; }
#ifdef KRF_DEBUG
#include <math.h>
static double krf_cost[16], krf_cnt[16]; static int krf_cat;
#define RF_CAT(k) (krf_cat = (k))
#else
#define RF_CAT(k) ((void)0)
#endif
/* Codes one bit with an adaptive probability: encodes `bit`, or ignores it and returns the decoded one. */
static inline int rf_bit(rf_rc *c, rfp *p, int bit) {
    const uint32_t bound = (c->range >> 15) * rf_p15(p);
    if (c->enc) {
        if (!bit) c->range = bound; else { c->low += bound; c->range -= bound; }
        while (c->range < (1u << 24)) { c->range <<= 8; rc_shift(c); }
    } else {
        if (c->code < bound) { c->range = bound; bit = 0; } else { c->code -= bound; c->range -= bound; bit = 1; }
        while (c->range < (1u << 24)) { c->range <<= 8; c->code = (c->code << 8) | rc_getb(c); }
    }
#ifdef KRF_DEBUG
    if (c->enc) { const double q = rf_p15(p) / 32768.0; krf_cost[krf_cat] += -log2(bit ? 1 - q : q); krf_cnt[krf_cat]++; }
#endif
    rf_adapt(p, bit);
    return bit;
}
static uint32_t rf_direct(rf_rc *c, int nb, uint32_t v) {   /* nb equiprobable bits, most significant first */
    uint32_t r = 0;
    for (int i = nb - 1; i >= 0; i--) {
        int bit = (int)((v >> i) & 1);
        c->range >>= 1;
        if (c->enc) { if (bit) c->low += c->range; while (c->range < (1u << 24)) { c->range <<= 8; rc_shift(c); } }
        else {
            bit = c->code >= c->range; if (bit) c->code -= c->range;
            while (c->range < (1u << 24)) { c->range <<= 8; c->code = (c->code << 8) | rc_getb(c); }
        }
        r = r << 1 | (uint32_t)bit;
    }
#ifdef KRF_DEBUG
    if (c->enc) krf_cost[krf_cat] += nb;
#endif
    return r;
}
static uint32_t rf_tree(rf_rc *c, rfp *m, int nb, uint32_t v) {   /* an nb-bit value through a binary tree of 1 << nb models */
    uint32_t idx = 1;
    for (int i = nb - 1; i >= 0; i--) idx = idx << 1 | (uint32_t)rf_bit(c, m + idx, (int)((v >> i) & 1));
    return idx - (1u << nb);
}
static uint32_t rf_gamma(rf_rc *c, rfp *m, uint32_t v) {   /* v < 2^31: bit length in unary (adaptive), then the bits */
    const uint32_t x = v + 1;
    int nb = c->enc ? rf_bsr(x) : 0, i = 0;
    while (i < 31 && rf_bit(c, m + i, i < nb)) i++;
    nb = i;
    return ((1u << nb) | rf_direct(c, nb, x & ((1u << nb) - 1))) - 1;
}

/* ---------------------------------------------------------------- deflate reader ------------------------------- */
typedef struct { const uint8_t *p; size_t n, pos; uint64_t bb; int bc; } rf_br;
static inline void br_fill(rf_br *b) {
    while (b->bc <= 56) { const uint64_t v = b->pos < b->n ? b->p[b->pos] : 0; b->pos++; b->bb |= v << b->bc; b->bc += 8; }
}
static inline uint32_t br_peek(rf_br *b, int k) { br_fill(b); return (uint32_t)(b->bb & ((1u << k) - 1)); }
static inline void br_skip(rf_br *b, int k) { b->bb >>= k; b->bc -= k; }
static inline uint32_t br_get(rf_br *b, int k) { const uint32_t v = br_peek(b, k); br_skip(b, k); return v; }
static inline uint64_t br_bitpos(const rf_br *b) { return (uint64_t)b->pos * 8 - (uint64_t)b->bc; }

typedef struct { uint16_t fast[512]; uint16_t count[16], sym[288]; int maxlen; } rf_hd;
/* 0: complete code, 1: incomplete, 2: no codes, -1: over-subscribed */
static int rf_hd_build(rf_hd *h, const uint8_t *len, int n) {
    uint16_t offs[16], next[16]; int left = 1;
    memset(h->count, 0, sizeof h->count); memset(h->fast, 0, sizeof h->fast); h->maxlen = 0;
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    for (int l = 1; l <= 15; l++) { left <<= 1; left -= h->count[l]; if (left < 0) return -1; if (h->count[l]) h->maxlen = l; }
    offs[1] = 0; for (int l = 1; l < 15; l++) offs[l + 1] = (uint16_t)(offs[l] + h->count[l]);
    for (int i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = (uint16_t)i;
    uint32_t code = 0;
    for (int l = 1; l <= 15; l++) { code = (code + h->count[l - 1]) << 1; next[l] = (uint16_t)code; }
    for (int i = 0; i < n; i++) {
        const int l = len[i];
        if (!l || l > 9) continue;
        uint32_t cd = next[l]++, rev = 0;
        for (int k = 0; k < l; k++) rev |= ((cd >> k) & 1) << (l - 1 - k);
        for (uint32_t k = rev; k < 512; k += 1u << l) h->fast[k] = (uint16_t)(l << 9 | i);
    }
    return h->maxlen == 0 ? 2 : left > 0 ? 1 : 0;
}
static inline int rf_hd_sym(rf_br *b, const rf_hd *h) {
    uint32_t v = br_peek(b, 15);
    const uint16_t e = h->fast[v & 511];
    if (e) { br_skip(b, e >> 9); return e & 511; }
    int code = 0, first = 0, index = 0;
    for (int l = 1; l <= 15; l++) {
        code |= (int)(v & 1); v >>= 1;
        const int cnt = h->count[l];
        if (code - cnt < first) { br_skip(b, l); return h->sym[index + (code - first)]; }
        index += cnt; first += cnt; first <<= 1; code <<= 1;
    }
    return -1;
}

/* One parsed block. Tokens: a literal is 0; a match is length << 16 | distance (32768 fits in 16 bits), with bit 31
 * set when length 258 was written as code 284 with extra 31 (valid, and some encoders do it). */
#define RF_TOK(len, dist) ((uint32_t)(len) << 16 | (uint32_t)(dist))
#define RF_ALT 0x80000000u
typedef struct {
    int final, type, padn;
    uint32_t pad, slen, ntok;
    int hlit, hdist, hclen, nops;
    uint8_t len[320], cl[19], osym[320], oext[320];
} rf_blk;
typedef struct { uint32_t *v; size_t cap; } rf_tokv;
typedef struct { rf_hd fl, fd, dl, dd, cl; int fixed_ready; } rf_inf;

static int rf_tok_room(rf_tokv *t, size_t need) {
    if (need <= t->cap) return 0;
    size_t nc = t->cap ? t->cap : 4096;
    while (nc < need) nc *= 2;
    uint32_t *nv = realloc(t->v, nc * sizeof *nv);
    if (!nv) return KRF_E_NOMEM;
    t->v = nv; t->cap = nc; return 0;
}

/* Parses the next block. out != NULL: the content is written to the growable buffer *out (capacity *ocap) at *pos;
 * out == NULL: only *pos advances (the second pass, over a stream the first pass has accepted). */
static int rf_parse_block(rf_br *b, rf_inf *I, rf_blk *k, rf_tokv *tv, uint8_t **out, size_t *ocap, size_t *pos, size_t maxraw) {
    k->final = (int)br_get(b, 1); k->type = (int)br_get(b, 2); k->ntok = 0;
    if (k->type == 3) return KRF_E_INVALID;
    if (k->type == 0) {
        k->padn = b->bc & 7; k->pad = br_get(b, k->padn);
        const uint32_t ln = br_get(b, 16), nl = br_get(b, 16);
        if ((ln ^ nl) != 0xFFFFu) return KRF_E_INVALID;
        const size_t at = b->pos - (size_t)(b->bc >> 3);   /* byte-aligned here */
        if (at > b->n || ln > b->n - at) return KRF_E_INVALID;
        if (ln > maxraw - *pos) return KRF_E_LIMIT;
        if (out) {
            if (*pos + ln > *ocap) {
                size_t nc = *ocap ? *ocap : 65536; while (nc < *pos + ln) nc *= 2;
                uint8_t *nb = realloc(*out, nc); if (!nb) return KRF_E_NOMEM;
                *out = nb; *ocap = nc;
            }
            if (ln) memcpy(*out + *pos, b->p + at, ln);
        }
        *pos += ln; k->slen = ln;
        b->pos = at + ln; b->bb = 0; b->bc = 0;
        return 0;
    }
    const rf_hd *hl, *hdd;
    if (k->type == 1) {
        if (!I->fixed_ready) {
            uint8_t fl[288], fd[30];
            for (int i = 0; i < 288; i++) fl[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            memset(fd, 5, sizeof fd);
            rf_hd_build(&I->fl, fl, 288); rf_hd_build(&I->fd, fd, 30); I->fixed_ready = 1;
        }
        hl = &I->fl; hdd = &I->fd;
    } else {
        k->hlit = (int)br_get(b, 5) + 257; k->hdist = (int)br_get(b, 5) + 1; k->hclen = (int)br_get(b, 4) + 4;
        if (k->hlit > 286 || k->hdist > 30) return KRF_E_INVALID;
        memset(k->cl, 0, sizeof k->cl);
        for (int i = 0; i < k->hclen; i++) k->cl[rf_clord[i]] = (uint8_t)br_get(b, 3);
        if (rf_hd_build(&I->cl, k->cl, 19) != 0) return KRF_E_INVALID;
        const int total = k->hlit + k->hdist; int i = 0; k->nops = 0;
        while (i < total) {
            const int s = rf_hd_sym(b, &I->cl);
            int rep, ext = 0; uint8_t val = 0;
            if (s < 0) return KRF_E_INVALID;
            if (s < 16) { rep = 1; val = (uint8_t)s; }
            else if (s == 16) { if (i == 0) return KRF_E_INVALID; ext = (int)br_get(b, 2); rep = 3 + ext; val = k->len[i - 1]; }
            else if (s == 17) { ext = (int)br_get(b, 3); rep = 3 + ext; }
            else { ext = (int)br_get(b, 7); rep = 11 + ext; }
            if (i + rep > total) return KRF_E_INVALID;
            k->osym[k->nops] = (uint8_t)s; k->oext[k->nops] = (uint8_t)ext; k->nops++;
            while (rep--) k->len[i++] = val;
        }
        if (k->len[256] == 0) return KRF_E_INVALID;
        int st = rf_hd_build(&I->dl, k->len, k->hlit);
        if (st < 0 || (st == 1 && I->dl.maxlen != 1)) return KRF_E_INVALID;
        st = rf_hd_build(&I->dd, k->len + k->hlit, k->hdist);
        if (st < 0 || (st == 1 && I->dd.maxlen != 1)) return KRF_E_INVALID;
        hl = &I->dl; hdd = &I->dd;
    }
    size_t p = *pos; uint32_t nt = 0;
    for (;;) {
        if (b->pos > b->n + 16) return KRF_E_INVALID;   /* reading zeros past the end */
        const int s = rf_hd_sym(b, hl);
        if (s < 0) return KRF_E_INVALID;
        if (s == 256) break;
        if (nt >= tv->cap) { const int e = rf_tok_room(tv, (size_t)nt + 1); if (e) return e; }
        if (s < 256) {
            if (p >= maxraw) return KRF_E_LIMIT;
            if (out) {
                if (p >= *ocap) {
                    const size_t nc = *ocap ? *ocap * 2 : 65536;
                    uint8_t *nb = realloc(*out, nc); if (!nb) return KRF_E_NOMEM;
                    *out = nb; *ocap = nc;
                }
                (*out)[p] = (uint8_t)s;
            }
            p++; tv->v[nt++] = 0;
            continue;
        }
        if (s > 285) return KRF_E_INVALID;
        const int li = s - 257;
        const uint32_t ex = br_get(b, rf_lext[li]);
        const uint32_t len = rf_lbase[li] + ex;
        const int ds = rf_hd_sym(b, hdd);
        if (ds < 0 || ds > 29) return KRF_E_INVALID;
        const uint32_t dist = rf_dbase[ds] + br_get(b, rf_dext[ds]);
        if (dist > p) return KRF_E_INVALID;
        if (len > maxraw - p) return KRF_E_LIMIT;
        if (out) {
            if (p + len > *ocap) {
                size_t nc = *ocap ? *ocap : 65536; while (nc < p + len) nc *= 2;
                uint8_t *nb = realloc(*out, nc); if (!nb) return KRF_E_NOMEM;
                *out = nb; *ocap = nc;
            }
            uint8_t *o = *out + p;
            const uint8_t *src = o - dist;
            for (uint32_t i = 0; i < len; i++) o[i] = src[i];
        }
        p += len;
        tv->v[nt++] = RF_TOK(len, dist) | (li == 27 && ex == 31 ? RF_ALT : 0);
    }
    *pos = p; k->ntok = nt;
    return 0;
}

/* ---------------------------------------------------------------- reference encoder: Huffman lengths ----------- */
/* Code lengths as zlib builds them: a heap Huffman tree whose ties go to the shallower subtree, then the repair that
 * moves leaves when a code would be longer than maxlen. Fewer than two used symbols: symbols 0 and/or 1 are added, as
 * zlib does. Returns the largest symbol with a code. elems <= 286. */
#define RF_HEAP (2 * 286 + 1)
typedef struct { uint32_t fr[RF_HEAP]; uint16_t dad[RF_HEAP], bl[RF_HEAP]; uint8_t depth[RF_HEAP]; int heap[RF_HEAP], hl; } rf_tb;
static inline int rf_smaller(const rf_tb *t, int n, int m) {
    return t->fr[n] < t->fr[m] || (t->fr[n] == t->fr[m] && t->depth[n] <= t->depth[m]);
}
static void rf_down(rf_tb *t, int k) {
    const int v = t->heap[k]; int j = k << 1;
    while (j <= t->hl) {
        if (j < t->hl && rf_smaller(t, t->heap[j + 1], t->heap[j])) j++;
        if (rf_smaller(t, v, t->heap[j])) break;
        t->heap[k] = t->heap[j]; k = j; j <<= 1;
    }
    t->heap[k] = v;
}
static int rf_build_tree(rf_tb *t, const uint32_t *f, int elems, int maxlen, uint8_t *len) {
    int hm = RF_HEAP, maxc = -1, node, n, m, h;
    t->hl = 0;
    for (n = 0; n < elems; n++) { t->fr[n] = f[n]; t->bl[n] = 0; if (f[n]) { t->heap[++t->hl] = maxc = n; t->depth[n] = 0; } }
    while (t->hl < 2) { node = t->heap[++t->hl] = (maxc < 2 ? ++maxc : 0); t->fr[node] = 1; t->depth[node] = 0; }
    for (n = t->hl / 2; n >= 1; n--) rf_down(t, n);
    node = elems;
    do {
        n = t->heap[1]; t->heap[1] = t->heap[t->hl--]; rf_down(t, 1);
        m = t->heap[1];
        t->heap[--hm] = n; t->heap[--hm] = m;
        t->fr[node] = t->fr[n] + t->fr[m];
        t->depth[node] = (uint8_t)((t->depth[n] >= t->depth[m] ? t->depth[n] : t->depth[m]) + 1);
        t->dad[n] = t->dad[m] = (uint16_t)node;
        t->heap[1] = node++; rf_down(t, 1);
    } while (t->hl >= 2);
    t->heap[--hm] = t->heap[1];
    uint16_t blc[16] = {0}; int overflow = 0;
    t->bl[t->heap[hm]] = 0;
    for (h = hm + 1; h < RF_HEAP; h++) {
        n = t->heap[h];
        int bits = t->bl[t->dad[n]] + 1;
        if (bits > maxlen) { bits = maxlen; overflow++; }
        t->bl[n] = (uint16_t)bits;
        if (n > maxc) continue;
        blc[bits]++;
    }
    if (overflow) {
        do {
            int bits = maxlen - 1;
            while (bits > 0 && blc[bits] == 0) bits--;
            if (bits == 0) break;
            blc[bits]--; blc[bits + 1] = (uint16_t)(blc[bits + 1] + 2); blc[maxlen]--;
            overflow -= 2;
        } while (overflow > 0);
        for (int bits = maxlen; bits != 0; bits--) {
            n = blc[bits];
            while (n != 0 && h > hm) {
                m = t->heap[--h];
                if (m > maxc) continue;
                if (t->bl[m] != bits) t->bl[m] = (uint16_t)bits;
                n--;
            }
        }
    }
    for (n = 0; n < elems; n++) len[n] = (uint8_t)(n <= maxc ? t->bl[n] : 0);
    return maxc;
}

/* Run-length coding of code lengths, three known schemes. Each appends to os/oe from index k and returns the count. */
#define RF_OP(s, e) do { os[k] = (uint8_t)(s); oe[k] = (uint8_t)(e); k++; } while (0)
static int rf_ops_zlib(const uint8_t *len, int cnt, uint8_t *os, uint8_t *oe, int k) {   /* zlib's scan, one tree */
    int prevlen = -1, nextlen = len[0], count = 0, maxc = 7, minc = 4;
    if (nextlen == 0) { maxc = 138; minc = 3; }
    for (int n = 0; n < cnt; n++) {
        const int curlen = nextlen; nextlen = n + 1 < cnt ? len[n + 1] : -1;
        if (++count < maxc && curlen == nextlen) continue;
        if (count < minc) { while (count--) RF_OP(curlen, 0); }
        else if (curlen != 0) { if (curlen != prevlen) { RF_OP(curlen, 0); count--; } RF_OP(16, count - 3); }
        else if (count <= 10) RF_OP(17, count - 3);
        else RF_OP(18, count - 11);
        count = 0; prevlen = curlen;
        if (nextlen == 0) { maxc = 138; minc = 3; } else if (curlen == nextlen) { maxc = 6; minc = 3; } else { maxc = 7; minc = 4; }
    }
    return k;
}
static int rf_ops_greedy(const uint8_t *len, int cnt, uint8_t *os, uint8_t *oe, int k) {   /* longest runs first */
    int a = 0;
    while (a < cnt) {
        int e = a + 1; const int v = len[a];
        while (e < cnt && len[e] == v) e++;
        if (v == 0) {
            while (e - a >= 11) { const int x = e - a - 11 < 127 ? e - a - 11 : 127; RF_OP(18, x); a += 11 + x; }
            if (e - a >= 3) { const int x = e - a - 3 < 7 ? e - a - 3 : 7; RF_OP(17, x); a += 3 + x; }
        } else if (e - a >= 4) {
            RF_OP(v, 0); a++;
            do { const int x = e - a - 3 < 3 ? e - a - 3 : 3; RF_OP(16, x); a += 3 + x; } while (e - a >= 3);
        }
        while (a < e) { RF_OP(v, 0); a++; }
    }
    return k;
}
static int rf_ops_variant(int v, const uint8_t *len, int hlit, int hdist, uint8_t *os, uint8_t *oe) {
    if (v == 0) return rf_ops_zlib(len + hlit, hdist, os, oe, rf_ops_zlib(len, hlit, os, oe, 0));
    if (v == 1) return rf_ops_greedy(len, hlit + hdist, os, oe, 0);
    return rf_ops_zlib(len, hlit + hdist, os, oe, 0);
}

/* ---------------------------------------------------------------- the coder ------------------------------------ */
typedef struct { uint8_t fast; uint16_t chain, good, lazy, nice, toofar; } rf_preset;
/* zlib's levels 1-9 (good, lazy or the greedy parser's insert limit, nice, chain), then two encoder-neutral ones:
 * an exhaustive lazy parser and an exhaustive greedy parser. */
static const rf_preset rf_presets[] = {
    {1, 4, 4, 4, 8, 32768},        {1, 8, 4, 5, 16, 32768},      {1, 32, 4, 6, 32, 32768},
    {0, 16, 4, 4, 16, 4096},       {0, 32, 8, 16, 32, 4096},     {0, 128, 8, 16, 128, 4096},
    {0, 256, 8, 32, 128, 4096},    {0, 1024, 32, 128, 258, 4096}, {0, 4096, 32, 258, 258, 4096},
    {0, 4096, 259, 258, 258, 32768}, {1, 4096, 259, 258, 258, 32768},
};
#define RF_NPRESET ((int)(sizeof rf_presets / sizeof *rf_presets))
typedef struct { int fast, hb, wbits; uint32_t chain, good, lazy, nice, toofar, deep; } rf_params;

typedef struct { uint16_t len, dist; uint32_t step; } rf_ent;
typedef struct { size_t pos; int k; rf_ent e[256]; } rf_front;
typedef struct { int pc, mb, tgt, lz, tb, tk, k, m, md, tl, td, nl, nd; const rf_front *f; } rf_pred;

typedef struct {
    rfp fin, type[4][4], padnz, slen_same, ntok_same, ntok_g[32], tailnz;
    rfp ism[3][8][2][2], kpred[3][8], ktop[8][2], knear[8], len[4][256], onf[2], inch[2], rank_g[32], dslot[3][32], alt;
    rfp tsame, hlsame, hdsame, ll[16][16], dl[16][16], opv[4], op[5][4], c16[4], c17[8], c18[128], clsame, cl[8][8];
} rf_models;

typedef struct { uint8_t *p; size_t cap, len; uint64_t bb; int bc, err; } rf_bw;
static inline void bw_put(rf_bw *w, uint32_t v, int k) {
    w->bb |= (uint64_t)v << w->bc; w->bc += k;
    while (w->bc >= 8) { if (w->len < w->cap) w->p[w->len++] = (uint8_t)w->bb; else w->err = 1; w->bb >>= 8; w->bc -= 8; }
}

typedef struct {
    rf_rc rc; rf_models M; rf_params P;
    int enc, err, stop;
    const uint8_t *raw; size_t n;
    uint32_t *head, hmask; int hshift; uint32_t pmaxd;
    uint32_t prev[RF_WSIZE]; size_t ins, skfrom, skto;
    uint8_t skipped[RF_WSIZE];   /* positions the greedy reference parser would not have entered in its chains */
    rf_front fr[2];
    uint64_t work, budget;
    int prevm;
    rf_br br; rf_inf inf; rf_blk blk; rf_tokv tv; rf_tb tb;
    rf_bw bw;
    size_t trial; uint64_t ntokens;
    krf_info info;
    uint16_t lcode[288], dcode[32], ccode[19];
} rf;

static inline uint32_t rf_hash(const rf *s, const uint8_t *a) {
    return (((uint32_t)a[0] << (2 * s->hshift)) ^ ((uint32_t)a[1] << s->hshift) ^ a[2]) & s->hmask;
}
static void rf_insert(rf *s, size_t q) {   /* positions [ins, q) enter the hash chains */
    for (; s->ins < q; s->ins++) {
        const size_t i = s->ins;
        if (i + 2 >= s->n) continue;
        const uint32_t h = rf_hash(s, s->raw + i);
        s->prev[i & RF_WMASK] = s->head[h]; s->head[h] = (uint32_t)i + 1;
        s->skipped[i & RF_WMASK] = i >= s->skfrom && i < s->skto;
    }
}
static inline int rf_mlen(const uint8_t *a, const uint8_t *b, int max) {
    int i = 0;
    while (i + 8 <= max) {
        uint64_t x, y; memcpy(&x, a + i, 8); memcpy(&y, b + i, 8);
        if (x != y) { while (a[i] == b[i]) i++; return i; }
        i += 8;
    }
    while (i < max && a[i] == b[i]) i++;
    return i;
}
/* The candidate list of position q: walking the chain from the nearest position, each candidate longer than all
 * before it is recorded with the number of chain nodes visited to reach it (what a chain limit cuts on). */
static const rf_front *rf_front_at(rf *s, size_t q) {
    rf_front *f = &s->fr[q & 1];
    if (f->pos == q) return f;
    rf_insert(s, q);
    f->pos = q; f->k = 0;
    if (q + 3 > s->n) return f;
    const int maxlen = s->n - q < 258 ? (int)(s->n - q) : 258;
    const uint8_t *r = s->raw, *a = r + q;
    uint32_t c1 = s->head[rf_hash(s, a)], step = 0;
    int best = 2;
    while (c1) {
        const size_t cp = (size_t)c1 - 1;
        if (cp >= q || q - cp > RF_WSIZE) break;
        s->work++;
        const uint8_t *b = r + cp;
        if (s->skipped[cp & RF_WMASK]) goto next;
        step++;
        if (b[best] == a[best] && b[0] == a[0] && b[1] == a[1]) {
            const int l = rf_mlen(a, b, maxlen);
            s->work += (uint64_t)(l >> 4);
            if (l > best) {
                f->e[f->k].len = (uint16_t)l; f->e[f->k].step = step;
                f->e[f->k].dist = q - cp == RF_WSIZE ? 0 : (uint16_t)(q - cp);   /* 32768 is stored as 0 */
                f->k++; best = l;
                if (l >= maxlen) break;
            }
        }
        if (step >= s->P.deep) break;
    next:;
        const uint32_t nx = s->prev[cp & RF_WMASK];
        if (nx >= c1) break;
        c1 = nx;
    }
    if (s->work > s->budget && !s->err) s->err = KRF_E_LIMIT;
    return f;
}
/* Among the chain nodes of position q whose match is at least L long, nearest first: the rank of the one at distance
 * *D (find != 0, returns 0 when it is not in the chain within the search depth), or the distance of the one with rank
 * *rank (find == 0, returns 0 when there is none). Positions the greedy reference skipped count here. */
static int rf_rank(rf *s, size_t q, int L, int find, uint32_t *D, uint32_t *rank) {
    const uint8_t *r = s->raw, *a = r + q;
    uint32_t c1 = s->head[rf_hash(s, a)], step = 0, cnt = 0;
    if (c1 && (size_t)c1 - 1 == q) c1 = s->prev[q & RF_WMASK];   /* q itself, entered by the look at q + 1 */
    while (c1) {
        const size_t cp = (size_t)c1 - 1;
        if (cp >= q || q - cp > RF_WSIZE) break;
        step++; s->work++;
        const uint8_t *b = r + cp;
        if (b[L - 1] == a[L - 1] && b[0] == a[0]) {
            const int l = rf_mlen(a, b, L);
            s->work += (uint64_t)(l >> 4);
            if (l >= L) {
                if (find) { if (q - cp == *D) { *rank = cnt; return 1; } }
                else if (cnt == *rank) { *D = (uint32_t)(q - cp); return 1; }
                cnt++;
            }
        }
        if (step >= s->P.deep) break;
        const uint32_t nx = s->prev[cp & RF_WMASK];
        if (nx >= c1) break;
        c1 = nx;
    }
    if (s->work > s->budget && !s->err) s->err = KRF_E_LIMIT;
    return 0;
}
static inline uint32_t rf_edist(const rf_ent *e) { return e->dist ? e->dist : RF_WSIZE; }
/* What a zlib-shaped search with this chain limit returns from the list: 0 or the length, and the distance. */
static int rf_pick(const rf *s, const rf_front *f, uint32_t chain, size_t q, int *dist) {
    const int maxlen = s->n - q < 258 ? (int)(s->n - q) : 258;
    const int nice = (int)s->P.nice < maxlen ? (int)s->P.nice : maxlen;
    int idx = -1;
    for (int i = 0; i < f->k; i++) {
        const rf_ent *e = &f->e[i];
        const uint32_t d = rf_edist(e);
        if (e->step > chain || d > s->pmaxd || d == q) break;
        idx = i;
        if (e->len >= nice) break;
    }
    if (idx < 0) return 0;
    const uint32_t d = rf_edist(&f->e[idx]);
    if (!s->P.fast && f->e[idx].len == 3 && d > s->P.toofar) return 0;
    *dist = (int)d;
    return f->e[idx].len;
}
static inline int rf_lbucket(int l) { return l < 3 ? 0 : l == 3 ? 1 : l == 4 ? 2 : l <= 6 ? 3 : l <= 10 ? 4 : l <= 18 ? 5 : l <= 34 ? 6 : 7; }
static void rf_predict(rf *s, size_t p, rf_pred *o) {
    const rf_front *f0 = rf_front_at(s, p);
    uint32_t c = s->P.chain;
    if (!s->P.fast && (uint32_t)s->prevm >= s->P.good) c = c >> 2 ? c >> 2 : 1;
    o->f = f0; o->k = f0->k; o->md = 0;
    o->m = rf_pick(s, f0, c, p, &o->md);
    o->pc = o->m >= 3 ? 2 : 0; o->lz = 0;
    o->tl = o->td = o->nl = o->nd = 0;
    if (f0->k) {
        o->tl = f0->e[f0->k - 1].len; o->td = (int)rf_edist(&f0->e[f0->k - 1]);
        o->nl = f0->e[0].len; o->nd = (int)rf_edist(&f0->e[0]);
    }
    if (!s->P.fast && f0->k > 0 && (uint32_t)o->m < s->P.lazy && p + 1 < s->n) {
        const rf_front *f1 = rf_front_at(s, p + 1);
        if (o->m >= 3) {
            uint32_t c1 = s->P.chain; int d1 = 0;
            if ((uint32_t)o->m >= s->P.good) c1 = c1 >> 2 ? c1 >> 2 : 1;
            if (rf_pick(s, f1, c1, p + 1, &d1) > o->m) o->pc = 1;
        }
        o->lz = f1->k > 0 && f1->e[f1->k - 1].len > o->tl;
    }
    o->mb = rf_lbucket(o->m); o->tb = rf_lbucket(o->tl);
    o->tgt = o->tl > o->m && o->m >= 3;
    o->tk = o->k == 0 ? 0 : o->tl <= 8 ? 1 : o->tl <= 32 ? 2 : 3;
}

static void rf_codes(const uint8_t *len, int n, uint16_t *code) {   /* canonical codes, bit-reversed for writing */
    uint16_t cnt[16] = {0}, next[16]; uint32_t c = 0;
    for (int i = 0; i < n; i++) cnt[len[i]]++;
    cnt[0] = 0;
    for (int l = 1; l <= 15; l++) { c = (c + cnt[l - 1]) << 1; next[l] = (uint16_t)c; }
    for (int i = 0; i < n; i++) {
        const int l = len[i]; uint32_t cd, rev = 0;
        if (!l) { code[i] = 0; continue; }
        cd = next[l]++;
        for (int k = 0; k < l; k++) rev |= ((cd >> k) & 1) << (l - 1 - k);
        code[i] = (uint16_t)rev;
    }
}
static void rf_write_tokens(rf *s, const uint8_t *ll, const uint8_t *dl, size_t p0) {
    rf_bw *w = &s->bw; size_t p = p0;
    for (uint32_t i = 0; i < s->blk.ntok; i++) {
        const uint32_t t = s->tv.v[i];
        if (!(t & 0x01FF0000u)) { const int c = s->raw[p++]; bw_put(w, s->lcode[c], ll[c]); continue; }
        const int len = (int)(t >> 16 & 0x1FF); const uint32_t dist = (t & 0xFFFF) ? (t & 0xFFFF) : RF_WSIZE;
        int li = rf_lsym(len); uint32_t ex = (uint32_t)len - rf_lbase[li];
        if (t & RF_ALT) { li = 27; ex = 31; }
        bw_put(w, s->lcode[257 + li], ll[257 + li]); bw_put(w, ex, rf_lext[li]);
        const int ds = rf_dsym(dist);
        bw_put(w, s->dcode[ds], dl[ds]); bw_put(w, dist - rf_dbase[ds], rf_dext[ds]);
        p += (size_t)len;
    }
    bw_put(w, s->lcode[256], ll[256]);
}

#ifdef KRF_DEBUG
#include <stdio.h>
static size_t krf_dbg[8];
#define RF_POS(c) ((c)->len + (size_t)(c)->csize)
#define RF_ACC(k, x) do { const size_t q0_ = RF_POS(&s->rc); x; krf_dbg[k] += RF_POS(&s->rc) - q0_; } while (0)
#else
#define RF_ACC(k, x) x
#endif
/* The code lengths of a dynamic block and their header coding, against the reference encoder's. lf/df: the block's
 * symbol counts. Decoding fills s->blk (len, hlit, hdist, ops, cl, hclen). */
static void rf_code_trees(rf *s, uint32_t *lf, uint32_t *df) {
    rf_rc *c = &s->rc; rf_models *M = &s->M; rf_blk *b = &s->blk;
    uint8_t pl[288], pd[32], pcl[19], os[3][320], oe[3][320];
    memset(pl, 0, sizeof pl); memset(pd, 0, sizeof pd);
    const int phl = rf_build_tree(&s->tb, lf, 286, 15, pl) + 1;
    const int phd = rf_build_tree(&s->tb, df, 30, 15, pd) + 1;
#ifdef KRF_DEBUG
    const size_t dbg0 = RF_POS(c);
#endif
    int same = 0;
    if (s->enc) same = b->hlit == phl && b->hdist == phd && !memcmp(b->len, pl, (size_t)phl) && !memcmp(b->len + phl, pd, (size_t)phd);
    same = rf_bit(c, &M->tsame, same);
    if (same) { b->hlit = phl; b->hdist = phd; memcpy(b->len, pl, (size_t)phl); memcpy(b->len + phl, pd, (size_t)phd); }
    else {
        if (rf_bit(c, &M->hlsame, b->hlit == phl)) b->hlit = phl; else b->hlit = 257 + (int)rf_direct(c, 5, (uint32_t)b->hlit - 257);
        if (rf_bit(c, &M->hdsame, b->hdist == phd)) b->hdist = phd; else b->hdist = 1 + (int)rf_direct(c, 5, (uint32_t)b->hdist - 1);
        if (b->hlit > 286 || b->hdist > 30) { s->err = KRF_E_INVALID; return; }
        for (int i = 0; i < b->hlit; i++) b->len[i] = (uint8_t)rf_tree(c, M->ll[pl[i]], 4, b->len[i]);
        for (int i = 0; i < b->hdist; i++) b->len[b->hlit + i] = (uint8_t)rf_tree(c, M->dl[pd[i]], 4, b->len[b->hlit + i]);
    }
#ifdef KRF_DEBUG
    krf_dbg[2] += RF_POS(c) - dbg0; krf_dbg[4] += !same; krf_dbg[5]++;
    const size_t dbg1 = RF_POS(c);
#endif
    const int total = b->hlit + b->hdist;
    int v = 3, nv[3];
    for (int i = 0; i < 3; i++) nv[i] = rf_ops_variant(i, b->len, b->hlit, b->hdist, os[i], oe[i]);
    if (s->enc) for (int i = 2; i >= 0; i--) if (nv[i] == b->nops && !memcmp(os[i], b->osym, (size_t)b->nops) && !memcmp(oe[i], b->oext, (size_t)b->nops)) v = i;
    v = (int)rf_tree(c, M->opv, 2, (uint32_t)v);
    if (v < 3) { b->nops = nv[v]; memcpy(b->osym, os[v], (size_t)nv[v]); memcpy(b->oext, oe[v], (size_t)nv[v]); }
    else {
        int i = 0, k = 0;
        while (i < total) {
            const int cur = b->len[i], prv = i > 0 ? b->len[i - 1] : -1;
            int run = 1; while (i + run < total && b->len[i + run] == cur) run++;
            const int ctx = cur == 0 ? (run >= 11 ? 3 : run >= 3 ? 2 : 1) : (cur == prv && run >= 3 ? 4 : 0);
            int op = 0, cnt = 1, ext = 0;
            if (s->enc) { if (k >= b->nops) { s->err = KRF_E_INVALID; return; } op = b->osym[k] < 16 ? 0 : b->osym[k] - 15; ext = b->oext[k]; }
            op = (int)rf_tree(c, M->op[ctx], 2, (uint32_t)op);
            if (op == 1) { ext = (int)rf_tree(c, M->c16, 2, (uint32_t)ext); cnt = 3 + ext; if (cur != prv) { s->err = KRF_E_INVALID; return; } }
            else if (op == 2) { ext = (int)rf_tree(c, M->c17, 3, (uint32_t)ext); cnt = 3 + ext; if (cur != 0) { s->err = KRF_E_INVALID; return; } }
            else if (op == 3) { ext = (int)rf_tree(c, M->c18, 7, (uint32_t)ext); cnt = 11 + ext; if (cur != 0) { s->err = KRF_E_INVALID; return; } }
            else ext = 0;
            if (cnt > run || k >= 320) { s->err = KRF_E_INVALID; return; }
            b->osym[k] = (uint8_t)(op ? 15 + op : cur); b->oext[k] = (uint8_t)ext; k++; i += cnt;
        }
        if (s->enc && k != b->nops) { s->err = KRF_E_INVALID; return; }
        b->nops = k;
    }
#ifdef KRF_DEBUG
    krf_dbg[3] += RF_POS(c) - dbg1; krf_dbg[6] += v == 3;
#endif
    uint32_t cf[19] = {0};
    for (int i = 0; i < b->nops; i++) cf[b->osym[i]]++;
    rf_build_tree(&s->tb, cf, 19, 7, pcl);
    int phc = 19; while (phc > 4 && pcl[rf_clord[phc - 1]] == 0) phc--;
    same = 0;
    if (s->enc) same = b->hclen == phc && !memcmp(b->cl, pcl, 19);
    same = rf_bit(c, &M->clsame, same);
    if (same) { b->hclen = phc; memcpy(b->cl, pcl, 19); }
    else {
        b->hclen = 4 + (int)rf_direct(c, 4, (uint32_t)b->hclen - 4);
        for (int i = 0; i < 19; i++) {
            const int sy = rf_clord[i];
            b->cl[sy] = i < b->hclen ? (uint8_t)rf_tree(c, M->cl[pcl[sy]], 3, b->cl[sy]) : 0;
        }
    }
}

static void rf_run(rf *s) {
    rf_rc *c = &s->rc; rf_models *M = &s->M; rf_blk *b = &s->blk; rf_bw *w = &s->bw;
    const size_t n = s->n;
    size_t p = 0, ppos = 0;
    int ptype = 3; uint32_t pntok = 0, pslen = 0;
    uint32_t lf[286], df[30];
    for (;;) {
        if (s->enc) { const int e = rf_parse_block(&s->br, &s->inf, b, &s->tv, NULL, NULL, &ppos, n); if (e) { s->err = e; return; } }
        b->final = rf_bit(c, &M->fin, b->final);
        b->type = (int)rf_tree(c, M->type[ptype], 2, (uint32_t)b->type);
        if (b->type == 3) { s->err = KRF_E_INVALID; return; }
        s->info.blocks++;
        if (b->type == 0) {
            s->info.stored_blocks++;
            if (!s->enc) b->padn = (int)((8 - ((w->len * 8 + (size_t)w->bc + 3) & 7)) & 7);
            if (b->padn) { if (rf_bit(c, &M->padnz, b->pad != 0)) b->pad = rf_direct(c, b->padn, b->pad); else b->pad = 0; }
            else b->pad = 0;
            if (rf_bit(c, &M->slen_same, b->slen == pslen)) b->slen = pslen; else b->slen = rf_direct(c, 16, b->slen);
            if (b->slen > n - p) { s->err = KRF_E_INVALID; return; }
            if (!s->enc) {
                bw_put(w, (uint32_t)b->final, 1); bw_put(w, 0, 2); bw_put(w, b->pad, b->padn);
                bw_put(w, b->slen, 16); bw_put(w, b->slen ^ 0xFFFFu, 16);
                if (b->slen > w->cap - w->len) { s->err = KRF_E_INVALID; return; }
                if (b->slen) memcpy(w->p + w->len, s->raw + p, b->slen);
                w->len += b->slen;
            }
            p += b->slen; pslen = b->slen; s->prevm = 0;
        } else {
            if (b->type == 1) s->info.fixed_blocks++; else s->info.dynamic_blocks++;
            if (!b->final) { if (rf_bit(c, &M->ntok_same, b->ntok == pntok)) b->ntok = pntok; else b->ntok = rf_gamma(c, M->ntok_g, b->ntok); pntok = b->ntok; }
            const size_t p0 = p; uint32_t i = 0;
            memset(lf, 0, sizeof lf); memset(df, 0, sizeof df); lf[256] = 1;
            for (;;) {
                if (s->enc || !b->final ? i >= b->ntok : p >= n) break;
                if (p >= n || c->err || s->err) { if (!s->err) s->err = c->err ? c->err : KRF_E_INVALID; return; }
                if (s->trial && s->ntokens >= s->trial) { s->stop = 1; return; }
                rf_pred pr; rf_predict(s, p, &pr);
                uint32_t t = 0; int isM = 0, L = 0, alt = 0; uint32_t D = 0;
                if (s->enc) { t = s->tv.v[i]; L = (int)(t >> 16 & 0x1FF); D = (t & 0xFFFF) ? (t & 0xFFFF) : RF_WSIZE; isM = L != 0; alt = (t & RF_ALT) != 0; }
                RF_CAT(isM ? 2 : 1);
                isM = rf_bit(c, &M->ism[pr.pc][pr.mb][pr.tgt][pr.lz], isM);
                RF_CAT(0);
                s->ntokens++;
                if (!isM) {
                    if (pr.pc != 2) s->info.predicted++;
                    lf[s->raw[p]]++;
                    if (!s->enc) { if (i >= s->tv.cap && rf_tok_room(&s->tv, (size_t)i + 1)) { s->err = KRF_E_NOMEM; return; } s->tv.v[i] = 0; }
                    s->prevm = pr.m >= 3 ? pr.m : 0; p++; i++;
                    continue;
                }
                int done = 0;
                if (pr.m >= 3) {
                    RF_CAT(3);
                    done = rf_bit(c, &M->kpred[pr.pc][pr.mb], L == pr.m && D == (uint32_t)pr.md);
                    if (done) { L = pr.m; D = (uint32_t)pr.md; if (pr.pc == 2) s->info.predicted++; }
                }
                if (!done && pr.k > 0 && !(pr.tl == pr.m && pr.td == pr.md)) {
                    RF_CAT(4);
                    done = rf_bit(c, &M->ktop[pr.tb][pr.m >= 3], L == pr.tl && D == (uint32_t)pr.td);
                    if (done) { L = pr.tl; D = (uint32_t)pr.td; }
                }
                if (!done && pr.k > 1 && !(pr.nl == pr.m && pr.nd == pr.md)) {
                    RF_CAT(5);
                    done = rf_bit(c, &M->knear[rf_lbucket(pr.nl)], L == pr.nl && D == (uint32_t)pr.nd);
                    if (done) { L = pr.nl; D = (uint32_t)pr.nd; }
                }
                if (!done) {
                    RF_CAT(6);
                    L = 3 + (int)rf_tree(c, M->len[pr.tk], 8, (uint32_t)(L - 3) & 255);
                    const rf_ent *e = NULL; int on = 0;
                    for (int j = 0; j < pr.k; j++) if (pr.f->e[j].len >= L) { e = &pr.f->e[j]; break; }
                    RF_CAT(7);
                    if (e) { on = rf_bit(c, &M->onf[e->len == L], D == rf_edist(e)); if (on) D = rf_edist(e); }
                    if (!on && e && (size_t)L <= n - p) {   /* a farther node of the chain: its rank among those long enough */
                        uint32_t rank = 0;
                        const int in = rf_bit(c, &M->inch[e->len == L], s->enc ? rf_rank(s, p, L, 1, &D, &rank) : 0);
                        if (in) {
                            rank = rf_gamma(c, M->rank_g, rank);
                            if (!s->enc && !rf_rank(s, p, L, 0, &D, &rank)) { s->err = KRF_E_INVALID; return; }
                            on = 1;
                        }
                    }
                    if (!on) {
                        RF_CAT(8);
                        const int sl = (int)rf_tree(c, M->dslot[L == 3 ? 0 : L == 4 ? 1 : 2], 5, s->enc ? (uint32_t)rf_dsym(D) : 0);
                        if (sl >= 30) { s->err = KRF_E_INVALID; return; }
                        D = rf_dbase[sl] + rf_direct(c, rf_dext[sl], s->enc ? D - rf_dbase[sl] : 0);
                    }
                }
                RF_CAT(0);
                if (L == 258) alt = rf_bit(c, &M->alt, alt);
                if ((size_t)L > n - p || D > p || D < 1 || D > RF_WSIZE || L > 258) { s->err = KRF_E_INVALID; return; }
                s->info.matches++;
                lf[257 + (alt ? 27 : rf_lsym(L))]++; df[rf_dsym(D)]++;
                if (!s->enc) {
                    if (i >= s->tv.cap && rf_tok_room(&s->tv, (size_t)i + 1)) { s->err = KRF_E_NOMEM; return; }
                    s->tv.v[i] = RF_TOK(L, D & 0xFFFF) | (alt ? RF_ALT : 0);
                }
                if (s->P.fast && (uint32_t)L > s->P.lazy) { rf_insert(s, p + 1); s->skfrom = p + 1; s->skto = p + (size_t)L; }
                s->prevm = 0; p += (size_t)L; i++;
            }
            b->ntok = i;
            if (b->type == 2) {
                RF_ACC(1, rf_code_trees(s, lf, df));
                if (s->err || c->err) return;
            }
            if (!s->enc) {
                bw_put(w, (uint32_t)b->final, 1); bw_put(w, (uint32_t)b->type, 2);
                const uint8_t *ll, *dl; uint8_t fl[288], fd[32];
                if (b->type == 1) {
                    for (int k = 0; k < 288; k++) fl[k] = k < 144 ? 8 : k < 256 ? 9 : k < 280 ? 7 : 8;
                    memset(fd, 5, sizeof fd); ll = fl; dl = fd;
                    rf_codes(fl, 288, s->lcode); rf_codes(fd, 30, s->dcode);
                } else {
                    uint8_t full[288 + 32]; memset(full, 0, sizeof full);
                    memcpy(full, b->len, (size_t)b->hlit); memcpy(full + 288, b->len + b->hlit, (size_t)b->hdist);
                    rf_codes(full, 288, s->lcode); rf_codes(full + 288, 30, s->dcode); rf_codes(b->cl, 19, s->ccode);
                    bw_put(w, (uint32_t)b->hlit - 257, 5); bw_put(w, (uint32_t)b->hdist - 1, 5); bw_put(w, (uint32_t)b->hclen - 4, 4);
                    for (int k = 0; k < b->hclen; k++) bw_put(w, b->cl[rf_clord[k]], 3);
                    for (int k = 0; k < b->nops; k++) {
                        const int sy = b->osym[k];
                        bw_put(w, s->ccode[sy], b->cl[sy]);
                        if (sy >= 16) bw_put(w, b->oext[k], sy == 16 ? 2 : sy == 17 ? 3 : 7);
                    }
                    memcpy(fl, full, 288); memcpy(fd, full + 288, 32); ll = fl; dl = fd;
                }
                rf_write_tokens(s, ll, dl, p0);
            }
        }
        ptype = b->type;
        if (c->err || s->err || w->err) { if (!s->err) s->err = c->err ? c->err : KRF_E_INVALID; return; }
        if (b->final) break;
    }
    if (p != n) { s->err = KRF_E_INVALID; return; }
    {   /* the unused bits of the last byte */
        const int padn = s->enc ? (int)(s->br.bc & 7) : (int)((8 - w->bc) & 7);
        uint32_t pad = s->enc ? br_get(&s->br, padn) : 0;
        if (padn) {
            if (rf_bit(c, &M->tailnz, pad != 0)) pad = rf_direct(c, padn, pad); else pad = 0;
            if (!s->enc) bw_put(w, pad, padn);
        }
    }
}

/* ---------------------------------------------------------------- drivers -------------------------------------- */
static size_t rf_put_uv(uint8_t *p, uint64_t v) { size_t k = 0; for (;; v >>= 7) { p[k++] = (uint8_t)(v | (v >= 128 ? 128 : 0)); if (v < 128) return k; } }
static int rf_get_uv(const uint8_t *p, size_t n, size_t *i, uint64_t *v) {
    uint64_t r = 0; int sh = 0;
    while (*i < n && sh < 63) { const uint8_t c = p[(*i)++]; r |= (uint64_t)(c & 127) << sh; if (!(c & 128)) { *v = r; return 0; } sh += 7; }
    return -1;
}
static rf *rf_new(const rf_params *P, const uint8_t *raw, size_t n) {
    rf *s = malloc(sizeof *s);
    if (!s) return NULL;
    memset(s, 0, sizeof *s);
    s->P = *P; s->raw = raw; s->n = n;
    s->hmask = (1u << P->hb) - 1; s->hshift = (P->hb + 2) / 3; s->pmaxd = (1u << P->wbits) - 262;
    s->head = calloc((size_t)1 << P->hb, sizeof *s->head);
    if (!s->head) { free(s); return NULL; }
    s->fr[0].pos = s->fr[1].pos = (size_t)-1;
    s->budget = ((uint64_t)n + 65536) * 1024;
    rfp *m = (rfp *)&s->M;
    for (size_t i = 0; i < sizeof s->M / sizeof *m; i++) RF_PINIT(m[i], 0.5, 0);
    /* priors: the reference encoder is right until the stream shows otherwise */
    for (int a = 0; a < 8; a++) for (int b = 0; b < 2; b++) for (int d = 0; d < 2; d++) {
        RF_PINIT(s->M.ism[0][a][b][d], 0.9, 1); RF_PINIT(s->M.ism[1][a][b][d], 0.9, 1); RF_PINIT(s->M.ism[2][a][b][d], 0.1, 1);
    }
    for (int a = 0; a < 3; a++) for (int b = 0; b < 8; b++) RF_PINIT(s->M.kpred[a][b], a == 1 ? 0.5 : 0.1, 1);
    RF_PINIT(s->M.fin, 0.9, 1); RF_PINIT(s->M.padnz, 0.95, 1); RF_PINIT(s->M.tailnz, 0.95, 1); RF_PINIT(s->M.alt, 0.98, 1);
    RF_PINIT(s->M.tsame, 0.1, 1); RF_PINIT(s->M.clsame, 0.1, 1); RF_PINIT(s->M.ntok_same, 0.2, 1);
    RF_PINIT(s->M.opv[1], 0.9, 1); RF_PINIT(s->M.opv[2], 0.9, 1);
    return s;
}
static void rf_free(rf *s) { if (s) { free(s->head); free(s->tv.v); free(s->rc.enc ? s->rc.buf : NULL); free(s); } }

static void rf_set(rf_params *P, int preset, int hb, int wbits, int deep) {
    const rf_preset *q = &rf_presets[preset];
    P->fast = q->fast; P->chain = q->chain; P->good = q->good; P->lazy = q->lazy; P->nice = q->nice; P->toofar = q->toofar;
    P->hb = hb; P->wbits = wbits;
    P->deep = deep ? RF_MAXDEEP : (q->chain < 64 ? 64 : q->chain);
}

/* One encoding pass with parameters P. trial != 0: stop after that many tokens and report the bytes so far in *cost.
 * Otherwise *diff receives header + coded stream. */
static int rf_encode(const uint8_t *in, size_t used, const uint8_t *raw, size_t n, const rf_params *P, int preset, size_t trial,
                     uint8_t **diff, size_t *diffn, size_t *cost, krf_info *info) {
    rf *s = rf_new(P, raw, n);
    if (!s) return KRF_E_NOMEM;
    s->enc = 1; s->trial = trial;
    rc_enc_init(&s->rc);
    s->br.p = in; s->br.n = used;
#ifdef KRF_DEBUG
    memset(krf_cost, 0, sizeof krf_cost); memset(krf_cnt, 0, sizeof krf_cnt); memset(krf_dbg, 0, sizeof krf_dbg);
#endif
    rf_run(s);
    int e = s->err ? s->err : s->rc.err;
    if (!e && cost) *cost = s->rc.len + (size_t)s->rc.csize;
    if (!e && !trial) {
        rc_enc_flush(&s->rc);
#ifdef KRF_DEBUG
        fprintf(stderr, "krf: total %zu trees %zu (lens %zu ops %zu) blocks %zu lens-explicit %zu ops-explicit %zu\n", s->rc.len, krf_dbg[1], krf_dbg[2], krf_dbg[3], krf_dbg[5], krf_dbg[4], krf_dbg[6]);
        fprintf(stderr, "krf: preset %d deep %u bytes other %.0f lit-flag %.0f (n %.0f) match-flag %.0f (n %.0f) pred %.0f top %.0f near %.0f len %.0f (n %.0f) onfront %.0f dist %.0f (n %.0f)\n", preset, P->deep, krf_cost[0] / 8, krf_cost[1] / 8, krf_cnt[1], krf_cost[2] / 8, krf_cnt[2],
                krf_cost[3] / 8, krf_cost[4] / 8, krf_cost[5] / 8, krf_cost[6] / 8, krf_cnt[6] / 8, krf_cost[7] / 8, krf_cost[8] / 8, krf_cnt[8] / 5);
        memset(krf_cost, 0, sizeof krf_cost); memset(krf_cnt, 0, sizeof krf_cnt);
        memset(krf_dbg, 0, sizeof krf_dbg);
#endif
        e = s->rc.err;
        if (!e) {
            uint8_t h[16]; size_t k = 0;
            h[k++] = RF_MAGIC; h[k++] = (uint8_t)(preset | (P->deep == RF_MAXDEEP ? 128 : 0));
            h[k++] = (uint8_t)((P->hb - 8) | (P->wbits - 8) << 4);
            k += rf_put_uv(h + k, used);
            uint8_t *d = malloc(k + s->rc.len);
            if (!d) e = KRF_E_NOMEM;   /* the coder's first byte (always 0) is not stored */
            else { memcpy(d, h, k); if (s->rc.len > 1) memcpy(d + k, s->rc.buf + 1, s->rc.len - 1); *diff = d; *diffn = k + s->rc.len - 1; }
        }
        if (info) { *info = s->info; info->tokens = s->ntokens; }
    }
    rf_free(s);
    return e;
}

int kolmo_reflate_analyse(const uint8_t *in, size_t n, const krf_opts *opts, uint8_t **raw, size_t *rawn,
                          uint8_t **diff, size_t *diffn, size_t *used, krf_info *info) {
    size_t maxraw = opts && opts->max_raw ? opts->max_raw : KRF_DEFAULT_MAX_RAW;
    const uint32_t permille = opts && opts->max_diff_permille ? opts->max_diff_permille : KRF_DEFAULT_PERMILLE;
    const int wbits = opts && opts->window_bits >= 8 && opts->window_bits <= 15 ? opts->window_bits : 15;
    *raw = *diff = NULL; *rawn = *diffn = *used = 0;
    if (info) memset(info, 0, sizeof *info);
    if (maxraw > RF_HARD_MAXRAW) maxraw = RF_HARD_MAXRAW;
    if (!in || n == 0) return KRF_E_INVALID;

    /* pass 1: inflate, which also validates the stream */
    rf_inf *I = calloc(1, sizeof *I); rf_blk *blk = malloc(sizeof *blk);
    rf_tokv tv = {0}; rf_br br = {in, n, 0, 0, 0};
    uint8_t *out = NULL, *d = NULL, *chk = NULL; size_t ocap = 0, pos = 0, dn = 0, cn = 0;
    int e = I && blk ? 0 : KRF_E_NOMEM;
    while (!e) {
        e = rf_parse_block(&br, I, blk, &tv, &out, &ocap, &pos, maxraw);
        if (!e && br_bitpos(&br) > (uint64_t)n * 8) e = KRF_E_INVALID;
        if (e || blk->final) break;
    }
    const size_t un = e ? 0 : (size_t)((br_bitpos(&br) + 7) / 8);
    free(I); free(blk); free(tv.v);
    if (e) { free(out); return e; }
    if (!out) { out = malloc(1); if (!out) return KRF_E_NOMEM; }

    /* the reference parameters: the candidate with the smallest diff on the first tokens */
    rf_params P, best, second; size_t bc = (size_t)-1, sc = (size_t)-1, cst = 0; int bi = 0, si = -1;
    for (int i = 0; i < RF_NPRESET && !e; i++) {
        rf_set(&P, i, 15, wbits, i >= 9);
        e = rf_encode(in, un, out, pos, &P, 0, RF_TRIAL_TOKENS, NULL, NULL, &cst, NULL);
        if (e == KRF_E_LIMIT) { e = 0; continue; }
        if (!e && cst < bc) { sc = bc; second = best; si = bi; bc = cst; best = P; bi = i; }
        else if (!e && cst < sc) { sc = cst; second = P; si = i; }
    }
    if (!e && bc == (size_t)-1) e = KRF_E_LIMIT;
    if (!e) {
        /* other hash sizes (zlib: memLevel + 7 bits): 16 always, the rest only when the prediction is not clean */
        int e2 = 0; const int b0 = bi;
        for (int hb = 16; hb >= 8 && e2 != KRF_E_NOMEM; hb--) {
            if (hb == 15 || (hb < 15 && bc * 8 < (size_t)RF_TRIAL_TOKENS / 16 + 256)) continue;
            rf_set(&P, b0, hb, wbits, b0 >= 9);
            e2 = rf_encode(in, un, out, pos, &P, 0, RF_TRIAL_TOKENS, NULL, NULL, &cst, NULL);
            if (!e2 && cst < bc) { bc = cst; best = P; bi = b0 + 100 * (hb == 16 ? 1 : 0); }
        }
        if (bi % 100 < 9) {
            P = best; P.deep = RF_MAXDEEP;
            e2 = rf_encode(in, un, out, pos, &P, 0, RF_TRIAL_TOKENS, NULL, NULL, &cst, NULL);
            if (!e2 && cst < bc) { bc = cst; best = P; bi += 200; }
        bi %= 1000;
        }
        if (e2 == KRF_E_NOMEM) e = e2;
    }
    krf_info info2; memset(&info2, 0, sizeof info2);
    if (!e) e = rf_encode(in, un, out, pos, &best, bi % 100, 0, &d, &dn, NULL, &info2);
    /* a long stream whose runner-up was close on the first tokens: code it with that one too and keep the smaller */
    if (!e && si >= 0 && info2.tokens > RF_TRIAL_TOKENS && sc < bc + bc / 2) {
        uint8_t *d2 = NULL; size_t dn2 = 0; krf_info i2;
        const int e2 = rf_encode(in, un, out, pos, &second, si, 0, &d2, &dn2, NULL, &i2);
        if (!e2 && dn2 < dn) { free(d); d = d2; dn = dn2; bi = si; info2 = i2; } else free(d2);
        if (e2 == KRF_E_NOMEM) e = e2;
    }
    if (!e && info) *info = info2;
    if (!e && info) info->preset = (uint32_t)bi;
    if (!e && permille < 1000000u) {
        const uint64_t lim = (uint64_t)un * permille / 1000;
        if (dn > (lim > KRF_DIFF_FLOOR ? lim : KRF_DIFF_FLOOR)) e = KRF_E_COST;
    }
    /* proof: the rebuild must give back the input bits */
    if (!e) {
        e = kolmo_reflate_rebuild(out, pos, d, dn, un, &chk, &cn);
        if (!e && (cn != un || (un && memcmp(chk, in, un)))) e = KRF_E_INVALID;
        else if (e == KRF_E_LIMIT || e == KRF_E_COST) e = KRF_E_INVALID;
        free(chk);
    }
    if (e) { free(out); free(d); return e; }
    *raw = out; *rawn = pos; *diff = d; *diffn = dn; *used = un;
    return KRF_OK;
}

int kolmo_reflate_rebuild(const uint8_t *raw, size_t rawn, const uint8_t *diff, size_t diffn, size_t max_out,
                          uint8_t **out, size_t *outn) {
    rf_params P; uint64_t v; size_t i = 3;
    *out = NULL; *outn = 0;
    if (!diff || diffn < 4 || diff[0] != RF_MAGIC || (diff[1] & 127) >= RF_NPRESET || (diff[2] & 15) > 8 || (diff[2] >> 4) > 7) return KRF_E_INVALID;
    rf_set(&P, diff[1] & 127, (diff[2] & 15) + 8, (diff[2] >> 4) + 8, diff[1] >> 7);
    if (rf_get_uv(diff, diffn, &i, &v)) return KRF_E_INVALID;
    if (rawn > RF_HARD_MAXRAW || v < 1) return KRF_E_INVALID;
    if (v > max_out) return KRF_E_LIMIT;
    const size_t L = (size_t)v;
    static const uint8_t none = 0;
    rf *s = rf_new(&P, raw ? raw : &none, rawn);
    if (!s) return KRF_E_NOMEM;
    uint8_t *o = malloc(L + 1);
    if (!o) { rf_free(s); return KRF_E_NOMEM; }
    s->bw.p = o; s->bw.cap = L;
    rc_dec_init(&s->rc, diff + i, diffn - i);
    rf_run(s);
    int e = s->err ? s->err : s->rc.err;
    if (!e && (s->bw.err || s->bw.bc != 0 || s->bw.len != L)) e = KRF_E_INVALID;
    if (e == KRF_E_LIMIT || e == KRF_E_COST) e = KRF_E_INVALID;   /* a diff from analyse never exceeds the budget */
    rf_free(s);
    if (e) { free(o); return e; }
    *out = o; *outn = L;
    return KRF_OK;
}

/* ---------------------------------------------------------------- zlib wrapper --------------------------------- */
static uint32_t rf_adler32(const uint8_t *p, size_t n) {
    uint32_t a = 1, b = 0;
    while (n) {
        size_t k = n < 5552 ? n : 5552; n -= k;
        while (k--) { a += *p++; b += a; }
        a %= 65521; b %= 65521;
    }
    return b << 16 | a;
}
int kolmo_reflate_zlib_analyse(const uint8_t *in, size_t n, const krf_opts *opts, uint8_t **raw, size_t *rawn,
                               uint8_t **diff, size_t *diffn, size_t *used, krf_info *info) {
    *raw = *diff = NULL; *rawn = *diffn = *used = 0;
    if (!in || n < 8 || (in[0] & 15) != 8 || (in[0] >> 4) > 7 || ((uint32_t)in[0] << 8 | in[1]) % 31 || (in[1] & 32)) return KRF_E_INVALID;
    krf_opts o; memset(&o, 0, sizeof o);
    if (opts) o = *opts;
    if (!o.window_bits) o.window_bits = (in[0] >> 4) + 8;
    uint8_t *d = NULL; size_t dn = 0, un = 0;
    const int e = kolmo_reflate_analyse(in + 2, n - 6, &o, raw, rawn, &d, &dn, &un, info);
    if (e) return e;
    const uint32_t ad = rf_adler32(*raw, *rawn);
    const uint8_t *t = in + 2 + un;
    const int ok = ((uint32_t)t[0] << 24 | (uint32_t)t[1] << 16 | (uint32_t)t[2] << 8 | t[3]) == ad;
    uint8_t *z = malloc(dn + 7);
    if (!z) { free(*raw); free(d); *raw = NULL; *rawn = 0; return KRF_E_NOMEM; }
    z[0] = in[0]; z[1] = in[1]; z[2] = (uint8_t)!ok;
    size_t k = 3;
    if (!ok) { memcpy(z + k, t, 4); k += 4; }
    if (dn) memcpy(z + k, d, dn);
    free(d);
    /* The bound holds for what the caller keeps: the wrapped diff (header, flag and, with a mismatching checksum, the
     * 4 stored bytes) against the whole zlib stream. kolmo_reflate_analyse held only the raw diff against the deflate
     * bytes, so a diff just under that bound could pass it and be 3 or 7 bytes over this one. */
    const uint32_t permille = o.max_diff_permille ? o.max_diff_permille : KRF_DEFAULT_PERMILLE;
    if (permille < 1000000u) {
        const uint64_t lim = (uint64_t)(un + 6) * permille / 1000;
        if (k + dn > (lim > KRF_DIFF_FLOOR ? lim : KRF_DIFF_FLOOR)) {
            free(z); free(*raw); *raw = NULL; *rawn = 0; return KRF_E_COST;
        }
    }
    *diff = z; *diffn = k + dn; *used = un + 6;
    return KRF_OK;
}
int kolmo_reflate_zlib_rebuild(const uint8_t *raw, size_t rawn, const uint8_t *diff, size_t diffn, size_t max_out,
                               uint8_t **out, size_t *outn) {
    *out = NULL; *outn = 0;
    if (!diff || diffn < 3 || diff[2] > 1 || max_out < 6) return KRF_E_INVALID;
    const size_t k = diff[2] ? 7 : 3;
    if (diffn < k) return KRF_E_INVALID;
    uint8_t *b = NULL; size_t bn = 0;
    const int e = kolmo_reflate_rebuild(raw, rawn, diff + k, diffn - k, max_out - 6, &b, &bn);
    if (e) return e;
    uint8_t *z = malloc(bn + 6);
    if (!z) { free(b); return KRF_E_NOMEM; }
    z[0] = diff[0]; z[1] = diff[1]; if (bn) memcpy(z + 2, b, bn);
    free(b);
    if (diff[2]) memcpy(z + 2 + bn, diff + 3, 4);
    else { const uint32_t ad = rf_adler32(raw, rawn); z[2 + bn] = (uint8_t)(ad >> 24); z[3 + bn] = (uint8_t)(ad >> 16); z[4 + bn] = (uint8_t)(ad >> 8); z[5 + bn] = (uint8_t)ad; }
    *out = z; *outn = bn + 6;
    return KRF_OK;
}

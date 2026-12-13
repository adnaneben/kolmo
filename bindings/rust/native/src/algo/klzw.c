/* LZW code streams of GIF, TIFF and PDF: decoder and exact rebuild (klzw.h). */
#include "algo/klzw.h"
#include <stdlib.h>
#include <string.h>

#define LZW_MAX 4096
#define HSIZE 8192

typedef struct {
    int variant, mcs, clear, eoi, first;
    int16_t prefix[LZW_MAX]; uint8_t suffix[LZW_MAX], firstc[LZW_MAX]; uint16_t len[LZW_MAX];
    int avail, prev;
    uint32_t hkey[HSIZE]; uint16_t hval[HSIZE]; uint32_t hep[HSIZE]; uint32_t epoch;
} lzw_dict;

static int lzw_width(const lzw_dict *d, int avail) {
    int e = d->variant == KLZW_TIFF, w = d->mcs + 1;
    while (w < 12 && avail + e >= (1 << w)) w++;
    return w;
}
static void dict_init(lzw_dict *d, int variant, int mcs) {
    memset(d, 0, sizeof *d);
    d->variant = variant; d->mcs = mcs; d->clear = 1 << mcs; d->eoi = d->clear + 1; d->first = d->clear + 2;
    for (int i = 0; i < d->clear; i++) { d->prefix[i] = -1; d->suffix[i] = d->firstc[i] = (uint8_t)i; d->len[i] = 1; }
    d->avail = d->first; d->prev = -1; d->epoch = 1;
}
static void dict_reset(lzw_dict *d) { d->avail = d->first; d->prev = -1; d->epoch++; }
static inline uint32_t hslot(uint32_t key) { return (key * 2654435761u) >> (32 - 13); }
static int dict_find(const lzw_dict *d, int pre, uint8_t c) {
    uint32_t key = ((uint32_t)pre << 8 | c) + 1, h = hslot(key);
    for (;;) {
        if (d->hep[h] != d->epoch) return -1;
        if (d->hkey[h] == key) return d->hval[h];
        h = (h + 1) & (HSIZE - 1);
    }
}
/* add the entry (pre, c) at d->avail (the decoder's next code) */
static void dict_add(lzw_dict *d, int pre, uint8_t c) {
    int k = d->avail;
    d->prefix[k] = (int16_t)pre; d->suffix[k] = c; d->firstc[k] = d->firstc[pre]; d->len[k] = (uint16_t)(d->len[pre] + 1);
    d->avail++;
    uint32_t key = ((uint32_t)pre << 8 | c) + 1, h = hslot(key);
    for (;;) {
        if (d->hep[h] != d->epoch) { d->hep[h] = d->epoch; d->hkey[h] = key; d->hval[h] = (uint16_t)k; return; }
        if (d->hkey[h] == key) return;   /* the string has a code already: lookups keep the first one */
        h = (h + 1) & (HSIZE - 1);
    }
}

/* ---- bits ---- */
static inline uint32_t get_bits(const uint8_t *in, size_t n, uint64_t pos, int w, int lsb) {
    size_t b = (size_t)(pos >> 3); int r = (int)(pos & 7);
    uint32_t b0 = b < n ? in[b] : 0, b1 = b + 1 < n ? in[b + 1] : 0, b2 = b + 2 < n ? in[b + 2] : 0;
    if (lsb) return ((b0 | b1 << 8 | b2 << 16) >> r) & ((1u << w) - 1);
    return ((b0 << 16 | b1 << 8 | b2) >> (24 - r - w)) & ((1u << w) - 1);
}
typedef struct { uint8_t *p; size_t n, cap, max; uint32_t bb; int bl, lsb, oom, over; } lzw_w;   /* max: 0 or the most bytes */
static void lw_byte(lzw_w *w, uint8_t b) {
    if (w->n == w->cap) {
        if (w->max && w->n >= w->max) { w->over = w->oom = 1; return; }
        size_t c = w->cap ? 2 * w->cap : 4096; if (w->max && c > w->max) c = w->max;
        uint8_t *q = realloc(w->p, c);
        if (!q) { w->oom = 1; return; }
        w->p = q; w->cap = c;
    }
    w->p[w->n++] = b;
}
static void lw_put(lzw_w *w, uint32_t v, int nb) {
    if (w->lsb) { w->bb |= v << w->bl; w->bl += nb; while (w->bl >= 8) { lw_byte(w, (uint8_t)w->bb); w->bb >>= 8; w->bl -= 8; } }
    else { w->bb = w->bb << nb | v; w->bl += nb; while (w->bl >= 8) { w->bl -= 8; lw_byte(w, (uint8_t)(w->bb >> w->bl)); } w->bb &= (1u << w->bl) - 1; }
}
static void lw_pad(lzw_w *w, uint8_t pad) {   /* the last partial byte with the recorded pad bits */
    if (!w->bl) return;
    if (w->lsb) lw_byte(w, (uint8_t)(w->bb | (uint32_t)pad << w->bl));
    else lw_byte(w, (uint8_t)(w->bb << (8 - w->bl) | pad));
    w->bb = 0; w->bl = 0;
}

/* ---- the encoder, also run in comparison mode by the analysis ---- */
/* actual != NULL: compare the base encoder's code with actual[k] for every data code, collect the differences in
 * *exc (and follow actual); otherwise apply p->exc and write bits into w. Returns 0, -1 (p or actual do not fit raw),
 * -2 out of memory. */
static int lzw_run(lzw_dict *d, const uint8_t *raw, size_t n, const klzw_params *p, const uint16_t *actual, size_t nact,
                   klzw_exc **exc, uint32_t *nexc, lzw_w *w) {
    dict_init(d, p->variant, p->mcs);
    int literal = (p->flags & KLZW_F_LITERAL) != 0;
    uint32_t ci = 0, since = 0, ei = 0, ecap = 0; size_t k = 0, pos = 0;
    if (exc) { *exc = NULL; *nexc = 0; }
    for (;;) {
        while (ci < p->nclear && since == p->clear[ci]) {
            if (w) lw_put(w, (uint32_t)d->clear, lzw_width(d, d->avail));
            dict_reset(d); since = 0; ci++;
        }
        if (pos >= n) break;
        int wd = lzw_width(d, d->avail);
        if (d->prev >= 0 && d->avail < LZW_MAX) dict_add(d, d->prev, raw[pos]);
        if (raw[pos] >= d->clear) return -1;
        int code;
        if (literal) code = raw[pos];
        else {
            code = raw[pos];
            for (size_t j = pos + 1; j < n; j++) { int c = dict_find(d, code, raw[j]); if (c < 0) break; code = c; }
        }
        int want = -1;
        if (actual) { if (k >= nact) return -1; want = actual[k]; }
        else if (ei < p->nexc && p->exc[ei].at == k) { want = p->exc[ei].code; ei++; }
        if (want >= 0 && want != code) {
            if (want >= d->avail || (want >= d->clear && want < d->first)) return -1;
            size_t L = d->len[want];
            if (L > n - pos) return -1;
            int c = want;
            for (size_t q = L; q-- > 0;) { if (raw[pos + q] != d->suffix[c]) return -1; c = d->prefix[c]; }
            if (exc) {
                if (*nexc == ecap) {
                    uint32_t nc = ecap ? 2 * ecap : 64; klzw_exc *x = realloc(*exc, nc * sizeof *x);
                    if (!x) return -2; *exc = x; ecap = nc;
                }
                (*exc)[*nexc].at = (uint32_t)k; (*exc)[*nexc].code = (uint16_t)want; (*nexc)++;
            }
            code = want;
        }
        if (w) { lw_put(w, (uint32_t)code, wd); if (w->oom) return -2; }
        pos += d->len[code]; d->prev = code; since++; k++;
    }
    if (ci != p->nclear) return -1;
    if (actual && k != nact) return -1;
    if (!actual && ei != p->nexc) return -1;
    if (w) {
        if (p->flags & KLZW_F_EOI) lw_put(w, (uint32_t)d->eoi, lzw_width(d, d->avail));
        lw_pad(w, p->pad);
        for (size_t i = 0; i < p->ntail; i++) lw_byte(w, p->tail[i]);
        if (w->oom) return -2;
    }
    return 0;
}

int klzw_encode(const uint8_t *raw, size_t n, const klzw_params *p, uint8_t **out, size_t *outn) {
    *out = NULL; *outn = 0;
    if (p->variant > KLZW_MSB || p->mcs < 2 || p->mcs > 8 || (p->flags & ~3u)) return -1;
    lzw_dict *d = malloc(sizeof *d); if (!d) return -2;
    lzw_w w = {0}; w.lsb = p->variant == KLZW_GIF; w.max = p->max_out;
    int r = lzw_run(d, raw, n, p, NULL, 0, NULL, NULL, &w);
    free(d);
    if (r) { free(w.p); return w.over ? -1 : r; }
    if (!w.p) { w.p = malloc(1); if (!w.p) return -2; }
    *out = w.p; *outn = w.n; return 0;
}

int klzw_analyse(const uint8_t *in, size_t n, int variant, int mcs, size_t max_out, uint8_t **raw, size_t *rawn,
                 klzw_params *p, uint64_t *work) {
    memset(p, 0, sizeof *p); *raw = NULL; *rawn = 0;
    if (variant < 0 || variant > KLZW_MSB || mcs < 2 || mcs > 8) return -1;
    lzw_dict *d = malloc(sizeof *d); if (!d) return -2;
    dict_init(d, variant, mcs);
    int lsb = variant == KLZW_GIF, ret = -1;
    uint8_t *o = NULL; size_t on = 0, ocap = 0;
    uint16_t *codes = NULL; size_t nc = 0, ccap = 0;
    uint32_t *clr = NULL, ncl = 0, clcap = 0, since = 0;
    uint64_t pos = 0, total = (uint64_t)n * 8, endbit = 0; int eoi = 0;
    for (;;) {
        int w = lzw_width(d, d->avail);
        if (total - pos < (uint64_t)w) { endbit = pos; break; }
        int code = (int)get_bits(in, n, pos, w, lsb);
        if (code == d->clear) {
            if (ncl == clcap) { uint32_t c = clcap ? 2 * clcap : 16; uint32_t *q = realloc(clr, c * sizeof *q); if (!q) { ret = -2; goto out; } clr = q; clcap = c; }
            clr[ncl++] = since; since = 0; dict_reset(d); pos += (uint64_t)w; continue;
        }
        if (code == d->eoi) { eoi = 1; pos += (uint64_t)w; endbit = pos; break; }
        int valid = d->prev < 0 ? code < d->clear : (code < d->avail && (code < d->clear || code >= d->first)) || (code == d->avail && d->avail < LZW_MAX);
        if (!valid) { endbit = pos; break; }
        pos += (uint64_t)w;
        if (d->prev >= 0 && d->avail < LZW_MAX) dict_add(d, d->prev, code < d->avail ? d->firstc[code] : d->firstc[d->prev]);
        size_t L = d->len[code];
        if (L > max_out - on) { ret = -3; goto out; }
        if (on + L > ocap) {
            size_t c = ocap ? ocap : 65536; while (c < on + L) c *= 2; if (c > max_out) c = max_out;
            uint8_t *q = realloc(o, c); if (!q) { ret = -2; goto out; } o = q; ocap = c;
        }
        int c = code;
        for (size_t q = L; q-- > 0;) { o[on + q] = d->suffix[c]; c = d->prefix[c]; }
        on += L;
        if (nc == ccap) { size_t cc = ccap ? 2 * ccap : 4096; uint16_t *q = realloc(codes, cc * sizeof *q); if (!q) { ret = -2; goto out; } codes = q; ccap = cc; }
        codes[nc++] = (uint16_t)code; d->prev = code; since++;
    }
    if (nc == 0) goto out;   /* no data: not worth a record */
    if (work) *work += n + on;
    {
        size_t eb = (size_t)((endbit + 7) >> 3); int r = (int)(endbit & 7);
        p->variant = (uint8_t)variant; p->mcs = (uint8_t)mcs; p->flags = eoi ? KLZW_F_EOI : 0;
        p->pad = r ? (uint8_t)(lsb ? in[endbit >> 3] >> r : in[endbit >> 3] & ((1u << (8 - r)) - 1)) : 0;
        p->ntail = n - eb;
        if (p->ntail) { p->tail = malloc(p->ntail); if (!p->tail) { ret = -2; goto out; } memcpy(p->tail, in + eb, p->ntail); }
        p->nclear = ncl; p->clear = clr; clr = NULL;
        /* greedy first; literal-only when the greedy exceptions are many */
        klzw_exc *ex = NULL; uint32_t nex = 0;
        int e = lzw_run(d, o, on, p, codes, nc, &ex, &nex, NULL);
        if (e == -2) { ret = -2; goto out; }
        if (e == 0 && nex > nc / 8) {
            klzw_exc *ex2 = NULL; uint32_t nex2 = 0; p->flags |= KLZW_F_LITERAL;
            int e2 = lzw_run(d, o, on, p, codes, nc, &ex2, &nex2, NULL);
            if (e2 == 0 && nex2 < nex) { free(ex); ex = ex2; nex = nex2; } else { free(ex2); p->flags &= ~KLZW_F_LITERAL; }
        }
        if (e) { free(ex); goto out; }
        p->exc = ex; p->nexc = nex;
        /* check the whole rebuild */
        uint8_t *re; size_t rn;
        int v = klzw_encode(o, on, p, &re, &rn);
        if (v == -2) { ret = -2; goto out; }
        if (v || rn != n || (n && memcmp(re, in, n))) { free(re); goto out; }
        free(re);
        if (work) *work += on;
        ret = 0;
    }
out:
    free(d); free(codes); free(clr);
    if (ret) { free(o); klzw_params_free(p); return ret; }
    if (!o) o = malloc(1);
    *raw = o; *rawn = on;
    return o ? 0 : -2;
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
        if (!(b & 128)) { if (b == 0 && sh) return -1; *v = x; return 0; }
        sh += 7;
    }
}
size_t klzw_params_size(const klzw_params *p) {
    size_t k = 3 + uv_len(p->nclear) + uv_len(p->nexc) + uv_len(p->ntail) + p->ntail; uint32_t prev = 0;
    for (uint32_t i = 0; i < p->nclear; i++) k += uv_len(p->clear[i]);
    for (uint32_t i = 0; i < p->nexc; i++) { k += uv_len(p->exc[i].at - prev) + uv_len(p->exc[i].code); prev = p->exc[i].at; }
    return k;
}
size_t klzw_params_put(uint8_t *w, const klzw_params *p) {
    size_t k = 0; uint32_t prev = 0;
    w[k++] = (uint8_t)(p->variant | p->mcs << 4); w[k++] = p->flags; w[k++] = p->pad;
    k += uv_put(w + k, p->nclear);
    for (uint32_t i = 0; i < p->nclear; i++) k += uv_put(w + k, p->clear[i]);
    k += uv_put(w + k, p->nexc);
    for (uint32_t i = 0; i < p->nexc; i++) { k += uv_put(w + k, p->exc[i].at - prev); k += uv_put(w + k, p->exc[i].code); prev = p->exc[i].at; }
    k += uv_put(w + k, p->ntail);
    if (p->ntail) memcpy(w + k, p->tail, p->ntail);   /* no tail: p->tail is NULL */
    k += p->ntail;
    return k;
}
int klzw_params_get(const uint8_t *r, size_t n, size_t *pos, klzw_params *p) {
    memset(p, 0, sizeof *p);
    if (*pos > n || n - *pos < 3) return -1;
    p->variant = r[*pos] & 15; p->mcs = r[*pos] >> 4; p->flags = r[*pos + 1]; p->pad = r[*pos + 2]; *pos += 3;
    if (p->variant > KLZW_MSB || p->mcs < 2 || p->mcs > 8 || (p->flags & ~3u) || p->pad > 127) return -1;
    if (p->variant != KLZW_GIF && p->mcs != 8) return -1;
    uint64_t c, v;
    if (uv_get(r, n, pos, &c) || c > n - *pos) return -1;
    p->nclear = (uint32_t)c;
    if (c && !(p->clear = malloc((size_t)c * sizeof *p->clear))) return -1;
    for (uint32_t i = 0; i < p->nclear; i++) { if (uv_get(r, n, pos, &v) || v > UINT32_MAX) goto bad; p->clear[i] = (uint32_t)v; }
    if (uv_get(r, n, pos, &c) || c > (n - *pos) / 2) goto bad;
    p->nexc = (uint32_t)c;
    if (c && !(p->exc = malloc((size_t)c * sizeof *p->exc))) goto bad;
    uint64_t prev = 0;
    for (uint32_t i = 0; i < p->nexc; i++) {
        uint64_t d;
        if (uv_get(r, n, pos, &d) || uv_get(r, n, pos, &v) || (i && !d) || prev + d > UINT32_MAX || v >= LZW_MAX) goto bad;
        prev += d; p->exc[i].at = (uint32_t)prev; p->exc[i].code = (uint16_t)v;
    }
    if (uv_get(r, n, pos, &c) || c > n - *pos) goto bad;
    p->ntail = (size_t)c;
    if (c) { if (!(p->tail = malloc((size_t)c))) goto bad; memcpy(p->tail, r + *pos, (size_t)c); *pos += (size_t)c; }
    return 0;
bad:
    klzw_params_free(p); return -1;
}
void klzw_params_free(klzw_params *p) {
    free(p->clear); free(p->exc); free(p->tail);
    p->clear = NULL; p->exc = NULL; p->tail = NULL; p->nclear = p->nexc = 0; p->ntail = 0;
}

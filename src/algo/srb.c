/* Stream rebuilds: finding streams in a file, the SRB1 layout and its inverse (srb.h). */
#include "algo/srb.h"
#include "algo/kbz2.h"
#include "algo/klzw.h"
#include "algo/kpackbits.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    size_t off, len;      /* the stream in the input */
    int kind;
    uint8_t *raw; size_t rawn;
    uint8_t *par; size_t parn;   /* serialised parameters */
} srb_rec;
typedef struct { srb_rec *r; size_t n, cap; uint64_t added; int oom; } srb_list;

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

static void rec_free(srb_rec *r) { free(r->raw); free(r->par); r->raw = r->par = NULL; }
/* takes raw and par; refuses streams that overlap one already kept, or past the layout budget */
static void list_add(srb_list *L, size_t off, size_t len, int kind, uint8_t *raw, size_t rawn, uint8_t *par, size_t parn, uint64_t budget) {
    for (size_t i = 0; i < L->n; i++)
        if (off < L->r[i].off + L->r[i].len && L->r[i].off < off + len) { free(raw); free(par); return; }
    /* what the stream adds to the layout: its decoded bytes, recipe and record (at most 21 bytes) replace its len bytes
     * (a stream that shrinks the layout counts nothing) */
    uint64_t grow = (uint64_t)rawn + parn + 24;
    grow = grow > len ? grow - len : 0;
    if (L->added + grow > budget) { free(raw); free(par); return; }
    if (L->n == L->cap) {
        size_t c = L->cap ? 2 * L->cap : 16; srb_rec *q = realloc(L->r, c * sizeof *q);
        if (!q) { L->oom = 1; free(raw); free(par); return; }
        L->r = q; L->cap = c;
    }
    L->r[L->n++] = (srb_rec){off, len, kind, raw, rawn, par, parn};
    L->added += grow;
}

/* ---- bzip2 ---- */
static size_t try_bz2(const uint8_t *in, size_t n, size_t i, size_t maxraw, srb_list *L, uint64_t budget, srb_stats *st, unsigned maxpm,
                      unsigned maxpm_emb) {
    if (i && maxpm_emb) maxpm = maxpm_emb;
    static const uint8_t blk[6] = {0x31, 0x41, 0x59, 0x26, 0x53, 0x59}, eos[6] = {0x17, 0x72, 0x45, 0x38, 0x50, 0x90};
    if (n - i < 14 || in[i + 3] < '1' || in[i + 3] > '9' || (memcmp(in + i + 4, blk, 6) && memcmp(in + i + 4, eos, 6))) return 0;
    if (st) st->found[SRB_K_BZ2]++;
    if (maxpm) {   /* the first block's ratio: a stream bzip2 already codes near its best is left as it is */
        uint32_t nb; size_t fb;
        int pr = kbz2_probe(in + i, n - i, &nb, &fb);
        if (pr == -2) { L->oom = 1; return 0; }
        if (pr || (nb && (uint64_t)fb * 1000 > (uint64_t)maxpm * nb)) return 0;
    }
    uint8_t *raw; size_t rawn, used; kbz2_params p;
    int r = kbz2_analyse(in + i, n - i, maxraw, &raw, &rawn, &used, &p, NULL);
    if (r == -2) { L->oom = 1; return 0; }
    if (r) return 0;
    size_t pn = kbz2_params_size(&p); uint8_t *par = malloc(pn);
    if (!par) { free(raw); kbz2_params_free(&p); L->oom = 1; return 0; }
    kbz2_params_put(par, &p); kbz2_params_free(&p);
    if (used < SRB_MIN_STREAM) { free(raw); free(par); return used; }
    list_add(L, i, used, SRB_K_BZ2, raw, rawn, par, pn, budget);
    return used;
}

/* ---- GIF ---- */
/* skip sub-blocks from p; returns the position after the terminator, or 0 when they run past n */
static size_t gif_skip(const uint8_t *in, size_t n, size_t p) {
    while (p < n) { size_t k = in[p]; p += 1 + k; if (k == 0) return p <= n ? p : 0; }
    return 0;
}
static int gif_stream(const uint8_t *in, size_t start, size_t end, int mcs, size_t maxraw, srb_list *L, uint64_t budget) {
    /* gather the sub-blocks */
    size_t nsub = 0, tot = 0, p = start;
    while (in[p]) { tot += in[p]; nsub++; p += 1 + in[p]; }
    if (!nsub) return 0;
    uint8_t *data = malloc(tot); if (!data) { L->oom = 1; return 0; }
    int std = 1; size_t q = 0, k = 0; p = start;
    while (in[p]) { size_t s = in[p]; if (k + 1 < nsub ? s != 255 : 0) std = 0; memcpy(data + q, in + p + 1, s); q += s; p += 1 + s; k++; }
    uint8_t *raw; size_t rawn; klzw_params lp;
    int r = klzw_analyse(data, tot, KLZW_GIF, mcs, maxraw, &raw, &rawn, &lp, NULL);
    free(data);
    if (r) { if (r == -2) L->oom = 1; return 0; }
    size_t lpn = klzw_params_size(&lp);
    if (lp.nexc > rawn / 64 + 16 || lpn > tot / 4 + 64) { free(raw); klzw_params_free(&lp); return 0; }
    size_t pn = 1 + (std ? 0 : uv_len(nsub) + nsub) + lpn;
    uint8_t *par = malloc(pn); if (!par) { free(raw); klzw_params_free(&lp); L->oom = 1; return 0; }
    size_t w = 0; par[w++] = std ? 0 : 1;
    if (!std) { w += uv_put(par + w, nsub); p = start; while (in[p]) { par[w++] = in[p]; p += 1 + in[p]; } }
    w += klzw_params_put(par + w, &lp); klzw_params_free(&lp);
    list_add(L, start, end - start, SRB_K_GIF, raw, rawn, par, w, budget);
    return 1;
}
static size_t try_gif(const uint8_t *in, size_t n, size_t g, size_t maxraw, srb_list *L, uint64_t budget, srb_stats *st) {
    if (n - g < 14 || memcmp(in + g, "GIF8", 4) || (in[g + 4] != '7' && in[g + 4] != '9') || in[g + 5] != 'a') return 0;
    size_t p = g + 13; uint8_t pk = in[g + 10];
    if (pk & 0x80) p += (size_t)3 << ((pk & 7) + 1);
    for (int guard = 0; p < n && guard < 1000000; guard++) {
        uint8_t b = in[p];
        if (b == 0x21) { if (n - p < 3) break; size_t e = gif_skip(in, n, p + 2); if (!e) break; p = e; }
        else if (b == 0x2C) {
            if (n - p < 11) break;
            uint8_t ipk = in[p + 9]; p += 10;
            if (ipk & 0x80) p += (size_t)3 << ((ipk & 7) + 1);
            if (p >= n) break;
            int mcs = in[p++];
            size_t e = gif_skip(in, n, p); if (!e) break;
            if (st) st->found[SRB_K_GIF]++;
            if (mcs >= 2 && mcs <= 8 && e - p >= SRB_MIN_STREAM && gif_stream(in, p, e, mcs, maxraw, L, budget) && st) st->rebuilt[SRB_K_GIF]++;
            p = e;
        } else if (b == 0x3B) { p++; break; }
        else break;
    }
    return p - g;
}

/* ---- TIFF ---- */
typedef struct { const uint8_t *p; size_t n; int be; } tiffr;
static uint32_t t16(const tiffr *t, size_t o) { return t->be ? (uint32_t)t->p[o] << 8 | t->p[o + 1] : (uint32_t)t->p[o + 1] << 8 | t->p[o]; }
static uint32_t t32(const tiffr *t, size_t o) { return t->be ? (uint32_t)t16(t, o) << 16 | t16(t, o + 2) : (uint32_t)t16(t, o + 2) << 16 | t16(t, o); }
/* the values of an entry of type SHORT or LONG at e; NULL when malformed */
static uint32_t *tiff_values(const tiffr *t, size_t e, uint32_t *cnt) {
    uint32_t type = t16(t, e + 2), c = t32(t, e + 4);
    size_t sz = type == 3 ? 2 : type == 4 ? 4 : 0;
    if (!sz || c == 0 || c > (1u << 24)) return NULL;
    size_t at = (size_t)c * sz <= 4 ? e + 8 : t32(t, e + 8);
    if (at > t->n || (size_t)c * sz > t->n - at) return NULL;
    uint32_t *v = malloc((size_t)c * sizeof *v); if (!v) return NULL;
    for (uint32_t i = 0; i < c; i++) v[i] = sz == 2 ? t16(t, at + 2 * (size_t)i) : t32(t, at + 4 * (size_t)i);
    *cnt = c; return v;
}
static void tiff_strip(const uint8_t *in, size_t n, size_t off, size_t len, int comp, size_t maxraw, srb_list *L, uint64_t budget, srb_stats *st) {
    if (off > n || len > n - off || len < SRB_MIN_STREAM) return;
    int kind = comp == 5 ? SRB_K_LZW : SRB_K_PB;
    if (st) st->found[kind]++;
    for (size_t i = 0; i < L->n; i++) if (off < L->r[i].off + L->r[i].len && L->r[i].off < off + len) return;
    uint8_t *raw = NULL; size_t rawn = 0, pn; uint8_t *par;
    if (kind == SRB_K_LZW) {
        klzw_params lp;
        if (in[off] == 0 && (in[off + 1] & 1)) return;   /* old-style (bit-reversed) LZW of libtiff before 1990s: not handled */
        int r = klzw_analyse(in + off, len, KLZW_TIFF, 8, maxraw, &raw, &rawn, &lp, NULL);
        if (r) { if (r == -2) L->oom = 1; return; }
        pn = klzw_params_size(&lp);
        if (lp.nexc > rawn / 64 + 16 || pn > len / 4 + 64) { free(raw); klzw_params_free(&lp); return; }
        if (!(par = malloc(pn))) { L->oom = 1; free(raw); klzw_params_free(&lp); return; }
        klzw_params_put(par, &lp); klzw_params_free(&lp);
    } else {
        kpb_params bp; memset(&bp, 0, sizeof bp); bp.ok = 1u << KPB_RUN2 | 1u << KPB_RUN3;
        int r = kpb_analyse_seg(in + off, len, maxraw, &raw, &rawn, &bp);
        if (r) { free(raw); kpb_params_free(&bp); if (r == -2) L->oom = 1; return; }
        kpb_finish(&bp);
        pn = kpb_params_size(&bp);
        if (!(par = malloc(pn))) { free(raw); kpb_params_free(&bp); L->oom = 1; return; }
        kpb_params_put(par, &bp); kpb_params_free(&bp);
    }
    size_t before = L->n;
    list_add(L, off, len, kind, raw, rawn, par, pn, budget);
    if (st && L->n > before) st->rebuilt[kind]++;
}
static void try_tiff(const uint8_t *in, size_t n, size_t maxraw, srb_list *L, uint64_t budget, srb_stats *st, unsigned kinds) {
    if (n < 16) return;
    tiffr t = {in, n, 0};
    if (!memcmp(in, "II*\0", 4)) t.be = 0; else if (!memcmp(in, "MM\0*", 4)) t.be = 1; else return;
    size_t ifd = t32(&t, 4), seen[64]; int ns = 0;
    while (ifd && ns < 64) {
        for (int i = 0; i < ns; i++) if (seen[i] == ifd) return;
        seen[ns++] = ifd;
        if (ifd > n - 2) return;
        uint32_t ne = t16(&t, ifd);
        if ((size_t)ne * 12 + 6 > n - ifd) return;
        uint32_t comp = 1, *off = NULL, *cnt = NULL, no = 0, nc = 0;
        for (uint32_t k = 0; k < ne; k++) {
            size_t e = ifd + 2 + 12 * (size_t)k; uint32_t tag = t16(&t, e);
            if (tag == 259) { uint32_t c; uint32_t *v = tiff_values(&t, e, &c); if (v) { comp = v[0]; free(v); } }
            else if ((tag == 273 || tag == 324) && !off) off = tiff_values(&t, e, &no);
            else if ((tag == 279 || tag == 325) && !cnt) cnt = tiff_values(&t, e, &nc);
        }
        if (((comp == 5 && (kinds & 1u << SRB_K_LZW)) || (comp == 32773 && (kinds & 1u << SRB_K_PB))) && off && cnt && no == nc)
            for (uint32_t s = 0; s < no && !L->oom; s++) tiff_strip(in, n, off[s], cnt[s], (int)comp, maxraw, L, budget, st);
        free(off); free(cnt);
        ifd = t32(&t, ifd + 2 + 12 * (size_t)ne);
    }
}

/* ---- PSD / PSB ---- */
static uint64_t be(const uint8_t *p, int k) { uint64_t v = 0; for (int i = 0; i < k; i++) v = v << 8 | p[i]; return v; }
static void try_psd(const uint8_t *in, size_t n, size_t maxraw, srb_list *L, uint64_t budget, srb_stats *st) {
    if (n < 40 || memcmp(in, "8BPS", 4)) return;
    int ver = (int)be(in + 4, 2); if (ver != 1 && ver != 2) return;
    uint64_t ch = be(in + 12, 2), h = be(in + 14, 4), wd = be(in + 18, 4), depth = be(in + 22, 2);
    if (!ch || !h || !wd || (depth != 1 && depth != 8 && depth != 16 && depth != 32)) return;
    size_t p = 26;
    for (int s = 0; s < 3; s++) {
        int lw = s == 2 && ver == 2 ? 8 : 4;
        if (n - p < (size_t)lw) return;
        uint64_t l = be(in + p, lw); p += (size_t)lw;
        if (l > n - p) return;
        p += (size_t)l;
    }
    if (n - p < 2 || be(in + p, 2) != 1) return;
    p += 2;
    int cw = ver == 2 ? 4 : 2;
    uint64_t rows = ch * h, rowlen = (wd * depth + 7) / 8;
    if (rows > (n - p) / (uint64_t)cw) return;
    size_t data = p + (size_t)rows * (size_t)cw, q = data;
    for (uint64_t r = 0; r < rows; r++) { uint64_t c = be(in + p + (size_t)r * (size_t)cw, cw); if (c > n - q) return; q += (size_t)c; }
    if (st) st->found[SRB_K_PSD]++;
    if (rows * rowlen > maxraw || q - p < SRB_MIN_STREAM) return;
    kpb_params bp; memset(&bp, 0, sizeof bp); bp.ok = 1u << KPB_RUN2 | 1u << KPB_RUN3;
    uint8_t *raw = NULL; size_t rawn = 0, at = data;
    for (uint64_t r = 0; r < rows; r++) {
        size_t c = (size_t)be(in + p + (size_t)r * (size_t)cw, cw), before = rawn;
        int e = kpb_analyse_seg(in + at, c, maxraw, &raw, &rawn, &bp);
        if (e || rawn - before != rowlen) { if (e == -2) L->oom = 1; free(raw); kpb_params_free(&bp); return; }
        at += c;
    }
    kpb_finish(&bp);
    size_t pn = uv_len(rows) + uv_len(rowlen) + 1 + kpb_params_size(&bp);
    uint8_t *par = malloc(pn); if (!par) { free(raw); kpb_params_free(&bp); L->oom = 1; return; }
    size_t w = uv_put(par, rows); w += uv_put(par + w, rowlen); par[w++] = (uint8_t)cw; w += kpb_params_put(par + w, &bp);
    kpb_params_free(&bp);
    size_t before = L->n;
    list_add(L, p, q - p, SRB_K_PSD, raw, rawn, par, w, budget);
    if (st && L->n > before) st->rebuilt[SRB_K_PSD]++;
}

/* ---- rebuilding one stream ----
 * Memory (the decoder's figure, SRB_DEC_WORK): the output buffer never holds more than lim bytes (the original size),
 * and a stream's re-encoding, made before it is appended, stops at what is left of lim (max_out of each coder), so the
 * two together stay within lim; the coders' own tables are within SRB_DEC_WORK. */
typedef struct { uint8_t *p; size_t n, cap, lim; } obuf;
static int ob_put(obuf *o, const uint8_t *s, size_t k) {
    if (k > o->lim - o->n) return -1;   /* past the original size: not a valid layout */
    if (k > o->cap - o->n) {
        size_t c = o->cap ? o->cap : 65536; while (c - o->n < k) { if (c > SIZE_MAX / 2) return -2; c *= 2; }
        if (c > o->lim) c = o->lim;
        uint8_t *q = realloc(o->p, c ? c : 1); if (!q) return -2; o->p = q; o->cap = c;
    }
    if (k) memcpy(o->p + o->n, s, k);   /* an empty piece: o->p may still be NULL (memcpy(NULL, ., 0) is undefined) */
    o->n += k; return 0;
}
/* append the stream of kind with parameters par[*pos..) and content raw[0..rawn) to o */
static int rebuild(int kind, const uint8_t *par, size_t pn, size_t *pos, const uint8_t *raw, size_t rawn, obuf *o) {
    uint8_t *s = NULL; size_t sn = 0; int r = -1;
    const size_t left = o->lim - o->n;   /* the stream, as it is appended, fits in what is left of the output */
    if (!left) return -1;
    if (kind == SRB_K_BZ2) {
        kbz2_params p; if (kbz2_params_get(par, pn, pos, &p)) return -1;
        p.max_out = left;
        r = kbz2_encode(raw, rawn, &p, &s, &sn); kbz2_params_free(&p);
        if (!r) r = ob_put(o, s, sn);
    } else if (kind == SRB_K_GIF || kind == SRB_K_LZW) {
        int form = 0; uint64_t nsub = 0; size_t sizes = 0;
        if (kind == SRB_K_GIF) {
            if (*pos >= pn) return -1;
            form = par[(*pos)++];
            if (form > 1) return -1;
            if (form == 1) { if (uv_get(par, pn, pos, &nsub) || nsub == 0 || nsub > pn - *pos) return -1; sizes = *pos; *pos += (size_t)nsub; }
        }
        klzw_params p; if (klzw_params_get(par, pn, pos, &p)) return -1;
        if ((kind == SRB_K_GIF) != (p.variant == KLZW_GIF)) { klzw_params_free(&p); return -1; }
        p.max_out = left;
        r = klzw_encode(raw, rawn, &p, &s, &sn); klzw_params_free(&p);
        if (r) goto out;
        if (kind == SRB_K_LZW) { r = ob_put(o, s, sn); goto out; }
        r = -1;
        size_t q = 0;
        if (form == 0) {
            if (!sn) goto out;
            while (q < sn) { size_t k = sn - q < 255 ? sn - q : 255; uint8_t b = (uint8_t)k; if (ob_put(o, &b, 1) || ob_put(o, s + q, k)) { r = -2; goto out; } q += k; }
        } else {
            for (uint64_t i = 0; i < nsub; i++) {
                size_t k = par[sizes + i];
                if (!k || k > sn - q) goto out;
                if (ob_put(o, par + sizes + i, 1) || ob_put(o, s + q, k)) { r = -2; goto out; }
                q += k;
            }
            if (q != sn) goto out;
        }
        uint8_t z = 0; r = ob_put(o, &z, 1);
    } else if (kind == SRB_K_PB) {
        kpb_params p; if (kpb_params_get(par, pn, pos, &p)) return -1;
        p.max_out = left;
        size_t hp = 0, cap = 0;
        r = kpb_encode_seg(raw, rawn, &p, &hp, &s, &sn, &cap);
        if (!r) r = ob_put(o, s, sn);
        if (!r && p.mode == KPB_EXPLICIT) {   /* no-op headers after the last data */
            static const uint8_t nop = 128;
            while (!r && hp < p.nhdr && p.hdr[hp] == 128) { r = ob_put(o, &nop, 1); hp++; }
            if (!r && hp != p.nhdr) r = -1;
        }
        kpb_params_free(&p);
    } else if (kind == SRB_K_PSD) {
        uint64_t rows, rowlen;
        if (uv_get(par, pn, pos, &rows) || uv_get(par, pn, pos, &rowlen) || *pos >= pn) return -1;
        int cw = par[(*pos)++];
        if ((cw != 2 && cw != 4) || !rows || rowlen == 0 || rows > rawn / rowlen || rows * rowlen != rawn) return -1;
        if (rows > left / (uint64_t)cw) return -1;   /* the table alone would pass the original size */
        kpb_params p; if (kpb_params_get(par, pn, pos, &p)) return -1;
        p.max_out = left - (size_t)rows * (size_t)cw; if (!p.max_out) { kpb_params_free(&p); return -1; }
        size_t hp = 0, cap = 0; r = 0;
        uint8_t *tab = malloc((size_t)rows * (size_t)cw); if (!tab) { kpb_params_free(&p); return -2; }
        for (uint64_t i = 0; i < rows && !r; i++) {
            size_t before = sn;
            r = kpb_encode_seg(raw + (size_t)i * (size_t)rowlen, (size_t)rowlen, &p, &hp, &s, &sn, &cap);
            size_t c = sn - before;
            if (!r && cw == 2 && c > 0xffff) r = -1;
            for (int b = 0; b < cw && !r; b++) tab[(size_t)i * (size_t)cw + (size_t)b] = (uint8_t)(c >> (8 * (cw - 1 - b)));
        }
        if (!r && p.mode == KPB_EXPLICIT && hp != p.nhdr) r = -1;
        kpb_params_free(&p);
        if (!r) r = ob_put(o, tab, (size_t)rows * (size_t)cw);
        if (!r) r = ob_put(o, s, sn);
        free(tab);
    }
out:
    free(s);
    return r == -2 ? -2 : r ? -1 : 0;
}

int srb_forward(const uint8_t *in, size_t n, const srb_opts *opts, uint8_t **out, size_t *outn, srb_stats *stats) {
    *out = NULL; *outn = 0;
    if (stats) memset(stats, 0, sizeof *stats);
    unsigned kinds = opts && opts->kinds ? opts->kinds : SRB_KINDS_ALL;
    uint64_t budget = (uint64_t)n * SRB_LAYOUT_FACTOR + SRB_LAYOUT_SLACK;
    if (opts && opts->max_layout && opts->max_layout < budget) budget = opts->max_layout;
    /* the layout is the input, what the streams kept add to it (list_add) and its header (at most 24 bytes): the
     * budget is what they may add. A GIF, TIFF or PSD stream decodes to at most the budget; a bzip2 stream at j to at
     * most what is left of it plus its own length (at most n - j). The buffers then stay within twice the layout. */
    budget = budget > (uint64_t)n + 32 ? budget - n - 32 : 0;
    size_t maxraw = budget > SIZE_MAX ? SIZE_MAX : (size_t)budget;
    srb_list L = {0};
    if (kinds & (1u << SRB_K_PSD)) try_psd(in, n, maxraw, &L, budget, stats);
    if (kinds & (1u << SRB_K_LZW | 1u << SRB_K_PB)) try_tiff(in, n, maxraw, &L, budget, stats, kinds);
    if (kinds & (1u << SRB_K_BZ2 | 1u << SRB_K_GIF)) {
        /* ib, ig: the next 'B' and 'G' at or after i; each is searched again only once i has passed it */
        const unsigned maxpm = opts ? opts->bz2_max_permille : 0, maxpm_emb = opts ? opts->bz2_max_permille_embedded : 0;
        const uint8_t *b0 = kinds & (1u << SRB_K_BZ2) ? memchr(in, 'B', n) : NULL, *g0 = kinds & (1u << SRB_K_GIF) ? memchr(in, 'G', n) : NULL;
        size_t i = 0, ib = b0 ? (size_t)(b0 - in) : n, ig = g0 ? (size_t)(g0 - in) : n;
        while (i + 6 <= n && !L.oom) {
            if (ib < i) { const uint8_t *b = memchr(in + i, 'B', n - i); ib = b ? (size_t)(b - in) : n; }
            if (ig < i) { const uint8_t *g = memchr(in + i, 'G', n - i); ig = g ? (size_t)(g - in) : n; }
            size_t j = ib < ig ? ib : ig;
            if (j + 6 > n) break;
            size_t adv = 0;
            if (j == ib && (kinds & (1u << SRB_K_BZ2)) && in[j + 1] == 'Z' && in[j + 2] == 'h') {
                size_t before = L.n; adv = try_bz2(in, n, j, budget - L.added + (n - j) > SIZE_MAX ? SIZE_MAX : (size_t)(budget - L.added + (n - j)), &L, budget, stats, maxpm, maxpm_emb);
                if (stats && L.n > before) stats->rebuilt[SRB_K_BZ2]++;
            } else if (j == ig && (kinds & (1u << SRB_K_GIF)) && in[j + 1] == 'I' && in[j + 2] == 'F') adv = try_gif(in, n, j, maxraw, &L, budget, stats);
            i = j + (adv ? adv : 1);
        }
    }
    if (L.oom) { for (size_t k = 0; k < L.n; k++) rec_free(&L.r[k]); free(L.r); return -1; }
    /* streams in input order */
    for (size_t a = 1; a < L.n; a++) { srb_rec t = L.r[a]; size_t b = a; while (b && L.r[b - 1].off > t.off) { L.r[b] = L.r[b - 1]; b--; } L.r[b] = t; }
    size_t rl = uv_len(L.n), body = n; uint64_t comp = 0;
    for (size_t k = 0; k < L.n; k++) {
        size_t gap = L.r[k].off - (k ? L.r[k - 1].off + L.r[k - 1].len : 0);
        rl += uv_len(gap) + uv_len(L.r[k].rawn) + 1 + L.r[k].parn;
        body = body - L.r[k].len + L.r[k].rawn; comp += L.r[k].len;
        if (stats) { stats->comp_bytes += L.r[k].len; stats->raw_bytes += L.r[k].rawn; }
    }
    if (opts && comp < opts->min_comp) { for (size_t k = 0; k < L.n; k++) rec_free(&L.r[k]); free(L.r); return 1; }   /* no copy */
    size_t tot = 4 + uv_len(rl) + rl + body;
    uint8_t *o = malloc(tot ? tot : 1);
    if (!o) { for (size_t k = 0; k < L.n; k++) rec_free(&L.r[k]); free(L.r); return -1; }
    size_t w = 0; memcpy(o, "SRB1", 4); w = 4;
    w += uv_put(o + w, rl); w += uv_put(o + w, L.n);
    for (size_t k = 0; k < L.n; k++) {
        size_t gap = L.r[k].off - (k ? L.r[k - 1].off + L.r[k - 1].len : 0);
        w += uv_put(o + w, gap); w += uv_put(o + w, L.r[k].rawn); o[w++] = (uint8_t)L.r[k].kind;
        if (L.r[k].parn) memcpy(o + w, L.r[k].par, L.r[k].parn);
        w += L.r[k].parn;
    }
    size_t prev = 0;
    for (size_t k = 0; k < L.n; k++) {
        memcpy(o + w, in + prev, L.r[k].off - prev); w += L.r[k].off - prev;
        if (L.r[k].rawn) memcpy(o + w, L.r[k].raw, L.r[k].rawn);
        w += L.r[k].rawn;
        prev = L.r[k].off + L.r[k].len;
        rec_free(&L.r[k]);
    }
    memcpy(o + w, in + prev, n - prev); w += n - prev;
    free(L.r);
    *out = o; *outn = w;
    return 0;
}

int srb_recipe_len(const uint8_t *in, size_t n, uint64_t *rl) {
    size_t pos = 4;
    if (n < 6 || memcmp(in, "SRB1", 4) || uv_get(in, n, &pos, rl) || *rl > n - pos) return -1;
    return 0;
}
int srb_inverse(const uint8_t *in, size_t n, size_t cap, uint8_t **out, size_t *outn) {
    *out = NULL; *outn = 0;
    if (n < 6 || memcmp(in, "SRB1", 4)) return -1;
    size_t pos = 4; uint64_t rl, cnt;
    if (uv_get(in, n, &pos, &rl) || rl > n - pos) return -1;
    size_t rend = pos + (size_t)rl, bp = rend;
    if (uv_get(in, rend, &pos, &cnt) || cnt > rl) return -1;
    obuf o = {0}; o.lim = cap; int r = 0;
    for (uint64_t k = 0; k < cnt && !r; k++) {
        uint64_t gap, dl;
        if (uv_get(in, rend, &pos, &gap) || uv_get(in, rend, &pos, &dl) || pos >= rend) { r = -1; break; }
        int kind = in[pos++];
        if (gap > n - bp || dl > n - bp - gap) { r = -1; break; }
        if (o.n + gap > cap) { r = -1; break; }
        if ((r = ob_put(&o, in + bp, (size_t)gap))) break;
        bp += (size_t)gap;
        if (kind < SRB_K_BZ2 || kind > SRB_K_PSD) { r = -1; break; }
        r = rebuild(kind, in, rend, &pos, in + bp, (size_t)dl, &o);
        bp += (size_t)dl;
        if (!r && o.n > cap) r = -1;
    }
    if (!r && pos != rend) r = -1;
    if (!r && n - bp > cap - (o.n < cap ? o.n : cap)) r = -1;
    if (!r) r = ob_put(&o, in + bp, n - bp);
    if (r) { free(o.p); return r; }
    if (!o.p) { o.p = malloc(1); if (!o.p) return -2; }
    *out = o.p; *outn = o.n;
    return 0;
}

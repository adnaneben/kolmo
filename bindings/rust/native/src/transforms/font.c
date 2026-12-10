/* Font table transform (route R19, block codec 54; FORMAT.md 7.4a). WOFF2's idea, made exact.
 *
 * kfont_fwd turns a TrueType/OpenType file (sfnt: 00010000, 'true', 'OTTO'), a collection ('ttcf') or a bare CFF
 * font program (PDF FontFile3 /Type1C, /CIDFontType0C) into a layout of separate streams; kfont_inv rebuilds the
 * exact original bytes. Nothing is normalised: every byte the streams cannot derive is stored.
 *
 *   - glyf: one kind byte per glyph, contour counts, contour point counts, the flag bytes, the coordinate bytes
 *     (point by point, x then y), instruction lengths and bytes, composite records and stored bounding boxes,
 *     each its own stream. The flag and coordinate bytes are kept as written (repeat runs included), so any
 *     encoding the font uses round-trips. Bounding boxes of simple glyphs are computed from the points; padding is
 *     predicted from the font's alignment. loca is rebuilt from the glyph lengths.
 *   - hmtx: advance widths in one stream; left side bearings equal to the glyph's xMin are derived, others stored.
 *   - CFF (OpenType 'CFF ' table or a bare program): CharStrings, global and local Subrs INDEX elements split into
 *     an operator stream (each operator after the count of its operands), an operand stream (the number bytes as
 *     written) and a hint-mask stream (hint-mask lengths come from running the charstrings).
 *   - other tables: stored in table order in one stream; the directory, offsets, checksums, searchRange fields,
 *     padding and head.checkSumAdjustment are predicted. A final patch list repairs every predicted byte that
 *     differs, so any directory, padding or checksum the file carries round-trips.
 * Elements a transform cannot reproduce (a glyph that does not parse, a charstring whose hint masks were never
 * reached) are stored raw inside their stream; a table whose structure does not fit is stored whole.
 *
 * Entry points (also the API of the PDF route for FontFile2 and FontFile3 streams, which are sfnt or bare CFF
 * programs once their filters are undone):
 *   kfont_sniff(s, n)        cheap check: starts like an sfnt, a TTC or a CFF header
 *   kfont_fwd(s, n, &tn)     the layout (malloc'd, tn bytes), or NULL: then code the bytes as they are
 *   kfont_inv(t, tn, out, n) the n original bytes from a layout; 0, or -1 for a layout that is not valid
 *   kfont_cuts(t, tn, cut)   where to cut the layout into separately coded parts (each large stream alone)
 * core/compress.c (font_compress_frame) codes the parts as nested frames and keeps the result only when it is
 * smaller than the file coded normally; a caller inside another container should keep the smaller the same way.
 *
 * Layout: "KFT1" | uv n | uv KFN_NS | uv length of each stream | the streams. uv: LEB128.
 * The decoder bounds every count and length by the output size and the stream it reads; it never writes past n.
 * Part of the single translation unit built from src/kolmo.c (prefix kfn_; entry points kfont_*). */

enum { KFN_STRUCT, KFN_GAP, KFN_TAB, KFN_GKIND, KFN_GNC, KFN_GNPT, KFN_GFLAG, KFN_GXY, KFN_GILEN, KFN_GINSTR, KFN_GCOMP,
       KFN_GBBOX, KFN_GPAD, KFN_GRAW, KFN_HADV, KFN_HLSB, KFN_CSTR, KFN_CKIND, KFN_COPS, KFN_CARGS, KFN_CMASK, KFN_CRAW,
       KFN_PATCH, KFN_NS };
enum { KFN_XRAW = 0, KFN_XGLYF = 1, KFN_XLOCA = 2, KFN_XHMTX = 3, KFN_XCFF = 4, KFN_XHEAD = 5 };
enum { KFN_SFNT = 0, KFN_TTC = 1, KFN_BARECFF = 2 };
#define KFN_MAXFONTS 65536u
#define KFN_MAXEXT (1u << 20)
#define KFN_TAG(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

static inline uint32_t kfn_be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static inline uint32_t kfn_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static inline void kfn_wbe16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void kfn_wbe32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* ------------------------------------------------------------------ growable output streams (encoder) */
typedef struct { uint8_t *p; size_t n, cap; int err; } kfn_buf;
static void kfn_put(kfn_buf *b, const void *s, size_t k) {
    if (b->err || !k) return;
    if (k > b->cap - b->n) {
        size_t c = b->cap ? b->cap : 256;
        while (c - b->n < k) { if (c > SIZE_MAX / 2) { b->err = 1; return; } c *= 2; }
        uint8_t *q = realloc(b->p, c); if (!q) { b->err = 1; return; }
        b->p = q; b->cap = c;
    }
    memcpy(b->p + b->n, s, k); b->n += k;
}
static void kfn_put8(kfn_buf *b, unsigned v) { uint8_t c = (uint8_t)v; kfn_put(b, &c, 1); }
static void kfn_put16(kfn_buf *b, uint32_t v) { uint8_t c[2]; kfn_wbe16(c, v); kfn_put(b, c, 2); }
static void kfn_putuv(kfn_buf *b, uint64_t v) { uint8_t c[10]; int k = 0; do { c[k++] = (uint8_t)((v & 127) | (v > 127 ? 128 : 0)); v >>= 7; } while (v); kfn_put(b, c, (size_t)k); }

/* ------------------------------------------------------------------ bounded readers (decoder) */
typedef struct { const uint8_t *p; size_t n, i; int err; } kfn_rd;
static const uint8_t *kfn_get(kfn_rd *r, size_t k) {
    if (r->err || k > r->n - r->i) { r->err = 1; return NULL; }
    const uint8_t *q = r->p + r->i; r->i += k; return q;
}
static unsigned kfn_g8(kfn_rd *r) { const uint8_t *c = kfn_get(r, 1); return c ? *c : 0; }
static uint32_t kfn_g16(kfn_rd *r) { const uint8_t *c = kfn_get(r, 2); return c ? kfn_be16(c) : 0; }
static uint64_t kfn_guv(kfn_rd *r) {
    uint64_t v = 0;
    for (int s = 0; s < 64; s += 7) {
        const uint8_t *c = kfn_get(r, 1); if (!c) return 0;
        v |= (uint64_t)(*c & 127) << s; if (!(*c & 128)) return v;
    }
    r->err = 1; return 0;
}

/* table checksum as the OpenType directory defines it (zero padding; head without checkSumAdjustment) */
static uint32_t kfn_sum(const uint8_t *p, size_t n) {
    uint32_t s = 0; size_t i = 0;
    for (; i + 4 <= n; i += 4) s += kfn_be32(p + i);
    if (i < n) { uint8_t t[4] = {0}; memcpy(t, p + i, n - i); s += kfn_be32(t); }
    return s;
}

/* ------------------------------------------------------------------ the model both sides share */
typedef struct { uint32_t tag, ext; } kfn_rec;
typedef struct { uint32_t ver, ntab; kfn_rec *rec; uint64_t pos; } kfn_font;
typedef struct { uint64_t len, pos, off; int xf; uint32_t a, b, c, d; } kfn_ext;   /* glyf: a loca ext, b fmt, c ng, d align;
                                                                                     * loca: a glyf ext; hmtx: a glyf ext + 1 (0: none), b nh, c ng */
typedef struct {
    int kind; uint32_t ttc_ver, nfonts, next, nitems; uint8_t dsig[12];
    kfn_font *f; kfn_ext *e; uint32_t *item; uint64_t *gap, *gpos; uint64_t tail, hdrpos;
} kfn_model;
static void kfn_model_free(kfn_model *M) {
    if (M->f) for (uint32_t k = 0; k < M->nfonts; k++) free(M->f[k].rec);
    free(M->f); free(M->e); free(M->item); free(M->gap); free(M->gpos); memset(M, 0, sizeof *M);
}
static uint64_t kfn_ttc_hdr_len(const kfn_model *M) { return 12 + 4 * (uint64_t)M->nfonts + (M->ttc_ver >= 0x00020000u ? 12 : 0); }

/* ================================================================== decoder */
typedef struct { kfn_rd s[KFN_NS]; uint8_t *out; size_t n; uint64_t budget; } kfn_dec;   /* budget: kfn_read_model's
                                                                                          * allocations, bytes (0: none) */

/* glyph points: bounding box from the flag and coordinate bytes (as a renderer reads them) */
static int kfn_pts_bbox(const uint8_t *fl, size_t fn, const uint8_t *xs, const uint8_t *ys, uint32_t npts, int32_t bb[4]) {
    int32_t x = 0, y = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0; size_t fi = 0, xi = 0, yi = 0; uint32_t k = 0;
    while (k < npts) {
        if (fi >= fn) return -1;
        uint8_t f = fl[fi++]; uint32_t rep = 1;
        if (f & 8) { if (fi >= fn) return -1; rep += fl[fi++]; }
        for (uint32_t r = 0; r < rep && k < npts; r++, k++) {
            if (f & 2) { int d = xs[xi++]; x += f & 16 ? d : -d; } else if (!(f & 16)) { x += (int16_t)kfn_be16(xs + xi); xi += 2; }
            if (f & 4) { int d = ys[yi++]; y += f & 32 ? d : -d; } else if (!(f & 32)) { y += (int16_t)kfn_be16(ys + yi); yi += 2; }
            x = (int16_t)x; y = (int16_t)y;
            if (k == 0 || x < x0) x0 = x;
            if (k == 0 || x > x1) x1 = x;
            if (k == 0 || y < y0) y0 = y;
            if (k == 0 || y > y1) y1 = y;
        }
    }
    bb[0] = x0; bb[1] = y0; bb[2] = x1; bb[3] = y1; return 0;
}
/* flag bytes for npts points: their count and the x and y byte counts they imply */
static int kfn_flag_scan(const uint8_t *fl, size_t avail, uint32_t npts, size_t *fn, size_t *xn, size_t *yn) {
    size_t fi = 0, xb = 0, yb = 0; uint32_t k = 0;
    while (k < npts) {
        if (fi >= avail) return -1;
        uint8_t f = fl[fi++]; uint32_t rep = 1;
        if (f & 8) { if (fi >= avail) return -1; rep += fl[fi++]; }
        if (rep > npts - k) rep = npts - k;
        xb += (size_t)rep * (f & 2 ? 1 : f & 16 ? 0 : 2); yb += (size_t)rep * (f & 4 ? 1 : f & 32 ? 0 : 2); k += rep;
    }
    *fn = fi; *xn = xb; *yn = yb; return 0;
}
/* the coordinate bytes of a glyph point by point (x then y of each point: 4% smaller coded than all x then all y);
 * enc: xs, ys into xy (xs, ys are only read); else xy into xs, ys. fl: the glyph's flag bytes, already scanned. */
static void kfn_xy(const uint8_t *fl, uint32_t npts, uint8_t *xy, uint8_t *xs, uint8_t *ys, int enc) {
    size_t fi = 0, xi = 0, yi = 0, k = 0; uint32_t p = 0;
    while (p < npts) {
        uint8_t f = fl[fi++]; uint32_t rep = 1;
        if (f & 8) rep += fl[fi++];
        size_t xb = f & 2 ? 1 : f & 16 ? 0 : 2, yb = f & 4 ? 1 : f & 32 ? 0 : 2;
        for (uint32_t r = 0; r < rep && p < npts; r++, p++) {
            if (xb) { if (enc) memcpy(xy + k, xs + xi, xb); else memcpy(xs + xi, xy + k, xb); }
            if (yb) { if (enc) memcpy(xy + k + xb, ys + yi, yb); else memcpy(ys + yi, xy + k + xb, yb); }
            k += xb + yb; xi += xb; yi += yb;
        }
    }
}
static size_t kfn_align_up(size_t v, uint32_t a) { return a <= 1 ? v : (v + a - 1) / a * a; }

static int kfn_dec_glyf(kfn_dec *D, kfn_model *M, uint32_t gi) {
    kfn_ext *G = &M->e[gi], *L = &M->e[G->a];
    uint8_t *g = D->out + G->pos, *lo = D->out + L->pos; const uint64_t gl = G->len; const uint32_t fmt = G->b, ng = G->c, al = G->d;
    if (L->len != (uint64_t)(ng + 1) * (fmt ? 4 : 2)) return -1;
    size_t w = 0;
    for (uint32_t i = 0; i <= ng; i++) {
        if (fmt) kfn_wbe32(lo + 4 * (size_t)i, (uint32_t)w);
        else { if (w & 1 || w / 2 > 0xFFFF) return -1; kfn_wbe16(lo + 2 * (size_t)i, (uint32_t)(w / 2)); }
        if (i == ng) break;
        unsigned kb = kfn_g8(&D->s[KFN_GKIND]), kind = kb & 3;
        if (D->s[KFN_GKIND].err || kb > 15) return -1;
        size_t st = w;
        if (kind == 0) { if (kb != 0) return -1; continue; }
        if (kind == 3) {
            uint64_t rl = kfn_guv(&D->s[KFN_GRAW]); const uint8_t *r = rl <= gl - w ? kfn_get(&D->s[KFN_GRAW], (size_t)rl) : NULL;
            if (!r || kb != 3) return -1;
            memcpy(g + w, r, (size_t)rl); w += (size_t)rl; continue;
        }
        if (gl - w < 10) return -1;
        uint32_t nc = kfn_g16(&D->s[KFN_GNC]); kfn_wbe16(g + w, nc); w += 10;
        if (kind == 1) {
            if (nc & 0x8000) return -1;
            if ((uint64_t)nc * 2 + 2 > gl - w) return -1;
            uint32_t e = 0xFFFF;
            for (uint32_t c = 0; c < nc; c++) { e = (e + 1 + (uint32_t)kfn_guv(&D->s[KFN_GNPT])) & 0xFFFF; kfn_wbe16(g + w, e); w += 2; }
            uint32_t npts = nc ? e + 1 : 0;
            uint64_t il = kfn_guv(&D->s[KFN_GILEN]); if (il > 0xFFFF || il + 2 > gl - w) return -1;
            kfn_wbe16(g + w, (uint32_t)il); w += 2;
            const uint8_t *ip = kfn_get(&D->s[KFN_GINSTR], (size_t)il); if (!ip && il) return -1;
            if (il) memcpy(g + w, ip, (size_t)il);
            w += (size_t)il;
            kfn_rd *F = &D->s[KFN_GFLAG]; size_t fn, xn, yn;
            if (F->err || kfn_flag_scan(F->p + F->i, F->n - F->i, npts, &fn, &xn, &yn)) return -1;
            if (fn + xn + yn > gl - w) return -1;
            const uint8_t *fp = kfn_get(F, fn), *xy = kfn_get(&D->s[KFN_GXY], xn + yn);
            if ((fn && !fp) || ((xn + yn) && !xy)) return -1;
            if (fn) memcpy(g + w, fp, fn);
            kfn_xy(fp, npts, (uint8_t *)xy, g + w + fn, g + w + fn + xn, 0);
            int32_t bb[4] = {0, 0, 0, 0};
            if (kb & 4) { const uint8_t *b = kfn_get(&D->s[KFN_GBBOX], 8); if (!b) return -1; memcpy(g + st + 2, b, 8); }
            else {
                if (npts && kfn_pts_bbox(g + w, fn, g + w + fn, g + w + fn + xn, npts, bb)) return -1;
                for (int k = 0; k < 4; k++) kfn_wbe16(g + st + 2 + 2 * k, (uint32_t)bb[k] & 0xFFFF);
            }
            w += fn + xn + yn;
        } else {                                                /* composite */
            if (!(nc & 0x8000) || (kb & 4)) return -1;
            const uint8_t *b = kfn_get(&D->s[KFN_GBBOX], 8); if (!b) return -1; memcpy(g + st + 2, b, 8);
            kfn_rd *C = &D->s[KFN_GCOMP]; uint32_t fl;
            do {
                const uint8_t *h = kfn_get(C, 4); if (!h) return -1;
                fl = kfn_be16(h);
                size_t k = 4 + (fl & 1 ? 4 : 2) + (fl & 8 ? 2 : fl & 0x40 ? 4 : fl & 0x80 ? 8 : 0);
                if (k > gl - w) return -1;
                memcpy(g + w, h, 4);
                const uint8_t *t = kfn_get(C, k - 4); if (!t) return -1;
                memcpy(g + w + 4, t, k - 4); w += k;
            } while (fl & 0x20);
            if (fl & 0x100) {
                uint64_t il = kfn_guv(&D->s[KFN_GILEN]); if (il > 0xFFFF || il + 2 > gl - w) return -1;
                kfn_wbe16(g + w, (uint32_t)il); w += 2;
                const uint8_t *ip = kfn_get(&D->s[KFN_GINSTR], (size_t)il); if (!ip && il) return -1;
                if (il) memcpy(g + w, ip, (size_t)il);
                w += (size_t)il;
            }
        }
        if (kb & 8) {                                           /* stored padding */
            uint64_t pl = kfn_guv(&D->s[KFN_GPAD]); const uint8_t *pp = pl <= gl - w ? kfn_get(&D->s[KFN_GPAD], (size_t)pl) : NULL;
            if (!pp && pl) return -1;
            if (pl) memcpy(g + w, pp, (size_t)pl);
            w += (size_t)pl;
        } else {
            size_t e = st + kfn_align_up(w - st, al); if (e > gl) return -1;
            memset(g + w, 0, e - w); w = e;
        }
    }
    uint64_t tl = kfn_guv(&D->s[KFN_GRAW]);                       /* bytes after the last glyph */
    if (tl != gl - w) return -1;
    const uint8_t *t = kfn_get(&D->s[KFN_GRAW], (size_t)tl); if (tl && !t) return -1;
    if (tl) memcpy(g + w, t, (size_t)tl);
    return D->s[KFN_GRAW].err ? -1 : 0;
}

/* xMin of glyph i of a decoded glyf (0 for an empty glyph): the predicted left side bearing */
static int32_t kfn_xmin(const uint8_t *g, uint64_t gl, const uint8_t *lo, uint32_t fmt, uint32_t i) {
    uint64_t a = fmt ? kfn_be32(lo + 4 * (size_t)i) : 2 * (uint64_t)kfn_be16(lo + 2 * (size_t)i);
    uint64_t b = fmt ? kfn_be32(lo + 4 * (size_t)i + 4) : 2 * (uint64_t)kfn_be16(lo + 2 * (size_t)i + 2);
    if (b < a + 10 || b > gl) return 0;
    return (int16_t)kfn_be16(g + a + 2);
}
static int kfn_dec_hmtx(kfn_dec *D, kfn_model *M, uint32_t hi) {
    kfn_ext *H = &M->e[hi]; const uint32_t nh = H->b, ng = H->c;
    if (!nh || nh > ng || H->len != 4 * (uint64_t)nh + 2 * (uint64_t)(ng - nh)) return -1;
    uint8_t *h = D->out + H->pos; const kfn_ext *G = H->a ? &M->e[H->a - 1] : NULL;
    if (G && (G->xf != KFN_XGLYF || G->c < ng)) return -1;
    const uint8_t *a = kfn_get(&D->s[KFN_HADV], 2 * (size_t)nh); if (!a) return -1;
    for (uint32_t i = 0; i < nh; i++) memcpy(h + 4 * (size_t)i, a + 2 * (size_t)i, 2);
    kfn_rd *S = &D->s[KFN_HLSB]; unsigned mode = kfn_g8(S);
#define KFN_LSB_AT(i) (h + ((i) < nh ? 4 * (size_t)(i) + 2 : 4 * (size_t)nh + 2 * (size_t)((i) - nh)))
    if (mode == 1 || !G) {
        if (mode != 1) return -1;
        const uint8_t *l = kfn_get(S, 2 * (size_t)ng); if (!l) return -1;
        for (uint32_t i = 0; i < ng; i++) memcpy(KFN_LSB_AT(i), l + 2 * (size_t)i, 2);
        return 0;
    }
    if (mode != 0) return -1;
    const uint8_t *g = D->out + G->pos, *lo = D->out + M->e[G->a].pos;
    for (uint32_t i = 0; i < ng; i++) kfn_wbe16(KFN_LSB_AT(i), (uint32_t)kfn_xmin(g, G->len, lo, G->b, i) & 0xFFFF);
    uint64_t ne = kfn_guv(S); if (ne > ng) return -1;
    uint64_t at = 0;
    for (uint64_t k = 0; k < ne; k++) {
        at += kfn_guv(S); if (at >= ng) return -1;
        const uint8_t *v = kfn_get(S, 2); if (!v) return -1;
        memcpy(KFN_LSB_AT(at), v, 2); at++;
    }
#undef KFN_LSB_AT
    return S->err ? -1 : 0;
}

/* one charstring or subroutine: the token streams back to bytes */
static int kfn_dec_cs(kfn_dec *D, uint8_t *o, size_t cap, size_t *len) {
    unsigned k = kfn_g8(&D->s[KFN_CKIND]); size_t w = 0;
    if (D->s[KFN_CKIND].err) return -1;
    if (k == 1) {
        uint64_t rl = kfn_guv(&D->s[KFN_CRAW]); const uint8_t *r = rl <= cap ? kfn_get(&D->s[KFN_CRAW], (size_t)rl) : NULL;
        if (!r && rl) return -1;
        if (rl) memcpy(o, r, (size_t)rl);
        *len = (size_t)rl; return 0;
    }
    if (k != 0) return -1;
    for (;;) {
        uint64_t na = kfn_g8(&D->s[KFN_COPS]); if (na == 255) na += kfn_guv(&D->s[KFN_COPS]);
        if (D->s[KFN_COPS].err || na > cap) return -1;
        kfn_rd *A = &D->s[KFN_CARGS];
        for (uint64_t q = 0; q < na; q++) {
            if (A->i >= A->n) return -1;
            unsigned b0 = A->p[A->i]; size_t tl = b0 >= 32 && b0 <= 246 ? 1 : b0 >= 247 && b0 <= 254 ? 2 : b0 == 28 ? 3 : b0 == 255 ? 5 : 0;
            if (!tl || tl > cap - w) return -1;
            const uint8_t *t = kfn_get(A, tl); if (!t) return -1;
            memcpy(o + w, t, tl); w += tl;
        }
        unsigned op = kfn_g8(&D->s[KFN_COPS]); if (D->s[KFN_COPS].err || op >= 32) return -1;
        if (op == 28) break;
        if (w >= cap) return -1;
        o[w++] = (uint8_t)op;
        if (op == 12) { const uint8_t *t = kfn_get(&D->s[KFN_COPS], 1); if (!t || w >= cap) return -1; o[w++] = *t; }
        else if (op == 19 || op == 20) {
            unsigned ml = kfn_g8(&D->s[KFN_CMASK]); const uint8_t *m = kfn_get(&D->s[KFN_CMASK], ml);
            if ((!m && ml) || ml > cap - w) return -1;
            if (ml) memcpy(o + w, m, ml);
            w += ml;
        }
    }
    *len = w; return 0;
}
static int kfn_dec_cff(kfn_dec *D, uint8_t *o, uint64_t L) {
    kfn_rd *S = &D->s[KFN_CSTR], *R = &D->s[KFN_CRAW]; uint64_t w = 0;
    uint64_t nr = kfn_guv(S); if (nr > 65536) return -1;
    for (uint64_t r = 0; r < nr; r++) {
        uint64_t gp = kfn_guv(S); const uint8_t *gb = gp <= L - w ? kfn_get(R, (size_t)gp) : NULL;
        if (!gb && gp) return -1;
        if (gp) memcpy(o + w, gb, (size_t)gp);
        w += gp;
        uint64_t cnt = kfn_guv(S); unsigned os = kfn_g8(S);
        if (S->err || !cnt || cnt > 0xFFFF || os < 1 || os > 4 || 3 + (cnt + 1) * os > L - w) return -1;
        kfn_wbe16(o + w, (uint32_t)cnt); o[w + 2] = (uint8_t)os;
        uint8_t *offs = o + w + 3; uint64_t d = w + 3 + (cnt + 1) * os, p = d;
        for (uint64_t i = 0; i <= cnt; i++) {
            uint64_t v = p - d + 1;
            if (os < 4 && v >> (8 * os)) return -1;
            if (v > 0xFFFFFFFFu) return -1;
            for (unsigned b = 0; b < os; b++) offs[i * os + b] = (uint8_t)(v >> (8 * (os - 1 - b)));
            if (i == cnt) break;
            size_t el; if (kfn_dec_cs(D, o + p, (size_t)(L - p), &el)) return -1;
            p += el;
        }
        w = p;
    }
    uint64_t tl = kfn_guv(S); const uint8_t *t = tl == L - w ? kfn_get(R, (size_t)tl) : NULL;
    if (!t && tl) return -1;
    if (tl != L - w) return -1;
    if (tl) memcpy(o + w, t, (size_t)tl);
    return S->err || R->err ? -1 : 0;
}

/* the structure stream into the model; positions of every item. Every count is checked against what is left of the
 * structure stream before its array is allocated (an extent takes at least 2 bytes there, a font 5, a table record 5,
 * an item 2), and the model's arrays together against the budget (0: none; core/decode.c passes what the frame's
 * declared memory figure leaves beside the layout and the output), so a layout's counts cannot allocate more than its
 * own bytes and the declared figure pay for. */
static int kfn_model_take(uint64_t *used, uint64_t budget, uint64_t count, size_t size) {
    if (count > UINT64_MAX / 2 / size) return -1;
    *used += count * size; return budget && *used > budget ? -1 : 0;
}
static int kfn_read_model(kfn_rd *S, kfn_model *M, size_t n, uint64_t budget) {
    uint64_t used = 0;
    M->kind = (int)kfn_g8(S);
    if (M->kind > KFN_BARECFF) return -1;
    uint64_t ne = kfn_guv(S); if (S->err || !ne || ne > KFN_MAXEXT || ne > n + 1 || ne > (S->n - S->i) / 2) return -1;
    if (kfn_model_take(&used, budget, ne, sizeof *M->e)) return -1;
    M->next = (uint32_t)ne; M->e = calloc(ne, sizeof *M->e); if (!M->e) return -1;
    for (uint32_t j = 0; j < M->next; j++) {
        kfn_ext *E = &M->e[j]; E->len = kfn_guv(S); E->xf = (int)kfn_g8(S);
        if (E->len > n) return -1;
        switch (E->xf) {
            case KFN_XRAW: case KFN_XCFF: case KFN_XHEAD: break;
            case KFN_XGLYF: E->a = (uint32_t)kfn_guv(S); E->b = kfn_g8(S); E->c = (uint32_t)kfn_guv(S); E->d = kfn_g8(S);
                if (E->a >= M->next || E->b > 1 || E->c > 0xFFFF || (E->d != 1 && E->d != 2 && E->d != 4)) return -1; break;
            case KFN_XLOCA: E->a = (uint32_t)kfn_guv(S); if (E->a >= M->next) return -1; break;
            case KFN_XHMTX: E->a = (uint32_t)kfn_guv(S); E->b = (uint32_t)kfn_guv(S); E->c = (uint32_t)kfn_guv(S);
                if (E->a > M->next || E->b > 0xFFFF || E->c > 0xFFFF) return -1; break;
            default: return -1;
        }
        if (S->err) return -1;
    }
    for (uint32_t j = 0; j < M->next; j++) {                    /* glyf and loca must name each other */
        kfn_ext *E = &M->e[j];
        if (E->xf == KFN_XGLYF && (M->e[E->a].xf != KFN_XLOCA || M->e[E->a].a != j)) return -1;
        if (E->xf == KFN_XLOCA && (M->e[E->a].xf != KFN_XGLYF || M->e[E->a].a != j)) return -1;
        if (E->xf == KFN_XHEAD && (M->kind != KFN_SFNT || E->len < 12)) return -1;
    }
    if (M->kind == KFN_BARECFF) {
        if (M->next != 1) return -1;
        M->nitems = 0; M->tail = 0; M->e[0].pos = 0;
        return M->e[0].len == n ? 0 : -1;
    }
    if (M->kind == KFN_TTC) {
        const uint8_t *v = kfn_get(S, 4); if (!v) return -1; M->ttc_ver = kfn_be32(v);
        uint64_t nf = kfn_guv(S); if (!nf || nf > KFN_MAXFONTS || nf * 12 > n || nf > (S->n - S->i) / 5) return -1; M->nfonts = (uint32_t)nf;
        if (M->ttc_ver >= 0x00020000u) { const uint8_t *d = kfn_get(S, 12); if (!d) return -1; memcpy(M->dsig, d, 12); }
    } else M->nfonts = 1;
    if (kfn_model_take(&used, budget, M->nfonts, sizeof *M->f + 1)) return -1;   /* + seen, below */
    M->f = calloc(M->nfonts, sizeof *M->f); if (!M->f) return -1;
    for (uint32_t k = 0; k < M->nfonts; k++) {
        kfn_font *F = &M->f[k]; const uint8_t *v = kfn_get(S, 4); if (!v) return -1; F->ver = kfn_be32(v);
        uint64_t nt = kfn_guv(S); if (S->err || nt > 0xFFFF || 12 + 16 * nt > n || nt > (S->n - S->i) / 5) return -1; F->ntab = (uint32_t)nt;
        if (kfn_model_take(&used, budget, nt ? nt : 1, sizeof *F->rec)) return -1;
        F->rec = calloc(nt ? nt : 1, sizeof *F->rec); if (!F->rec) return -1;
        for (uint32_t t = 0; t < F->ntab; t++) {
            const uint8_t *tg = kfn_get(S, 4); uint64_t x = kfn_guv(S);
            if (!tg || x >= M->next) return -1;
            F->rec[t].tag = kfn_be32(tg); F->rec[t].ext = (uint32_t)x;
        }
    }
    uint32_t nz = 0; for (uint32_t j = 0; j < M->next; j++) nz += M->e[j].len != 0;
    uint64_t ni = kfn_guv(S); if (S->err || ni != (uint64_t)nz + M->nfonts + (M->kind == KFN_TTC) || ni > (S->n - S->i) / 2) return -1;
    if (kfn_model_take(&used, budget, ni, sizeof *M->item + sizeof *M->gap + sizeof *M->gpos)) return -1;
    M->nitems = (uint32_t)ni; M->item = calloc(ni, sizeof *M->item); M->gap = calloc(ni, sizeof *M->gap); M->gpos = calloc(ni, sizeof *M->gpos);
    if (!M->item || !M->gap || !M->gpos) return -1;
    uint64_t pos = 0; uint32_t ext = 0, hdr = 0; uint8_t *seen = calloc(M->nfonts, 1); if (!seen) return -1;
    int bad = 0;
    for (uint32_t i = 0; i < M->nitems && !bad; i++) {
        uint64_t code = kfn_guv(S), gap = kfn_guv(S);
        if (S->err || gap > n) { bad = 1; break; }
        uint64_t g = gap ? gap - 1 : (4 - (pos & 3)) & 3;
        if (g > n - pos) { bad = 1; break; }
        M->gap[i] = gap; M->gpos[i] = pos; pos += g;
        uint64_t len;
        if (code == 0) {                                        /* the next extent that has bytes (empty ones sit at 0) */
            while (ext < M->next && !M->e[ext].len) ext++;
            if (ext >= M->next) { bad = 1; break; }
            M->e[ext].pos = pos; len = M->e[ext].len; M->item[i] = 0; ext++;
        }
        else if (code == 1) { if (M->kind != KFN_TTC || hdr++) { bad = 1; break; } M->hdrpos = pos; len = kfn_ttc_hdr_len(M); M->item[i] = 1; }
        else {
            uint64_t k = code - 2; if (k >= M->nfonts || seen[k]) { bad = 1; break; }
            seen[k] = 1; M->f[k].pos = pos; len = 12 + 16 * (uint64_t)M->f[k].ntab; M->item[i] = (uint32_t)code;
        }
        if (len > n - pos) { bad = 1; break; }
        pos += len;
    }
    free(seen);
    while (ext < M->next && !M->e[ext].len) ext++;
    if (bad || ext != M->next) return -1;
    M->tail = kfn_guv(S);
    if (S->err || M->tail != n - pos) return -1;
    return 0;
}

static int kfn_rebuild(kfn_dec *D, kfn_model *M, int patch) {
    uint8_t *o = D->out; const size_t n = D->n;
    if (kfn_read_model(&D->s[KFN_STRUCT], M, n, D->budget)) return -1;
    for (uint32_t i = 0; i < M->nitems; i++) {                  /* gaps before the items: predicted zero padding or stored */
        uint64_t p = M->gpos[i], g = M->gap[i] ? M->gap[i] - 1 : 0;
        if (!g) continue;
        const uint8_t *b = kfn_get(&D->s[KFN_GAP], (size_t)g); if (!b) return -1;
        memcpy(o + p, b, (size_t)g);
    }
    if (M->kind != KFN_BARECFF) {
        const uint8_t *t = kfn_get(&D->s[KFN_GAP], (size_t)M->tail); if (!t && M->tail) return -1;
        if (M->tail) memcpy(o + n - M->tail, t, (size_t)M->tail);
    }
    /* tables: raw, head, glyf (with loca), CFF; then hmtx (reads glyf) */
    for (uint32_t j = 0; j < M->next; j++) {
        kfn_ext *E = &M->e[j];
        if (E->xf == KFN_XRAW || E->xf == KFN_XHEAD) {
            const uint8_t *b = kfn_get(&D->s[KFN_TAB], (size_t)E->len); if (!b && E->len) return -1;
            if (E->len) memcpy(o + E->pos, b, (size_t)E->len);
        } else if (E->xf == KFN_XGLYF) { if (kfn_dec_glyf(D, M, j)) return -1; }
        else if (E->xf == KFN_XCFF) { if (kfn_dec_cff(D, o + E->pos, E->len)) return -1; }
    }
    for (uint32_t j = 0; j < M->next; j++) if (M->e[j].xf == KFN_XHMTX && kfn_dec_hmtx(D, M, j)) return -1;
    if (M->kind != KFN_BARECFF) {
        for (uint32_t k = 0; k < M->nfonts; k++) {               /* table directories */
            kfn_font *F = &M->f[k]; uint8_t *d = o + F->pos; uint32_t es = 0;
            while (es < 15 && (2u << es) <= F->ntab) es++;
            uint32_t sr = F->ntab ? 16u << es : 0;
            kfn_wbe32(d, F->ver); kfn_wbe16(d + 4, F->ntab); kfn_wbe16(d + 6, sr); kfn_wbe16(d + 8, es); kfn_wbe16(d + 10, (F->ntab * 16 - sr) & 0xFFFF);
            for (uint32_t t = 0; t < F->ntab; t++) {
                const kfn_ext *E = &M->e[F->rec[t].ext]; uint8_t *r = d + 12 + 16 * (size_t)t;
                uint32_t s = kfn_sum(o + E->pos, (size_t)E->len);
                if (F->rec[t].tag == KFN_TAG('h', 'e', 'a', 'd') && E->len >= 12) s -= kfn_be32(o + E->pos + 8);
                kfn_wbe32(r, F->rec[t].tag); kfn_wbe32(r + 4, s); kfn_wbe32(r + 8, (uint32_t)E->pos); kfn_wbe32(r + 12, (uint32_t)E->len);
            }
        }
        if (M->kind == KFN_TTC) {
            uint8_t *h = o + M->hdrpos;
            memcpy(h, "ttcf", 4); kfn_wbe32(h + 4, M->ttc_ver); kfn_wbe32(h + 8, M->nfonts);
            for (uint32_t k = 0; k < M->nfonts; k++) kfn_wbe32(h + 12 + 4 * (size_t)k, (uint32_t)M->f[k].pos);
            if (M->ttc_ver >= 0x00020000u) memcpy(h + 12 + 4 * (size_t)M->nfonts, M->dsig, 12);
        } else for (uint32_t j = 0; j < M->next; j++) if (M->e[j].xf == KFN_XHEAD) kfn_wbe32(o + M->e[j].pos + 8, 0xB1B0AFBAu - kfn_sum(o, n));
    }
    for (int k = 0; k < KFN_NS; k++) if (D->s[k].err) return -1;
    if (patch) {                                                /* the stored differences */
        kfn_rd *P = &D->s[KFN_PATCH]; uint64_t np = kfn_guv(P), at = 0;
        for (uint64_t q = 0; q < np && !P->err; q++) {
            at += kfn_guv(P); uint64_t l = kfn_guv(P);
            if (P->err || at > n || l > n - at) return -1;
            const uint8_t *b = kfn_get(P, (size_t)l); if (!b && l) return -1;
            if (l) memcpy(o + at, b, (size_t)l);
            at += l;
        }
        if (P->err) return -1;
    }
    return 0;
}

/* Rebuilds the n original bytes from a layout of tn bytes. Returns 0, or -1 when the layout is not valid or its model
 * would take more than budget bytes (0: no budget beyond the layout's own size; kfont_inv). */
static int kfont_inv_budget(const uint8_t *t, size_t tn, uint8_t *out, size_t n, uint64_t budget) {
    kfn_rd H = {t, tn, 0, 0};
    const uint8_t *m = kfn_get(&H, 4);
    if (!m || memcmp(m, "KFT1", 4) || kfn_guv(&H) != n || kfn_guv(&H) != KFN_NS) return -1;
    kfn_dec D; memset(&D, 0, sizeof D); D.out = out; D.n = n; D.budget = budget;
    uint64_t len[KFN_NS], tot = 0;
    for (int k = 0; k < KFN_NS; k++) { len[k] = kfn_guv(&H); if (H.err || len[k] > tn) return -1; tot += len[k]; }
    if (tot != tn - H.i) return -1;
    size_t at = H.i;
    for (int k = 0; k < KFN_NS; k++) { D.s[k].p = t + at; D.s[k].n = (size_t)len[k]; at += (size_t)len[k]; }
    if (n) memset(out, 0, n);
    kfn_model M; memset(&M, 0, sizeof M);
    int r = kfn_rebuild(&D, &M, 1);
    kfn_model_free(&M);
    return r;
}
static int kfont_inv(const uint8_t *t, size_t tn, uint8_t *out, size_t n) { return kfont_inv_budget(t, tn, out, n, 0); }

/* ================================================================== encoder */
typedef struct { kfn_buf s[KFN_NS]; } kfn_enc;
static void kfn_enc_free(kfn_enc *E) { for (int k = 0; k < KFN_NS; k++) free(E->s[k].p); }

typedef struct { size_t len; int ok; } kfn_gparse;
/* parsed length of one glyph (simple or composite), or 0 when it does not parse */
static size_t kfn_glyph_parse(const uint8_t *d, size_t len) {
    if (len < 10) return 0;
    int nc = (int16_t)kfn_be16(d); size_t p = 10;
    if (nc >= 0) {
        if (nc == 0x7FFF || (size_t)nc * 2 + 2 > len - p) return 0;
        uint32_t npts = nc ? kfn_be16(d + p + 2 * (size_t)(nc - 1)) + 1 : 0;
        p += 2 * (size_t)nc;
        size_t il = kfn_be16(d + p); p += 2; if (il > len - p) return 0; p += il;
        size_t fn, xn, yn; if (kfn_flag_scan(d + p, len - p, npts, &fn, &xn, &yn)) return 0;
        if (fn + xn + yn > len - p) return 0;
        return p + fn + xn + yn;
    }
    uint32_t fl;
    do {
        if (len - p < 4) return 0;
        fl = kfn_be16(d + p);
        size_t k = 4 + (fl & 1 ? 4 : 2) + (fl & 8 ? 2 : fl & 0x40 ? 4 : fl & 0x80 ? 8 : 0);
        if (k > len - p) return 0;
        p += k;
    } while (fl & 0x20);
    if (fl & 0x100) { if (len - p < 2) return 0; size_t il = kfn_be16(d + p); p += 2; if (il > len - p) return 0; p += il; }
    return p;
}
static int kfn_loca_ok(const uint8_t *lo, uint64_t ll, uint32_t fmt, uint32_t ng, uint64_t gl) {
    if (ll != (uint64_t)(ng + 1) * (fmt ? 4 : 2)) return 0;
    uint64_t prev = 0;
    for (uint32_t i = 0; i <= ng; i++) {
        uint64_t v = fmt ? kfn_be32(lo + 4 * (size_t)i) : 2 * (uint64_t)kfn_be16(lo + 2 * (size_t)i);
        if ((i == 0 && v != 0) || v < prev || v > gl) return 0;
        prev = v;
    }
    return 1;
}
static void kfn_enc_glyf(kfn_enc *E, const uint8_t *g, uint64_t gl, const uint8_t *lo, uint32_t fmt, uint32_t ng, uint32_t *align) {
    size_t *pl = malloc(((size_t)ng + 1) * sizeof *pl); uint64_t *off = malloc(((size_t)ng + 1) * sizeof *off);
    if (!pl || !off) { free(pl); free(off); E->s[KFN_GKIND].err = 1; return; }
    for (uint32_t i = 0; i <= ng; i++) off[i] = fmt ? kfn_be32(lo + 4 * (size_t)i) : 2 * (uint64_t)kfn_be16(lo + 2 * (size_t)i);
    size_t votes[3] = {0, 0, 0}; static const uint32_t al[3] = {1, 2, 4};
    for (uint32_t i = 0; i < ng; i++) {
        size_t L = (size_t)(off[i + 1] - off[i]); pl[i] = L ? kfn_glyph_parse(g + off[i], L) : 0;
        if (pl[i]) for (int k = 0; k < 3; k++) votes[k] += kfn_align_up(pl[i], al[k]) == L;
    }
    int bk = 0; for (int k = 1; k < 3; k++) if (votes[k] > votes[bk]) bk = k;
    if (!fmt && bk == 0) bk = 1;
    *align = al[bk];
    for (uint32_t i = 0; i < ng; i++) {
        const uint8_t *d = g + off[i]; size_t L = (size_t)(off[i + 1] - off[i]), P = pl[i];
        if (!L) { kfn_put8(&E->s[KFN_GKIND], 0); continue; }
        if (!P) { kfn_put8(&E->s[KFN_GKIND], 3); kfn_putuv(&E->s[KFN_GRAW], L); kfn_put(&E->s[KFN_GRAW], d, L); continue; }
        int nc = (int16_t)kfn_be16(d); unsigned kb = nc >= 0 ? 1 : 2;
        int padx = kfn_align_up(P, al[bk]) != L;
        for (size_t q = P; q < L && !padx; q++) padx = d[q] != 0;
        size_t p = 10;
        kfn_put16(&E->s[KFN_GNC], (uint32_t)nc & 0xFFFF);
        if (nc >= 0) {
            uint32_t e = 0xFFFF;
            for (int c = 0; c < nc; c++) { uint32_t v = kfn_be16(d + p); kfn_putuv(&E->s[KFN_GNPT], (v - e - 1) & 0xFFFF); e = v; p += 2; }
            uint32_t npts = nc ? e + 1 : 0;
            size_t il = kfn_be16(d + p); p += 2;
            kfn_putuv(&E->s[KFN_GILEN], il); kfn_put(&E->s[KFN_GINSTR], d + p, il); p += il;
            size_t fn, xn, yn; kfn_flag_scan(d + p, L - p, npts, &fn, &xn, &yn);
            kfn_put(&E->s[KFN_GFLAG], d + p, fn);
            uint8_t *xy = xn + yn ? malloc(xn + yn) : NULL;
            if (xn + yn && !xy) E->s[KFN_GXY].err = 1;
            else { kfn_xy(d + p, npts, xy, (uint8_t *)d + p + fn, (uint8_t *)d + p + fn + xn, 1); kfn_put(&E->s[KFN_GXY], xy, xn + yn); free(xy); }
            int32_t bb[4] = {0, 0, 0, 0}; int ex = 0;
            if (npts) kfn_pts_bbox(d + p, fn, d + p + fn, d + p + fn + xn, npts, bb);
            for (int k = 0; k < 4; k++) ex |= (uint32_t)(bb[k] & 0xFFFF) != kfn_be16(d + 2 + 2 * k);
            if (ex) { kb |= 4; kfn_put(&E->s[KFN_GBBOX], d + 2, 8); }
        } else {
            kfn_put(&E->s[KFN_GBBOX], d + 2, 8);
            uint32_t fl;
            do {
                fl = kfn_be16(d + p);
                size_t k = 4 + (fl & 1 ? 4 : 2) + (fl & 8 ? 2 : fl & 0x40 ? 4 : fl & 0x80 ? 8 : 0);
                kfn_put(&E->s[KFN_GCOMP], d + p, k); p += k;
            } while (fl & 0x20);
            if (fl & 0x100) { size_t il = kfn_be16(d + p); p += 2; kfn_putuv(&E->s[KFN_GILEN], il); kfn_put(&E->s[KFN_GINSTR], d + p, il); }
        }
        if (padx) { kb |= 8; kfn_putuv(&E->s[KFN_GPAD], L - P); kfn_put(&E->s[KFN_GPAD], d + P, L - P); }
        kfn_put8(&E->s[KFN_GKIND], kb);
    }
    kfn_putuv(&E->s[KFN_GRAW], gl - off[ng]); kfn_put(&E->s[KFN_GRAW], g + off[ng], (size_t)(gl - off[ng]));
    free(pl); free(off);
}
static void kfn_enc_hmtx(kfn_enc *E, const uint8_t *h, uint32_t nh, uint32_t ng, const uint8_t *g, uint64_t gl, const uint8_t *lo, uint32_t fmt) {
    for (uint32_t i = 0; i < nh; i++) kfn_put(&E->s[KFN_HADV], h + 4 * (size_t)i, 2);
#define KFN_LSB(i) kfn_be16(h + ((i) < nh ? 4 * (size_t)(i) + 2 : 4 * (size_t)nh + 2 * (size_t)((i) - nh)))
    uint32_t ne = 0;
    if (g) for (uint32_t i = 0; i < ng; i++) ne += KFN_LSB(i) != ((uint32_t)kfn_xmin(g, gl, lo, fmt, i) & 0xFFFF);
    if (!g || (uint64_t)ne * 3 >= (uint64_t)ng * 2) {          /* all stored */
        kfn_put8(&E->s[KFN_HLSB], 1);
        for (uint32_t i = 0; i < ng; i++) kfn_put16(&E->s[KFN_HLSB], KFN_LSB(i));
        return;
    }
    kfn_put8(&E->s[KFN_HLSB], 0); kfn_putuv(&E->s[KFN_HLSB], ne);
    uint32_t at = 0;
    for (uint32_t i = 0; i < ng; i++) {
        uint32_t v = KFN_LSB(i);
        if (v != ((uint32_t)kfn_xmin(g, gl, lo, fmt, i) & 0xFFFF)) { kfn_putuv(&E->s[KFN_HLSB], i - at); kfn_put16(&E->s[KFN_HLSB], v); at = i + 1; }
    }
#undef KFN_LSB
}

/* ------------------------------------------------------------------ CFF (encoder side) */
typedef struct { uint64_t off, end, data; uint32_t cnt, os; } kfn_idx;   /* an INDEX: [off, end), element data base */
static int kfn_cff_index(const uint8_t *c, uint64_t L, uint64_t off, kfn_idx *X) {
    if (off + 2 > L) return -1;
    X->off = off; X->cnt = kfn_be16(c + off);
    if (!X->cnt) { X->end = off + 2; X->os = 0; X->data = off + 2; return 0; }
    if (off + 3 > L) return -1;
    X->os = c[off + 2]; if (X->os < 1 || X->os > 4) return -1;
    uint64_t ob = off + 3; if ((uint64_t)(X->cnt + 1) * X->os > L - ob) return -1;
    X->data = ob + (uint64_t)(X->cnt + 1) * X->os - 1;
    uint64_t prev = 0;
    for (uint32_t i = 0; i <= X->cnt; i++) {
        uint64_t v = 0; for (uint32_t b = 0; b < X->os; b++) v = v << 8 | c[ob + (uint64_t)i * X->os + b];
        if ((i == 0 && v != 1) || v < prev || X->data + v > L) return -1;
        prev = v;
    }
    X->end = X->data + prev;
    return 0;
}
static uint64_t kfn_idx_at(const uint8_t *c, const kfn_idx *X, uint32_t i) {
    uint64_t v = 0, ob = X->off + 3; for (uint32_t b = 0; b < X->os; b++) v = v << 8 | c[ob + (uint64_t)i * X->os + b];
    return X->data + v;
}
/* DICT: the operands of operator op (12 xx as 0x0c00 | xx); returns the count found, values in v */
static int kfn_dict_get(const uint8_t *d, size_t n, uint32_t op, double *v, int maxv) {
    double st[48]; int sp = 0; size_t i = 0;
    while (i < n) {
        uint8_t b = d[i];
        if (b <= 21) {
            uint32_t o = b; i++;
            if (b == 12) { if (i >= n) return -1; o = 0x0c00 | d[i++]; }
            if (o == op) { int k = sp < maxv ? sp : maxv; for (int q = 0; q < k; q++) v[q] = st[q]; return sp; }
            sp = 0; continue;
        }
        double x;
        if (b == 28) { if (i + 3 > n) return -1; x = (int16_t)kfn_be16(d + i + 1); i += 3; }
        else if (b == 29) { if (i + 5 > n) return -1; x = (int32_t)kfn_be32(d + i + 1); i += 5; }
        else if (b == 30) { i++; for (;;) { if (i >= n) return -1; uint8_t q = d[i++]; if ((q & 15) == 15 || (q >> 4) == 15) break; } x = 0; }
        else if (b >= 32 && b <= 246) { x = b - 139; i++; }
        else if (b >= 247 && b <= 250) { if (i + 2 > n) return -1; x = (b - 247) * 256 + d[i + 1] + 108; i += 2; }
        else if (b >= 251 && b <= 254) { if (i + 2 > n) return -1; x = -(b - 251) * 256 - d[i + 1] - 108; i += 2; }
        else return -1;
        if (sp < 48) st[sp++] = x; else return -1;
    }
    return 0;
}
/* hint-mask byte counts, found by running the charstrings: (index offset, element, byte offset) -> length */
typedef struct { uint64_t *key; uint8_t *val; size_t cap, n; } kfn_map;
static int kfn_map_put(kfn_map *H, uint64_t k, uint8_t v) {
    if (2 * (H->n + 1) > H->cap) {
        size_t nc = H->cap ? 2 * H->cap : 1024; uint64_t *nk = calloc(nc, sizeof *nk); uint8_t *nv = calloc(nc, 1);
        if (!nk || !nv) { free(nk); free(nv); return -1; }
        for (size_t i = 0; i < H->cap; i++) if (H->key[i]) {
            size_t j = (size_t)((H->key[i] * 0x9E3779B97F4A7C15ull) >> 20) & (nc - 1);
            while (nk[j]) j = (j + 1) & (nc - 1);
            nk[j] = H->key[i]; nv[j] = H->val[i];
        }
        free(H->key); free(H->val); H->key = nk; H->val = nv; H->cap = nc;
    }
    k++;   /* 0 marks an empty slot */
    size_t j = (size_t)((k * 0x9E3779B97F4A7C15ull) >> 20) & (H->cap - 1);
    while (H->key[j] && H->key[j] != k) j = (j + 1) & (H->cap - 1);
    if (H->key[j]) return H->val[j] == v ? 0 : -1;
    H->key[j] = k; H->val[j] = v; H->n++; return 0;
}
static int kfn_map_get(const kfn_map *H, uint64_t k) {
    if (!H->cap) return -1;
    k++;
    size_t j = (size_t)((k * 0x9E3779B97F4A7C15ull) >> 20) & (H->cap - 1);
    while (H->key[j]) { if (H->key[j] == k) return H->val[j]; j = (j + 1) & (H->cap - 1); }
    return -1;
}
static uint64_t kfn_mkey(uint64_t idxoff, uint32_t el, uint64_t pos) { return idxoff << 40 ^ (uint64_t)el << 20 ^ pos; }
typedef struct { const uint8_t *c; uint64_t L; kfn_idx cs, gs; kfn_idx *ls; uint32_t nls; const uint8_t *fdsel; uint32_t fdsel_fmt; uint64_t fdsel_len;
                 kfn_map *H; uint32_t nstems; double st[64]; int sp, unk, done, bad; } kfn_run;
static int kfn_bias(uint32_t n) { return n < 1240 ? 107 : n < 33900 ? 1131 : 32768; }
static void kfn_exec(kfn_run *R, const kfn_idx *X, uint32_t el, const kfn_idx *loc, int depth) {
    if (depth > 10 || el >= X->cnt) { R->bad = 1; return; }
    const uint8_t *c = R->c; uint64_t a = kfn_idx_at(c, X, el), b = kfn_idx_at(c, X, el + 1), i = a;
    while (i < b && !R->done && !R->bad) {
        uint8_t b0 = c[i];
        if (b0 >= 32 || b0 == 28) {
            double x; size_t tl = b0 <= 246 && b0 != 28 ? 1 : b0 <= 254 && b0 != 28 ? 2 : b0 == 28 ? 3 : 5;
            if (tl > b - i) { R->bad = 1; return; }
            if (b0 == 28) x = (int16_t)kfn_be16(c + i + 1);
            else if (b0 <= 246) x = b0 - 139;
            else if (b0 <= 250) x = (b0 - 247) * 256 + c[i + 1] + 108;
            else if (b0 <= 254) x = -(b0 - 251) * 256 - c[i + 1] - 108;
            else x = (int32_t)kfn_be32(c + i + 1) / 65536.0;
            if (R->sp >= 64) { R->bad = 1; return; }
            R->st[R->sp++] = x; i += tl; continue;
        }
        i++;
        switch (b0) {
            case 1: case 3: case 18: case 23:
                if (R->unk) { R->bad = 1; return; }
                R->nstems += (uint32_t)R->sp / 2; R->sp = 0; break;
            case 19: case 20: {
                if (R->unk) { R->bad = 1; return; }
                R->nstems += (uint32_t)R->sp / 2; R->sp = 0;
                uint32_t ml = (R->nstems + 7) / 8;
                if (ml > 255 || ml > b - i || i - a - 1 >= (1u << 20) || X->off >= ((uint64_t)1 << 24) || kfn_map_put(R->H, kfn_mkey(X->off, el, i - 1 - a), (uint8_t)ml)) { R->bad = 1; return; }
                i += ml; break;
            }
            case 10: case 29: {
                const kfn_idx *S = b0 == 10 ? loc : &R->gs;
                if (!S || !S->cnt || !R->sp || R->unk) { R->bad = 1; return; }
                double v = R->st[--R->sp]; int k = (int)v + kfn_bias(S->cnt);
                if (v != (int)v || k < 0 || (uint32_t)k >= S->cnt) { R->bad = 1; return; }
                kfn_exec(R, S, (uint32_t)k, loc, depth + 1);
                break;
            }
            case 11: return;
            case 14: R->done = 1; return;
            case 12:                                            /* flex and dotsection clear the stack; arithmetic leaves values
                                                                 * this runner does not track */
                if (i >= b) { R->bad = 1; return; }
                if (c[i] >= 3 && c[i] <= 30) R->unk = 1; else { R->sp = 0; R->unk = 0; }
                i++; break;
            default: R->sp = 0; R->unk = 0; break;
        }
    }
}
static uint32_t kfn_fd_of(const kfn_run *R, uint32_t g) {
    if (!R->fdsel) return 0;
    if (R->fdsel_fmt == 0) return g < R->fdsel_len - 1 ? R->fdsel[1 + g] : 0xFFFFFFFF;
    uint32_t nr = kfn_be16(R->fdsel + 1);
    for (uint32_t r = 0; r < nr; r++) {
        const uint8_t *p = R->fdsel + 3 + 3 * (size_t)r;
        uint32_t f = kfn_be16(p), e = kfn_be16(p + 3);
        if (g >= f && g < e) return p[2];
    }
    return 0xFFFFFFFF;
}
/* tokens of one INDEX element into the CFF streams; 0, or -1 (streams unchanged) when it cannot be split */
static int kfn_enc_cs(kfn_enc *E, const kfn_map *H, const uint8_t *c, const kfn_idx *X, uint32_t el) {
    uint64_t a = kfn_idx_at(c, X, el), b = kfn_idx_at(c, X, el + 1), i = a;
    size_t mark[KFN_NS]; for (int k = KFN_CKIND; k <= KFN_CRAW; k++) mark[k] = E->s[k].n;
    kfn_put8(&E->s[KFN_CKIND], 0);
    uint64_t na = 0;
    while (i < b) {
        uint8_t b0 = c[i];
        if (b0 >= 32 || b0 == 28) {
            size_t tl = b0 <= 246 && b0 != 28 ? 1 : b0 <= 254 && b0 != 28 ? 2 : b0 == 28 ? 3 : 5;
            if (tl > b - i) goto raw;
            kfn_put(&E->s[KFN_CARGS], c + i, tl); i += tl; na++; continue;
        }
        if (na >= 255) { kfn_put8(&E->s[KFN_COPS], 255); kfn_putuv(&E->s[KFN_COPS], na - 255); } else kfn_put8(&E->s[KFN_COPS], (unsigned)na);
        na = 0; kfn_put8(&E->s[KFN_COPS], b0); i++;
        if (b0 == 12) { if (i >= b) goto raw; kfn_put8(&E->s[KFN_COPS], c[i]); i++; }
        else if (b0 == 19 || b0 == 20) {
            int ml = X->off < ((uint64_t)1 << 24) && i - 1 - a < (1u << 20) ? kfn_map_get(H, kfn_mkey(X->off, el, i - 1 - a)) : -1;
            if (ml < 0 || (uint64_t)ml > b - i) goto raw;
            kfn_put8(&E->s[KFN_CMASK], (unsigned)ml); kfn_put(&E->s[KFN_CMASK], c + i, (size_t)ml); i += (uint64_t)ml;
        }
    }
    if (na >= 255) { kfn_put8(&E->s[KFN_COPS], 255); kfn_putuv(&E->s[KFN_COPS], na - 255); } else kfn_put8(&E->s[KFN_COPS], (unsigned)na);
    kfn_put8(&E->s[KFN_COPS], 28);
    return 0;
raw:
    for (int k = KFN_CKIND; k <= KFN_CRAW; k++) E->s[k].n = mark[k];
    kfn_put8(&E->s[KFN_CKIND], 1); kfn_putuv(&E->s[KFN_CRAW], b - a); kfn_put(&E->s[KFN_CRAW], c + a, (size_t)(b - a));
    return 0;
}
/* a CFF program: 0 when written to the CFF streams, -1 when it does not parse (nothing written) */
static int kfn_enc_cff(kfn_enc *E, const uint8_t *c, uint64_t L) {
    if (L < 4 || c[0] != 1 || c[2] < 4 || L > 0xFFFFFFFFu) return -1;
    kfn_idx nm, td, sx, gs, cs; kfn_run R; memset(&R, 0, sizeof R); R.c = c; R.L = L;
    if (kfn_cff_index(c, L, c[2], &nm) || kfn_cff_index(c, L, nm.end, &td) || kfn_cff_index(c, L, td.end, &sx) || kfn_cff_index(c, L, sx.end, &gs)) return -1;
    if (td.cnt != 1) return -1;
    const uint8_t *top = c + kfn_idx_at(c, &td, 0); size_t tn = (size_t)(kfn_idx_at(c, &td, 1) - kfn_idx_at(c, &td, 0));
    double v[4];
    if (kfn_dict_get(top, tn, 0x0c06, v, 1) > 0 && v[0] != 2) return -1;   /* CharstringType */
    if (kfn_dict_get(top, tn, 17, v, 1) < 1 || v[0] < 0 || v[0] >= (double)L || kfn_cff_index(c, L, (uint64_t)v[0], &cs) || !cs.cnt) return -1;
    R.cs = cs; R.gs = gs;
    kfn_idx locs[256]; uint32_t nloc = 0; kfn_idx *fdloc[256]; uint32_t nfd = 0;
    int cid = kfn_dict_get(top, tn, 0x0c1e, v, 1) > 0;
    if (cid) {
        kfn_idx fa; double f[2];
        if (kfn_dict_get(top, tn, 0x0c24, f, 1) < 1 || f[0] < 0 || f[0] >= (double)L || kfn_cff_index(c, L, (uint64_t)f[0], &fa) || fa.cnt > 256) return -1;
        if (kfn_dict_get(top, tn, 0x0c25, f, 1) < 1 || f[0] < 0 || f[0] >= (double)L) return -1;
        uint64_t so = (uint64_t)f[0]; if (so >= L) return -1;
        R.fdsel = c + so; R.fdsel_fmt = c[so]; R.fdsel_len = L - so;
        if (R.fdsel_fmt == 0) { if (R.fdsel_len < 1 + (uint64_t)cs.cnt) return -1; }
        else if (R.fdsel_fmt == 3) { if (R.fdsel_len < 5 || R.fdsel_len < 5 + 3 * (uint64_t)kfn_be16(R.fdsel + 1)) return -1; }
        else return -1;
        nfd = fa.cnt;
        for (uint32_t k = 0; k < fa.cnt; k++) {
            const uint8_t *fd = c + kfn_idx_at(c, &fa, k); size_t fn = (size_t)(kfn_idx_at(c, &fa, k + 1) - kfn_idx_at(c, &fa, k));
            double p[2]; fdloc[k] = NULL;
            if (kfn_dict_get(fd, fn, 18, p, 2) != 2 || p[0] < 0 || p[1] < 0 || p[1] + p[0] > (double)L) continue;
            double s[1]; const uint8_t *pd = c + (uint64_t)p[1];
            if (kfn_dict_get(pd, (size_t)p[0], 19, s, 1) < 1 || s[0] < 0 || p[1] + s[0] >= (double)L) continue;
            uint64_t lo = (uint64_t)p[1] + (uint64_t)s[0]; uint32_t q = 0;
            while (q < nloc && locs[q].off != lo) q++;
            if (q == nloc) { if (kfn_cff_index(c, L, lo, &locs[nloc]) || !locs[nloc].cnt) continue; nloc++; }
            fdloc[k] = &locs[q];
        }
    } else {
        double p[2];
        if (kfn_dict_get(top, tn, 18, p, 2) == 2 && p[0] >= 0 && p[1] >= 0 && p[1] + p[0] <= (double)L) {
            double s[1]; const uint8_t *pd = c + (uint64_t)p[1];
            if (kfn_dict_get(pd, (size_t)p[0], 19, s, 1) >= 1 && s[0] >= 0 && p[1] + s[0] < (double)L
                && !kfn_cff_index(c, L, (uint64_t)p[1] + (uint64_t)s[0], &locs[0]) && locs[0].cnt) nloc = 1;
        }
        nfd = 1; fdloc[0] = nloc ? &locs[0] : NULL;
    }
    kfn_map H; memset(&H, 0, sizeof H); R.H = &H;
    for (uint32_t g = 0; g < cs.cnt; g++) {                     /* run every glyph for the hint-mask lengths */
        uint32_t fd = kfn_fd_of(&R, g);
        R.nstems = 0; R.sp = 0; R.unk = 0; R.done = 0; R.bad = 0;
        kfn_exec(&R, &cs, g, fd < nfd ? fdloc[fd] : NULL, 0);
    }
    /* the INDEXes to split, in offset order; they must not overlap */
    kfn_idx reg[258]; uint32_t nr = 0;
    reg[nr++] = cs; if (gs.cnt) reg[nr++] = gs;
    for (uint32_t q = 0; q < nloc; q++) reg[nr++] = locs[q];
    for (uint32_t x = 1; x < nr; x++) for (uint32_t y = x; y > 0 && reg[y].off < reg[y - 1].off; y--) { kfn_idx t = reg[y]; reg[y] = reg[y - 1]; reg[y - 1] = t; }
    uint32_t w = 0;
    for (uint32_t x = 0; x < nr; x++) { if (w && reg[x].off < reg[w - 1].end) continue; reg[w++] = reg[x]; }
    nr = w;
    kfn_putuv(&E->s[KFN_CSTR], nr); uint64_t pos = 0;
    for (uint32_t x = 0; x < nr; x++) {
        kfn_putuv(&E->s[KFN_CSTR], reg[x].off - pos); kfn_put(&E->s[KFN_CRAW], c + pos, (size_t)(reg[x].off - pos));
        kfn_putuv(&E->s[KFN_CSTR], reg[x].cnt); kfn_put8(&E->s[KFN_CSTR], reg[x].os);
        for (uint32_t el = 0; el < reg[x].cnt; el++) kfn_enc_cs(E, &H, c, &reg[x], el);
        pos = reg[x].end;
    }
    kfn_putuv(&E->s[KFN_CSTR], L - pos); kfn_put(&E->s[KFN_CRAW], c + pos, (size_t)(L - pos));
    free(H.key); free(H.val);
    return 0;
}

/* ------------------------------------------------------------------ container parse (encoder) */
typedef struct { uint64_t off, len; } kfn_span;
static int kfn_span_cmp(const void *a, const void *b) {
    const kfn_span *x = a, *y = b;
    return x->off < y->off ? -1 : x->off > y->off ? 1 : x->len < y->len ? -1 : x->len > y->len;
}
static int kfn_is_sfnt(uint32_t v) { return v == 0x00010000u || v == KFN_TAG('O', 'T', 'T', 'O') || v == KFN_TAG('t', 'r', 'u', 'e'); }
static int kfn_is_cff(const uint8_t *s, size_t n) { return n >= 8 && s[0] == 1 && s[1] == 0 && s[2] >= 4 && s[3] >= 1 && s[3] <= 4; }

/* the model of a font file; 0, or -1 when it is not one this transform can describe */
static int kfn_parse(const uint8_t *s, size_t n, kfn_model *M) {
    memset(M, 0, sizeof *M);
    if (n < 12 || n > 0xFFFFFFFFu) return -1;
    uint32_t v = kfn_be32(s); uint64_t *fo = NULL;
    if (v == KFN_TAG('t', 't', 'c', 'f')) {
        M->kind = KFN_TTC; M->ttc_ver = kfn_be32(s + 4); M->nfonts = kfn_be32(s + 8);
        if (!M->nfonts || M->nfonts > KFN_MAXFONTS || kfn_ttc_hdr_len(M) > n) return -1;
        if (M->ttc_ver >= 0x00020000u) memcpy(M->dsig, s + 12 + 4 * (size_t)M->nfonts, 12);
    } else if (kfn_is_sfnt(v)) { M->kind = KFN_SFNT; M->nfonts = 1; }
    else if (kfn_is_cff(s, n)) {
        M->kind = KFN_BARECFF; M->next = 1; M->nitems = 1;
        M->e = calloc(1, sizeof *M->e); M->item = calloc(1, sizeof *M->item); M->gap = calloc(1, sizeof *M->gap);
        if (!M->e || !M->item || !M->gap) return -1;
        M->e[0].len = n; M->e[0].xf = KFN_XCFF; return 0;
    } else return -1;
    M->f = calloc(M->nfonts, sizeof *M->f); fo = malloc(M->nfonts * sizeof *fo);
    if (!M->f || !fo) { free(fo); return -1; }
    size_t nsp = 0, csp = 64; kfn_span *sp = malloc(csp * sizeof *sp); if (!sp) { free(fo); return -1; }
    int r = -1;
    for (uint32_t k = 0; k < M->nfonts; k++) {
        uint64_t o = M->kind == KFN_TTC ? kfn_be32(s + 12 + 4 * (size_t)k) : 0;
        if (o + 12 > n) goto out;
        kfn_font *F = &M->f[k]; F->ver = kfn_be32(s + o); F->ntab = kfn_be16(s + o + 4); F->pos = o; fo[k] = o;
        if (o + 12 + 16 * (uint64_t)F->ntab > n) goto out;
        F->rec = calloc(F->ntab ? F->ntab : 1, sizeof *F->rec); if (!F->rec) goto out;
        for (uint32_t t = 0; t < F->ntab; t++) {
            const uint8_t *q = s + o + 12 + 16 * (size_t)t;
            uint64_t to = kfn_be32(q + 8), tl = kfn_be32(q + 12);
            if (to > n || tl > n - to) goto out;
            F->rec[t].tag = kfn_be32(q);
            if (nsp == csp) { kfn_span *g = realloc(sp, 2 * csp * sizeof *sp); if (!g) goto out; sp = g; csp *= 2; }
            sp[nsp++] = (kfn_span){to, tl};
        }
    }
    qsort(sp, nsp, sizeof *sp, kfn_span_cmp);
    size_t u = 0; for (size_t i = 0; i < nsp; i++) if (!u || sp[i].off != sp[u - 1].off || sp[i].len != sp[u - 1].len) sp[u++] = sp[i];
    if (!u || u > KFN_MAXEXT) goto out;
    M->next = (uint32_t)u; M->e = calloc(u, sizeof *M->e); if (!M->e) goto out;
    for (size_t i = 0; i < u; i++) { M->e[i].off = sp[i].off; M->e[i].len = sp[i].len; M->e[i].xf = KFN_XRAW; }
    for (uint32_t k = 0; k < M->nfonts; k++) {                  /* records -> extent ids */
        const kfn_font *F = &M->f[k]; const uint8_t *d = s + fo[k];
        for (uint32_t t = 0; t < F->ntab; t++) {
            kfn_span key = {kfn_be32(d + 12 + 16 * (size_t)t + 8), kfn_be32(d + 12 + 16 * (size_t)t + 12)};
            kfn_span *hit = bsearch(&key, sp, u, sizeof *sp, kfn_span_cmp); if (!hit) goto out;
            M->f[k].rec[t].ext = (uint32_t)(hit - sp);
        }
    }
    /* items in file order: the TTC header, the directories and the extents must not overlap */
    uint32_t nz = 0; for (uint32_t j = 0; j < M->next; j++) nz += M->e[j].len != 0;
    M->nitems = nz + M->nfonts + (M->kind == KFN_TTC);
    M->item = calloc(M->nitems, sizeof *M->item); M->gap = calloc(M->nitems, sizeof *M->gap); M->gpos = calloc(M->nitems, sizeof *M->gpos);
    kfn_span *it = malloc(M->nitems * sizeof *it); uint32_t *code = malloc(M->nitems * sizeof *code);
    if (!M->item || !M->gap || !M->gpos || !it || !code) { free(it); free(code); goto out; }
    uint32_t ni = 0;
    if (M->kind == KFN_TTC) { it[ni] = (kfn_span){0, kfn_ttc_hdr_len(M)}; code[ni++] = 1; }
    for (uint32_t k = 0; k < M->nfonts; k++) { it[ni] = (kfn_span){fo[k], 12 + 16 * (uint64_t)M->f[k].ntab}; code[ni++] = 2 + k; }
    for (uint32_t j = 0; j < M->next; j++) if (M->e[j].len) { it[ni] = (kfn_span){M->e[j].off, M->e[j].len}; code[ni++] = 0; }
    for (uint32_t x = 1; x < ni; x++)                           /* stable insertion sort by offset (headers first at a tie) */
        for (uint32_t y = x; y > 0 && (it[y].off < it[y - 1].off); y--) { kfn_span t = it[y]; it[y] = it[y - 1]; it[y - 1] = t; uint32_t c2 = code[y]; code[y] = code[y - 1]; code[y - 1] = c2; }
    uint64_t pos = 0; int bad = 0;
    for (uint32_t i = 0; i < ni && !bad; i++) {
        if (it[i].off < pos) { bad = 1; break; }
        uint64_t g = it[i].off - pos, pg = (4 - (pos & 3)) & 3; int pred = g == pg;
        for (uint64_t q = 0; q < g && pred; q++) pred = s[pos + q] == 0;
        M->gap[i] = pred ? 0 : g + 1; M->gpos[i] = pos; M->item[i] = code[i];
        pos = it[i].off + it[i].len;
    }
    free(it); free(code);
    if (bad) goto out;
    M->tail = n - pos;
    r = 0;
out:
    free(sp); free(fo);
    return r;
}
static int kfn_find(const kfn_model *M, const kfn_font *F, uint32_t tag) {
    for (uint32_t t = 0; t < F->ntab; t++) if (F->rec[t].tag == tag) return (int)F->rec[t].ext;
    (void)M; return -1;
}
/* which extents take which transform */
static void kfn_assign(const uint8_t *s, kfn_model *M, int use) {
    for (uint32_t k = 0; k < M->nfonts && M->kind != KFN_BARECFF; k++) {
        const kfn_font *F = &M->f[k];
        int g = kfn_find(M, F, KFN_TAG('g', 'l', 'y', 'f')), l = kfn_find(M, F, KFN_TAG('l', 'o', 'c', 'a')), h = kfn_find(M, F, KFN_TAG('h', 'e', 'a', 'd'));
        int mx = kfn_find(M, F, KFN_TAG('m', 'a', 'x', 'p')), hh = kfn_find(M, F, KFN_TAG('h', 'h', 'e', 'a')), hm = kfn_find(M, F, KFN_TAG('h', 'm', 't', 'x'));
        int cf = kfn_find(M, F, KFN_TAG('C', 'F', 'F', ' '));
        uint32_t ng = mx >= 0 && M->e[mx].len >= 6 ? kfn_be16(s + M->e[mx].off + 4) : 0;
        if ((use & 1) && g >= 0 && l >= 0 && g != l && h >= 0 && M->e[h].len >= 54 && mx >= 0 && ng && M->e[g].xf == KFN_XRAW && M->e[l].xf == KFN_XRAW) {
            uint32_t fmt = kfn_be16(s + M->e[h].off + 50);
            if (fmt <= 1 && kfn_loca_ok(s + M->e[l].off, M->e[l].len, fmt, ng, M->e[g].len)) {
                kfn_ext *G = &M->e[g]; G->xf = KFN_XGLYF; G->a = (uint32_t)l; G->b = fmt; G->c = ng; G->d = 0;
                M->e[l].xf = KFN_XLOCA; M->e[l].a = (uint32_t)g;
            }
        }
        if ((use & 2) && hm >= 0 && hh >= 0 && mx >= 0 && M->e[hh].len >= 36 && ng && M->e[hm].xf == KFN_XRAW) {
            uint32_t nh = kfn_be16(s + M->e[hh].off + 34);
            if (nh && nh <= ng && M->e[hm].len == 4 * (uint64_t)nh + 2 * (uint64_t)(ng - nh)) {
                kfn_ext *H = &M->e[hm]; H->xf = KFN_XHMTX; H->b = nh; H->c = ng;
                H->a = g >= 0 && M->e[g].xf == KFN_XGLYF && M->e[g].c >= ng ? (uint32_t)g + 1 : 0;
            }
        }
        if ((use & 4) && cf >= 0 && M->e[cf].xf == KFN_XRAW) M->e[cf].xf = KFN_XCFF;
        if ((use & 8) && M->kind == KFN_SFNT && h >= 0 && M->e[h].len >= 12 && M->e[h].xf == KFN_XRAW) M->e[h].xf = KFN_XHEAD;
    }
    if (M->kind == KFN_BARECFF) M->e[0].xf = (use & 4) ? KFN_XCFF : KFN_XRAW;
}
/* streams of the model, without the patch list */
static int kfn_encode(const uint8_t *s, size_t n, kfn_model *M, kfn_enc *E) {
    kfn_buf *S = &E->s[KFN_STRUCT];
    for (uint32_t j = 0; j < M->next; j++) {                    /* tables in order: glyf (with its loca), CFF, stored ones */
        kfn_ext *X = &M->e[j];
        if (X->xf == KFN_XGLYF) { kfn_ext *L = &M->e[X->a]; kfn_enc_glyf(E, s + X->off, X->len, s + L->off, X->b, X->c, &X->d); }
        else if (X->xf == KFN_XCFF && kfn_enc_cff(E, s + X->off, X->len)) X->xf = KFN_XRAW;   /* not a CFF this reads: stored */
        if (X->xf == KFN_XRAW) kfn_put(&E->s[KFN_TAB], s + X->off, (size_t)X->len);
        else if (X->xf == KFN_XHEAD) { size_t at = E->s[KFN_TAB].n; kfn_put(&E->s[KFN_TAB], s + X->off, (size_t)X->len); if (!E->s[KFN_TAB].err) memset(E->s[KFN_TAB].p + at + 8, 0, 4); }
    }
    for (uint32_t j = 0; j < M->next; j++) {                    /* hmtx after glyf */
        kfn_ext *X = &M->e[j];
        if (X->xf != KFN_XHMTX) continue;
        const kfn_ext *G = X->a ? &M->e[X->a - 1] : NULL;
        kfn_enc_hmtx(E, s + X->off, X->b, X->c, G ? s + G->off : NULL, G ? G->len : 0, G ? s + M->e[G->a].off : NULL, G ? G->b : 0);
    }
    kfn_put8(S, (unsigned)M->kind); kfn_putuv(S, M->next);
    for (uint32_t j = 0; j < M->next; j++) {
        const kfn_ext *X = &M->e[j]; kfn_putuv(S, X->len); kfn_put8(S, (unsigned)X->xf);
        if (X->xf == KFN_XGLYF) { kfn_putuv(S, X->a); kfn_put8(S, X->b); kfn_putuv(S, X->c); kfn_put8(S, X->d); }
        else if (X->xf == KFN_XLOCA) kfn_putuv(S, X->a);
        else if (X->xf == KFN_XHMTX) { kfn_putuv(S, X->a); kfn_putuv(S, X->b); kfn_putuv(S, X->c); }
    }
    if (M->kind != KFN_BARECFF) {
        if (M->kind == KFN_TTC) { uint8_t v[4]; kfn_wbe32(v, M->ttc_ver); kfn_put(S, v, 4); kfn_putuv(S, M->nfonts); if (M->ttc_ver >= 0x00020000u) kfn_put(S, M->dsig, 12); }
        for (uint32_t k = 0; k < M->nfonts; k++) {
            const kfn_font *F = &M->f[k]; uint8_t v[4]; kfn_wbe32(v, F->ver); kfn_put(S, v, 4); kfn_putuv(S, F->ntab);
            for (uint32_t t = 0; t < F->ntab; t++) { kfn_wbe32(v, F->rec[t].tag); kfn_put(S, v, 4); kfn_putuv(S, F->rec[t].ext); }
        }
        kfn_putuv(S, M->nitems);
        for (uint32_t i = 0; i < M->nitems; i++) {
            kfn_putuv(S, M->item[i]); kfn_putuv(S, M->gap[i]);
            if (M->gap[i] > 1) kfn_put(&E->s[KFN_GAP], s + M->gpos[i], (size_t)(M->gap[i] - 1));
        }
        kfn_putuv(S, M->tail); kfn_put(&E->s[KFN_GAP], s + n - M->tail, (size_t)M->tail);
    }
    for (int k = 0; k < KFN_NS; k++) if (E->s[k].err) return -1;
    return 0;
}
static uint8_t *kfn_assemble(const kfn_enc *E, size_t n, size_t *tn) {
    kfn_buf o; memset(&o, 0, sizeof o);
    kfn_put(&o, "KFT1", 4); kfn_putuv(&o, n); kfn_putuv(&o, KFN_NS);
    for (int k = 0; k < KFN_NS; k++) kfn_putuv(&o, E->s[k].n);
    for (int k = 0; k < KFN_NS; k++) kfn_put(&o, E->s[k].p, E->s[k].n);
    if (o.err) { free(o.p); return NULL; }
    *tn = o.n; return o.p;
}

/* The layout of a font file (sfnt, TTC or bare CFF): its length in *tn, or NULL when the input is not a font this
 * transform describes exactly. use: transforms to try (bit 0 glyf/loca, 1 hmtx, 2 CFF, 3 head checksum); 15 = all. */
static uint8_t *kfont_fwd_use(const uint8_t *s, size_t n, size_t *tn, int use) {
    kfn_model M; uint8_t *t = NULL, *pred = NULL;
    if (kfn_parse(s, n, &M)) { kfn_model_free(&M); return NULL; }
    kfn_assign(s, &M, use);
    kfn_enc E; memset(&E, 0, sizeof E);
    if (kfn_encode(s, n, &M, &E)) goto fail;
    kfn_putuv(&E.s[KFN_PATCH], 0);
    size_t pn; uint8_t *p0 = kfn_assemble(&E, n, &pn); if (!p0) goto fail;
    pred = malloc(n ? n : 1); if (!pred) { free(p0); goto fail; }
    {   /* what the decoder predicts without patches; the differences become the patch list */
        kfn_rd H = {p0, pn, 0, 0}; kfn_get(&H, 4); kfn_guv(&H); kfn_guv(&H);
        kfn_dec D; memset(&D, 0, sizeof D); D.out = pred; D.n = n; uint64_t at = H.i, len[KFN_NS];
        for (int k = 0; k < KFN_NS; k++) len[k] = kfn_guv(&H);
        at = H.i; for (int k = 0; k < KFN_NS; k++) { D.s[k].p = p0 + at; D.s[k].n = (size_t)len[k]; at += len[k]; }
        memset(pred, 0, n);
        kfn_model M2; memset(&M2, 0, sizeof M2); int r = kfn_rebuild(&D, &M2, 0); kfn_model_free(&M2); free(p0);
        if (r) goto fail;
    }
    kfn_buf *P = &E.s[KFN_PATCH]; P->n = 0;
    {
        kfn_buf body; memset(&body, 0, sizeof body); uint64_t cnt = 0, last = 0; size_t i = 0;
        while (i < n) {
            if (pred[i] == s[i]) { i++; continue; }
            size_t j = i + 1, eq = 0;
            while (j < n && eq < 8) { if (pred[j] == s[j]) eq++; else eq = 0; j++; }
            j -= eq;
            kfn_putuv(&body, i - last); kfn_putuv(&body, j - i); kfn_put(&body, s + i, j - i);
            cnt++; last = j; i = j;
        }
        kfn_putuv(P, cnt); kfn_put(P, body.p, body.n); free(body.p);
        if (body.err || P->err) goto fail;
    }
    t = kfn_assemble(&E, n, tn);
    if (t && kfont_inv(t, *tn, pred, n)) { free(t); t = NULL; }
    if (t && memcmp(pred, s, n)) { free(t); t = NULL; }          /* never: the patch list makes it exact */
fail:
    free(pred); kfn_enc_free(&E); kfn_model_free(&M);
    return t;
}
static uint8_t *kfont_fwd(const uint8_t *s, size_t n, size_t *tn) {
    uint8_t *t = kfont_fwd_use(s, n, tn, 15);
    if (!t) t = kfont_fwd_use(s, n, tn, 8);                     /* the directory and table streams alone */
    return t;
}
/* the input starts like a font this transform reads (sfnt, TTC or bare CFF): a cheap check before kfont_fwd */
static int kfont_sniff(const uint8_t *s, size_t n) {
    if (n < 12) return 0;
    uint32_t v = kfn_be32(s);
    return kfn_is_sfnt(v) || v == KFN_TAG('t', 't', 'c', 'f') || kfn_is_cff(s, n);
}
/* The fonts the whole-file route (core/compress.c) takes: TrueType outlines only, a TTF or a TTC whose first font is
 * a TrueType one. OpenType/CFF and bare CFF gained under 0.6% in the measurements (formats/verdicts, section 7) and
 * are left to the normal path; kfont_fwd still takes them (the PDF lane's API). With n < 16 only the magic is seen. */
static int kfont_route_sniff(const uint8_t *s, size_t n) {
    if (n < 12) return 0;
    uint32_t v = kfn_be32(s);
    if (v == 0x00010000u || v == KFN_TAG('t', 'r', 'u', 'e')) return 1;
    if (v != KFN_TAG('t', 't', 'c', 'f')) return 0;
    if (n < 16) return 1;
    uint32_t o = kfn_be32(s + 12);
    if ((uint64_t)o + 4 > n) return 0;
    v = kfn_be32(s + o);
    return v == 0x00010000u || v == KFN_TAG('t', 'r', 'u', 'e');
}
/* Where the coded frame cuts a layout into parts (core/compress.c codes each part as its own nested frame): every
 * stream of at least KFN_PART_MIN bytes is a part of its own, the smaller ones between them share one. Coding the
 * large streams apart lets each take its own plan and coder: on a 7.9 MB CJK collection the parts coded 4.31 MB at
 * level 9 where the layout as one frame coded 4.54 MB. Writes up to KFN_NS + 1 end offsets to cut; returns how many. */
#define KFN_PART_MIN (32u << 10)
static int kfont_cuts(const uint8_t *t, size_t tn, size_t *cut) {
    kfn_rd H = {t, tn, 0, 0}; kfn_get(&H, 4); kfn_guv(&H); kfn_guv(&H);
    uint64_t len[KFN_NS]; for (int k = 0; k < KFN_NS; k++) len[k] = kfn_guv(&H);
    if (H.err) return 0;
    size_t at = H.i; int nc = 0;
    for (int k = 0; k < KFN_NS; k++) {
        if (len[k] >= KFN_PART_MIN) { if (at > (nc ? cut[nc - 1] : 0)) cut[nc++] = at; at += (size_t)len[k]; cut[nc++] = at; }
        else at += (size_t)len[k];
    }
    if (at > (nc ? cut[nc - 1] : 0)) cut[nc++] = at;
    return nc;
}

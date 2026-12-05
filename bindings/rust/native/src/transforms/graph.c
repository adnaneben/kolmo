/* kolmo graph (KG): a block stores a small program instead of one fixed transform.
 *
 * Stream 0 is the block. Each node consumes one or more streams and appends its outputs to the stream table; the
 * streams no node consumes are the leaves, each coded by one of the ordinary codecs. A decoder decodes the leaves,
 * then runs the nodes' inverses in reverse order. New transforms add node ids, never container versions, and a decoder
 * that meets an unknown node id fails cleanly instead of misreading the block.
 *
 * Payload: 'G' | version u8 (1) | nodes uv | node* | leaves uv | leaf*
 *   node: op u8 | nin uv | in-index uv * nin | nout uv | plen uv | params[plen]   (outputs get the next stream indices)
 *   leaf: stream uv | codec u8 (block codecs 0-7, 13 Huffman only, 14 rANS) | raw length uv | coded length uv | coded bytes
 * Every stream is consumed at most once and stream 0 at least once (when there are nodes).
 *
 * Nodes (version 1):
 *   1 FIELDS  params: delim u8, k uv. In: text. Out: shape, column 0 .. column k-1. Lines with exactly k fields send each
 *             field, '\n'-terminated, to its column; any other line goes to shape verbatim. shape = lines uv, final
 *             newline u8, then per irregular line: line-index gap uv, length uv, bytes.
 *   2 DECIMAL params: separator u8, predictor u8 (0 none, 1 previous value). In: values, '\n'-terminated. Out: tags (one
 *             byte per value: 0 empty, 1 number, 2 text), scales (one byte per number: digits after the separator, or
 *             255 for none), mantissas (zigzag uv of the difference from the predictor), texts ('\n'-terminated).
 *             A number is -?(0|[1-9][0-9]*)(sep[0-9]+)? with at most 18 digits and not a negative zero; anything else
 *             is text, so every input round-trips.
 *   3 CONCAT  params: count uv, length uv * count. In: count streams. Out: their concatenation.
 *   4 INT     params: width u8 (1, 2, 4 or 8), flags u8 (bit 0 signed, bits 1-2 order 0..2, bit 3 byte planes), output
 *             width u8 (1, 2, 4 or 8), head uv, count uv, gcd uv (>= 1), bias uv (zigzag), then order seeds uv (zigzag).
 *             In: bytes. Out: residuals, rest. The input is head bytes, count little-endian integers of the given width
 *             (sign- or zero-extended to 64 bits), then trailing bytes; rest = head bytes then trailing bytes. Order 0
 *             stores (v - bias) / gcd unsigned; orders 1 and 2 store zigzag((v - prediction) / gcd), the prediction being
 *             the previous value or 2*previous - the one before, after the first `order` values (the seeds). Arithmetic
 *             wraps modulo 2^64; each residual takes `output width` little-endian bytes, transposed into byte planes
 *             when bit 3 is set.
 *   5 FLOAT   params: width u8 (2, 4 or 8), head uv, count uv. In: bytes. Out: plane 0 .. plane width-1, rest. The input is
 *             head bytes, count little-endian words of the given width, then trailing bytes (rest = head then trailing).
 *             Each word is rotated left by one bit (the sign moves to bit 0, so the top byte of a float32 is its
 *             exponent) and byte b of every word goes to plane b.
 *   6 IMG8    params: row bytes uv, channel step u8 (1-4), head uv. In: bytes. Out: residuals, rest. After `head` bytes, the
 *             input is rows of `row bytes`; each byte is predicted from its neighbours `step` bytes left (a), one row up
 *             (b) and up-left (c) with the median of a, b and a + b - c (LOCO-I), the first row from a, the first
 *             `step` bytes of a row from b; residual = zigzag((x - prediction) mod 256 as int8). Bytes after the last
 *             whole row and the head go to rest.
 *   7 DEC64   params: layout u8 (bit 0: 0 a table, 1 segments; bit 1: a dictionary stream is present), then for a table: head uv, rows uv, cols uv; for segments:
 *             count uv; then planes u8 (1-8), then per column or segment: for layout 1 skip uv and values uv (>= 1);
 *             exponent u8 (0-22), flags u8 (bit 0 delta, bit 1 has a missing pattern, bit 2 integers, bit 3 32-bit words,
 *             bit 4 second difference, only with bit 0: the planes hold the difference of successive deltas; bit 5
 *             dictionary, without bits 0 and 4 and only when the layout has bit 1), the 8-byte missing pattern when
 *             bit 1 is set, and for a dictionary column its entry count uv (1-4096). In: bytes. Out: tags, plane 0 ..
 *             plane planes-1, exceptions, the dictionary stream when layout bit 1 is set, rest. A dictionary column's
 *             entries are 8-byte little-endian words in the dictionary stream, columns in order: zigzag of the
 *             smallest value, then the gaps to each next larger value; its planes hold the index of each value (not
 *             zigzag; an index past the entries reads entry 0). The values are
 *             little-endian binary64. Layout 0: after `head` bytes, rows x cols values row by row, then trailing
 *             bytes (rest = head then trailing); every stream is in column order (column 0 top to bottom, then
 *             column 1). Layout 1: each segment is `skip` bytes that are not values, then its values; rest is every
 *             skipped byte and the bytes after the last segment, in order, and the streams are in input order
 *             (arrays at any byte alignment inside other data: pickles, Arrow and HDF5 files). Tag 0: the value is
 *             m / 10^exponent (IEEE-754 division, round to nearest even) for a signed integer m; the planes hold
 *             zigzag(m), or zigzag(m - previous tag-0 m of the column or segment) with delta, byte b in plane b.
 *             With bit 2 the words are int64 and a tag-0 value is m itself (integer columns beside the float ones).
 *             With bit 3 the words are 4 bytes: binary32 values, (float)(m / 10^exponent) with the division in
 *             binary64, or int32 with bit 2; exceptions are then 4 bytes, and a table's columns all share bit 3.
 *             Tag 1: the missing pattern. Tag 2: the next 8 bytes of exceptions, verbatim. Tags 1 and 2 hold 0 in
 *             the planes. Values written in decimal (prices, measurements, counts) become small integers; anything
 *             else (NaN payloads, -0.0, full-precision values) stays exact as an exception.
 *   8 RECORDS params: record bytes uv (2-4096), head uv, count uv, fields uv (1-64), then the width of each field uv
 *             (>= 1, summing to the record bytes). In: bytes. Out: field 0 .. field fields-1, rest. The input is head
 *             bytes, count records, then trailing bytes (rest = head then trailing); field f holds bytes [o, o + width)
 *             of every record in order, o being the sum of the widths before it. (Quantised tensor blocks: the scales
 *             of all blocks together, the quants together.)
 */
enum { KG_FIELDS = 1, KG_DECIMAL = 2, KG_CONCAT = 3, KG_INT = 4, KG_FLOAT = 5, KG_IMG8 = 6, KG_DEC64 = 7, KG_RECORDS = 8, KG_MAXOP = 8 };
#define KG_MAXSTREAMS 65536

typedef struct { uint8_t *p; size_t n, cap; } kbuf;
static int kb_res(kbuf *b, size_t add) {
    if (b->n + add <= b->cap) return 0;
    size_t c = b->cap ? b->cap : 256; while (c < b->n + add) c *= 2;
    uint8_t *q = realloc(b->p, c); if (!q) return -1; b->p = q; b->cap = c; return 0;
}
static int kb_put(kbuf *b, const void *s, size_t n) { if (!n) return 0; if (kb_res(b, n)) return -1; memcpy(b->p + b->n, s, n); b->n += n; return 0; }
static int kb_byte(kbuf *b, uint8_t v) { if (kb_res(b, 1)) return -1; b->p[b->n++] = v; return 0; }
static int kb_uv(kbuf *b, uint64_t v) {
    if (kb_res(b, 10)) return -1;
    while (v >= 128) { b->p[b->n++] = (uint8_t)(v | 128); v >>= 7; }
    b->p[b->n++] = (uint8_t)v; return 0;
}
static int kg_getuv(const uint8_t *p, size_t n, size_t *i, uint64_t *v) {
    uint64_t r = 0; int s = 0;
    while (*i < n && s < 64) { uint8_t c = p[(*i)++]; r |= (uint64_t)(c & 127) << s; if (!(c & 128)) { *v = r; return 0; } s += 7; }
    return -1;
}

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
static inline uint64_t kg_le64(uint64_t w) { return __builtin_bswap64(w); }
#else
static inline uint64_t kg_le64(uint64_t w) { return w; }
#endif
/* ---- DECIMAL ---- */
static int kg_num(const uint8_t *v, size_t l, uint8_t sep, int64_t *m, uint8_t *sc) {
    size_t i = 0; int neg = 0; uint64_t x = 0;                /* digits are summed as they are scanned; more than 18 is refused below */
    if (i < l && v[i] == '-') { neg = 1; i++; }
    size_t a = i; for (unsigned c; i < l && (c = (unsigned)v[i] - '0') < 10; i++) x = x * 10 + c;
    size_t id = i - a; if (!id || (id > 1 && v[a] == '0')) return 0;
    size_t fd = 0, b = 0; int hassep = 0;
    if (i < l) { if (v[i] != sep) return 0; hassep = 1; b = ++i; for (unsigned c; i < l && (c = (unsigned)v[i] - '0') < 10; i++) x = x * 10 + c; fd = i - b; if (!fd || i != l) return 0; }
    if (id + fd > 18) return 0;
    if (neg && x == 0) return 0;
    *m = neg ? -(int64_t)x : (int64_t)x; *sc = hassep ? (uint8_t)fd : 255; return 1;
}
static uint64_t kg_zz(int64_t x) { return ((uint64_t)x << 1) ^ (uint64_t)(x >> 63); }
static int64_t kg_unzz(uint64_t u) { return (int64_t)(u >> 1) ^ -(int64_t)(u & 1); }
static const char KG_D2[201] =
    "00010203040506070809101112131415161718192021222324252627282930313233343536373839"
    "40414243444546474849505152535455565758596061626364656667686970717273747576777879"
    "8081828384858687888990919293949596979899";
/* print mantissa m with scale s (255: no separator, else digits after sep, s <= 18); at most 21 bytes */
static inline uint8_t *kg_put_num(uint8_t *w, int64_t m, uint8_t s, uint8_t sep) {
    int f = s == 255 ? 0 : s; char dg[24]; int nd = 0; uint64_t u = m < 0 ? (uint64_t)0 - (uint64_t)m : (uint64_t)m;
    while (u >= 100) { uint64_t qd = u / 100; unsigned r2 = (unsigned)(u - qd * 100) * 2; dg[nd++] = KG_D2[r2 + 1]; dg[nd++] = KG_D2[r2]; u = qd; }
    if (u >= 10) { dg[nd++] = KG_D2[u * 2 + 1]; dg[nd++] = KG_D2[u * 2]; } else dg[nd++] = (char)('0' + u);
    while (nd < f + 1) dg[nd++] = '0';
    if (m < 0) *w++ = '-';
    if (s == 255) { for (int r = nd - 1; r >= 0; r--) *w++ = (uint8_t)dg[r]; }
    else { for (int r = nd - 1; r >= f; r--) *w++ = (uint8_t)dg[r]; *w++ = sep; for (int r = f - 1; r >= 0; r--) *w++ = (uint8_t)dg[r]; }
    return w;
}
static int kg_decimal_inv(uint8_t sep, uint8_t pred, const kbuf *tags, const kbuf *sc, const kbuf *mant, const kbuf *txt, kbuf *out) {
    size_t si = 0, mi = 0, ti = 0; int64_t prev = 0;
    if (kb_res(out, tags->n * 23 + txt->n + 16)) return -1;    /* a number prints in at most 21 bytes plus '\n' */
    uint8_t *w = out->p + out->n;
    for (size_t q = 0; q < tags->n; q++) {
        uint8_t t = tags->p[q];
        if (t == 0) *w++ = '\n';
        else if (t == 1) {
            uint64_t z = 0; int sh = 0;
            if (mi < mant->n && mant->p[mi] < 128) z = mant->p[mi++];         /* one-byte varint: the common case */
            else for (;;) { if (mi >= mant->n || sh > 63) return -1; uint8_t c = mant->p[mi++]; z |= (uint64_t)(c & 127) << sh; if (!(c & 128)) break; sh += 7; }
            int64_t m = pred ? (int64_t)((uint64_t)prev + (uint64_t)kg_unzz(z)) : kg_unzz(z); prev = m;
            if (si >= sc->n) return -1;
            uint8_t s = sc->p[si++]; int f = s == 255 ? 0 : s; if (s != 255 && s > 18) return -1;
            (void)f; w = kg_put_num(w, m, s, sep); *w++ = '\n';
        } else if (t == 2) {
            const uint8_t *e = ti < txt->n ? memchr(txt->p + ti, '\n', txt->n - ti) : NULL; if (!e) return -1;
            size_t l = (size_t)(e - (txt->p + ti)) + 1; memcpy(w, txt->p + ti, l); w += l; ti += l;
        } else return -1;
    }
    out->n = (size_t)(w - out->p);
    return si == sc->n && mi == mant->n && ti == txt->n ? 0 : -1;
}

/* A DECIMAL column read field by field (the decoder's fused DECIMAL -> FIELDS path: numbers print straight into the
 * rows, the column text is never built). Same checks as kg_decimal_inv. */
typedef struct { const uint8_t *tg, *tge, *sc, *sce, *mt, *mte, *tx, *txe; int64_t prev; uint8_t sep, pred; } kgdec;
static inline int kg_dec_field(kgdec *D, kbuf *out) {
    if (D->tg >= D->tge) return -1;
    uint8_t t = *D->tg++;
    if (t == 0) return 0;
    if (t == 1) {
        uint64_t z;
        if (D->mt < D->mte && *D->mt < 128) z = *D->mt++;
        else { int sh = 0; z = 0; for (;;) { if (D->mt >= D->mte || sh > 63) return -1; uint8_t c = *D->mt++; z |= (uint64_t)(c & 127) << sh; if (!(c & 128)) break; sh += 7; } }
        int64_t m = D->pred ? (int64_t)((uint64_t)D->prev + (uint64_t)kg_unzz(z)) : kg_unzz(z); D->prev = m;
        if (D->sc >= D->sce) return -1;
        uint8_t s = *D->sc++; if (s != 255 && s > 18) return -1;
        if (out->n + 24 > out->cap && kb_res(out, 24)) return -1;
        out->n = (size_t)(kg_put_num(out->p + out->n, m, s, D->sep) - out->p); return 0;
    }
    if (t == 2) {
        const uint8_t *e = D->tx < D->txe ? memchr(D->tx, '\n', (size_t)(D->txe - D->tx)) : NULL; if (!e) return -1;
        size_t l = (size_t)(e - D->tx); if (kb_put(out, D->tx, l)) return -1; D->tx = e + 1; return 0;
    }
    return -1;
}
static int kg_dec_done(const kgdec *D) { return D->tg == D->tge && D->sc == D->sce && D->mt == D->mte && D->tx == D->txe; }

/* ---- FIELDS ---- */
/* dec[j] (optional): column j is read through a fused DECIMAL reader instead of its text */
static int kg_fields_inv(uint8_t d, uint32_t k, const kbuf *shape, const kbuf *cols, kgdec **dec, kbuf *out) {
    size_t si = 0; uint64_t lines, gap = 0, len; int have = 0;
    if (kg_getuv(shape->p, shape->n, &si, &lines) || si >= shape->n) return -1;
    int fin = shape->p[si++]; if (fin > 1) return -1;
    size_t *cp = calloc(k, sizeof(size_t)); if (!cp) return -1;
    { size_t tot = shape->n + lines; for (uint32_t j = 0; j < k; j++) tot += cols[j].n; if (kb_res(out, tot + 16)) { free(cp); return -1; } }
    uint64_t next = UINT64_MAX;
    if (si < shape->n) { if (kg_getuv(shape->p, shape->n, &si, &gap)) goto bad; next = gap; have = 1; }
    for (uint64_t l = 0; l < lines; l++) {
        if (have && l == next) {
            if (kg_getuv(shape->p, shape->n, &si, &len) || len > shape->n - si || kb_put(out, shape->p + si, len)) goto bad;
            si += len; have = 0;
            if (si < shape->n) { if (kg_getuv(shape->p, shape->n, &si, &gap) || gap == 0) goto bad; next = l + gap; have = 1; }
        } else {
            for (uint32_t j = 0; j < k; j++) {                  /* fields are short: scan inline, write in place */
                if (dec && dec[j]) { if (kg_dec_field(dec[j], out)) goto bad; if (j + 1 < k) { if (out->n >= out->cap && kb_res(out, 1)) goto bad; out->p[out->n++] = d; } continue; }
                const kbuf *c = &cols[j]; const uint8_t *a = c->p + cp[j], *ce = c->p + c->n, *e = a;
                while (e < ce && *e != '\n') e++;
                if (e == ce) goto bad;
                size_t fl = (size_t)(e - a);
                if (kb_res(out, fl + 1)) goto bad;
                memcpy(out->p + out->n, a, fl); out->n += fl;
                if (j + 1 < k) out->p[out->n++] = d;
                cp[j] += fl + 1;
            }
        }
        if ((l + 1 < lines || fin) && kb_byte(out, '\n')) goto bad;
    }
    for (uint32_t j = 0; j < k; j++) if (dec && dec[j] ? !kg_dec_done(dec[j]) : cp[j] != cols[j].n) goto bad;
    if (have || si != shape->n) goto bad;
    free(cp); return 0;
bad: free(cp); return -1;
}

/* ---- INT ---- */
static inline uint64_t kg_ld(const uint8_t *p, int w, int sg) {      /* little-endian load (as the rest of kolmo) */
    uint64_t v;
    if (w == 8) { memcpy(&v, p, 8); return v; }
    if (w == 4) { uint32_t u; memcpy(&u, p, 4); return sg ? (uint64_t)(int64_t)(int32_t)u : u; }
    if (w == 2) { uint16_t u; memcpy(&u, p, 2); return sg ? (uint64_t)(int64_t)(int16_t)u : u; }
    return sg ? (uint64_t)(int64_t)(int8_t)p[0] : p[0];
}
static int kg_int_inv(const uint8_t *par, size_t plen, const kbuf *res, const kbuf *rest, size_t maxs, kbuf *out) {
    size_t pi = 3; uint64_t h, cnt, g, bz, sd[2] = {0, 0};
    if (plen < 3) return -1;
    int w = par[0], fl = par[1], ow = par[2], ord = (fl >> 1) & 3, sg = fl & 1, pln = (fl >> 3) & 1;
    if ((w != 1 && w != 2 && w != 4 && w != 8) || (ow != 1 && ow != 2 && ow != 4 && ow != 8) || ord > 2 || (fl & ~15)) return -1;
    if (kg_getuv(par, plen, &pi, &h) || kg_getuv(par, plen, &pi, &cnt) || kg_getuv(par, plen, &pi, &g) || kg_getuv(par, plen, &pi, &bz) || g == 0) return -1;
    for (int q = 0; q < ord; q++) if (kg_getuv(par, plen, &pi, &sd[q])) return -1;
    if (pi != plen || h > rest->n || (uint64_t)ord > cnt || cnt > maxs / (unsigned)w || (cnt - (uint64_t)ord) * (unsigned)ow != res->n
        || cnt * (unsigned)w + rest->n > maxs) return -1;
    if (kb_res(out, (size_t)(cnt * w) + rest->n + 16)) return -1;
    if (h) memcpy(out->p, rest->p, (size_t)h);
    uint8_t *wp = out->p + h; uint64_t v1 = 0, v2 = 0, bias = (uint64_t)kg_unzz(bz); size_t m = (size_t)(cnt - (uint64_t)ord);
    for (size_t q = 0; q < (size_t)cnt; q++) {
        uint64_t v;
        if (q < (size_t)ord) v = (uint64_t)kg_unzz(sd[q]);
        else {
            size_t r = q - (size_t)ord; uint64_t z = 0;
            if (pln) for (int b = 0; b < ow; b++) z |= (uint64_t)res->p[(size_t)b * m + r] << (8 * b);
            else for (int b = 0; b < ow; b++) z |= (uint64_t)res->p[r * (size_t)ow + b] << (8 * b);
            if (ord == 0) v = bias + z * g;
            else { uint64_t d = (uint64_t)kg_unzz(z) * g; v = (ord == 1 ? v1 : 2 * v1 - v2) + d; }
        }
        if (sg && w < 8) { int sh = 64 - 8 * w; v = (uint64_t)((int64_t)(v << sh) >> sh); } else if (w < 8) v &= ((uint64_t)1 << (8 * w)) - 1;
        for (int b = 0; b < w; b++) *wp++ = (uint8_t)(v >> (8 * b));
        v2 = v1; v1 = v;
    }
    memcpy(wp, rest->p + h, rest->n - (size_t)h); out->n = (size_t)(cnt * w) + rest->n;
    return 0;
}

/* The same inverse, 3 to 5 times faster on integer arrays and audio: one loop per element width (2, 4, 8), residual
 * width (1, 2, 4, 8), sign and order, for residuals in byte planes or one byte wide, which is every program the
 * encoder writes. kg_int_inv stays the reference and takes the rest. The output is the same byte for byte
 * (tests/test_fastint.c runs the two against each other on every loop). From the research branch, experiments
 * P2-E2 and P2-E28. The loops store whole words, so they are used on little-endian hosts only. A build with
 * -DKOLMO_FORCE_GENERIC_INT_INV sends every program to kg_int_inv: the same source without the fast loops, as the
 * control in a benchmark of them. */
#define FI_ST(o, v, W) do { if ((W) == 8) { uint64_t t_ = (v); memcpy(o, &t_, 8); } else if ((W) == 4) { uint32_t t_ = (uint32_t)(v); memcpy(o, &t_, 4); } \
                            else { uint16_t t_ = (uint16_t)(v); memcpy(o, &t_, 2); } } while (0)
#define FI_FIX(v, W, SG) ((W) == 8 ? (v) : (SG) ? (uint64_t)(int64_t)((W) == 4 ? (int64_t)(int32_t)(uint32_t)(v) : (int64_t)(int16_t)(uint16_t)(v)) \
                                              : ((v) & (((uint64_t)1 << (8 * (W))) - 1)))
#define FI_Z(r, i, m, OW) ((OW) == 1 ? (uint64_t)(r)[i] : (OW) == 2 ? (uint64_t)(r)[i] | (uint64_t)(r)[(m) + (i)] << 8 \
                         : (OW) == 4 ? (uint64_t)(r)[i] | (uint64_t)(r)[(m) + (i)] << 8 | (uint64_t)(r)[2 * (m) + (i)] << 16 | (uint64_t)(r)[3 * (m) + (i)] << 24 \
                         : fi_zpl(r, i, m, OW))
static inline uint64_t fi_zpl(const uint8_t *r, size_t i, size_t m, int ow) { uint64_t z = 0; for (int b = 0; b < ow; b++) z |= (uint64_t)r[(size_t)b * m + i] << (8 * b); return z; }
#define FI_INV(W, OW, SG)                                                                                             \
static void fi_inv_##W##_##OW##_##SG(const uint8_t *r, size_t m, int ord, uint64_t g, uint64_t bias, uint64_t v1, uint64_t v2, uint8_t *o) { \
    if (ord == 0) { if (g == 1) for (size_t i = 0; i < m; i++, o += W) { uint64_t v = bias + FI_Z(r, i, m, OW); FI_ST(o, FI_FIX(v, W, SG), W); } \
                    else for (size_t i = 0; i < m; i++, o += W) { uint64_t v = bias + FI_Z(r, i, m, OW) * g; FI_ST(o, FI_FIX(v, W, SG), W); } } \
    else if (ord == 1) { for (size_t i = 0; i < m; i++, o += W) { uint64_t d = (uint64_t)kg_unzz(FI_Z(r, i, m, OW)); if (g != 1) d *= g; \
                                                                   uint64_t v = FI_FIX(v1 + d, W, SG); FI_ST(o, v, W); v1 = v; } } \
    else { for (size_t i = 0; i < m; i++, o += W) { uint64_t d = (uint64_t)kg_unzz(FI_Z(r, i, m, OW)); if (g != 1) d *= g;      \
                                                     uint64_t v = FI_FIX(2 * v1 - v2 + d, W, SG); FI_ST(o, v, W); v2 = v1; v1 = v; } } \
}
#define FI_INV_W(W) FI_INV(W, 1, 0) FI_INV(W, 1, 1) FI_INV(W, 2, 0) FI_INV(W, 2, 1) FI_INV(W, 4, 0) FI_INV(W, 4, 1) FI_INV(W, 8, 0) FI_INV(W, 8, 1)
FI_INV_W(2) FI_INV_W(4) FI_INV_W(8)
typedef void (*fi_inv_fn)(const uint8_t *, size_t, int, uint64_t, uint64_t, uint64_t, uint64_t, uint8_t *);
static fi_inv_fn fi_pick(int w, int ow, int sg) {
    int oi = ow == 1 ? 0 : ow == 2 ? 1 : ow == 4 ? 2 : 3;
    static const fi_inv_fn T2[4][2] = {{fi_inv_2_1_0, fi_inv_2_1_1}, {fi_inv_2_2_0, fi_inv_2_2_1}, {fi_inv_2_4_0, fi_inv_2_4_1}, {fi_inv_2_8_0, fi_inv_2_8_1}};
    static const fi_inv_fn T4[4][2] = {{fi_inv_4_1_0, fi_inv_4_1_1}, {fi_inv_4_2_0, fi_inv_4_2_1}, {fi_inv_4_4_0, fi_inv_4_4_1}, {fi_inv_4_8_0, fi_inv_4_8_1}};
    static const fi_inv_fn T8[4][2] = {{fi_inv_8_1_0, fi_inv_8_1_1}, {fi_inv_8_2_0, fi_inv_8_2_1}, {fi_inv_8_4_0, fi_inv_8_4_1}, {fi_inv_8_8_0, fi_inv_8_8_1}};
    return w == 2 ? T2[oi][sg] : w == 4 ? T4[oi][sg] : w == 8 ? T8[oi][sg] : NULL;
}
#if defined(FI_VEC4)
static void fi_vec4(const uint8_t *r, size_t m, int ow, int ord, uint64_t v1, uint64_t v2, uint8_t *o) {
    uint32_t a = (uint32_t)v1, b = (uint32_t)v2; size_t i;
#if defined(KOLMO_FMT_AVX2)
    if (kolmo_have_avx2()) i = fi_vec4_avx2(r, m, ow, ord, a, b, o); else
#endif
    i = fi_vec4_sse2(r, m, ow, ord, a, b, o);
    if (i >= 1) memcpy(&a, o + 4 * (i - 1), 4);
    if (i >= 2) memcpy(&b, o + 4 * (i - 2), 4); else if (i == 1) b = (uint32_t)v1;
    for (; i < m; i++) {
        uint32_t d = (uint32_t)kg_unzz(ow == 2 ? (uint64_t)r[i] | (uint64_t)r[m + i] << 8 : (uint64_t)r[i]);
        uint32_t v = ord == 1 ? a + d : 2 * a - b + d; memcpy(o + 4 * i, &v, 4); b = a; a = v;
    }
}
#endif
/* same contract, validation and output as kg_int_inv */
static int fi_inverse(const uint8_t *par, size_t plen, const kbuf *res, const kbuf *rest, size_t maxs, kbuf *out) {
    size_t pi = 3; uint64_t h, cnt, g, bz, sd[2] = {0, 0};
    if (plen < 3) return -1;
    int w = par[0], fl = par[1], ow = par[2], ord = (fl >> 1) & 3, sg = fl & 1, pln = (fl >> 3) & 1;
    if ((w != 1 && w != 2 && w != 4 && w != 8) || (ow != 1 && ow != 2 && ow != 4 && ow != 8) || ord > 2 || (fl & ~15)) return -1;
    if (kg_getuv(par, plen, &pi, &h) || kg_getuv(par, plen, &pi, &cnt) || kg_getuv(par, plen, &pi, &g) || kg_getuv(par, plen, &pi, &bz) || g == 0) return -1;
    for (int q = 0; q < ord; q++) if (kg_getuv(par, plen, &pi, &sd[q])) return -1;
    if (pi != plen || h > rest->n || (uint64_t)ord > cnt || cnt > maxs / (unsigned)w || (cnt - (uint64_t)ord) * (unsigned)ow != res->n
        || cnt * (unsigned)w + rest->n > maxs) return -1;
    fi_inv_fn f = FI_USE && (pln || ow == 1) ? fi_pick(w, ow, sg) : NULL;
    if (!f) return kg_int_inv(par, plen, res, rest, maxs, out);            /* w = 1, interleaved multi-byte residuals, big-endian host, or the control build */
    if (kb_res(out, (size_t)(cnt * w) + rest->n + 16)) return -1;
    if (h) memcpy(out->p, rest->p, (size_t)h);
    uint8_t *wp = out->p + h; uint64_t v1 = 0, v2 = 0, bias = (uint64_t)kg_unzz(bz); size_t m = (size_t)(cnt - (uint64_t)ord);
    for (int q = 0; q < ord; q++) {                                         /* seeds, through the same fix-up */
        uint64_t v = (uint64_t)kg_unzz(sd[q]);
        if (sg && w < 8) { int sh = 64 - 8 * w; v = (uint64_t)((int64_t)(v << sh) >> sh); } else if (w < 8) v &= ((uint64_t)1 << (8 * w)) - 1;
        for (int b = 0; b < w; b++) *wp++ = (uint8_t)(v >> (8 * b));
        v2 = v1; v1 = v;
    }
#if KOLMO_NEON
    if (w == 4 && !kolmo_force_c && kolmo_int_inv4_neon(res->p, m, ow, ord, g, bias, v1, v2, wp)) {} else
#endif
#if defined(FI_VEC4)
    if (w == 4 && g == 1 && ord >= 1 && (ow == 1 || ow == 2)) fi_vec4(res->p, m, ow, ord, v1, v2, wp); else
#endif
    f(res->p, m, ord, g, bias, v1, v2, wp);
    wp += m * (size_t)w;
    memcpy(wp, rest->p + h, rest->n - (size_t)h); out->n = (size_t)(cnt * w) + rest->n;
    return 0;
}

/* ---- FLOAT ---- */
static int kg_float_inv(const uint8_t *par, size_t plen, const kbuf *pl, const kbuf *rest, size_t maxs, kbuf *out) {
    size_t pi = 1; uint64_t h, cnt; if (plen < 1) return -1;
    int w = par[0]; if (w != 2 && w != 4 && w != 8) return -1;
    if (kg_getuv(par, plen, &pi, &h) || kg_getuv(par, plen, &pi, &cnt) || pi != plen || h > rest->n || cnt > maxs / (unsigned)w
        || cnt * (unsigned)w + rest->n > maxs) return -1;
    for (int b = 0; b < w; b++) if (pl[b].n != cnt) return -1;
    if (kb_res(out, (size_t)(cnt * w) + rest->n + 16)) return -1;
    if (h) memcpy(out->p, rest->p, (size_t)h);
    uint8_t *o = out->p + h; const int bits = 8 * w;
    if (w == 4) {
        const uint8_t *p0 = pl[0].p, *p1 = pl[1].p, *p2 = pl[2].p, *p3 = pl[3].p;
        for (size_t q = 0; q < (size_t)cnt; q++) {
            uint32_t v = (uint32_t)p0[q] | (uint32_t)p1[q] << 8 | (uint32_t)p2[q] << 16 | (uint32_t)p3[q] << 24;
            v = (v >> 1) | (v << 31); o[0] = (uint8_t)v; o[1] = (uint8_t)(v >> 8); o[2] = (uint8_t)(v >> 16); o[3] = (uint8_t)(v >> 24); o += 4;
        }
    } else if (w == 2) {
        const uint8_t *p0 = pl[0].p, *p1 = pl[1].p;
        for (size_t q = 0; q < (size_t)cnt; q++) { unsigned v = (unsigned)p0[q] | (unsigned)p1[q] << 8; v = ((v >> 1) | (v << 15)) & 0xffff; o[0] = (uint8_t)v; o[1] = (uint8_t)(v >> 8); o += 2; }
    } else for (size_t q = 0; q < (size_t)cnt; q++) {
        uint64_t v = 0; for (int b = 0; b < w; b++) v |= (uint64_t)pl[b].p[q] << (8 * b);
        v = (v >> 1) | ((v & 1) << (bits - 1));                          /* rotate right by one */
        for (int b = 0; b < w; b++) *o++ = (uint8_t)(v >> (8 * b));
    }
    memcpy(o, rest->p + h, rest->n - (size_t)h); out->n = (size_t)(cnt * w) + rest->n;
    return 0;
}

/* ---- DEC64 ---- */
#define KG_DEC_MAXE 22            /* 10^22 is the largest power of ten a binary64 holds exactly */
#define KG_DEC_MAXCOLS 65536
#define KG_DEC_MAXDICT 4096       /* distinct values of a dictionary column */
#define KG_DEC_MINDICT 64
static const double KG_P10[KG_DEC_MAXE + 1] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15,
                                               1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
static inline uint64_t kg_ld64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static inline uint64_t kg_dbits(double d) { uint64_t v; memcpy(&v, &d, 8); return v; }
/* st[0] tags, st[1..planes] planes, st[planes+1] exceptions, st[planes+2] rest */
static int kg_dec64_inv(const uint8_t *par, size_t plen, const kbuf *st, uint32_t nout, size_t maxs, kbuf *out) {
    size_t pi = 1; uint64_t h = 0, rows = 0, cols;
    if (plen < 1 || par[0] > 3) return -1;
    const int segs = par[0] & 1, hd = par[0] >> 1;
    if (!segs && (kg_getuv(par, plen, &pi, &h) || kg_getuv(par, plen, &pi, &rows))) return -1;
    if (kg_getuv(par, plen, &pi, &cols) || pi >= plen) return -1;
    int np = par[pi++]; if (np < 1 || np > 8 || nout != (uint32_t)np + 3 + (uint32_t)hd) return -1;
    const kbuf *tg = &st[0], *pl = &st[1], *ex = &st[np + 1], *dc = hd ? &st[np + 2] : NULL, *rest = &st[np + 2 + hd];
    if (hd && (dc->n & 7)) return -1;
    if (!cols || cols > KG_DEC_MAXCOLS || tg->n > maxs / 4 || rest->n > maxs) return -1;
    if (!segs && (!rows || rows > tg->n / cols || rows * cols != tg->n || h > rest->n)) return -1;
    const uint64_t cnt = tg->n;
    for (int b = 0; b < np; b++) if (pl[b].n != cnt) return -1;
    const uint8_t *t = tg->p;
    /* pass 1: the columns' parameters, and the tags checked and counted, so that each column knows where its
     * exceptions start and the output size is known. pass 2 then needs no checks, and a table is rebuilt a band of
     * rows at a time (every column's part of the band), which keeps the writes inside the cache. */
    typedef struct { double P; uint64_t miss, prev, pd, dmask, d2mask, skip, n, nd; const uint8_t *xp; const uint64_t *dv; int isint, w; } kgdc;
    kgdc *C = malloc((size_t)cols * sizeof(kgdc)); if (!C) return -1;
    uint64_t *DV = hd && dc->n ? malloc(dc->n) : NULL; if (hd && dc->n && !DV) { free(C); return -1; }
    int rc = -1; uint64_t xb = 0, q = 0, skips = 0, vb = 0, db = 0;
    for (uint64_t c = 0; c < cols; c++) {
        uint64_t skip = 0, rn = rows;
        if (segs && (kg_getuv(par, plen, &pi, &skip) || kg_getuv(par, plen, &pi, &rn) || !rn || rn > cnt - q || skip > rest->n - skips)) goto bad;
        if (plen - pi < 2) goto bad;
        int e = par[pi], fl = par[pi + 1]; pi += 2; if (e > KG_DEC_MAXE || fl > 63 || ((fl & 16) && !(fl & 1)) || ((fl & 32) && ((fl & 17) || !hd))) goto bad;
        const int w = fl & 8 ? 4 : 8;
        if (!segs && c && w != C[0].w) goto bad;                 /* a table has one word size */
        uint64_t miss = 0; if (fl & 2) { if (plen - pi < 8) goto bad; miss = kg_ld64(par + pi); pi += 8; }
        uint64_t nd = 0; const uint64_t *dv = NULL;
        if (fl & 32) {                                            /* dictionary: the sorted values, first one zigzag, then gaps */
            if (kg_getuv(par, plen, &pi, &nd) || !nd || nd > KG_DEC_MAXDICT || nd > (dc->n - db) / 8) goto bad;
            uint64_t *d = DV + db / 8, acc = 0;
            for (uint64_t i = 0; i < nd; i++) { uint64_t g = kg_ld64(dc->p + db + i * 8); acc = i ? acc + g : (uint64_t)kg_unzz(g); d[i] = acc; }
            dv = d; db += nd * 8;
        }
        unsigned mx = 0; uint64_t n1 = 0, n2 = 0;
        for (uint64_t r = 0; r < rn; r++) { unsigned g = t[q + r]; mx |= g; n1 += g == 1; n2 += g == 2; }
        if (mx > 3) goto bad;
        if (mx == 3) for (uint64_t r = 0; r < rn; r++) if (t[q + r] == 3) goto bad;   /* 1 | 2 also gives 3 */
        if ((n1 && !(fl & 2)) || n2 * (uint64_t)w > ex->n - xb) goto bad;
        C[c] = (kgdc){KG_P10[e], miss, 0, 0, fl & 1 ? ~(uint64_t)0 : 0, fl & 16 ? ~(uint64_t)0 : 0, skip, rn, nd, ex->p + xb, dv, fl & 4, w};
        xb += n2 * (uint64_t)w; q += rn; skips += skip; vb += rn * (uint64_t)w;
    }
    if (pi != plen || xb != ex->n || q != cnt || vb + rest->n > maxs || (hd && db != dc->n)) goto bad;
    if (kb_res(out, (size_t)vb + rest->n + 16)) goto bad;
/* one value of column K at stream index Q, written at W8 (the column's word size) */
#define KG_DEC_VALUE(K, Q, W8) do { const unsigned tag_ = t[Q]; uint64_t bits_;                         \
        if (tag_ == 0) { uint64_t z_ = 0; for (int b_ = 0; b_ < np; b_++) z_ |= (uint64_t)pl[b_].p[Q] << (8 * b_); \
                         uint64_t m_;                                                                    \
                         if (dv) m_ = dv[z_ < nd ? z_ : 0];          /* (an index past the dictionary reads entry 0) */ \
                         else { uint64_t v_ = (uint64_t)kg_unzz(z_) + (pd & d2mask); pd = v_; m_ = v_ + (prev & dmask); prev = m_; } \
                         if (w4) { if (isint) bits_ = (uint32_t)m_; else { float f_ = (float)((double)(int64_t)m_ / P); uint32_t u_; memcpy(&u_, &f_, 4); bits_ = u_; } } \
                         else bits_ = isint ? m_ : kg_dbits((double)(int64_t)m_ / P); }                  \
        else if (tag_ == 1) bits_ = (K)->miss;                                                           \
        else if (w4) { uint32_t u_; memcpy(&u_, xp, 4); bits_ = u_; xp += 4; }                           \
        else { bits_ = kg_ld64(xp); xp += 8; }                                                           \
        if (w4) { uint32_t u_ = (uint32_t)bits_; memcpy(W8, &u_, 4); } else memcpy(W8, &bits_, 8); } while (0)
#if KOLMO_NEON
    const uint8_t *PL[8] = {0}; for (int b = 0; b < np; b++) PL[b] = pl[b].p;
    const int KN = !kolmo_force_c;                  /* tag-0 runs of 8-byte values: src/arch/aarch64/dec64_neon.c */
#define KG_DEC_RUN(K, Q, W, R, N, STEP) do { if (KN && !dv && !w4 && !((R) & 15)) {                                          \
            size_t k_ = kolmo_dec64_run_neon(t, PL, np, (Q), (N) - (R), P, isint, dmask, d2mask, &prev, &pd, (W), (STEP), \
                                             (K)->miss, &xp);                                                          \
            (R) += k_; (W) += k_ * (STEP); } } while (0)
#else
#define KG_DEC_RUN(K, Q, W, R, N, STEP) do { } while (0)
#endif
    if (segs) {
        uint8_t *w = out->p; const uint8_t *rp = rest->p; size_t qq = 0;
        for (uint64_t c = 0; c < cols; c++) {
            kgdc *K = &C[c]; const double P = K->P; uint64_t prev = 0, pd = 0; const uint64_t dmask = K->dmask, d2mask = K->d2mask; const uint8_t *xp = K->xp;
            const uint64_t *dv = K->dv; const uint64_t nd = K->nd;
            const int isint = K->isint, w4 = K->w == 4; const size_t ws = (size_t)K->w;
            if (K->skip) { memcpy(w, rp, (size_t)K->skip); w += K->skip; rp += K->skip; }
            for (size_t r = 0; r < (size_t)K->n; r++, qq++, w += ws) {
                size_t r0_ = r; KG_DEC_RUN(K, qq, w, r, (size_t)K->n, ws); qq += r - r0_;
                if (r >= (size_t)K->n) break;
                KG_DEC_VALUE(K, qq, w);
            }
        }
        memcpy(w, rp, rest->n - (size_t)skips);
    } else {
        uint8_t *o = out->p + h; const size_t band = 128, ws = (size_t)C[0].w, step = (size_t)cols * ws;
        if (h) memcpy(out->p, rest->p, (size_t)h);
        for (uint64_t r0 = 0; r0 < rows; r0 += band) {
            const size_t rn = (size_t)(rows - r0 < band ? rows - r0 : band);
            for (uint64_t c = 0; c < cols; c++) {
                const size_t q0 = (size_t)(c * rows + r0);
                kgdc *K = &C[c]; const double P = K->P; uint64_t prev = K->prev, pd = K->pd; const uint64_t dmask = K->dmask, d2mask = K->d2mask; const uint8_t *xp = K->xp;
                const uint64_t *dv = K->dv; const uint64_t nd = K->nd;
                const int isint = K->isint, w4 = K->w == 4;
                uint8_t *w = o + ((size_t)r0 * (size_t)cols + (size_t)c) * ws;
                for (size_t r = 0; r < rn; r++, w += step) { KG_DEC_RUN(K, q0 + r, w, r, rn, step); if (r >= rn) break; KG_DEC_VALUE(K, q0 + r, w); }
                K->prev = prev; K->pd = pd; K->xp = xp;
            }
        }
        memcpy(o + (size_t)vb, rest->p + h, rest->n - (size_t)h);
    }
#undef KG_DEC_VALUE
#undef KG_DEC_RUN
    out->n = (size_t)vb + rest->n;
    rc = 0;
bad:
    free(C); free(DV); return rc;
}

/* RECORDS inverse: fields o[0..nout-1), rest o[nout-1] */
static int kg_rec_inv(const uint8_t *par, size_t plen, uint32_t nout, const kbuf *o, size_t maxs, kbuf *out) {
    size_t pi = 0; uint64_t P, h, cnt, nf, w[64], sum = 0;
    if (kg_getuv(par, plen, &pi, &P) || P < 2 || P > 4096 || kg_getuv(par, plen, &pi, &h) || kg_getuv(par, plen, &pi, &cnt)
        || kg_getuv(par, plen, &pi, &nf) || nf < 1 || nf > 64 || nout != nf + 1) return -1;
    for (uint64_t f = 0; f < nf; f++) { if (kg_getuv(par, plen, &pi, &w[f]) || w[f] < 1 || w[f] > P) return -1; sum += w[f]; }
    const kbuf *rest = &o[nf];
    if (pi != plen || sum != P || h > rest->n || cnt > maxs / P || cnt * P + rest->n > maxs) return -1;
    for (uint64_t f = 0; f < nf; f++) if (o[f].n != cnt * w[f]) return -1;
    if (kb_res(out, (size_t)(cnt * P) + rest->n + 16)) return -1;
    if (h) memcpy(out->p, rest->p, (size_t)h);
    uint8_t *b = out->p + h; size_t off = 0;
    for (uint64_t f = 0; f < nf; f++) {
        const size_t W = (size_t)w[f]; const uint8_t *s = o[f].p; uint8_t *d = b + off;
        if (W == 2) for (size_t q = 0; q < cnt; q++) memcpy(d + q * P, s + 2 * q, 2);
        else for (size_t q = 0; q < cnt; q++) memcpy(d + q * P, s + q * W, W);
        off += W;
    }
    if (rest->n > h) memcpy(b + cnt * P, rest->p + h, rest->n - (size_t)h);
    out->n = (size_t)(cnt * P) + rest->n;
    return 0;
}

/* ---- program builder ---- */
typedef struct { kbuf *s; int ns, cap; uint8_t *used; kbuf prog; int nodes; int nph_q, nph_np; } kgb;   /* nph: stream nph_q holds nph_np byte planes of integer residuals (native-leaf hint; 0 = none) */
static int kgb_new(kgb *g) {
    int ns = g->ns; if (ns >= KG_MAXSTREAMS) return -1;
    if (ns == g->cap) {
        int c = g->cap ? g->cap * 2 : 64; kbuf *q = realloc(g->s, (size_t)c * sizeof(kbuf)); uint8_t *u = realloc(g->used, (size_t)c);
        if (!q || !u) { if (q) g->s = q; if (u) g->used = u; return -1; }
        g->s = q; g->used = u; g->cap = c;
    }
    memset(&g->s[ns], 0, sizeof(kbuf)); g->used[ns] = 0; g->ns++; return ns;
}
/* record a node with inputs in[0..nin) and nout fresh outputs, returning the first output index */
static int kgb_node(kgb *g, uint8_t op, const int *in, int nin, int nout, const kbuf *par) {
    int first = g->ns;
    for (int q = 0; q < nout; q++) if (kgb_new(g) < 0) return -1;
    if (kb_byte(&g->prog, op) || kb_uv(&g->prog, (uint64_t)nin)) return -1;
    for (int q = 0; q < nin; q++) { if (kb_uv(&g->prog, (uint64_t)in[q])) return -1; g->used[in[q]] = 1; }
    if (kb_uv(&g->prog, (uint64_t)nout) || kb_uv(&g->prog, par ? par->n : 0) || (par && kb_put(&g->prog, par->p, par->n))) return -1;
    g->nodes++; return first;
}
static void kgb_free(kgb *g) { for (int q = 0; q < g->ns; q++) free(g->s[q].p); free(g->s); free(g->used); free(g->prog.p); }

/* concatenate streams idx[0..n) into one, freeing them */
static int kgb_concat(kgb *g, const int *idx, int n) {
    kbuf par = {0}; if (kb_uv(&par, (uint64_t)n)) return -1;
    for (int q = 0; q < n; q++) if (kb_uv(&par, g->s[idx[q]].n)) { free(par.p); return -1; }
    int o = kgb_node(g, KG_CONCAT, idx, n, 1, &par); free(par.p); if (o < 0) return -1;
    for (int q = 0; q < n; q++) { if (kb_put(&g->s[o], g->s[idx[q]].p, g->s[idx[q]].n)) return -1; free(g->s[idx[q]].p); memset(&g->s[idx[q]], 0, sizeof(kbuf)); }
    return o;
}

#ifndef KOLMO_ALIGNED_LEAVES
#define KOLMO_ALIGNED_LEAVES 0      /* 1: plane-aligned residual leaves at every mode (default build: opt-in only) */
#endif
/* order-0 entropy (bits) and the prefix-code bound (hbits) of a leaf, per 128 KiB chunk as Huffman codes them; with
 * np > 1, per chunk of each of np equal byte planes (plane-aligned leaves) */
static void kg_leaf_bounds(const uint8_t *p, size_t n, int np, double *pbits, double *phbits) {
    double bits = 0, hbits = 0; size_t L = n / (size_t)np;
    for (int b = 0; b < np; b++)
        for (size_t a = 0; a < L; a += 131072) {
            size_t m = L - a < 131072 ? L - a : 131072; uint32_t hc[256]; double e = 0; int nd = 0;
            kg_hist(p + (size_t)b * L + a, m, hc);
            for (int c = 0; c < 256; c++) if (hc[c]) { e -= (double)hc[c] * log2((double)hc[c] / (double)m); nd++; }
            bits += e; hbits += nd > 1 && e < (double)m ? (double)m : e;   /* a prefix code spends a whole bit per byte */
        }
    *pbits = bits; *phbits = hbits;
}

#ifndef KOLMO_F2_MASK
#define KOLMO_F2_MASK 5     /* format-2 leaves tried by the encoder: 1 per-plane (21), 4 zero-run (23). Bit 2 was Huffman
                             * then zstd (codec 22), removed with the library coders */
#endif
/* the leaf coders' choice for one sub-stream of a format-2 leaf (a byte plane, zero-run lengths, literals): the
 * block codec, Huffman, rANS (not at the fast settings; at hc only when 3% smaller than a non-rANS choice, as for
 * whole leaves) and (when allowed) the zero-run leaf; the smallest is kept. */
typedef struct { int codec, level, zr; } kgsel;
/* balanced (R_LZH at the fast levels) runs the format-2 trials only where a cheap estimate says they can win; eco,
 * hc and above try them on every leaf. Trying them everywhere made balanced 7-10x slower than rc2 on DEC64 float
 * arrays and wide CSVs (benchmark/rc3w2/regress/RESULTS.md has the gate designs measured and the choice):
 * - zero-run (23): leaves at most 1/KG_ZR_FAST_DIV non-zero (eco and up: at most half);
 * - per-plane (21): every leaf with planes;
 * - inside 21 and 23 the sub-streams skip Huffman when the block codec is already below Huffman's bound. */
#ifndef KG_ZR_FAST_DIV
#define KG_ZR_FAST_DIV 8
#endif
static size_t kg_sel_sub(codec_ctx *x, const void *ctx, const uint8_t *p, size_t n, uint8_t *out, size_t cap, int *pcc) {
    const kgsel *S = ctx; const int codec = S->codec, level = S->level;
    int cc = codec == C_CM || codec == C_STORE ? R_LZMA : codec; size_t z = 0;
    const int fastleaf = codec == R_LZH && level <= CZ_FAST_LEVEL;
    uint8_t *t = malloc(cap); if (!t) return 0;
    if (n >= 64) { const int w = x->no_warm; x->no_warm = 1; z = codec_compress(x, cc, level, p, n, out, cap); x->no_warm = w; }   /* a leaf: no KLZH2 warm-ups */
    if (!z) cc = C_STORE;
    if (codec == C_CM && level == 2 && n >= 64) {
        size_t cz = codec_compress(x, C_CM, level, p, n, t, cap);
        if (cz && (!z || cz < z)) { memcpy(out, t, cz); z = cz; cc = C_CM; if (cm_stream_tuned(t, cz)) x->used_cmt = 1; }
    }
    int tryhuf = n >= 64;
    if (fastleaf && tryhuf && z) {               /* balanced: no Huffman (nor Huffman then zstd) when the block codec is */
        double bits, hbits;                      /* already below Huffman's bound */
        kg_leaf_bounds(p, n, 1, &bits, &hbits);
        if ((double)z * 8 <= hbits) tryhuf = 0;
    }
    size_t hz = tryhuf ? kolmo_khuf_compress_chunks(p, n, t, cap) : 0;   /* khuf (written as 27) */
    if (hz && (!z || hz < z)) { memcpy(out, t, hz); z = hz; cc = C_KHUF; }
    if (!fastleaf && n >= 64) {
        size_t rz = rans_compress_all_x(p, n, t, cap, 1);
        if (rz && (!z || (codec == R_LZH && cc != C_RANS ? (uint64_t)rz * 100 <= (uint64_t)z * 97 : rz < z))) { memcpy(out, t, rz); z = rz; cc = C_RANS; }
    }
    if (S->zr && (KOLMO_F2_MASK & 4) && n >= 64 && zr_count_nonzero(p, n) * (fastleaf ? KG_ZR_FAST_DIV : 2) <= n) {
        kgsel S2 = *S; S2.zr = 0;
        size_t zz = zrun_compress(x, p, n, t, cap, kg_sel_sub, &S2);
        if (zz && (!z || zz < z)) { memcpy(out, t, zz); z = zz; cc = C_ZRUN; }
    }
    free(t);
    if (!z || z >= n) { if (cap < n) return 0; memcpy(out, p, n); z = n; cc = C_STORE; }
    *pcc = cc; return z;
}

/* serialize a built program: header, program, leaves (every unconsumed stream, in index order). Returns the payload
 * length, or 0 when it is not smaller than n or does not fit in cap. */
static size_t kg_serialize(codec_ctx *x, int codec, int level, kgb *g, size_t n, uint8_t *dst, size_t cap) {
    kbuf o = {0}; int nleaf = 0; size_t out = 0;
    for (int q = 0; q < g->ns; q++) nleaf += !g->used[q];
    if (kb_byte(&o, 'G') || kb_byte(&o, 1) || kb_uv(&o, (uint64_t)g->nodes) || kb_put(&o, g->prog.p, g->prog.n) || kb_uv(&o, (uint64_t)nleaf)) goto done;
    for (int q = 0; q < g->ns; q++) {
        if (g->used[q]) continue;
        kbuf *s = &g->s[q]; size_t zc = s->n + s->n / 8 + 1024; int cc = codec == C_CM || codec == C_STORE ? R_LZMA : codec;
        if (kb_uv(&o, (uint64_t)q) || kb_res(&o, 1 + 20 + zc)) goto done;
        size_t hp = o.n; o.n += 1;
        /* fast settings, large leaves: three 32 KiB samples decide between stored (no gain either way), Huffman only
         * (it matches or beats zstd -1: skewed bytes without repeats) and the block codec */
        int flat = 0, hufonly = 0, nohuf = 0;
        if (s->n >= (256u << 10) && cc == R_LZH && level <= CZ_FAST_LEVEL) {
            size_t zs = 0, hs = 0, sn = 32768; uint8_t *sb = o.p + o.n + 20;
            for (int q = 1; q <= 3; q++) {
                const uint8_t *sp = s->p + ((s->n / 4 * q - sn / 2) & ~(size_t)63);
                size_t a1 = codec_compress(x, R_LZH, 1, sp, sn, sb, zc), a2 = codec_compress(x, R_HUF, 0, sp, sn, sb, zc);
                zs += a1 && a1 < sn ? a1 : sn; hs += a2 && a2 < sn ? a2 : sn;
            }
            flat = zs * 100 >= 3 * sn * 99 && hs * 100 >= 3 * sn * 99;
            hufonly = !flat && hs * 100 <= zs * 97;
            nohuf = hs * 100 > zs * 110;                        /* Huffman a tenth behind on the samples: zstd alone */
            if (hufonly) {
                /* the three samples can all land in the busy part of a leaf that is mostly one byte value (a high
                 * byte plane that only a few columns use). Huffman cannot go below one bit per byte there, where
                 * zstd codes the runs for almost nothing: 164 KB against 3 KB on one plane (found by the E02C
                 * research harness). When one value fills half the leaf, both are tried. */
                uint32_t hc[256], top = 0; kg_hist(s->p, s->n, hc);
                for (int c = 0; c < 256; c++) if (hc[c] > top) top = hc[c];
                if ((uint64_t)top * 2 >= s->n) hufonly = 0;
            }
        }
        const int warm = x->no_warm; x->no_warm = 1;   /* a leaf: no KLZH2 warm-ups */
        size_t z = s->n >= 64 && !flat && !hufonly ? codec_compress(x, cc, level, s->p, s->n, o.p + o.n + 20, zc) : 0;
        x->no_warm = warm;
        /* ultra level 2 (maximum ratio): the leaf also tries context mixing and keeps it only when smaller than the
         * LZMA2 leaf. Smaller graph blocks (measured: -11% to -15% on integer series where the graph is chosen,
         * -2% over a mixed corpus), but such leaves decode at context-mixing speed, up to ~100x slower than LZMA2.
         * Default ultra keeps LZMA2 leaves. No format change: leaf codec 7 has always been valid. */
        if (codec == C_CM && level == 2 && s->n >= 64 && !flat) {
            uint8_t *cb = malloc(zc); size_t cz = cb ? codec_compress(x, C_CM, level, s->p, s->n, cb, zc) : 0;
            if (cz && (!z || cz < z)) { memcpy(o.p + o.n + 20, cb, cz); z = cz; cc = C_CM; if (cm_stream_tuned(cb, cz)) x->used_cmt = 1; }
            free(cb);
        }
        int tryh = s->n >= 64 && !flat, tryhuf = 1;
        const int fastleaf = codec == R_LZH && level <= CZ_FAST_LEVEL;   /* no rANS at these settings */
        /* opt-in (--native-leaf, --typed-huf; every mode when built with -DKOLMO_ALIGNED_LEAVES=1): integer residual
         * planes also try one run of entropy-coder chunks per plane (plane-aligned leaves, research R2/R3 and P2-E13 on
         * PR #7). Same leaf codec ids, read by every decoder of this container. Not a default: no file of the release
         * benchmark sets got smaller in any mode (research/STACK-AUDIT.md) */
        const int np = q == g->nph_q ? g->nph_np : 1;
        /* format 2: default at hc (zstd above the fast levels), the one mode where they still gained on top of codecs
         * 21-23 (benchmark/rc3/format2/RESULTS.md); fast, eco and max gained nothing more from them */
        const int al = (KOLMO_ALIGNED_LEAVES || x->aligned_leaf || x->native_leaf || (!x->no_f2 && codec == R_LZH && level > CZ_FAST_LEVEL)) && np > 1 && s->n % (size_t)np == 0;
        if (tryh && z && nohuf && fastleaf) tryh = 0;
        else if (tryh && z) {                                 /* Huffman cannot beat the order-0 entropy: skip when z is below it */
            double bits, hbits;                               /* per 128 KiB chunk, as Huffman codes them */
            kg_leaf_bounds(s->p, s->n, 1, &bits, &hbits);
            if (al) { double ab, ah; kg_leaf_bounds(s->p, s->n, np, &ab, &ah); if (ab < bits) bits = ab; if (ah < hbits) hbits = ah; }
            if ((double)z * 8 <= bits) tryh = 0;
            tryhuf = (double)z * 8 > hbits && !nohuf;         /* (rANS below is bounded by the entropy alone) */
        }
        if (tryh && (tryhuf || !fastleaf)) {   /* Huffman only, when smaller (skewed bytes without repeats) */
            uint8_t *hb = malloc(zc); size_t hz = hb && tryhuf ? codec_compress(x, R_HUF, 0, s->p, s->n, hb, zc) : 0;
            if (hz && (!z || hz < z)) { memcpy(o.p + o.n + 20, hb, hz); z = hz; cc = R_HUF; }
            hz = hb && tryhuf && al ? leaf_compress_planes(C_KHUF, s->p, s->n, np, hb, zc) : 0;   /* khuf chunks, plane by plane (27) */
            if (hz && (!z || hz < z)) { memcpy(o.p + o.n + 20, hb, hz); z = hz; cc = R_HUF; }
            int slow = !fastleaf;                                                           /* rANS at hc/max/ultra only */
            /* rANS decodes about four times slower than Huffman or the LZ coder (R_LZH: KLZH2) at this point: at hc (fast reads) it
             * must be at least 3% smaller to be taken; max and ultra take any gain (and so does rANS over rANS) */
#define KG_RANS_TAKES(R) ((R) && (!z || (codec == R_LZH && cc != C_RANS ? (uint64_t)(R) * 100 <= (uint64_t)z * 97 : (R) < z)))
            size_t rz = hb && slow ? codec_compress(x, C_RANS, 0, s->p, s->n, hb, zc) : 0;   /* rANS: whole-bit loss of Huffman */
            if (KG_RANS_TAKES(rz)) { memcpy(o.p + o.n + 20, hb, rz); z = rz; cc = C_RANS; }
            rz = hb && slow && al ? leaf_compress_planes(C_RANS, s->p, s->n, np, hb, zc) : 0;
            if (KG_RANS_TAKES(rz)) { memcpy(o.p + o.n + 20, hb, rz); z = rz; cc = C_RANS; }
#undef KG_RANS_TAKES
            free(hb);
        }
        if (x->native_leaf && g->nph_np && q == g->nph_q && s->n >= 64) {   /* opt-in (balanced): native plane-context leaf,
                                                                             * kept only when smaller than the choice above */
            uint8_t *nb = malloc(np_bound(s->n)); size_t nz = nb ? np_compress(x, s->p, s->n, g->nph_np, nb, np_bound(s->n)) : 0;
            if (nz && nz <= zc && nz < s->n && (!z || nz < z)) { memcpy(o.p + o.n + 20, nb, nz); z = nz; cc = C_NPLANE; x->used_native_leaf = 1; }
            free(nb);
        }
        if (KOLMO_F2_MASK && !x->no_f2 && s->n >= 64 && !flat) {
            /* format 2: the leaf as per-plane leaves (integer residual planes) or as zero runs and literals; each kept
             * only when smaller than the choice above */
            kgsel S = {codec, level, 1}; uint8_t *fb = malloc(zc); size_t fz;
            if (fb && (KOLMO_F2_MASK & 1) && np > 1 && s->n % (size_t)np == 0 && (fz = planes_compress(x, np, s->p, s->n, fb, zc, kg_sel_sub, &S)) && (!z || fz < z)) {
                memcpy(o.p + o.n + 20, fb, fz); z = fz; cc = C_PLANES; x->used_f2 = 1;
            }
            if (fb && (KOLMO_F2_MASK & 4) && zr_count_nonzero(s->p, s->n) * (fastleaf ? KG_ZR_FAST_DIV : 2) <= s->n) {
                kgsel S2 = S; S2.zr = 0;
                if ((fz = zrun_compress(x, s->p, s->n, fb, zc, kg_sel_sub, &S2)) && (!z || fz < z)) { memcpy(o.p + o.n + 20, fb, fz); z = fz; cc = C_ZRUN; x->used_f2 = 1; }
            }
            free(fb);
        }
        if (!z || z >= s->n) { cc = C_STORE; z = s->n; if (z) memcpy(o.p + o.n + 20, s->p, z); }
        o.p[hp] = codec_wire(x, cc);
        uint8_t hdr[20]; size_t hn = 0;
        for (uint64_t v = s->n;; v >>= 7) { hdr[hn++] = (uint8_t)(v | (v >= 128 ? 128 : 0)); if (v < 128) break; }
        for (uint64_t v = z;; v >>= 7) { hdr[hn++] = (uint8_t)(v | (v >= 128 ? 128 : 0)); if (v < 128) break; }
        memmove(o.p + o.n + hn, o.p + o.n + 20, z); memcpy(o.p + o.n, hdr, hn); o.n += hn + z;
    }
    if (o.n < cap && o.n < n) { memcpy(dst, o.p, o.n); out = o.n; }
done:
    free(o.p); return out;
}

/* Delimited numeric table: FIELDS, then DECIMAL on each mostly-numeric column, then one CONCAT per stream kind.
 * The encoder fuses the nodes: each field is scanned once and written straight to its column's final streams (the
 * intermediate column texts exist only in the decoder). Writes the payload to dst; returns its length, or 0 when the
 * graph does not apply or does not fit. */
typedef struct { kbuf tag, sc, mt, tx, raw; int64_t prev; uint8_t num, pred; } kgcol;
static inline uint8_t *kg_uvw(uint8_t *q, uint64_t v) { while (v >= 128) { *q++ = (uint8_t)(v | 128); v >>= 7; } *q++ = (uint8_t)v; return q; }
static size_t kg_encode_table(codec_ctx *x, int codec, int level, const uint8_t *src, size_t n, uint8_t d, uint8_t sep,
                              uint8_t *dst, size_t cap) {
    if (n < 64) return 0;
    uint32_t k = 1;                                            /* field count of the second line (the first may be a header) */
    { const uint8_t *e = memchr(src, '\n', n), *a = e && (size_t)(e - src) + 1 < n ? e + 1 : src;
      const uint8_t *b = memchr(a, '\n', n - (size_t)(a - src)); if (!b) b = src + n;
      for (const uint8_t *q = a; q < b; q++) k += *q == d; }
    if (k < 2 || k > 60000) return 0;
    size_t out = 0, lines = 0, last = 0, rows = 0, i = 0; int fin = src[n - 1] == '\n';
    kgcol *C = calloc(k, sizeof(kgcol)); size_t *fs = malloc((k + 1) * sizeof(size_t)); kbuf irr = {0}, shape = {0};
    kgb g = {0};
    if (!C || !fs) goto done;
    /* classify columns and pick each predictor on the first lines */
    { size_t *vals = calloc(k, sizeof(size_t)), *nums = calloc(k, sizeof(size_t)), *c0 = calloc(k, sizeof(size_t)), *c1 = calloc(k, sizeof(size_t));
      int64_t *pv = calloc(k, sizeof(int64_t));
      if (!vals || !nums || !c0 || !c1 || !pv) { free(vals); free(nums); free(c0); free(c1); free(pv); goto done; }
      size_t j0 = 0; int seen = 0;
      /* about 256K fields, as runs of 16 consecutive lines spread over the block (delta costs counted inside a run) */
      size_t lim = 262144 / k < 16 ? 16 : 262144 / k; if (lim > 4096) lim = 4096;
      if (!(codec == R_LZH && level <= CZ_FAST_LEVEL)) lim = 4096;           /* slower settings: up to 4096 lines */
      size_t l0 = 0; { const uint8_t *e0 = memchr(src, '\n', n); l0 = e0 ? (size_t)(e0 - src) + 1 : n; }
      size_t est = n / (l0 ? l0 : 1), runs = (lim + 15) / 16, skip = est > lim ? (est - lim) / runs : 0; int rl = 0;
      while (j0 < n && seen < (int)lim) {
          if (rl == 16) { rl = 0; for (size_t q = 0; q < skip && j0 < n; q++) { const uint8_t *e = memchr(src + j0, '\n', n - j0); j0 = e ? (size_t)(e - src) + 1 : n; } if (j0 >= n) break; }
          const uint8_t *e = memchr(src + j0, '\n', n - j0); size_t end = e ? (size_t)(e - src) : n, a = j0; uint32_t j = 0;
          uint32_t f = 1; for (size_t q = j0; q < end; q++) f += src[q] == d;
          if (f == k) for (;; j++) {
              size_t bq = a; while (bq < end && src[bq] != d) bq++;
              int64_t m; uint8_t sc; vals[j]++;
              if (bq == a) nums[j]++;
              else if (kg_num(src + a, bq - a, sep, &m, &sc)) {
                  nums[j]++; uint64_t z0 = kg_zz(m), z1 = kg_zz((int64_t)((uint64_t)m - (uint64_t)pv[j])); pv[j] = m;
                  if (rl) { c0[j] += 1 + (z0 >= 128) + (z0 >= 16384) + (z0 >= 2097152); c1[j] += 1 + (z1 >= 128) + (z1 >= 16384) + (z1 >= 2097152); }
              }
              if (bq >= end) break; a = bq + 1;
          }
          seen++; rl++; j0 = end + 1;
      }
      for (uint32_t j = 0; j < k; j++) { C[j].num = vals[j] && nums[j] * 100 >= vals[j] * 60; C[j].pred = c1[j] <= c0[j]; }
      free(vals); free(nums); free(c0); free(c1); free(pv); }
    {   size_t nl = 1; for (const uint8_t *q = src, *e; (e = memchr(q, '\n', n - (size_t)(q - src))); q = e + 1) nl++;
        for (uint32_t j = 0; j < k; j++) if (C[j].num && (kb_res(&C[j].tag, nl) || kb_res(&C[j].sc, nl) || kb_res(&C[j].mt, 16))) goto done; }
    /* one pass: fields straight to their streams */
    while (i < n) {
        const uint8_t *e = memchr(src + i, '\n', n - i); size_t end = e ? (size_t)(e - src) : n;
        uint32_t f = 0; fs[f++] = i;
        {   const uint8_t *q = src + i, *qe = src + end; const uint64_t dd = 0x0101010101010101ull * d;
            for (; q + 8 <= qe && f <= k; q += 8) {           /* eight bytes at a time: the bytes equal to the delimiter */
                uint64_t w; memcpy(&w, q, 8); w = kg_le64(w) ^ dd;
                uint64_t hit = ~(((w & 0x7f7f7f7f7f7f7f7full) + 0x7f7f7f7f7f7f7f7full) | w | 0x7f7f7f7f7f7f7f7full);
                for (; hit; hit &= hit - 1) { if (f > k) break; fs[f++] = (size_t)(q - src) + ((size_t)__builtin_ctzll(hit) >> 3) + 1; }
            }
            for (; q < qe; q++) if (*q == d) { if (f > k) break; fs[f++] = (size_t)(q - src) + 1; }
        }
        if (f == k) {
            fs[k] = end + 1;
            for (uint32_t j = 0; j < k; j++) {
                kgcol *c = &C[j]; const uint8_t *v = src + fs[j]; size_t l = fs[j + 1] - 1 - fs[j];
                if (!c->num) { if (kb_put(&c->raw, v, l) || kb_byte(&c->raw, '\n')) goto done; continue; }
                int64_t m; uint8_t sc;
                if (c->mt.cap - c->mt.n < 10 && kb_res(&c->mt, 10)) goto done;   /* tags and scales were reserved above */
                if (!l) c->tag.p[c->tag.n++] = 0;
                else if (kg_num(v, l, sep, &m, &sc)) {
                    c->tag.p[c->tag.n++] = 1; c->sc.p[c->sc.n++] = sc;
                    uint8_t *q = kg_uvw(c->mt.p + c->mt.n, kg_zz(c->pred ? (int64_t)((uint64_t)m - (uint64_t)c->prev) : m));
                    c->mt.n = (size_t)(q - c->mt.p); c->prev = m;
                } else { c->tag.p[c->tag.n++] = 2; if (kb_put(&c->tx, v, l) || kb_byte(&c->tx, '\n')) goto done; }
            }
            rows++;
        } else if (kb_uv(&irr, lines - last) || kb_uv(&irr, end - i) || kb_put(&irr, src + i, end - i)) goto done;
        else last = lines;
        lines++; i = end + 1;
    }
    if (!rows || kb_uv(&shape, lines) || kb_byte(&shape, (uint8_t)fin) || kb_put(&shape, irr.p, irr.n)) goto done;
    /* the program: FIELDS, DECIMAL per numeric column, CONCAT per stream kind (column streams stay virtual) */
    if (kgb_new(&g) != 0) goto done;
    { kbuf par = {0}; kb_byte(&par, d); kb_uv(&par, k);
      int first = kgb_node(&g, KG_FIELDS, (int[]){0}, 1, (int)k + 1, &par); free(par.p); if (first != 1) goto done; }
    g.s[1] = shape; memset(&shape, 0, sizeof shape);
    int *lists = malloc(sizeof(int) * k * 5); if (!lists) goto done;
    int *tg = lists, *scs = lists + k, *mts = lists + 2 * k, *txs = lists + 3 * k, *raws = lists + 4 * k, nt = 0, nraw = 0;
    for (uint32_t j = 0; j < k; j++) {
        int c = 2 + (int)j;
        if (!C[j].num) { g.s[c] = C[j].raw; memset(&C[j].raw, 0, sizeof(kbuf)); raws[nraw++] = c; continue; }
        kbuf par = {0}; kb_byte(&par, sep); kb_byte(&par, C[j].pred);
        int o = kgb_node(&g, KG_DECIMAL, &c, 1, 4, &par); free(par.p); if (o < 0) { free(lists); goto done; }
        g.s[o] = C[j].tag; g.s[o + 1] = C[j].sc; g.s[o + 2] = C[j].mt; g.s[o + 3] = C[j].tx;
        memset(&C[j].tag, 0, sizeof(kbuf)); memset(&C[j].sc, 0, sizeof(kbuf)); memset(&C[j].mt, 0, sizeof(kbuf)); memset(&C[j].tx, 0, sizeof(kbuf));
        tg[nt] = o; scs[nt] = o + 1; mts[nt] = o + 2; txs[nt] = o + 3; nt++;
    }
    if ((nt && (kgb_concat(&g, tg, nt) < 0 || kgb_concat(&g, scs, nt) < 0 || kgb_concat(&g, mts, nt) < 0 || kgb_concat(&g, txs, nt) < 0))
        || (nraw && kgb_concat(&g, raws, nraw) < 0)) { free(lists); goto done; }
    free(lists);
    out = kg_serialize(x, codec, level, &g, n, dst, cap);
done:
    if (C) for (uint32_t j = 0; j < k; j++) { free(C[j].tag.p); free(C[j].sc.p); free(C[j].mt.p); free(C[j].tx.p); free(C[j].raw.p); }
    free(C); free(fs); free(irr.p); free(shape.p);
    kgb_free(&g);
    return out;
}

/* Integer array: one INT node. The width w and head length h come from the planner; the order, signedness, gcd and
 * output width are chosen here for the block. Returns the payload length, or 0 when the graph does not apply. */
static uint64_t kg_gcd(uint64_t a, uint64_t b) { while (b) { uint64_t t = a % b; a = b; b = t; } return a; }
static int kg_bw(uint64_t z) { return z < 256 ? 1 : z < 65536 ? 2 : z < 4294967296ull ? 4 : 8; }
#ifndef KOLMO_FORCE_GENERIC_INT_FWD
#include "graph_fwd.c"
#endif
/* choose signedness and order on a sample (16 runs of 1024 consecutive values) by the summed bit length of the
 * residuals, the sample's gcd taken into account; returns the estimated bits per value */
static double kg_num_choose_n(const uint8_t *a, size_t cnt, int w, int *bo, int *bs, size_t nruns) {
#ifndef KOLMO_FORCE_GENERIC_INT_FWD
    if (w == 2 || w == 4 || w == 8) return kgf_num_choose_n(a, cnt, w, bo, bs, nruns);
#endif
    size_t runs = cnt > 16384 ? nruns : 1, rl = cnt > 16384 ? 1024 : cnt, tot = 0; double bcost = 1e300;
    for (int sg = (w == 8); sg <= 1; sg++) for (int ord = 0; ord <= 2; ord++) {
        uint64_t g = 0; int64_t mn = INT64_MAX; double cost = 0; tot = 0;
        for (int pass = 0; pass < 2; pass++) for (size_t r = 0; r < runs; r++) {
            const uint8_t *b = a + (cnt - rl) / (runs > 1 ? runs - 1 : 1) * r * (size_t)w; uint64_t v1 = 0, v2 = 0;
            for (size_t q = 0; q < rl; q++) {
                uint64_t v = kg_ld(b + q * w, w, sg), z;
                if (ord == 0) {
                    if (!pass) { if ((int64_t)v < mn) mn = (int64_t)v; continue; }
                    z = v - (uint64_t)mn; if (g > 1) z /= g;           /* (a division only where there is a common factor) */
                } else if ((int)q < ord) { v2 = v1; v1 = v; continue; }
                else {
                    int64_t d = (int64_t)(v - (ord == 1 ? v1 : 2 * v1 - v2));
                    if (!pass) { uint64_t r0 = d < 0 ? (uint64_t)0 - (uint64_t)d : (uint64_t)d; if (g != 1) g = kg_gcd(r0, g); v2 = v1; v1 = v; continue; }
                    z = kg_zz(g > 1 ? d / (int64_t)g : d);
                }
                cost += z ? 65 - __builtin_clzll(z) : 1; tot++;
                v2 = v1; v1 = v;
            }
            if (!pass && ord == 0 && r + 1 == runs) for (size_t r2 = 0; r2 < runs; r2++) {   /* gcd of v - min */
                const uint8_t *b2 = a + (cnt - rl) / (runs > 1 ? runs - 1 : 1) * r2 * (size_t)w;
                for (size_t q = 0; q < rl && g != 1; q++) g = kg_gcd(kg_ld(b2 + q * w, w, sg) - (uint64_t)mn, g);
            }
        }
        if (tot && cost / tot < bcost) { bcost = cost / tot; *bo = ord; *bs = sg; }
    }
    return bcost;
}
static double kg_num_choose(const uint8_t *a, size_t cnt, int w, int *bo, int *bs) { return kg_num_choose_n(a, cnt, w, bo, bs, 16); }
static size_t kg_encode_num(codec_ctx *x, int codec, int level, const uint8_t *src, size_t n, int w, size_t h,
                            uint8_t *dst, size_t cap) {
    if (h > n || (n - h) / (size_t)w < 16 || (w != 2 && w != 4 && w != 8)) return 0;
    size_t cnt = (n - h) / (size_t)w, out = 0; const uint8_t *a = src + h;
    int bo = 0, bs = 1; kg_num_choose(a, cnt, w, &bo, &bs);
    /* the chosen predictor over the whole block: bias (order 0), exact gcd, largest residual */
    uint64_t bg = 0, bbias = 0, bmax = 0;
#ifndef KOLMO_FORCE_GENERIC_INT_FWD
    kgf_scan(a, cnt, w, bs, bo, &bbias, &bg, &bmax);
#else
    {   uint64_t v1 = 0, v2 = 0; int64_t mn = INT64_MAX;
        if (bo == 0) { for (size_t q = 0; q < cnt; q++) { int64_t v = (int64_t)kg_ld(a + q * w, w, bs); if (v < mn) mn = v; } bbias = (uint64_t)mn; }
        for (size_t q = 0; q < cnt; q++) {
            uint64_t v = kg_ld(a + q * w, w, bs), r;
            if (bo == 0) r = v - bbias;
            else if ((int)q < bo) { v2 = v1; v1 = v; continue; }
            else { int64_t d = (int64_t)(v - (bo == 1 ? v1 : 2 * v1 - v2)); r = d < 0 ? (uint64_t)0 - (uint64_t)d : (uint64_t)d; }
            if (bg != 1) bg = kg_gcd(r, bg);
            v2 = v1; v1 = v;
        }
        if (!bg) bg = 1;
        v1 = v2 = 0;
        for (size_t q = 0; q < cnt; q++) {
            uint64_t v = kg_ld(a + q * w, w, bs), z;
            if (bo == 0) z = (v - bbias) / bg;
            else if ((int)q < bo) { v2 = v1; v1 = v; continue; }
            else z = kg_zz((int64_t)(v - (bo == 1 ? v1 : 2 * v1 - v2)) / (int64_t)bg);
            if (z > bmax) bmax = z;
            v2 = v1; v1 = v;
        }
    }
#endif
    int ow = kg_bw(bmax), pln = ow > 1; size_t m = cnt - (size_t)bo;
    kgb g = {0}; kbuf par = {0};
    if (kgb_new(&g) != 0) goto done;
    kb_byte(&par, (uint8_t)w); kb_byte(&par, (uint8_t)(bs | bo << 1 | pln << 3)); kb_byte(&par, (uint8_t)ow);
    kb_uv(&par, h); kb_uv(&par, cnt); kb_uv(&par, bg); kb_uv(&par, kg_zz((int64_t)bbias));
    for (int q = 0; q < bo; q++) kb_uv(&par, kg_zz((int64_t)kg_ld(a + (size_t)q * w, w, bs)));
    if (!par.p) goto done;
    int o = kgb_node(&g, KG_INT, (int[]){0}, 1, 2, &par); if (o != 1) goto done;
    g.nph_q = 1; g.nph_np = pln ? ow : 1;                                   /* stream 1: ow byte planes of residuals */
    if (kb_res(&g.s[1], m * (size_t)ow + 1) || kb_res(&g.s[2], n - cnt * (size_t)w + 1)) goto done;
    {   uint8_t *r = g.s[1].p;
#ifndef KOLMO_FORCE_GENERIC_INT_FWD
        kgf_write(a, cnt, w, bs, bo, bbias, bg, ow, r);
#else
        uint64_t v1 = 0, v2 = 0;
        for (size_t q = 0; q < cnt; q++) {
            uint64_t v = kg_ld(a + q * w, w, bs), z;
            if ((int)q < bo) { v2 = v1; v1 = v; continue; }
            z = bo == 0 ? (v - bbias) / bg : kg_zz((int64_t)(v - (bo == 1 ? v1 : 2 * v1 - v2)) / (int64_t)bg);
            size_t i = q - (size_t)bo;
            if (pln) for (int b = 0; b < ow; b++) r[(size_t)b * m + i] = (uint8_t)(z >> (8 * b));
            else r[i] = (uint8_t)z;
            v2 = v1; v1 = v;
        }
#endif
        g.s[1].n = m * (size_t)ow;
        kb_put(&g.s[2], src, h); kb_put(&g.s[2], a + cnt * (size_t)w, n - h - cnt * (size_t)w); }
    out = kg_serialize(x, codec, level, &g, n, dst, cap);
done:
    free(par.p); kgb_free(&g); return out;
}

/* Float array: one FLOAT node, each byte plane its own leaf (mantissa planes usually end up stored). */
static size_t kg_encode_float(codec_ctx *x, int codec, int level, const uint8_t *src, size_t n, int w, size_t h,
                              uint8_t *dst, size_t cap) {
    if (h > n || (n - h) / (size_t)w < 16 || (w != 2 && w != 4 && w != 8)) return 0;
    size_t cnt = (n - h) / (size_t)w, out = 0; const uint8_t *a = src + h; const int bits = 8 * w;
    kgb g = {0}; kbuf par = {0};
    if (kgb_new(&g) != 0) goto done;
    kb_byte(&par, (uint8_t)w); kb_uv(&par, h); kb_uv(&par, cnt); if (!par.p) goto done;
    int o = kgb_node(&g, KG_FLOAT, (int[]){0}, 1, w + 1, &par); if (o != 1) goto done;
    for (int b = 0; b < w; b++) if (kb_res(&g.s[1 + b], cnt + 1)) goto done;
    if (kb_res(&g.s[1 + w], n - cnt * (size_t)w + 1)) goto done;
    if (w == 4) {                                             /* float32: the common case */
        uint8_t *p0 = g.s[1].p, *p1 = g.s[2].p, *p2 = g.s[3].p, *p3 = g.s[4].p;
        for (size_t q = 0; q < cnt; q++) {
            uint32_t v = (uint32_t)a[q * 4] | (uint32_t)a[q * 4 + 1] << 8 | (uint32_t)a[q * 4 + 2] << 16 | (uint32_t)a[q * 4 + 3] << 24;
            v = (v << 1) | (v >> 31); p0[q] = (uint8_t)v; p1[q] = (uint8_t)(v >> 8); p2[q] = (uint8_t)(v >> 16); p3[q] = (uint8_t)(v >> 24);
        }
    } else if (w == 2) {                                       /* bf16 / fp16 */
        uint8_t *p0 = g.s[1].p, *p1 = g.s[2].p;
        for (size_t q = 0; q < cnt; q++) { unsigned v = (unsigned)a[q * 2] | (unsigned)a[q * 2 + 1] << 8; v = ((v << 1) | (v >> 15)) & 0xffff; p0[q] = (uint8_t)v; p1[q] = (uint8_t)(v >> 8); }
    } else for (size_t q = 0; q < cnt; q++) {
        uint64_t v = 0; for (int b = 0; b < w; b++) v |= (uint64_t)a[q * w + b] << (8 * b);
        v = (v << 1) | (v >> (bits - 1)); if (bits < 64) v &= ((uint64_t)1 << bits) - 1;
        for (int b = 0; b < w; b++) g.s[1 + b].p[q] = (uint8_t)(v >> (8 * b));
    }
    for (int b = 0; b < w; b++) g.s[1 + b].n = cnt;
    kb_put(&g.s[1 + w], src, h); kb_put(&g.s[1 + w], a + cnt * (size_t)w, n - h - cnt * (size_t)w);
    out = kg_serialize(x, codec, level, &g, n, dst, cap);
done:
    free(par.p); kgb_free(&g); return out;
}

/* Float words <-> byte planes with the word rotated left one bit (the sign below the exponent, so the exponent fills
 * the top plane), the FLOAT node's layout. NEON on arm64 for 2- and 4-byte words; the C loop is the reference. */
#if KOLMO_NEON
#include <arm_neon.h>
#endif
/* plane b alone, as kg_rot_split writes it: byte b of each word shifted up one bit, the top bit of byte b - 1 (of the
 * last byte for plane 0) below it */
static void kg_rot_plane(const uint8_t *a, size_t cnt, int w, int b, uint8_t *o) {
    const int c = (b + w - 1) % w;
    for (size_t q = 0; q < cnt; q++) o[q] = (uint8_t)(a[q * (size_t)w + (size_t)b] << 1 | a[q * (size_t)w + (size_t)c] >> 7);
}
static void kg_rot_split(const uint8_t *a, size_t cnt, int w, uint8_t *pl) {
    size_t q = 0;
#if KOLMO_NEON
    if (!kolmo_force_c && w == 2) {
        for (; q + 16 <= cnt; q += 16) {
            uint8x16x2_t v = vld2q_u8(a + 2 * q);
            vst1q_u8(pl + q, vsriq_n_u8(vshlq_n_u8(v.val[0], 1), v.val[1], 7));
            vst1q_u8(pl + cnt + q, vsriq_n_u8(vshlq_n_u8(v.val[1], 1), v.val[0], 7));
        }
    } else if (!kolmo_force_c && w == 4) {
        for (; q + 16 <= cnt; q += 16) {
            uint8x16x4_t v = vld4q_u8(a + 4 * q);
            vst1q_u8(pl + q, vsriq_n_u8(vshlq_n_u8(v.val[0], 1), v.val[3], 7));
            vst1q_u8(pl + cnt + q, vsriq_n_u8(vshlq_n_u8(v.val[1], 1), v.val[0], 7));
            vst1q_u8(pl + 2 * cnt + q, vsriq_n_u8(vshlq_n_u8(v.val[2], 1), v.val[1], 7));
            vst1q_u8(pl + 3 * cnt + q, vsriq_n_u8(vshlq_n_u8(v.val[3], 1), v.val[2], 7));
        }
    }
#endif
    if (w == 4) {
        for (; q < cnt; q++) {
            uint32_t v; memcpy(&v, a + q * 4, 4); v = (v << 1) | (v >> 31);
            pl[q] = (uint8_t)v; pl[cnt + q] = (uint8_t)(v >> 8); pl[2 * cnt + q] = (uint8_t)(v >> 16); pl[3 * cnt + q] = (uint8_t)(v >> 24);
        }
    } else if (w == 2) {
        for (; q < cnt; q++) { uint16_t v; memcpy(&v, a + q * 2, 2); v = (uint16_t)((v << 1) | (v >> 15)); pl[q] = (uint8_t)v; pl[cnt + q] = (uint8_t)(v >> 8); }
    } else for (; q < cnt; q++) {
        uint64_t v; memcpy(&v, a + q * 8, 8); v = (v << 1) | (v >> 63);
        for (int b = 0; b < 8; b++) pl[(size_t)b * cnt + q] = (uint8_t)(v >> (8 * b));
    }
}
static void kg_rot_merge(const uint8_t *const *L, size_t cnt, int w, uint8_t *o) {
    size_t q = 0;
#if KOLMO_NEON
    if (!kolmo_force_c && w == 2) {
        for (; q + 16 <= cnt; q += 16) {
            uint8x16_t p0 = vld1q_u8(L[0] + q), p1 = vld1q_u8(L[1] + q); uint8x16x2_t v;
            v.val[0] = vsliq_n_u8(vshrq_n_u8(p0, 1), p1, 7); v.val[1] = vsliq_n_u8(vshrq_n_u8(p1, 1), p0, 7);
            vst2q_u8(o + 2 * q, v);
        }
    } else if (!kolmo_force_c && w == 4) {
        for (; q + 16 <= cnt; q += 16) {
            uint8x16_t p0 = vld1q_u8(L[0] + q), p1 = vld1q_u8(L[1] + q), p2 = vld1q_u8(L[2] + q), p3 = vld1q_u8(L[3] + q); uint8x16x4_t v;
            v.val[0] = vsliq_n_u8(vshrq_n_u8(p0, 1), p1, 7); v.val[1] = vsliq_n_u8(vshrq_n_u8(p1, 1), p2, 7);
            v.val[2] = vsliq_n_u8(vshrq_n_u8(p2, 1), p3, 7); v.val[3] = vsliq_n_u8(vshrq_n_u8(p3, 1), p0, 7);
            vst4q_u8(o + 4 * q, v);
        }
    }
#endif
    if (w == 2) {
        for (; q < cnt; q++) { uint16_t u = (uint16_t)(L[0][q] | L[1][q] << 8); u = (uint16_t)((u >> 1) | (u << 15)); memcpy(o + 2 * q, &u, 2); }
    } else if (w == 4) {
        for (; q < cnt; q++) {
            uint32_t u = (uint32_t)L[0][q] | (uint32_t)L[1][q] << 8 | (uint32_t)L[2][q] << 16 | (uint32_t)L[3][q] << 24;
            u = (u >> 1) | (u << 31); memcpy(o + 4 * q, &u, 4);
        }
    } else for (; q < cnt; q++) {
        uint64_t u = 0; for (int b = 0; b < 8; b++) u |= (uint64_t)L[b][q] << (8 * b);
        u = (u >> 1) | (u << 63); memcpy(o + 8 * q, &u, 8);
    }
}

/* RECORDS (levels 3 and up, GGUF quantised blocks: plan/meta.c mt_q_layout gives the field widths fw[0..nf)): each field
 * of every block together, so that the scales are coded beside scales and the quants beside quants. fl bit 0: a 2-byte
 * field (fp16 scales) is split further by a FLOAT node (exponent plane apart). h: head bytes before the first block. */
static size_t kg_encode_rec(codec_ctx *x, int codec, int level, const uint8_t *src, size_t n, const uint8_t *fw, int nf, size_t h,
                            int fl, uint8_t *dst, size_t cap) {
    size_t P = 0; for (int f = 0; f < nf; f++) P += fw[f];
    if (nf < 1 || nf > 64 || P < 2 || P > 4096 || h > n || (n - h) / P < 16) return 0;
    const size_t cnt = (n - h) / P; const uint8_t *a = src + h; size_t out = 0;
    kgb g = {0}; kbuf par = {0};
    if (kgb_new(&g) != 0) goto done;
    kb_uv(&par, P); kb_uv(&par, h); kb_uv(&par, cnt); kb_uv(&par, (uint64_t)nf);
    for (int f = 0; f < nf; f++) kb_uv(&par, fw[f]);
    if (!par.p) goto done;
    if (kgb_node(&g, KG_RECORDS, (int[]){0}, 1, nf + 1, &par) != 1) goto done;
    size_t off = 0;
    for (int f = 0; f < nf; f++) {
        const size_t W = fw[f]; kbuf *o = &g.s[1 + f]; if (kb_res(o, cnt * W + 1)) goto done;
        for (size_t q = 0; q < cnt; q++) memcpy(o->p + q * W, a + q * P + off, W);
        o->n = cnt * W; off += W;
    }
    if (kb_put(&g.s[1 + nf], src, h) || kb_put(&g.s[1 + nf], a + cnt * P, n - h - cnt * P)) goto done;
    if (fl & 1) for (int f = 0; f < nf; f++) {
        if (fw[f] != 2) continue;
        kbuf fp = {0}; kb_byte(&fp, 2); kb_uv(&fp, 0); kb_uv(&fp, cnt);
        int q = fp.p ? kgb_node(&g, KG_FLOAT, (int[]){1 + f}, 1, 3, &fp) : -1; free(fp.p); if (q < 0) goto done;
        if (kb_res(&g.s[q], 2 * cnt + 1)) goto done;
        uint8_t *pl = g.s[q].p; kg_rot_split(g.s[1 + f].p, cnt, 2, pl);   /* both planes in one buffer: move the second */
        if (kb_put(&g.s[q + 1], pl + cnt, cnt)) goto done;
        g.s[q].n = cnt; free(g.s[1 + f].p); memset(&g.s[1 + f], 0, sizeof(kbuf));
    }
    out = kg_serialize(x, codec, level, &g, n, dst, cap);
done:
    free(par.p); kgb_free(&g); return out;
}

/* Level 1 (fastest), a tensor whose element type the file declares (plan/meta.c): the same program as kg_encode_float
 * (w = 2, 4 or 8: one FLOAT node, the exponent alone in the top plane), or no node at all (w = 0: 8-bit integers and
 * quantised blocks, the block as one leaf), with leaves chosen for speed: Huffman (khuf, codec 27) where a sample of
 * the leaf says it gains at least 3%, stored otherwise. No LZ pass, no rANS: on weights the mantissa planes are noise
 * and the exponent plane is skewed bytes without repeats (ZipNN's byte grouping). The frame is an ordinary graph
 * block, read by every decoder of this container. Returns the payload length, or 0 when it is not smaller than n. */
static int kg_fast_huf(const uint8_t *p, size_t n) {     /* 1: a sample's order-0 entropy is under 7.75 bits */
    if (n < 4096) return 0;
    uint32_t c[256] = {0}; const size_t run = 1024, k = n / run < 32 ? n / run : 32, step = (n - run) / (k > 1 ? k - 1 : 1);
    for (size_t q = 0; q < k; q++) { const uint8_t *s = p + (k > 1 ? q * step : 0); for (size_t i = 0; i < run; i++) c[s[i]]++; }
    const double m = (double)(k * run); double e = 0;
    for (int b = 0; b < 256; b++) if (c[b]) e -= c[b] * log2(c[b] / m);
    return e < 7.75 * m;
}
static size_t kg_fast_leaf(codec_ctx *x, uint32_t id, const uint8_t *p, size_t n, uint8_t *dst, size_t o, size_t cap) {
    uint8_t hdr[32]; size_t hn = 0, z = 0; int cc = C_STORE;
    if (cap < o + 32 + n) return 0;
    for (uint64_t v = id;; v >>= 7) { hdr[hn++] = (uint8_t)(v | (v >= 128 ? 128 : 0)); if (v < 128) break; }
    if (kg_fast_huf(p, n) && (z = codec_compress(x, R_HUF, 0, p, n, dst + o + 32, cap - o - 32)) && z < n) cc = R_HUF;
    else { z = n; cc = C_STORE; }
    hdr[hn++] = (uint8_t)codec_wire(x, cc);
    for (uint64_t v = n;; v >>= 7) { hdr[hn++] = (uint8_t)(v | (v >= 128 ? 128 : 0)); if (v < 128) break; }
    for (uint64_t v = z;; v >>= 7) { hdr[hn++] = (uint8_t)(v | (v >= 128 ? 128 : 0)); if (v < 128) break; }
    if (cc == C_STORE) { if (n) memcpy(dst + o + hn, p, n); }
    else memmove(dst + o + hn, dst + o + 32, z);
    memcpy(dst + o, hdr, hn);
    return hn + z;
}
static size_t kg_encode_fast(codec_ctx *x, const uint8_t *src, size_t n, int w, size_t h, uint8_t *dst, size_t cap, uint8_t *scr, size_t scap) {
    if (n < 4096 || cap < 64) return 0;
    if (w != 0 && w != 2 && w != 4 && w != 8) return 0;
    size_t o = 0, cnt = 0;
    dst[o++] = 'G'; dst[o++] = 1;
    if (!w) {                                                 /* no node: stream 0 is the one leaf */
        dst[o++] = 0; dst[o++] = 1;
        size_t z = kg_fast_leaf(x, 0, src, n, dst, o, cap); if (!z) return 0;
        o += z; return o < n ? o : 0;
    }
    if (h > n || (n - h) / (size_t)w < 16) return 0;
    cnt = (n - h) / (size_t)w;
    uint8_t par[32]; size_t pn = 0; par[pn++] = (uint8_t)w;
    for (uint64_t v = h;; v >>= 7) { par[pn++] = (uint8_t)(v | (v >= 128 ? 128 : 0)); if (v < 128) break; }
    for (uint64_t v = cnt;; v >>= 7) { par[pn++] = (uint8_t)(v | (v >= 128 ? 128 : 0)); if (v < 128) break; }
    dst[o++] = 1;                                             /* one node: FLOAT, input 0, w + 1 outputs, parameters */
    dst[o++] = KG_FLOAT; dst[o++] = 1; dst[o++] = 0; dst[o++] = (uint8_t)(w + 1); dst[o++] = (uint8_t)pn;
    memcpy(dst + o, par, pn); o += pn;
    dst[o++] = (uint8_t)(w + 1);                              /* leaves: the w planes, then the rest */
    /* the planes: all at once in the caller's buffer when it fits (levels 1-2); else one plane at a time in a buffer
     * of one plane (level 2's coding as a candidate at 3 and up, core/blocks.c: a quarter of the block for float32) */
    const int whole = scr && scap >= (size_t)w * cnt;
    uint8_t *pl = whole ? scr : malloc(cnt + 1); if (!pl) return 0;
    const uint8_t *a = src + h;
    if (whole) kg_rot_split(a, cnt, w, pl);
    size_t r = 0;
    for (int b = 0; b < w; b++) {
        if (!whole) kg_rot_plane(a, cnt, w, b, pl);
        size_t z = kg_fast_leaf(x, (uint32_t)(1 + b), whole ? pl + (size_t)b * cnt : pl, cnt, dst, o, cap); if (!z) goto fail; o += z;
    }
    {                                                         /* the rest: the head and the bytes past the last element */
        const size_t tl = n - h - cnt * (size_t)w; uint8_t rest[16 + 8]; size_t rn = 0;
        uint8_t *rb = h + tl <= sizeof rest ? rest : malloc(h + tl + 1); if (!rb) goto fail;
        memcpy(rb, src, h); memcpy(rb + h, a + cnt * (size_t)w, tl); rn = h + tl;
        size_t z = kg_fast_leaf(x, (uint32_t)(1 + w), rb, rn, dst, o, cap);
        if (rb != rest) free(rb);
        if (!z) goto fail;
        o += z;
    }
    r = o < n ? o : 0;
fail:
    if (pl != scr) free(pl);
    return r;
}

/* Decimal test: the integer m with m / 10^e bit-equal to the value, when there is one below 2^51 in magnitude. */
static inline uint64_t kg_ldv(const uint8_t *p, int f32) { if (f32) { uint32_t v; memcpy(&v, p, 4); return v; } return kg_ld64(p); }
/* the same for a binary32 value: (float)(m / 10^e), the division in binary64 */
static inline int kg_dec_fit32(uint32_t bits, double P, int64_t *m) {
    float fv; memcpy(&fv, &bits, 4);
    double x = (double)fv * P;
    if (!(fabs(x) < 2147483648.0)) return 0;
    double r = (x + 6755399441055744.0) - 6755399441055744.0;
    int64_t k = (int64_t)r; float back = (float)((double)k / P); uint32_t bb; memcpy(&bb, &back, 4);
    if (bb != bits) return 0;
    *m = k; return 1;
}
static inline int kg_dec_fit(uint64_t bits, double P, int64_t *m);
static inline int kg_dec_fitv(uint64_t bits, double P, int64_t *m, int f32) { return f32 ? kg_dec_fit32((uint32_t)bits, P, m) : kg_dec_fit(bits, P, m); }
static inline int kg_dec_fit(uint64_t bits, double P, int64_t *m) {
    double v; memcpy(&v, &bits, 8);
    double x = v * P;
    if (!(fabs(x) < 2251799813685248.0)) return 0;                         /* also rejects NaN and infinities */
    double r = (x + 6755399441055744.0) - 6755399441055744.0;              /* round to nearest, valid below 2^51 */
    int64_t k = (int64_t)r;
    if (kg_dbits((double)k / P) != bits) return 0;                         /* -0.0 fails here: 0 / P is +0.0 */
    *m = k; return 1;
}
#define KG_DEC_SAMPLE 1024       /* values per column that choose its exponent */
#define KG_DEC_ESEARCH 16        /* exponents tried: 0 .. 15 */
#define KG_DEC_RUN 4096          /* layout 1: values per segment */
#define KG_DEC_MINSPAN 64        /* layout 1: shortest array worth a segment */
#define KG_DEC_XFLOAT 1024       /* exceptions from which they are split into byte planes by a FLOAT node */
/* One column or segment (rn values, `step` bytes apart): the exponent with the lowest estimated cost on a sample and
 * the most common pattern that fails. *ok of the *seen sampled values (the missing pattern left out) are decimal. */
static void kg_dec_sample(const uint8_t *base, size_t step, size_t rn, int f32, uint8_t *pe, uint8_t *pfl, uint64_t *pmiss, uint32_t *pok, uint32_t *pseen) {
    const size_t sn = rn < KG_DEC_SAMPLE ? rn : KG_DEC_SAMPLE;
    uint32_t hist[KG_DEC_ESEARCH + 1] = {0}; double mx[KG_DEC_ESEARCH] = {0}; uint64_t cand = 0, vote = 0;
    for (size_t k = 0; k < sn; k++) {
        uint64_t bits = kg_ldv(base + (size_t)((uint64_t)k * rn / sn) * step, f32); int64_t m; int e = 0;
        if (f32 ? ((bits >> 23) & 0xff) == 0xff : ((bits >> 52) & 0x7ff) == 0x7ff) e = f32 ? 10 : KG_DEC_ESEARCH;   /* NaN and infinity fit no exponent */
        else while (e < (f32 ? 10 : KG_DEC_ESEARCH) && !kg_dec_fitv(bits, KG_P10[e], &m, f32)) e++;
        if (f32 && e == 10) e = KG_DEC_ESEARCH;
        hist[e]++;
        if (e == KG_DEC_ESEARCH) { if (!vote) { cand = bits; vote = 1; } else if (cand == bits) vote++; else vote--; }
        else { double v; if (f32) { float fv; uint32_t u = (uint32_t)bits; memcpy(&fv, &u, 4); v = fv; } else memcpy(&v, &bits, 8); v = fabs(v); if (v > mx[e]) mx[e] = v; }
    }
    uint32_t nm = 0;                                         /* how often the candidate really occurs */
    if (vote) for (size_t k = 0; k < sn; k++) nm += kg_ldv(base + (size_t)((uint64_t)k * rn / sn) * step, f32) == cand;
    if (nm * 16 < hist[KG_DEC_ESEARCH] || nm < 2) nm = 0;
    *pfl = nm ? 2 : 0; *pmiss = nm ? cand : 0;
    double bc = 1e300, top = 0; uint32_t pass = 0; int be = 0;
    for (int e = 0; e < KG_DEC_ESEARCH; e++) {               /* values that fit at e: those whose smallest exponent is <= e */
        pass += hist[e]; if (mx[e] > top) top = mx[e];
        double mag = top * KG_P10[e], by = mag < 1 ? 1 : ceil((log2(mag) + 2) / 8); if (by > 8) by = 8;
        double cost = (double)(sn - pass - nm) * 9 + (double)pass * by + (double)nm * 0.1;
        if (pass && cost < bc) { bc = cost; be = e; }
    }
    *pe = (uint8_t)be;
    uint32_t ok = 0; for (int e = 0; e <= be; e++) ok += hist[e];
    *pok = ok; *pseen = (uint32_t)sn - nm;
}
/* One column or segment into its tags t[0..rn) and plane bytes at q0. col is scratch for 2 * rn values. Returns the
 * flags to add (1 delta, 16 | 1 second difference), or -1 when memory ran out. */
static inline int kg_int_plaus(uint64_t b) { return (b >> 47) == 0 || (b >> 47) == 0x1ffff; }   /* an int64 below 2^47 in magnitude */
/* Order-0 size in bits of the byte planes of n values (the planes that any reaches). */
static double kg_planes_h0(const uint64_t *z, size_t n, uint64_t any) {
    double bits = 0;
    for (int b = 0; b < 8 && (any >> (8 * b)); b++) {
        uint32_t hc[256] = {0}; for (size_t r = 0; r < n; r++) hc[(z[r] >> (8 * b)) & 255]++;
        for (int c = 0; c < 256; c++) if (hc[c]) bits -= (double)hc[c] * log2((double)hc[c] / (double)n);
    }
    return bits;
}
static int kg_dec_code(const uint8_t *p, size_t step, size_t rn, int e, int hasm, uint64_t miss, int isint, int f32, uint8_t *t, uint8_t **pln, size_t q0,
                       uint64_t *col, kbuf *exc, uint64_t *all, kbuf *dict, uint32_t *pnd, codec_ctx *x, int tc) {
    const double P = KG_P10[e]; size_t k = 0; uint64_t prev = 0, pd = 0, any = 0; double bp = 0, bd = 0, b2 = 0;
    for (size_t r = 0; r < rn; r++, p += step) {
        uint64_t bits = kg_ldv(p, f32); int64_t m;
        if (isint ? (m = f32 ? (int64_t)(int32_t)(uint32_t)bits : (int64_t)bits, f32 || kg_int_plaus(bits)) : kg_dec_fitv(bits, P, &m, f32)) {
            t[r] = 0; col[k++] = (uint64_t)m;
            const uint64_t dl = (uint64_t)m - prev, zp = kg_zz(m), zd = kg_zz((int64_t)dl), z2 = kg_zz((int64_t)(dl - pd)); prev = (uint64_t)m; pd = dl;
            bp += 64 - __builtin_clzll(zp | 1); bd += 64 - __builtin_clzll(zd | 1); b2 += 64 - __builtin_clzll(z2 | 1);
        } else if (hasm && bits == miss) t[r] = 1;
        else { t[r] = 2; if (kb_put(exc, p, f32 ? 4 : 8)) return -1; }
    }
    uint64_t *zs = col + rn;                                 /* the residuals, one per row, then plane by plane */
    /* the second difference where it is 5% shorter again (running totals, steady trends) */
    const int ord2 = b2 < 0.95 * (bd < bp ? bd : bp), delta = ord2 || bd < bp * 0.95; size_t q = q0; k = 0; prev = 0; pd = 0;
    for (size_t r = 0; r < rn; r++) {
        uint64_t z = 0;
        if (!t[r]) { uint64_t m = col[k++]; const uint64_t dl = m - prev; z = kg_zz((int64_t)(ord2 ? dl - pd : delta ? dl : m)); prev = m; pd = dl; }
        any |= z; zs[r] = z;
    }
    /* A column of few distinct values whose residuals spread over more byte planes than an index needs is coded as
     * indices into its sorted values: one small number where the value's bytes fall in several planes. */
    *pnd = 0; size_t cnd = 0;
    const int wpl = (71 - __builtin_clzll(any | 1)) / 8;     /* planes the residuals reach */
    const int slowtier = tc != R_LZH;                       /* the fast settings take only a dictionary that saves a byte plane */
    if (k >= KG_DEC_MINDICT && (slowtier || wpl >= 2)) {
        /* 64 values across the column, hashed into 64 bits: more than 34 bits set (about 48 distinct values) ends it */
        uint64_t seen = 0; const size_t st_ = (k - 1) / 63;
        for (int i = 0; i < 64; i++) seen |= (uint64_t)1 << ((col[(size_t)i * st_] * 0x9E3779B97F4A7C15ull) >> 58);
        if (__builtin_popcountll(seen) <= 34) {
            uint64_t *D = col + 2 * rn; size_t nd = 0; const size_t cap_ = slowtier ? KG_DEC_MAXDICT : 1024, lim = k / 8 < cap_ ? k / 8 : cap_;   /* (building it is the cost) */
            for (size_t i = 0; i < k && nd <= lim; i++) {
                const int64_t v = (int64_t)col[i]; size_t lo = 0, hi = nd;
                if (i && col[i] == col[i - 1]) continue;
                while (lo < hi) { size_t mid = (lo + hi) / 2; if ((int64_t)D[mid] < v) lo = mid + 1; else hi = mid; }
                if (lo < nd && (int64_t)D[lo] == v) continue;
                if (nd == lim) { nd = lim + 1; break; }
                memmove(D + lo + 1, D + lo, (nd - lo) * 8); D[lo] = (uint64_t)v; nd++;
            }
            if (nd && nd <= lim && ((nd <= 256 ? 1 : 2) < wpl || (slowtier && nd <= 256))) cnd = nd;
        }
    }
    int isdict = 0;
    if (cnd) {                                               /* the candidate dictionary: indices against residuals, by the order-0 size of their planes */
        const uint64_t *D = col + 2 * rn; uint64_t *zi = col + 2 * rn + KG_DEC_MAXDICT + 2, anyi = 0; size_t kk = 0;
        for (size_t r = 0; r < rn; r++) {
            uint64_t z = 0;
            if (!t[r]) { const int64_t v = (int64_t)col[kk++]; size_t lo = 0, hi = cnd; while (lo < hi) { size_t mid = (lo + hi) / 2; if ((int64_t)D[mid] < v) lo = mid + 1; else hi = mid; } z = lo; }
            anyi |= z; zi[r] = z;
        }
        double hr = kg_planes_h0(zs, rn, any), hi_ = kg_planes_h0(zi, rn, anyi) + 64.0 * (double)cnd + 160;   /* bits; eight bytes a dictionary entry and the stream's header */
        if (slowtier && cnd <= 256 && hi_ >= 0.9 * hr && rn >= 512) {    /* a one-byte index that order 0 does not prefer: a column of
                                                              * repeated values keeps its repeats as an index and loses
                                                              * them as differences, which only the coder that follows
                                                              * sees. Up to 16384 rows from the middle, coded both ways. */
            const size_t sn = rn < 16384 ? rn : 16384, so = (rn - sn) / 2; const int wr = (71 - __builtin_clzll(any | 1)) / 8;
            const size_t cap = codec_bound(tc, sn * (size_t)wr) + 64; uint8_t *tb = malloc(sn * (size_t)wr + cap);
            if (tb) {
                for (int b2_ = 0; b2_ < wr; b2_++) for (size_t r = 0; r < sn; r++) tb[(size_t)b2_ * sn + r] = (uint8_t)(zs[so + r] >> (8 * b2_));
                size_t za = codec_compress(x, tc, tc == R_LZH ? 1 : 9, tb, sn * (size_t)wr, tb + sn * (size_t)wr, cap);
                for (size_t r = 0; r < sn; r++) tb[r] = (uint8_t)zi[so + r];
                size_t zb = codec_compress(x, tc, tc == R_LZH ? 1 : 9, tb, sn, tb + sn * (size_t)wr, cap);
                if (!za) za = sn * (size_t)wr;
                if (!zb) zb = sn;
                const double f = (double)rn / (double)sn; hr = (double)za * 8 * f; hi_ = (double)zb * 8 * f + 64.0 * (double)cnd + 160;
                free(tb);
            }
        }
        if (hi_ < 0.9 * hr) {
            if (kb_res(dict, cnd * 8)) return -1;
            for (size_t i = 0; i < cnd; i++) { uint64_t dv = i ? D[i] - D[i - 1] : kg_zz((int64_t)D[0]); memcpy(dict->p + dict->n, &dv, 8); dict->n += 8; }
            zs = zi; any = anyi; isdict = 1; *pnd = (uint32_t)cnd;
        }
    }
    for (int b = 0; b < 8; b++) {                            /* only the planes this column reaches are extracted */
        uint8_t *o = pln[b] + q;
        if (!(any >> (8 * b))) { memset(o, 0, rn); continue; }
        for (size_t r = 0; r < rn; r++) o[r] = (uint8_t)(zs[r] >> (8 * b));
    }
    *all |= any; return isdict ? 32 : delta | (ord2 ? 16 : 0);
}
/* A word that can be an ordinary double: zero, NaN or infinity, or a magnitude between 2^-64 and 2^64. Text, small
 * integers and doubles read at the wrong byte alignment mostly fail it, at the cost of one comparison. */
/* the same for a binary32 word: zero, NaN or infinity, or a magnitude between 2^-40 and 2^40 */
static inline int kg_f32_plaus(uint32_t b) { unsigned ex = (b >> 23) & 0xff; return ex == 0xff || b == 0 || ex - 87u < 80u; }
static inline int kg_dec_plaus(uint64_t b) { unsigned ex = (unsigned)(b >> 52) & 0x7ff; return ex == 0x7ff || b == 0 || ex - 959u < 128u; }
/* 16 words at each of the 8 byte alignments from p (136 readable bytes): the alignment + 1 at which they are decimal
 * doubles (at least 12 decimal or NaN, at least 4 of them not zero), 9 + the alignment at which they are small
 * int64 values, 17 + the alignment (0-3) at which 32 four-byte words are decimal binary32 values, or 0. */
static int kg_dec_probe(const uint8_t *p) {
    int best = 0, bk = -1;
    for (int k = 0; k < 8; k++) {
        int pl = 0; for (int i = 0; i < 16; i++) pl += kg_dec_plaus(kg_ld64(p + k + 8 * i));
        if (pl < 14) continue;
        int fit = 0, nz = 0;
        for (int i = 0; i < 16; i++) {
            uint64_t bits = kg_ld64(p + k + 8 * i); int64_t m; int e = 0;
            if (((bits >> 52) & 0x7ff) == 0x7ff) { fit++; nz++; continue; }
            while (e < KG_DEC_ESEARCH && !kg_dec_fit(bits, KG_P10[e], &m)) e++;
            if (e < KG_DEC_ESEARCH) { fit++; nz += bits != 0; }
        }
        if (fit >= 12 && nz >= 4 && fit > best) { best = fit; bk = k; }
    }
    if (bk >= 0) return bk + 1;
    best = 0;                                                /* not doubles (tried first: 1.0 read two bytes off looks like an integer) */
    for (int k = 0; k < 8; k++) {                            /* small int64 values: 14 of 16, at least 6 not zero and 4 different */
        /* below 2^32 in magnitude at this alignment and not one byte later. Doubles with short mantissas read a
         * few bytes off also have zero high bytes, but they keep them one byte later; an integer's low byte lands
         * in the high byte of the word before it. */
        int pl = 0, nz = 0, p1 = 0;
        for (int i = 0; i < 16; i++) { uint64_t b = kg_ld64(p + k + 8 * i); pl += (b >> 32) == 0 || (b >> 32) == 0xffffffffu; nz += b != 0; }
        if (pl < 14 || nz < 6 || pl <= best) continue;
        for (int i = 0; i < 15; i++) { uint64_t b = kg_ld64(p + k + 1 + 8 * i); p1 += (b >> 32) == 0 || (b >> 32) == 0xffffffffu; }
        if (p1 < 13) { best = pl; bk = k + 8; }
    }
    if (bk >= 0) return bk + 1;                              /* 9 .. 16: integers at alignment bk - 8 */
    best = 0;
    for (int k = 0; k < 4; k++) {                            /* binary32 decimals: 32 words, 28 plausible, 24 decimal or NaN, 8 not zero */
        int pl = 0, fit = 0, nz = 0;
        for (int i = 0; i < 32; i++) pl += kg_f32_plaus((uint32_t)kg_ldv(p + k + 4 * i, 1));
        if (pl < 28) continue;
        for (int i = 0; i < 32; i++) {
            uint32_t bits = (uint32_t)kg_ldv(p + k + 4 * i, 1); int64_t m; int e = 0;
            if (((bits >> 23) & 0xff) == 0xff) { fit++; nz++; continue; }
            while (e < 8 && !kg_dec_fit32(bits, KG_P10[e], &m)) e++;
            if (e < 8) { fit++; nz += bits != 0; }
        }
        if (fit >= 24 && nz >= 8 && fit > best) { best = fit; bk = k + 16; }
    }
    return bk + 1;                                           /* 17 .. 20: binary32 at alignment bk - 16 */
}
typedef struct { size_t off; uint32_t n; uint8_t e, fl; uint64_t miss;  uint32_t nd; } kgseg;   /* fl & 8: 4-byte words */
#define KG_DEC_F32 ((size_t)1 << 30)   /* added to cols: a table of binary32 values */
/* Binary64 values that were written in decimal: one DEC64 node. cols > 0: a table of rows of cols values after h
 * bytes (layout 0). cols == 0: the block is searched for arrays of doubles at any byte alignment (layout 1); each
 * is cut into segments that choose their own exponent, so columns stored one after the other keep their own scale,
 * and everything else stays as plain bytes. Returns 0 when the values are not decimal, or the payload is not smaller. */
static size_t kg_encode_dec64(codec_ctx *x, int codec, int level, const uint8_t *src, size_t n, size_t cols, size_t h,
                              uint8_t *dst, size_t cap) {
    const int tf32 = (cols & KG_DEC_F32) != 0; cols &= ~KG_DEC_F32; const size_t tw = tf32 ? 4 : 8;
    if (h > n || cols > KG_DEC_MAXCOLS || n < 512) return 0;
    const int segs = !cols; size_t out = 0, cnt = 0, rows = 0, nseg = 0, segcap = 0, maxrn = 0, vbytes = 0; int any32 = tf32;
    kgb g = {0}; kbuf par = {0}, exc = {0}, dic = {0}; kgseg *S = NULL;
    uint8_t *tags = NULL, *pln[8] = {0}; uint64_t *col = NULL, all = 0;
    if (segs) {
        /* find the arrays: probe for an alignment, walk back to the array's first word, then forward while the words
         * stay plausible doubles. A failed probe doubles the step (up to 4 KiB): the walk back recovers the start. */
        size_t pos = 0, stepb = 64, prevend = 0;
        while (pos + 136 <= n) {
            int k1 = kg_dec_probe(src + pos);
            if (!k1) { pos += stepb; if (stepb < 4096) stepb *= 2; continue; }
            stepb = 64;
            const int f32 = k1 > 16, isint = !f32 && k1 > 8; k1 -= f32 ? 16 : isint ? 8 : 0;
            const size_t W = f32 ? 4 : 8;
#define KG_PL(q_) (f32 ? kg_f32_plaus((uint32_t)kg_ldv(q_, 1)) : isint ? kg_int_plaus(kg_ld64(q_)) : kg_dec_plaus(kg_ld64(q_)))
            size_t s0 = pos + (size_t)k1 - 1, e0;
            while (s0 >= prevend + W && KG_PL(src + s0 - W)) s0 -= W;
            for (e0 = s0;;) {
                size_t left = (n - e0) / W, m = left < 64 ? left : 64, pl = 0; if (!m) break;
                for (size_t i = 0; i < m; i++) pl += (size_t)KG_PL(src + e0 + W * i);
                if (pl * 16 >= m * 15) { e0 += m * W; continue; }
                size_t i = 0; while (i < m && KG_PL(src + e0 + W * i)) i++;
                e0 += i * W; break;
            }
#undef KG_PL
            size_t nv = (e0 - s0) / W;
            if (nv < KG_DEC_MINSPAN || e0 <= pos) { pos += 64; continue; }
            for (size_t v = 0; v < nv;) {                    /* segments of KG_DEC_RUN values; a short remainder joins the last */
                size_t rn = nv - v < KG_DEC_RUN + KG_DEC_MINSPAN ? nv - v : KG_DEC_RUN;
                uint8_t e = 0, fl = 4; uint64_t miss = 0; uint32_t ok = 1, seen = 1;
                if (!isint) kg_dec_sample(src + s0 + v * W, W, rn, f32, &e, &fl, &miss, &ok, &seen);
                if (ok && ok * 2 >= seen && nseg < KG_DEC_MAXCOLS) {   /* mostly decimal; other runs stay plain bytes */
                    if (nseg == segcap) { segcap = segcap ? segcap * 2 : 64; kgseg *q = realloc(S, segcap * sizeof(kgseg)); if (!q) goto done; S = q; }
                    S[nseg++] = (kgseg){s0 + v * W, (uint32_t)rn, e, (uint8_t)(fl | (f32 ? 8 : 0)), miss}; cnt += rn; vbytes += rn * W; any32 |= f32; if (rn > maxrn) maxrn = rn;
                }
                v += rn;
            }
            pos = prevend = e0;
        }
        if (!nseg || vbytes * 8 < n) goto done;               /* under an eighth of the block is decimal values */
    } else {
        rows = (n - h) / tw / cols; cnt = rows * cols; maxrn = rows; nseg = cols; vbytes = cnt * tw;
        if (cnt < 64) goto done;
        S = malloc(cols * sizeof(kgseg)); if (!S) goto done;
        uint64_t good = 0, seen = 0;
        for (size_t c = 0; c < cols; c++) {
            uint32_t ok, sn; S[c].off = h + c * tw; S[c].n = (uint32_t)rows;
            kg_dec_sample(src + S[c].off, cols * tw, rows, tf32, &S[c].e, &S[c].fl, &S[c].miss, &ok, &sn);
            if (tf32) S[c].fl |= 8;
            good += ok; seen += sn;
        }
        if (good * 4 < seen || !good) goto done;             /* under a quarter of the present values are decimal */
    }
    tags = malloc(cnt + 1); col = malloc((maxrn + 1) * 24 + (KG_DEC_MAXDICT + 2) * 8);
    for (int b = 0; b < 8; b++) pln[b] = malloc(cnt + 1);
    if (!tags || !col || !pln[0] || !pln[1] || !pln[2] || !pln[3] || !pln[4] || !pln[5] || !pln[6] || !pln[7]) goto done;
    for (size_t c = 0, q0 = 0; c < nseg; c++) {
        const size_t W = S[c].fl & 8 ? 4 : 8;
        uint32_t nd = 0;
        int d = kg_dec_code(src + S[c].off, segs ? W : cols * W, S[c].n, S[c].e, S[c].fl & 2, S[c].miss, S[c].fl & 4, S[c].fl & 8, tags + q0, pln, q0, col, &exc, &all, &dic, &nd, x, codec == R_LZH && level <= CZ_FAST_LEVEL ? R_LZH : codec == R_SPEED ? R_LZH : C_BSC5);   /* trial codec of the DEC64 dictionary test: codec 5 keeps rc2's decisions */
        if (d < 0) goto done;
        S[c].fl |= (uint8_t)d; S[c].nd = nd; q0 += S[c].n;
    }
    {   const int np = (71 - __builtin_clzll(all | 1)) / 8;        /* bytes the largest residual needs */
        if (kgb_new(&g) != 0) goto done;
        const int hd = dic.n > 0;                                  /* layout bit 1: a dictionary stream follows the exceptions */
        kb_byte(&par, (uint8_t)(segs | (hd ? 2 : 0))); if (!segs) { kb_uv(&par, h); kb_uv(&par, rows); }
        kb_uv(&par, nseg); kb_byte(&par, (uint8_t)np);
        for (size_t c = 0; c < nseg; c++) {
            if (segs) { kb_uv(&par, S[c].off - (c ? S[c - 1].off + (size_t)S[c - 1].n * (S[c - 1].fl & 8 ? 4 : 8) : 0)); kb_uv(&par, S[c].n); }
            kb_byte(&par, S[c].e); kb_byte(&par, S[c].fl); if (S[c].fl & 2) kb_put(&par, &S[c].miss, 8);
            if (S[c].fl & 32) kb_uv(&par, S[c].nd);
        }
        if (!par.p || kb_res(&par, 1)) goto done;
        if (kgb_node(&g, KG_DEC64, (int[]){0}, 1, np + 3 + hd, &par) != 1) goto done;
        g.s[1].p = tags; g.s[1].n = cnt; g.s[1].cap = cnt + 1; tags = NULL;
        for (int b = 0; b < np; b++) { g.s[2 + b].p = pln[b]; g.s[2 + b].n = cnt; g.s[2 + b].cap = cnt + 1; pln[b] = NULL; }
        g.s[2 + np] = exc; memset(&exc, 0, sizeof exc);
        if (hd) { g.s[3 + np] = dic; memset(&dic, 0, sizeof dic); }
        kbuf *rest = &g.s[3 + np + hd];
        if (kb_res(rest, n - vbytes + 1)) goto done;
        if (segs) {
            size_t at = 0;
            for (size_t c = 0; c < nseg; c++) { kb_put(rest, src + at, S[c].off - at); at = S[c].off + (size_t)S[c].n * (S[c].fl & 8 ? 4 : 8); }
            kb_put(rest, src + at, n - at);
        } else { kb_put(rest, src, h); kb_put(rest, src + h + vbytes, n - h - vbytes); }
        const size_t xn = any32 ? 0 : g.s[2 + np].n / 8;       /* (exceptions of mixed or 4-byte width stay one stream) */
        if (xn >= KG_DEC_XFLOAT) {                                /* many exceptions: a FLOAT node splits them into byte planes */
            kbuf fp = {0}; kb_byte(&fp, 8); kb_uv(&fp, 0); kb_uv(&fp, xn);
            int f = fp.p ? kgb_node(&g, KG_FLOAT, (int[]){2 + np}, 1, 9, &fp) : -1; free(fp.p); if (f < 0) goto done;
            for (int b = 0; b < 8; b++) if (kb_res(&g.s[f + b], xn + 1)) goto done;
            const uint8_t *xs = g.s[2 + np].p;
            for (size_t q = 0; q < xn; q++) {
                uint64_t v = kg_ld64(xs + q * 8); v = (v << 1) | (v >> 63);
                for (int b = 0; b < 8; b++) g.s[f + b].p[q] = (uint8_t)(v >> (8 * b));
            }
            for (int b = 0; b < 8; b++) g.s[f + b].n = xn;
            free(g.s[2 + np].p); memset(&g.s[2 + np], 0, sizeof(kbuf));
        }
        out = kg_serialize(x, codec, level, &g, n, dst, cap);
    }
done:
    free(S); free(tags); free(col); for (int b = 0; b < 8; b++) free(pln[b]);
    free(par.p); free(exc.p); free(dic.p); kgb_free(&g); return out;
}

/* ---- IMG8 ---- */
static inline uint8_t kg_med(int a, int b, int c) {       /* median of a, b, a + b - c, branch-free */
    int mx = a > b ? a : b, mn = a < b ? a : b, g = a + b - c; g = g < mn ? mn : g; return (uint8_t)(g > mx ? mx : g);
}
static inline uint8_t kg_zz8(uint8_t d) { int8_t v = (int8_t)d; return (uint8_t)(((unsigned)v << 1) ^ (unsigned)(v >> 7)); }
static inline uint8_t kg_unzz8(uint8_t z) { return (uint8_t)((z >> 1) ^ (uint8_t)-(int)(z & 1)); }
/* rows of W bytes, channel step C: row 0 predicts from the left, later rows from above for the first C bytes and from
 * the median of left, above and left + above - above-left after that */
static void kg_img8_fwd(const uint8_t *p, size_t m, size_t W, unsigned C, uint8_t *r) {
#if KOLMO_NEON
#if KOLMO_NEON
    if (!kolmo_force_c && kolmo_img8_fwd_neon(p, m, W, C, r)) return;
#endif
    size_t x = 0;
    for (; x < C && x < m; x++) r[x] = kg_zz8(p[x]);
    for (; x < W && x < m; x++) r[x] = kg_zz8((uint8_t)(p[x] - p[x - C]));
    for (size_t y = W; y + W <= m; y += W) {
        const uint8_t *q = p + y, *u = q - W; uint8_t *o = r + y;
        for (x = 0; x < C; x++) o[x] = kg_zz8((uint8_t)(q[x] - u[x]));
        for (; x < W; x++) o[x] = kg_zz8((uint8_t)(q[x] - kg_med(q[x - C], u[x], u[x - C])));
    }
}
static void kg_img8_back(const uint8_t *r, size_t m, size_t W, unsigned C, uint8_t *p) {
#if KOLMO_NEON
    if (!kolmo_force_c && kolmo_img8_back_neon(r, m, W, C, p)) return;
#endif
    size_t x = 0;
    for (; x < C && x < m; x++) p[x] = kg_unzz8(r[x]);
    for (; x < W && x < m; x++) p[x] = (uint8_t)(p[x - C] + kg_unzz8(r[x]));
    for (size_t y = W; y + W <= m; y += W) {
        uint8_t *q = p + y; const uint8_t *u = q - W, *o = r + y;
        for (x = 0; x < C; x++) q[x] = (uint8_t)(u[x] + kg_unzz8(o[x]));
        for (; x < W; x++) q[x] = (uint8_t)(kg_med(q[x - C], u[x], u[x - C]) + kg_unzz8(o[x]));
    }
#else
    KOLMO_K->med8_fwd(p, m, W, C, r);     /* reference: kolmo_med8_fwd_c (src/algo/predict.c); SIMD in src/arch */
}
static void kg_img8_back(const uint8_t *r, size_t m, size_t W, unsigned C, uint8_t *p) {
    KOLMO_K->med8_inv(r, m, W, C, p);     /* reference: kolmo_med8_inv_c (src/algo/predict.c); SIMD in src/arch */
#endif
}
static int kg_img8_inv(const uint8_t *par, size_t plen, const kbuf *res, const kbuf *rest, size_t maxs, kbuf *out) {
    size_t pi = 0; uint64_t W, h; if (kg_getuv(par, plen, &pi, &W) || pi >= plen) return -1;
    unsigned C = par[pi++]; if (kg_getuv(par, plen, &pi, &h) || pi != plen || C < 1 || C > 4 || W < C || W > (1u << 26) || h > rest->n) return -1;
    size_t m = res->n; if (m % W || m + rest->n > maxs) return -1;
    if (kb_res(out, m + rest->n + 16)) return -1;
    if (h) memcpy(out->p, rest->p, (size_t)h);
    kg_img8_back(res->p, m, (size_t)W, C, out->p + h);
    memcpy(out->p + h + m, rest->p + h, rest->n - (size_t)h); out->n = m + rest->n;
    return 0;
}
static size_t kg_encode_img8(codec_ctx *x, int codec, int level, const uint8_t *src, size_t n, size_t W, unsigned C, size_t h,
                             uint8_t *dst, size_t cap) {
    if (h > n || W < C || C < 1 || C > 4 || (n - h) / W < 2) return 0;
    size_t m = (n - h) / W * W, out = 0; const uint8_t *a = src + h;
    kgb g = {0}; kbuf par = {0};
    if (kgb_new(&g) != 0) goto done;
    kb_uv(&par, W); kb_byte(&par, (uint8_t)C); kb_uv(&par, h); if (!par.p) goto done;
    if (kgb_node(&g, KG_IMG8, (int[]){0}, 1, 2, &par) != 1) goto done;
    if (kb_res(&g.s[1], m + 1) || kb_res(&g.s[2], n - m + 1)) goto done;
    kg_img8_fwd(a, m, W, C, g.s[1].p);
    g.s[1].n = m;
    kb_put(&g.s[2], src, h); kb_put(&g.s[2], a + m, n - h - m);
    out = kg_serialize(x, codec, level, &g, n, dst, cap);
done:
    free(par.p); kgb_free(&g); return out;
}

/* ---- decoder ---- */
/* The two shapes kg_encode_fast writes (level 1 tensors), decoded without intermediate copies: no node and one leaf
 * (decoded straight into out), or one FLOAT node over stream 0 whose leaves 1..w+1 come in order (stored leaves read
 * in place, the planes interleaved straight into out). Returns 0 decoded, -1 corrupt, 1 another shape (the general
 * decoder then reads it; every input this path accepts, the general path accepts with the same output). */
static int kg_decode_fast(codec_ctx *x, const uint8_t *p, size_t n, uint8_t *out, size_t len, uint8_t *scr, size_t scap) {
    const uint64_t maxs = (uint64_t)len * 4 + (1u << 20);
    size_t i = 2; uint64_t nn, v, nl, id, rl, zl;
    if (kg_getuv(p, n, &i, &nn) || nn > 1) return 1;
    if (nn == 0) {
        if (kg_getuv(p, n, &i, &nl) || nl != 1 || kg_getuv(p, n, &i, &id) || id != 0 || i >= n) return 1;
        const int cc = p[i++];
        if (kg_getuv(p, n, &i, &rl) || kg_getuv(p, n, &i, &zl) || zl != n - i || rl != len) return 1;
        return codec_decompress(x, cc, p + i, (size_t)zl, out, len) ? -1 : 0;
    }
    if (i + 4 > n || p[i] != KG_FLOAT || p[i + 1] != 1 || p[i + 2] != 0) return 1;
    i += 3;
    uint64_t nout, pl; if (kg_getuv(p, n, &i, &nout) || kg_getuv(p, n, &i, &pl) || pl > n - i || pl < 1) return 1;
    const uint8_t *par = p + i; const int w = par[0]; i += (size_t)pl;
    if ((w != 2 && w != 4 && w != 8) || nout != (uint64_t)w + 1) return 1;
    size_t pi = 1; uint64_t h, cnt;
    if (kg_getuv(par, (size_t)pl, &pi, &h) || kg_getuv(par, (size_t)pl, &pi, &cnt) || pi != pl) return 1;
    if (kg_getuv(p, n, &i, &nl) || nl != nout) return 1;
    const uint8_t *L[9], *Z[9]; uint8_t *own[9] = {0}; uint64_t LN[9], ZN[9]; int CC[9], rc = 1; uint64_t tot = 0; size_t used = 0;
    for (int q = 0; q <= w; q++) {   /* the leaves' headers first */
        if (kg_getuv(p, n, &i, &id) || id != (uint64_t)q + 1 || i >= n) goto done;
        CC[q] = p[i++];
        if (kg_getuv(p, n, &i, &rl) || kg_getuv(p, n, &i, &zl) || zl > n - i || rl > maxs) goto done;
        tot += rl; if (tot > maxs) goto done;
        if (CC[q] == C_STORE && zl != rl) goto done;
        Z[q] = p + i; ZN[q] = zl; LN[q] = rl; i += (size_t)zl;
    }
    if (i != n) goto done;
    for (int b = 0; b < w; b++) if (LN[b] != cnt) goto done;
    if (h > LN[w] || cnt > maxs / (unsigned)w || cnt * (unsigned)w + LN[w] != len) goto done;
    /* the last leaf (header and tail bytes) whole; the planes whole too unless every one is stored or khuf chunks, which
     * are read a chunk at a time (w buffers of one chunk: the block's planes are never held, so decoding needs about
     * the block alone, as a plain LZ block does) */
    int stream = 1;
    for (int q = 0; q <= w; q++) {
        if (q < w && (CC[q] == C_STORE || CC[q] == C_KHUF)) { L[q] = Z[q]; continue; }
        if (q < w) stream = 0;
        if (CC[q] == C_STORE) { L[q] = Z[q]; continue; }
        uint8_t *t;
        if (scr && LN[q] <= scap - used) { t = scr + used; used += (size_t)LN[q]; }   /* the caller's buffer (reused across blocks) */
        else { t = own[q] = malloc((size_t)LN[q] + 1); if (!t) goto done; }
        if (codec_decompress(x, CC[q], Z[q], (size_t)ZN[q], t, (size_t)LN[q])) { rc = -1; goto done; }
        L[q] = t;
    }
    if (!stream) for (int q = 0; q < w; q++) if (CC[q] == C_KHUF) {
        uint8_t *t;
        if (scr && LN[q] <= scap - used) { t = scr + used; used += (size_t)LN[q]; }
        else { t = own[q] = malloc((size_t)LN[q] + 1); if (!t) goto done; }
        if (codec_decompress(x, CC[q], Z[q], (size_t)ZN[q], t, (size_t)LN[q])) { rc = -1; goto done; }
        L[q] = t;
    }
    if (h) memcpy(out, L[w], (size_t)h);
    uint8_t *o = out + h;
    if (!stream) kg_rot_merge(L, (size_t)cnt, w, o);
    else {
        const uint8_t *P[9]; size_t av[9], zi[9], left[9]; uint8_t *cb[9] = {0};
        for (int q = 0; q < w; q++) {
            zi[q] = 0; left[q] = (size_t)cnt;
            if (CC[q] == C_STORE) { P[q] = Z[q]; av[q] = (size_t)cnt; left[q] = 0; continue; }
            av[q] = 0;
            if (scr && KHUF_BLOCK_MAX <= scap - used) { cb[q] = scr + used; used += KHUF_BLOCK_MAX; }
            else { cb[q] = own[q] = malloc(KHUF_BLOCK_MAX); if (!cb[q]) goto done; }
        }
        for (size_t pos = 0; pos < cnt;) {
            size_t step = (size_t)cnt - pos;
            for (int q = 0; q < w; q++) {
                if (!av[q]) {
                    size_t m;
                    if (!left[q] || kolmo_khuf_chunk_next(Z[q], (size_t)ZN[q], &zi[q], cb[q], left[q] < KHUF_BLOCK_MAX ? left[q] : KHUF_BLOCK_MAX, &m)) { rc = -1; goto done; }
                    P[q] = cb[q]; av[q] = m; left[q] -= m;
                }
                if (av[q] < step) step = av[q];
            }
            kg_rot_merge(P, step, w, o + pos * (size_t)w);
            for (int q = 0; q < w; q++) { P[q] += step; av[q] -= step; }
            pos += step;
        }
        for (int q = 0; q < w; q++) if (CC[q] == C_KHUF && zi[q] != ZN[q]) { rc = -1; goto done; }
    }
    memcpy(o + cnt * (size_t)w, L[w] + h, (size_t)(LN[w] - h));
    rc = 0;
done:
    for (int q = 0; q < 9; q++) free(own[q]);
    return rc;
}
typedef struct { uint8_t op; uint32_t nin, nout, firstout; const uint32_t *in; const uint8_t *par; size_t plen; } kgnode;
static int kg_decode_x(codec_ctx *x, const uint8_t *p, size_t n, uint8_t *out, size_t len, uint8_t *scr, size_t scap) ;
static int kg_decode(codec_ctx *x, const uint8_t *p, size_t n, uint8_t *out, size_t len) { return kg_decode_x(x, p, n, out, len, NULL, 0); }
/* scr: an optional work buffer of scap bytes for the level-1 shapes (decode_block's transform buffer) */
static int kg_decode_x(codec_ctx *x, const uint8_t *p, size_t n, uint8_t *out, size_t len, uint8_t *scr, size_t scap) {
    if (n >= 3 && p[0] == 'G' && p[1] == 1) { const int f = kg_decode_fast(x, p, n, out, len, scr, scap); if (f <= 0) return f; }
    const uint64_t maxs = (uint64_t)len * 4 + (1u << 20);    /* no stream of a valid program is larger, nor all its leaves */
    size_t i = 0; uint64_t v, nn;
    if (n < 3 || p[0] != 'G' || p[1] != 1) return -1;
    i = 2; if (kg_getuv(p, n, &i, &nn) || nn > KG_MAXSTREAMS) return -1;
    kgnode *nd = calloc(nn ? nn : 1, sizeof(kgnode)); uint32_t *ins = NULL; size_t nins = 0, insc = 0;
    kbuf *s = NULL; uint8_t *have = NULL, *cons = NULL; int rc = -1; uint64_t ns = 1;
    uint32_t *prod = NULL; kgdec **dec = NULL, *decs = NULL;
    if (!nd) return -1;
    /* pass 1: parse nodes (input indices stored in one array) */
    size_t save = i;
    for (int pass = 0; pass < 2; pass++) {
        i = save; ns = 1; nins = 0;
        for (uint64_t q = 0; q < nn; q++) {
            if (i >= n) goto out;
            uint8_t op = p[i++]; uint64_t nin, nout, pl;
            if (op < 1 || op > KG_MAXOP || kg_getuv(p, n, &i, &nin) || nin == 0 || nin > KG_MAXSTREAMS) goto out;
            if (pass) nd[q].in = ins + nins;
            for (uint64_t r = 0; r < nin; r++) { if (kg_getuv(p, n, &i, &v) || v >= ns) goto out; if (pass) ins[nins] = (uint32_t)v; nins++; }
            if (kg_getuv(p, n, &i, &nout) || nout == 0 || nout > KG_MAXSTREAMS || ns + nout > KG_MAXSTREAMS) goto out;
            if (kg_getuv(p, n, &i, &pl) || pl > n - i) goto out;
            if (pass) { nd[q].op = op; nd[q].nin = (uint32_t)nin; nd[q].nout = (uint32_t)nout; nd[q].firstout = (uint32_t)ns; nd[q].par = p + i; nd[q].plen = (size_t)pl; }
            i += pl; ns += nout;
        }
        if (!pass) { insc = nins; ins = malloc((insc ? insc : 1) * sizeof(uint32_t)); if (!ins) goto out; }
    }
    s = calloc(ns, sizeof(kbuf)); have = calloc(ns, 1); cons = calloc(ns, 1);
    if (!s || !have || !cons) goto out;
    for (size_t q = 0; q < nins; q++) { if (cons[ins[q]]) goto out; cons[ins[q]] = 1; }
    if (nn && !cons[0]) goto out;
    /* leaves */
    uint64_t nl; if (kg_getuv(p, n, &i, &nl) || nl > ns) goto out;
    uint64_t leaf_total = 0;                                 /* every leaf is decoded before any inverse runs */
    for (uint64_t q = 0; q < nl; q++) {
        uint64_t id, rl, zl; if (kg_getuv(p, n, &i, &id) || id >= ns || cons[id] || have[id] || i >= n) goto out;
        int cc = p[i++]; if (kg_getuv(p, n, &i, &rl) || kg_getuv(p, n, &i, &zl) || zl > n - i || rl > maxs) goto out;
        /* the leaves together, not only each one, are bounded like a stream: valid programs stay near len (at most
         * 1.007 len over the test corpus in balanced, hc, ratio and ultra level 2), so 4 len + 1 MiB is never reached by
         * one, and a forged program of many large leaves cannot reserve many times the block's declared working set */
        leaf_total += rl; if (leaf_total > maxs) goto out;
        if (kb_res(&s[id], (size_t)rl + 1)) goto out;
        if (codec_decompress(x, cc, p + i, (size_t)zl, s[id].p, (size_t)rl)) goto out;
        s[id].n = (size_t)rl; have[id] = 1; i += zl;
    }
    if (i != n) goto out;
    for (uint64_t q = 0; q < ns; q++) if (!cons[q] && !have[q] && (q || nn)) goto out;   /* every leaf present */
    /* inverses, last node first */
    prod = malloc(ns * sizeof(uint32_t)); dec = calloc(ns, sizeof(kgdec *)); decs = calloc(nn ? nn : 1, sizeof(kgdec));
    if (!prod || !dec || !decs) goto out;
    prod[0] = UINT32_MAX;
    for (uint64_t q = 0; q < nn; q++) for (uint32_t r = 0; r < nd[q].nout; r++) prod[nd[q].firstout + r] = (uint32_t)q;
    for (uint64_t qq = nn; qq-- > 0;) {
        kgnode *t = &nd[qq]; kbuf *o = &s[t->firstout];
        for (uint32_t r = 0; r < t->nout; r++) if (!have[t->firstout + r]) goto out;
        size_t pi = 0;
        if (t->op == KG_FIELDS) {
            uint64_t k; pi = 1;
            if (t->nin != 1 || t->plen < 2 || kg_getuv(t->par, t->plen, &pi, &k) || pi != t->plen || k < 1 || t->nout != k + 1) goto out;
            kbuf r = {0}; if (kg_fields_inv(t->par[0], (uint32_t)k, &o[0], &o[1], dec + t->firstout + 1, &r)) { free(r.p); goto out; }
            s[t->in[0]] = r;
        } else if (t->op == KG_DECIMAL) {
            if (t->nin != 1 || t->nout != 4 || t->plen != 2 || t->par[1] > 1) goto out;
            uint32_t pq = prod[t->in[0]];
            if (pq != UINT32_MAX && nd[pq].op == KG_FIELDS && t->in[0] != nd[pq].firstout) {   /* a FIELDS column: fuse */
                kgdec *D = &decs[qq]; D->sep = t->par[0]; D->pred = t->par[1];
                D->tg = o[0].p; D->tge = o[0].p + o[0].n; D->sc = o[1].p; D->sce = o[1].p + o[1].n;
                D->mt = o[2].p; D->mte = o[2].p + o[2].n; D->tx = o[3].p; D->txe = o[3].p + o[3].n;
                dec[t->in[0]] = D; have[t->in[0]] = 1; continue;      /* outputs stay alive until the FIELDS inverse */
            }
            kbuf r = {0}; if (kg_decimal_inv(t->par[0], t->par[1], &o[0], &o[1], &o[2], &o[3], &r)) { free(r.p); goto out; }
            s[t->in[0]] = r;
        } else if (t->op == KG_CONCAT) {
            uint64_t cnt; if (t->nout != 1 || kg_getuv(t->par, t->plen, &pi, &cnt) || cnt != t->nin) goto out;
            size_t off = 0;
            for (uint32_t r = 0; r < t->nin; r++) {              /* the parts are read-only views into the output (cap 0) */
                uint64_t L; if (kg_getuv(t->par, t->plen, &pi, &L) || L > o->n - off) goto out;
                s[t->in[r]] = (kbuf){o->p + off, (size_t)L, 0}; off += (size_t)L;
            }
            if (off != o->n) goto out;
            for (uint32_t r = 0; r < t->nin; r++) have[t->in[r]] = 1;
            continue;                                               /* the concatenation stays alive for its views */
        } else if (t->op == KG_IMG8) {
            if (t->nin != 1 || t->nout != 2) goto out;
            kbuf r = {0}; if (kg_img8_inv(t->par, t->plen, &o[0], &o[1], maxs, &r)) { free(r.p); goto out; }
            s[t->in[0]] = r;
        } else if (t->op == KG_FLOAT) {
            if (t->nin != 1 || t->plen < 1 || (t->par[0] != 2 && t->par[0] != 4 && t->par[0] != 8) || t->nout != (uint32_t)t->par[0] + 1) goto out;
            kbuf r = {0}; if (kg_float_inv(t->par, t->plen, &o[0], &o[t->par[0]], maxs, &r)) { free(r.p); goto out; }
            s[t->in[0]] = r;
        } else if (t->op == KG_DEC64) {
            if (t->nin != 1 || t->nout < 4 || t->nout > 11) goto out;
            kbuf r = {0}; if (kg_dec64_inv(t->par, t->plen, &o[0], t->nout, maxs, &r)) { free(r.p); goto out; }
            s[t->in[0]] = r;
        } else if (t->op == KG_RECORDS) {
            if (t->nin != 1 || t->nout < 2 || t->nout > 65) goto out;
            kbuf r = {0}; if (kg_rec_inv(t->par, t->plen, t->nout, o, maxs, &r)) { free(r.p); goto out; }
            s[t->in[0]] = r;
        } else if (t->op == KG_INT) {
            if (t->nin != 1 || t->nout != 2) goto out;
            kbuf r = {0}; if (fi_inverse(t->par, t->plen, &o[0], &o[1], maxs, &r)) { free(r.p); goto out; }
            s[t->in[0]] = r;
        } else goto out;
        for (uint32_t r = 0; r < t->nin; r++) have[t->in[r]] = 1;
        for (uint32_t r = 0; r < t->nout; r++) { if (s[t->firstout + r].cap) free(s[t->firstout + r].p); memset(&s[t->firstout + r], 0, sizeof(kbuf)); }
    }
    if (!have[0] || s[0].n != len) goto out;
    if (len) memcpy(out, s[0].p, len);
    rc = 0;
out:
    if (s) for (uint64_t q = 0; q < ns; q++) if (s[q].cap) free(s[q].p);   /* cap 0: a view, or empty */
    free(s); free(have); free(cons); free(nd); free(ins); free(prod); free(dec); free(decs);
    return rc;
}

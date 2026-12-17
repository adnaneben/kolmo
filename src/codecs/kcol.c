/* Codec 57: columnar files (route R16 of the file-type map), Parquet and Arrow IPC.
 *
 * A Parquet file is "PAR1", column chunks of pages, the footer (Thrift compact FileMetaData) and "PAR1" again. Each
 * page is a Thrift PageHeader and a body; the body is compressed by the chunk's codec. kc_transform reads the footer,
 * walks every chunk page by page and writes a layout of separate streams (below); kc_inverse rebuilds the file from
 * it byte for byte. Like video (codec 20) the whole file is one block whose payload is a Kolmo frame of the layout
 * (core/compress.c: kc_compress_frame; core/decode.c: vid_decode_frame), and plan/meta.c cuts that nested input at
 * its stream boundaries, so each column's values get their own plan (integer, float, text) from the planner.
 *
 * Pages:
 *   uncompressed           the body is split in place (below)
 *   Snappy                 decoded, re-compressed with algo/snappy.c in the writer's variant; the page is split only
 *                          when that gives back exactly the writer's bytes, otherwise it is kept as it is
 *   gzip, zstd, LZ4, ...   kept as they are (KEEP stream)
 * A split body: the levels (V2 pages: before the compressed part; V1 pages: rep and def levels with their 4-byte
 * lengths, sized by the schema's max levels) go to LEV; PLAIN values of a fixed width (INT32, INT64, INT96, FLOAT,
 * DOUBLE, FIXED_LEN_BYTE_ARRAY) and dictionary pages to the column's value stream; PLAIN BYTE_ARRAY values to the
 * column's length (u32) and byte streams; anything else (dictionary indices, DELTA encodings, booleans) to the
 * column's other stream. Bytes outside the chunks (magic, column and offset indexes, bloom filters) go to GAP.
 *
 * Layout: "KCL1", varint ncol, then one varint length per stream (6 + 4 * ncol streams), then the streams in order:
 *   CTRL (varint ops), HDR (page headers), LEV, GAP, FOOT (footer, its length and "PAR1"), KEEP, then per column
 *   VAL, LEN, BYT, OTH. CTRL ops: 0 gap(len); 1 page(header len, form, ...); 2 end. Page forms: 0 kept(len);
 *   1 plain(col, pre, lev, kind, n); 2 snappy(variant, col, pre, lev, kind, n). kind 0 other (n bytes), 1 fixed
 *   (n bytes), 2 byte array (n values).
 * Encrypted files ("PARE"), files whose footer does not parse and files where no page could be split are left to the
 * normal path; the encoder decodes the layout and compares before it is used. File-scope names carry the prefix kc_. */
enum { KC_CTRL, KC_HDR, KC_LEV, KC_GAP, KC_FOOT, KC_KEEP, KC_NFIX };
enum { KC_VAL, KC_LEN, KC_BYT, KC_OTH, KC_PERCOL };
#define KC_MAXCOL 4096
#define KC_MAXCHUNK (1u << 20)
#define KC_GROW 8                 /* the layout holds at most KC_GROW x the file (Snappy pages unwrap up to this) */

/* ---- Thrift compact protocol ---- */
typedef struct { const uint8_t *p; size_t n, i; int bad; } kc_tc;
static uint64_t kc_uv(kc_tc *t) {
    uint64_t v = 0;
    for (int sh = 0; t->i < t->n && sh < 64; sh += 7) { uint8_t c = t->p[t->i++]; v |= (uint64_t)(c & 127) << sh; if (!(c & 128)) return v; }
    t->bad = 1; return 0;
}
static int64_t kc_zz(kc_tc *t) { uint64_t v = kc_uv(t); return (int64_t)(v >> 1) ^ -(int64_t)(v & 1); }
/* the next field of a struct: its type (0 at the end), *id its id */
static int kc_field(kc_tc *t, int *last, int *id) {
    if (t->bad || t->i >= t->n) { t->bad = 1; return 0; }
    uint8_t b = t->p[t->i++]; if (!b) return 0;
    int d = b >> 4, ty = b & 15;
    *id = d ? *last + d : (int)kc_zz(t); *last = *id;
    if (ty > 12) { t->bad = 1; return 0; }
    return ty;
}
static void kc_skip(kc_tc *t, int ty, int depth) {
    if (t->bad || depth > 24) { t->bad = 1; return; }
    switch (ty) {
    case 1: case 2: return;                                     /* a bool field: its value is the type */
    case 3: if (t->i >= t->n) t->bad = 1; else t->i++; return;
    case 4: case 5: case 6: kc_uv(t); return;
    case 7: if (t->n - t->i < 8) t->bad = 1; else t->i += 8; return;
    case 8: { uint64_t l = kc_uv(t); if (l > t->n - t->i) t->bad = 1; else t->i += (size_t)l; return; }
    case 9: case 10: {
        if (t->i >= t->n) { t->bad = 1; return; }
        uint8_t h = t->p[t->i++]; uint64_t c = h >> 4; int et = h & 15;
        if (c == 15) c = kc_uv(t);
        if (c > t->n - t->i) { t->bad = 1; return; }               /* every element takes a byte at least */
        for (uint64_t k = 0; k < c && !t->bad; k++) { if (et == 1 || et == 2) kc_skip(t, 3, depth + 1); else kc_skip(t, et, depth + 1); }
        return;
    }
    case 11: {
        uint64_t c = kc_uv(t); if (!c || t->bad) return;
        if (t->i >= t->n || c > t->n - t->i) { t->bad = 1; return; }
        uint8_t h = t->p[t->i++];
        for (uint64_t k = 0; k < c && !t->bad; k++) { kc_skip(t, h >> 4, depth + 1); kc_skip(t, h & 15, depth + 1); }
        return;
    }
    case 12: { int last = 0, id, ft; while (!t->bad && (ft = kc_field(t, &last, &id))) kc_skip(t, ft, depth + 1); return; }
    default: t->bad = 1;
    }
}
/* the element count of a list header (its element type in *et) */
static uint64_t kc_list(kc_tc *t, int *et) {
    if (t->i >= t->n) { t->bad = 1; return 0; }
    uint8_t h = t->p[t->i++]; uint64_t c = h >> 4; *et = h & 15;
    if (c == 15) c = kc_uv(t);
    if (c > t->n - t->i) { t->bad = 1; return 0; }
    return c;
}

/* ---- footer ---- */
typedef struct { uint64_t a, b; uint32_t col; uint8_t type, codec; } kc_chunk;
typedef struct { int32_t tlen; uint8_t type, maxdef, maxrep; } kc_leaf;
typedef struct { kc_chunk *ch; size_t nch; kc_leaf *lf; uint32_t nleaf, ncol; } kc_meta;

static void kc_meta_free(kc_meta *m) { free(m->ch); free(m->lf); memset(m, 0, sizeof *m); }

/* SchemaElement list: leaves in order with their max levels (an unreadable schema leaves nleaf 0) */
static void kc_schema(kc_tc *t, uint64_t ne, kc_meta *m) {
    int rem[64], dd[64], rr[64], depth = 0, ok = ne > 0 && ne <= (1u << 20);
    kc_leaf *lf = ok ? malloc((size_t)ne * sizeof *lf) : NULL; uint32_t nl = 0; if (!lf) ok = 0;
    for (uint64_t e = 0; e < ne && !t->bad; e++) {
        int last = 0, id, ft; int64_t type = -1, tlen = 0, rep = 0, nc = 0;
        while (!t->bad && (ft = kc_field(t, &last, &id))) {
            if (id == 1 && ft == 5) type = kc_zz(t);
            else if (id == 2 && ft == 5) tlen = kc_zz(t);
            else if (id == 3 && ft == 5) rep = kc_zz(t);
            else if (id == 5 && ft == 5) nc = kc_zz(t);
            else kc_skip(t, ft, 1);
        }
        if (!ok) continue;
        if (e == 0) { if (nc <= 0) { ok = 0; continue; } rem[0] = (int)(nc > INT32_MAX ? INT32_MAX : nc); dd[0] = rr[0] = 0; depth = 1; continue; }
        if (depth == 0 || nc < 0) { ok = 0; continue; }
        rem[depth - 1]--;
        int d = dd[depth - 1] + (rep == 1 || rep == 2), r = rr[depth - 1] + (rep == 2);
        if (nc > 0) { if (depth == 64) { ok = 0; continue; } rem[depth] = (int)(nc > INT32_MAX ? INT32_MAX : nc); dd[depth] = d; rr[depth] = r; depth++; continue; }
        lf[nl].type = (uint8_t)(type >= 0 && type <= 7 ? type : 255); lf[nl].tlen = (int32_t)(tlen > 0 && tlen < (1 << 24) ? tlen : 0);
        lf[nl].maxdef = (uint8_t)(d > 255 ? 255 : d); lf[nl].maxrep = (uint8_t)(r > 255 ? 255 : r); nl++;
        while (depth > 0 && rem[depth - 1] == 0) depth--;
    }
    /* a footer may carry the schema field more than once (Thrift lets a field repeat; the last readable one wins):
     * release the earlier leaves before replacing them (nightly fuzz_kcol, 2026-12-17: 96 bytes leaked per repeat) */
    if (ok && depth == 0 && nl) { free(m->lf); m->lf = lf; m->nleaf = nl; } else free(lf);
}

static int kc_chunk_cmp(const void *x, const void *y) { const kc_chunk *a = x, *b = y; return a->a < b->a ? -1 : a->a > b->a; }

/* FileMetaData: the column chunks (sorted by offset) and the schema's leaves. 0 on success. */
static int kc_footer(const uint8_t *f, size_t fl, uint64_t lim, kc_meta *m) {
    kc_tc T = {f, fl, 0, 0}, *t = &T; int last = 0, id, ft; size_t cap = 0;
    memset(m, 0, sizeof *m);
    while (!t->bad && (ft = kc_field(t, &last, &id))) {
        if (id == 2 && ft == 9) { int et; uint64_t ne = kc_list(t, &et); if (et != 12) { t->bad = 1; break; } kc_schema(t, ne, m); }
        else if (id == 4 && ft == 9) {
            int et; uint64_t ng = kc_list(t, &et); if (et != 12) { t->bad = 1; break; }
            for (uint64_t g = 0; g < ng && !t->bad; g++) {
                int l2 = 0, i2, f2;
                while (!t->bad && (f2 = kc_field(t, &l2, &i2))) {
                    if (i2 != 1 || f2 != 9) { kc_skip(t, f2, 1); continue; }
                    int ec; uint64_t nc = kc_list(t, &ec); if (ec != 12 || nc > KC_MAXCOL) { t->bad = 1; break; }
                    if (nc > m->ncol) m->ncol = (uint32_t)nc;
                    for (uint64_t c = 0; c < nc && !t->bad; c++) {
                        int l3 = 0, i3, f3, ext = 0, have = 0; kc_chunk k = {0}; k.col = (uint32_t)c; int64_t dpo = -1, dio = -1, tcs = -1;
                        while (!t->bad && (f3 = kc_field(t, &l3, &i3))) {
                            if (i3 == 1 && f3 == 8) { ext = 1; kc_skip(t, f3, 2); }
                            else if ((i3 == 8 || i3 == 9) && f3 != 1 && f3 != 2) { t->bad = 1; }   /* column encryption */
                            else if (i3 == 3 && f3 == 12) {
                                int l4 = 0, i4, f4; have = 1;
                                while (!t->bad && (f4 = kc_field(t, &l4, &i4))) {
                                    if (i4 == 1 && f4 == 5) k.type = (uint8_t)kc_zz(t);
                                    else if (i4 == 4 && f4 == 5) k.codec = (uint8_t)kc_zz(t);
                                    else if (i4 == 7 && f4 == 6) tcs = kc_zz(t);
                                    else if (i4 == 9 && f4 == 6) dpo = kc_zz(t);
                                    else if (i4 == 11 && f4 == 6) dio = kc_zz(t);
                                    else kc_skip(t, f4, 2);
                                }
                            } else kc_skip(t, f3, 2);
                        }
                        if (t->bad || ext || !have || dpo < 4 || tcs <= 0) continue;
                        uint64_t a = dio > 0 && dio < dpo ? (uint64_t)dio : (uint64_t)dpo;
                        if (a > lim || (uint64_t)tcs > lim - a) continue;
                        if (m->nch == cap) {
                            if (cap >= KC_MAXCHUNK) { t->bad = 1; break; }
                            size_t nc2 = cap ? 2 * cap : 64; kc_chunk *r = realloc(m->ch, nc2 * sizeof *r); if (!r) { t->bad = 1; break; }
                            m->ch = r; cap = nc2;
                        }
                        k.a = a; k.b = a + (uint64_t)tcs; m->ch[m->nch++] = k;
                    }
                }
            }
        } else kc_skip(t, ft, 0);
    }
    if (t->bad || !m->nch) { kc_meta_free(m); return -1; }
    qsort(m->ch, m->nch, sizeof *m->ch, kc_chunk_cmp);
    size_t w = 0;                                               /* overlapping chunks: the later one is not walked */
    for (size_t i = 0; i < m->nch; i++) if (!w || m->ch[i].a >= m->ch[w - 1].b) m->ch[w++] = m->ch[i];
    m->nch = w;
    if (m->nleaf && m->nleaf != m->ncol) { free(m->lf); m->lf = NULL; m->nleaf = 0; }   /* leaves do not match the columns */
    return 0;
}

/* ---- page headers ---- */
typedef struct { int64_t type, usize, csize, enc, renc, denc, v2def, v2rep; int v2comp, sub; } kc_ph;
static size_t kc_page_header(const uint8_t *p, size_t n, kc_ph *h) {
    kc_tc T = {p, n, 0, 0}, *t = &T; int last = 0, id, ft, seen = 0;
    memset(h, 0, sizeof *h); h->type = h->usize = h->csize = -1; h->v2comp = 1; h->enc = h->renc = h->denc = -1;
    while (!t->bad && (ft = kc_field(t, &last, &id))) {
        if (id >= 1 && id <= 3 && ft == 5) { int64_t v = kc_zz(t); if (id == 1) h->type = v; else if (id == 2) h->usize = v; else h->csize = v; seen |= 1 << id; }
        else if ((id == 5 || id == 7 || id == 8) && ft == 12) {
            int l2 = 0, i2, f2; h->sub = id;
            while (!t->bad && (f2 = kc_field(t, &l2, &i2))) {
                if (id == 5 && f2 == 5 && i2 >= 2 && i2 <= 4) { int64_t v = kc_zz(t); if (i2 == 2) h->enc = v; else if (i2 == 3) h->denc = v; else h->renc = v; }
                else if (id == 7 && i2 == 2 && f2 == 5) h->enc = kc_zz(t);
                else if (id == 8 && f2 == 5 && (i2 == 4 || i2 == 5 || i2 == 6)) { int64_t v = kc_zz(t); if (i2 == 4) h->enc = v; else if (i2 == 5) h->v2def = v; else h->v2rep = v; }
                else if (id == 8 && i2 == 7 && (f2 == 1 || f2 == 2)) h->v2comp = f2 == 1;
                else kc_skip(t, f2, 1);
            }
        } else kc_skip(t, ft, 0);
    }
    if (t->bad || seen != 14 || h->usize < 0 || h->csize < 0 || h->usize > INT32_MAX || h->csize > INT32_MAX) return 0;
    return t->i;
}

/* ---- growing buffers ---- */
/* Buffers of 1 MiB and more (streams, the layout, the check copy) are mapped and unmapped directly: freed, they go back
 * to the system at once instead of staying in the allocator's caches, so they do not add to the peak of the passes
 * that follow (core/compress.c). The size given to kc_unmap is the one given to kc_map. */
#define KC_MAPMIN ((size_t)1 << 20)
static uint8_t *kc_map(size_t n) {
    if (n < KC_MAPMIN) return malloc(n ? n : 1);
    void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}
static void kc_unmap(uint8_t *p, size_t n) { if (!p) return; if (n < KC_MAPMIN) free(p); else munmap(p, n); }
/* a layout from kc_transform (tn: its length) */
static void kc_free_layout(uint8_t *t, size_t tn) { kc_unmap(t, tn); }
/* What the streams of one transform hold together (tot) and may hold (lim): a put past lim fails, and the file takes
 * the normal path. lim is the decoder's bound on a layout, or less under an explicit memory cap (core/compress.c). */
typedef struct { uint64_t tot, lim; } kc_acct;
typedef struct { uint8_t *p; size_t n, cap; kc_acct *a; } kc_buf;
static int kc_put(kc_buf *b, const void *s, size_t n) {
    if (!n) return 0;
    if (b->a) { if (n > b->a->lim - b->a->tot) return -1; b->a->tot += n; }
    if (n > b->cap - b->n) {
        size_t c = b->cap ? b->cap : 256; while (c - b->n < n) { if (c > SIZE_MAX / 2) return -1; c *= 2; }
        uint8_t *r = kc_map(c); if (!r) return -1;
        if (b->n) memcpy(r, b->p, b->n);
        kc_unmap(b->p, b->cap); b->p = r; b->cap = c;
    }
    memcpy(b->p + b->n, s, n); b->n += n; return 0;
}
static int kc_putv(kc_buf *b, uint64_t v) { uint8_t t[10]; int k = 0; while (v >= 128) { t[k++] = (uint8_t)(v | 128); v >>= 7; } t[k++] = (uint8_t)v; return kc_put(b, t, (size_t)k); }

typedef struct { uint64_t pages, plain, snappy, snappy_exact, keep, other_codec, snappy_bytes, snappy_exact_bytes; int var_hist[SNP_NVAR]; } kc_stats;

typedef struct {
    kc_buf *S; uint32_t ncol; uint64_t unwrapped, budget;
    kc_acct acct; uint64_t page_max;                            /* the streams' bytes; the largest page scratch allowed */
    uint8_t *u, *z; size_t ucap, zcap;                          /* page scratch: decoded body, re-compressed body */
    int var, var_fail; kc_stats st;
} kc_enc;

/* The scratch a Snappy page of ul uncompressed bytes takes on both sides: the page and its compressed form. The
 * encoder adds the largest to the figure the frame declares; the decoder checks each page against what the frame
 * declares before it allocates (core/decode.c). */
static uint64_t kc_scratch(uint64_t ul) { return ul + 1 + snp_bound((size_t)ul); }
static int kc_grow(uint8_t **p, size_t *cap, size_t need) {
    if (need <= *cap) return 0;
    uint8_t *r = realloc(*p, need); if (!r) return -1; *p = r; *cap = need; return 0;
}

/* values of a split page into the column's streams; CTRL gets kind and count */
static int kc_values(kc_enc *E, uint32_t col, const kc_leaf *lf, int plain, const uint8_t *v, size_t vl) {
    kc_buf *C = &E->S[KC_CTRL], *cs = E->S + KC_NFIX + (size_t)KC_PERCOL * col;
    int w = 0;
    if (plain && lf) switch (lf->type) { case 1: case 4: w = 4; break; case 2: case 5: w = 8; break; case 3: w = 12; break; case 7: w = lf->tlen; break; case 6: w = -1; break; }
    if (w > 0 && vl % (size_t)w == 0) return kc_putv(C, 1) || kc_putv(C, vl) || kc_put(&cs[KC_VAL], v, vl);
    if (w < 0) {                                                /* BYTE_ARRAY: u32 length, bytes; must cover vl exactly */
        size_t i = 0, cnt = 0;
        while (vl - i >= 4) { uint32_t l = snp_ld32(v + i); if (l > vl - i - 4) break; i += 4 + l; cnt++; }
        if (i == vl) {
            if (kc_putv(C, 2) || kc_putv(C, cnt)) return -1;
            for (i = 0; i < vl; ) { uint32_t l = snp_ld32(v + i); if (kc_put(&cs[KC_LEN], v + i, 4) || kc_put(&cs[KC_BYT], v + i + 4, l)) return -1; i += 4 + l; }
            return 0;
        }
    }
    return kc_putv(C, 0) || kc_putv(C, vl) || kc_put(&cs[KC_OTH], v, vl);
}

static int kc_keep(kc_enc *E, const uint8_t *b, size_t bl) {
    E->st.keep++;
    return kc_putv(&E->S[KC_CTRL], 0) || kc_putv(&E->S[KC_CTRL], bl) || kc_put(&E->S[KC_KEEP], b, bl);
}

/* one page: header h (hl bytes at p), body after it */
static int kc_page(kc_enc *E, const uint8_t *p, size_t hl, const kc_ph *h, const kc_chunk *c, const kc_meta *m) {
    kc_buf *C = &E->S[KC_CTRL]; const uint8_t *b = p + hl; size_t bl = (size_t)h->csize;
    E->st.pages++;
    if (kc_putv(C, 1) || kc_putv(C, hl) || kc_put(&E->S[KC_HDR], p, hl)) return -1;
    const kc_leaf *lf = m->nleaf ? &m->lf[c->col] : NULL;
    int t = (int)h->type;
    if ((t != 0 && t != 2 && t != 3) || (c->codec != 0 && c->codec != 1) || (lf && lf->type != c->type)) { if (c->codec > 1) E->st.other_codec++; return kc_keep(E, b, bl); }
    size_t pre = 0;
    if (t == 3) { if (h->v2def < 0 || h->v2rep < 0 || h->v2def > INT32_MAX || h->v2rep > INT32_MAX) return kc_keep(E, b, bl); pre = (size_t)(h->v2def + h->v2rep); }
    if (pre > bl || pre > (size_t)h->usize) return kc_keep(E, b, bl);
    int comp = c->codec == 1 && (t != 3 || h->v2comp);
    const uint8_t *u = b + pre; size_t ul = bl - pre; int var = -1;
    if (comp) {
        size_t want = (size_t)h->usize - pre;
        E->st.snappy++; E->st.snappy_bytes += bl;
        if (E->var_fail >= 8 || E->unwrapped + want > E->budget || kc_scratch(want) > E->page_max) return kc_keep(E, b, bl);   /* a writer no variant matches: stop trying */
        if (kc_grow(&E->u, &E->ucap, want + 1) || kc_grow(&E->z, &E->zcap, snp_bound(want))) return -1;
        if (snp_decompress(u, ul, E->u, want) != (int64_t)want) return kc_keep(E, b, bl);
        for (int k = 0; k < SNP_NVAR && var < 0; k++) {
            int v = (E->var + k) % SNP_NVAR;
            size_t z = snp_compress(E->u, want, E->z, v);
            if (z == ul && !memcmp(E->z, u, ul)) var = v;
        }
        if (var < 0) { E->var_fail++; return kc_keep(E, b, bl); }
        E->var = var; E->var_fail = 0; E->st.snappy_exact++; E->st.snappy_exact_bytes += bl; E->st.var_hist[var]++;
        u = E->u; ul = want; E->unwrapped += want;
    } else E->st.plain++;
    size_t lev = 0;                                             /* V1 data page: rep, then def levels (RLE: u32 length first) */
    if (t == 0 && lf) {
        int ok = 1;
        for (int q = 0; q < 2 && ok; q++) {
            int mx = q == 0 ? lf->maxrep : lf->maxdef; int64_t en = q == 0 ? h->renc : h->denc;
            if (!mx) continue;
            if (en != 3 || ul - lev < 4) { ok = 0; break; }
            uint32_t L = snp_ld32(u + lev); if (L > ul - lev - 4) { ok = 0; break; }
            lev += 4 + (size_t)L;
        }
        if (!ok) lev = 0;
    }
    int plain = lf && ((t == 2 && (h->enc == 0 || h->enc == 2)) || (t != 2 && h->enc == 0)) && (t != 0 || lev || (!lf->maxdef && !lf->maxrep));
    if (kc_putv(C, comp ? 2 : 1) || (comp && kc_putv(C, (uint64_t)var)) || kc_putv(C, c->col) || kc_putv(C, pre) || kc_putv(C, lev)
        || kc_put(&E->S[KC_LEV], b, pre) || kc_put(&E->S[KC_LEV], u, lev)) return -1;
    return kc_values(E, c->col, lf, plain, u + lev, ul - lev);
}

static size_t kc_vlen(uint64_t v) { size_t k = 1; while (v >= 128) { v >>= 7; k++; } return k; }

static int kc_inverse(const uint8_t *t, size_t tn, uint8_t *out, size_t n, uint64_t scratch_max, uint64_t *scratch);

static int kc_gap(kc_enc *E, const uint8_t *s, uint64_t a, uint64_t b) {
    return b <= a ? 0 : kc_putv(&E->S[KC_CTRL], 0) || kc_putv(&E->S[KC_CTRL], b - a) || kc_put(&E->S[KC_GAP], s + a, (size_t)(b - a));
}

/* The end op, FOOT = s[fo, n), the layout written out, decoded and compared with s. NULL when it does not rebuild s. */
static uint8_t *kc_finish(kc_enc *E, const uint8_t *s, size_t n, uint64_t fo, size_t *tn_out, uint64_t *scratch) {
    const size_t ns = KC_NFIX + (size_t)KC_PERCOL * E->ncol;
    if (kc_putv(&E->S[KC_CTRL], 2) || kc_put(&E->S[KC_FOOT], s + fo, (size_t)(n - fo))) return NULL;
    size_t tot = 4 + kc_vlen(E->ncol);
    for (size_t k = 0; k < ns; k++) tot += kc_vlen(E->S[k].n) + E->S[k].n;
    uint8_t *o = kc_map(tot); if (!o) return NULL;
    size_t w = 4; memcpy(o, "KCL1", 4);
    uint64_t v = E->ncol; while (v >= 128) { o[w++] = (uint8_t)(v | 128); v >>= 7; } o[w++] = (uint8_t)v;
    for (size_t k = 0; k < ns; k++) { v = E->S[k].n; while (v >= 128) { o[w++] = (uint8_t)(v | 128); v >>= 7; } o[w++] = (uint8_t)v; }
    for (size_t k = 0; k < ns; k++) {                           /* each stream freed once copied: the peak stays near the layout */
        if (E->S[k].n) { memcpy(o + w, E->S[k].p, E->S[k].n); w += E->S[k].n; }
        kc_unmap(E->S[k].p, E->S[k].cap); E->S[k].p = NULL; E->S[k].cap = 0;
    }
    free(E->u); free(E->z); E->u = E->z = NULL; E->ucap = E->zcap = 0;
    uint8_t *chk = kc_map(n);                                   /* the layout is used only when it rebuilds the file */
    if (!chk || kc_inverse(o, tot, chk, n, E->page_max, scratch) || memcmp(chk, s, n)) { kc_unmap(o, tot); o = NULL; }
    kc_unmap(chk, n);
    if (o) *tn_out = tot;
    return o;
}

/* Parquet: the column chunks page by page. 0, or -1 (not Parquet, encrypted, unreadable). */
static int kc_parquet(kc_enc *E, const uint8_t *s, size_t n, uint64_t *fo_out) {
    if (memcmp(s, "PAR1", 4) || memcmp(s + n - 4, "PAR1", 4)) return -1;
    uint64_t fl = snp_ld32(s + n - 8); if (fl > n - 12) return -1;
    const uint64_t fo = n - 8 - fl;
    kc_meta m; if (kc_footer(s + fo, (size_t)fl, fo, &m)) return -1;
    E->ncol = m.ncol; E->S = calloc(KC_NFIX + (size_t)KC_PERCOL * m.ncol, sizeof *E->S);
    int err = !E->S; uint64_t pos = 0;
    if (E->S) for (size_t k = 0; k < KC_NFIX + (size_t)KC_PERCOL * m.ncol; k++) E->S[k].a = &E->acct;
    for (size_t i = 0; i < m.nch && !err; i++) {
        const kc_chunk *c = &m.ch[i];
        err |= kc_gap(E, s, pos, c->a);
        uint64_t q = c->a;
        while (q < c->b && !err) {
            kc_ph h; size_t hl = kc_page_header(s + q, (size_t)(c->b - q), &h);
            if (!hl || (uint64_t)h.csize > c->b - q - hl) break;
            err |= kc_page(E, s + q, hl, &h, c, &m);
            q += hl + (uint64_t)h.csize;
        }
        pos = q;                                                /* the rest of a chunk that does not parse: a gap */
    }
    if (!err) err |= kc_gap(E, s, pos, fo);
    kc_meta_free(&m); *fo_out = fo;
    return err ? -1 : 0;
}

/* ---- Arrow IPC file (Feather v2) ----
 * "ARROW1\0\0", messages (a continuation word, the metadata length, a Message flatbuffer, the body), the Footer
 * flatbuffer, its length and "ARROW1". The footer's record-batch and dictionary blocks give each message; a
 * RecordBatch message lists its body's buffers. Buffer j of every batch goes to the value stream of "column" j (the
 * same role of the same field in every batch: validity, offsets or values); the rest (metadata, padding) to GAP.
 * Compressed bodies (LZ4 frame, zstd) stay in GAP. */
typedef struct { const uint8_t *p; size_t n; } kc_fb;
static int kc_fb_u32(const kc_fb *b, uint64_t at, uint32_t *v) { if (at > b->n || b->n - at < 4) return -1; *v = snp_ld32(b->p + at); return 0; }
/* the position of field id of the table at t (0: absent, or out of bounds) */
static uint64_t kc_fb_field(const kc_fb *b, uint64_t t, int id) {
    uint32_t so; if (!t || kc_fb_u32(b, t, &so)) return 0;
    int64_t vt = (int64_t)t - (int32_t)so; if (vt < 0 || (uint64_t)vt + 4 > b->n) return 0;
    uint16_t vs = (uint16_t)(b->p[vt] | b->p[vt + 1] << 8);
    if (4 + 2 * (uint64_t)id + 2 > vs || (uint64_t)vt + 4 + 2 * (uint64_t)id + 2 > b->n) return 0;
    uint16_t fo = (uint16_t)(b->p[vt + 4 + 2 * id] | b->p[vt + 5 + 2 * id] << 8);
    return fo && t + fo < b->n ? t + fo : 0;
}
/* the table a field (or a vector element) refers to */
static uint64_t kc_fb_ref(const kc_fb *b, uint64_t at) { uint32_t r; if (kc_fb_u32(b, at, &r) || (uint64_t)at + r >= b->n) return 0; return at + r; }
static int kc_fb_vec(const kc_fb *b, uint64_t at, uint64_t *el, uint32_t *len) {
    uint64_t v = at ? kc_fb_ref(b, at) : 0; if (!v || kc_fb_u32(b, v, len)) return -1;
    *el = v + 4; return 0;
}
static uint64_t kc_le64(const uint8_t *p) { return (uint64_t)snp_ld32(p) | (uint64_t)snp_ld32(p + 4) << 32; }

typedef struct { uint64_t off, mlen, blen; } kc_blk;
static int kc_blk_cmp(const void *x, const void *y) { const kc_blk *a = x, *b = y; return a->off < b->off ? -1 : a->off > b->off; }
typedef struct { uint64_t a, b; uint32_t j; } kc_xb;

static int kc_arrow(kc_enc *E, const uint8_t *s, size_t n, uint64_t *fo_out) {
    if (memcmp(s, "ARROW1", 6) || memcmp(s + n - 6, "ARROW1", 6)) return -1;
    uint64_t fl = snp_ld32(s + n - 10); if (fl > n - 18) return -1;
    const uint64_t fo = n - 10 - fl;
    kc_fb F = {s + fo, (size_t)fl}, W = {s, n}; uint64_t root = kc_fb_ref(&F, 0); if (!root) return -1;
    kc_blk *B = NULL; size_t nb = 0; uint32_t maxbuf = 0; int err = 0;
    for (int id = 2; id <= 3 && !err; id++) {                   /* dictionaries, recordBatches: [Block] (24-byte structs) */
        uint64_t f = kc_fb_field(&F, root, id), el; uint32_t len;
        if (!f) continue;
        if (kc_fb_vec(&F, f, &el, &len) || len > (1u << 22) || el + 24 * (uint64_t)len > F.n) { err = 1; break; }
        kc_blk *R = realloc(B, (nb + len + 1) * sizeof *B); if (!R) { err = 1; break; } B = R;
        for (uint32_t k = 0; k < len; k++) {
            const uint8_t *q = F.p + el + 24 * (uint64_t)k;
            B[nb].off = kc_le64(q); B[nb].mlen = snp_ld32(q + 8); B[nb].blen = kc_le64(q + 16);
            if (B[nb].off < 8 || B[nb].off > fo || B[nb].mlen > fo - B[nb].off || B[nb].blen > fo - B[nb].off - B[nb].mlen) { err = 1; break; }
            nb++;
        }
    }
    if (err || !nb) { free(B); return -1; }
    qsort(B, nb, sizeof *B, kc_blk_cmp);
    kc_xb *X = NULL; size_t nx = 0, cx = 0;
    for (size_t i = 0; i < nb && !err; i++) {                   /* each message's buffers, checked */
        if (i && B[i].off < B[i - 1].off + B[i - 1].mlen + B[i - 1].blen) { err = 1; break; }
        uint64_t m = B[i].off; uint32_t w0;
        if (kc_fb_u32(&W, m, &w0)) { err = 1; break; }
        uint64_t fb0 = m + (w0 == 0xFFFFFFFFu ? 8 : 4);         /* continuation word and length, or the legacy length alone */
        if (fb0 >= B[i].off + B[i].mlen) { err = 1; break; }
        kc_fb M = {s + fb0, (size_t)(B[i].off + B[i].mlen - fb0)};
        uint64_t msg = kc_fb_ref(&M, 0), ht = kc_fb_field(&M, msg, 1), hf = kc_fb_field(&M, msg, 2), hd = hf ? kc_fb_ref(&M, hf) : 0;
        if (!msg || !ht || !hd) { err = 1; break; }
        int type = M.p[ht];
        if (type == 2) { uint64_t d = kc_fb_field(&M, hd, 1); hd = d ? kc_fb_ref(&M, d) : 0; }   /* DictionaryBatch: its RecordBatch */
        else if (type != 3) continue;
        if (!hd) { err = 1; break; }
        if (kc_fb_field(&M, hd, 3)) continue;                   /* compressed buffers: the body stays in GAP */
        uint64_t bf = kc_fb_field(&M, hd, 2), el; uint32_t len;
        if (!bf || kc_fb_vec(&M, bf, &el, &len) || el + 16 * (uint64_t)len > M.n || len > KC_MAXCOL) { err = 1; break; }
        uint64_t body = B[i].off + B[i].mlen, prev = 0;
        for (uint32_t k = 0; k < len && !err; k++) {
            const uint8_t *q = M.p + el + 16 * (uint64_t)k; uint64_t bo = kc_le64(q), bl = kc_le64(q + 8);
            if (bo < prev || bo > B[i].blen || bl > B[i].blen - bo) { err = 1; break; }
            prev = bo + bl;
            if (!bl) continue;
            if (nx == cx) { size_t c2 = cx ? 2 * cx : 256; kc_xb *R = realloc(X, c2 * sizeof *X); if (!R) { err = 1; break; } X = R; cx = c2; }
            X[nx].a = body + bo; X[nx].b = body + bo + bl; X[nx].j = k; nx++;
            if (k + 1 > maxbuf) maxbuf = k + 1;
        }
    }
    free(B);
    if (!err) { E->ncol = maxbuf; E->S = calloc(KC_NFIX + (size_t)KC_PERCOL * maxbuf, sizeof *E->S); err = !E->S || !nx; }
    if (E->S) for (size_t k = 0; k < KC_NFIX + (size_t)KC_PERCOL * maxbuf; k++) E->S[k].a = &E->acct;
    uint64_t pos = 0;
    for (size_t i = 0; i < nx && !err; i++) {
        err |= kc_gap(E, s, pos, X[i].a);
        kc_buf *C = &E->S[KC_CTRL], *V = &E->S[KC_NFIX + (size_t)KC_PERCOL * X[i].j + KC_VAL];
        err |= kc_putv(C, 3) || kc_putv(C, X[i].j) || kc_putv(C, X[i].b - X[i].a) || kc_put(V, s + X[i].a, (size_t)(X[i].b - X[i].a));
        pos = X[i].b; E->st.plain++;
    }
    if (!err) err |= kc_gap(E, s, pos, fo);
    free(X); *fo_out = fo;
    return err ? -1 : 0;
}

/* the largest layout a decoder accepts for a file of n bytes (core/decode.c), and so the most the streams may hold */
static uint64_t kc_layout_max(uint64_t n) { return (uint64_t)(KC_GROW + 2) * n + (1u << 20); }

/* The layout of a Parquet or Arrow IPC file, or NULL (another format, encrypted, unreadable, nothing to split, or
 * streams past lim bytes). lim 0: the decoder's bound alone. While it runs the transform holds at most the streams
 * (lim, and as much again while one grows), one page's scratch (at most lim / 4), then the layout and the check copy
 * (n): within 2 n + 3 lim beside the caller's input. *scratch: the page scratch the decoder needs (kc_scratch of the
 * largest Snappy page). st: optional page statistics (Arrow: plain counts buffers). */
static uint8_t *kc_transform(const uint8_t *s, size_t n, size_t *tn_out, kc_stats *st, uint64_t lim, uint64_t *scratch) {
    if (n < 32 || n > ((uint64_t)1 << 40)) return NULL;
    pthread_once(&snp_once, snp_crc_init);
    kc_enc E = {0}; E.budget = (uint64_t)KC_GROW * n; E.var = 2;   /* 2: the snappy bundled with pyarrow 20 */
    const uint64_t hl = 4 + 10 + 10 * (uint64_t)(KC_NFIX + KC_PERCOL * KC_MAXCOL);   /* the most the layout's own header takes */
    E.acct.lim = kc_layout_max(n) - hl; if (lim && lim < E.acct.lim) E.acct.lim = lim > hl ? lim - hl : 0;
    E.page_max = lim ? lim / 4 : UINT64_MAX;
    uint64_t fo = 0, sc = 0; uint8_t *o = NULL;
    int r = !memcmp(s, "PAR1", 4) ? kc_parquet(&E, s, n, &fo) : !memcmp(s, "ARROW1", 6) ? kc_arrow(&E, s, n, &fo) : -1;
    if (!r && E.st.plain + E.st.snappy_exact > 0) o = kc_finish(&E, s, n, fo, tn_out, &sc);
    if (o && scratch) *scratch = sc;
    if (st) *st = E.st;
    if (E.S) for (size_t k = 0; k < KC_NFIX + (size_t)KC_PERCOL * E.ncol; k++) kc_unmap(E.S[k].p, E.S[k].cap);
    free(E.S); free(E.u); free(E.z);
    return o;
}

/* the first and last 6 bytes of a file the route may take: Parquet ("PAR1") or an Arrow IPC file ("ARROW1") */
static int kc_magic(const uint8_t *a, const uint8_t *z) {
    return (!memcmp(a, "PAR1", 4) && !memcmp(z + 2, "PAR1", 4)) || (!memcmp(a, "ARROW1", 6) && !memcmp(z, "ARROW1", 6));
}

/* Whether the route is worth trying, from the footer alone (it reads nothing else, so a file the route declines costs
 * no memory): a Parquet file with at least one Snappy column chunk, or an Arrow IPC file whose first record batch is
 * not compressed. Uncompressed Parquet gains too little for the time (formats/verdicts: 0.05-3%); gzip, zstd and LZ4
 * pages and compressed Arrow bodies are kept as they are, so those files gain nothing. */
static int kc_probe(const uint8_t *s, size_t n) {
    if (n < 32) return 0;
    if (!memcmp(s, "PAR1", 4)) {
        uint64_t fl = snp_ld32(s + n - 8); if (fl > n - 12) return 0;
        kc_meta m; if (kc_footer(s + n - 8 - fl, (size_t)fl, n - 8 - fl, &m)) return 0;
        int any = 0; for (size_t i = 0; i < m.nch && !any; i++) any = m.ch[i].codec == 1;
        kc_meta_free(&m); return any;
    }
    if (memcmp(s, "ARROW1", 6)) return 0;
    uint64_t fl = snp_ld32(s + n - 10); if (fl > n - 18) return 0;
    const uint64_t fo = n - 10 - fl;
    kc_fb F = {s + fo, (size_t)fl}; uint64_t root = kc_fb_ref(&F, 0), f = root ? kc_fb_field(&F, root, 3) : 0, el; uint32_t len;
    if (!f || kc_fb_vec(&F, f, &el, &len) || !len || el + 24 > F.n) return 0;
    uint64_t off = kc_le64(F.p + el), mlen = snp_ld32(F.p + el + 8);
    if (off < 8 || off > fo || mlen > fo - off) return 0;
    uint32_t w0; kc_fb W = {s, n}; if (kc_fb_u32(&W, off, &w0)) return 0;
    uint64_t fb0 = off + (w0 == 0xFFFFFFFFu ? 8 : 4); if (fb0 >= off + mlen) return 0;
    kc_fb M = {s + fb0, (size_t)(off + mlen - fb0)};
    uint64_t msg = kc_fb_ref(&M, 0), ht = kc_fb_field(&M, msg, 1), hf = kc_fb_field(&M, msg, 2), hd = hf ? kc_fb_ref(&M, hf) : 0;
    return msg && ht && hd && M.p[ht] == 3 && !kc_fb_field(&M, hd, 3);
}

/* ---- decoder ---- */
typedef struct { const uint8_t *p; size_t n, i; } kc_rd;
static int kc_rv(kc_rd *r, uint64_t *v) {
    uint64_t x = 0;
    for (int sh = 0; r->i < r->n && sh < 64; sh += 7) { uint8_t c = r->p[r->i++]; x |= (uint64_t)(c & 127) << sh; if (!(c & 128)) { *v = x; return 0; } }
    return -1;
}
static int kc_take(kc_rd *r, uint8_t *dst, uint64_t len) {
    if (len > r->n - r->i) return -1;
    if (len) memcpy(dst, r->p + r->i, (size_t)len);
    r->i += (size_t)len; return 0;
}

/* Rebuilds the file (n bytes) from the layout. 0, or -1 when the layout is malformed, does not give n bytes, or holds
 * a Snappy page whose scratch (kc_scratch) is above scratch_max: the two buffers it allocates beside the stream table
 * (ncol is at most KC_MAXCOL) are sized by a page's length, read from the layout, and each is checked against
 * scratch_max first. *scratch (optional): the scratch of the largest Snappy page. */
static int kc_inverse(const uint8_t *t, size_t tn, uint8_t *out, size_t n, uint64_t scratch_max, uint64_t *scratch) {
    if (tn < 5 || memcmp(t, "KCL1", 4)) return -1;
    kc_rd H = {t, tn, 4}; uint64_t ncol;
    if (kc_rv(&H, &ncol) || ncol > KC_MAXCOL) return -1;
    const size_t ns = KC_NFIX + (size_t)KC_PERCOL * ncol;
    kc_rd *S = calloc(ns, sizeof *S); if (!S) return -1;
    uint8_t *u = NULL, *z = NULL; size_t ucap = 0, zcap = 0; int bad = 0; uint64_t smax = 0;
    { uint64_t at = 0, len;                                    /* the streams' bounds: lengths first, then the bytes */
      for (size_t k = 0; k < ns && !bad; k++) { if (kc_rv(&H, &len) || len > tn) bad = 1; else { S[k].n = (size_t)len; at += len; } }
      if (!bad && at != tn - H.i) bad = 1;
      size_t off = H.i; for (size_t k = 0; k < ns && !bad; k++) { S[k].p = t + off; off += S[k].n; } }
    size_t o = 0; kc_rd *C = &S[KC_CTRL];
    while (!bad) {
        uint64_t op, a; if (kc_rv(C, &op)) { bad = 1; break; }
        if (op == 2) break;
        if (op == 0) { if (kc_rv(C, &a) || a > n - o || kc_take(&S[KC_GAP], out + o, a)) bad = 1; else o += (size_t)a; continue; }
        if (op == 3) {                                          /* a buffer: len bytes of VAL col */
            uint64_t col; if (kc_rv(C, &col) || col >= ncol || kc_rv(C, &a) || a > n - o || kc_take(&S[KC_NFIX + (size_t)KC_PERCOL * col + KC_VAL], out + o, a)) bad = 1;
            else o += (size_t)a;
            continue;
        }
        if (op != 1) { bad = 1; break; }
        uint64_t hl, form; if (kc_rv(C, &hl) || hl > n - o || kc_take(&S[KC_HDR], out + o, hl) || kc_rv(C, &form)) { bad = 1; break; }
        o += (size_t)hl;
        if (form == 0) { if (kc_rv(C, &a) || a > n - o || kc_take(&S[KC_KEEP], out + o, a)) bad = 1; else o += (size_t)a; continue; }
        uint64_t var = 0, col, pre, lev, kind, cnt;
        if (form > 2 || (form == 2 && (kc_rv(C, &var) || var >= SNP_NVAR)) || kc_rv(C, &col) || col >= ncol || kc_rv(C, &pre) || kc_rv(C, &lev)
            || kc_rv(C, &kind) || kind > 2 || kc_rv(C, &cnt)) { bad = 1; break; }
        if (pre > n - o || kc_take(&S[KC_LEV], out + o, pre)) { bad = 1; break; }
        o += (size_t)pre;
        kc_rd *cs = S + KC_NFIX + (size_t)KC_PERCOL * col;
        /* the uncompressed part: in place (plain), or in u, then Snappy into the file (snappy). Its size is bounded by
         * the stream bytes it takes (a byte array adds the 4 length bytes it reads from LEN). */
        /* lev and cnt are each within the layout before they are added: a pair whose sum wraps (lev + cnt < lev) would
         * size the page below the levels that are then copied into it */
        if (lev > S[KC_LEV].n - S[KC_LEV].i || cnt > tn) { bad = 1; break; }
        uint64_t ulen = lev;
        if (kind == 2) {
            if (cnt > (cs[KC_LEN].n - cs[KC_LEN].i) / 4) { bad = 1; break; }
            const uint64_t room = cs[KC_BYT].n - cs[KC_BYT].i; uint64_t by = 0;
            for (uint64_t k = 0; k < cnt && by <= room; k++) by += snp_ld32(cs[KC_LEN].p + cs[KC_LEN].i + 4 * k);
            if (by > room) { bad = 1; break; }
            ulen += 4 * cnt + by;
        } else ulen += cnt;
        if (ulen > tn) { bad = 1; break; }
        uint8_t *d;
        if (form == 1) { if (ulen > n - o) { bad = 1; break; } d = out + o; }
        else {
            if (kc_scratch(ulen) > scratch_max) { bad = 1; break; }   /* before either buffer grows */
            if (kc_scratch(ulen) > smax) smax = kc_scratch(ulen);
            if (kc_grow(&u, &ucap, (size_t)ulen + 1)) { bad = 1; break; } d = u;
        }
        size_t w = 0;
        if (kc_take(&S[KC_LEV], d, lev)) { bad = 1; break; }
        w = (size_t)lev;
        if (kind == 2) {
            for (uint64_t k = 0; k < cnt && !bad; k++) {
                uint32_t l = snp_ld32(cs[KC_LEN].p + cs[KC_LEN].i);
                if (kc_take(&cs[KC_LEN], d + w, 4) || kc_take(&cs[KC_BYT], d + w + 4, l)) bad = 1;
                w += 4 + (size_t)l;
            }
        } else if (kc_take(&cs[kind == 1 ? KC_VAL : KC_OTH], d + w, cnt)) bad = 1;
        else w += (size_t)cnt;
        if (bad) break;
        if (form == 1) { o += w; continue; }
        if (kc_grow(&z, &zcap, snp_bound(w))) { bad = 1; break; }
        size_t zl = snp_compress(u, w, z, (int)var);
        if (zl > n - o) { bad = 1; break; }
        memcpy(out + o, z, zl); o += zl;
    }
    if (!bad) { size_t fl = S[KC_FOOT].n; if (fl != n - o) bad = 1; else { memcpy(out + o, S[KC_FOOT].p, fl); S[KC_FOOT].i = fl; o += fl; } }
    for (size_t k = 0; k < ns && !bad; k++) if (S[k].i != S[k].n) bad = 1;   /* every stream used up exactly */
    free(S); free(u); free(z);
    if (scratch) *scratch = smax;
    return bad || o != n ? -1 : 0;
}

/* a whole frame, coded by core/compress.c and decoded by core/decode.c (never a graph leaf): a name only */
static const kolmo_codec codec_kcol = { C_KCOL, "columnar", NULL, NULL, NULL, NULL };

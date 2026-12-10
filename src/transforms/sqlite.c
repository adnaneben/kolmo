/* SQLite database pages (route R14, codec 53): a whole SQLite 3 database file split into streams by what its bytes
 * are, and rebuilt from them byte for byte. Part of the single translation unit built from src/kolmo.c
 * (docs/LAYOUT.md); FORMAT.md section 7.5 has the layout.
 *
 * The file is a sequence of pages of one size (the header's page size). Each page becomes one of:
 *   - a b-tree page (flag 2, 5, 10 or 13) that parses cleanly: its header fields, the cell pointers (as the
 *     difference from where a freshly built page puts them), the cells, and the residue (every byte that is neither
 *     header, pointer nor cell: the unallocated gap, freeblocks, fragments, stale bytes, in page order). A cell's
 *     record is cut into its columns: per table (records grouped by b-tree kind and column count), per column, a type
 *     code and the value in a stream of its kind (integers, floats, text, blobs);
 *   - an overflow page (reached from a cell's overflow pointer): the next-page pointer and the data. When the
 *     chain belongs to one cell alone and the whole payload parses as a record, the record is split into its columns
 *     like any other and the chain keeps only its next pointers (and the stale tail of its last page);
 *   - any other page (freelist trunks, pointer maps, pages that do not parse): its bytes.
 * A write-ahead log (the -wal file) is taken the same way: its 32-byte header and each frame's 24-byte header go to
 * one stream, and each frame's page image is split as above (overflow pages are not followed in a log).
 * Other cells whose payload spills to overflow pages, and cells whose record does not parse canonically, keep their
 * payload as bytes. Nothing is guessed: the encoder runs the inverse on its own layout and the route is not taken unless that
 * gives back the input exactly, so any input either round-trips or stays on the normal path.
 *
 * Layout: header (32 bytes + class lengths), group table, stream directory, then the streams by class (structure,
 * type codes, integers, floats, text, blobs, residue, raw pages); the planner codes classes 0-1 and 2-7 as two parts
 * (plan/meta.c, mt_ksql). Integer-valued streams are LEB128 of zigzag values, or of zigzag differences (the
 * encoder picks the form with the smaller order-0 entropy); floats keep their 8 big-endian bytes. */

enum { SQ_CLS = 8, SQ_MAXCOL = 2047, SQ_MAXG = 1024, SQ_MAXGCOLS = 262144, SQ_NGLOB = 23, SQ_GST = 8, SQ_HDR = 16 + 8 * SQ_CLS };
/* global streams */
enum { SQ_PKIND, SQ_PFLAG, SQ_NCELL, SQ_CPTR, SQ_CSTART, SQ_FREEB, SQ_FRAG, SQ_CHILD, SQ_IKEY, SQ_NCOLT, SQ_NCOLI,
       SQ_RAWLEN, SQ_RAWROW, SQ_EXC, SQ_OVFP, SQ_RAWPAY, SQ_HDR100, SQ_RESID, SQ_RAWPG, SQ_OVNEXT, SQ_OVDATA, SQ_WALHDR, SQ_OVTAIL };
/* streams of a group column */
enum { SQ_TYPES, SQ_INTS, SQ_FLT, SQ_TXT, SQ_LEN, SQ_BLOB };
/* value streams (LEB128) among the global streams */
static const uint8_t sq_gval[SQ_NGLOB] = {0, 0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0};
static const uint8_t sq_gcls[SQ_NGLOB] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 5, 0, 6, 7, 0, 7, 0, 6};
static const uint8_t sq_cval[SQ_GST] = {0, 1, 0, 0, 1, 0, 0, 0};
static const uint8_t sq_ccls[SQ_GST] = {1, 2, 3, 4, 2, 5, 0, 0};

static inline uint32_t sq_be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static inline uint32_t sq_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static inline void sq_put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void sq_put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static inline uint64_t sq_le64(const uint8_t *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = v << 8 | p[i]; return v; }
static inline void sq_putle64(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> 8 * i); }
static inline uint32_t sq_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline void sq_putle32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* SQLite varints: 1-9 bytes, big-endian groups of 7 bits, the ninth byte whole */
static int sq_getvar(const uint8_t *p, size_t n, uint64_t *v) {
    uint64_t r = 0;
    for (int i = 0; i < 8; i++) {
        if ((size_t)i >= n) return 0;
        r = r << 7 | (p[i] & 0x7F);
        if (!(p[i] & 0x80)) { *v = r; return i + 1; }
    }
    if (n < 9) return 0;
    *v = r << 8 | p[8]; return 9;
}
static int sq_varlen(uint64_t v) { int l = 1; while (l < 9 && v >> (7 * l)) l++; return l; }
static int sq_putvar(uint8_t *p, uint64_t v) {
    int l = sq_varlen(v);
    if (l == 9) { p[8] = (uint8_t)v; v >>= 8; for (int i = 7; i >= 0; i--) { p[i] = (uint8_t)((v & 0x7F) | 0x80); v >>= 7; } return 9; }
    for (int i = l - 1; i >= 0; i--) { p[i] = (uint8_t)((v & 0x7F) | (i == l - 1 ? 0 : 0x80)); v >>= 7; }
    return l;
}
/* the record header size SQLite writes for serial types whose varints take h bytes */
static uint64_t sq_hsize(uint64_t h) { for (int l = 1; l <= 9; l++) if (sq_varlen(h + (uint64_t)l) == l) return h + (uint64_t)l; return 0; }
/* body size of a serial type */
static uint64_t sq_stsize(uint64_t st) {
    static const uint8_t w[12] = {0, 1, 2, 3, 4, 6, 8, 8, 0, 0, 0, 0};
    return st < 12 ? w[st] : (st - 12) / 2;
}
/* the serial type SQLite chooses for an integer (types 8 and 9 from schema format 4) */
static uint64_t sq_intst(int64_t v, int f4) {
    if (f4 && (v == 0 || v == 1)) return 8 + (uint64_t)v;
    if (v >= -128 && v <= 127) return 1;
    if (v >= -32768 && v <= 32767) return 2;
    if (v >= -8388608 && v <= 8388607) return 3;
    if (v >= INT32_MIN && v <= INT32_MAX) return 4;
    if (v >= -((int64_t)1 << 47) && v < ((int64_t)1 << 47)) return 5;
    return 6;
}
/* local payload bytes of a cell with payload p on a page of usable size u (index: index b-tree) */
static uint64_t sq_local(uint64_t p, uint32_t u, int index) {
    uint64_t x = index ? (uint64_t)(u - 12) * 64 / 255 - 23 : (uint64_t)u - 35, m = (uint64_t)(u - 12) * 32 / 255 - 23;
    if (p <= x) return p;
    uint64_t k = m + (p - m) % (u - 4);
    return k <= x ? k : m;
}

/* ------------------------------------------------------------------ encoder */

/* The encoder's large buffers (streams, values, the layout, the check) are mapped, not malloc'ed: unmapped, their pages
 * go back to the system at once. Freed malloc memory can stay resident (macOS keeps it), and the route codes the
 * layout at ultra right after building it, so what the transform leaves behind would add to ultra's peak. */
#include <sys/mman.h>
#define SQ_BIG ((size_t)256 << 10)
static void *sq_big(size_t n) {
    if (n < SQ_BIG) return malloc(n ? n : 1);
    void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}
static void sq_bigfree(void *p, size_t n) { if (p) { if (n < SQ_BIG) free(p); else munmap(p, n); } }
/* p (capacity old, used bytes kept) grown to n; NULL on failure, p untouched */
static void *sq_bigrealloc(void *p, size_t old, size_t used, size_t n) {
    if (n < SQ_BIG && old < SQ_BIG) return realloc(p, n ? n : 1);
    void *q = sq_big(n); if (!q) return NULL;
    if (used) memcpy(q, p, used);
    sq_bigfree(p, old); return q;
}
/* the layout sq_transform returned */
static void sq_layout_free(uint8_t *t, size_t tn) { sq_bigfree(t, tn); }

typedef struct { uint8_t *b; size_t n, cap; int64_t *v; size_t vn, vcap; uint32_t id; uint8_t val, cls, mode; } sq_ws;
typedef struct { uint32_t key; uint32_t ncols; sq_ws **s; } sq_grp;   /* key: kind << 16 | ncols; s: (ncols + 1) * SQ_GST */
/* a cell whose payload spills (pass 1): its page, offset, local payload, chain head; owned: its record is split */
typedef struct sq_cand { uint32_t pg, off, lp, loc, head, ncols; uint64_t pay; uint8_t index, owned; } sq_cand;
typedef struct {
    sq_ws g[SQ_NGLOB]; sq_grp *G; uint32_t ng, gcols; int32_t ht[4096]; int f4, fail; uint32_t P, U;
    sq_cand *cd; size_t ncd, cdcap, cur;     /* spilling cells in page order; cur: pass 2's position */
    const uint8_t *s; uint32_t npages;       /* the database (overflow chains) */
    uint8_t *pay; size_t paycap;             /* a whole spilled payload */
} sq_enc;

static int sq_wb(sq_enc *E, sq_ws *w, const uint8_t *p, size_t k) {
    if (w->cap - w->n < k) {
        size_t c = w->cap ? w->cap : 4096; while (c - w->n < k) { if (c > SIZE_MAX / 2) { E->fail = 1; return -1; } c *= 2; }
        uint8_t *nb = sq_bigrealloc(w->b, w->cap, w->n, c); if (!nb) { E->fail = 1; return -1; }
        w->b = nb; w->cap = c;
    }
    if (k) memcpy(w->b + w->n, p, k);
    w->n += k; return 0;
}
static int sq_wv(sq_enc *E, sq_ws *w, int64_t v) {
    if (w->vn == w->vcap) {
        size_t c = w->vcap ? w->vcap * 2 : 1024; int64_t *nv = sq_bigrealloc(w->v, w->vcap * sizeof *nv, w->vn * sizeof *nv, c * sizeof *nv);
        if (!nv) { E->fail = 1; return -1; }
        w->v = nv; w->vcap = c;
    }
    w->v[w->vn++] = v; return 0;
}
/* the group of records of a b-tree kind (0 table, 1 index) and column count; -1 when the caps are reached */
static int sq_group(sq_enc *E, uint32_t kind, uint32_t ncols) {
    uint32_t key = kind << 16 | ncols, h = (key * 2654435761u) >> 20;
    for (;;) {
        int32_t g = E->ht[h];
        if (g < 0) break;
        if (E->G[g].key == key) return g;
        h = (h + 1) & 4095;
    }
    if (E->ng >= SQ_MAXG || E->gcols + ncols + 1 > SQ_MAXGCOLS) return -1;
    sq_grp *ng = realloc(E->G, (E->ng + 1) * sizeof *ng); if (!ng) { E->fail = 1; return -1; }
    E->G = ng; sq_grp *g = &E->G[E->ng];
    g->key = key; g->ncols = ncols; g->s = calloc((size_t)(ncols + 1) * SQ_GST, sizeof *g->s);
    if (!g->s) { E->fail = 1; return -1; }
    E->ht[h] = (int32_t)E->ng; E->gcols += ncols + 1;
    return (int)E->ng++;
}
static sq_ws *sq_gs(sq_enc *E, int g, int col, int st) {
    sq_grp *G = &E->G[g]; sq_ws **p = &G->s[(size_t)(col + 1) * SQ_GST + st];
    if (!*p) {
        *p = calloc(1, sizeof **p); if (!*p) { E->fail = 1; return NULL; }
        (*p)->id = 64 + ((uint32_t)g * (SQ_MAXCOL + 1) + (uint32_t)(col + 1)) * SQ_GST + (uint32_t)st;
        (*p)->val = sq_cval[st]; (*p)->cls = sq_ccls[st]; (*p)->mode = 0;
    }
    return *p;
}

/* a cell's record split into its group's streams; 0, or -1 when it does not parse canonically (the caller keeps
 * the payload as bytes). ncodes: the column count written by the caller */
typedef struct { uint64_t st[SQ_MAXCOL], hs; } sq_rec;
static int sq_record_ok(const uint8_t *p, size_t n, sq_rec *R, uint32_t *ncols) {
    uint64_t hs; int l = sq_getvar(p, n, &hs);
    if (!l || sq_varlen(hs) != l || hs > n || hs < (uint64_t)l) return -1;
    size_t i = (size_t)l; uint32_t k = 0; uint64_t body = 0, h = 0;
    while (i < hs) {
        uint64_t st; int m = sq_getvar(p + i, (size_t)hs - i, &st);
        if (!m || sq_varlen(st) != m || k >= SQ_MAXCOL || st > ((uint64_t)1 << 40)) return -1;
        R->st[k++] = st; i += (size_t)m; h += (uint64_t)m; body += sq_stsize(st);
    }
    if (i != hs || sq_hsize(h) != hs || body != n - hs) return -1;
    R->hs = hs; *ncols = k; return 0;
}
static void sq_record_put(sq_enc *E, int g, const uint8_t *p, const sq_rec *R, uint32_t ncols) {
    size_t o = (size_t)R->hs;
    for (uint32_t j = 0; j < ncols; j++) {
        uint64_t st = R->st[j], sz = sq_stsize(st); const uint8_t *b = p + o; uint8_t code;
        sq_ws *T = sq_gs(E, g, (int)j, SQ_TYPES); if (!T) return;
        if (st == 0) code = 0;
        else if ((st >= 1 && st <= 6) || st == 8 || st == 9) {
            int64_t v = st == 8 ? 0 : st == 9 ? 1 : (int64_t)(int8_t)b[0];
            for (uint64_t q = 1; st < 8 && q < sz; q++) v = (int64_t)((uint64_t)v << 8 | b[q]);
            code = sq_intst(v, E->f4) == st ? 1 : 6;
            if (code == 6) sq_wv(E, &E->g[SQ_EXC], (int64_t)st);
            if (code == 1 || st <= 6) { sq_ws *w = sq_gs(E, g, (int)j, SQ_INTS); if (w) sq_wv(E, w, v); }
        } else if (st == 7) { code = 2; sq_ws *w = sq_gs(E, g, (int)j, SQ_FLT); if (w) sq_wb(E, w, b, 8); }
        else if (st >= 12 && !(st & 1)) {
            code = 5; sq_ws *L = sq_gs(E, g, (int)j, SQ_LEN), *w = sq_gs(E, g, (int)j, SQ_BLOB);
            if (L && w) { sq_wv(E, L, (int64_t)sz); sq_wb(E, w, b, (size_t)sz); }
        } else if (st >= 13) {
            sq_ws *w = sq_gs(E, g, (int)j, SQ_TXT); if (!w) return;
            if (!memchr(b, '\n', (size_t)sz)) { code = 3; sq_wb(E, w, b, (size_t)sz); sq_wb(E, w, (const uint8_t *)"\n", 1); }
            else { code = 4; sq_ws *L = sq_gs(E, g, (int)j, SQ_LEN); if (L) sq_wv(E, L, (int64_t)sz); sq_wb(E, w, b, (size_t)sz); }
        } else { code = 6; sq_wv(E, &E->g[SQ_EXC], (int64_t)st); }   /* 10, 11: reserved, no body */
        sq_wb(E, T, &code, 1);
        o += (size_t)sz;
    }
}

/* the whole payload of a spilling cell into E->pay: the local part, then each overflow page's data along the chain.
 * Returns the last chain page (1-based) and sets *tail to the bytes of it the payload uses, or 0 when the chain leaves
 * the file. */
static uint32_t sq_assemble(sq_enc *E, const sq_cand *c, uint32_t *tail) {
    const uint32_t U = E->U; uint64_t rem = c->pay - c->loc;
    if (c->pay > E->paycap) {
        uint8_t *nb = sq_bigrealloc(E->pay, E->paycap, 0, (size_t)c->pay); if (!nb) { E->fail = 1; return 0; }
        E->pay = nb; E->paycap = (size_t)c->pay;
    }
    memcpy(E->pay, E->s + (size_t)c->pg * E->P + c->lp, c->loc);
    size_t o = c->loc; uint32_t q = c->head, last = 0;
    while (rem) {
        if (q < 2 || q > E->npages) return 0;
        const uint8_t *d = E->s + (size_t)(q - 1) * E->P; uint32_t k = rem < U - 4 ? (uint32_t)rem : U - 4;
        memcpy(E->pay + o, d + 4, k); o += k; rem -= k; last = q; *tail = k;
        q = sq_be32(d);
    }
    return last;
}

/* one b-tree page: 1 when it parses (and is then written), 0 when it does not (nothing written). pass1: spilling
 * cells are listed (E->cd), nothing is written. cov: U bytes of scratch. */
typedef struct { uint32_t off, size, psz, loc, hsz; uint64_t pay, key; int rec; uint32_t ncols; const void *cand; } sq_cell;
static int sq_btree(sq_enc *E, uint32_t pg, const uint8_t *d, uint32_t h, uint8_t *cov, sq_cell *C, sq_rec *R, int pass1, int write) {
    const uint32_t U = E->U; uint8_t f = d[h]; const size_t ncd0 = E->ncd;
    if (f != 2 && f != 5 && f != 10 && f != 13) return 0;
    const int interior = f == 2 || f == 5, index = f == 2 || f == 10, hsz = interior ? 12 : 8;
    uint32_t nc = sq_be16(d + h + 3), pe = h + (uint32_t)hsz + 2 * nc;
    if (pe > U) return 0;
    memset(cov, 0, U); memset(cov, 1, pe);
    for (uint32_t i = 0; i < nc; i++) {
        sq_cell *c = &C[i]; uint32_t off = sq_be16(d + h + (uint32_t)hsz + 2 * i), q = off;
        if (off < pe || off >= U) { E->ncd = ncd0; return 0; }
        size_t lim = U - off; int l;
        c->off = off; c->rec = 0; c->loc = 0; c->pay = 0; c->key = 0;
        if (interior) { if (lim < 4) { E->ncd = ncd0; return 0; } q += 4; }
        if (f == 5) {                                          /* table interior: child, key */
            l = sq_getvar(d + q, U - q, &c->key); if (!l || sq_varlen(c->key) != l) { E->ncd = ncd0; return 0; }
            q += (uint32_t)l;
        } else {
            l = sq_getvar(d + q, U - q, &c->pay); if (!l || sq_varlen(c->pay) != l || c->pay > ((uint64_t)1 << 40)) { E->ncd = ncd0; return 0; }
            q += (uint32_t)l;
            if (f == 13) { l = sq_getvar(d + q, U - q, &c->key); if (!l || sq_varlen(c->key) != l) { E->ncd = ncd0; return 0; } q += (uint32_t)l; }
            c->hsz = q - off;
            uint64_t loc = sq_local(c->pay, U, index);
            if (loc > U - q || (loc < c->pay && loc + 4 > U - q)) { E->ncd = ncd0; return 0; }
            c->loc = (uint32_t)loc;
            if (loc < c->pay && pass1) {                       /* a spilling cell: the caller follows its chain */
                if (E->ncd == E->cdcap) {
                    size_t nc2 = E->cdcap ? E->cdcap * 2 : 256; sq_cand *nb = realloc(E->cd, nc2 * sizeof *nb);
                    if (!nb) { E->fail = 1; E->ncd = ncd0; return 0; }
                    E->cd = nb; E->cdcap = nc2;
                }
                E->cd[E->ncd++] = (sq_cand){pg, off, q, (uint32_t)loc, sq_be32(d + q + loc), 0, c->pay, (uint8_t)index, 0};
            }
            q += (uint32_t)loc + (loc < c->pay ? 4 : 0);
        }
        c->size = q - off;
        for (uint32_t k = off; k < q; k++) { if (cov[k]) { E->ncd = ncd0; return 0; } cov[k] = 1; }
    }
    if (!write) return 1;
    /* records: grouped by kind and column count; a cell keeps its payload as bytes when its record does not parse */
    while (E->cur < E->ncd && E->cd[E->cur].pg < pg) E->cur++;
    for (uint32_t i = 0; i < nc; i++) {
        sq_cell *c = &C[i];
        if (f == 5) continue;
        if (c->loc != c->pay) {                                /* spilling: split only when pass 1 gave it its chain */
            sq_cand *cd = E->cur < E->ncd && E->cd[E->cur].pg == pg && E->cd[E->cur].off == c->off ? &E->cd[E->cur++] : NULL;
            if (cd && cd->owned) { c->rec = 2; c->ncols = cd->ncols; c->cand = cd; }
            continue;
        }
        uint32_t k;
        if (!sq_record_ok(d + c->off + c->hsz, c->loc, R, &k)) {
            int g = sq_group(E, index, k);
            if (g >= 0) { c->rec = 1; c->ncols = k; }
        }
    }
    if (E->fail) return 0;
    sq_wb(E, &E->g[SQ_PKIND], (const uint8_t *)"\1", 1);
    sq_wb(E, &E->g[SQ_PFLAG], &f, 1);
    sq_wv(E, &E->g[SQ_NCELL], nc);
    sq_wb(E, &E->g[SQ_FRAG], d + h + 7, 1);
    sq_wv(E, &E->g[SQ_FREEB], sq_be16(d + h + 1));
    if (interior) sq_wv(E, &E->g[SQ_CHILD], sq_be32(d + h + 8));
    uint32_t prev = U, low = U;
    for (uint32_t i = 0; i < nc; i++) {
        sq_cell *c = &C[i]; const uint8_t *p = d + c->off;
        if (interior) sq_wv(E, &E->g[SQ_CHILD], sq_be32(p));
        if (f == 5) sq_wv(E, &E->g[SQ_IKEY], (int64_t)c->key);
        else {
            sq_ws *nw = &E->g[index ? SQ_NCOLI : SQ_NCOLT];
            if (c->rec) {
                int g = sq_group(E, index, c->ncols);
                sq_wv(E, nw, (int64_t)c->ncols + 1);
                if (f == 13) { sq_ws *w = sq_gs(E, g, -1, SQ_INTS); if (w) sq_wv(E, w, (int64_t)c->key); }
                uint32_t k;
                if (c->rec == 2) {                             /* the whole payload, then the chain head and last tail */
                    const sq_cand *cd = c->cand; uint32_t tail = 0, last = sq_assemble(E, cd, &tail);
                    if (!last || sq_record_ok(E->pay, (size_t)cd->pay, R, &k)) { E->fail = 1; return 0; }
                    sq_record_put(E, g, E->pay, R, k);
                    sq_wv(E, &E->g[SQ_OVFP], cd->head);
                    sq_wb(E, &E->g[SQ_OVTAIL], E->s + (size_t)(last - 1) * E->P + 4 + tail, U - 4 - tail);
                } else {
                    sq_record_ok(p + c->hsz, c->loc, R, &k);
                    sq_record_put(E, g, p + c->hsz, R, k);
                }
            } else {
                sq_wv(E, nw, 0);
                sq_wv(E, &E->g[SQ_RAWLEN], (int64_t)c->pay);
                if (f == 13) sq_wv(E, &E->g[SQ_RAWROW], (int64_t)c->key);
                sq_wb(E, &E->g[SQ_RAWPAY], p + c->hsz, c->loc);
                if (c->loc < c->pay) sq_wv(E, &E->g[SQ_OVFP], sq_be32(p + c->hsz + c->loc));
            }
        }
        uint32_t span = c->size < 4 ? 4 : c->size, pred = prev >= span ? prev - span : 0;
        sq_wv(E, &E->g[SQ_CPTR], (int64_t)c->off - (int64_t)pred);
        prev = c->off; if (c->off < low) low = c->off;
    }
    sq_wv(E, &E->g[SQ_CSTART], (int64_t)sq_be16(d + h + 5) - (int64_t)(low & 0xFFFF));
    /* residue: every byte not covered, in page order */
    for (uint32_t k = pe; k < U;) {
        if (cov[k]) { k++; continue; }
        uint32_t e = k; while (e < U && !cov[e]) e++;
        sq_wb(E, &E->g[SQ_RESID], d + k, e - k); k = e;
    }
    return E->fail ? 0 : 1;
}

/* log2(x) in 1/256 bits, integers only (the choice it feeds must not depend on the C library) */
static uint64_t sq_lg(uint64_t x) {
    if (!x) return 0;
    int e = 63 - __builtin_clzll(x); uint64_t r = (uint64_t)e << 8;
    uint64_t m = e >= 31 ? x >> (e - 31) : x << (31 - e);      /* 1.31 fixed point in [1, 2) */
    for (int b = 7; b >= 0; b--) { m = (m * m) >> 31; if (m >= ((uint64_t)1 << 32)) { m >>= 1; r |= (uint64_t)1 << b; } }
    return r;
}
/* order-0 entropy of a byte string, in 1/256 bits (for the choice of a value stream's form) */
static uint64_t sq_entropy(const uint8_t *p, size_t n) {
    uint64_t c[256] = {0}, s = 0, ln = sq_lg(n); for (size_t i = 0; i < n; i++) c[p[i]]++;
    for (int i = 0; i < 256; i++) if (c[i]) s += c[i] * (ln - sq_lg(c[i]));
    return s;
}
static size_t sq_leb(uint8_t *p, uint64_t v) { size_t k = 0; while (v >= 128) { p[k++] = (uint8_t)(v | 128); v >>= 7; } p[k++] = (uint8_t)v; return k; }
static inline uint64_t sq_zz(int64_t v) { return ((uint64_t)v << 1) ^ (uint64_t)(v >> 63); }
static inline int64_t sq_unzz(uint64_t u) { return (int64_t)(u >> 1) ^ -(int64_t)(u & 1); }
/* a value stream as bytes: mode 0 zigzag values, 1 zigzag differences (the smaller by order-0 entropy) */
static int sq_serialize(sq_ws *w) {
    if (!w->val) return 0;
    size_t cap = w->vn * 10 + 1; uint8_t *a = sq_big(cap), *b = sq_big(cap); if (!a || !b) { sq_bigfree(a, cap); sq_bigfree(b, cap); return -1; }
    size_t na = 0, nb = 0; uint64_t prev = 0;
    for (size_t i = 0; i < w->vn; i++) {
        na += sq_leb(a + na, sq_zz(w->v[i]));
        nb += sq_leb(b + nb, sq_zz((int64_t)((uint64_t)w->v[i] - prev))); prev = (uint64_t)w->v[i];
    }
    int d = sq_entropy(b, nb) + 64 * 256 < sq_entropy(a, na);
    sq_bigfree(w->b, w->cap); sq_bigfree(w->v, w->vcap * sizeof *w->v); w->v = NULL; w->vcap = 0;
    if (d) { sq_bigfree(a, cap); w->b = b; w->n = nb; } else { sq_bigfree(b, cap); w->b = a; w->n = na; }
    w->cap = cap; w->mode = (uint8_t)d; return 0;
}
static int sq_ws_cmp(const void *x, const void *y) {
    const sq_ws *a = *(sq_ws *const *)x, *b = *(sq_ws *const *)y;
    if (a->cls != b->cls) return a->cls < b->cls ? -1 : 1;
    return a->id < b->id ? -1 : a->id > b->id;
}

static int sq_inverse(const uint8_t *t, size_t tn, uint8_t *out, size_t n);
/* 1 when s starts like a SQLite database or write-ahead log (the first 16 bytes are enough) */
static int sq_magic(const uint8_t *s, size_t n) {
    return n >= 16 && (!memcmp(s, "SQLite format 3", 16) || ((sq_be32(s) | 1) == 0x377f0683u && sq_be32(s + 4) == 3007000));
}
/* the layout of a SQLite database or write-ahead log, or NULL when s is not one this route takes (or the layout would
 * not rebuild it) */
static uint8_t *sq_transform(const uint8_t *s, size_t n, size_t *tn) {
    *tn = 0;
    if (n < 512 || n > UINT32_MAX || !sq_magic(s, n)) return NULL;
    const int wal = s[0] == 0x37;
    uint32_t P, npages, f4 = 1;
    if (wal) {                                                 /* 32-byte header, frames of a 24-byte header and a page */
        P = sq_be32(s + 8);
        if (P < 512 || P > 65536 || (P & (P - 1)) || n < 32 || (n - 32) % (P + 24) || n == 32) return NULL;
        npages = (uint32_t)((n - 32) / (P + 24));
        for (uint32_t f = 0; f < npages; f++) {                /* the schema format from the first image of page 1 */
            const uint8_t *fh = s + 32 + (size_t)f * (P + 24);
            if (sq_be32(fh) == 1) { f4 = sq_be32(fh + 24 + 44) >= 4; break; }
        }
    } else {
        P = sq_be16(s + 16); if (P == 1) P = 65536;
        if (P < 512 || P > 65536 || (P & (P - 1)) || s[20] != 0 || n % P || s[21] != 64 || s[22] != 32 || s[23] != 32) return NULL;
        npages = (uint32_t)(n / P); f4 = sq_be32(s + 44) >= 4;
    }
    sq_enc *E = calloc(1, sizeof *E); uint8_t *cov = malloc(P), *spill = calloc(npages, 1), *out = NULL;
    sq_cell *C = malloc((P / 2 + 1) * sizeof *C); sq_rec *R = malloc(sizeof *R);
    if (!E || !cov || !spill || !C || !R) goto fail;
    E->P = P; E->U = P; E->f4 = (int)f4;
    memset(E->ht, -1, sizeof E->ht);
    for (int k = 0; k < SQ_NGLOB; k++) { E->g[k].id = (uint32_t)k; E->g[k].val = sq_gval[k]; E->g[k].cls = sq_gcls[k]; }
    if (wal) {
        sq_wb(E, &E->g[SQ_WALHDR], s, 32);
        for (uint32_t f = 0; f < npages && !E->fail; f++) {
            const uint8_t *fh = s + 32 + (size_t)f * (P + 24), *d = fh + 24; const uint32_t h = sq_be32(fh) == 1 ? 100 : 0;
            sq_wb(E, &E->g[SQ_WALHDR], fh, 24);
            if (sq_btree(E, f, d, h, cov, C, R, 0, 1)) { if (h) sq_wb(E, &E->g[SQ_HDR100], d, 100); continue; }
            sq_wb(E, &E->g[SQ_PKIND], (const uint8_t *)"\0", 1);
            sq_wb(E, &E->g[SQ_RAWPG], d, P);
        }
        npages = 0;                                            /* no database pages below */
    }
    E->s = s; E->npages = npages;
    /* pass 1: the spilling cells of every page that parses, and their overflow chains. spill[]: bit 2 an overflow page,
     * bits 4-7 how many chains reach it (saturating); bit 1 an overflow page whose data a record rebuilds */
    for (uint32_t pg = 0; pg < npages; pg++) sq_btree(E, pg, s + (size_t)pg * P, pg ? 0 : 100, cov, C, R, 1, 0);
    if (E->fail) goto fail;
    uint64_t budget = 2 * (uint64_t)npages;                    /* chain steps: legitimate chains are disjoint */
    for (size_t k = 0; k < E->ncd; k++) {
        sq_cand *c = &E->cd[k]; uint64_t rem = c->pay - c->loc; uint32_t q = c->head; int ok = 1;
        if (rem > (uint64_t)npages * (P - 4) || (rem + P - 5) / (P - 4) > budget) { c->owned = 0; continue; }
        budget -= (rem + P - 5) / (P - 4);
        while (rem) {
            if (q < 2 || q > npages) { ok = 0; break; }
            uint8_t *m = &spill[q - 1]; *m |= 4; if ((*m >> 4) < 15) *m = (uint8_t)(*m + 16);
            rem -= rem < P - 4 ? rem : P - 4; q = sq_be32(s + (size_t)(q - 1) * P);
        }
        c->owned = (uint8_t)ok;
    }
    for (size_t k = 0; k < E->ncd; k++) {                      /* owned: its chain is whole and reached by it alone */
        sq_cand *c = &E->cd[k]; uint64_t rem = c->pay - c->loc; uint32_t q = c->head, tail;
        if (!c->owned || (spill[c->pg] & 4)) { c->owned = 0; continue; }
        while (rem && (spill[q - 1] >> 4) == 1 && q - 1 != c->pg) { rem -= rem < P - 4 ? rem : P - 4; q = sq_be32(s + (size_t)(q - 1) * P); }
        uint32_t k2;
        c->owned = !rem && sq_assemble(E, c, &tail) && !sq_record_ok(E->pay, (size_t)c->pay, R, &k2) && sq_group(E, c->index, k2) >= 0;
        if (E->fail) goto fail;
        c->ncols = k2;
        if (c->owned) { rem = c->pay - c->loc; q = c->head; while (rem) { spill[q - 1] |= 2; rem -= rem < P - 4 ? rem : P - 4; q = sq_be32(s + (size_t)(q - 1) * P); } }
    }
    /* pass 2 */
    for (uint32_t pg = 0; pg < npages && !E->fail; pg++) {
        const uint8_t *d = s + (size_t)pg * P;
        if (pg && (spill[pg] & 4)) {                           /* overflow page: kind 3 when a record holds its data */
            sq_wb(E, &E->g[SQ_PKIND], spill[pg] & 2 ? (const uint8_t *)"\3" : (const uint8_t *)"\2", 1);
            sq_wv(E, &E->g[SQ_OVNEXT], (int64_t)sq_be32(d) - (int64_t)(pg + 2));
            if (!(spill[pg] & 2)) sq_wb(E, &E->g[SQ_OVDATA], d + 4, P - 4);
            continue;
        }
        if (sq_btree(E, pg, d, pg ? 0 : 100, cov, C, R, 0, 1)) { if (!pg) sq_wb(E, &E->g[SQ_HDR100], d, 100); continue; }
        sq_wb(E, &E->g[SQ_PKIND], (const uint8_t *)"\0", 1);
        sq_wb(E, &E->g[SQ_RAWPG], d, P);
    }
    if (E->fail) goto fail;
    {   /* every non-empty stream, by class then id */
        size_t ns = 0, cap = SQ_NGLOB; sq_ws **L = malloc(cap * sizeof *L); if (!L) goto fail;
        for (int k = 0; k < SQ_NGLOB; k++) L[ns++] = &E->g[k];
        for (uint32_t g = 0; g < E->ng; g++) for (size_t k = 0; k < (size_t)(E->G[g].ncols + 1) * SQ_GST; k++) if (E->G[g].s[k]) {
            if (ns == cap) { sq_ws **nl = realloc(L, cap * 2 * sizeof *nl); if (!nl) { free(L); goto fail; } L = nl; cap *= 2; }
            L[ns++] = E->G[g].s[k];
        }
        size_t w = 0;
        for (size_t k = 0; k < ns; k++) {
            if (sq_serialize(L[k])) { free(L); goto fail; }
            if (L[k]->n) L[w++] = L[k];
        }
        ns = w;
        qsort(L, ns, sizeof *L, sq_ws_cmp);
        uint64_t clen[SQ_CLS] = {0}, data = 0;
        size_t hcap = SQ_HDR + 10 + (size_t)E->ng * 10 + 10 + ns * 22;
        uint8_t *H = malloc(hcap); if (!H) { free(L); goto fail; }
        size_t hn = SQ_HDR;
        hn += sq_leb(H + hn, E->ng);
        for (uint32_t g = 0; g < E->ng; g++) hn += sq_leb(H + hn, E->G[g].key);
        hn += sq_leb(H + hn, ns);
        for (size_t k = 0; k < ns; k++) {
            hn += sq_leb(H + hn, L[k]->id); H[hn++] = L[k]->mode; hn += sq_leb(H + hn, L[k]->n);
            clen[L[k]->cls] += L[k]->n; data += L[k]->n;
        }
        memcpy(H, "KSQL", 4); H[4] = 1; H[5] = (uint8_t)(E->f4 | wal << 1); H[6] = (uint8_t)__builtin_ctz(P); H[7] = SQ_CLS;
        sq_putle32(H + 8, (uint32_t)hn); sq_putle32(H + 12, wal ? (uint32_t)((n - 32) / (P + 24)) : npages);
        for (int c = 0; c < SQ_CLS; c++) sq_putle64(H + 16 + 8 * c, clen[c]);
        if (hn + data > 3 * (uint64_t)n + ((uint64_t)1 << 20) || hn > UINT32_MAX) { free(H); free(L); goto fail; }
        out = sq_big(hn + data); if (!out) { free(H); free(L); goto fail; }
        memcpy(out, H, hn); size_t o = hn;
        for (size_t k = 0; k < ns; k++) { memcpy(out + o, L[k]->b, L[k]->n); o += L[k]->n; }
        free(H); free(L);
        *tn = o;
    }
fail:
    if (E) {
        for (int k = 0; k < SQ_NGLOB; k++) { sq_bigfree(E->g[k].b, E->g[k].cap); sq_bigfree(E->g[k].v, E->g[k].vcap * sizeof *E->g[k].v); }
        for (uint32_t g = 0; g < E->ng; g++) {
            for (size_t k = 0; k < (size_t)(E->G[g].ncols + 1) * SQ_GST; k++) if (E->G[g].s[k]) { sq_ws *w = E->G[g].s[k]; sq_bigfree(w->b, w->cap); sq_bigfree(w->v, w->vcap * sizeof *w->v); free(w); }
            free(E->G[g].s);
        }
        free(E->G); free(E->cd); sq_bigfree(E->pay, E->paycap); free(E);
    }
    free(cov); free(spill); free(C); free(R);
    if (out) {                                                 /* the layout is kept only when it rebuilds the input */
        uint8_t *chk = sq_big(n);
        int ok = chk && !sq_inverse(out, *tn, chk, n) && !memcmp(chk, s, n);
        sq_bigfree(chk, n);
        if (!ok) { sq_layout_free(out, *tn); out = NULL; *tn = 0; }
    }
    return out;
}

/* ------------------------------------------------------------------ decoder (reads untrusted bytes) */

typedef struct { const uint8_t *b; size_t n, i; uint64_t prev; uint8_t mode; } sq_rd;
/* k bytes of r; an absent stream (b NULL) gives a valid pointer for k = 0, so memcpy never sees NULL */
static int sq_rbytes(sq_rd *r, size_t k, const uint8_t **p) {
    static const uint8_t none[1];
    if (!r || r->n - r->i < k) return -1;
    *p = r->b ? r->b + r->i : none; r->i += k; return 0;
}
static int sq_rval(sq_rd *r, int64_t *v) {
    if (!r) return -1;
    uint64_t u = 0; int s = 0;
    for (;;) {
        if (r->i >= r->n || s > 63) return -1;
        uint8_t c = r->b[r->i++]; u |= (uint64_t)(c & 127) << s; s += 7;
        if (!(c & 128)) break;
    }
    int64_t x = sq_unzz(u);
    if (r->mode == 1) { x = (int64_t)((uint64_t)x + r->prev); r->prev = (uint64_t)x; }
    *v = x; return 0;
}
static int sq_rflt(sq_rd *r, uint8_t *p) {
    const uint8_t *q; if (sq_rbytes(r, 8, &q)) return -1;
    memcpy(p, q, 8); return 0;
}
static int sq_rdone(const sq_rd *r) { return r->i == r->n; }

typedef struct { uint32_t key, ncols; sq_rd **s; } sq_dgrp;
typedef struct {
    sq_rd g[SQ_NGLOB]; sq_dgrp *G; uint32_t ng; sq_rd *all; size_t ns; int f4; uint32_t U; int16_t gi[2][SQ_MAXCOL + 1];
    uint8_t *out, *kind; uint32_t npages; size_t lim;       /* the pages; each page's kind (4: an overflow page filled) */
} sq_dec;
/* a buffer that grows up to a limit (a record is at most the size of the file) */
typedef struct { uint8_t *p; size_t cap; } sq_buf;
static int sq_need(sq_buf *b, size_t k, size_t lim) {
    if (k > lim) return -1;
    if (k <= b->cap) return 0;
    size_t c = b->cap * 2; if (c < k) c = k; if (c > lim) c = lim;
    uint8_t *q = realloc(b->p, c + 64); if (!q) return -1;
    b->p = q; b->cap = c; return 0;
}

static sq_rd *sq_dgs(sq_dec *D, int g, int col, int st) { return D->G[g].s[(size_t)(col + 1) * SQ_GST + st]; }
static int sq_dfind(const sq_dec *D, uint32_t kind, uint32_t ncols) {
    return kind < 2 && ncols <= SQ_MAXCOL ? D->gi[kind][ncols] : -1;
}
/* one record into rec, its bodies built first in bb (both at most D->lim bytes): returns its length or -1 */
static int64_t sq_drecord(sq_dec *D, int g, sq_buf *rb, sq_buf *bf) {
    uint32_t nc = D->G[g].ncols; uint8_t hb[SQ_MAXCOL * 9 + 9]; size_t h = 0, body = 0; const size_t lim = D->lim; uint8_t *bb;
    for (uint32_t j = 0; j < nc; j++) {
        const uint8_t *c; if (sq_rbytes(sq_dgs(D, g, (int)j, SQ_TYPES), 1, &c)) return -1;
        uint64_t st = 0; int64_t v = 0, len; const uint8_t *p;
        switch (*c) {
        case 0: st = 0; break;
        case 1: if (sq_rval(sq_dgs(D, g, (int)j, SQ_INTS), &v)) return -1; st = sq_intst(v, D->f4); break;
        case 2: st = 7; if (sq_need(bf, body + 8, lim) || sq_rflt(sq_dgs(D, g, (int)j, SQ_FLT), bf->p + body)) return -1; body += 8; break;
        case 3: {
            sq_rd *r = sq_dgs(D, g, (int)j, SQ_TXT); if (!r || r->i >= r->n) return -1;
            const uint8_t *e = memchr(r->b + r->i, '\n', r->n - r->i); if (!e) return -1;
            size_t l = (size_t)(e - (r->b + r->i)); if (l > lim || sq_need(bf, body + l, lim)) return -1;
            memcpy(bf->p + body, r->b + r->i, l); body += l; r->i += l + 1; st = 13 + 2 * (uint64_t)l; break;
        }
        case 4: case 5:
            if (sq_rval(sq_dgs(D, g, (int)j, SQ_LEN), &len) || len < 0 || (uint64_t)len > lim || sq_need(bf, body + (size_t)len, lim)) return -1;
            if (sq_rbytes(sq_dgs(D, g, (int)j, *c == 4 ? SQ_TXT : SQ_BLOB), (size_t)len, &p)) return -1;
            memcpy(bf->p + body, p, (size_t)len); body += (size_t)len; st = (*c == 4 ? 13 : 12) + 2 * (uint64_t)len; break;
        case 6:
            if (sq_rval(&D->g[SQ_EXC], &v) || v < 1 || v > 11 || v == 7) return -1;
            st = (uint64_t)v;
            if (st <= 6 && sq_rval(sq_dgs(D, g, (int)j, SQ_INTS), &v)) return -1;
            break;
        default: return -1;
        }
        if (*c == 1 || (*c == 6 && st <= 6)) {
            uint64_t w = sq_stsize(st); if (sq_need(bf, body + (size_t)w, lim)) return -1;
            bb = bf->p;
            for (uint64_t q = 0; q < w; q++) bb[body + q] = (uint8_t)((uint64_t)v >> (8 * (w - 1 - q)));
            body += (size_t)w;
        }
        h += (size_t)sq_putvar(hb + h, st);
    }
    uint64_t hs = sq_hsize(h); size_t hl = (size_t)sq_varlen(hs);
    if (hs > lim || sq_need(rb, (size_t)hs + body, lim)) return -1;
    sq_putvar(rb->p, hs); memcpy(rb->p + hl, hb, h); if (body) memcpy(rb->p + hs, bf->p, body);
    return (int64_t)(hs + body);
}
/* the rest of a spilled record into its overflow chain from page q (1-based): each page of the chain an overflow page
 * not yet filled; the last page's unused bytes from the tail stream */
static int sq_dchain(sq_dec *D, uint32_t q, const uint8_t *p, uint64_t rem) {
    const uint32_t P = D->U;
    while (rem) {
        if (q < 2 || q > D->npages || D->kind[q - 1] != 3) return -1;
        uint8_t *d = D->out + (size_t)(q - 1) * P; uint32_t k = rem < P - 4 ? (uint32_t)rem : P - 4;
        memcpy(d + 4, p, k); p += k; rem -= k; D->kind[q - 1] = 4;
        if (!rem) { const uint8_t *t; if (sq_rbytes(&D->g[SQ_OVTAIL], P - 4 - k, &t)) return -1; memcpy(d + 4 + k, t, P - 4 - k); }
        q = sq_be32(d);
    }
    return 0;
}
/* one b-tree page (flag f read by the caller) into d */
static int sq_dbtree(sq_dec *D, uint8_t *d, uint32_t h, uint8_t *cov, uint8_t *cell, sq_buf *rec, sq_buf *bb) {
    const uint32_t U = D->U; const uint8_t *f, *fr; int64_t nc, fb, v;
    if (sq_rbytes(&D->g[SQ_PFLAG], 1, &f)) return -1;
    if (*f != 2 && *f != 5 && *f != 10 && *f != 13) return -1;
    const int interior = *f == 2 || *f == 5, index = *f == 2 || *f == 10, hsz = interior ? 12 : 8;
    if (sq_rval(&D->g[SQ_NCELL], &nc) || nc < 0 || nc > 65535 || sq_rbytes(&D->g[SQ_FRAG], 1, &fr) || sq_rval(&D->g[SQ_FREEB], &fb) || fb < 0 || fb > 65535) return -1;
    uint32_t pe = h + (uint32_t)hsz + 2 * (uint32_t)nc; if (pe > U) return -1;
    memset(cov, 0, U); memset(cov, 1, pe);
    d[h] = *f; sq_put16(d + h + 1, (uint32_t)fb); sq_put16(d + h + 3, (uint32_t)nc); d[h + 7] = *fr;
    if (interior) { if (sq_rval(&D->g[SQ_CHILD], &v) || v < 0 || v > UINT32_MAX) return -1; sq_put32(d + h + 8, (uint32_t)v); }
    uint32_t prev = U, low = U;
    for (uint32_t i = 0; i < (uint32_t)nc; i++) {
        size_t z = 0;
        if (interior) { if (sq_rval(&D->g[SQ_CHILD], &v) || v < 0 || v > UINT32_MAX) return -1; sq_put32(cell, (uint32_t)v); z = 4; }
        if (*f == 5) { if (sq_rval(&D->g[SQ_IKEY], &v)) return -1; z += (size_t)sq_putvar(cell + z, (uint64_t)v); }
        else {
            int64_t k, rowid = 0;
            if (sq_rval(&D->g[index ? SQ_NCOLI : SQ_NCOLT], &k) || k < 0 || k > SQ_MAXCOL + 1) return -1;
            if (k) {
                int g = sq_dfind(D, (uint32_t)index, (uint32_t)(k - 1)); if (g < 0) return -1;
                if (*f == 13 && sq_rval(sq_dgs(D, g, -1, SQ_INTS), &rowid)) return -1;
                int64_t pl = sq_drecord(D, g, rec, bb); if (pl < 0) return -1;
                uint64_t loc = sq_local((uint64_t)pl, U, index);  /* below pl: the record spills to its chain */
                z += (size_t)sq_putvar(cell + z, (uint64_t)pl);
                if (*f == 13) z += (size_t)sq_putvar(cell + z, (uint64_t)rowid);
                if (loc + (loc < (uint64_t)pl ? 4 : 0) > U - z) return -1;
                memcpy(cell + z, rec->p, (size_t)loc); z += (size_t)loc;
                if (loc < (uint64_t)pl) {
                    if (sq_rval(&D->g[SQ_OVFP], &v) || v < 0 || v > UINT32_MAX) return -1;
                    sq_put32(cell + z, (uint32_t)v); z += 4;
                    if (sq_dchain(D, (uint32_t)v, rec->p + loc, (uint64_t)pl - loc)) return -1;
                }
            } else {
                int64_t pl; const uint8_t *p;
                if (sq_rval(&D->g[SQ_RAWLEN], &pl) || pl < 0 || pl > ((int64_t)1 << 40)) return -1;
                z += (size_t)sq_putvar(cell + z, (uint64_t)pl);
                if (*f == 13) { if (sq_rval(&D->g[SQ_RAWROW], &rowid)) return -1; z += (size_t)sq_putvar(cell + z, (uint64_t)rowid); }
                uint64_t loc = sq_local((uint64_t)pl, U, index);
                if (loc + (loc < (uint64_t)pl ? 4 : 0) > U - z || sq_rbytes(&D->g[SQ_RAWPAY], (size_t)loc, &p)) return -1;
                memcpy(cell + z, p, (size_t)loc); z += (size_t)loc;
                if (loc < (uint64_t)pl) { if (sq_rval(&D->g[SQ_OVFP], &v) || v < 0 || v > UINT32_MAX) return -1; sq_put32(cell + z, (uint32_t)v); z += 4; }
            }
        }
        if (z > U) return -1;
        uint32_t span = z < 4 ? 4 : (uint32_t)z, pred = prev >= span ? prev - span : 0;
        if (sq_rval(&D->g[SQ_CPTR], &v) || v < -65536 || v > 65536) return -1;   /* bounded before the sum (no overflow) */
        int64_t off = (int64_t)pred + v;
        if (off < pe || off >= U || (uint64_t)off + z > U) return -1;
        for (size_t k = 0; k < z; k++) { if (cov[off + (int64_t)k]) return -1; cov[off + (int64_t)k] = 1; }
        memcpy(d + off, cell, z);
        sq_put16(d + h + (uint32_t)hsz + 2 * i, (uint32_t)off);
        prev = (uint32_t)off; if ((uint32_t)off < low) low = (uint32_t)off;
    }
    if (sq_rval(&D->g[SQ_CSTART], &v) || v < -65535 || v > 65535) return -1;
    v += (int64_t)(low & 0xFFFF); if (v < 0 || v > 65535) return -1;
    sq_put16(d + h + 5, (uint32_t)v);
    for (uint32_t k = pe; k < U;) {
        if (cov[k]) { k++; continue; }
        uint32_t e = k; while (e < U && !cov[e]) e++;
        const uint8_t *p; if (sq_rbytes(&D->g[SQ_RESID], e - k, &p)) return -1;
        memcpy(d + k, p, e - k); k = e;
    }
    return 0;
}
static int sq_rleb(const uint8_t *p, size_t n, size_t *i, uint64_t *v) {
    uint64_t r = 0; int s = 0;
    for (;;) { if (*i >= n || s > 63) return -1; uint8_t c = p[(*i)++]; r |= (uint64_t)(c & 127) << s; s += 7; if (!(c & 128)) break; }
    *v = r; return 0;
}
/* the database rebuilt from its layout: 0, or -1 when the layout is damaged (every length and count is checked) */
static int sq_inverse(const uint8_t *t, size_t tn, uint8_t *out, size_t n) {
    if (tn < SQ_HDR || memcmp(t, "KSQL", 4) || t[4] != 1 || t[5] > 3 || t[6] < 9 || t[6] > 16 || t[7] != SQ_CLS) return -1;
    const uint32_t P = 1u << t[6], hn = sq_le32(t + 8), npages = sq_le32(t + 12); const int wal = t[5] >> 1;
    if (hn > tn || hn < SQ_HDR || !npages || (wal ? 32 + (uint64_t)npages * (P + 24) : (uint64_t)npages * P) != n) return -1;
    uint64_t total = 0;
    for (int c = 0; c < SQ_CLS; c++) { uint64_t l = sq_le64(t + 16 + 8 * c); if (l > tn) return -1; total += l; }
    if (total != tn - hn) return -1;
    sq_dec D; memset(&D, 0, sizeof D); memset(D.gi, -1, sizeof D.gi); D.f4 = t[5] & 1; D.U = P;
    int ret = -1; size_t i = SQ_HDR; uint64_t ng, ns, gcols = 0;
    uint8_t *cov = NULL, *cell = NULL; sq_buf rec = {NULL, 0}, bb = {NULL, 0};
    if (sq_rleb(t, hn, &i, &ng) || ng > SQ_MAXG) return -1;
    D.G = calloc(ng ? ng : 1, sizeof *D.G); if (!D.G) return -1;
    for (uint64_t g = 0; g < ng; g++) {
        uint64_t key; if (sq_rleb(t, hn, &i, &key) || key > (1u << 16 | SQ_MAXCOL)) goto out;
        uint32_t ncols = (uint32_t)key & 0xFFFF; gcols += ncols + 1;
        if (ncols > SQ_MAXCOL || gcols > SQ_MAXGCOLS || sq_dfind(&D, (uint32_t)key >> 16, ncols) >= 0) goto out;
        D.G[g].key = (uint32_t)key; D.G[g].ncols = ncols; D.gi[key >> 16][ncols] = (int16_t)g;
        D.G[g].s = calloc((size_t)(ncols + 1) * SQ_GST, sizeof *D.G[g].s); if (!D.G[g].s) goto out;
        D.ng = (uint32_t)g + 1;
    }
    if (sq_rleb(t, hn, &i, &ns) || ns > (hn - i) / 3) goto out;          /* an entry takes at least 3 bytes */
    D.all = calloc(ns ? ns : 1, sizeof *D.all); if (!D.all) goto out;
    {
        uint64_t at = hn, lastcls = 0, lastid = 0, cl[SQ_CLS] = {0}; uint8_t seen[SQ_NGLOB] = {0};
        for (uint64_t k = 0; k < ns; k++) {
            uint64_t id, len; uint8_t mode;
            if (sq_rleb(t, hn, &i, &id) || i >= hn) goto out;
            mode = t[i++];
            if (sq_rleb(t, hn, &i, &len) || len > tn - at || !len) goto out;
            sq_rd *r; uint32_t cls; int val;
            if (id < SQ_NGLOB) { if (seen[id]++) goto out; r = &D.g[id]; cls = sq_gcls[id]; val = sq_gval[id]; }
            else {
                if (id < 64) goto out;
                uint64_t x = id - 64, st = x % SQ_GST, gc = x / SQ_GST, g = gc / (SQ_MAXCOL + 1), col = gc % (SQ_MAXCOL + 1);
                if (g >= D.ng || col > D.G[g].ncols || st > SQ_BLOB || (col == 0 && st != SQ_INTS)) goto out;
                sq_rd **slot = &D.G[g].s[col * SQ_GST + st]; if (*slot) goto out;
                r = &D.all[k]; *slot = r; cls = sq_ccls[st]; val = sq_cval[st];
                if (st == SQ_FLT && len % 8) goto out;
            }
            if (mode > 1 || (!val && mode)) goto out;
            if (k && (cls < lastcls || (cls == lastcls && id <= lastid))) goto out;   /* the encoder's order */
            lastcls = cls; lastid = id;
            r->b = t + at; r->n = (size_t)len; r->mode = mode; at += len; cl[cls] += len;
        }
        if (at != tn || i != hn) goto out;
        for (int c = 0; c < SQ_CLS; c++) if (cl[c] != sq_le64(t + 16 + 8 * c)) goto out;   /* the class lengths (plan/meta.c) */
    }
    cov = malloc(P); cell = malloc((size_t)P + 64); D.kind = malloc(npages);
    D.out = out; D.npages = npages; D.lim = n;
    if (!cov || !cell || !D.kind || sq_need(&rec, P, n) || sq_need(&bb, P, n)) goto out;
    if (wal) { const uint8_t *p; if (sq_rbytes(&D.g[SQ_WALHDR], 32, &p)) goto out; memcpy(out, p, 32); }
    /* pass A: every page's kind; pages kept as bytes and overflow pages (kind 3: the next pointer only, its data comes
     * with the record that owns it); pass B: the b-tree pages, in order */
    for (uint32_t pg = 0; pg < npages; pg++) {
        uint8_t *d = out + (size_t)pg * P; const uint8_t *k, *p; int64_t v;
        if (wal) {                                             /* a log frame: its header, then the page image */
            uint8_t *fh = out + 32 + (size_t)pg * (P + 24);
            if (sq_rbytes(&D.g[SQ_WALHDR], 24, &p)) goto out;
            memcpy(fh, p, 24); d = fh + 24;
        }
        if (sq_rbytes(&D.g[SQ_PKIND], 1, &k)) goto out;
        D.kind[pg] = *k;
        if (*k == 0) { if (sq_rbytes(&D.g[SQ_RAWPG], P, &p)) goto out; memcpy(d, p, P); }
        else if (*k == 2 || *k == 3) {
            if (!pg || wal || sq_rval(&D.g[SQ_OVNEXT], &v) || v < -((int64_t)1 << 33) || v > ((int64_t)1 << 33)) goto out;
            v += (int64_t)pg + 2; if (v < 0 || v > UINT32_MAX) goto out;
            sq_put32(d, (uint32_t)v);
            if (*k == 2) { if (sq_rbytes(&D.g[SQ_OVDATA], P - 4, &p)) goto out; memcpy(d + 4, p, P - 4); }
        } else if (*k != 1) goto out;
    }
    for (uint32_t pg = 0; pg < npages; pg++) {
        if (D.kind[pg] != 1) continue;
        uint8_t *d = out + (size_t)pg * P; const uint8_t *p; uint32_t h = pg ? 0 : 100;
        if (wal) { uint8_t *fh = out + 32 + (size_t)pg * (P + 24); d = fh + 24; h = sq_be32(fh) == 1 ? 100 : 0; }
        if (h) { if (sq_rbytes(&D.g[SQ_HDR100], 100, &p)) goto out; memcpy(d, p, 100); }
        if (sq_dbtree(&D, d, h, cov, cell, &rec, &bb)) goto out;
    }
    for (uint32_t pg = 0; pg < npages; pg++) if (D.kind[pg] == 3) goto out;   /* every owned overflow page filled */
    for (int k = 0; k < SQ_NGLOB; k++) if (!sq_rdone(&D.g[k])) goto out;
    for (uint64_t k = 0; k < ns; k++) if (D.all[k].b && !sq_rdone(&D.all[k])) goto out;
    ret = 0;
out:
    for (uint32_t g = 0; g < D.ng; g++) free(D.G[g].s);
    free(D.G); free(D.all); free(cov); free(cell); free(rec.p); free(bb.p); free(D.kind);
    return ret;
}
static const kolmo_codec codec_sqlite = { C_SQL, "sqlite", NULL, NULL, NULL, NULL };

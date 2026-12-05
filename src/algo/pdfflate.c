/* PDF FlateDecode streams: exact re-creation of zlib-compressed streams. See pdfflate.h.
 *
 * The deflate side is a transcription of zlib 1.2.12's deflate.c (deflate_fast, deflate_slow, deflate_rle,
 * deflate_huff, longest_match, fill_window, the hash) and trees.c (build_tree, gen_bitlen, scan_tree, send_tree,
 * _tr_flush_block), with the same window handling, so the output is the byte stream zlib writes for the same level,
 * memLevel, windowBits and strategy. Streams of stored blocks (zlib level 0) are described by their block size
 * instead. The check is exact: a candidate setting is accepted only when its output equals the stream byte for byte,
 * and the rebuild in kolmo_pdfd_inverse runs the same code. No zlib is linked. Output is single-threaded and independent of
 * any thread count. Python's zlib (1.2.12 and 1.3) was the oracle for the transcription (tests/test_pdfflate.c).
 */
#include "pdfflate.h"
#include <stdlib.h>
#include <string.h>

enum { PD_DEFAULT = 0, PD_FILTERED = 1, PD_HUFFMAN = 2, PD_RLE = 3, PD_FIXED = 4, PD_NSTRATEGY = 5 };   /* zlib's values */
enum {
    MIN_MATCH = 3, MAX_MATCH = 258, MIN_LOOKAHEAD = MAX_MATCH + MIN_MATCH + 1, TOO_FAR = 4096, WIN_INIT = MAX_MATCH,
    LCODES = 286, DCODES = 30, BLCODES = 19, HEAP_SIZE = 2 * LCODES + 1, MAX_BITS = 15, MAX_BL_BITS = 7,
    END_BLOCK = 256, REP_3_6 = 16, REPZ_3_10 = 17, REPZ_11_138 = 18
};

static const uint8_t extra_lbits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint8_t extra_dbits[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static const uint8_t extra_blbits[19] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 7};
static const uint8_t bl_order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

/* zlib's configuration_table: good_length, max_lazy, nice_length, max_chain, and whether deflate_fast is used */
static const struct { uint32_t good, lazy, nice, chain; int fast; } cfg_table[10] = {
    {0, 0, 0, 0, 0}, {4, 4, 8, 4, 1}, {4, 5, 16, 8, 1}, {4, 6, 32, 32, 1}, {4, 4, 16, 16, 0},
    {8, 16, 32, 32, 0}, {8, 16, 128, 128, 0}, {8, 32, 128, 256, 0}, {32, 128, 258, 1024, 0}, {32, 258, 258, 4096, 0}};

typedef struct { uint32_t freq, code, dad, len; } pd_ct;

typedef struct {
    uint8_t length_code[256];
    uint8_t dist_code[512];
    int base_length[29];
    int base_dist[30];
    pd_ct stat_l[LCODES + 2];
    pd_ct stat_d[DCODES];
} pd_tabs;

typedef struct {
    int elems; const uint8_t *extra; int base; int max_length; const pd_ct *stree; int max_code;
} pd_desc;

typedef struct {
    uint8_t *buf; size_t pos, cap;
    const uint8_t *ref; size_t refn;   /* trial mode: compare with ref, store nothing */
    int fixed;                         /* buf is the caller's, cap bytes: a byte past it sets bad */
    int bad, oom;
    uint32_t bitbuf; int bitcnt;
} pd_w;

typedef struct {
    const pd_tabs *T;
    pd_w *w;
    uint32_t w_size, w_mask, window_size, hash_bits, hash_size, hash_mask, hash_shift, lit_bufsize, max_dist;
    uint32_t max_chain, good_match, max_lazy, nice_match;
    uint8_t *window; uint32_t *head, *prev;
    uint32_t strstart, lookahead, match_length, prev_length, match_start, prev_match, insert, ins_h, high_water;
    int64_t block_start;
    int match_available, strategy;
    const uint8_t *in; size_t avail_in;
    uint32_t *dist_buf; uint8_t *lc_buf; uint32_t sym_next;
    pd_ct dyn_l[HEAP_SIZE], dyn_d[2 * DCODES + 1], bl[2 * BLCODES + 1];
    pd_desc ld, dd, bd;
    uint32_t heap[HEAP_SIZE], heap_len, heap_max;
    uint8_t depth[HEAP_SIZE];
    int64_t opt_len, static_len;
    int l_max, d_max;
} pd_enc;

/* ------------------------------------------------------------------ tables (trees.c tr_static_init) */
static uint32_t bi_reverse(uint32_t code, int len) {
    uint32_t r = 0;
    do { r |= code & 1; code >>= 1; r <<= 1; } while (--len > 0);
    return r >> 1;
}

/* gen_codes: canonical codes for lens 0..max_code (trees.c) */
static void gen_codes(pd_ct *tree, int max_code) {
    uint32_t cnt[MAX_BITS + 1], next[MAX_BITS + 1], code = 0;
    int n, bits;
    memset(cnt, 0, sizeof cnt);
    for (n = 0; n <= max_code; n++) cnt[tree[n].len]++;
    cnt[0] = 0;
    for (bits = 1; bits <= MAX_BITS; bits++) { code = (code + cnt[bits - 1]) << 1; next[bits] = code; }
    for (n = 0; n <= max_code; n++) {
        int len = (int)tree[n].len;
        if (len) tree[n].code = bi_reverse(next[len]++, len);
    }
}

static void tabs_init(pd_tabs *t) {
    int code, n, length = 0, dist = 0;
    for (code = 0; code < 28; code++) {
        t->base_length[code] = length;
        for (n = 0; n < (1 << extra_lbits[code]); n++) t->length_code[length++] = (uint8_t)code;
    }
    t->length_code[length - 1] = 28;
    t->base_length[28] = 0;
    for (code = 0; code < 16; code++) {
        t->base_dist[code] = dist;
        for (n = 0; n < (1 << extra_dbits[code]); n++) t->dist_code[dist++] = (uint8_t)code;
    }
    dist >>= 7;
    for (; code < DCODES; code++) {
        t->base_dist[code] = dist << 7;
        for (n = 0; n < (1 << (extra_dbits[code] - 7)); n++) t->dist_code[256 + dist++] = (uint8_t)code;
    }
    memset(t->stat_l, 0, sizeof t->stat_l);
    memset(t->stat_d, 0, sizeof t->stat_d);
    for (n = 0; n <= 143; n++) t->stat_l[n].len = 8;
    for (; n <= 255; n++) t->stat_l[n].len = 9;
    for (; n <= 279; n++) t->stat_l[n].len = 7;
    for (; n <= 287; n++) t->stat_l[n].len = 8;
    gen_codes(t->stat_l, LCODES + 1);
    for (n = 0; n < DCODES; n++) t->stat_d[n].len = 5;
    gen_codes(t->stat_d, DCODES - 1);
}

static inline uint32_t d_code(const pd_tabs *t, uint32_t dist) {
    return dist < 256 ? t->dist_code[dist] : t->dist_code[256 + (dist >> 7)];
}

/* ------------------------------------------------------------------ bit and byte output */
static inline void w_byte(pd_w *w, uint8_t c) {
    if (w->ref) { if (w->pos >= w->refn || w->ref[w->pos] != c) w->bad = 1; w->pos++; return; }
    if (w->pos == w->cap) {
        size_t nc = w->cap ? w->cap * 2 : 4096;
        if (w->fixed || nc < w->cap) { w->bad = 1; return; }
        uint8_t *p = realloc(w->buf, nc);
        if (!p) { w->oom = 1; return; }
        w->buf = p; w->cap = nc;
    }
    w->buf[w->pos++] = c;
}

/* n bytes at once (stored blocks, the verbatim parts of a file) */
static void w_bytes(pd_w *w, const uint8_t *p, size_t n) {
    if (n == 0 || w->bad || w->oom) return;
    if (w->ref) {
        if (n > w->refn || w->pos > w->refn - n || memcmp(w->ref + w->pos, p, n) != 0) w->bad = 1;
        w->pos += n;
        return;
    }
    if (n > w->cap - w->pos) {
        size_t nc = w->cap ? w->cap : 4096;
        uint8_t *q;
        if (w->fixed || n > SIZE_MAX / 2 - w->pos) { w->bad = 1; return; }
        while (nc < w->pos + n) nc *= 2;
        q = realloc(w->buf, nc);
        if (!q) { w->oom = 1; return; }
        w->buf = q; w->cap = nc;
    }
    memcpy(w->buf + w->pos, p, n);
    w->pos += n;
}

static inline void send_bits(pd_w *w, uint32_t v, int n) {
    w->bitbuf |= v << w->bitcnt;
    w->bitcnt += n;
    while (w->bitcnt >= 8) { w_byte(w, (uint8_t)w->bitbuf); w->bitbuf >>= 8; w->bitcnt -= 8; }
}

static inline void bi_windup(pd_w *w) {
    if (w->bitcnt > 0) w_byte(w, (uint8_t)w->bitbuf);
    w->bitbuf = 0; w->bitcnt = 0;
}

static inline void send_code(pd_w *w, const pd_ct *tree, int c) { send_bits(w, tree[c].code, (int)tree[c].len); }

/* ------------------------------------------------------------------ trees.c */
static inline int smaller(const pd_enc *s, const pd_ct *tree, uint32_t n, uint32_t m) {
    return tree[n].freq < tree[m].freq || (tree[n].freq == tree[m].freq && s->depth[n] <= s->depth[m]);
}

static void pqdownheap(pd_enc *s, const pd_ct *tree, uint32_t k) {
    uint32_t v = s->heap[k], j = k << 1;
    while (j <= s->heap_len) {
        if (j < s->heap_len && smaller(s, tree, s->heap[j + 1], s->heap[j])) j++;
        if (smaller(s, tree, v, s->heap[j])) break;
        s->heap[k] = s->heap[j]; k = j; j <<= 1;
    }
    s->heap[k] = v;
}

static void gen_bitlen(pd_enc *s, pd_ct *tree, pd_desc *d) {
    int max_code = d->max_code, max_length = d->max_length, overflow = 0, h, n, bits, xbits;
    uint32_t bl_count[MAX_BITS + 1];
    memset(bl_count, 0, sizeof bl_count);
    tree[s->heap[s->heap_max]].len = 0;
    for (h = (int)s->heap_max + 1; h < HEAP_SIZE; h++) {
        n = (int)s->heap[h];
        bits = (int)tree[tree[n].dad].len + 1;
        if (bits > max_length) { bits = max_length; overflow++; }
        tree[n].len = (uint32_t)bits;
        if (n > max_code) continue;
        bl_count[bits]++;
        xbits = (d->extra && n >= d->base) ? d->extra[n - d->base] : 0;
        s->opt_len += (int64_t)tree[n].freq * (bits + xbits);
        if (d->stree) s->static_len += (int64_t)tree[n].freq * (d->stree[n].len + xbits);
    }
    if (overflow == 0) return;
    do {
        bits = max_length - 1;
        while (bl_count[bits] == 0) bits--;
        bl_count[bits]--; bl_count[bits + 1] += 2; bl_count[max_length]--;
        overflow -= 2;
    } while (overflow > 0);
    for (bits = max_length; bits != 0; bits--) {
        n = (int)bl_count[bits];
        while (n != 0) {
            int m;
            h--;
            m = (int)s->heap[h];
            if (m > max_code) continue;
            if (tree[m].len != (uint32_t)bits) {
                s->opt_len += ((int64_t)bits - (int64_t)tree[m].len) * (int64_t)tree[m].freq;
                tree[m].len = (uint32_t)bits;
            }
            n--;
        }
    }
}

static void build_tree(pd_enc *s, pd_ct *tree, pd_desc *d) {
    int elems = d->elems, n, max_code = -1;
    uint32_t node, m;
    s->heap_len = 0; s->heap_max = HEAP_SIZE;
    for (n = 0; n < elems; n++) {
        if (tree[n].freq) { s->heap[++s->heap_len] = (uint32_t)n; max_code = n; s->depth[n] = 0; }
        else tree[n].len = 0;
    }
    while (s->heap_len < 2) {
        node = (uint32_t)(max_code < 2 ? ++max_code : 0);
        s->heap[++s->heap_len] = node;
        tree[node].freq = 1; s->depth[node] = 0; s->opt_len--;
        if (d->stree) s->static_len -= d->stree[node].len;
    }
    d->max_code = max_code;
    for (n = (int)s->heap_len / 2; n >= 1; n--) pqdownheap(s, tree, (uint32_t)n);
    node = (uint32_t)elems;
    do {
        uint32_t nn = s->heap[1];
        s->heap[1] = s->heap[s->heap_len--];
        pqdownheap(s, tree, 1);
        m = s->heap[1];
        s->heap[--s->heap_max] = nn; s->heap[--s->heap_max] = m;
        tree[node].freq = tree[nn].freq + tree[m].freq;
        s->depth[node] = (uint8_t)((s->depth[nn] >= s->depth[m] ? s->depth[nn] : s->depth[m]) + 1);
        tree[nn].dad = tree[m].dad = node;
        s->heap[1] = node++;
        pqdownheap(s, tree, 1);
    } while (s->heap_len >= 2);
    s->heap[--s->heap_max] = s->heap[1];
    gen_bitlen(s, tree, d);
    gen_codes(tree, max_code);
}

/* scan_tree: frequencies of the run-length codes (sets the guard entry tree[max_code + 1].len, as zlib does) */
static void scan_tree(pd_enc *s, pd_ct *tree, int max_code) {
    int n, prevlen = -1, curlen, nextlen = (int)tree[0].len, count = 0, max_count = 7, min_count = 4;
    if (nextlen == 0) { max_count = 138; min_count = 3; }
    tree[max_code + 1].len = 0xffff;
    for (n = 0; n <= max_code; n++) {
        curlen = nextlen; nextlen = (int)tree[n + 1].len;
        if (++count < max_count && curlen == nextlen) continue;
        else if (count < min_count) s->bl[curlen].freq += (uint32_t)count;
        else if (curlen != 0) {
            if (curlen != prevlen) s->bl[curlen].freq++;
            s->bl[REP_3_6].freq++;
        } else if (count <= 10) s->bl[REPZ_3_10].freq++;
        else s->bl[REPZ_11_138].freq++;
        count = 0; prevlen = curlen;
        if (nextlen == 0) { max_count = 138; min_count = 3; }
        else if (curlen == nextlen) { max_count = 6; min_count = 3; }
        else { max_count = 7; min_count = 4; }
    }
}

static void send_tree(pd_enc *s, pd_ct *tree, int max_code) {
    pd_w *w = s->w;
    int n, prevlen = -1, curlen, nextlen = (int)tree[0].len, count = 0, max_count = 7, min_count = 4;
    if (nextlen == 0) { max_count = 138; min_count = 3; }
    for (n = 0; n <= max_code; n++) {
        curlen = nextlen; nextlen = (int)tree[n + 1].len;
        if (++count < max_count && curlen == nextlen) continue;
        else if (count < min_count) {
            do { send_code(w, s->bl, curlen); } while (--count != 0);
        } else if (curlen != 0) {
            if (curlen != prevlen) { send_code(w, s->bl, curlen); count--; }
            send_code(w, s->bl, REP_3_6); send_bits(w, (uint32_t)(count - 3), 2);
        } else if (count <= 10) {
            send_code(w, s->bl, REPZ_3_10); send_bits(w, (uint32_t)(count - 3), 3);
        } else {
            send_code(w, s->bl, REPZ_11_138); send_bits(w, (uint32_t)(count - 11), 7);
        }
        count = 0; prevlen = curlen;
        if (nextlen == 0) { max_count = 138; min_count = 3; }
        else if (curlen == nextlen) { max_count = 6; min_count = 3; }
        else { max_count = 7; min_count = 4; }
    }
}

static int build_bl_tree(pd_enc *s) {
    int max_blindex;
    scan_tree(s, s->dyn_l, s->l_max);
    scan_tree(s, s->dyn_d, s->d_max);
    build_tree(s, s->bl, &s->bd);
    for (max_blindex = BLCODES - 1; max_blindex >= 3; max_blindex--)
        if (s->bl[bl_order[max_blindex]].len != 0) break;
    s->opt_len += 3 * ((int64_t)max_blindex + 1) + 5 + 5 + 4;
    return max_blindex;
}

static void send_all_trees(pd_enc *s, int lcodes, int dcodes, int blcodes) {
    pd_w *w = s->w;
    int rank;
    send_bits(w, (uint32_t)(lcodes - 257), 5);
    send_bits(w, (uint32_t)(dcodes - 1), 5);
    send_bits(w, (uint32_t)(blcodes - 4), 4);
    for (rank = 0; rank < blcodes; rank++) send_bits(w, s->bl[bl_order[rank]].len, 3);
    send_tree(s, s->dyn_l, lcodes - 1);
    send_tree(s, s->dyn_d, dcodes - 1);
}

static void compress_block(pd_enc *s, const pd_ct *lt, const pd_ct *dt) {
    pd_w *w = s->w;
    uint32_t i;
    for (i = 0; i < s->sym_next; i++) {
        uint32_t dist = s->dist_buf[i];
        uint32_t lc = s->lc_buf[i], code, extra;
        if (dist == 0) { send_code(w, lt, (int)lc); continue; }
        code = s->T->length_code[lc];
        send_code(w, lt, (int)code + 257);
        extra = extra_lbits[code];
        if (extra) { lc -= (uint32_t)s->T->base_length[code]; send_bits(w, lc, (int)extra); }
        dist--;
        code = d_code(s->T, dist);
        send_code(w, dt, (int)code);
        extra = extra_dbits[code];
        if (extra) { dist -= (uint32_t)s->T->base_dist[code]; send_bits(w, dist, (int)extra); }
    }
    send_code(w, lt, END_BLOCK);
}

static void init_block(pd_enc *s) {
    int n;
    for (n = 0; n < LCODES; n++) s->dyn_l[n].freq = 0;
    for (n = 0; n < DCODES; n++) s->dyn_d[n].freq = 0;
    for (n = 0; n < BLCODES; n++) s->bl[n].freq = 0;
    s->dyn_l[END_BLOCK].freq = 1;
    s->opt_len = 0; s->static_len = 0;
    s->sym_next = 0;
}

static void tr_stored_block(pd_enc *s, const uint8_t *buf, uint32_t stored_len, int last) {
    pd_w *w = s->w;
    send_bits(w, (uint32_t)last, 3);           /* STORED_BLOCK (0) << 1 | last */
    bi_windup(w);
    w_byte(w, (uint8_t)(stored_len & 0xff)); w_byte(w, (uint8_t)(stored_len >> 8));
    w_byte(w, (uint8_t)(~stored_len & 0xff)); w_byte(w, (uint8_t)((~stored_len >> 8) & 0xff));
    w_bytes(w, buf, stored_len);
}

/* _tr_flush_block at level > 0 (zlib 1.2.12 and later: Z_FIXED compares the stored block with the fixed coding) */
static void tr_flush_block(pd_enc *s, const uint8_t *buf, uint32_t stored_len, int last) {
    pd_w *w = s->w;
    int64_t opt_lenb, static_lenb;
    int max_blindex;
    build_tree(s, s->dyn_l, &s->ld); s->l_max = s->ld.max_code;
    build_tree(s, s->dyn_d, &s->dd); s->d_max = s->dd.max_code;
    max_blindex = build_bl_tree(s);
    opt_lenb = (s->opt_len + 3 + 7) >> 3;
    static_lenb = (s->static_len + 3 + 7) >> 3;
    if (static_lenb <= opt_lenb || s->strategy == PD_FIXED) opt_lenb = static_lenb;
    if ((int64_t)stored_len + 4 <= opt_lenb && buf != NULL) {
        tr_stored_block(s, buf, stored_len, last);
    } else if (static_lenb == opt_lenb) {
        send_bits(w, (1u << 1) + (uint32_t)last, 3);
        compress_block(s, s->T->stat_l, s->T->stat_d);
    } else {
        send_bits(w, (2u << 1) + (uint32_t)last, 3);
        send_all_trees(s, s->l_max + 1, s->d_max + 1, max_blindex + 1);
        compress_block(s, s->dyn_l, s->dyn_d);
    }
    init_block(s);
    if (last) bi_windup(w);
}

/* ------------------------------------------------------------------ deflate.c */
#define NIL 0u
#define MAX_DIST(s) ((s)->max_dist)
#define UPDATE_HASH(s, h, c) ((h) = (((h) << (s)->hash_shift) ^ (c)) & (s)->hash_mask)
#define INSERT_STRING(s, str, match_head)                                              \
    do {                                                                               \
        UPDATE_HASH(s, (s)->ins_h, (s)->window[(str) + (MIN_MATCH - 1)]);              \
        (match_head) = (s)->prev[(str) & (s)->w_mask] = (s)->head[(s)->ins_h];         \
        (s)->head[(s)->ins_h] = (str);                                                 \
    } while (0)

static void slide_hash(pd_enc *s) {
    uint32_t n, m, wsize = s->w_size;
    for (n = 0; n < s->hash_size; n++) { m = s->head[n]; s->head[n] = m >= wsize ? m - wsize : NIL; }
    for (n = 0; n < wsize; n++) { m = s->prev[n]; s->prev[n] = m >= wsize ? m - wsize : NIL; }
}

/* fill_window, with zlib's window slide, read_buf and high_water zeroing (the bytes past the data are read by
 * longest_match, so they must be what zlib leaves there) */
static void fill_window(pd_enc *s) {
    uint32_t wsize = s->w_size;
    do {
        uint32_t more = s->window_size - s->lookahead - s->strstart, n;
        if (s->strstart >= wsize + MAX_DIST(s)) {
            memcpy(s->window, s->window + wsize, (size_t)(wsize - more));
            s->match_start -= wsize;
            s->strstart -= wsize;
            s->block_start -= wsize;
            if (s->insert > s->strstart) s->insert = s->strstart;
            slide_hash(s);
            more += wsize;
        }
        if (s->avail_in == 0) break;
        n = more < s->avail_in ? more : (uint32_t)s->avail_in;
        memcpy(s->window + s->strstart + s->lookahead, s->in, n);
        s->in += n; s->avail_in -= n;
        s->lookahead += n;
        if (s->lookahead + s->insert >= MIN_MATCH) {
            uint32_t str = s->strstart - s->insert;
            s->ins_h = s->window[str];
            UPDATE_HASH(s, s->ins_h, s->window[str + 1]);
            while (s->insert) {
                UPDATE_HASH(s, s->ins_h, s->window[str + MIN_MATCH - 1]);
                s->prev[str & s->w_mask] = s->head[s->ins_h];
                s->head[s->ins_h] = str;
                str++; s->insert--;
                if (s->lookahead + s->insert < MIN_MATCH) break;
            }
        }
    } while (s->lookahead < MIN_LOOKAHEAD && s->avail_in != 0);
    if (s->high_water < s->window_size) {
        uint32_t curr = s->strstart + s->lookahead, init;
        if (s->high_water < curr) {
            init = s->window_size - curr;
            if (init > WIN_INIT) init = WIN_INIT;
            memset(s->window + curr, 0, init);
            s->high_water = curr + init;
        } else if (s->high_water < curr + WIN_INIT) {
            init = curr + WIN_INIT - s->high_water;
            if (init > s->window_size - s->high_water) init = s->window_size - s->high_water;
            memset(s->window + s->high_water, 0, init);
            s->high_water += init;
        }
    }
}

static uint32_t longest_match(pd_enc *s, uint32_t cur_match) {
    uint32_t chain = s->max_chain, strstart = s->strstart, limit, wmask = s->w_mask;
    const uint8_t *w = s->window;
    int best_len = (int)s->prev_length, nice = (int)s->nice_match;
    uint8_t scan_end1, scan_end;
    limit = strstart > MAX_DIST(s) ? strstart - MAX_DIST(s) : NIL;
    scan_end1 = w[strstart + best_len - 1];
    scan_end = w[strstart + best_len];
    if (s->prev_length >= s->good_match) chain >>= 2;
    if ((uint32_t)nice > s->lookahead) nice = (int)s->lookahead;
    do {
        uint32_t m = cur_match;
        int len, k;
        if (w[m + best_len] != scan_end || w[m + best_len - 1] != scan_end1 || w[m] != w[strstart] ||
            w[m + 1] != w[strstart + 1])
            goto next;
        /* zlib starts comparing at index 3: index 2 is equal whenever the hash keys are (HASH_BITS >= 8) */
        k = 3;
        while (k < MAX_MATCH && w[strstart + k] == w[m + k]) k++;
        len = k;
        if (len > best_len) {
            s->match_start = cur_match;
            best_len = len;
            if (len >= nice) break;
            scan_end1 = w[strstart + best_len - 1];
            scan_end = w[strstart + best_len];
        }
    next:
        cur_match = s->prev[cur_match & wmask];
    } while (cur_match > limit && --chain != 0);
    if ((uint32_t)best_len <= s->lookahead) return (uint32_t)best_len;
    return s->lookahead;
}

static inline int tally_lit(pd_enc *s, uint8_t c) {
    s->dist_buf[s->sym_next] = 0;
    s->lc_buf[s->sym_next++] = c;
    s->dyn_l[c].freq++;
    return s->sym_next == s->lit_bufsize - 1;
}

static inline int tally_dist(pd_enc *s, uint32_t dist, uint32_t len) {
    s->dist_buf[s->sym_next] = dist;
    s->lc_buf[s->sym_next++] = (uint8_t)len;
    dist--;
    s->dyn_l[s->T->length_code[len] + 257].freq++;
    s->dyn_d[d_code(s->T, dist)].freq++;
    return s->sym_next == s->lit_bufsize - 1;
}

/* FLUSH_BLOCK_ONLY; returns 1 when the output is refused (trial mismatch or out of memory) */
static int flush_block(pd_enc *s, int last) {
    const uint8_t *buf = s->block_start >= 0 ? s->window + s->block_start : NULL;
    uint32_t stored_len = (uint32_t)((int64_t)s->strstart - s->block_start);
    tr_flush_block(s, buf, stored_len, last);
    s->block_start = s->strstart;
    return s->w->bad || s->w->oom;
}

static int deflate_fast(pd_enc *s) {
    uint32_t hash_head;
    int bflush;
    for (;;) {
        if (s->lookahead < MIN_LOOKAHEAD) {
            fill_window(s);
            if (s->lookahead == 0) break;
        }
        hash_head = NIL;
        if (s->lookahead >= MIN_MATCH) INSERT_STRING(s, s->strstart, hash_head);
        if (hash_head != NIL && s->strstart - hash_head <= MAX_DIST(s)) s->match_length = longest_match(s, hash_head);
        if (s->match_length >= MIN_MATCH) {
            bflush = tally_dist(s, s->strstart - s->match_start, s->match_length - MIN_MATCH);
            s->lookahead -= s->match_length;
            if (s->match_length <= s->max_lazy && s->lookahead >= MIN_MATCH) {
                s->match_length--;
                do {
                    s->strstart++;
                    INSERT_STRING(s, s->strstart, hash_head);
                } while (--s->match_length != 0);
                s->strstart++;
            } else {
                s->strstart += s->match_length;
                s->match_length = 0;
                s->ins_h = s->window[s->strstart];
                UPDATE_HASH(s, s->ins_h, s->window[s->strstart + 1]);
            }
        } else {
            bflush = tally_lit(s, s->window[s->strstart]);
            s->lookahead--;
            s->strstart++;
        }
        if (bflush && flush_block(s, 0)) return -1;
    }
    return flush_block(s, 1) ? -1 : 0;
}

static int deflate_slow(pd_enc *s) {
    uint32_t hash_head;
    int bflush;
    for (;;) {
        if (s->lookahead < MIN_LOOKAHEAD) {
            fill_window(s);
            if (s->lookahead == 0) break;
        }
        hash_head = NIL;
        if (s->lookahead >= MIN_MATCH) INSERT_STRING(s, s->strstart, hash_head);
        s->prev_length = s->match_length;
        s->prev_match = s->match_start;
        s->match_length = MIN_MATCH - 1;
        if (hash_head != NIL && s->prev_length < s->max_lazy && s->strstart - hash_head <= MAX_DIST(s)) {
            s->match_length = longest_match(s, hash_head);
            if (s->match_length <= 5 && (s->strategy == PD_FILTERED ||
                                         (s->match_length == MIN_MATCH && s->strstart - s->match_start > TOO_FAR)))
                s->match_length = MIN_MATCH - 1;
        }
        if (s->prev_length >= MIN_MATCH && s->match_length <= s->prev_length) {
            uint32_t max_insert = s->strstart + s->lookahead - MIN_MATCH;
            bflush = tally_dist(s, s->strstart - 1 - s->prev_match, s->prev_length - MIN_MATCH);
            s->lookahead -= s->prev_length - 1;
            s->prev_length -= 2;
            do {
                if (++s->strstart <= max_insert) INSERT_STRING(s, s->strstart, hash_head);
            } while (--s->prev_length != 0);
            s->match_available = 0;
            s->match_length = MIN_MATCH - 1;
            s->strstart++;
            if (bflush && flush_block(s, 0)) return -1;
        } else if (s->match_available) {
            bflush = tally_lit(s, s->window[s->strstart - 1]);
            if (bflush && flush_block(s, 0)) return -1;
            s->strstart++;
            s->lookahead--;
        } else {
            s->match_available = 1;
            s->strstart++;
            s->lookahead--;
        }
    }
    if (s->match_available) {
        tally_lit(s, s->window[s->strstart - 1]);
        s->match_available = 0;
    }
    return flush_block(s, 1) ? -1 : 0;
}

/* deflate_rle (Z_RLE): matches of distance one only */
static int deflate_rle(pd_enc *s) {
    int bflush;
    for (;;) {
        if (s->lookahead <= MAX_MATCH) {
            fill_window(s);
            if (s->lookahead == 0) break;
        }
        s->match_length = 0;
        if (s->lookahead >= MIN_MATCH && s->strstart > 0) {
            const uint8_t *scan = s->window + s->strstart - 1;
            uint32_t prev = *scan;
            if (prev == scan[1] && prev == scan[2] && prev == scan[3]) {
                uint32_t k = 3;
                while (k < MAX_MATCH && scan[k + 1] == prev) k++;
                s->match_length = k;
                if (s->match_length > s->lookahead) s->match_length = s->lookahead;
            }
        }
        if (s->match_length >= MIN_MATCH) {
            bflush = tally_dist(s, 1, s->match_length - MIN_MATCH);
            s->lookahead -= s->match_length;
            s->strstart += s->match_length;
            s->match_length = 0;
        } else {
            bflush = tally_lit(s, s->window[s->strstart]);
            s->lookahead--;
            s->strstart++;
        }
        if (bflush && flush_block(s, 0)) return -1;
    }
    return flush_block(s, 1) ? -1 : 0;
}

/* deflate_huff (Z_HUFFMAN_ONLY): literals only */
static int deflate_huff(pd_enc *s) {
    int bflush;
    for (;;) {
        if (s->lookahead == 0) {
            fill_window(s);
            if (s->lookahead == 0) break;
        }
        s->match_length = 0;
        bflush = tally_lit(s, s->window[s->strstart]);
        s->lookahead--;
        s->strstart++;
        if (bflush && flush_block(s, 0)) return -1;
    }
    return flush_block(s, 1) ? -1 : 0;
}

static uint32_t adler32_of(const uint8_t *p, size_t n) {
    uint32_t a = 1, b = 0;
    while (n) {
        size_t k = n < 5552 ? n : 5552, i;   /* zlib's NMAX: the sums stay under 2^32 */
        for (i = 0; i < k; i++) { a += p[i]; b += a; }
        a %= 65521u; b %= 65521u;
        p += k; n -= k;
    }
    return (b << 16) | a;
}

static void w_zlib_header(pd_w *w, int wbits, uint32_t flevel) {
    uint32_t hdr = ((8u + (((uint32_t)wbits - 8u) << 4)) << 8) | (flevel << 6);
    hdr += 31 - (hdr % 31);
    w_byte(w, (uint8_t)(hdr >> 8)); w_byte(w, (uint8_t)hdr);
}

static void w_be32(pd_w *w, uint32_t v) {
    w_byte(w, (uint8_t)(v >> 24)); w_byte(w, (uint8_t)(v >> 16)); w_byte(w, (uint8_t)(v >> 8)); w_byte(w, (uint8_t)v);
}

/* The encoder's memory, allocated once for the largest setting (windowBits 15, memLevel 9) and used by every run of
 * a call. A run clears the hash heads; the window and the chain entries it reads are the ones it wrote (zlib's own
 * rule: the bytes past the data are zeroed up to high_water, chains start at the cleared heads). */
typedef struct {
    pd_tabs T;
    pd_enc enc;
    uint8_t *window; uint32_t *head, *prev, *dist_buf; uint8_t *lc_buf;
} pd_ws;

static void ws_free(pd_ws *ws) {
    if (!ws) return;
    free(ws->window); free(ws->head); free(ws->prev); free(ws->dist_buf); free(ws->lc_buf); free(ws);
}

static pd_ws *ws_new(void) {
    pd_ws *ws = calloc(1, sizeof *ws);
    if (!ws) return NULL;
    ws->window = calloc(2u << 15, 1);
    ws->head = calloc(1u << 16, sizeof(uint32_t));
    ws->prev = calloc(1u << 15, sizeof(uint32_t));
    ws->dist_buf = calloc(1u << 15, sizeof(uint32_t));
    ws->lc_buf = calloc(1u << 15, 1);
    if (!ws->window || !ws->head || !ws->prev || !ws->dist_buf || !ws->lc_buf) { ws_free(ws); return NULL; }
    tabs_init(&ws->T);
    return ws;
}

/* Every head a run set is cleared again when the run ends, so the next run starts from cleared heads without paying
 * for the whole table: a head is set only at the hash of three consecutive input bytes (INSERT_STRING at a position
 * with MIN_MATCH bytes of input ahead), so a short input is walked and a long one clears the table. PDFD_CHECK
 * (tests, fuzzing) verifies that nothing is left. */
static void head_clean(pd_enc *s, const uint8_t *in, size_t n) {
    if (n / 8 >= s->hash_size) memset(s->head, 0, (size_t)s->hash_size * sizeof(uint32_t));
    else {
        uint32_t h = 0;
        size_t i;
        for (i = 0; i < n; i++) { UPDATE_HASH(s, h, in[i]); if (i >= 2) s->head[h] = 0; }
    }
#ifdef PDFD_CHECK
    { uint32_t k; for (k = 0; k < s->hash_size; k++) if (s->head[k]) __builtin_trap(); }
#endif
}

/* One zlib deflate() of the whole input with Z_FINISH: the zlib header, the blocks, the Adler-32 trailer. Writes
 * through w (a trial compares with w->ref). level 1-9, mem 1-9, wbits 9-15, strategy PD_*. Returns 0, or -1 when the
 * trial mismatched, the output did not fit or memory ran out. */
static int deflate_run(pd_ws *ws, const uint8_t *in, size_t n, int level, int mem, int wbits, int strategy, pd_w *w) {
    pd_enc *s = &ws->enc;
    const pd_tabs *T = &ws->T;
    uint32_t flevel;
    int r;
    memset(s, 0, sizeof *s);
    s->T = T; s->w = w; s->strategy = strategy;
    s->window = ws->window; s->head = ws->head; s->prev = ws->prev; s->dist_buf = ws->dist_buf; s->lc_buf = ws->lc_buf;
    s->w_size = 1u << wbits; s->w_mask = s->w_size - 1; s->window_size = 2 * s->w_size;
    s->hash_bits = (uint32_t)mem + 7; s->hash_size = 1u << s->hash_bits; s->hash_mask = s->hash_size - 1;
    s->hash_shift = (s->hash_bits + MIN_MATCH - 1) / MIN_MATCH;
    s->lit_bufsize = 1u << (mem + 6);
    s->max_dist = s->w_size - MIN_LOOKAHEAD;
    s->max_chain = cfg_table[level].chain; s->good_match = cfg_table[level].good;
    s->max_lazy = cfg_table[level].lazy; s->nice_match = cfg_table[level].nice;
    s->in = in; s->avail_in = n;
    s->match_length = s->prev_length = MIN_MATCH - 1;
    s->ld.elems = LCODES; s->ld.extra = extra_lbits; s->ld.base = 257; s->ld.max_length = MAX_BITS; s->ld.stree = T->stat_l;
    s->dd.elems = DCODES; s->dd.extra = extra_dbits; s->dd.base = 0; s->dd.max_length = MAX_BITS; s->dd.stree = T->stat_d;
    s->bd.elems = BLCODES; s->bd.extra = extra_blbits; s->bd.base = 0; s->bd.max_length = MAX_BL_BITS; s->bd.stree = NULL;
    init_block(s);
    /* zlib header: CM 8, CINFO = windowBits - 8, FLEVEL from the level and the strategy, FCHECK */
    flevel = strategy >= PD_HUFFMAN || level < 2 ? 0 : level < 6 ? 1 : level == 6 ? 2 : 3;
    w_zlib_header(w, wbits, flevel);
    if (w->bad || w->oom) return -1;
    r = strategy == PD_HUFFMAN ? deflate_huff(s) : strategy == PD_RLE ? deflate_rle(s)
        : cfg_table[level].fast ? deflate_fast(s) : deflate_slow(s);
    head_clean(s, in, n);
    if (r) return -1;
    w_be32(w, adler32_of(in, n));
    return w->bad || w->oom ? -1 : 0;
}

/* A zlib stream of stored blocks (zlib level 0, or a writer that only stores): the header with the FLEVEL given, blocks
 * of bs bytes, the last block final; with extra, a full last block is followed by an empty final block. Same returns. */
static int stored_run(const uint8_t *in, size_t n, int wbits, uint32_t flevel, uint32_t bs, int extra, pd_w *w) {
    size_t pos = 0;
    w_zlib_header(w, wbits, flevel);
    for (;;) {
        size_t left = n - pos;
        uint32_t len = left > bs ? bs : (uint32_t)left;
        int last = extra ? left < bs : left <= bs;
        w_byte(w, (uint8_t)last);
        w_byte(w, (uint8_t)len); w_byte(w, (uint8_t)(len >> 8));
        w_byte(w, (uint8_t)~len); w_byte(w, (uint8_t)(~len >> 8));
        w_bytes(w, in + pos, len);
        pos += len;
        if (last || w->bad || w->oom) break;
    }
    w_be32(w, adler32_of(in, n));
    return w->bad || w->oom ? -1 : 0;
}

/* ------------------------------------------------------------------ inflate (zlib streams, puff-style) */
/* shape: what the blocks of the stream say about the encoder, read while inflating (find_setting) */
typedef struct {
    uint64_t first_syms;     /* literal and match symbols of the first block (when it is not stored) */
    uint32_t blocks;         /* number of blocks */
    int first_type;          /* BTYPE of the first block */
    int dynamic;             /* some block has dynamic codes */
    int matches, far;        /* some match; some match with a distance above 1 */
} pd_shape;
typedef struct { const uint8_t *in; size_t n, pos; uint32_t bitbuf; int bitcnt; int err; pd_shape sh; } pd_in;
typedef struct { uint16_t count[MAX_BITS + 1]; uint16_t symbol[320]; } pd_huff;

static int getbits(pd_in *s, int need) {
    uint32_t v;
    while (s->bitcnt < need) {
        if (s->pos >= s->n) { s->err = 1; return 0; }
        s->bitbuf |= (uint32_t)s->in[s->pos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    v = s->bitbuf & ((1u << need) - 1);
    s->bitbuf >>= need; s->bitcnt -= need;
    return (int)v;
}

static int huff_build(pd_huff *h, const uint8_t *len, int n) {
    int symbol, left = 1, l;
    uint16_t offs[MAX_BITS + 2];
    memset(h->count, 0, sizeof h->count);
    for (symbol = 0; symbol < n; symbol++) h->count[len[symbol]]++;
    if (h->count[0] == n) return 0;
    for (l = 1; l <= MAX_BITS; l++) { left <<= 1; left -= h->count[l]; if (left < 0) return left; }
    offs[1] = 0;
    for (l = 1; l < MAX_BITS; l++) offs[l + 1] = (uint16_t)(offs[l] + h->count[l]);
    for (symbol = 0; symbol < n; symbol++)
        if (len[symbol] != 0) h->symbol[offs[len[symbol]]++] = (uint16_t)symbol;
    return left;
}

static int huff_decode(pd_in *s, const pd_huff *h) {
    int len, code = 0, first = 0, index = 0, count;
    for (len = 1; len <= MAX_BITS; len++) {
        code |= getbits(s, 1);
        if (s->err) return -1;
        count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count; first += count; first <<= 1; code <<= 1;
    }
    return -1;
}

static const uint16_t lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint16_t lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint16_t dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

typedef struct { uint8_t *p; size_t n, cap, max; int err; } pd_obuf;

static int obuf_put(pd_obuf *o, uint8_t c) {
    if (o->n == o->cap) {
        size_t nc;
        uint8_t *p;
        if (o->cap >= o->max) { o->err = 1; return -1; }
        nc = o->cap ? o->cap * 2 : 4096;
        if (nc > o->max) nc = o->max;
        p = realloc(o->p, nc);
        if (!p) { o->err = 1; return -1; }
        o->p = p; o->cap = nc;
    }
    o->p[o->n++] = c;
    return 0;
}

/* raw deflate from s->pos; returns 0 or -1 */
static int inflate_codes(pd_in *s, pd_obuf *o, const pd_huff *lc, const pd_huff *dc) {
    for (;;) {
        int sym = huff_decode(s, lc), len, dist;
        if (s->err || sym < 0) return -1;
        if (sym == 256) return 0;
        if (s->sh.blocks == 0) s->sh.first_syms++;
        if (sym < 256) { if (obuf_put(o, (uint8_t)sym)) return -1; continue; }
        sym -= 257;
        if (sym >= 29) return -1;
        len = lbase[sym] + getbits(s, lext[sym]);
        if (s->err) return -1;
        sym = huff_decode(s, dc);
        if (s->err || sym < 0 || sym >= 30) return -1;
        dist = dbase[sym] + getbits(s, dext[sym]);
        if (s->err || (size_t)dist > o->n) return -1;
        s->sh.matches = 1; if (dist > 1) s->sh.far = 1;
        while (len--) { if (obuf_put(o, o->p[o->n - (size_t)dist])) return -1; }
    }
}

static int inflate_raw(pd_in *s, pd_obuf *o) {
    pd_huff fixl, fixd;   /* per call: no shared state between threads */
    int last;
    do {
        int type;
        last = getbits(s, 1);
        type = getbits(s, 2);
        if (s->err) return -1;
        if (s->sh.blocks == 0) s->sh.first_type = type;
        if (type == 2) s->sh.dynamic = 1;
        if (type == 0) {
            size_t len, nlen;
            s->bitbuf = 0; s->bitcnt = 0;   /* discard to a byte boundary (the buffer holds fewer than 8 bits) */
            if (s->pos + 4 > s->n) return -1;
            len = s->in[s->pos] | (s->in[s->pos + 1] << 8);
            nlen = s->in[s->pos + 2] | (s->in[s->pos + 3] << 8);
            s->pos += 4;
            if (len != (~nlen & 0xffff) || s->pos + len > s->n) return -1;
            while (len--) if (obuf_put(o, s->in[s->pos++])) return -1;
        } else if (type == 1) {
            uint8_t lens[320];
            int i;
            for (i = 0; i < 144; i++) lens[i] = 8;
            for (; i < 256; i++) lens[i] = 9;
            for (; i < 280; i++) lens[i] = 7;
            for (; i < 288; i++) lens[i] = 8;
            if (huff_build(&fixl, lens, 288) != 0) return -1;
            for (i = 0; i < 30; i++) lens[i] = 5;
            if (huff_build(&fixd, lens, 30) < 0) return -1;
            if (inflate_codes(s, o, &fixl, &fixd)) return -1;
        } else if (type == 2) {
            static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            uint8_t lens[320];
            pd_huff lencode, lcode, dcode;
            int nlen = getbits(s, 5) + 257, ndist = getbits(s, 5) + 1, ncode = getbits(s, 4) + 4, index;
            if (s->err || nlen > 286 || ndist > 30) return -1;
            memset(lens, 0, sizeof lens);
            for (index = 0; index < ncode; index++) lens[order[index]] = (uint8_t)getbits(s, 3);
            for (; index < 19; index++) lens[order[index]] = 0;
            if (s->err || huff_build(&lencode, lens, 19) != 0) return -1;
            index = 0;
            while (index < nlen + ndist) {
                int sym = huff_decode(s, &lencode), rep = 0, val = 0;
                if (s->err || sym < 0) return -1;
                if (sym < 16) { lens[index++] = (uint8_t)sym; continue; }
                if (sym == 16) {
                    if (index == 0) return -1;
                    val = lens[index - 1]; rep = 3 + getbits(s, 2);
                } else if (sym == 17) rep = 3 + getbits(s, 3);
                else rep = 11 + getbits(s, 7);
                if (s->err || index + rep > nlen + ndist) return -1;
                while (rep--) lens[index++] = (uint8_t)val;
            }
            if (lens[256] == 0) return -1;
            if (huff_build(&lcode, lens, nlen) < 0) return -1;
            if (huff_build(&dcode, lens + nlen, ndist) < 0) return -1;
            if (inflate_codes(s, o, &lcode, &dcode)) return -1;
        } else return -1;
        s->sh.blocks++;
    } while (!last);
    return 0;
}

/* a zlib stream at in[0..n): the inflated bytes (malloc'd, at most max) and the stream's length. 0 or -1. *work
 * gains the bytes read and written, whatever the result. */
static int pd_inflate_zlib(const uint8_t *in, size_t n, size_t max, uint8_t **out, size_t *outn, size_t *used, uint64_t *work, pd_shape *sh) {
    pd_in s;
    pd_obuf o;
    int rc = -1;
    if (n < 6) return -1;
    memset(&s, 0, sizeof s); memset(&o, 0, sizeof o);
    s.in = in; s.n = n; s.pos = 2; o.max = max ? max : 1;
    if (inflate_raw(&s, &o) == 0 && s.pos <= n && n - s.pos >= 4) {
        uint32_t want = ((uint32_t)in[s.pos] << 24) | ((uint32_t)in[s.pos + 1] << 16) | ((uint32_t)in[s.pos + 2] << 8) | in[s.pos + 3];
        if (want == adler32_of(o.p, o.n)) {
            s.pos += 4;
            *out = o.p; *outn = o.n; *used = s.pos; *sh = s.sh;
            o.p = NULL;
            rc = 0;
        }
    }
    *work += (uint64_t)s.pos + o.n;
    free(o.p);
    return rc;
}

/* ------------------------------------------------------------------ recipe and container */
static void w_uvar(pd_w *w, uint64_t v) {
    do { uint8_t c = v & 0x7f; v >>= 7; w_byte(w, v ? (uint8_t)(c | 0x80) : c); } while (v);
}

/* a uvarint inside p[0..n): at most 10 bytes, no bits past 64, no padding (the shortest form only) */
static int get_uvar(const uint8_t *p, size_t n, size_t *pos, uint64_t *v) {
    int shift = 0; uint64_t r = 0;
    for (;;) {
        uint8_t c;
        if (*pos >= n || shift > 63) return -1;
        c = p[(*pos)++];
        if (shift == 63 && (c & 0x7e)) return -1;
        r |= (uint64_t)(c & 0x7f) << shift;
        if (!(c & 0x80)) { if (c == 0 && shift) return -1; break; }
        shift += 7;
    }
    *v = r;
    return 0;
}

static int is_zlib_header(const uint8_t *q, size_t avail) {
    return avail >= 2 && (q[0] & 0x0f) == 8 && (q[0] >> 4) <= 7 && ((q[0] << 8) | q[1]) % 31 == 0 && !(q[1] & 0x20);
}

/* one record's setting: kind PDFD_KIND_ZLIB (level, strategy, mem, wbits) or PDFD_KIND_STORED (wbits, flevel, bs, extra) */
typedef struct { int kind, level, strategy, mem, wbits, flevel, extra; uint32_t bs; } pd_set;

static int run_setting(pd_ws *ws, const uint8_t *u, size_t un, const pd_set *st, pd_w *w) {
    if (st->kind == PDFD_KIND_STORED) return stored_run(u, un, st->wbits, (uint32_t)st->flevel, st->bs, st->extra, w);
    return deflate_run(ws, u, un, st->level, st->mem, st->wbits, st->strategy, w);
}

static int try_setting(pd_ws *ws, const uint8_t *u, size_t un, const uint8_t *comp, size_t clen, const pd_set *st, uint64_t *work) {
    pd_w w;
    int r;
    memset(&w, 0, sizeof w);
    w.ref = comp; w.refn = clen;
    r = run_setting(ws, u, un, st, &w);
    /* the work of a trial: the output it produced before it stopped, and the input behind it (a trial stops at the
     * first block that differs) */
    *work += (uint64_t)w.pos + (st->kind == PDFD_KIND_STORED ? 0 : (uint64_t)(un - ws->enc.avail_in));
    return r == 0 && !w.bad && !w.oom && w.pos == clen;
}

/* Find the setting that rebuilds comp[0..clen) from u (the inflated stream). The header fixes windowBits and FLEVEL
 * (the level class, 0 for the strategies that do not search); memLevel is tried from 8, zlib's default. The order is
 * fixed, so the setting found is a function of the stream alone. 0 when none rebuilds it.
 * The stream's blocks rule settings out before any trial, and no setting that could match is skipped: zlib ends a
 * block that is not the last when it holds 2^(memLevel + 6) - 1 symbols, so a first block followed by another names
 * the memLevel (or shows that the encoder was not zlib), and a lone block allows the memLevels with more room than
 * that; Z_HUFFMAN_ONLY writes no match, Z_RLE no distance above 1, Z_FIXED no dynamic block. */
static int find_setting(pd_ws *ws, const uint8_t *u, size_t un, const uint8_t *comp, size_t clen, uint32_t kinds,
                        const pd_shape *sh, pd_set *out, uint64_t *work) {
    static const int mem_order[9] = {8, 9, 7, 6, 5, 4, 3, 2, 1};
    static const int cand[4][4] = {{1, 0, 0, 0}, {2, 3, 4, 5}, {6, 0, 0, 0}, {7, 8, 9, 0}};
    static const int ncand[4] = {1, 4, 1, 3};
    int wbits = (comp[0] >> 4) + 8, flevel = comp[1] >> 6, mi, k, sg;
    pd_set st;
    memset(&st, 0, sizeof st);
    if ((kinds & PDFD_K_STORED) && clen >= 11 && (comp[2] & 0xfe) == 0) {
        /* stored blocks: the first block's length is the block size (65535 for a lone block, zlib's own) */
        uint32_t len = comp[3] | ((uint32_t)comp[4] << 8);
        st.kind = PDFD_KIND_STORED; st.wbits = wbits; st.flevel = flevel;
        st.bs = (comp[2] & 1) || len == 0 ? 65535u : len;
        for (st.extra = 0; st.extra < 2; st.extra++)
            if (try_setting(ws, u, un, comp, clen, &st, work)) { *out = st; return 1; }
        memset(&st, 0, sizeof st);
    }
    if (wbits < 9) return 0;
    st.kind = PDFD_KIND_ZLIB; st.wbits = wbits;
    for (mi = 0; mi < 9; mi++) {
        st.mem = mem_order[mi];
        if (sh->first_type != 0) {
            const uint64_t room = ((uint64_t)1 << (st.mem + 6)) - 1;
            if (sh->blocks > 1 ? sh->first_syms != room : sh->first_syms >= room) continue;
        }
        for (sg = 0; sg < PD_NSTRATEGY; sg++) {
            static const int sorder[PD_NSTRATEGY] = {PD_DEFAULT, PD_FILTERED, PD_HUFFMAN, PD_RLE, PD_FIXED};
            st.strategy = sorder[sg];
            if (!(kinds & (1u << st.strategy))) continue;
            if ((st.strategy == PD_HUFFMAN && sh->matches) || (st.strategy == PD_RLE && sh->far) || (st.strategy == PD_FIXED && sh->dynamic)) continue;
            if (st.strategy == PD_HUFFMAN || st.strategy == PD_RLE) {
                /* no level in the output: FLEVEL is 0 and the level is recorded as 1 */
                if (flevel != 0) continue;
                st.level = 1;
                if (try_setting(ws, u, un, comp, clen, &st, work)) { *out = st; return 1; }
            } else if (st.strategy == PD_FIXED) {
                /* FLEVEL is 0 at every level: all nine are candidates */
                if (flevel != 0) continue;
                for (st.level = 1; st.level <= 9; st.level++)
                    if (try_setting(ws, u, un, comp, clen, &st, work)) { *out = st; return 1; }
            } else {
                for (k = 0; k < ncand[flevel]; k++) {
                    st.level = cand[flevel][k];
                    /* filtered differs from default only in deflate_slow (levels 4-9) */
                    if (st.strategy == PD_FILTERED && cfg_table[st.level].fast) continue;
                    if (try_setting(ws, u, un, comp, clen, &st, work)) { *out = st; return 1; }
                }
            }
        }
    }
    return 0;
}

static size_t uvar_len(uint64_t v) { size_t k = 1; while (v >>= 7) k++; return k; }

static void w_record(pd_w *r, size_t gap, size_t un, const pd_set *st) {
    w_uvar(r, gap); w_uvar(r, un);
    w_byte(r, (uint8_t)st->kind);
    if (st->kind == PDFD_KIND_STORED) {
        w_byte(r, (uint8_t)(st->wbits | st->flevel << 4 | st->extra << 6));
        w_uvar(r, st->bs);
    } else {
        w_byte(r, (uint8_t)(st->level | st->strategy << 4)); w_byte(r, (uint8_t)st->mem); w_byte(r, (uint8_t)st->wbits);
    }
}

int kolmo_pdfd_forward(const uint8_t *in, size_t n, const kolmo_pdfd_opts *opts, uint8_t **out, size_t *outn, kolmo_pdfd_stats *stats) {
    static const kolmo_pdfd_opts defaults = {0};
    pd_ws *ws;
    pd_w recipe, body, file;
    size_t i, pos = 0, count = 0, min_comp, max_inflate;
    uint64_t max_layout, layout, waste = 0, waste_max, work = 0, work_max;
    uint32_t kinds;
    kolmo_pdfd_stats st;
    int rc = -1;
    memset(&st, 0, sizeof st);
    if (stats) *stats = st;
    if (!opts) opts = &defaults;
    min_comp = opts->min_comp ? opts->min_comp : PDFD_MIN_COMP;
    if (min_comp < 12) min_comp = 12;
    max_inflate = opts->max_inflate && opts->max_inflate < PDFD_MAX_INFLATE ? opts->max_inflate : PDFD_MAX_INFLATE;
    max_layout = opts->max_layout ? opts->max_layout : (uint64_t)n * PDFD_LAYOUT_FACTOR + PDFD_LAYOUT_SLACK;
    kinds = opts->kinds ? opts->kinds : PDFD_K_ALL;
    /* bounds on the work spent on streams that are not rebuilt: hostile input cannot cost more than a multiple of
     * its size. Both are functions of the input and the options only. */
    waste_max = (uint64_t)n * 256 + ((uint64_t)256 << 20);
    work_max = max_layout * 8 + ((uint64_t)64 << 20);
    ws = ws_new();
    if (!ws) return -1;
    memset(&recipe, 0, sizeof recipe); memset(&body, 0, sizeof body); memset(&file, 0, sizeof file);
    layout = n;
    for (i = 0; n >= 6 && i <= n - 6; i++) {
        size_t q, used = 0, gap, un = 0, rec;
        uint8_t *u = NULL;
        pd_set set;
        pd_shape sh;
        const uint8_t *hit = memchr(in + i, 's', n - 5 - i);
        if (!hit) break;
        i = (size_t)(hit - in);
        if (memcmp(in + i, "stream", 6) != 0) continue;
        if (i >= 3 && memcmp(in + i - 3, "end", 3) == 0) continue;
        q = i + 6;
        if (q + 1 < n && in[q] == '\r' && in[q + 1] == '\n') q += 2;
        else if (q < n && (in[q] == '\n' || in[q] == '\r')) q += 1;
        else continue;
        if (q >= n || !is_zlib_header(in + q, n - q)) continue;
        if (waste > waste_max || work > work_max) break;
        if (pd_inflate_zlib(in + q, n - q, max_inflate, &u, &un, &used, &waste, &sh) != 0) continue;
        waste -= (uint64_t)used + un;                      /* a stream that inflates is not waste */
        st.streams++;
        /* a stream is rebuilt when it passes the gate, fits the layout budget, has a setting, and (with a trial) its
         * content codes smaller on its own than the stream is long; otherwise it stays verbatim. Either way the scan
         * resumes after it: a stream's bytes hold no streams. */
        if (used >= min_comp && un <= max_layout && layout - used <= max_layout - un
            && find_setting(ws, u, un, in + q, used, kinds, &sh, &set, &work)) {
            int keep = 1;
            st.matched++;
            st.matched_kind[set.kind == PDFD_KIND_STORED ? PD_NSTRATEGY : set.strategy]++;
            if (set.kind == PDFD_KIND_ZLIB) st.matched_mem[set.mem]++;
            gap = q - pos;
            rec = uvar_len(gap) + uvar_len(un) + (set.kind == PDFD_KIND_STORED ? 2 + uvar_len(set.bs) : 4);
            if (opts->trial && un >= opts->trial_min) {
                size_t t = opts->trial(opts->ctx, u, un);
                keep = t != 0 && t < used && rec < used - t;
            }
            if (keep) {
                w_record(&recipe, gap, un, &set);
                w_bytes(&body, in + pos, gap);
                w_bytes(&body, u, un);
                count++;
                st.rebuilt++;
                st.deflate_bytes += used;
                st.inflated_bytes += un;
                layout = layout - used + un;
                pos = q + used;
            }
        }
        free(u);
        i = q + used - 1;                                  /* the loop's i++ resumes after the stream */
        if (recipe.oom || body.oom) goto done;
    }
    w_bytes(&body, in + pos, n - pos);
    /* "PDX1" uvarint(length of the recipe) recipe body, recipe = uvarint(count) records */
    w_bytes(&file, (const uint8_t *)"PDX1", 4);
    w_uvar(&file, uvar_len(count) + recipe.pos);
    w_uvar(&file, count);
    w_bytes(&file, recipe.buf, recipe.pos);
    w_bytes(&file, body.buf, body.pos);
    if (!file.oom && !file.bad && !recipe.oom && !body.oom) {
        *out = file.buf; *outn = file.pos; file.buf = NULL;
        rc = 0;
    }
done:
    free(file.buf); free(recipe.buf); free(body.buf);
    ws_free(ws);
    if (stats) *stats = st;
    return rc;
}

/* The records of kolmo_pdfd_forward: the rebuilt bytes of the body, in order, through w. */
static int inverse_run(const uint8_t *in, size_t n, pd_w *w) {
    pd_ws *ws;
    size_t pos, hend, bp;
    uint64_t v, count, k;
    int rc = -1;
    if (n < 6 || memcmp(in, "PDX1", 4) != 0) return -1;
    pos = 4;
    if (get_uvar(in, n, &pos, &v) || v == 0 || v > n - pos) return -1;
    hend = pos + (size_t)v;         /* the recipe is in[pos..hend), the body in[hend..n) */
    bp = hend;
    if (get_uvar(in, hend, &pos, &count)) return -1;
    if (count > (hend - pos) / 5) return -1;   /* a record is at least 5 bytes */
    ws = ws_new();
    if (!ws) return -1;
    for (k = 0; k < count; k++) {
        uint64_t gap, ulen;
        pd_set st;
        memset(&st, 0, sizeof st);
        if (get_uvar(in, hend, &pos, &gap) || get_uvar(in, hend, &pos, &ulen) || pos >= hend) goto bad;
        st.kind = in[pos++];
        if (st.kind == PDFD_KIND_ZLIB) {
            if (hend - pos < 3) goto bad;
            st.level = in[pos] & 15; st.strategy = in[pos] >> 4; st.mem = in[pos + 1]; st.wbits = in[pos + 2]; pos += 3;
            if (st.level < 1 || st.level > 9 || st.strategy >= PD_NSTRATEGY || st.mem < 1 || st.mem > 9 || st.wbits < 9 || st.wbits > 15) goto bad;
            if ((st.strategy == PD_HUFFMAN || st.strategy == PD_RLE) && st.level != 1) goto bad;
            if (st.strategy == PD_FILTERED && cfg_table[st.level].fast) goto bad;
        } else if (st.kind == PDFD_KIND_STORED) {
            uint64_t bs;
            if (pos >= hend) goto bad;
            st.wbits = in[pos] & 15; st.flevel = (in[pos] >> 4) & 3; st.extra = (in[pos] >> 6) & 1;
            if (in[pos] & 0x80) goto bad;
            pos++;
            if (get_uvar(in, hend, &pos, &bs) || bs < 1 || bs > 65535 || st.wbits < 8) goto bad;
            st.bs = (uint32_t)bs;
        } else goto bad;            /* other kinds: reserved (pdfflate.h) */
        if (gap > n - bp || ulen > n - bp - gap || ulen > PDFD_MAX_INFLATE) goto bad;
        w_bytes(w, in + bp, (size_t)gap);
        bp += (size_t)gap;
        /* the inflated segment, re-deflated with the recorded setting */
        if (w->bad || w->oom || run_setting(ws, in + bp, (size_t)ulen, &st, w) != 0) goto bad;
        bp += (size_t)ulen;
    }
    if (pos != hend) goto bad;      /* nothing after the last record */
    w_bytes(w, in + bp, n - bp);
    if (!w->bad && !w->oom) rc = 0;
bad:
    ws_free(ws);
    return rc;
}

int kolmo_pdfd_inverse(const uint8_t *in, size_t n, uint8_t **out, size_t *outn) {
    pd_w w;
    memset(&w, 0, sizeof w);
    if (inverse_run(in, n, &w) != 0) { free(w.buf); return -1; }
    if (!w.buf && !(w.buf = malloc(1))) return -1;
    *out = w.buf; *outn = w.pos;
    return 0;
}

int kolmo_pdfd_inverse_into(const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t *outn) {
    pd_w w;
    memset(&w, 0, sizeof w);
    w.buf = out; w.cap = cap; w.fixed = 1;
    if (inverse_run(in, n, &w) != 0) return -1;
    *outn = w.pos;
    return 0;
}

/* The encoder: plan, split, code the blocks on the pool, write the container. */
#ifndef KOLMO_REORDER_MIN
#define KOLMO_REORDER_MIN (64u << 20)   /* the dispatch window: at least this many input bytes, and 2 x threads blocks */
#endif
static uint64_t kolmo_reorder_window;            /* tests: a fixed window in bytes (0: the default) */
static size_t kolmo_reorder_held_max;            /* tests: the last call's reorder-buffer high-water mark, in bytes */
static int kolmo_test_sizing_fail;               /* tests: the e tier's sizing pass fails to allocate its index */
static int64_t compress_impl(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p);
#ifndef KOLMO_VID_MODES
#define KOLMO_VID_MODES 0x3E   /* modes (bit = kolmo_mode) in which a Y4M file takes the video route (codec 20): all but rt */
#endif
/* Format 2, video (codec 20): a whole 8-bit YUV4MPEG2 file becomes one block whose payload is a Kolmo frame of the
 * kvid layout (codecs/video.c), coded with the caller's parameters (blocks and threads as usual). Returns the frame
 * length written to dst (or output_fd), or 0 when the route does not apply or is not smaller than the input. */
static int64_t vid_compress_frame(const uint8_t *s, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *q) {
    if (n < 4096 || n > UINT32_MAX || memcmp(s, "YUV4MPEG2 ", 10) || !((KOLMO_VID_MODES >> q->mode) & 1)) return 0;
    size_t tn; uint8_t *t = kv_transform(s, n, &tn, q->threads > 0 ? q->threads : default_threads()); if (!t) return 0;
    size_t ic = kolmo_bound(tn, q), tot; uint8_t *in = malloc(ic), *f = NULL; int64_t z = -1;
    if (in) z = compress_impl(t, -1, tn, in, -1, ic, q);
    if (z > 0 && q->mem_limit && q->mem_limit != KOLMO_MEM_MAX) {
        /* Under an explicit cap this frame's declaration (below: the nested frame's figure, the layout and twice the
         * output) must stay within it, as every frame's does. When the nested frame, sized against the whole cap,
         * leaves too little, it is coded again under what this frame's own buffers leave of the cap; when that is
         * under the mode's floor the nested call refuses and the file takes the ordinary route. */
        const uint64_t own = 2 * (uint64_t)n + tn, xc = kmem_cap_step(q->mem_limit);
        if (kmem_declared(in[11]) + own > xc) {
            kolmo_params qi = *q; qi.mem_limit = xc > own ? xc - own : 1;
            z = compress_impl(t, -1, tn, in, -1, ic, &qi);
        }
    }
    free(t);
    if (z <= 0 || (tot = HDR + IDX + 4 + (size_t)z) >= n) { free(in); return 0; }
    f = output_fd >= 0 ? malloc(tot) : tot <= cap ? dst : NULL;
    if (!f) { free(in); return 0; }
    memset(f, 0, HDR + IDX + 4); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = (uint8_t)q->mode;
    f[11] = kmem_code(kmem_declared(in[11]) + 2 * (uint64_t)n + tn);   /* the nested frame's figure, the layout and the output */
    put64(f + 12, n); put32(f + 20, 1); put32(f + 24, (uint32_t)n);
    uint8_t *e = f + HDR; put32(e, (uint32_t)n); put32(e + 4, (uint32_t)(4 + z)); put32(e + 8, blk_sum(s, n)); e[12] = C_VID;
    f[HDR + IDX] = T_NONE; memcpy(f + HDR + IDX + 4, in, (size_t)z); free(in);
    uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, IDX); put32(f + 28, hc);
    if (output_fd >= 0) { int r = write_block(output_fd, f, tot, 0); free(f); return r ? r : (int64_t)tot; }
    return (int64_t)tot;
}
/* Levels 8-9: the repeat probe that guards the segment merge. The share, in parts per thousand, of b's content-defined
 * anchors (a gear hash picks about one position in 256; the anchor is the 32 bytes there) that also occur in the last
 * KOLMO_MERGE_WIN bytes of a. Neighbouring members of a source tarball repeat each other (mozilla, samba); unrelated
 * members (Silesia's) share almost nothing, and merging those sends text and binary to one block coder (silesia.tar
 * +1.25% at -9 with the merge unguarded). Deterministic: it reads the bytes only. */
#ifndef KOLMO_MERGE_WIN
#define KOLMO_MERGE_WIN ((size_t)16 << 20)     /* bytes of each neighbour the probe reads: the end of a, the start of b */
#endif
#ifndef KOLMO_MERGE_SHARE
#define KOLMO_MERGE_SHARE 4u                   /* per mille: mozilla's members 5-20, samba's runs 23, Silesia's members 0 */
#endif
#ifndef KOLMO_MERGE_L8
#define KOLMO_MERGE_L8 ((uint64_t)2 << 20)     /* level 8: a merged unit stays within what it codes both ways whole */
#endif
#ifndef KOLMO_MERGE_MIN
#define KOLMO_MERGE_MIN ((uint64_t)1 << 10)   /* levels 8-9: a merge counts only if it joins two parts of at least this;
                                                 joins of smaller parts alone (runs of tar headers) are undone, so such a
                                                 file is not taken: silesia.tar's gained 75 B and cost the sizing pass
                                                 (the e tier: no gain, plain speed) */
#endif
#ifndef KOLMO_MERGE_SMALL
#define KOLMO_MERGE_SMALL ((uint64_t)8 << 20)  /* R03's interim rule: two neighbours of at most 8 MiB always merge */
#endif
static uint64_t mg_fp(const uint8_t *p) {   /* 0: a periodic anchor (zero fill, padding), which says nothing */
    uint64_t a, b, c, d; memcpy(&a, p, 8); memcpy(&b, p + 8, 8); memcpy(&c, p + 16, 8); memcpy(&d, p + 24, 8);
    if (a == b && b == c && c == d) return 0;
    uint64_t h = (a * 0x9E3779B97F4A7C15ull) ^ (b * 0xC2B2AE3D27D4EB4Full);
    h = (h ^ (h >> 29)) * 0x165667B19E3779F9ull; h ^= (c * 0xFF51AFD7ED558CCDull) ^ (d * 0xC4CEB9FE1A85EC53ull);
    return (h ^ (h >> 31)) | 1;                          /* never 0: 0 marks an empty slot */
}
static unsigned seg_repeat_permille(const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
    enum { TB = 20, MASK = 0xFF };                       /* 2^20 slots (8 MiB) for at most 64 Ki anchors of a */
    uint64_t gear[256], z = 0x2545F4914F6CDD1Dull;
    for (int i = 0; i < 256; i++) { z += 0x9E3779B97F4A7C15ull; uint64_t x = z; x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull; x = (x ^ (x >> 27)) * 0x94D049BB133111EBull; gear[i] = x ^ (x >> 31); }
    if (an > KOLMO_MERGE_WIN) { a += an - KOLMO_MERGE_WIN; an = KOLMO_MERGE_WIN; }
    if (bn > KOLMO_MERGE_WIN) bn = KOLMO_MERGE_WIN;
    if (an < 64 || bn < 64) return 0;
    uint64_t *tab = calloc((size_t)1 << TB, sizeof(uint64_t)); if (!tab) return 0;
    uint64_t h = 0;
    for (size_t i = 0; i + 32 <= an; i++) {
        h = (h << 1) + gear[a[i]];
        if ((h >> 40 & MASK) == 0) { uint64_t f = mg_fp(a + i); if (!f) continue; size_t s = (size_t)(f >> (64 - TB));
            for (unsigned k = 0; k < 8 && tab[s] && tab[s] != f; k++) s = (s + 1) & (((size_t)1 << TB) - 1);
            if (!tab[s]) tab[s] = f; }
    }
    uint64_t seen = 0, hit = 0; h = 0;
    for (size_t i = 0; i + 32 <= bn; i++) {
        h = (h << 1) + gear[b[i]];
        if ((h >> 40 & MASK) == 0) { uint64_t f = mg_fp(b + i); if (!f) continue; size_t s = (size_t)(f >> (64 - TB)); seen++;
            for (unsigned k = 0; k < 8 && tab[s]; k++) { if (tab[s] == f) { hit++; break; } s = (s + 1) & (((size_t)1 << TB) - 1); } }
    }
    free(tab);
    return seen ? (unsigned)(hit * 1000 / seen) : 0;
}
static int kolmo_params_valid(const kolmo_params *p);
static int64_t compress_core(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p);
static int64_t compress_core_m(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p,
                               int merge, int *merged);
static int64_t merge_compress(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p);
#ifndef KOLMO_SQL_MODES
#define KOLMO_SQL_MODES 0x20   /* modes (bit = kolmo_mode) in which a SQLite database takes its route (codec 53): ultra */
#endif
#ifndef KOLMO_SQL_PROBE
#define KOLMO_SQL_PROBE 230    /* route when the probe codes the layout in at most this many 256ths of the database */
#endif
static _Thread_local int sql_force_route;    /* tests (this thread's calls): route every database the transform takes, whatever the probe says */
static _Thread_local int sql_net_runs;       /* tests: how many times the route was coded against the normal path's frame */
static _Thread_local uint64_t sql_decl_extra;  /* tests: bytes added to the route's decode figure (a declaration at the cap) */
static _Thread_local uint64_t sql_held;   /* bytes the SQLite route holds while it codes its layout (compress_core) */
/* Format 2, SQLite (codec 53): a whole SQLite 3 database becomes one block whose payload is a Kolmo frame of its
 * page-split layout (transforms/sqlite.c), coded with the caller's parameters; the layout's structure and its values are
 * its two segments (plan/meta.c). Only behind the `e` switch, at ultra (-Ue; KOLMO_T_REBUILD, read in compress_impl;
 * docs/ACCEPTANCE.md 3c): plain -U writes the normal path's frame, main's bytes, because coding both paths costs
 * 0.50-0.65x the normal path's encode speed (sqlite-r14c, r14d).
 * Keep the smaller: a database the transform takes is coded on the normal path first, and the route's frame is kept
 * only when it is smaller, so a database never comes out larger than on the normal path. The direct-path rule
 * (formats/LANE_RULES.md) allows skipping the normal path only below a bar under the lowest ratio of the normal path's
 * -U frame to the database's probe measured for the type. For SQLite that ratio runs from 0.046 (consecutive integers,
 * tests/sqlite/adv-counter.db) and 0.140 (a write-ahead log whose repeated pages lie more than 1 MiB apart) to 0.81,
 * while the routed frames are 0.025-0.50 of the probe, so such a bar would spare almost no database: there is none.
 * Nor would the probe alone do: on write-ahead logs that rewrite the same pages (tests/sqlite/adv-wal-counter.wal,
 * formats/sqlite/adv2) it sends logs to the route whose frames are 1.03-1.13x the normal path's.
 * The probe then decides whether the route is tried: the size probe (KLZH2 level 1, well under 1% of ultra's time and
 * a few MB of memory) measures the layout and the database, and the route is tried when the layout's size is at most
 * KOLMO_SQL_PROBE/256 (0.90) of the database's. On the measured corpus (benchmark/sqlite) every database the probe
 * sends to the route came out smaller there than on the normal path (the worst 0.976), and every one it keeps on the
 * normal path gained under 6%; a database the probe turns away costs the normal path, the transform and the probe.
 * The route is coded bounded by the normal path's frame, after it: in that order the route reuses the memory the
 * normal path freed. The other way round the route's freed memory (the probe's, the layout coder's) stayed resident
 * under the normal path's, as macOS keeps freed large blocks: 1.5x the normal path's peak on a 1.3 MB database at
 * -T1. Neither the layout nor the input mapping is held while the normal path codes: the transform checks the
 * database first and runs again after (it is deterministic, and cheap next to ultra coding). Returns the frame length
 * written (dst or output_fd), a negative error, or 0 when the route does not apply (the caller then runs the normal
 * path). */
/* the size probe in pieces of 1 MiB: its buffers stay small, and freed they are reused piece after piece */
static size_t sql_probe(const uint8_t *p, size_t n) {
    size_t r = 0;
    for (size_t o = 0; o < n; o += (size_t)1 << 20) r += kprobe_size_l(p + o, n - o < ((size_t)1 << 20) ? n - o : (size_t)1 << 20, 1);
    return r;
}
static int64_t sql_compress_frame(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p) {
    if (!p || !kolmo_params_valid(p) || n < 512 || n > UINT32_MAX || !((KOLMO_SQL_MODES >> p->mode) & 1)) return 0;
    if (!(p->transforms & 3) || (p->transforms & (KOLMO_T_TYPED_HUF | KOLMO_T_COLUMNS))) return 0;
    /* an explicit cap (-M, mem_limit) must cover the route beside the mode's floor: the transform holds the input
     * mapped and the layout (about 2n), else the normal path alone (main's frame). The route's own coding then runs
     * under the cap less what it holds (below), and a frame whose decode figure exceeds the cap is not kept. */
    /* the cap as the format decisions read it: rounded down to a declarable step (kmem_cap_step, as compress_core) */
    const uint64_t xcap = kmem_cap_step(p->mem_limit && p->mem_limit != KOLMO_MEM_MAX ? p->mem_limit : 0);
    if (xcap && xcap < 2 * (uint64_t)n + kmem_floor(p->mode)) return 0;
    const uint8_t *s = src; void *m = MAP_FAILED;
    if (input_fd >= 0) {                                        /* map the file only when it starts like a database */
        uint8_t h[16];
        if (pread(input_fd, h, 16, 0) != 16 || !sq_magic(h, 16)) return 0;
        m = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0); if (m == MAP_FAILED) return 0;
        s = m;
    } else if (!src || !sq_magic(src, n)) return 0;
    int64_t ret = 0, r = -1; size_t tn = 0, best = 0; uint32_t sum = 0;
    uint8_t *t = sq_transform(s, n, &tn), *in = NULL, *f = NULL, *alt = NULL;
    if (!t) goto done;                                            /* not a database the route takes */
    sq_layout_free(t, tn); t = NULL;
    if (m != MAP_FAILED) { munmap(m, n); m = MAP_FAILED; }
    {   /* the normal path first, into memory */
        size_t ac = kolmo_bound(n, p); alt = malloc(ac);
        r = alt ? compress_core(src, input_fd, n, alt, -1, ac, p) : -1;
        if (r <= 0) goto done;                                    /* ret 0: the caller runs the normal path */
        best = (size_t)r < n ? (size_t)r : n;                     /* the frame the route must beat */
        uint8_t *shrunk = realloc(alt, (size_t)r); if (shrunk) alt = shrunk;   /* hold the frame, not its bound */
    }
    if (best <= HDR + IDX + 4 + 1) goto normal;
    if (input_fd >= 0) { m = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0); if (m == MAP_FAILED) goto normal; s = m; }
    t = sq_transform(s, n, &tn);                                  /* the same layout again */
    if (t) {
        /* the probe: the size probe (KLZH2 1, common.h) of the layout against that of the database */
        size_t zl = sql_probe(t, tn), zr = sql_probe(s, n);
        if ((uint64_t)zl * 256 > (uint64_t)zr * KOLMO_SQL_PROBE && !sql_force_route) { sq_layout_free(t, tn); t = NULL; }
        else sum = blk_sum(s, n);
    }
    if (m != MAP_FAILED) { munmap(m, n); m = MAP_FAILED; }        /* not needed again: the layout rebuilds it */
    if (!t) goto normal;
    {
        size_t ic = best - (HDR + IDX + 4) - 1; in = malloc(ic);  /* the route's frame must come out smaller */
        sql_net_runs++;
        /* held while the layout is coded: the layout, the normal frame and the route's output (at most 2n beside the
         * layout); the outer frame declares the same allowance over the nested frame's figure (below) */
        kolmo_params rq = *p; const uint64_t held = (uint64_t)tn + 2 * (uint64_t)n;
        if (xcap && xcap < held + kmem_floor(p->mode)) { sq_layout_free(t, tn); t = NULL; goto normal; }
        if (xcap) rq.mem_limit = xcap - held;
        sql_held = held;
        int64_t z = in ? compress_core(t, -1, tn, in, -1, ic, &rq) : -1;   /* the layout is not a database */
        sql_held = 0;
        sq_layout_free(t, tn); t = NULL;
        if (z <= 0) goto normal;                                  /* the route does not pay: the normal path's frame */
        /* the decode figure: the nested frame's, the layout and the output, rounded up as the header codes it. Under an
         * explicit cap a frame must decode within the cap it was written with: a larger figure keeps the normal frame */
        const uint8_t decl = kmem_code(kmem_declared(in[11]) + 2 * (uint64_t)n + tn + sql_decl_extra);
        if (xcap && kmem_declared(decl) > xcap) goto normal;
        size_t tot = HDR + IDX + 4 + (size_t)z; uint8_t hb[HDR + IDX + 4];
        f = output_fd >= 0 ? hb : tot <= cap ? dst : NULL;          /* to a file: the header, then the nested frame */
        if (!f) { ret = KOLMO_ERR_DSTSIZE; goto done; }
        memset(f, 0, HDR + IDX + 4); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = (uint8_t)p->mode;
        f[11] = decl;
        put64(f + 12, n); put32(f + 20, 1); put32(f + 24, (uint32_t)n);
        uint8_t *e = f + HDR; put32(e, (uint32_t)n); put32(e + 4, (uint32_t)(4 + z)); put32(e + 8, sum); e[12] = C_SQL;
        f[HDR + IDX] = T_NONE;
        uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, IDX); put32(f + 28, hc);
        if (output_fd >= 0) {
            int w = write_block(output_fd, hb, sizeof hb, 0); if (!w) w = write_block(output_fd, in, (size_t)z, (off_t)sizeof hb);
            ret = w ? w : (int64_t)tot;
        } else { memcpy(f + HDR + IDX + 4, in, (size_t)z); ret = (int64_t)tot; }
        goto done;
    }
normal:                                                           /* the normal path's frame */
    if (output_fd >= 0) { int w = write_block(output_fd, alt, (size_t)r, 0); ret = w ? w : r; }
    else if ((size_t)r <= cap) { memcpy(dst, alt, (size_t)r); ret = r; }
    else ret = KOLMO_ERR_DSTSIZE;
done:
    sq_layout_free(t, tn); free(in); free(alt);
    if (m != MAP_FAILED) munmap(m, n);
    return ret;
}
/* Format 2, fonts (codec 54, route R19): a whole TrueType file or TrueType collection becomes one block whose payload
 * is the transforms/font.c layout coded as one or more Kolmo frames, one after the other (kfont_cuts: each large
 * stream its own frame, so each gets its own plan and coder). Ultra with KOLMO_T_REBUILD only (the `e` switch: -Ue,
 * --rebuild, KOLMO_REBUILD=1; owner, 2026-12-10): the route codes the font twice and keeps the smaller, which the
 * acceptance rules leave to the `e` tier (ACCEPTANCE.md 3b, 3c), and no cheap probe can stand in for the normal
 * coding (benchmark/fonts/RESULTS.md, R19c). -9e and below give the plain level's bytes on fonts. At the other levels the route's encode time and memory
 * were not paid back (formats/verdicts section 7), and OpenType/CFF gained under 0.6%. Without the bit, and for those
 * files, the input takes the normal path untouched (font_route_on, kfont_route_sniff: no read, map or allocation). The file is also coded the
 * normal way and the smaller frame is written, so the route never makes a font larger. Both codings are pure
 * functions of the input and the parameters (never of the thread count).
 * Memory: the layout parts are coded first, then the file the normal way (font_compress_frame says why); the
 * calling thread's retained contexts are dropped between the codings, and the frame is assembled in place in the
 * parts' buffer.
 * Returns the frame length written, or 0 when the route does not apply (the caller then codes the file normally). */
#ifndef KOLMO_FONT_MAX
#define KOLMO_FONT_MAX (64u << 20)
#endif
#if defined(__APPLE__)
#include <malloc/malloc.h>
static void font_release(void) { tls_drop(); malloc_zone_pressure_relief(NULL, 0); }
#elif defined(__GLIBC__)
#include <malloc.h>
static void font_release(void) { tls_drop(); malloc_trim(0); }
#else
static void font_release(void) { tls_drop(); }
#endif
static __thread int font_route_busy;   /* the codings inside the route: no route again */
static __thread int font_cm_only;      /* set around the parts only: the block job reads it (J.cm_only) */
static int font_route_on(const kolmo_params *q, size_t n) {
    return q->mode == KOLMO_ULTRA && !font_route_busy && n >= 64 && n <= KOLMO_FONT_MAX;
}
/* Memory (ACCEPTANCE.md 3c: within the level's cap and mem_limit). The two codings run one after the other, each
 * under the caller's parameters, so each is admitted by the governor as without the route, and the normal coding
 * inside is byte for byte the plain level's (same parameters, limit included). Beside a coding the route holds its
 * own buffers: both frames (2 bounds), the layout (at most 2n + 4096) and the input mapped while the transform reads
 * it. The route runs only when the limit holds the governor's estimate for one context-mixing coding of the largest
 * input either coding sees (the layout bound; memneed.c, with its trials and buffers) plus those buffers; under a
 * tighter limit the file takes the normal path, with the plain level's bytes and memory. */
static uint64_t font_route_need(const kolmo_params *q, size_t n) {
    const uint64_t L = 2 * (uint64_t)n + 4096, pc = kolmo_bound(n, q);
    return kmem_enc_block(C_CM, 2, L, L + L / 8) + 2 * pc + L + n;
}
static int font_route_fits(const kolmo_params *q, size_t n) {
    const uint64_t cap = kmem_limit_of(q->mem_limit);
    return cap == KMEM_UNLIMITED || font_route_need(q, n) <= cap;
}
/* The first bytes of a file say whether the route takes it (kfont_route_sniff): the header, and for a collection the
 * first font's version, read with pread (nothing is mapped for a file the route does not take). */
static int font_sniff_fd(int fd, size_t n) {
    uint8_t m[16]; size_t k = n < 16 ? n : 16;
    if (pread(fd, m, k, 0) != (ssize_t)k || !kfont_route_sniff(m, k)) return 0;
    if (k < 16 || kfn_be32(m) != KFN_TAG('t', 't', 'c', 'f')) return 1;
    uint32_t o = kfn_be32(m + 12); uint8_t v[4];
    if ((uint64_t)o + 4 > n || pread(fd, v, 4, (off_t)o) != 4) return 0;
    return kfn_be32(v) == 0x00010000u || kfn_be32(v) == KFN_TAG('t', 'r', 'u', 'e');
}
/* The layout parts: each part of t coded as its own frame into *inp (allocated here, with room for the outer header in
 * front). Stops once the frame would not be smaller than lim. Returns the parts' length, or -1. */
static int64_t font_parts(const uint8_t *t, size_t tn, size_t n, const kolmo_params *q, size_t lim, uint8_t **inp, uint64_t *memp) {
    int64_t z = -1; *inp = NULL;
    size_t cut[KFN_NS + 1], H = HDR + IDX + 4; int np = kfont_cuts(t, tn, cut);
    /* The parts skip the analysis planner: on concatenated font streams it misfires (draft PR #126; dev sample of 30
     * files at -U 5,857,948 -> 5,764,624 bytes, one PDF font 62,960 -> 44,043). */
    kolmo_params q0 = *q; q0.transforms = 0;
    /* Under an explicit cap the font frame's declaration (font_compress_frame: the parts' largest figure, the layout
     * and twice the output, rounded up to a step) must be at most the cap, as every frame's is (#139): the parts are
     * sized against what this frame's own buffers leave of the cap read as a step (kmem_cap_step). When that is under
     * the mode's floor the route stops here and the normal frame is written. */
    const uint64_t own = 2 * (uint64_t)n + tn, xc = q->mem_limit && q->mem_limit != KOLMO_MEM_MAX ? kmem_cap_step(q->mem_limit) : 0;
    if (xc) {
        if (xc <= own || xc - own < kmem_floor(q->mode)) return -1;
        q0.mem_limit = xc - own;
    }
    size_t ic = H; for (int k = 0; k < np; k++) ic += kolmo_bound(cut[k] - (k ? cut[k - 1] : 0), &q0);
    uint8_t *in = np ? malloc(ic) : NULL;
    if (!in) return -1;
    z = 0;
    for (int k = 0; k < np; k++) {
        size_t a = k ? cut[k - 1] : 0;
        int64_t y = compress_impl(t + a, -1, cut[k] - a, in + H + z, -1, ic - H - (size_t)z, &q0);
        if (y <= 0 || H + (size_t)(z + y) >= lim) { z = -1; break; }   /* failed, or no longer smaller */
        if (kmem_declared(in[H + z + 11]) > *memp) *memp = kmem_declared(in[H + z + 11]);
        z += y;
    }
    if (z > 0 && xc && kmem_declared(kmem_code(*memp + own)) > xc) z = -1;   /* never declare above the cap */
    if (z <= 0) { free(in); return -1; }
    *inp = in; return z;
}
/* The layout of the file (kfont_fwd) and the file's checksum, with the file mapped only while they read it. */
static uint8_t *font_layout(const uint8_t *s, int input_fd, size_t n, size_t *tn, uint32_t *sum) {
    void *fm = MAP_FAILED; const uint8_t *fs = s;
    if (!fs) { fm = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0); fs = fm == MAP_FAILED ? NULL : fm; }
    uint8_t *t = fs && kfont_route_sniff(fs, n) ? kfont_fwd(fs, n, tn) : NULL;
    if (t) *sum = blk_sum(fs, n);
    if (fm != MAP_FAILED) munmap(fm, n);                  /* not needed again: the normal coding reads s or the descriptor */
    return t;
}
/* The layout parts, coded with context mixing alone (J.cm_only: no block-sorting trial, and LZMA2 only on the parts
 * context mixing leaves above 30%, the only parts where a trial won; their buffers stayed resident). map: the
 * context-mixing tables as mapped pages (kmem_tls_cmmap), on this thread and the call's threads only. */
static int64_t font_parts_coded(const uint8_t *t, size_t tn, size_t n, const kolmo_params *q, size_t lim, uint8_t **in, uint64_t *mem, int map) {
    const int cmm0 = kmem_tls_cmmap; if (map) kmem_tls_cmmap = 1; font_cm_only = 1;
    int64_t z = font_parts(t, tn, n, q, lim, in, mem);
    kmem_tls_cmmap = cmm0; font_cm_only = 0;
    return z;
}
/* s: the file (buffer API), or NULL with input_fd. On macOS memory a coding frees stays resident and adds to the next
 * coding's peak, so the order of the two codings is set by memory (benchmark/fonts/RESULTS.md, R19c):
 *  - under 512 KiB, the parts first, their context-mixing tables mapped (munmap returns them), so they leave little
 *    behind; then the normal coding, as without the route. The other order kept 1.08-1.12x main's peak (the normal
 *    coding's freed trial buffers sat under the parts' tables).
 *  - from 512 KiB, the normal coding first with its tables mapped, then the parts on the allocator (they reuse the
 *    pages it holds, and stop once they could no longer be smaller). Parts first cost up to 1.11x here (Iowan: the
 *    parts' LZMA2 and layout buffers sat under the normal coding).
 * The normal coding makes the same calls and bytes as without the route. The smaller frame is kept: never larger than
 * the normal coding. */
static int64_t font_compress_frame(const uint8_t *s, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *q) {
    if (!font_route_on(q, n) || !font_route_fits(q, n)
        || (s ? !kfont_route_sniff(s, n) : input_fd < 0 || !font_sniff_fd(input_fd, n))) return 0;
    int64_t ret = 0, z = -1, zp; size_t tot = 0, tn = 0, pc = kolmo_bound(n, q); uint64_t mem = 0; uint32_t sum = 0;
    uint8_t *in = NULL, *plain = NULL, *f, *t;
    const uint8_t *src = s ? s : (const uint8_t *)""; const int fd = s ? -1 : input_fd;
    font_route_busy = 1;
    if (n < (512u << 10)) {
        if ((t = font_layout(s, input_fd, n, &tn, &sum))) {
            z = font_parts_coded(t, tn, n, q, pc, &in, &mem, 1);   /* no frame is larger than the bound */
            free(t); font_release();
        }
        plain = malloc(pc);
        zp = plain ? compress_impl(src, fd, n, plain, -1, pc, q) : KOLMO_ERR_ALLOC;   /* the normal frame */
    } else {
        const int cmm0 = kmem_tls_cmmap; kmem_tls_cmmap = 1;
        plain = malloc(pc);
        zp = plain ? compress_impl(src, fd, n, plain, -1, pc, q) : KOLMO_ERR_ALLOC;   /* the normal frame */
        kmem_tls_cmmap = cmm0;
        if (zp > 0) {
            font_release();
            if ((t = font_layout(s, input_fd, n, &tn, &sum))) { z = font_parts_coded(t, tn, n, q, (size_t)zp, &in, &mem, 0); free(t); }
        }
    }
    font_route_busy = 0;
    if (zp <= 0) { ret = zp < 0 ? zp : KOLMO_ERR_ALLOC; goto out; }
    if (z > 0 && (tot = HDR + IDX + 4 + (size_t)z) < (size_t)zp) {
        f = in;
        memset(f, 0, HDR + IDX + 4); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = (uint8_t)q->mode;
        f[11] = kmem_code(mem + 2 * (uint64_t)n + tn);         /* the nested frames' largest figure, the layout and the output */
        put64(f + 12, n); put32(f + 20, 1); put32(f + 24, (uint32_t)n);
        uint8_t *e = f + HDR; put32(e, (uint32_t)n); put32(e + 4, (uint32_t)(4 + z)); put32(e + 8, sum); e[12] = C_FONT;
        f[HDR + IDX] = T_NONE;
        uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, IDX); put32(f + 28, hc);
    } else { f = plain; tot = (size_t)zp; }               /* the normal frame is smaller (or as small) */
    if (output_fd >= 0) { int r = write_block(output_fd, f, tot, 0); ret = r ? r : (int64_t)tot; }
    else if (tot > cap) ret = KOLMO_ERR_DSTSIZE;
    else { memcpy(dst, f, tot); ret = (int64_t)tot; }
out:
    free(in); free(plain);
    return ret;
}
#ifndef KOLMO_SRB_MODES
#define KOLMO_SRB_MODES 0x30   /* modes in which the stream-rebuild route (codec 58) runs when KOLMO_T_REBUILD is set:
                                * max (levels 8-9) and ultra */
#endif
#ifndef KOLMO_SRB_MAX
#define KOLMO_SRB_MAX ((size_t)1 << 30)   /* largest input the route considers */
#endif
#ifndef KOLMO_SRB_KINDS
#define KOLMO_SRB_KINDS 0x0Eu   /* bzip2, GIF and TIFF LZW (algo/srb.h); PackBits and PSD RLE gain 0-2% for their cost */
#endif
/* A bzip2 stream whose first block bzip2 codes to more than this share of its length (thousandths; kbz2_probe, a few ms)
 * is left as it is, before any analysis. Levels 8-9: on the R17 dev split the streams of 0.65-0.82 (a tar of mixed
 * files) gained nothing; on the holdout split this skips the one tar.bz2 that gained nothing and gives up 8% of the
 * level-9 bzip2 gain (photographs, float arrays). Ultra: streams over 0.80 gain 1-6%. */
#define KOLMO_SRB_BZ2_PM_MAX 650u
#define KOLMO_SRB_BZ2_PM_ULTRA 800u
/* Levels 8-9, a stream that does not start the file (a tar or zip member, the second stream of several): the image
 * members of 62-65% are coded worse in the layout than by bzip2. On the R17 dev split's five container files 60% is the
 * best of 65, 60, 55 and 50%: level 9 is 0.45% smaller in total, and the two files that gained nothing are left at
 * the probe instead of being coded twice. On the eight holdout container files level 9 is then 3.98% smaller than
 * without the route, against 3.77% at 65%. */
#ifndef KOLMO_SRB_BZ2_PM_EMB
#define KOLMO_SRB_BZ2_PM_EMB 600u
#endif
/* The route's memory (docs/MEMORY-MODEL.md). Its own buffers (the decoded streams and the layout while it is built:
 * about twice the layout, and 16 MiB of bzip2 analysis) and the nested frame stay within the floor of the mode, the
 * least the mode is documented to need, and the rest of the file is the normal frame's. Levels 8-9: within ratio's
 * floor (1 GiB), which is also the nested frame's explicit cap (the governor then keeps its jobs within it at any
 * thread count); the layout is limited to the largest size whose buffers and the nested frame's one-block encode
 * estimate (kmem_enc_block) fit, about 35 MiB. Ultra: the nested frame runs under ultra's floor, KOLMO_SRB_ULTRA_MEM
 * (the decoded content of a small file can be large and ultra's tables grow with it: a 200 KB LZW TIFF holds 2.3 MB of
 * pixels, 1.2 GB of tables unbounded, 160 MB under this cap, 18 bytes larger), and the buffers get KOLMO_SRB_BUF_MEM
 * beside it (a layout of 24 MiB at most). A lower explicit cap of the caller's lowers these. Streams past the limit
 * stay as they are. Format decisions: from the input, the mode, the level and an explicit cap only. */
#define KOLMO_SRB_ULTRA_MEM ((uint64_t)256 << 20)
#define KOLMO_SRB_BUF_MEM ((uint64_t)64 << 20)
static uint64_t srb_buf_need(uint64_t L) { return 2 * L + ((uint64_t)16 << 20); }
/* one block's encode estimate of a nested frame of L bytes with the parameters p */
static uint64_t srb_enc_need(const kolmo_params *p, uint64_t L) {
    int codec, level; mode_codec(p, &codec, &level);
    uint64_t B = p->block ? p->block : kolmo_default_block(p, (size_t)L);
    if (L < B) B = L;
    return kmem_enc_block(codec, level, B, B + B / 8);
}
/* Under an explicit cap, the normal frame's encode estimate for the n input bytes: one block's, what the governor
 * reserves for it (core/blocks.c); with several blocks the governor may run them at once up to the cap, so the cap.
 * The route's phases run one after another, but an allocator that keeps freed blocks (macOS) can hold one phase's
 * memory while the next runs; so under an explicit cap the route's own budget is what the cap leaves beside this
 * estimate, and when nothing is left it declines. A format decision: input size, mode, level and the cap only. */
static uint64_t srb_plain_need(const kolmo_params *q, size_t n, uint64_t xcap) {
    int codec, level; mode_codec(q, &codec, &level);
    uint32_t B = q->block ? q->block : kolmo_default_block(q, n);
    if (B < 4096) B = 4096;
    if (!q->block) B = kmem_block_for_cap(q->mode, codec, level, B, xcap);
    if (n > B) return xcap;
    return kmem_enc_block(codec, level, n, slot_size((uint32_t)n, codec));
}
/* the largest layout L whose buffers (and, with p, the nested frame's estimate) fit mem; 0 when none */
static uint64_t srb_layout_for(const kolmo_params *p, uint64_t mem) {
    uint64_t lo = 0, hi = (uint64_t)KOLMO_SRB_MAX * SRB_LAYOUT_FACTOR + SRB_LAYOUT_SLACK;
    while (lo < hi) {
        uint64_t m = lo + (hi - lo + 1) / 2;
        if (srb_buf_need(m) + (p ? srb_enc_need(p, m) : 0) <= mem) lo = m; else hi = m - 1;
    }
    return lo;
}
static __thread int srb_active;   /* the route runs once per call: never inside its own nested or reference frames */
/* The route's phases (the normal frame, then the level-9 nested frame at ultra, then the nested frame) run one after
 * another; the allocator keeps what a phase freed (glibc its heap top, macOS its large blocks), and the next phase's
 * peak can land on top of it. Between phases the free memory is handed back where the allocator allows it: glibc's
 * malloc_trim does; on macOS 27 malloc_zone_pressure_relief returns nothing and the large-block cache keeps the freed
 * tables (only MallocLargeCache=0 in the environment releases them). The normal frame runs first because its tables
 * are the larger ones (sized to the caller's cap): the nested frames' tables, under their smaller caps, then reuse its
 * freed blocks instead of adding to them (grp3 multistream, -Ue -T4: 726 -> 565 MiB; -M512M: 557 -> 509 MiB; same
 * bytes). Speed and memory only. */
#if defined(__APPLE__)
static void srb_release(void) { malloc_zone_pressure_relief(NULL, 0); }
#elif defined(__GLIBC__)
static void srb_release(void) { malloc_trim(0); }
#else
static void srb_release(void) {}
#endif
/* Stream rebuilds (codec 58): bzip2 streams, GIF and TIFF LZW, TIFF PackBits and PSD RLE (algo/srb.c) become their
 * decoded content and a recipe that re-encodes them exactly; the SRB1 layout is coded as a nested Kolmo frame with
 * the caller's parameters, and the whole file becomes one block whose payload is that frame (FORMAT.md 7.7). The
 * normal frame of the same input is made too, and the smaller of the two is written (keep-smaller per file). Returns
 * the length written to dst (or output_fd), or 0 when the route does not apply (the caller then codes the input). */
static int64_t srb_compress_frame(const uint8_t *s, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *q) {
    if (srb_active || n < 64 || n > KOLMO_SRB_MAX || !((KOLMO_SRB_MODES >> q->mode) & 1)) return 0;
    uint8_t *t = NULL; size_t tn = 0; srb_stats st;
    const int ultra = q->mode == KOLMO_ULTRA;
    /* an explicit cap as the format decisions read it: rounded down to a step (kmem_cap_step, as compress_impl) */
    const uint64_t xlimit = q->mem_limit && q->mem_limit != KOLMO_MEM_MAX ? q->mem_limit : 0, floor9 = kmem_floor(KOLMO_MAX);
    if (xlimit && xlimit < kmem_floor(q->mode)) return 0;   /* the normal path refuses the call */
    const uint64_t xcap = kmem_cap_step(xlimit);
    /* the nested frame's parameters and the route's memory: the layout limit follows from them */
    kolmo_params qn = *q, q9 = *q; uint64_t mem;
    q9.mode = KOLMO_MAX; q9.level = 0; q9.mem_limit = floor9;   /* the level-9 nested frame (at ultra: the comparison) */
    /* under an explicit cap: what it leaves beside the normal frame's estimate (srb_plain_need) */
    const uint64_t plain = xcap ? srb_plain_need(q, n, xcap) : 0, room = xcap > plain ? xcap - plain : 0;
    if (xcap && !room) return 0;
    if (ultra) {
        qn.mem_limit = KOLMO_SRB_ULTRA_MEM;   /* the nested frame's tables, beside the buffers */
        if (xcap && room <= KOLMO_SRB_ULTRA_MEM) return 0;
        mem = xcap && room - KOLMO_SRB_ULTRA_MEM < KOLMO_SRB_BUF_MEM ? room - KOLMO_SRB_ULTRA_MEM : KOLMO_SRB_BUF_MEM;
    } else {
        qn.mem_limit = floor9;
        mem = xcap && room < floor9 ? room : floor9;   /* the buffers and the nested frame's estimate */
    }
    /* the streams must hold an eighth of the file (and 1 KiB) in compressed bytes, else no layout is built */
    srb_opts so = {KOLMO_SRB_KINDS, srb_layout_for(ultra ? NULL : &qn, mem), ultra ? KOLMO_SRB_BZ2_PM_ULTRA : KOLMO_SRB_BZ2_PM_MAX,
                   ultra ? 0 : KOLMO_SRB_BZ2_PM_EMB, ((uint64_t)n + 7) / 8 > 1024 ? ((uint64_t)n + 7) / 8 : 1024};
    if (!so.max_layout || srb_forward(s, n, &so, &t, &tn, &st)) { free(t); return 0; }
    uint64_t rl = 0; if (srb_recipe_len(t, tn, &rl)) { free(t); return 0; }   /* the parameters' share of the declaration */
    srb_release();
    srb_active = 1;
    /* the normal frame first: the nested frames' tables then reuse the blocks it freed (on macOS, whose allocator keeps
     * them, the phases' peaks would otherwise add up). It is coded into a buffer of its own, of the bound's size, so
     * that a caller's buffer that holds the routed frame but not the normal one still gets the routed frame. Levels 8-9
     * (reached only with the `e` switch): the normal frame is the segment merge's (merge_compress), the frame the file
     * gets when no route takes it, so the route never writes more than that */
    size_t ic = kolmo_bound(tn, &qn), bc = kolmo_bound(n, q), tot = 0;
    uint8_t *ref = malloc(bc);
    int64_t b = !ref ? KOLMO_ERR_ALLOC : q->mode == KOLMO_MAX ? merge_compress(s, -1, n, ref, -1, bc, q)
                                                              : compress_impl(s, -1, n, ref, -1, bc, q);
    if (b <= 0) { srb_active = 0; free(t); free(ref); return b < 0 ? b : 0; }
    { uint8_t *sh = realloc(ref, (size_t)b); if (sh) ref = sh; }
    srb_release();
    /* the nested frame; at ultra first the level-9 one, when its estimate fits beside the buffers (on one thread, so
     * that the estimate holds), kept when smaller: ultra is then never larger than level 9 here */
    uint8_t *in = malloc(ic);
    int64_t z = -1, z9 = -1; uint8_t *in9 = NULL;
    if (ultra && in && srb_buf_need(tn) + srb_enc_need(&q9, tn) <= KOLMO_SRB_ULTRA_MEM + mem) {
        q9.threads = 1;
        size_t ic9 = kolmo_bound(tn, &q9); in9 = malloc(ic9);
        z9 = in9 ? compress_impl(t, -1, tn, in9, -1, ic9, &q9) : -1;
        if (z9 <= 0) { free(in9); in9 = NULL; }
        else { uint8_t *sh = realloc(in9, (size_t)z9); if (sh) in9 = sh; }
        srb_release();
    }
    if (in) z = compress_impl(t, -1, tn, in, -1, ic, &qn);
    if (in9 && (z <= 0 || z9 < z)) { free(in); in = in9; z = z9; }
    else { free(in9); if (in && z > 0) { uint8_t *sh = realloc(in, (size_t)z); if (sh) in = sh; } }
    free(t);
    srb_release();
    srb_active = 0;
    /* the frame's declaration (byte 11, rounded up to a step): under an explicit cap it must not pass the cap, so that
     * the frame decodes under the limit it was written under; otherwise the normal frame is the output */
    const uint8_t memd = z > 0 ? kmem_code(kmem_declared(in[11]) + srb_dec_need(n, tn, rl)) : 0;
    if (z > 0) tot = HDR + IDX + 4 + (size_t)z;
    if (z <= 0 || tot >= (size_t)b || tot > cap || (xcap && kmem_declared(memd) > xcap)) {   /* the normal frame is the output */
        free(in);
        if (output_fd >= 0) { int r = write_block(output_fd, ref, (size_t)b, 0); free(ref); return r ? r : b; }
        if ((size_t)b > cap) { free(ref); return KOLMO_ERR_DSTSIZE; }
        memcpy(dst, ref, (size_t)b); free(ref);
        return b;
    }
    free(ref);
    uint8_t *f = output_fd >= 0 ? malloc(tot) : dst;
    if (!f) { free(in); return KOLMO_ERR_ALLOC; }
    memset(f, 0, HDR + IDX + 4); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = (uint8_t)q->mode;
    f[11] = memd;   /* nested frame, layout, output, rebuild (algo/srb.h) */
    put64(f + 12, n); put32(f + 20, 1); put32(f + 24, (uint32_t)n);
    uint8_t *e = f + HDR; put32(e, (uint32_t)n); put32(e + 4, (uint32_t)(4 + z)); put32(e + 8, blk_sum(s, n)); e[12] = C_SRB;
    f[HDR + IDX] = T_NONE; memcpy(f + HDR + IDX + 4, in, (size_t)z); free(in);
    uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, IDX); put32(f + 28, hc);
    if (output_fd >= 0) { int r = write_block(output_fd, f, tot, 0); free(f); return r ? r : (int64_t)tot; }
    return (int64_t)tot;
}
#ifndef KOLMO_KCOL_MODES
#define KOLMO_KCOL_MODES 0x20   /* modes (bit = kolmo_mode) in which a Parquet or Arrow file takes the columnar route (codec 57) when KOLMO_T_REBUILD is set: ultra (-Ue) */
#endif
#if defined(__APPLE__)
#include <malloc/malloc.h>
#elif defined(__GLIBC__)
#include <malloc.h>
#endif
static _Thread_local int kc_off;   /* set while the route runs: the frames it codes inside (the layout's, and the normal path's for the comparison) never take it again */
/* between the route's passes: the codec contexts and the allocator's free memory go back to the system where it allows (glibc: all of it; macOS keeps freed large blocks in its cache, so there the passes still add up in part) */
static void kc_relief(void) {
    kolmo_release_buffers();                                    /* each pass's codec contexts (core/pool.c), on every thread */
#if defined(__APPLE__)
    malloc_zone_pressure_relief(NULL, 0);
#elif defined(__GLIBC__)
    malloc_trim(0);
#endif
}
/* The layout coded with q, cut at its streams (cut 0, plan/meta.c) or by content (cut 1); kept in *best when it is
 * smaller than the best so far and than the file (n). Under an explicit cap (xcap: the cap rounded down to a step,
 * kmem_cap_step) a frame is kept only when the figure the route's frame would declare with it (its own figure plus
 * `own`, rounded up as the header rounds it) is within the cap: a frame written under -M decodes under the same -M.
 * A coding that fails (no memory, an encoder error) leaves no candidate: the route then writes the normal frame. */
#ifdef KOLMO_TESTING
static _Thread_local int kc_test_fail;   /* forced failures (tests/kolmoresource.c): 1 the transform, 2 every coding of the layout, 3 its second coding only, 4 the normal path's frame */
static _Thread_local int kc_test_codings;
#else
#define kc_test_fail 0
#endif
/* Returns non-zero when the coding failed for a reason the input and the parameters do not decide (no memory, an
 * encoder error): the route is then given up, whatever the other codings gave, so that its frame is never the
 * result of an incomplete comparison. A coding refused under the cap (KOLMO_ERR_MEMORY: what the route's buffers
 * leave is under the mode's floor) is not a failure: it is skipped, the same way on every run. */
static int kc_code_layout(const uint8_t *t, size_t tn, const kolmo_params *q, int cut, size_t n, uint64_t own, uint64_t xcap, uint8_t **best, int64_t *bz) {
    size_t ic = kolmo_bound(tn, q); uint8_t *o = malloc(ic); if (!o) return 1;
    mt_kcol_on = !cut; int64_t z = compress_impl(t, -1, tn, o, -1, ic, q); mt_kcol_on = 0;
#ifdef KOLMO_TESTING
    if (kc_test_fail == 2 || (kc_test_fail == 3 && kc_test_codings++ == 1)) z = KOLMO_ERR_ALLOC;
#endif
    if (z < 0 && z != KOLMO_ERR_MEMORY) { free(o); kc_relief(); return 1; }
    int keep = z > 0 && HDR + IDX + 4 + (uint64_t)z < n && (*bz <= 0 || z < *bz);
    if (keep && xcap && kmem_declared(kmem_code(kmem_declared(o[11]) + own)) > xcap) keep = 0;
    if (keep) { uint8_t *sh = realloc(o, (size_t)z); free(*best); *best = sh ? sh : o; *bz = z; } else free(o);
    kc_relief();
    return 0;
}
/* Format 2, columnar (codec 57), a rebuild route (KOLMO_T_REBUILD, the `e` suffix; docs/ACCEPTANCE.md section 3c): a
 * whole Parquet or Arrow IPC file becomes one block whose payload is a Kolmo frame of the column layout
 * (codecs/kcol.c). Only a file kc_probe accepts from its footer is read further, so a file the route declines costs
 * two short reads. The layout is coded with the caller's parameters, cut at its streams and by content, and at ultra
 * also with levels 5 and 9's; the smallest is kept only when it is smaller than the frame the normal path writes for
 * the same input, coded last, once the route's buffers are freed: the output is never larger than without the bit.
 * That frame is coded with the caller's own parameters (every flag it set, KOLMO_T_COLUMNS included), and when it
 * cannot be coded its error is returned: the route's frame is written only after a comparison that succeeded.
 *
 * Memory (docs/MEMORY-MODEL.md). The frame declares the nested frame's figure, the layout, twice the file and the
 * scratch of its largest Snappy page: what the decoder holds (core/decode.c). Under an explicit cap (-M) the route
 * stays within it or is not taken: the transform's streams are limited so that its buffers fit (2 n + 3 lim), the
 * layout's frames are coded under what the route's own buffers leave of the cap, and a frame whose declaration would
 * pass the cap is dropped. While the normal path's frame is coded (under the caller's cap, as without the bit) the
 * route holds only its candidate frame, which is smaller than the file. Without a cap nothing here reads the
 * machine's memory: the bytes follow from the input, the parameters and the cap alone.
 * Returns the frame length written to dst (or output_fd), or 0 when the route does not apply (the caller then codes
 * the input). */
static int64_t kc_compress_frame(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p) {
    const uint64_t xlimit = p->mem_limit && p->mem_limit != KOLMO_MEM_MAX ? p->mem_limit : 0, xcap = kmem_cap_step(xlimit);
    uint64_t lim = 0;
    if (xlimit) {                                               /* a cap under the mode's floor: the normal path refuses the call */
        if (xlimit < kmem_floor(p->mode) || xcap <= 2 * (uint64_t)n || !(lim = (xcap - 2 * (uint64_t)n) / 3)) return 0;
    }
    const uint8_t *s = src; void *cm = MAP_FAILED;
    if (input_fd >= 0) {                                        /* the file is mapped only when it starts and ends like one */
        uint8_t a[6], b[6];
        if (pread(input_fd, a, 6, 0) != 6 || pread(input_fd, b, 6, (off_t)n - 6) != 6 || !kc_magic(a, b)) return 0;
        cm = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0); if (cm == MAP_FAILED) return 0;
        s = cm;
    } else if (!s || !kc_magic(s, s + n - 6)) return 0;
    uint8_t *t = NULL; size_t tn = 0; uint32_t sum = 0; uint64_t scratch = 0;
    if (kc_test_fail != 1 && kc_probe(s, n) && (t = kc_transform(s, n, &tn, NULL, lim, &scratch))) sum = blk_sum(s, n);   /* the footer decides first */
    if (cm != MAP_FAILED) munmap(cm, n);                        /* the layout holds everything the route needs */
    if (!t) return 0;
    kc_relief();
    /* the route's own buffers: beside the nested frame's working set the decoder holds the layout, the file twice
     * over (the output and, until the layout is decoded, the payload) and a page's scratch; the encoder holds the
     * layout, one coding's output buffer and the best frame so far (smaller than the file) */
    kolmo_params q[3]; int nq = 0; q[nq] = *p; q[nq++].transforms &= ~KOLMO_T_REBUILD;   /* no rebuild route inside the layout */
    const uint64_t own = 2 * (uint64_t)n + tn + scratch, enc = (uint64_t)tn + kolmo_bound(tn, &q[0]) + n;
    if (xcap) {
        const uint64_t o = own > enc ? own : enc;
        if (o >= xcap) { kc_free_layout(t, tn); return 0; }
        q[0].mem_limit = xcap - o;                                /* under the nested mode's floor: that coding refuses, and is skipped */
    }
    static const int lower[2] = {5, 9}; int nl = p->mode == KOLMO_ULTRA ? 2 : p->mode == KOLMO_MAX ? 1 : 0;
    for (int k = 0; k < nl; k++) {
        kolmo_params r = q[0]; if (kolmo_params_for_level(lower[k], &r)) continue;
        r.transforms |= p->transforms & (KOLMO_T_NATIVE_LEAF | KOLMO_T_TYPED_HUF | KOLMO_T_COLUMNS); q[nq++] = r;
    }
    uint8_t *in = NULL, *nf, *f; int64_t z = -1; size_t tot; int failed = 0;
    kc_off = 1;
    for (int k = 0; k < nq && !failed; k++) for (int cut = 0; cut < 2 && !failed; cut++) failed = kc_code_layout(t, tn, &q[k], cut, n, own, xcap, &in, &z);
    kc_off = 0;
    kc_free_layout(t, tn); kc_relief();
    if (failed || z <= 0) { free(in); return 0; }             /* a failed coding: the caller codes the input as without the bit */
    tot = HDR + IDX + 4 + (size_t)z;
    /* The normal path's frame for the same input and parameters. It is coded into the caller's buffer only when
     * that has room for any frame of this input (kolmo_bound); otherwise into a buffer of its own, so that a
     * caller's buffer the route's frame fits is enough even when the larger normal frame would not fit it: the
     * comparison never fails for lack of room in dst. */
    const size_t nb = kolmo_bound(n, p); const int ownbuf = output_fd >= 0 || cap < nb;
    size_t nc = ownbuf ? nb : cap; nf = ownbuf ? malloc(nc) : dst;
    int64_t zn = KOLMO_ERR_ALLOC;
    if (nf && kc_test_fail != 4) { kc_off = 1; zn = compress_impl(src, input_fd, n, nf, -1, nc, p); kc_off = 0; }
    if (zn < 0 || (size_t)zn <= tot || tot > cap) {             /* the normal frame wins (or the route's is too large) */
        free(in);
        if (zn < 0) { if (nf != dst) free(nf); return zn; }
        if (output_fd >= 0) { int r = write_block(output_fd, nf, (size_t)zn, 0); free(nf); return r ? r : zn; }
        if (nf != dst) {                                        /* the normal frame, as without the bit: it fits dst or the call fails */
            if ((size_t)zn > cap) { free(nf); return KOLMO_ERR_DSTSIZE; }
            memcpy(dst, nf, (size_t)zn); free(nf);
        }
        return zn;
    }
    if (nf != dst) free(nf);
    f = output_fd >= 0 ? malloc(tot) : dst;
    if (!f) { free(in); return KOLMO_ERR_ALLOC; }
    memset(f, 0, HDR + IDX + 4); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = (uint8_t)p->mode;
    f[11] = kmem_code(kmem_declared(in[11]) + own);            /* the nested frame's figure and the route's own buffers */
    put64(f + 12, n); put32(f + 20, 1); put32(f + 24, (uint32_t)n);
    uint8_t *e = f + HDR; put32(e, (uint32_t)n); put32(e + 4, (uint32_t)(4 + z)); put32(e + 8, sum); e[12] = C_KCOL;
    f[HDR + IDX] = T_NONE; memcpy(f + HDR + IDX + 4, in, (size_t)z); free(in);
    uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, IDX); put32(f + 28, hc);
    if (output_fd >= 0) { int r = write_block(output_fd, f, tot, 0); free(f); return r ? r : (int64_t)tot; }
    return (int64_t)tot;
}
/* The PDF route's switch is KOLMO_T_REBUILD (kolmo.h), the opt-in bit of kolmo_params.transforms that every rebuild
 * route shares: the `e` level suffix (-Ue; docs/ACCEPTANCE.md 3c). Without it every level writes the frame it wrote
 * before the route existed; with it the route runs at ultra, and what it writes is never larger than ultra's own
 * frame (the comparison at the end of pdf_compress_frame). Why the route is not a level's own: two timing runs. pdf-frames put its decode at 0.02-0.07 of the ordinary frame's at level 5 and its encode
 * under every level's floor; pdf-frames2 (ultra only, bounded memory) still had 12 of 13 routed files under ultra's
 * rules (decode 0.14-0.72, encode 0.13-0.48, peak memory up to 2.8 times). */
#ifndef KOLMO_PDF_MODES
#define KOLMO_PDF_MODES 0x20   /* with KOLMO_T_REBUILD: modes (bit = kolmo_mode) in which a PDF takes the route: ultra */
#endif
#ifndef KOLMO_PDF_GATE
#define KOLMO_PDF_GATE 1024u   /* the smallest Flate stream that is rebuilt (chosen on the dev PDFs: benchmark/pdf/sweep.py) */
#endif
#ifndef KOLMO_PDF_MIN
#define KOLMO_PDF_MIN (64u << 10)   /* smaller PDFs keep the ordinary path: little to gain, and small-file losers lived here */
#endif
/* The route's decisions, each a function of the input and the parameters, none of them a second coding:
 * - the census (algo/pdfflate.h, one pass over the stream dictionaries): the stored bytes of Flate streams, LZW
 *   streams and DCT streams the JPEG gate accepts must be at least KOLMO_PDF_KIND_SHARE/256 of the file and at least
 *   the bytes of the DCT streams the gate refuses (those the route would only carry);
 * - after the forward pass: the stored bytes of the streams it replaced must be at least KOLMO_PDF_DONE_SHARE/256 of
 *   the file. On the 36 corpus files every PDF past both tests came out 23% to 70% smaller than on the ordinary
 *   path, and those they stop gained 5% or less;
 * These keep the route's work away from PDFs it would not shrink. They do not decide what is written: every PDF frame
 * is compared with the ordinary frame before it is written (the `e` rule, docs/ACCEPTANCE.md 3c: never larger than
 * the level without the switch), see the end of pdf_compress_frame. */
#define KOLMO_PDF_KIND_SHARE 51    /* 0.20 */
#define KOLMO_PDF_DONE_SHARE 32    /* 0.125 */
/* The nested frame is coded in blocks of KOLMO_PDF_NESTED_BLOCK under this explicit memory limit (or the caller's
 * block size and limit, when given and lower): the layout of a small PDF can be many times its size, and ultra's
 * tables grow with their block (a 3.2 MB PDF with a 23 MB layout, one thread: 890 MB as one block, 395 MB in 8 MiB
 * blocks under the 256 MiB limit, 208 MB in 4 MiB blocks, 132 MB in 2 MiB blocks, for 2.7% more bytes than one block).
 * The limit shapes the frame and keeps every block's need under it. How many blocks are in work at once is the outer
 * call's governor's affair, on both sides (pdf_nested_memcap below; core/decode.c): 750 MB with ten threads here
 * without an explicit limit; under one, the limit less the route's own buffers. */
#define KOLMO_PDF_NESTED_MEM ((uint64_t)256 << 20)
#define KOLMO_PDF_NESTED_BLOCK (2u << 20)
#define TF_PDF 15              /* tflag of the single block of a PDF frame (plan type T_PDF) */
#define PDF_LAYOUT_MAX(raw) (16 * (uint64_t)(raw) + (2u << 20))   /* what a decoder accepts as the layout's length */
#define PDF_DEC_SCRATCH (2 * KMEM_MIB)                            /* the inverse's zlib state */
static uint32_t kolmo_pdf_gate;                  /* tests: another gate in bytes (0: KOLMO_PDF_GATE) */
static int kolmo_pdf_off;                        /* tests: 1 turns the PDF route off */
static int kolmo_pdf_force;                      /* tests: 1 routes every PDF the forward pass changes, whatever its size and kinds (small fixtures) */
static atomic_int kolmo_pdf_net_runs;            /* (atomic: routes may run on several threads at once) tests: how many times a PDF frame was compared with the ordinary frame */
static int kolmo_pdf_net_fail;                   /* tests: 1 = the comparison's buffer is not allocated, 2 = the ordinary coding of the comparison fails */
static unsigned kolmo_pdf_modes;                 /* tests: another mode mask (0: KOLMO_PDF_MODES), to exercise the frame at fast levels; it also stands for the switch */
static unsigned pdf_modes(void) {
    unsigned m = kolmo_pdf_modes ? kolmo_pdf_modes : KOLMO_PDF_MODES;
#ifdef KOLMO_PDF_TUNE
    { const char *e = getenv("KOLMO_PDF_MODES"); if (e) m = (unsigned)strtoul(e, NULL, 0); }   /* research build */
#endif
    return m;
}
static _Thread_local int pdf_depth;              /* inside a PDF frame's trials: the route does not nest */
/* Set for the one call that codes a PDF frame's nested frame: the governor's limit of the outer call. The route's
 * 256 MiB is an explicit cap, so it shapes the nested frame (its tables, and what its decode needs per block); used
 * as the governor's limit too it let one 2 MiB ultra block be coded at a time, whatever the thread count. The
 * governor's limit shapes no byte: with the outer call's, as many blocks are coded at once as its threads and its
 * memory allow. */
static _Thread_local uint64_t pdf_nested_memcap;
typedef struct { const kolmo_params *q; uint8_t *buf; size_t cap; } pdf_trial_ctx;
/* keep-smaller (algo/pdfflate.h): the bytes a stream's content codes to on its own with the frame's parameters, less
 * the frame's fixed parts. A function of the content and the parameters (frames do not depend on the thread count). */
static size_t pdf_trial(void *ctx, const uint8_t *u, size_t un) {
    pdf_trial_ctx *c = ctx; size_t need = kolmo_bound(un, c->q);
    if (need > c->cap) { free(c->buf); c->buf = malloc(need); c->cap = c->buf ? need : 0; if (!c->buf) return 0; }
    int64_t z = compress_impl(u, -1, un, c->buf, -1, c->cap, c->q);
    if (z < HDR) return 0;
    uint64_t fixed = HDR + (uint64_t)get32(c->buf + 20) * (IDX + 4);
    return (uint64_t)z > fixed ? (size_t)((uint64_t)z - fixed) : 1;
}
/* a PDF: "%PDF-" in the first 1024 bytes (readers accept leading bytes before the header) */
static int pdf_magic(const uint8_t *s, size_t n) {
    size_t lim = n < 1024 ? n : 1024;
    for (size_t i = 0; i + 5 <= lim; i++) {
        const uint8_t *h = memchr(s + i, '%', lim - 4 - i); if (!h) return 0;
        if (!memcmp(h, "%PDF-", 5)) return 1;
        i = (size_t)(h - s);
    }
    return 0;
}
/* PDF frames (plan type 12, tflag 15; FORMAT.md 7.8): a PDF whose Flate streams zlib can re-create becomes one block
 * whose payload is a Kolmo frame of the PDX1 layout (algo/pdfflate.h: each such stream replaced by its inflated
 * content, and a recipe), coded with the caller's parameters. The layout is made on this thread and is a function of
 * the input and the parameters, so the frame does not depend on the thread count. Behind KOLMO_T_REBUILD, and then at
 * ultra only (the caller checks the switch). Returns the frame
 * length written to dst (or output_fd), or 0 when the route does not apply (the caller then runs the ordinary path).
 * When the comparison at the end finds the ordinary frame smaller, that frame is what is written (and its length
 * returned). */
static int64_t pdf_compress_frame(const uint8_t *s, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *q) {
    const unsigned modes = pdf_modes(); int force = kolmo_pdf_force, net = 1;
#ifdef KOLMO_PDF_TUNE
    /* research build (build/kolmo-pdftune, benchmark/pdf): modes, gates and settings from the environment */
    { const char *e = getenv("KOLMO_PDF_FORCE"); if (e && !strcmp(e, "1")) force = 1;
      e = getenv("KOLMO_PDF_NOGUARD"); if (e) net = 0; }
#endif
    if (kolmo_pdf_off || pdf_depth || n < 1024 || n > UINT32_MAX || !q->transforms || !((modes >> q->mode) & 1) || !pdf_magic(s, n)) return 0;
    if (n < KOLMO_PDF_MIN && !force) return 0;
    kolmo_pdfd_opts o = {0}; pdf_trial_ctx tc = {q, NULL, 0}; kolmo_pdfd_stats st;
    o.min_comp = kolmo_pdf_gate ? kolmo_pdf_gate : KOLMO_PDF_GATE; o.ctx = &tc; (void)pdf_trial;
    /* Each borrowed coder stays behind its own lane's gate. DCTDecode streams go through the image codec where the
     * block coder uses it on a JPEG file: ultra, and only a stream whose headers define a restart interval
     * (pdf_codecs.jpeg_gate). LZWDecode streams are decoded where the stream-rebuild route runs: ratio and ultra. */
    o.kinds = PDFD_K_ALL & ~(q->mode >= KOLMO_ULTRA ? 0u : PDFD_K_JPEG) & ~(q->mode >= KOLMO_MAX ? 0u : PDFD_K_LZW); o.codecs = &pdf_codecs;
    /* an explicit memory cap bounds the layout too (a format decision: it reads the input size and the cap only) */
    const uint64_t xcap = q->mem_limit && q->mem_limit != KOLMO_MEM_MAX ? q->mem_limit : 0;
    if (xcap) { if (xcap / 8 < (uint64_t)n + 4096) return 0; o.max_layout = xcap / 8 < 8 * (uint64_t)n + (1u << 20) ? xcap / 8 : 0; }
#ifdef KOLMO_PDF_TUNE
    { const char *e = getenv("KOLMO_PDF_GATE"); if (e) { if (!strcmp(e, "off")) return 0; o.min_comp = (uint32_t)strtoul(e, NULL, 10); }
      e = getenv("KOLMO_PDF_TRIAL"); if (e) { if (strcmp(e, "0")) { o.trial = pdf_trial; o.trial_min = (size_t)strtoul(e, NULL, 10); } }   /* 0: none; 1: every stream; N: contents of N bytes and more */
      e = getenv("KOLMO_PDF_KINDS"); if (e) o.kinds &= (uint32_t)strtoul(e, NULL, 10);
      e = getenv("KOLMO_PDF_UNGATED");   /* 1: JPEG at ratio too and on every JPEG stream, LZW at every routed level (the lanes' gates off) */
      if (e && !strcmp(e, "1")) { static _Thread_local kolmo_pdfd_codecs ug; ug = pdf_codecs; ug.jpeg_gate = NULL; o.codecs = &ug;
          o.kinds = PDFD_K_ALL & ~(q->mode >= KOLMO_MAX ? 0u : PDFD_K_JPEG); e = getenv("KOLMO_PDF_KINDS"); if (e) o.kinds &= (uint32_t)strtoul(e, NULL, 10); } }
#endif
    /* the census: is this a PDF of the kinds the route pays on? (one pass over the dictionaries, nothing decoded) */
    kolmo_pdfd_kinds ck; kolmo_pdfd_census(s, n, o.min_comp, (o.kinds & PDFD_K_JPEG) ? o.codecs->jpeg_gate : NULL, &ck);
    if (!(o.kinds & PDFD_K_JPEG)) { ck.dct_other += ck.dct_gated; ck.dct_gated = 0; }
    const uint64_t able = ck.flate + ck.dct_gated + ck.lzw;
#ifdef KOLMO_PDF_TUNE
    if (getenv("KOLMO_PDF_STATS"))
        fprintf(stderr, "pdf census n=%zu streams=%u flate=%llu dct_gated=%llu dct_other=%llu lzw=%llu routed=%d\n", n, ck.streams, (unsigned long long)ck.flate,
                (unsigned long long)ck.dct_gated, (unsigned long long)ck.dct_other, (unsigned long long)ck.lzw, able * 256 >= (uint64_t)n * KOLMO_PDF_KIND_SHARE && able >= ck.dct_other);
#endif
    if (!force && (able * 256 < (uint64_t)n * KOLMO_PDF_KIND_SHARE || able < ck.dct_other)) return 0;
    uint8_t *t = NULL; size_t tn = 0;
    pdf_depth++; pdf_jpeg_xcap = xcap; int fr = kolmo_pdfd_forward(s, n, &o, &t, &tn, &st); pdf_jpeg_xcap = 0; pdf_depth--;
    free(tc.buf);
#ifdef KOLMO_PDF_TUNE
    if (getenv("KOLMO_PDF_STATS"))
        fprintf(stderr, "pdf streams=%u matched=%u default=%u filtered=%u huffman=%u rle=%u fixed=%u stored=%u rebuilt=%u deflate=%llu inflated=%llu layout=%zu reflated=%u type1=%u diff=%llu jpeg=%u jpeg_seen=%u jpeg_in=%llu jpeg_out=%llu lzw=%u lzw_in=%llu lzw_out=%llu fonts=%u font_in=%llu font_out=%llu\n",
                st.streams, st.matched, st.matched_kind[0], st.matched_kind[1], st.matched_kind[2], st.matched_kind[3], st.matched_kind[4],
                st.matched_kind[5], st.rebuilt, (unsigned long long)st.deflate_bytes, (unsigned long long)st.inflated_bytes, fr ? 0 : tn, st.reflated, st.type1, (unsigned long long)st.diff_bytes, st.jpeg, st.jpeg_seen, (unsigned long long)st.jpeg_in, (unsigned long long)st.jpeg_out, st.lzw, (unsigned long long)st.lzw_in, (unsigned long long)st.lzw_out, st.fonts, (unsigned long long)st.font_in, (unsigned long long)st.font_out);
#endif
    if (fr || !(st.rebuilt + st.jpeg + st.lzw) || tn > PDF_LAYOUT_MAX(n)) { free(t); return 0; }
    /* under an explicit memory limit: the layout, the nested frame's buffer (n bytes) and the smallest nested coding
     * must fit it; what the nested coding may take at once is the rest (own, below) */
    const uint64_t own = (uint64_t)n + tn + PDFD_SCRATCH_BASE;
    if (xcap && own + kmem_floor(q->mode) > xcap) { free(t); return 0; }
    /* the estimate: the stored bytes of the streams the layout replaced, as a share of the file */
    if (!force && (st.deflate_bytes + st.jpeg_in + st.lzw_in) * 256 < (uint64_t)n * KOLMO_PDF_DONE_SHARE) { free(t); return 0; }
    /* the nested frame, under a bounded memory limit; a frame of n bytes or more is of no use, so n is its buffer.
     * The layout holds the file's own header after the recipe: it is coded as data, never as a PDF again. */
    kolmo_params qn = *q;
    if (q->mode == KOLMO_ULTRA) {
        uint64_t nm = KOLMO_PDF_NESTED_MEM; uint32_t nb = KOLMO_PDF_NESTED_BLOCK;
#ifdef KOLMO_PDF_TUNE
        { const char *e = getenv("KOLMO_PDF_NESTED_MEM"); if (e) nm = (uint64_t)strtoull(e, NULL, 10) << 20;   /* research build: MiB, 0 = no cap of the route's own */
          e = getenv("KOLMO_PDF_NESTED_BLOCK"); if (e) nb = (uint32_t)strtoul(e, NULL, 10) << 10; }          /* KiB */
#endif
        if (nm && (!xcap || xcap > nm)) qn.mem_limit = nm;
        if (nb && (!q->block || q->block > nb)) qn.block = nb;
    }
    size_t ic = n, tot; uint8_t *in = malloc(ic), *f = NULL; int64_t z = -1;
    if (in) { pdf_depth++; pdf_nested_memcap = xcap ? xcap - own : kmem_limit_of(q->mem_limit); z = compress_impl(t, -1, tn, in, -1, ic, &qn); pdf_nested_memcap = 0; pdf_depth--; }
    int has = 0; const uint64_t sc = kolmo_pdfd_scratch(t, tn, &pdf_codecs, &has);   /* what the inverse allocates for this recipe, and what it holds */
    free(t);
    if (z <= 0 || !sc || (tot = HDR + IDX + 4 + (size_t)z) >= n) { free(in); return 0; }
    /* the decoder refuses a nested frame holding a whole frame (core/decode.c, codec_is_whole_frame): never written */
    for (uint32_t i = 0, nnb = get32(in + 20); i < nnb; i++)
        if (codec_is_whole_frame(in[HDR + (size_t)i * IDX + 12])) { free(in); return 0; }
    /* An explicit memory limit bounds what a frame may declare (docs/MEMORY-MODEL.md: it decodes within the limit it
     * was written under): a PDF frame that would declare more keeps the ordinary path. */
    if (xcap && kmem_declared(kmem_code(kmem_declared(in[11]) + (uint64_t)n + tn + sc)) > xcap) { free(in); return 0; }
    /* Never larger than the level without the switch: the ordinary frame is coded too, with the PDF frame's length
     * as its bound, and written when it is smaller (the PDF frame stays on a tie). It costs the level's own coding
     * time once more on every PDF that is routed; the census and the estimate above keep that to PDFs that gain.
     * Both frames are functions of the input and the parameters. */
    if (net) {
        /* Only one answer lets the PDF frame through: the ordinary coding did not fit tot - 1 bytes
         * (KOLMO_ERR_DSTSIZE), so the ordinary frame is not smaller. When the comparison cannot be made (no memory
         * for its buffer) or the ordinary coding fails another way, the PDF frame is dropped and the caller runs the
         * ordinary path, which writes the ordinary frame or returns its own error. */
        uint8_t *pl = kolmo_pdf_net_fail == 1 ? NULL : malloc(tot - 1); int64_t pz = KOLMO_ERR_ALLOC; kolmo_pdf_net_runs++;
        if (pl) { pdf_depth++; pz = compress_impl(s, -1, n, pl, -1, tot - 1, q); pdf_depth--; }
        if (pl && kolmo_pdf_net_fail == 2) pz = KOLMO_ERR_ALLOC;
        if (pz > 0) {
            free(in);
            if (output_fd >= 0) { int r = write_block(output_fd, pl, (size_t)pz, 0); free(pl); return r ? r : pz; }
            if ((size_t)pz > cap) { free(pl); return 0; }
            memcpy(dst, pl, (size_t)pz); free(pl); return pz;
        }
        free(pl);
        if (pz != KOLMO_ERR_DSTSIZE) { free(in); return 0; }
    }
    f = output_fd >= 0 ? malloc(tot) : tot <= cap ? dst : NULL;
    if (!f) { free(in); return 0; }
    memset(f, 0, HDR + IDX + 4); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = (uint8_t)q->mode;
    f[11] = kmem_code(kmem_declared(in[11]) + (uint64_t)n + tn + sc);   /* the nested frame's figure, the layout, the output */
    put64(f + 12, n); put32(f + 20, 1); put32(f + 24, (uint32_t)n);
    uint8_t *e = f + HDR; put32(e, (uint32_t)n); put32(e + 4, (uint32_t)(4 + z)); put32(e + 8, blk_sum(s, n)); e[12] = C_VID; e[13] = TF_PDF;
    f[HDR + IDX] = T_PDF; f[HDR + IDX + 1] = (uint8_t)has; memcpy(f + HDR + IDX + 4, in, (size_t)z); free(in);
    uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, IDX); put32(f + 28, hc);
    if (output_fd >= 0) { int r = write_block(output_fd, f, tot, 0); free(f); return r ? r : (int64_t)tot; }
    return (int64_t)tot;
}
/* KOLMO_T_REBUILD (the `e` switch, kolmo.h) turns the rebuild routes on: SQLite (codec 53), fonts (codec 54), columnar
 * files (codec 57) and PDFs (codec 20 with tflag 15) at ultra, stream rebuilds (codec 58) at levels 8-9 and ultra; one
 * route per file, the formats with their own magic first. At levels 8-9 it also turns on the segment merge
 * (merge_compress), which codes every file no route took (and is the stream rebuilds' normal frame there). It is read
 * here and cleared before anything else sees the parameters, so the routes' nested frames and their normal-path frames
 * never route (or merge) again. Without it every file is coded on the normal path: the bytes main writes.
 * KOLMO_T_COLUMNS: every route stands aside (its normal frame would lack the line-aligned blocks the caller asked for).
 * The PDF route's test hook (kolmo_pdf_modes, a mode mask) stands for the switch for that route alone. */
static int64_t compress_impl(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p) {
    if (!p || !kolmo_params_valid(p)) return compress_core(src, input_fd, n, dst, output_fd, cap, p);
    const int rb = (p->transforms & KOLMO_T_REBUILD) != 0;
    int pdf_on = rb || kolmo_pdf_modes;                       /* the PDF route's switch (tests: their mode mask stands for it) */
#ifdef KOLMO_PDF_TUNE
    if (getenv("KOLMO_PDF_MODES")) pdf_on = 1;                /* research build: a mode mask from the environment stands for it too */
#endif
    if (!pdf_on) return compress_core(src, input_fd, n, dst, output_fd, cap, p);
    kolmo_params q = *p; q.transforms &= ~KOLMO_T_REBUILD;
    const int cols = (q.transforms & KOLMO_T_COLUMNS) != 0;
    int64_t r = rb ? sql_compress_frame(src, input_fd, n, dst, output_fd, cap, &q) : 0;
    if (!r && rb && !cols && font_route_on(&q, n))           /* format 2: font route (codec 54), ultra only */
        r = font_compress_frame(input_fd >= 0 ? NULL : src, input_fd, n, dst, output_fd, cap, &q);
    if (!r && rb && !cols && !kc_off && n >= 64 && n <= UINT32_MAX && cap >= HDR + IDX && ((KOLMO_KCOL_MODES >> q.mode) & 1))
        r = kc_compress_frame(src, input_fd, n, dst, output_fd, cap, &q);   /* format 2: columnar (codec 57), ultra */
    if (!r && pdf_on && !cols && !kolmo_pdf_off && !pdf_depth && cap >= HDR + IDX) {
        /* PDF frames (tflag 15): the route sees the parameters with every opt-in bit cleared, as the core does */
        kolmo_params qp = q; qp.transforms &= ~(KOLMO_T_NATIVE_LEAF | KOLMO_T_TYPED_HUF | KOLMO_T_COLUMNS);
        if (qp.transforms && ((pdf_modes() >> qp.mode) & 1) && n >= 1024 && n <= UINT32_MAX) {
            const uint8_t *ps = src; void *pm = MAP_FAILED;
            if (input_fd >= 0) {                                /* map the file only when it starts like a PDF */
                uint8_t m[1024];
                if (pread(input_fd, m, sizeof m, 0) == (ssize_t)sizeof m && pdf_magic(m, sizeof m)) {
                    pm = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0); ps = pm == MAP_FAILED ? NULL : pm;
                } else ps = NULL;
            }
            r = ps ? pdf_compress_frame(ps, n, dst, output_fd, cap, &qp) : 0;
            if (pm != MAP_FAILED) munmap(pm, n);
        }
    }
    if (!r && rb && !cols && !srb_active && ((KOLMO_SRB_MODES >> q.mode) & 1) && n >= 64 && n <= KOLMO_SRB_MAX) {
        const uint8_t *rs = src; void *rm = MAP_FAILED;       /* format 2: stream rebuilds (codec 58) */
        if (input_fd >= 0) { rm = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0); rs = rm == MAP_FAILED ? NULL : rm; }
        r = rs ? srb_compress_frame(rs, n, dst, output_fd, cap, &q) : 0;
        if (rm != MAP_FAILED) munmap(rm, n);
    }
    if (r) return r;                                          /* a whole-file route took it: no segment merge */
    if (rb && q.mode == KOLMO_MAX) return merge_compress(src, input_fd, n, dst, output_fd, cap, &q);   /* levels 8-9: the segment merge */
    return compress_core(src, input_fd, n, dst, output_fd, cap, &q);
}
/* The parameters the library defines (kolmo.h): mode rt..ultra; level 0..22 (max also 100..999, KLZMA's lc/lp/pb
 * digits); transforms 0..3 with the opt-in bits KOLMO_T_NATIVE_LEAF, KOLMO_T_TYPED_HUF, KOLMO_T_COLUMNS and
 * KOLMO_T_REBUILD. */
static int kolmo_params_valid(const kolmo_params *p) {
    if ((unsigned)p->mode > KOLMO_ULTRA) return 0;
    if (p->level < (p->mode == KOLMO_FAST ? -1 : 0) || (p->level > 22 && !(p->mode == KOLMO_MAX && p->level >= 100 && p->level <= 999))) return 0;
    int t = p->transforms & ~(KOLMO_T_NATIVE_LEAF | KOLMO_T_TYPED_HUF | KOLMO_T_COLUMNS | KOLMO_T_REBUILD);
    return t >= 0 && t <= 3;
}
/* Every frame written is version 12 (KOLMO_MAX_VERSION): Kolmo's own coders only, no dictionary, no profile. */
/* merge: run the segment merge at mode max (compress_impl decides, from KOLMO_T_REBUILD); *merged (may be NULL) is set
 * when it changed the segments. output_fd KOLMO_FD_COUNT: write nothing, return the frame's size (dst is not used). */
static int64_t compress_core(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p) {
    return compress_core_m(src, input_fd, n, dst, output_fd, cap, p, 0, NULL);
}
static int64_t compress_core_m(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p,
                               int merge, int *merged) {
    kolmo_params d = {KOLMO_FAST, 0, 0, 0, 1}; if (!p) p = &d;
    if (!kolmo_params_valid(p)) return KOLMO_ERR_PARAM;
    /* KOLMO_T_NATIVE_LEAF and KOLMO_T_TYPED_HUF are opt-in bits of transforms: read them, then clear them so every
     * other use of transforms sees the analysis level alone. The native leaf applies to balanced (KOLMO_FAST) with
     * analysis on; elsewhere it is ignored. KOLMO_T_REBUILD (the `e` level suffix, kolmo.h) is cleared with them: the
     * routes behind it read it in compress_impl, before it is cleared (SQLite, fonts, columnar, PDF,
     * stream rebuilds: sql_compress_frame, font_compress_frame, kc_compress_frame, pdf_compress_frame,
     * srb_compress_frame), so the frames they code inside never route again;
     * elsewhere a frame with it is the plain level's (tests/test_levels.c and tests/test_rebuild_switch.py check this). */
    kolmo_params q = *p;
#ifdef KOLMO_IMPACT
    impact_params(&q);                                   /* research build only (core/impact.c) */
#endif
    int native_leaf = (q.transforms & KOLMO_T_NATIVE_LEAF) != 0;
    int typed_huf = (q.transforms & KOLMO_T_TYPED_HUF) != 0;
    int columns = (q.transforms & KOLMO_T_COLUMNS) != 0;
    q.transforms &= ~(KOLMO_T_NATIVE_LEAF | KOLMO_T_TYPED_HUF | KOLMO_T_COLUMNS | KOLMO_T_REBUILD);
    columns = columns && q.transforms && q.mode != KOLMO_RT;
    native_leaf = native_leaf && q.mode == KOLMO_FAST && q.transforms; p = &q;
    if (cap < (n ? HDR + IDX : HDR)) return KOLMO_ERR_DSTSIZE;   /* the empty input is the header alone (below) */
    if (n > INT64_MAX) return KOLMO_ERR_CORRUPT;
    /* The typed route below produces a whole frame on its own (one block, one thread, at most 16 MiB, buffer API, no
     * dictionary, default level) and returns it; when it does not apply the normal planner runs. A declared integer
     * NPY / PCM16 WAV that the typed route's size guard rejects is compressed with the plain codec (transforms 0). */
    if (typed_huf && !native_leaf && q.transforms && q.mode == KOLMO_FAST && !q.level && q.threads == 1
        && input_fd < 0 && output_fd < 0 && n <= (16u << 20) && (!q.block || n <= q.block)) {
        int plain = 0; int64_t tr = ktf_encode(src, n, dst, cap, &plain);
        if (tr) return tr;
        if (plain) q.transforms = 0;
    }
    if (q.mode != KOLMO_RT && output_fd != KOLMO_FD_COUNT && n >= 4096 && n <= UINT32_MAX) {   /* format 2: video route (codec 20) */
        const uint8_t *vs = src; void *vm = MAP_FAILED;
        if (input_fd >= 0) {                                    /* map the file only when it starts like a Y4M file */
            char m[10];
            if (pread(input_fd, m, 10, 0) == 10 && !memcmp(m, "YUV4MPEG2 ", 10)) {
                vm = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0); vs = vm == MAP_FAILED ? NULL : vm;
            } else vs = NULL;
        }
        int64_t vr = vs && !memcmp(vs, "YUV4MPEG2 ", 10) ? vid_compress_frame(vs, n, dst, output_fd, cap, &q) : 0;
        if (vm != MAP_FAILED) munmap(vm, n);
        if (vr) return vr;
    }
    int threads = p->threads > 0 ? p->threads : default_threads();
    uint32_t B = p->block ? p->block : kolmo_default_block(p, n);   /* slow modes: larger blocks; speed modes: ~8 balanced blocks */
    if (B < 4096) B = 4096;
    int codec, level; mode_codec(p, &codec, &level);
    if (n == 0) {   /* empty input: the header alone, nblocks 0 (FORMAT.md §4); 0.0.1 and 0.0.2 decode it (was 52 bytes:
                     * one stored empty block) */
        uint8_t h[HDR] = {'C', 'Z', 'N', '1', KOLMO_MAX_VERSION, (uint8_t)p->mode, 0, 0, 0, 0, (uint8_t)(p->mode == KOLMO_RT)};
        h[11] = kmem_code(blk_dec_floor(0)); put64(h + 12, 0); put32(h + 20, 0); put32(h + 24, B);
        put32(h + 28, kolmo_crc32c(0, h, 28));
        if (output_fd >= 0) { int r = write_block(output_fd, h, HDR, 0); return r ? r : (int64_t)HDR; }
        if (cap < HDR) return KOLMO_ERR_DSTSIZE;
        memcpy(dst, h, HDR); return (int64_t)HDR;
    }
    /* memory (docs/MEMORY-MODEL.md): the governor's limit, and the explicit cap, the only memory figure that may shape
     * the output (blocks of ratio and -x, the -x tables), so that it decodes within the same limit. The header declares
     * the decode figure rounded up to a step (kmem_code) and the decoder compares that with its limit, so the format
     * decisions read the cap rounded down to a step (kmem_cap_step): what they size then declares at most the cap. */
    const uint64_t xlimit = p->mem_limit && p->mem_limit != KOLMO_MEM_MAX ? p->mem_limit : 0;
    uint64_t memcap = pdf_nested_memcap ? pdf_nested_memcap : kmem_limit_of(p->mem_limit);
    pdf_nested_memcap = 0;   /* this call only: not the calls made under it */
    /* the SQLite route (sql_compress_frame) codes its layout while holding the layout and the normal path's frame: the
     * governor's budget for this call leaves them out (it decides only how many blocks run at once, never the bytes) */
    if (sql_held && memcap != KMEM_UNLIMITED) memcap = memcap > sql_held + kmem_floor(p->mode) ? memcap - sql_held : kmem_floor(p->mode);
    if (xlimit && xlimit < kmem_floor(p->mode)) return KOLMO_ERR_MEMORY;
    const uint64_t xcap = kmem_cap_step(xlimit);
    if (!p->block) B = kmem_block_for_cap(p->mode, codec, level, B, xcap);
    enum { MAXSEG = 4096 };
    int64_t ret = KOLMO_ERR_ALLOC; size_t w = 0;
    uint8_t *file_index = NULL;
    job_t J = {0}; int mutex_ready = 0;
    uint32_t nseg = 0, nb = 0; size_t bcap = 2;
    plan_t *plans = NULL;
    uint64_t *starts = NULL, *rstart = NULL; uint32_t *bplan = NULL;
    uint64_t *ss = array_alloc(MAXSEG, sizeof(uint64_t), 0), *se = array_alloc(MAXSEG, sizeof(uint64_t), 0); uint32_t *skind = array_alloc(MAXSEG, sizeof(uint32_t), 1);
    void *planning_map = MAP_FAILED;
    if (!ss || !se || !skind) goto cleanup;
    if (input_fd >= 0 && n) {
        planning_map = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0);
        if (planning_map == MAP_FAILED) { ret = KOLMO_ERR_IO; goto cleanup; }
        /* Formula discovery samples dispersed rows before the block pass. */
        madvise(planning_map, n, MADV_RANDOM);
        src = planning_map;
    }
    /* kmp3 (codec 56, ultra only): MPEG audio Layer III frames in the first 256 KiB. Each block is first coded by the
     * MP3 recoder (core/blocks.c) unless its own frame headers rule kmp3 out (kmp3_gate, per block below: no bit
     * reservoir, mono at 22.05 kHz or less, or CRC; such a block is coded as without kmp3, with no trial encode).
     * Blocks are at most KMP3_BLOCK, so the recoder (one thread per block) runs on every thread and its memory stays
     * bounded. An input larger than KMP3_BLOCK takes kmp3 only when MP3 frames cover it and kmp3 wins on the start of
     * its first block the gate passes (kmp3_split); otherwise it is coded as without kmp3 (the mode's blocks, which
     * smaller ones would make worse for stock ultra, and no kmp3 attempt on them). Levels 1-9 do not route MP3 (at 8-9
     * its time and memory fail the high tier; an archive mode could take it there). An input of at most KMP3_BLOCK
     * keeps the mode's block size (one block either way): the header then matches main's, so a block kmp3 does not
     * take is main's frame */
    const size_t mp3_sniff = n < (256u << 10) ? n : (256u << 10);
    int mp3_on = p->mode == KOLMO_ULTRA && src && n >= 4096 && kmp3_detect(src, mp3_sniff);
    if (mp3_on && n > KMP3_BLOCK && !kmp3_split(src, n)) mp3_on = 0;
    if (mp3_on && !p->block && n > KMP3_BLOCK && B > KMP3_BLOCK) B = KMP3_BLOCK;
#if defined(KOLMO_PROF) || defined(KOLMO_TIMING)
    double pt0 = prof_now();
#endif
    nseg = meta_segments_x(src, n, ss, se, skind, MAXSEG, p->mode == KOLMO_RT ? MT_EXE_MIN_SPEED : MT_EXE_MIN, meta_tensor_route(p));   /* members, sections, tensors, packed content (plan/meta.c) */
    if (meta_tensor_route(p)) nseg = meta_l2_unrouted(src, n, ss, se, skind, MAXSEG, nseg);   /* level 2, no part for the route: main's cut */
    /* no structure in the headers: one segment per homogeneous run (plan/segment.c), for the modes where a plan per
     * kind of data pays (balanced, eco, hc, ratio; speed keeps its minimal analysis and -x's context mixing adapts on
     * its own). Packed (already compressed) inputs stay one segment. */
    if (nseg == 1 && skind[0] == MK_DATA && src && p->transforms && p->mode >= KOLMO_FAST && p->mode <= KOLMO_MAX && !columns)
        nseg = content_segments(src, n, ss, se, MAXSEG);   /* skind stays MK_DATA (zeroed) for every part */
    plans = array_alloc(nseg, sizeof(plan_t), 1);
    starts = array_alloc(bcap, sizeof(uint64_t), 0);
    bplan = array_alloc(bcap, sizeof(uint32_t), 0);
    rstart = array_alloc(bcap, sizeof(uint64_t), 0);
    if (!plans || !starts || !bplan || !rstart) goto cleanup;
    /* Parallelize independent members, or formula discovery within a single
     * member. Never multiply the two thread budgets. Plans remain in input order. */
    plan_job planning = {src, ss, se, plans, p, nseg, nseg > 1 ? 1 : threads,
                         p->transforms && p->mode == KOLMO_FAST && !p->level,
                         nseg > 1 && p->transforms && p->mode == KOLMO_FAST ? input_fd : -1, native_leaf};
    planning.xcap = xcap; planning.cmmap = kmem_tls_cmmap; planning.kind = skind;
    atomic_init(&planning.next, 0);
    run_pool(plan_worker, &planning, p->transforms ? threads : 1, nseg);
    /* balanced, eco, hc: neighbouring segments (tar members, content runs) that got the same plain or word-dictionary
     * plan are coded as one, so an LZ window spans them (a source tarball repeats across members: samba -4.6% at hc).
     * ratio (levels 8 and 9) codes each block with the block-sorting or the LZMA-class coder, whichever is smaller, so
     * there a merge also mixes data the two coders would take apart: it joins two neighbours only when both are at most
     * KOLMO_MERGE_SMALL or when the later one repeats the earlier (seg_repeat_permille at least KOLMO_MERGE_SHARE).
     * Measured at -9: mozilla -3.85%, samba -1.48%, silesia.tar unchanged (+1.25% when every equal plan merges).
     * Level 8 picks its coder for a block larger than 2 MiB from a slice of its middle, which misjudges a block made
     * of two different runs (samba -8: +4.6% with the merge), so there a merged unit stays at most KOLMO_MERGE_L8.
     * Levels 8-9 merge only with the opt-in bit KOLMO_T_REBUILD (kolmo.h; a rebuild / Ultra+ ingredient). Without it
     * they code every segment alone, as before: at -9 the merge slowed mozilla's encode +149% and decode +344% at -T 10,
     * and at -8 its gain was under 0.5%. */
    if (!p->block && !columns && p->mode >= KOLMO_FAST && (p->mode <= KOLMO_HC || (merge && p->mode == KOLMO_MAX)) && nseg > 1) {
        uint32_t w = 1;
        uint64_t prevlen = se[0] - ss[0];                 /* the previous segment as planned, before any merge */
        /* mode max: the layout before the merge, kept until a join of two parts of at least KOLMO_MERGE_MIN shows the
         * merge is substantive; joins of small parts alone (tar headers) are undone, so the file is not taken */
        int substantive = 0; plan_t *keep_plans = NULL; uint64_t *keep_ss = NULL, *keep_se = NULL; uint32_t *keep_kind = NULL;
        if (p->mode == KOLMO_MAX) {
            keep_plans = malloc(sizeof *plans * nseg); keep_ss = malloc(sizeof *ss * nseg); keep_se = malloc(sizeof *se * nseg); keep_kind = malloc(sizeof *skind * nseg);
            if (!keep_plans || !keep_ss || !keep_se || !keep_kind) { free(keep_plans); free(keep_ss); free(keep_se); free(keep_kind); ret = KOLMO_ERR_ALLOC; goto cleanup; }
            memcpy(keep_plans, plans, sizeof *plans * nseg); memcpy(keep_ss, ss, sizeof *ss * nseg); memcpy(keep_se, se, sizeof *se * nseg); memcpy(keep_kind, skind, sizeof *skind * nseg);
        }
        for (uint32_t g = 1; g < nseg; g++) {
            plan_t *a = &plans[w - 1], *b = &plans[g];
            const uint64_t glen = se[g] - ss[g];
            int join = a->t == b->t && (a->t == T_NONE || a->t == T_WORD) && !a->fs && !b->fs && !a->rec && !b->rec && !a->cmpz && !b->cmpz
                && a->verify == b->verify && a->packed == b->packed && a->lines == b->lines && !a->wide && !b->wide
                && !a->experimental_dna && !b->experimental_dna && !a->experimental_table && !b->experimental_table
                && !a->experimental_pcm && !b->experimental_pcm && mt_kind_key(skind[w - 1]) == mt_kind_key(skind[g]) && se[w - 1] == ss[g];
            if (join && p->mode == KOLMO_MAX && p->level == 1) join = se[g] - ss[w - 1] <= KOLMO_MERGE_L8;
            if (join && p->mode == KOLMO_MAX && !(glen <= KOLMO_MERGE_SMALL && prevlen <= KOLMO_MERGE_SMALL))
                join = seg_repeat_permille(src + ss[w - 1], (size_t)(se[w - 1] - ss[w - 1]), src + ss[g], (size_t)glen) >= KOLMO_MERGE_SHARE;
            prevlen = glen;
            if (join && glen >= KOLMO_MERGE_MIN && se[w - 1] - ss[w - 1] >= KOLMO_MERGE_MIN) substantive = 1;
            if (join) { se[w - 1] = se[g]; continue; }
            if (w != g) { plans[w] = plans[g]; memset(&plans[g], 0, sizeof plans[g]); ss[w] = ss[g]; se[w] = se[g]; skind[w] = skind[g]; }
            w++;
        }
        if (keep_plans && !substantive && w < nseg) {   /* only small parts joined: the plain layout, as without the merge */
            memcpy(plans, keep_plans, sizeof *plans * nseg); memcpy(ss, keep_ss, sizeof *ss * nseg); memcpy(se, keep_se, sizeof *se * nseg); memcpy(skind, keep_kind, sizeof *skind * nseg);
            w = nseg;
        }
        free(keep_plans); free(keep_ss); free(keep_se); free(keep_kind);
        if (merged && p->mode == KOLMO_MAX && w < nseg) *merged = 1;
        nseg = w;
    }
    if (columns) for (uint32_t g = 0; g < nseg; g++) plans[g].lines = 1;   /* queryable archives: line-aligned blocks */
    if (!p->block && nseg == 1 && (plans[0].wide || plans[0].experimental_table) && B > (2u << 20)) B = 2u << 20;
    for (uint32_t g = 0; g < nseg; g++) {
        const uint8_t *s0 = src + ss[g]; size_t len = (size_t)(se[g] - ss[g]);
        plan_t pl = plans[g];
        uint32_t Bs = B;
        if (!p->block && p->mode == KOLMO_HC && (pl.t == T_WORD || (pl.t == T_NONE && src && !p->level && looks_text(s0, len))))
            Bs = 128u << 20;   /* hc text: one large window */
        if (!p->block && p->mode == KOLMO_ECO && !p->level && src && (pl.t == T_WORD || (pl.t == T_NONE && !pl.packed && looks_text8(s0, len))))
            Bs = len <= (32u << 20) ? 32u << 20 : B;   /* eco text up to 32 MiB: one block-sorting block (gharchive NDJSON, 26 MB: 16 MiB
                                                          * blocks +4.4%, one block -0.9% vs brotli -11); larger files keep 16 MiB (memory) */
#if KOLMO_BAL_WIDE
        if (!p->block && p->mode == KOLMO_FAST && !p->level && pl.t == T_NONE && src && len > KOLMO_BAL_WIDE_MIN) {
                                                                    /* balanced, plain coding: blocks of up to 6 MiB, */
            uint64_t k = (len + KOLMO_BAL_WIDE_BLOCK - 1) / KOLMO_BAL_WIDE_BLOCK;   /* split evenly */
            uint64_t b = ((len + k - 1) / k + 65535) & ~(uint64_t)65535;
            Bs = (uint32_t)(b < KOLMO_BAL_WIDE_BLOCK ? b : KOLMO_BAL_WIDE_BLOCK);
        }
#endif
        uint64_t *st; uint32_t m = make_blocks(s0, len, Bs, pl, &st, input_fd, ss[g], &ret);
        if (!st) goto cleanup;
        if (len == 0) m = 0;
        if (m > UINT32_MAX - nb - 1) { free(st); goto cleanup; }
        size_t needed = (size_t)nb + m + 1;
        if (needed > bcap) {
            size_t grown_cap = bcap;
            while (grown_cap < needed) {
                if (grown_cap > SIZE_MAX / 2) { free(st); goto cleanup; }
                grown_cap *= 2;
            }
            uint64_t *grown_starts = array_resize(starts, grown_cap, sizeof(uint64_t));
            if (!grown_starts) { free(st); goto cleanup; } starts = grown_starts;
            uint32_t *grown_bplan = array_resize(bplan, grown_cap, sizeof(uint32_t));
            if (!grown_bplan) { free(st); goto cleanup; } bplan = grown_bplan;
            uint64_t *grown_rstart = array_resize(rstart, grown_cap, sizeof(uint64_t));
            if (!grown_rstart) { free(st); goto cleanup; } rstart = grown_rstart;
            bcap = grown_cap;
        }
        for (uint32_t i = 0; i < m; i++) { starts[nb] = ss[g] + st[i]; rstart[nb] = st[i]; bplan[nb] = g; nb++; }
        free(st);
    }
    if (nb == 0) { starts[0] = 0; rstart[0] = 0; bplan[0] = 0; nb = 1; }
    starts[nb] = n;
    size_t maxb = 0; for (uint32_t i = 0; i < nb; i++) if (starts[i + 1] - starts[i] > maxb) maxb = starts[i + 1] - starts[i];
    J.aud_prof = -1;
    if (p->mode != KOLMO_RT && src && n >= 4096) {
        /* format 2: a 16-bit PCM WAV file (mono or stereo). Every block that holds samples is also coded by the audio
         * codec (19, kaud: profile 0 up to hc, profile 1 at max and ultra) and the smaller coding is kept */
        ka_Wav w; const char *werr;
        pthread_once(&ka_once, ka_init);
        if (!ka_wav_parse(src, n, &w, &werr) && w.n) {
            J.aud_prof = p->mode >= KOLMO_MAX ? 1 : 0; J.aud_ch = w.ch; J.aud_off = w.data_off; J.aud_end = w.trl_off;
        } else {                                                /* AIFF (plan/meta.c): the same, samples byte-swapped */
            unsigned ach; uint64_t aoff, aend;
            if (meta_aiff(src, n, &ach, &aoff, &aend)) { J.aud_prof = p->mode >= KOLMO_MAX ? 1 : 0; J.aud_ch = (int)ach; J.aud_off = aoff; J.aud_end = aend; J.aud_be = 1; }
        }
    }
    J.mp3_on = mp3_on;
    if (mp3_on) {                                       /* gate R6 per block, from the block's own frame headers */
        if (!(J.mp3_blk = calloc(nb, 1))) goto cleanup;
        for (uint32_t i = 0; i < nb; i++) {
            const size_t bl = starts[i + 1] - starts[i];
            J.mp3_blk[i] = bl >= 4096 && !kmp3_gate(src + starts[i], bl);
        }
    }
    J.img_on = 0;
    if (p->mode >= KOLMO_MAX && src && n >= (128u << 10)) {
        /* kimg (codec 31, ratio and ultra): an 8-bit image header (PNM/PAM, NPY, BMP, TIFF: plan/meta.c). Every block
         * that holds pixels is also coded by the image codec and the smaller coding is kept */
        size_t iw = 0, ih = 0; unsigned ic = 0;
        if (meta_image8(src, n, &iw, &ic, &ih) && ic >= 1 && ic <= 4 && iw && iw % ic == 0 && iw < ((size_t)1 << 30) && ih < n && n - ih >= iw) {
            J.img_on = 1; J.img_w = (uint32_t)iw; J.img_ch = ic; J.img_off = ih; J.img_end = ih + (n - ih) / iw * iw;
        }
    }
    J.jpg_on = p->mode >= KOLMO_ULTRA;                        /* kjpg (codec 52, ultra): JPEG blocks, before the model (core/blocks.c) */
    if (planning_map != MAP_FAILED) {
        munmap(planning_map, n); planning_map = MAP_FAILED; src = NULL;
    }
    J.input_fd = input_fd; J.src = src; J.starts = starts; J.nb = nb; J.slot = slot_size((uint32_t)maxb, codec);
    if (output_fd >= 0 || output_fd == KOLMO_FD_COUNT) {
        if ((uint64_t)HDR + (uint64_t)nb * IDX > SIZE_MAX) goto cleanup;
        file_index = output_fd == KOLMO_FD_COUNT && kolmo_test_sizing_fail ? NULL : malloc(HDR + (size_t)nb * IDX);
        if (!file_index) goto cleanup;
        dst = file_index;
    }
    J.output_fd = output_fd; J.default_level = !p->level || (p->mode == KOLMO_ULTRA && p->level == 2); J.native_leaf = native_leaf; J.columns = columns;   /* ultra level 2 = default ultra + CM graph leaves */
    J.idx = dst + HDR; J.codec = codec; J.level = level; J.B = maxb; J.plans = plans; J.bplan = bplan; J.rstart = rstart;
    J.fqthreads = threads / (int)(nb < 256 ? nb : 256) > 0 ? threads / (int)(nb < 256 ? nb : 256) : 1;   /* threads left over per block */
    J.out = array_alloc(nb, sizeof(uint8_t *), 1); J.outlen = array_alloc(nb, sizeof(size_t), 1);
    if (!J.out || !J.outlen) goto cleanup;
    /* dispatch (review40 #7): longest first inside a window of input bytes past the first unwritten block, which
     * bounds the reorder buffer; the elastic budget starts with the threads no worker holds (each worker holds its own
     * and fqthreads - 1 for its block's inner regions) and gains a worker's threads when it runs out of blocks */
    {
        uint64_t wb = 2 * (uint64_t)threads * maxb; if (wb < KOLMO_REORDER_MIN) wb = KOLMO_REORDER_MIN;
        J.win = kolmo_reorder_window ? kolmo_reorder_window : wb;
        J.threads = threads;
        const int workers = threads < (int)nb ? threads : (int)nb;
        J.bud = kolmo_budget_create(threads - workers * J.fqthreads);
        if (!J.bud) goto cleanup;
        /* one worker keeps input order: nothing runs beside it, and the longest block first only raised its peak
         * (silesia.tar -7 -T 1: 616 -> 830 MiB RSS) */
        if (workers > 1 && !(J.started = array_alloc(nb, 1, 1))) goto cleanup;
    }
    J.psum = p->mode == KOLMO_RT;
    J.memcap = memcap; J.xcap = xcap; J.cmmap = kmem_tls_cmmap; J.cm_only = font_cm_only; J.cm_leaves = codec == C_CM && level == 2; atomic_init(&J.dneed, 0);
    J.dst = dst; J.cap = cap; J.wnext = 0; J.wpos = HDR + (size_t)nb * IDX; J.werr = 0;
    if (pthread_mutex_init(&J.wmu, NULL)) goto cleanup;
    mutex_ready = 1;
    if (pthread_cond_init(&J.wcv, NULL)) goto cleanup;
    J.wcv_ready = 1;
    atomic_init(&J.next, 0); atomic_init(&J.err, 0);
    ret = 0;
    if ((size_t)nb > (cap - HDR) / IDX) ret = KOLMO_ERR_DSTSIZE;
#if defined(KOLMO_PROF) || defined(KOLMO_TIMING)
    double pt1 = prof_now();
#endif
#ifdef KOLMO_GPU
    /* modes whose blocks may be block-sorted (ratio, -x): the GPU worker joins when there are more blocks than threads */
    if (!ret && (codec == R_LZMA || codec == C_CM)) kolmo_hetero_run(run_pool, compress_worker, &J, threads, nb);
    else
#endif
    if (!ret) run_pool(compress_worker, &J, threads, nb);
#if defined(KOLMO_PROF) || defined(KOLMO_TIMING)
    fprintf(stderr, "compress bytes=%zu threads=%d plan_ms=%.3f blocks_ms=%.3f\n", n, threads, (pt1 - pt0) * 1000, (prof_now() - pt1) * 1000);
#endif
    if (!ret) ret = atomic_load(&J.err);
    if (!ret) ret = J.werr;
    if (!ret && J.wnext != nb) ret = KOLMO_ERR_ALLOC;
    w = J.wpos;
cleanup:
    if (planning_map != MAP_FAILED) munmap(planning_map, n);
    if (J.out) for (uint32_t i = 0; i < nb; i++) free(J.out[i]);
    free(J.outlen); if (mutex_ready) pthread_mutex_destroy(&J.wmu);
    if (J.wcv_ready) pthread_cond_destroy(&J.wcv);
    kolmo_reorder_held_max = J.held_max;   /* (tests: the reorder buffer's high-water mark of the last call) */
    free(J.started); kolmo_budget_destroy(J.bud);
    if (plans) for (uint32_t g = 0; g < nseg; g++) { free(plans[g].fs); free(plans[g].rec); free(plans[g].cmpz); }
    free(J.out); free(J.mp3_blk); free(starts); free(bplan); free(rstart); free(plans); free(ss); free(se); free(skind);
    zs_trim();
    if (ret) { free(file_index); zs_trim(); return ret; }
    memcpy(dst, "CZN1", 4); dst[4] = KOLMO_MAX_VERSION; dst[5] = (uint8_t)p->mode; dst[6] = dst[7] = dst[8] = dst[9] = 0; dst[10] = (uint8_t)J.psum;
    dst[11] = kmem_code(atomic_load(&J.dneed) ? atomic_load(&J.dneed) : blk_dec_floor(maxb));   /* decode working set per block */
    put64(dst + 12, n); put32(dst + 20, nb); put32(dst + 24, B);
    uint32_t hc = kolmo_crc32c(0, dst, 28); hc = kolmo_crc32c(hc, dst + HDR, (size_t)nb * IDX); put32(dst + 28, hc);
    if (output_fd >= 0) ret = write_block(output_fd, file_index, HDR + (size_t)nb * IDX, 0);
    if (file_index) { free(file_index); zs_trim(); }
    return ret ? ret : (int64_t)w;
}

/* The `e` tier (KOLMO_T_REBUILD, docs/ACCEPTANCE.md 3c) at levels 8-9: the segment merge. Without the bit, or at any
 * other mode, the frame is the plain level's, unchanged. With it, the frame is first coded with the merge allowed; when
 * the merge changed nothing, that frame is the plain level's (same bytes; the cost is the repeat probe). When it
 * merged, the plain layout is also sized (KOLMO_FD_COUNT: nothing written, no output buffer) and coded again in place
 * only if it is smaller, so a frame with the bit is never larger than without it. Every choice depends on the input
 * bytes alone, so the frame is the same at every thread count. Memory: the merge keeps the level's block size (and
 * mem_limit's), so each block's working set is the level's. */
/* between the passes below: the workers' buffers are freed (kolmo_release_buffers), and the allocator gives the freed
 * pages back to the system where it can, so that the next pass's peak does not stack on the last one's */
#if defined(__APPLE__)
#include <malloc/malloc.h>
#elif defined(__GLIBC__)
#include <malloc.h>
#endif
static void pass_release(void) {
    kolmo_release_buffers();
#if defined(__APPLE__)
    malloc_zone_pressure_relief(NULL, 0);
#elif defined(__GLIBC__)
    malloc_trim(0);
#endif
}
/* p: mode max, KOLMO_T_REBUILD already cleared by compress_impl, which sends only that case here */
static int64_t merge_compress(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p) {
    int merged = 0;
    int64_t zm = compress_core_m(src, input_fd, n, dst, output_fd, cap, p, 1, &merged);
    if (zm <= 0 || !merged) return zm;
    /* the passes run one after another and release what they held in between (pass_release), so the peak is the
     * larger pass's rather than their sum (mozilla -9e -M 1G -T 4: 1,144 MiB with buffer release alone) */
    pass_release();
    int64_t z0 = compress_core(src, input_fd, n, NULL, KOLMO_FD_COUNT, SIZE_MAX, p);
    pass_release();
    if (z0 > 0 && zm < z0) return zm;                    /* the merged frame, verified smaller than the plain one */
    /* the plain layout is not larger, or its size is unknown (the sizing pass failed): the plain frame is coded in place,
     * and an error of that pass is the call's, so a success never returns a frame unchecked against the plain level */
    int64_t z = compress_core(src, input_fd, n, dst, output_fd, cap, p);
    if (z > 0 && output_fd >= 0 && ftruncate(output_fd, (off_t)z)) return KOLMO_ERR_IO;
    return z;
}

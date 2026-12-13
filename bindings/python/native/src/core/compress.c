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
/* KOLMO_T_REBUILD (the `e` switch, kolmo.h) turns the SQLite route on (at ultra); it is read here and cleared before
 * anything else sees the parameters, so the route's nested frame and its normal-path frame never route again. Without
 * it every database is coded on the normal path, at -U too: the bytes main writes. */
static int64_t compress_impl(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p) {
    if (p && (p->transforms & KOLMO_T_REBUILD) && kolmo_params_valid(p)) {
        kolmo_params q = *p; q.transforms &= ~KOLMO_T_REBUILD;
        if (q.mode == KOLMO_MAX) return merge_compress(src, input_fd, n, dst, output_fd, cap, &q);   /* levels 8-9: the segment merge */
        int64_t r = sql_compress_frame(src, input_fd, n, dst, output_fd, cap, &q);
        return r ? r : compress_core(src, input_fd, n, dst, output_fd, cap, &q);
    }
    return compress_core(src, input_fd, n, dst, output_fd, cap, p);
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
     * routes behind it read it in compress_impl, before it is cleared (the SQLite route, sql_compress_frame), so the
     * frames they code inside never route again; elsewhere a frame with it is the plain level's (tests/test_levels.c
     * and tests/test_rebuild_switch.py check this). */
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
    uint64_t memcap = kmem_limit_of(p->mem_limit);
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
    nseg = meta_segments_x(src, n, ss, se, skind, MAXSEG, p->mode == KOLMO_RT ? MT_EXE_MIN_SPEED : MT_EXE_MIN);   /* members, sections, tensors, packed content (plan/meta.c) */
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
    planning.xcap = xcap; planning.kind = skind;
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
                && !a->experimental_pcm && !b->experimental_pcm && skind[w - 1] == skind[g] && se[w - 1] == ss[g];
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
    J.memcap = memcap; J.xcap = xcap; J.cm_leaves = codec == C_CM && level == 2; atomic_init(&J.dneed, 0);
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

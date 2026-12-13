/* The encoder: plan, split, code the blocks on the pool, write the container. */
#ifndef KOLMO_REORDER_MIN
#define KOLMO_REORDER_MIN (64u << 20)   /* the dispatch window: at least this many input bytes, and 2 x threads blocks */
#endif
static uint64_t kolmo_reorder_window;            /* tests: a fixed window in bytes (0: the default) */
static size_t kolmo_reorder_held_max;            /* tests: the last call's reorder-buffer high-water mark, in bytes */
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
/* PDF frames (plan type 12, tflag 15; FORMAT.md 7.5): a PDF whose Flate streams zlib can re-create becomes one block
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
static int64_t compress_impl(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, size_t cap, const kolmo_params *p) {
    kolmo_params d = {KOLMO_FAST, 0, 0, 0, 1}; if (!p) p = &d;
    if (!kolmo_params_valid(p)) return KOLMO_ERR_PARAM;
    /* KOLMO_T_NATIVE_LEAF and KOLMO_T_TYPED_HUF are opt-in bits of transforms: read them, then clear them so every
     * other use of transforms sees the analysis level alone. The native leaf applies to balanced (KOLMO_FAST) with
     * analysis on; elsewhere it is ignored. KOLMO_T_REBUILD (the `e` level suffix, kolmo.h) is cleared with them: a
     * frame with it is the plain level's unless a route takes the input (tests/test_levels.c and
     * tests/test_rebuild_switch.py check this). A route reads the bit here, before it is cleared, so that the frames it
     * codes inside never route again; the PDF route (below, ultra) is the first. */
    kolmo_params q = *p;
#ifdef KOLMO_IMPACT
    impact_params(&q);                                   /* research build only (core/impact.c) */
#endif
    int native_leaf = (q.transforms & KOLMO_T_NATIVE_LEAF) != 0;
    int typed_huf = (q.transforms & KOLMO_T_TYPED_HUF) != 0;
    int columns = (q.transforms & KOLMO_T_COLUMNS) != 0;
    const int rebuild = (q.transforms & KOLMO_T_REBUILD) != 0;
    int pdf_on = rebuild || kolmo_pdf_modes;             /* the PDF route's switch (tests: their mode mask stands for it) */
#ifdef KOLMO_PDF_TUNE
    if (getenv("KOLMO_PDF_MODES")) pdf_on = 1;           /* research build: a mode mask from the environment stands for it too */
#endif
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
    if (q.mode != KOLMO_RT && n >= 4096 && n <= UINT32_MAX) {   /* format 2: video route (codec 20) */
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
    /* Not with KOLMO_T_COLUMNS: the route's guard compares its frame with the level's frame without the opt-in bits,
     * so under columns it could write a frame larger than columns alone would; such a PDF keeps the columns path. */
    if (pdf_on && !columns && !kolmo_pdf_off && !pdf_depth && q.transforms && ((pdf_modes() >> q.mode) & 1) && n >= 1024 && n <= UINT32_MAX) {   /* PDF frames (tflag 15), behind their switch */
        const uint8_t *ps = src; void *pm = MAP_FAILED;
        if (input_fd >= 0) {                                    /* map the file only when it starts like a PDF */
            uint8_t m[1024];
            if (pread(input_fd, m, sizeof m, 0) == (ssize_t)sizeof m && pdf_magic(m, sizeof m)) {
                pm = mmap(NULL, n, PROT_READ, MAP_PRIVATE, input_fd, 0); ps = pm == MAP_FAILED ? NULL : pm;
            } else ps = NULL;
        }
        int64_t pr = ps ? pdf_compress_frame(ps, n, dst, output_fd, cap, &q) : 0;
        if (pm != MAP_FAILED) munmap(pm, n);
        if (pr) return pr;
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
    const uint64_t xlimit = p->mem_limit && p->mem_limit != KOLMO_MEM_MAX ? p->mem_limit : 0, memcap = pdf_nested_memcap ? pdf_nested_memcap : kmem_limit_of(p->mem_limit);
    pdf_nested_memcap = 0;   /* this call only: not the calls made under it */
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
     * plan are coded as one, so an LZ window spans them (a source tarball repeats across members: samba -4.6% at hc) */
    if (!p->block && !columns && p->mode >= KOLMO_FAST && p->mode <= KOLMO_HC && nseg > 1) {
        uint32_t w = 1;
        for (uint32_t g = 1; g < nseg; g++) {
            plan_t *a = &plans[w - 1], *b = &plans[g];
            if (a->t == b->t && (a->t == T_NONE || a->t == T_WORD) && !a->fs && !b->fs && !a->rec && !b->rec && !a->cmpz && !b->cmpz
                && a->verify == b->verify && a->packed == b->packed && a->lines == b->lines && !a->wide && !b->wide
                && !a->experimental_dna && !b->experimental_dna && !a->experimental_table && !b->experimental_table
                && !a->experimental_pcm && !b->experimental_pcm && skind[w - 1] == skind[g] && se[w - 1] == ss[g]) { se[w - 1] = se[g]; continue; }
            if (w != g) { plans[w] = plans[g]; memset(&plans[g], 0, sizeof plans[g]); ss[w] = ss[g]; se[w] = se[g]; skind[w] = skind[g]; }
            w++;
        }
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
    if (output_fd >= 0) {
        if ((uint64_t)HDR + (uint64_t)nb * IDX > SIZE_MAX) goto cleanup;
        file_index = malloc(HDR + (size_t)nb * IDX);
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

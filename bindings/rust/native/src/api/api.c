/* Public entry points (kolmo.h): parameter checks and the calls into core/. */
/* worst case: every block stored raw (+ index entry); blocks are >= B/2 except the last */
size_t kolmo_bound(size_t n, const kolmo_params *p) {
    uint32_t B = p && p->block ? p->block : kolmo_default_block(p, n);
    size_t nb = n / (B / 2 > 0 ? B / 2 : 1) + 2 + 2 * (n >> 20);     /* + archive segments (>= 1 MiB each) */
    return HDR + nb * (IDX + 4) + n + 64 + 2 * IDX;
}

int64_t kolmo_compress(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, const kolmo_params *p) {
    return compress_impl(src, -1, n, dst, -1, cap, p);
}

int kolmo_set_gpu(int on) {
#ifdef KOLMO_GPU
    return kolmo_gpu_set(on);
#else
    (void)on; return 0;
#endif
}

/* the header and index checked (decode.c, frame_head): KOLMO_ERR_LEGACY for frames of earlier versions */
int64_t kolmo_original_size(const uint8_t *src, size_t n) {
    if (!src) return KOLMO_ERR_CORRUPT;
    uint64_t o, e; int r = frame_head(src, n, &o, &e); if (r) return r;
    return (int64_t)o;
}
int64_t kolmo_frame_size(const uint8_t *src, size_t n) {
    if (!src) return KOLMO_ERR_CORRUPT;
    uint64_t o, e; int r = frame_head(src, n, &o, &e); if (r) return r;
    if (e > (uint64_t)INT64_MAX) return KOLMO_ERR_CORRUPT;
    if (e < n && frame_tail_ok(src, n, e)) return (int64_t)n;   /* container extensions ending the buffer belong to it */
    return (int64_t)e;
}
/* The public decoders take one whole frame, including its optional extensions. */
static int scan_whole_frame(const uint8_t *src, size_t n, parsed_t *P) {
    int r = frame_scan(src, n, P);
    if (r) return r;
    return frame_tail_ok(src, n, P->end) ? 0 : KOLMO_ERR_CORRUPT;
}
static int64_t whole_frame(const uint8_t *src, size_t n) {
    parsed_t P; int r = scan_whole_frame(src, n, &P);
    return r ? r : (int64_t)P.orig;
}

int64_t kolmo_decompress(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, int threads) {
    int64_t o = whole_frame(src, n); if (o < 0) return o;
    if ((uint64_t)o > cap) return KOLMO_ERR_DSTSIZE;
    return run_decode(src, -1, n, dst, -1, threads, 0, 0, 0, NULL);
}

int64_t kolmo_decompress_limited(const uint8_t *src, size_t n, uint8_t *dst, size_t cap,
                               int threads, const kolmo_decode_limits *limits) {
    int64_t o = whole_frame(src, n); if (o < 0) return o;
    if (limits && limits->max_output_bytes && (uint64_t)o > limits->max_output_bytes) return KOLMO_ERR_LIMIT;
    if ((uint64_t)o > cap) return KOLMO_ERR_DSTSIZE;
    return run_decode(src, -1, n, dst, -1, threads, 0, 0, 0, limits);
}

int64_t kolmo_read_range(const uint8_t *src, size_t n, uint64_t off, size_t len, uint8_t *dst, int threads) {
    int64_t o = whole_frame(src, n); if (o < 0) return o;
    if (off > (uint64_t)o) return KOLMO_ERR_RANGE;
    if (len > (uint64_t)o - off) len = (size_t)((uint64_t)o - off);
    if (!len) return 0;
    return run_decode(src, -1, n, dst, -1, threads, off, off + len, 1, NULL);
}

/* Internal hook for queryable archives (src/core/index.c, declared in src/core/features.h): column col of block i
 * when the block is a column-split table (plan TBL, flag 13). 0 and *out (one line per row), 1 when the block is
 * another kind (the caller decodes it whole), or a negative error. */
int kolmo__block_column(const uint8_t *src, size_t n, uint32_t i, int col, uint8_t **out, size_t *outn,
                        uint64_t *decoded, uint64_t *read) {
    *out = NULL; *outn = 0; *decoded = *read = 0;
    parsed_t P; int r = frame_scan(src, n, &P); if (r) return r;
    if (P.end > n || i >= P.nb) return KOLMO_ERR_CORRUPT;
    uint64_t offset = HDR + (uint64_t)P.nb * IDX;
    for (uint32_t b = 0; b < i; b++) offset += get32(P.idx + (size_t)b * IDX + 4);
    const uint8_t *e = P.idx + (size_t)i * IDX, *pay = src + offset;
    size_t len = get32(e), cl = get32(e + 4); int codec = e[12], tflag = e[13];
    if (P.psum || tflag != 13 || cl < 4 || pay[0] != T_TBL) return 1;
    codec_ctx x = {0}; kbuf o = {0};
    r = tblc_column(&x, codec, pay + 4, cl - 4, len, col, &o, decoded, read);
    codec_ctx_free(&x);
    if (r) { free(o.p); return KOLMO_ERR_CORRUPT; }
    *read += 4;
    *out = o.p ? o.p : malloc(1); *outn = o.n;
    if (!*out) return KOLMO_ERR_ALLOC;
    return 0;
}

/* ------------------------------------------------------------------ memory limits (docs/MEMORY-MODEL.md) */
int kolmo_mem_parse(const char *s, uint64_t *out) { uint64_t v; if (!out || kmem_parse_size(s, &v)) return -1; *out = v; return 0; }
uint64_t kolmo_mem_floor(kolmo_mode mode) { return kmem_floor((int)mode); }
uint64_t kolmo_mem_auto(void) { return kmem_limit_of(0); }
int kolmo_check_frame(const uint8_t *src, size_t n, const kolmo_decode_limits *limits) {
    parsed_t P; int r = scan_whole_frame(src, n, &P); if (r) return r;
    if ((r = frame_limits(&P, limits))) return r;
    uint64_t cap = frame_block_budget(&P, kmem_limit_of(limits ? limits->max_memory : 0), frame_offset_bytes(P.nb));
    return frame_admit(&P, P.maxraw, cap);
}
/* ------------------------------------------------------------------ decode cost (kolmo.h, docs/SECURITY.md) */
/* the cost class of a coder: s, sn: its coded stream (the KAU1 stream for audio, whose profile 1 is model coding) */
static int cost_class(int codec, const uint8_t *s, size_t sn) {
    switch (codec) {
        case C_BWT: case C_BSC5: case C_KLZMA: return KOLMO_COST_SORT;
        case C_CM: case C_CMI: case C_CMP: case C_FQ: case C_GR6: case C_KIMG: case C_KJPG: case C_MP3: return KOLMO_COST_MODEL;
        case C_AUD: return sn > 5 && s[5] == 0 ? KOLMO_COST_SORT : KOLMO_COST_MODEL;
    }
    return KOLMO_COST_FAST;                                     /* store, KLZ, KLZH2, khuf, rANS, native planes */
}
static void cost_add(kolmo_decode_cost *c, int cls, uint64_t bytes) {
    c->bytes[cls] += bytes; if (bytes && cls > c->slowest) c->slowest = cls;
}
/* a graph leaf of rl decoded bytes: planes (21) and zero-run (23) leaves name a codec per sub-stream */
static int cost_leaf(int cc, const uint8_t *s, size_t sn, uint64_t rl, int deny_cm, kolmo_decode_cost *c) {
    size_t i = 0; uint64_t z, k, r;
    if (codec_is_whole_frame(cc)) return -1;   /* a whole-frame codec, never a leaf: registered without a decoder, refused here too */
    if (cc == C_PLANES) {
        if (sn < 1 || s[0] < 2 || s[0] > 8) return -1;
        int np = s[0]; i = 1;
        for (int b = 0; b < np; b++) {
            if (i >= sn) return -1;
            int sc = s[i++];
            if (kg_getuv(s, sn, &i, &z) || z > sn - i) return -1;
            if (deny_cm && cost_class(sc, NULL, 0) == KOLMO_COST_MODEL) return -1;
            cost_add(c, cost_class(sc, NULL, 0), rl / (uint64_t)np); i += (size_t)z;
        }
        return 0;
    }
    if (cc == C_ZRUN) {
        if (kg_getuv(s, sn, &i, &k) || i >= sn) return -1;
        int c1 = s[i++];
        if (kg_getuv(s, sn, &i, &r) || kg_getuv(s, sn, &i, &z) || z > sn - i) return -1;
        i += (size_t)z; if (i >= sn) return -1;
        int c2 = s[i++];
        if (deny_cm && (cost_class(c1, NULL, 0) == KOLMO_COST_MODEL || cost_class(c2, NULL, 0) == KOLMO_COST_MODEL)) return -1;
        cost_add(c, cost_class(c1, NULL, 0), r); cost_add(c, cost_class(c2, NULL, 0), k); cost_add(c, KOLMO_COST_FAST, rl);
        return 0;
    }
    if (deny_cm && (cc == C_CM || cc == C_CMI || cc == C_CMP)) return -1;   /* refused by the decoder (decode_block) */
    cost_add(c, cost_class(cc, s, sn), rl);
    return 0;
}
/* a graph block's program (FORMAT.md 8): the nodes are skipped, each leaf is costed; the inverses are linear */
static int cost_graph(const uint8_t *p, size_t n, uint64_t raw, int deny_cm, kolmo_decode_cost *c) {
    size_t i = 2; uint64_t nn, v, nin, nout, pl, nl, id, rl, zl;
    if (n < 3 || p[0] != 'G' || p[1] != 1 || kg_getuv(p, n, &i, &nn) || nn > KG_MAXSTREAMS) return -1;
    for (uint64_t q = 0; q < nn; q++) {
        if (i >= n) return -1;
        i++;                                                    /* the node's operation */
        if (kg_getuv(p, n, &i, &nin) || nin > KG_MAXSTREAMS) return -1;
        for (uint64_t r = 0; r < nin; r++) if (kg_getuv(p, n, &i, &v)) return -1;
        if (kg_getuv(p, n, &i, &nout) || kg_getuv(p, n, &i, &pl) || pl > n - i) return -1;
        i += (size_t)pl;
    }
    if (kg_getuv(p, n, &i, &nl)) return -1;
    for (uint64_t q = 0; q < nl; q++) {
        if (kg_getuv(p, n, &i, &id) || i >= n) return -1;
        int cc = p[i++];
        if (kg_getuv(p, n, &i, &rl) || kg_getuv(p, n, &i, &zl) || zl > n - i) return -1;
        if (cost_leaf(cc, p + i, (size_t)zl, rl, deny_cm, c)) return -1;
        i += (size_t)zl;
    }
    if (i != n) return -1;
    cost_add(c, KOLMO_COST_FAST, raw);
    return 0;
}
static int frame_cost(const uint8_t *src, size_t n, kolmo_decode_cost *c, int nested) {
    parsed_t P; int r = scan_whole_frame(src, n, &P); if (r) return r;
    uint64_t offset = HDR + (uint64_t)P.nb * IDX;
    for (uint32_t b = 0; b < P.nb && !r; b++) {
        const uint8_t *e = P.idx + (size_t)b * IDX, *pay = src + offset;
        size_t cl = get32(e + 4); uint64_t raw = get32(e); int codec = e[12];
        offset += cl;
        if (cl < 4) { r = KOLMO_ERR_CORRUPT; break; }
        if (nested && codec_is_whole_frame(codec)) { r = KOLMO_ERR_CORRUPT; break; }   /* no recursion */
        if (codec_is_whole_frame(codec)) {                      /* a whole frame: the nested frame, then its inverse */
            if (P.nb != 1) { r = KOLMO_ERR_CORRUPT; break; }
            if (codec != C_FONT) r = frame_cost(pay + 4, cl - 4, c, 1);
            else {                                              /* the font layout's frames, one after the other */
                size_t at = 0; int np = 0;
                while (!r && at < cl - 4) {
                    uint64_t o, en;
                    if (np++ == KFN_NS + 1 || frame_head(pay + 4 + at, cl - 4 - at, &o, &en) || !en || en > cl - 4 - at) {
                        r = KOLMO_ERR_CORRUPT; break;   /* the nested frame ends inside this block */
                    }
                    r = frame_cost(pay + 4 + at, (size_t)en, c, 1); at += (size_t)en;
                }
                if (!np) r = KOLMO_ERR_CORRUPT;
            }
            if (codec == C_VID && e[13] == TF_PDF) {            /* a PDF frame: zlib's deflate runs again over the layout */
                int64_t tn = r ? 0 : kolmo_original_size(pay + 4, cl - 4);
                cost_add(c, KOLMO_COST_SORT, tn > 0 && (uint64_t)tn > raw ? (uint64_t)tn : raw);
                if (pay[1] & PDFD_HAS_JPEG) cost_add(c, KOLMO_COST_MODEL, raw);   /* JPEG streams: the image codec's model, at most the whole file */
            } else   /* the stream rebuild re-encodes its streams (bzip2 sorts blocks): counted as sort over the original */
                cost_add(c, codec == C_SRB ? KOLMO_COST_SORT : KOLMO_COST_FAST, raw);
        } else if (codec == C_GRAPH) {
            if (cost_graph(pay + 4, cl - 4, raw, P.mode != KOLMO_ULTRA, c)) r = KOLMO_ERR_CORRUPT;
        } else cost_add(c, cost_class(codec, pay + 4, cl - 4), raw);
    }
    return r;
}
int kolmo_frame_cost(const uint8_t *src, size_t n, kolmo_decode_cost *cost) {
    if (!cost) return KOLMO_ERR_PARAM;
    memset(cost, 0, sizeof *cost);
    int r = frame_cost(src, n, cost, 0);
    if (r) memset(cost, 0, sizeof *cost);
    return r;
}
void kolmo_set_memlimit(uint64_t limit) { atomic_store_explicit(&kmem_default_limit, limit, memory_order_relaxed); }
int64_t kolmo_decode_memory(const uint8_t *src, size_t n) {
    if (!src) return KOLMO_ERR_CORRUPT;
    { int v = frame_version_check(src, n); if (v) return v; }
    uint64_t d = kmem_declared(src[11]);
    if (d) return (int64_t)d;
    /* a frame that declares nothing: the buffers of its largest block, from the index when it is there */
    uint32_t nb = get32(src + 20); uint64_t maxraw = 0;
    if ((uint64_t)nb * IDX + HDR > n) return 0;
    for (uint32_t i = 0; i < nb; i++) { uint64_t r = get32(src + HDR + (size_t)i * IDX); if (r > maxraw) maxraw = r; }
    return (int64_t)blk_dec_floor(maxraw);
}

/* The level table (docs/LEVELS.md section 1). One row per level, in today's knobs: mode, codec level (0 = the mode's
 * default; R_LZH levels are on zstd's scale and map to KLZH2 settings in codecs/native.c: 1-2 -> 1, 3-5 -> 3,
 * 6-9 -> 5, 10-15 -> 6, 16-18 -> 8, 19+ -> 9) and transforms (1 = full analysis, 2 = quick, 3 = minimal, 0 = none).
 * The initial 0.0.2 assignment; another lane measures and retunes it. Edit the rows here only: the CLI and the
 * bindings read nothing else. Changing a row changes the output of that level (benchmark/determinism/expected.sha256). */
static const struct { kolmo_mode mode; int level; int transforms; } kolmo_level_table[KOLMO_LEVEL_ULTRA + 1] = {
    [1]  = {KOLMO_RT,    0,  3},   /* fastest: KLZ, minimal analysis (0.0.1 CLI "-m speed", exactly) */
    [2]  = {KOLMO_FAST, -1,  3},   /* fast KLZH2 parse (KLZH2 level 0), minimal analysis; screening 3.211, 433 / 835 MiB/s (KLZH2 1 was 3.295, 328) */
    [3]  = {KOLMO_FAST,  0,  1},   /* light, the default: KLZH2 3 with full analysis (0.0.1 "balanced") */
    [4]  = {KOLMO_HC,    6,  1},   /* KLZH2 5 (zstd-scale 6) with hc's planning: smaller and faster than fast -l 6; 4.136, 67 / 713 */
    [5]  = {KOLMO_ECO,   0,  1},   /* balanced: KLZH2 7 (0.0.1 "eco") */
    [6]  = {KOLMO_HC,    16, 1},   /* KLZH2 8 (zstd-scale 16), hc's 16 MiB blocks */
    [7]  = {KOLMO_HC,    0,  1},   /* compact: KLZH2 9 (0.0.1 "hc") */
    [8]  = {KOLMO_MAX,   1,  1},   /* ratio tier, fast variant: BWT for every block (0.0.1 "ratio -l 1") */
    [9]  = {KOLMO_MAX,   0,  1},   /* max: BWT for text, the better of BWT and KLZMA for binary (0.0.1 "ratio") */
    [10] = {KOLMO_ULTRA, 0,  1},   /* ultra: context mixing (0.0.1 "-x") */
};

int kolmo_params_for_level(int level, kolmo_params *p) {
    if (!p || level < KOLMO_LEVEL_MIN || level > KOLMO_LEVEL_ULTRA) return KOLMO_ERR_PARAM;
    p->mode = kolmo_level_table[level].mode;
    p->level = kolmo_level_table[level].level;
    p->transforms = kolmo_level_table[level].transforms;
    return 0;
}

const char *kolmo_strerror(int64_t c) {
    switch (c) {
        case KOLMO_ERR_CORRUPT: return "corrupt or unsupported input";
        case KOLMO_ERR_QUERY: return "no such column, or a pattern that does not compile";
        case KOLMO_ERR_CHECKSUM: return "checksum mismatch (data corrupted)";
        case KOLMO_ERR_DSTSIZE: return "destination buffer too small";
        case KOLMO_ERR_ALLOC: return "out of memory";
        case KOLMO_ERR_CODEC: return "codec error";
        case KOLMO_ERR_DICT: return "dictionary required or mismatched (compressed with a different dictionary)";
        case KOLMO_ERR_IO: return "file I/O error";
        case KOLMO_ERR_LIMIT: return "decoding resource limit exceeded";
        case KOLMO_ERR_PROFILE: return "trained profile required, mismatched or damaged (decode with the profile the file was compressed with)";
        case KOLMO_ERR_TARGET: return "invalid --target or calibration table";
        case KOLMO_ERR_MEMORY: return "memory limit: the frame needs more memory to decode than the limit, or the limit is below the mode's floor";
        case KOLMO_ERR_LEGACY: return "written by an earlier Kolmo (1.x or a release candidate) that used library codecs; this build reads only Kolmo-native frames";
        case KOLMO_ERR_UNSUPPORTED: return "not available in this build: dictionaries and trained profiles need library codecs";
        case KOLMO_ERR_PARAM: return "invalid parameter (mode, level or transforms out of range; levels are 1 to 9, and 10 for ultra)";
        case KOLMO_ERR_RANGE: return "range outside the decoded data";
    }
    return c >= 0 ? "ok" : "unknown error";
}

/* ------------------------------------------------------------------ dictionaries (not available in this build)
 * Dictionaries were applied by the zstd, Brotli and LZ4 coders; with Kolmo's own coders only (container version 12)
 * there are none. The calls stay: training fails with KOLMO_ERR_UNSUPPORTED, and so does every call that is given a
 * dictionary; without one they behave as the plain calls. */

int64_t kolmo_train_dict(const uint8_t *samples, const size_t *sizes, size_t nsamples,
                       uint8_t *dict, size_t dict_cap) {
    (void)samples; (void)sizes; (void)nsamples; (void)dict; (void)dict_cap;
    return KOLMO_ERR_UNSUPPORTED;
}

int64_t kolmo_compress_dict(const uint8_t *src, size_t n, uint8_t *dst, size_t cap,
                          const kolmo_params *p, const void *dict, size_t dictlen) {
    if (dict && dictlen) return KOLMO_ERR_UNSUPPORTED;
    return kolmo_compress(src, n, dst, cap, p);
}

int64_t kolmo_decompress_dict(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, int threads,
                            const void *dict, size_t dictlen) {
    if (dict && dictlen) return KOLMO_ERR_UNSUPPORTED;
    return kolmo_decompress(src, n, dst, cap, threads);
}

int64_t kolmo_compress_from_fd(int fd, size_t n, uint8_t *dst, size_t cap, const kolmo_params *p,
                             const void *dict, size_t dictlen) {
    struct stat st;
    if (dict && dictlen) return KOLMO_ERR_UNSUPPORTED;
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        (uintmax_t)st.st_size < n) return KOLMO_ERR_IO;
    return compress_impl((const uint8_t *)"", fd, n, dst, -1, cap, p);
}

int64_t kolmo_decompress_to_fd(const uint8_t *src, size_t n, int fd, int threads,
                             const void *dict, size_t dictlen) {
    if (dict && dictlen) return KOLMO_ERR_UNSUPPORTED;
    if (fd < 0) return KOLMO_ERR_IO;
    int64_t size = whole_frame(src, n);
    if (size < 0) return size;
    return run_decode(src, -1, n, NULL, fd, threads, 0, 0, 0, NULL);
}

int64_t kolmo_compress_file(int input_fd, int output_fd, size_t n, const kolmo_params *p,
                          const void *dict, size_t dictlen) {
    struct stat st;
    if (dict && dictlen) return KOLMO_ERR_UNSUPPORTED;
    if (output_fd < 0 || fstat(input_fd, &st) || !S_ISREG(st.st_mode) ||
        st.st_size < 0 || (uintmax_t)st.st_size < n) return KOLMO_ERR_IO;
    return compress_impl((const uint8_t *)"", input_fd, n, NULL, output_fd, INT64_MAX, p);
}

/* The header's CRC (FORMAT.md section 5) over an index read in 64 KiB pieces, for an index not read whole: 0 when it
 * matches, KOLMO_ERR_CHECKSUM when it does not */
static int file_index_crc(int fd, const uint8_t *header, size_t index_size) {
    const size_t piece = (size_t)1 << 16;
    uint8_t *buf = malloc(piece);
    if (!buf) return KOLMO_ERR_ALLOC;
    uint32_t c = kolmo_crc32c(0, header, 28); int r = 0;
    for (size_t off = HDR; !r && off < index_size;) {
        size_t k = index_size - off < piece ? index_size - off : piece;
        r = read_block(fd, buf, k, (off_t)off);
        if (!r) { c = kolmo_crc32c(c, buf, k); off += k; }
    }
    free(buf);
    return r ? r : c == get32(header + 28) ? 0 : KOLMO_ERR_CHECKSUM;
}

int64_t kolmo_decompress_file(int input_fd, int output_fd, size_t n, int threads,
                            const void *dict, size_t dictlen) {
    uint8_t header[HDR];
    if (dict && dictlen) return KOLMO_ERR_UNSUPPORTED;
    if (n < HDR) return KOLMO_ERR_CORRUPT;
    struct stat st;
    if (output_fd < 0 || fstat(input_fd, &st) || !S_ISREG(st.st_mode) ||
        st.st_size < 0 || (uintmax_t)st.st_size < n) return KOLMO_ERR_IO;
    if (read_block(input_fd, header, HDR, 0)) return KOLMO_ERR_IO;
    { int v = frame_version_check(header, HDR); if (v) return v; }  /* KOLMO_ERR_LEGACY for frames of earlier versions */
    uint32_t nb = get32(header + 20);
    if (nb > (n - HDR) / IDX) return KOLMO_ERR_CORRUPT;
    size_t index_size = HDR + (size_t)nb * IDX;
    if (header[10] & ~1 || get64(header + 12) > (uint64_t)INT64_MAX) return KOLMO_ERR_CORRUPT;
    /* A frame that no index can get admitted (a declared figure above the limit; with none, the smallest block's floor
     * beside the metadata) is still read and checked first, as the buffer decoder checks it, so a damaged frame reports
     * CHECKSUM or CORRUPT, not MEMORY (phase 4 review, lane A, finding A4). Only an index larger than both the limit
     * and the metadata allowance is not read whole: its CRC is checked in pieces before the frame is refused. */
    uint64_t limit = kmem_limit_of(0), declared = kmem_declared(header[11]);
    int refused = declared ? declared > limit
                           : blk_dec_floor(0) > frame_codec_budget(limit, index_size + frame_offset_bytes(nb));
    if (refused && index_size > limit && index_size > FRAME_METADATA_ALLOWANCE) {
        int c = file_index_crc(input_fd, header, index_size);
        return c ? c : KOLMO_ERR_MEMORY;
    }
    uint8_t *index = malloc(index_size);
    if (!index) return KOLMO_ERR_ALLOC;
    memcpy(index, header, HDR);
    int64_t ret = read_block(input_fd, index + HDR, index_size - HDR, HDR);
    uint64_t orig, end;
    if (!ret) ret = frame_head(index, index_size, &orig, &end);
    if (!ret && end != n) {                                     /* after the last payload: container extensions only */
        uint8_t t[24];
        if (end > n || n - end < 24) ret = KOLMO_ERR_CORRUPT;
        else if (read_block(input_fd, t, 24, (off_t)(n - 24))) ret = KOLMO_ERR_IO;
        else if (memcmp(t, "KEXT", 4) || t[4] != 1 || t[5] || t[6] || t[7] || kolmo_crc32c(0, t, 20) != get32(t + 20) ||
                 get64(t + 12) != n - 24 - end) ret = KOLMO_ERR_CORRUPT;
    }
    if (!ret) ret = run_decode(index, input_fd, n, NULL, output_fd, threads, 0, 0, 0, NULL);
    free(index);
    zs_trim();
    return ret;
}

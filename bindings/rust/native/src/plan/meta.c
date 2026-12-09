/* Metadata: structure read from the input's own headers (docs/METADATA.md).
 *
 * Kolmo infers structure by sampling bytes. Many formats describe themselves: an image header gives its width and depth,
 * a tensor file its tensors' types and offsets, an archive its members, an executable its code and data sections. This
 * file reads those headers, and only those: the decision depends on the input's bytes alone (never on a file name), so
 * the same bytes give the same frame whatever they are called.
 *
 * Every parser here reads untrusted input: offsets and sizes are checked against n before use, counts are capped, and
 * a header that does not parse leaves the input to the sampling analysis (the result is a hint, never required to
 * decode). Nothing here changes the container format: segments only move block boundaries and give each part its own
 * plan, and a packed segment's blocks are stored, as an incompressible block always was.
 *
 *   meta_segments   the input cut into parts with their own plans: tar members (moved from transforms/tar.c), zip and
 *                   NPZ members, ELF code and data sections, safetensors and GGUF tensors; and packed (already
 *                   compressed) content
 *   meta_image8     8-bit image geometry (row bytes, channels, pixel offset) from NPY, PNM/PAM, BMP and TIFF headers
 *   meta_packed     a magic number of compressed content (gzip, xz, zstd, bzip2, PNG, JPEG, ...)
 *   meta_incompressible  the probe that lets a packed block be stored without running its coder */

enum { MK_DATA = 0, MK_PACKED = 1, MK_CODE = 2, MK_HEADER = 3, MK_A64 = 4, MK_TENSOR = 8 };   /* MK_A64: ARM64 code; bits 8-19 of a kind: its page phase */
#define META_MINSEG ((uint64_t)64 << 10)   /* parts shorter than this join the part before them */
/* Element types of tensor parts, from the file's own declaration (safetensors dtype, GGUF type, PyTorch storage class,
 * ONNX data_type, TFLite TensorType), read when the level runs an analysis (the rt flag of the cut; the name is from
 * level 1, where it began): bits 8-15 of an MK_TENSOR kind hold the type, bits 16-18 the offset of the part's first
 * element modulo 8, so that its words can be found from any block start. MD_Q + t: a GGUF quantised block type t
 * (block records, not elements). */
enum { MD_NONE = 0, MD_F32 = 1, MD_F16 = 2, MD_BF16 = 3, MD_F64 = 4, MD_I8 = 5, MD_U8 = 6, MD_I16 = 7, MD_I32 = 8, MD_I64 = 9,
       MD_Q = 64 };
/* the level with the tensor route: level 2 (fast KLZH2, minimal analysis). Level 1 (KLZ) is main's: its decode copies
 * the bytes of float weights (12-20 GB/s on one thread), and the route's entropy-coded planes decoded at 2-6 GB/s,
 * slower than main at the fastest level (weights lane, #133 round 6) */
static inline int meta_tensor_route(const kolmo_params *p) { return p->transforms == 3 && p->mode == KOLMO_FAST; }
/* Level 3 (balanced, full analysis), weights lane #133 round 7: ONNX and TFLite are cut into their tensors as at level 2,
 * and their float parts are marked MK_L3R: plan/parallel.c gives 16-bit parts the level-2 route and 32/64-bit parts the
 * FLOAT graph with level 3's leaves. Main codes these files whole, and level 2's frame was 0.88-0.99 of main's level 3
 * on them, which made level 3 larger than level 2. The float32/64 parts of safetensors (which main cuts by type at
 * every level) are marked MK_L3R | MK_L3P: main's analysis runs first, and its plan is kept when it is a graph; any
 * other plan (records, shuffles, plain) gives way to the FLOAT graph with level 3's leaves. Records were 2.4% larger
 * than that graph on GPT-2 float32 safetensors, which made level 3 1.2% larger than level 2; the FLOAT graph alone was
 * 4 bytes larger than main on float32 holding small integers, where main's analysis picks the graph itself (#133
 * round 8). kw_l3_off: main's level 3 (core/compress.c) */
enum { MK_L3R = 1 << 19, MK_L3P = 1 << 20 };
static _Thread_local int kw_l3_off;
static inline int meta_l3_route(const kolmo_params *p) { return p->transforms == 1 && p->mode == KOLMO_FAST && !kw_l3_off; }
static inline unsigned mt_dtype(uint32_t kind) { return (kind & 0xFF) >= MK_TENSOR ? (kind >> 8) & 0xFF : MD_NONE; }
static inline uint32_t mt_kind_key(uint32_t kind) { return (kind & 0xFF) >= MK_TENSOR ? kind & ~(7u << 16) : kind; }   /* without the head */
static inline unsigned mt_head(uint32_t kind) { return (kind & 0xFF) >= MK_TENSOR ? (kind >> 16) & 7 : 0; }
/* bytes per element of the float types (0: not a float type) */
static inline int mt_float_w(unsigned md) { return md == MD_F32 ? 4 : md == MD_F16 || md == MD_BF16 ? 2 : md == MD_F64 ? 8 : 0; }
static inline int mt_elem_w(unsigned md) {
    return md == MD_F64 || md == MD_I64 ? 8 : md == MD_F32 || md == MD_I32 ? 4 : md == MD_F16 || md == MD_BF16 || md == MD_I16 ? 2 : 1;
}

static inline uint16_t mt_le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t mt_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline uint64_t mt_le64(const uint8_t *p) { return (uint64_t)mt_le32(p) | (uint64_t)mt_le32(p + 4) << 32; }
static inline uint16_t mt_be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static inline uint32_t mt_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* ---- packed content ---- */

/* 1 when s starts with the magic number of compressed content. Formats whose payload is mostly compressed: a stream
 * compressor's frame, or an image / audio / video / archive format that compresses its payload. */
static int meta_packed(const uint8_t *s, size_t n) {
    if (n < 16) return 0;
    if (s[0] == 0x1F && s[1] == 0x8B && s[2] == 8) return 1;                           /* gzip */
    if (!memcmp(s, "\xFD" "7zXZ\0", 6)) return 1;                                      /* xz */
    if (!memcmp(s, "\x28\xB5\x2F\xFD", 4)) return 1;                                   /* zstd */
    if (!memcmp(s, "BZh", 3) && s[3] >= '1' && s[3] <= '9' && !memcmp(s + 4, "\x31\x41\x59\x26\x53\x59", 6)) return 1;   /* bzip2 */
    if (!memcmp(s, "\x04\x22\x4D\x18", 4)) return 1;                                   /* LZ4 frame */
    if (!memcmp(s, "7z\xBC\xAF\x27\x1C", 6)) return 1;                                 /* 7z */
    if (!memcmp(s, "Rar!\x1A\x07", 6)) return 1;                                       /* RAR */
    if (!memcmp(s, "\x89PNG\r\n\x1A\n", 8)) return 1;                                  /* PNG */
    if (s[0] == 0xFF && s[1] == 0xD8 && s[2] == 0xFF) return 1;                         /* JPEG */
    if (!memcmp(s, "RIFF", 4) && !memcmp(s + 8, "WEBP", 4)) return 1;                   /* WebP */
    if (!memcmp(s, "\0\0\0\x0CjXL \r\n\x87\n", 12) || (s[0] == 0xFF && s[1] == 0x0A)) return 1;   /* JPEG XL */
    if (!memcmp(s + 4, "ftyp", 4) && (!memcmp(s + 8, "avif", 4) || !memcmp(s + 8, "heic", 4) || !memcmp(s + 8, "isom", 4)
                                      || !memcmp(s + 8, "mp4", 3) || !memcmp(s + 8, "M4A ", 4) || !memcmp(s + 8, "qt  ", 4))) return 1;   /* ISO media */
    if (!memcmp(s, "fLaC", 4) || !memcmp(s, "OggS", 4)) return 1;                      /* FLAC, Ogg */
    if (!memcmp(s, "ID3", 3) || (s[0] == 0xFF && (s[1] & 0xE0) == 0xE0 && (s[1] & 6))) return 1;   /* MP3 */
    if (!memcmp(s, "\x1A\x45\xDF\xA3", 4)) return 1;                                   /* Matroska / WebM */
    if (!memcmp(s, "%PDF", 4)) return 0;                                               /* PDF: streams compressed, text around: left to sampling */
    return 0;
}

/* A block of packed content is stored without running its coder when it looks incompressible: on every 16 KiB slice
 * of up to 8 spread over the block, the collision entropy -log2(sum p^2) of the bytes is at least 7.8 bits (in integers:
 * 222 * sum c^2 <= SL^2, so the decision is exact on every platform), and the size probe (kprobe_size, KLZH2 level 1;
 * LZ4 before version 12) gains less than 1% (it would find a repeated member). Under the strong coders this skips seconds
 * of work per MB. */
static int meta_incompressible(const uint8_t *s, size_t n) {
    if (n < 4096) return 0;
    const size_t SL = n < 16384 ? n : 16384; const int k = n >= 8 * SL ? 8 : (int)(n / SL);
    for (int q = 0; q < k; q++) {
        const uint8_t *p = s + (k > 1 ? (n - SL) / (size_t)(k - 1) * (size_t)q : 0); uint32_t c[256] = {0};
        for (size_t i = 0; i < SL; i++) c[p[i]]++;
        uint64_t sq = 0; for (int b = 0; b < 256; b++) sq += (uint64_t)c[b] * c[b];
        if (222 * sq > (uint64_t)SL * SL) return 0;
    }
    size_t z = kprobe_size(s, n);
    return z * 100 >= n * 99;
}

/* ---- audio ---- */

/* AIFF (and AIFF-C with 'NONE' or 'twos' compression), 16-bit PCM, mono or stereo: *ch channels, sample frames in
 * [*off, *end). The audio route (codec 19) codes the samples byte-swapped; the frame records it (plan prefix 0, 1). */
static int meta_aiff(const uint8_t *s, size_t n, unsigned *ch, uint64_t *off, uint64_t *end) {
    if (!s || n < 54 || memcmp(s, "FORM", 4) || (memcmp(s + 8, "AIFF", 4) && memcmp(s + 8, "AIFC", 4))) return 0;
    const int aifc = s[11] == 'C'; uint64_t p = 12, frames = 0, doff = 0, dlen = 0; unsigned c = 0, bits = 0; int comm = 0;
    while (p + 8 <= n) {
        uint64_t l = mt_be32(s + p + 4); if (l > n - p - 8) l = n - p - 8;   /* a chunk may claim more than the file holds */
        if (!memcmp(s + p, "COMM", 4) && l >= 18) {
            c = mt_be16(s + p + 8); frames = mt_be32(s + p + 10); bits = mt_be16(s + p + 14); comm = 1;
            if (aifc && (l < 22 || (memcmp(s + p + 26, "NONE", 4) && memcmp(s + p + 26, "twos", 4)))) return 0;
        } else if (!memcmp(s + p, "SSND", 4) && l >= 8) { doff = p + 16 + mt_be32(s + p + 8); dlen = l - 8; if (doff > p + 8 + l) return 0; dlen = p + 8 + l - doff; }
        p += 8 + l + (l & 1);
    }
    if (!comm || !doff || bits != 16 || (c != 1 && c != 2) || !frames || frames > dlen / (2 * c)) return 0;
    *ch = c; *off = doff; *end = doff + frames * 2 * c;
    return 1;
}

/* ---- 8-bit image geometry ---- */

/* PNM / PAM header token: skips whitespace and # comments, reads a decimal number; 0 on error */
static size_t mt_pnm_num(const uint8_t *s, size_t n, size_t *i, uint64_t *v) {
    while (*i < n) {
        if (s[*i] == '#') { while (*i < n && s[*i] != '\n') (*i)++; }
        else if (s[*i] == ' ' || s[*i] == '\t' || s[*i] == '\r' || s[*i] == '\n') (*i)++;
        else break;
    }
    uint64_t x = 0; size_t d = 0;
    while (*i < n && s[*i] >= '0' && s[*i] <= '9' && d < 10) { x = x * 10 + (uint64_t)(s[*i] - '0'); (*i)++; d++; }
    *v = x; return d;
}

/* Geometry of an 8-bit image stored row by row without compression, from its header: *W row bytes (width x channels,
 * with the row padding of BMP), *C bytes per pixel (1, 3 or 4; 2 for grey + alpha), *h the offset of the first pixel.
 * Returns 0 for anything else (16-bit samples go to the IMG16 trial, palettes, compression, planar TIFF). */
static int meta_image8(const uint8_t *s, size_t n, size_t *W, unsigned *C, size_t *h) {
    if (!s || n < 64) return 0;
    uint64_t w = 0, ht = 0, c = 0, off = 0, stride = 0;
    if (!memcmp(s, "\x93NUMPY", 6)) {                         /* NPY uint8, C order, shape (H, W) or (H, W, C) */
        size_t hl = s[6] == 1 ? 10 + (size_t)mt_le16(s + 8) : 12 + (size_t)mt_le32(s + 8);
        if (hl > n) return 0;
        const uint8_t *d = memmem(s, hl, "'descr': '", 10), *sh = memmem(s, hl, "'shape': (", 10);
        if (!d || !sh || d + 13 > s + hl || d[11] != 'u' || d[12] != '1' || memmem(s, hl, "'fortran_order': True", 21)) return 0;
        uint64_t dims[4]; int nd = 0; const uint8_t *q = sh + 10;
        while (q < s + hl && *q != ')' && nd < 4) { while (q < s + hl && (*q == ' ' || *q == ',')) q++; if (q >= s + hl || *q == ')') break; uint64_t v = 0; int dg = 0; while (q < s + hl && *q >= '0' && *q <= '9' && dg < 18) { v = v * 10 + (uint64_t)(*q++ - '0'); dg++; } if (!dg) return 0; dims[nd++] = v; }
        if (nd == 2) { w = dims[1]; c = 1; } else if (nd == 3 && dims[2] >= 1 && dims[2] <= 4) { w = dims[1]; c = dims[2]; } else return 0;
        off = hl; stride = w * c; ht = (n - off) / (stride ? stride : 1);
    } else if (s[0] == 'P' && (s[1] == '5' || s[1] == '6')) {   /* binary PGM / PPM, maxval < 256 */
        size_t i = 2; uint64_t mv = 0;
        if (s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n' && s[i] != '#') return 0;
        if (!mt_pnm_num(s, n, &i, &w) || !mt_pnm_num(s, n, &i, &ht) || !mt_pnm_num(s, n, &i, &mv)) return 0;
        if (i >= n || (s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n') || mv == 0 || mv > 255) return 0;
        c = s[1] == '6' ? 3 : 1; off = i + 1; stride = w * c;
    } else if (!memcmp(s, "P7\n", 3)) {                         /* PAM */
        const uint8_t *e = memmem(s, n < 1024 ? n : 1024, "ENDHDR\n", 7); if (!e) return 0;
        size_t hl = (size_t)(e - s) + 7, i; uint64_t mv = 0;
        const uint8_t *k;
        if ((k = memmem(s, hl, "WIDTH ", 6))) { i = (size_t)(k - s) + 6; mt_pnm_num(s, hl, &i, &w); }
        if ((k = memmem(s, hl, "HEIGHT ", 7))) { i = (size_t)(k - s) + 7; mt_pnm_num(s, hl, &i, &ht); }
        if ((k = memmem(s, hl, "DEPTH ", 6))) { i = (size_t)(k - s) + 6; mt_pnm_num(s, hl, &i, &c); }
        if ((k = memmem(s, hl, "MAXVAL ", 7))) { i = (size_t)(k - s) + 7; mt_pnm_num(s, hl, &i, &mv); }
        if (mv == 0 || mv > 255 || c < 1 || c > 4) return 0;
        off = hl; stride = w * c;
    } else if (s[0] == 'B' && s[1] == 'M' && n >= 54) {          /* BMP, BITMAPINFOHEADER or later, BI_RGB / BI_BITFIELDS */
        uint32_t po = mt_le32(s + 10), hs = mt_le32(s + 14);
        if (hs < 40 || hs > 256 || 14 + (uint64_t)hs > n) return 0;
        int32_t bw = (int32_t)mt_le32(s + 18), bh = (int32_t)mt_le32(s + 22); uint16_t planes = mt_le16(s + 26), bpp = mt_le16(s + 28);
        uint32_t comp = mt_le32(s + 30);
        if (planes != 1 || bw <= 0 || bh == 0 || bh == INT32_MIN || (bpp != 8 && bpp != 24 && bpp != 32) || (comp != 0 && !(comp == 3 && bpp == 32))) return 0;
        w = (uint64_t)bw; ht = (uint64_t)(bh < 0 ? -(int64_t)bh : bh); c = bpp / 8; off = po;
        stride = (w * c + 3) / 4 * 4;                            /* rows are padded to 4 bytes */
    } else if ((!memcmp(s, "II*\0", 4) || !memcmp(s, "MM\0*", 4))) {   /* baseline TIFF, one IFD: uncompressed, chunky, 8 bits */
        const int be = s[0] == 'M';
        #define T16(p) (be ? mt_be16(p) : mt_le16(p))
        #define T32(p) (be ? mt_be32(p) : mt_le32(p))
        uint64_t ifd = T32(s + 4); if (ifd + 2 > n) return 0;
        unsigned ne = T16(s + ifd); if (ifd + 2 + 12 * (uint64_t)ne > n || ne > 512) return 0;
        uint64_t comp = 1, planar = 1, bps = 0, nso = 0, so = 0; int sotype = 0;
        for (unsigned k = 0; k < ne; k++) {
            const uint8_t *e = s + ifd + 2 + 12 * (uint64_t)k; unsigned tag = T16(e), ty = T16(e + 2); uint64_t cnt = T32(e + 4);
            if (ty != 3 && ty != 4) continue;
            uint64_t v = ty == 3 ? T16(e + 8) : T32(e + 8);      /* the value, or for SHORTs that do not fit, an offset */
            if (tag == 258 && ty == 3 && cnt > 2) { uint64_t vo = T32(e + 8); if (vo > n - 2) return 0; v = T16(s + vo); }
            switch (tag) {
                case 256: w = v; break; case 257: ht = v; break; case 258: bps = v; break; case 259: comp = v; break;
                case 277: c = v; break; case 284: planar = v; break;
                case 273: nso = cnt; sotype = (int)ty; so = cnt == 1 ? v : T32(e + 8); break;
            }
        }
        if (comp != 1 || bps != 8 || planar != 1 || c < 1 || c > 4 || !nso || nso > n) return 0;
        stride = w * c;
        if (nso == 1) off = so;                                   /* one strip: its offset */
        else {                                                    /* several strips: the first offset (they follow each other in */
            const unsigned es = sotype == 3 ? 2 : 4;              /* the files that matter; otherwise the trial scores it worse) */
            if (so > n || nso * es > n - so) return 0;
            off = sotype == 3 ? T16(s + so) : T32(s + so);
        }
        #undef T16
        #undef T32
    } else return 0;
    if (!w || !c || stride < 2 || stride > ((uint64_t)1 << 24) || off >= n || ht < 4 || (n - off) / stride < 4) return 0;
    *W = (size_t)stride; *C = (unsigned)c; *h = (size_t)off;
    return 1;
}

/* ---- segments ---- */

typedef struct { uint64_t *ss, *se; uint32_t *kind; uint32_t k, maxs; size_t exemin; int rt; } mt_segs;   /* kind: MK_* | phase << 8 (MK_A64) or
                                                                                                      * | dtype << 8 | head << 16 (tensors, rt only);
                                                                                                      * exemin: least executable size cut into parts; rt: 1 level 2 (tensor route), 2 levels 4-7, 3 ultra, 4 levels 8-9, 5 level 3; 0 level 1 and no analysis (as main) */
/* append part [a, b) of a kind; a part shorter than META_MINSEG, or one that may join and has the previous part's
 * kind, extends the previous part. Parts must come in order; a gap becomes a data part. */
typedef struct { uint64_t a, b; uint8_t kind, md; uint16_t nl; uint64_t nm; } mt_part;   /* md: element type (MD_*); zip: name s[nm, nm+nl) */
static void mt_heads(mt_segs *g, const mt_part *P, size_t np);
static void mt_emit(mt_segs *g, uint64_t a, uint64_t b, uint32_t kind, int join) {
    if (b <= a) return;
    if (g->k && a > g->se[g->k - 1]) mt_emit(g, g->se[g->k - 1], a, MK_DATA, 1);
    if (g->k && a < g->se[g->k - 1]) return;                   /* overlap: ignored (the caller keeps order) */
    if (g->k && (b - a < META_MINSEG || (join && g->kind[g->k - 1] == kind) || g->k + 1 >= g->maxs)) { g->se[g->k - 1] = b; return; }
    if (g->k && g->se[g->k - 1] - g->ss[g->k - 1] < META_MINSEG && (g->kind[g->k - 1] & 0xFF) != MK_HEADER) {   /* a short part before: joins this one */
        g->se[g->k - 1] = b; g->kind[g->k - 1] = kind; return;
    }
    g->ss[g->k] = a; g->se[g->k] = b; g->kind[g->k] = kind; g->k++;
}

/* tar (ustar): regular-file members of at least 1 MiB become their own segments, and so do members of at least
 * 64 KiB whose header Kolmo reads (an image, NPY, WAV, an executable, a tensor file, a zip, packed content: their
 * part then starts at that header). Such a member is cut further by its own format (sections, tensors, members). The
 * rest between them is one segment, as in rc2. */
static int mt_nested(const uint8_t *s, size_t n, mt_segs *g);
static int mt_known(const uint8_t *s, size_t n) {
    size_t w, h; unsigned c;
    return meta_packed(s, n) || meta_image8(s, n, &w, &c, &h) || (n >= 16 && (!memcmp(s, "\x93NUMPY", 6) || !memcmp(s, "\x7F" "ELF", 4)
        || !memcmp(s, "GGUF", 4) || !memcmp(s, "PK\3\4", 4) || mt_le32(s) == 0xFEEDFACFu || mt_be32(s) == 0xCAFEBABEu || (s[0] == 'M' && s[1] == 'Z') || (!memcmp(s, "RIFF", 4) && !memcmp(s + 8, "WAVE", 4)) || (s[8] == '{' && mt_le64(s) < n)));
}
static int mt_tar(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < 1024 || memcmp(s + 257, "ustar", 5)) return 0;
    size_t off = 0, last = 0;
    while (off + 512 <= n && g->k + 2 < g->maxs) {
        const uint8_t *h = s + off; int zero = 1; for (int i = 0; i < 512 && zero; i++) zero = !h[i];
        if (zero) break;
        if (h[124] & 0x80) break;
        uint64_t size = 0; int ok = 1;
        for (int i = 124; i < 136; i++) { uint8_t c = h[i]; if (c == 0 || c == ' ') continue; if (c < '0' || c > '7') { ok = 0; break; } size = size * 8 + (c - '0'); }
        if (!ok || size > n || off + 512 + size > n) break;
        const uint8_t *m = s + off + 512; const int reg = h[156] == '0' || h[156] == 0;
        const int known = reg && size >= META_MINSEG && mt_known(m, size);
        if (reg && (size >= (1u << 20) || known)) {
            if (off + 512 > last) { g->ss[g->k] = last; g->se[g->k] = off + 512; g->kind[g->k] = MK_DATA; g->k++; }
            uint32_t k0 = g->k; mt_segs t = {g->ss + k0, g->se + k0, g->kind + k0, 0, g->maxs - k0 - 1, g->exemin, g->rt};
            if (known && t.maxs >= 4 && mt_nested(m, size, &t) && t.k) {     /* the member cut by its own format */
                t.se[t.k - 1] = size;
                for (uint32_t i = 0; i < t.k; i++) { t.ss[i] += off + 512; t.se[i] += off + 512; }
                g->k += t.k;
            } else { g->ss[g->k] = off + 512; g->se[g->k] = off + 512 + size; g->kind[g->k] = meta_packed(m, size) ? MK_PACKED : MK_DATA; g->k++; }
            last = off + 512 + size;
        }
        off += 512 + (size + 511) / 512 * 512;
    }
    if (last < n || g->k == 0) { g->ss[g->k] = last; g->se[g->k] = n; g->kind[g->k] = MK_DATA; g->k++; }
    return 1;
}

/* PyTorch checkpoints (torch.save since 1.6: .pt, .pth, .ckpt, pytorch_model.bin) are zip files whose data.pkl
 * pickles the state dict and whose data/<key> members hold the tensors' storages. The pickle is read, never run: its
 * opcodes drive a small stack of values that tracks only strings, storage classes (a GLOBAL torch <Type>Storage) and
 * tuples, enough to see each persistent id ('storage', <class>, '<key>', ...) and so the element type of every
 * storage. Anything else is an opaque value; an opcode it does not know ends the read (the members keep the plain
 * zip cut). Stack, memo and records are capped; every length is checked against the pickle's size. */
typedef struct { uint8_t t, md; uint32_t a, b; } mt_pv;   /* t: 0 other, 1 mark, 2 string [a, a+b), 3 storage class md,
                                                           * 4 persistent id: key [a, a+b), class md */
typedef struct { uint32_t a, b; uint8_t md; } mt_pkey;    /* a storage: key p[a, a+b), element type */
static unsigned mt_storage_md(const uint8_t *nm, size_t l) {
    static const struct { const char *s; uint8_t md; } T[] = {{"FloatStorage", MD_F32}, {"HalfStorage", MD_F16},
        {"BFloat16Storage", MD_BF16}, {"DoubleStorage", MD_F64}, {"CharStorage", MD_I8}, {"ByteStorage", MD_U8}, {"BoolStorage", MD_U8},
        {"ShortStorage", MD_I16}, {"IntStorage", MD_I32}, {"LongStorage", MD_I64}};
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (strlen(T[i].s) == l && !memcmp(T[i].s, nm, l)) return T[i].md;
    return MD_NONE;
}
#define MT_PK_MAXST 4096
#define MT_PK_MAXMEMO ((uint64_t)1 << 20)
/* the storages (key, element type) of a pickle into K[0..maxk); returns their count, 0 when the pickle does not read */
static size_t mt_pickle(const uint8_t *p, size_t n, mt_pkey *K, size_t maxk) {
    mt_pv *st = malloc(MT_PK_MAXST * sizeof *st), *memo = NULL; uint8_t *mset = NULL;
    size_t sp = 0, nk = 0, i = 0, mcap = 0, mlen = 0; int ok = 0;
    const mt_pv OTHER = {0, 0, 0, 0};
    if (!st || n > UINT32_MAX) goto end;
#define PK_NEED(k) do { if ((uint64_t)(k) > n - i) goto end; } while (0)
#define PK_PUSH(v) do { if (sp >= MT_PK_MAXST) goto end; st[sp++] = (v); } while (0)
#define PK_POP(k) do { if (sp < (size_t)(k)) goto end; sp -= (k); } while (0)
#define PK_TOMARK() do { size_t m_ = sp; while (m_ && st[m_ - 1].t != 1) m_--; if (!m_) goto end; sp = m_ - 1; } while (0)
    while (i < n) {
        const uint8_t op = p[i++]; uint64_t L = 0;
        switch (op) {
            case 0x80: PK_NEED(1); i += 1; break;                                 /* PROTO */
            case 0x95: PK_NEED(8); i += 8; break;                                 /* FRAME */
            case '.': ok = 1; goto end;                                           /* STOP */
            case '(': PK_PUSH(((mt_pv){1, 0, 0, 0})); break;                      /* MARK */
            case '0': PK_POP(1); break;                                           /* POP */
            case '1': PK_TOMARK(); break;                                         /* POP_MARK */
            case '2': { if (!sp) goto end; const mt_pv d_ = st[sp - 1]; PK_PUSH(d_); break; }             /* DUP */
            case 'J': PK_NEED(4); i += 4; PK_PUSH(OTHER); break;                  /* BININT */
            case 'K': PK_NEED(1); i += 1; PK_PUSH(OTHER); break;                  /* BININT1 */
            case 'M': PK_NEED(2); i += 2; PK_PUSH(OTHER); break;                  /* BININT2 */
            case 'G': PK_NEED(8); i += 8; PK_PUSH(OTHER); break;                  /* BINFLOAT */
            case 0x8a: PK_NEED(1); L = p[i]; i += 1; PK_NEED(L); i += (size_t)L; PK_PUSH(OTHER); break;          /* LONG1 */
            case 0x8b: PK_NEED(4); L = mt_le32(p + i); i += 4; PK_NEED(L); i += (size_t)L; PK_PUSH(OTHER); break; /* LONG4 */
            case 'N': case 0x88: case 0x89: case ')': case ']': case '}': case 0x8f: case 0x97: PK_PUSH(OTHER); break;
            case 0x98: break;                                                     /* READONLY_BUFFER */
            case 'I': case 'L': case 'F': case 'S': case 'V': case 'P': case 'g': case 'p': {   /* a text argument to a newline */
                const uint8_t *e = memchr(p + i, '\n', n - i); if (!e) goto end;
                const size_t a = i; i = (size_t)(e - p) + 1;
                if (op == 'p' || op == 'g') {                                     /* PUT, GET */
                    uint64_t k = 0; if (i - a < 2) goto end;
                    for (size_t t = a; t + 1 < i; t++) { if (p[t] < '0' || p[t] > '9' || k >= MT_PK_MAXMEMO) goto end; k = k * 10 + (p[t] - '0'); }
                    L = k; if (op == 'p') goto put; goto get;
                }
                if (op == 'S' && i - a >= 3 && (p[a] == '\'' || p[a] == '"')) PK_PUSH(((mt_pv){2, 0, (uint32_t)a + 1, (uint32_t)(i - a - 3)}));
                else if (op == 'V') PK_PUSH(((mt_pv){2, 0, (uint32_t)a, (uint32_t)(i - a - 1)}));
                else PK_PUSH(OTHER);
                break;
            }
            case 'X': case 'T': case 'B': PK_NEED(4); L = mt_le32(p + i); i += 4; goto str;      /* BINUNICODE, BINSTRING, BINBYTES */
            case 0x8c: case 'U': case 'C': PK_NEED(1); L = p[i]; i += 1; goto str;               /* SHORT_BINUNICODE, _BINSTRING, _BINBYTES */
            case 0x8d: case 0x8e: case 0x96: PK_NEED(8); L = mt_le64(p + i); i += 8; goto str;   /* BINUNICODE8, BINBYTES8, BYTEARRAY8 */
            str: PK_NEED(L); PK_PUSH(((mt_pv){2, 0, (uint32_t)i, (uint32_t)L})); i += (size_t)L; break;
            case 0x85: case 0x86: case 0x87: case 't': {                          /* TUPLE1-3, TUPLE */
                size_t b0;
                if (op == 't') { size_t m = sp; while (m && st[m - 1].t != 1) m--; if (!m) goto end; b0 = m; }
                else { const size_t k = (size_t)(op - 0x84); if (sp < k) goto end; b0 = sp - k; }
                mt_pv v = OTHER;                                                  /* ('storage', <class>, '<key>', ...) */
                if (sp - b0 >= 3 && st[b0].t == 2 && st[b0].b == 7 && !memcmp(p + st[b0].a, "storage", 7) && st[b0 + 1].t == 3 && st[b0 + 2].t == 2)
                    v = (mt_pv){4, st[b0 + 1].md, st[b0 + 2].a, st[b0 + 2].b};
                sp = op == 't' ? b0 - 1 : b0; PK_PUSH(v); break;
            }
            case 'l': case 'd': case 0x91: case 'o': PK_TOMARK(); PK_PUSH(OTHER); break;           /* LIST, DICT, FROZENSET, OBJ */
            case 'a': case 'b': PK_POP(1); break;                                 /* APPEND, BUILD */
            case 's': PK_POP(2); break;                                           /* SETITEM */
            case 'e': case 'u': case 0x90: PK_TOMARK(); break;                    /* APPENDS, SETITEMS, ADDITEMS */
            case 'R': case 0x81: PK_POP(2); PK_PUSH(OTHER); break;                /* REDUCE, NEWOBJ */
            case 0x92: PK_POP(3); PK_PUSH(OTHER); break;                          /* NEWOBJ_EX */
            case 'c': case 'i': {                                                 /* GLOBAL, INST: module \n name \n */
                const uint8_t *e1 = memchr(p + i, '\n', n - i); if (!e1) goto end;
                const uint8_t *nm = e1 + 1; if (nm >= p + n) goto end;
                const uint8_t *e2 = memchr(nm, '\n', n - (size_t)(nm - p)); if (!e2) goto end;
                const size_t ml = (size_t)(e1 - (p + i)), nl = (size_t)(e2 - nm);
                const unsigned md = ml == 5 && !memcmp(p + i, "torch", 5) ? mt_storage_md(nm, nl) : MD_NONE;
                i = (size_t)(e2 - p) + 1;
                if (op == 'i') { PK_TOMARK(); PK_PUSH(OTHER); }
                else PK_PUSH(md ? ((mt_pv){3, (uint8_t)md, 0, 0}) : OTHER);
                break;
            }
            case 0x93: {                                                          /* STACK_GLOBAL: module, name */
                if (sp < 2) goto end;
                const mt_pv m = st[sp - 2], nm = st[sp - 1]; sp -= 2;
                const unsigned md = m.t == 2 && nm.t == 2 && m.b == 5 && !memcmp(p + m.a, "torch", 5) ? mt_storage_md(p + nm.a, nm.b) : MD_NONE;
                PK_PUSH(md ? ((mt_pv){3, (uint8_t)md, 0, 0}) : OTHER); break;
            }
            case 'Q':                                                             /* BINPERSID */
                if (!sp) goto end;
                if (st[sp - 1].t == 4 && nk < maxk) { K[nk].a = st[sp - 1].a; K[nk].b = st[sp - 1].b; K[nk].md = st[sp - 1].md; nk++; }
                st[sp - 1] = OTHER; break;
            case 'q': PK_NEED(1); L = p[i]; i += 1; goto put;                     /* BINPUT */
            case 'r': PK_NEED(4); L = mt_le32(p + i); i += 4; goto put;           /* LONG_BINPUT */
            case 0x94: L = mlen; goto put;                                        /* MEMOIZE: the next index */
            put:
                if (!sp || L >= MT_PK_MAXMEMO) goto end;
                if (L >= mcap) {
                    size_t c = mcap ? mcap : 256; while (c <= L) c *= 2;
                    mt_pv *M = realloc(memo, c * sizeof *M); if (!M) goto end; memo = M;
                    uint8_t *S = realloc(mset, c); if (!S) goto end; mset = S;
                    memset(mset + mcap, 0, c - mcap); mcap = c;
                }
                if (!mset[L]) { mset[L] = 1; mlen++; }
                memo[L] = st[sp - 1];
                break;
            case 'h': PK_NEED(1); L = p[i]; i += 1; goto get;                     /* BINGET */
            case 'j': PK_NEED(4); L = mt_le32(p + i); i += 4; goto get;           /* LONG_BINGET */
            get: if (L >= mcap || !mset[L]) goto end; PK_PUSH(memo[L]); break;
            case 0x82: PK_NEED(1); i += 1; PK_PUSH(OTHER); break;                 /* EXT1, EXT2, EXT4 */
            case 0x83: PK_NEED(2); i += 2; PK_PUSH(OTHER); break;
            case 0x84: PK_NEED(4); i += 4; PK_PUSH(OTHER); break;
            default: goto end;
        }
    }
end:
#undef PK_NEED
#undef PK_PUSH
#undef PK_POP
#undef PK_TOMARK
    free(st); free(memo); free(mset);
    return ok ? nk : 0;
}
/* a key's slot in an open-addressed table of 2^bits entries (FNV-1a), holding indices + 1 into K; 0 empty */
static uint32_t mt_pk_hash(const uint8_t *k, size_t l) { uint32_t h = 2166136261u; for (size_t i = 0; i < l; i++) h = (h ^ k[i]) * 16777619u; return h; }
static int mt_pk_find(const uint8_t *p, const mt_pkey *K, const uint32_t *H, unsigned bits, const uint8_t *k, size_t l) {
    const uint32_t m = (1u << bits) - 1;
    for (uint32_t h = mt_pk_hash(k, l) & m;; h = (h + 1) & m) {
        if (!H[h]) return -1;
        const mt_pkey *e = &K[H[h] - 1];
        if (e->b == l && !memcmp(p + e->a, k, l)) return (int)(H[h] - 1);
    }
}

/* level 2: a PyTorch checkpoint's storages: the stored members <prefix>data/<key> named in <prefix>data.pkl take their
 * element type (P[i].md; the others are left as they are) */
static void mt_torch(const uint8_t *s, mt_part *P, size_t np) {
    size_t k = 0;
    for (; k < np; k++) if (P[k].md == 0xFF && P[k].nl >= 8 && !memcmp(s + P[k].nm + P[k].nl - 8, "data.pkl", 8)
                            && (P[k].nl == 8 || s[P[k].nm + P[k].nl - 9] == '/')) break;
    if (k == np || P[k].b - P[k].a > ((uint64_t)64 << 20)) return;
    const uint8_t *pk = s + P[k].a; const size_t pre = P[k].nl - 8;
    mt_pkey *K = malloc(np * sizeof *K); size_t nk = K ? mt_pickle(pk, (size_t)(P[k].b - P[k].a), K, np) : 0;
    unsigned bits = 1; while ((1u << bits) < 2 * nk) bits++;
    uint32_t *H = nk ? calloc((size_t)1 << bits, sizeof *H) : NULL;
    if (H) {
        for (size_t j = 0; j < nk; j++) {
            uint32_t m = (1u << bits) - 1, h = mt_pk_hash(pk + K[j].a, K[j].b) & m;
            if (mt_pk_find(pk, K, H, bits, pk + K[j].a, K[j].b) >= 0) continue;     /* a key seen twice: the first stands */
            while (H[h]) h = (h + 1) & m;
            H[h] = (uint32_t)j + 1;
        }
        for (size_t i = 0; i < np; i++) {
            const uint8_t *nm = s + P[i].nm; const size_t nl = P[i].nl;
            if (P[i].md != 0xFF || nl <= pre + 5 || memcmp(nm, s + P[k].nm, pre) || memcmp(nm + pre, "data/", 5)) continue;
            int j = mt_pk_find(pk, K, H, bits, nm + pre + 5, nl - pre - 5);
            if (j >= 0 && K[j].md) P[i].md = K[j].md;
        }
    }
    free(H); free(K);
}

/* zip (and NPZ): members from the central directory; stored members are parts with their own plans (an NPY member
 * then starts its part, so its header gives the array's type and shape), compressed members are packed parts */
static int mt_part_cmp(const void *x, const void *y) { const mt_part *p = x, *q = y; return p->a < q->a ? -1 : p->a > q->a; }
static int mt_zip(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < 22 + 30 || memcmp(s, "PK\3\4", 4)) return 0;
    size_t lim = n > 65557 ? n - 65557 : 0, e = n - 22; int found = 0;
    for (;; e--) { if (!memcmp(s + e, "PK\5\6", 4)) { found = 1; break; } if (e == lim) break; }
    if (!found) return 0;
    uint64_t cnt = mt_le16(s + e + 10), cdsz = mt_le32(s + e + 12), cdoff = mt_le32(s + e + 16);
    if (cdoff == 0xFFFFFFFFu || cnt == 0xFFFF) {                 /* zip64 end record, through its locator */
        if (e < 20 || memcmp(s + e - 20, "PK\6\7", 4)) return 0;
        uint64_t z = mt_le64(s + e - 20 + 8); if (z > n - 56 || memcmp(s + z, "PK\6\6", 4)) return 0;
        cnt = mt_le64(s + z + 32); cdsz = mt_le64(s + z + 40); cdoff = mt_le64(s + z + 48);
    }
    if (cdoff > n || cdsz > n - cdoff || cnt == 0 || cnt > 65536) return 0;
    mt_part *P = malloc(cnt * sizeof *P); if (!P) return 0;
    size_t np = 0, p = cdoff;
    for (uint64_t i = 0; i < cnt; i++) {
        if (p + 46 > cdoff + cdsz || memcmp(s + p, "PK\1\2", 4)) break;
        unsigned method = mt_le16(s + p + 10), nl = mt_le16(s + p + 28), xl = mt_le16(s + p + 30), cl = mt_le16(s + p + 32);
        uint64_t csz = mt_le32(s + p + 20), usz = mt_le32(s + p + 24), lo = mt_le32(s + p + 42);
        if (p + 46 + (uint64_t)nl + xl + cl > cdoff + cdsz) break;
        for (size_t x = p + 46 + nl, xe = x + xl; x + 4 <= xe; ) {   /* zip64 extra field: the 0xFFFFFFFF sizes in order */
            unsigned id = mt_le16(s + x), sz = mt_le16(s + x + 2); if (x + 4 + sz > xe) break;
            if (id == 1) { size_t q = x + 4, qe = q + sz;
                if (usz == 0xFFFFFFFFu && q + 8 <= qe) { usz = mt_le64(s + q); q += 8; }
                if (csz == 0xFFFFFFFFu && q + 8 <= qe) { csz = mt_le64(s + q); q += 8; }
                if (lo == 0xFFFFFFFFu && q + 8 <= qe) { lo = mt_le64(s + q); q += 8; } }
            x += 4 + sz;
        }
        p += 46 + (size_t)nl + xl + cl;
        if (lo > n - 30 || memcmp(s + lo, "PK\3\4", 4)) continue;
        uint64_t d = lo + 30 + (uint64_t)mt_le16(s + lo + 26) + mt_le16(s + lo + 28);
        if (d > n || csz > n - d || !csz) continue;
        P[np].a = d; P[np].b = d + csz; P[np].kind = method == 0 ? (meta_packed(s + d, csz) ? MK_PACKED : MK_DATA) : MK_PACKED;
        P[np].md = method == 0 ? 0xFF : 0; P[np].nm = p - cl - xl - nl; P[np].nl = (uint16_t)nl; np++;   /* md 0xFF: stored, type not yet known */
    }
    if (g->rt == 1) mt_torch(s, P, np);   /* level 2 (at 3 and up the plain member cut measured 0.1-0.7% smaller, with the float graph too) */
    for (size_t i = 0; i < np; i++) if (P[i].md == 0xFF || !mt_float_w(P[i].md)) P[i].md = 0;   /* floats only, as the route: other storages stay plain members, as main has them */
    qsort(P, np, sizeof *P, mt_part_cmp);
    int any = 0;
    for (size_t i = 0; i < np; i++) {
        if (P[i].b - P[i].a < META_MINSEG) continue;             /* small members stay with the headers around them */
        if (g->k && P[i].a < g->se[g->k - 1]) continue;
        mt_emit(g, g->k ? g->se[g->k - 1] : 0, P[i].a, MK_HEADER, 1);
        const uint32_t kd = P[i].md ? (uint32_t)(MK_TENSOR + P[i].md) | (uint32_t)P[i].md << 8 : P[i].kind;
        mt_emit(g, P[i].a, P[i].b, kd, P[i].kind == MK_PACKED || P[i].md);
        any = 1;
    }
    if (!any) { free(P); g->k = 0; return 0; }
    mt_emit(g, g->se[g->k - 1], n, MK_HEADER, 1);
    mt_heads(g, P, np);
    free(P);
    return 1;
}

/* Executables: code sections and the rest as separate parts, so a branch transform is chosen for the code alone and
 * the data (read-only data, unwind tables, symbols) gets its own plan. x86 code is left to the planner's call/jump
 * trial; ARM64 code (MK_A64) takes the ARM64 branch transform, with its page phase (offset modulo 4096 in the
 * executable, which the loader maps page-aligned) in bits 8-19 of the kind. */
static int mt_code_parts(const uint8_t *s, size_t n, mt_segs *g, mt_part *P, size_t np, uint32_t ck) {
    (void)s; qsort(P, np, sizeof *P, mt_part_cmp);
    uint64_t pos = 0;
    for (size_t i = 0; i < np; i++) {
        if (P[i].a < pos) continue;
        mt_emit(g, pos, P[i].a, MK_DATA, 1); mt_emit(g, P[i].a, P[i].b, ck, 1); pos = P[i].b;
    }
    if (!np) return 0;
    mt_emit(g, pos, n, MK_DATA, 1);
    for (uint32_t i = 0; i < g->k; i++) if ((g->kind[i] & 0xFF) == MK_A64) g->kind[i] = MK_A64 | (uint32_t)(g->ss[i] & 0xFFF) << 8;
    return g->k > 1 || (g->k == 1 && (g->kind[0] & 0xFF) == MK_A64);
}
/* ELF, 32 and 64-bit little-endian: sections with SHF_EXECINSTR */
static int mt_elf(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < g->exemin || memcmp(s, "\x7F" "ELF", 4) || s[5] != 1 || (s[4] != 1 && s[4] != 2)) return 0;
    const int is64 = s[4] == 2; const unsigned mach = mt_le16(s + 18);
    uint64_t shoff = is64 ? mt_le64(s + 0x28) : mt_le32(s + 0x20);
    unsigned shes = mt_le16(s + (is64 ? 0x3A : 0x2E)), shn = mt_le16(s + (is64 ? 0x3C : 0x30));
    if (shes != (is64 ? 64u : 40u) || !shn || shn > 4096 || shoff > n || (uint64_t)shn * shes > n - shoff) return 0;
    mt_part *P = malloc(shn * sizeof *P); if (!P) return 0; size_t np = 0;
    for (unsigned i = 0; i < shn; i++) {
        const uint8_t *h = s + shoff + (uint64_t)i * shes;
        uint32_t ty = mt_le32(h + 4); uint64_t fl = is64 ? mt_le64(h + 8) : mt_le32(h + 8);
        uint64_t off = is64 ? mt_le64(h + 0x18) : mt_le32(h + 0x10), sz = is64 ? mt_le64(h + 0x20) : mt_le32(h + 0x14);
        if (ty == 8 || !sz || off > n || sz > n - off || !(fl & 4)) continue;   /* NOBITS, empty, outside, or not code */
        P[np].a = off; P[np].b = off + sz; np++;
    }
    int r = mt_code_parts(s, n, g, P, np, mach == 183 ? MK_A64 : MK_CODE);   /* EM_AARCH64 */
    free(P); return r;
}
/* Mach-O 64-bit (thin): sections of LC_SEGMENT_64 commands with S_ATTR_PURE_INSTRUCTIONS or S_ATTR_SOME_INSTRUCTIONS */
static int mt_macho(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < g->exemin || mt_le32(s) != 0xFEEDFACFu) return 0;
    const uint32_t cpu = mt_le32(s + 4), ncmd = mt_le32(s + 16), cmdsz = mt_le32(s + 20);
    if (ncmd > 4096 || cmdsz > n - 32) return 0;
    size_t cap = 64, np = 0; mt_part *P = malloc(cap * sizeof *P); if (!P) return 0;
    uint64_t p = 32, e = 32 + (uint64_t)cmdsz;
    for (uint32_t c = 0; c < ncmd && p + 8 <= e; c++) {
        uint32_t cmd = mt_le32(s + p), sz = mt_le32(s + p + 4);
        if (sz < 8 || sz > e - p) break;
        if (cmd == 0x19 && sz >= 72) {                            /* LC_SEGMENT_64: 72 bytes, then 80 per section */
            uint32_t nsec = mt_le32(s + p + 64);
            if (nsec > (sz - 72) / 80) break;
            for (uint32_t k = 0; k < nsec; k++) {
                const uint8_t *q = s + p + 72 + 80 * (uint64_t)k;
                uint64_t ssz = mt_le64(q + 40); uint32_t off = mt_le32(q + 48), fl = mt_le32(q + 64);
                if (!(fl & 0x80000400u) || (fl & 0xFF) == 1 || !ssz || off > n || ssz > n - off) continue;   /* 1: zero-fill */
                if (np == cap) { mt_part *R = cap < 65536 ? realloc(P, 2 * cap * sizeof *P) : NULL; if (!R) break; P = R; cap *= 2; }
                P[np].a = off; P[np].b = off + ssz; np++;
            }
        }
        p += sz;
    }
    int r = mt_code_parts(s, n, g, P, np, cpu == 0x0100000Cu ? MK_A64 : MK_CODE);   /* CPU_TYPE_ARM64 */
    free(P); return r;
}
/* Mach-O universal (fat) file: each architecture's slice is a part, cut by its own sections */
static int mt_fat(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < g->exemin || (mt_be32(s) != 0xCAFEBABEu && mt_be32(s) != 0xCAFEBABFu)) return 0;
    const int f64 = mt_be32(s) == 0xCAFEBABFu; uint32_t na = mt_be32(s + 4);
    if (na == 0 || na > 32 || 8 + (uint64_t)na * (f64 ? 32 : 20) > n) return 0;   /* (Java class files share the magic: they fail below) */
    mt_part P[32]; size_t np = 0;
    for (uint32_t i = 0; i < na; i++) {
        const uint8_t *a = s + 8 + (uint64_t)i * (f64 ? 32 : 20);
        uint64_t off = f64 ? ((uint64_t)mt_be32(a + 8) << 32 | mt_be32(a + 12)) : mt_be32(a + 8), sz = f64 ? ((uint64_t)mt_be32(a + 16) << 32 | mt_be32(a + 20)) : mt_be32(a + 12);
        if (off > n || sz > n - off || sz < 4 || mt_le32(s + off) != 0xFEEDFACFu) continue;
        P[np].a = off; P[np].b = off + sz; np++;
    }
    if (!np) return 0;
    qsort(P, np, sizeof *P, mt_part_cmp);
    for (size_t i = 0; i < np; i++) {
        if (g->k && P[i].a < g->se[g->k - 1]) continue;
        mt_emit(g, g->k ? g->se[g->k - 1] : 0, P[i].a, MK_HEADER, 1);
        uint32_t k0 = g->k; mt_segs t = {g->ss + k0, g->se + k0, g->kind + k0, 0, g->maxs - k0 - 1, g->exemin, g->rt};
        if (t.maxs >= 4 && mt_macho(s + P[i].a, (size_t)(P[i].b - P[i].a), &t) && t.k) {
            t.se[t.k - 1] = P[i].b - P[i].a;
            for (uint32_t q = 0; q < t.k; q++) { t.ss[q] += P[i].a; t.se[q] += P[i].a; }
            g->k += t.k;
        } else mt_emit(g, P[i].a, P[i].b, MK_DATA, 0);
    }
    mt_emit(g, g->se[g->k - 1], n, MK_HEADER, 1);
    return 1;
}
/* PE / COFF (Windows executables and DLLs): sections with IMAGE_SCN_CNT_CODE or IMAGE_SCN_MEM_EXECUTE */
static int mt_pe(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < g->exemin || s[0] != 'M' || s[1] != 'Z') return 0;
    uint32_t pe = mt_le32(s + 0x3C); if (pe > n - 24 || memcmp(s + pe, "PE\0\0", 4)) return 0;
    const unsigned mach = mt_le16(s + pe + 4), nsec = mt_le16(s + pe + 6), opt = mt_le16(s + pe + 20);
    uint64_t st = (uint64_t)pe + 24 + opt; if (nsec > 96 || st + 40 * (uint64_t)nsec > n) return 0;
    mt_part P[96]; size_t np = 0;
    for (unsigned i = 0; i < nsec; i++) {
        const uint8_t *h = s + st + 40 * (uint64_t)i; uint32_t rsz = mt_le32(h + 16), roff = mt_le32(h + 20), ch = mt_le32(h + 36);
        if (!(ch & 0x20000020u) || !rsz || roff > n || rsz > n - roff) continue;
        P[np].a = roff; P[np].b = roff + rsz; np++;
    }
    return mt_code_parts(s, n, g, P, np, mach == 0xAA64 ? MK_A64 : MK_CODE);   /* IMAGE_FILE_MACHINE_ARM64 */
}

/* levels 2-9: the offset (modulo 8) of the first element of each tensor part's type in it, from the parts P[0..np) in
 * order (bits 16-18 of its kind) */
static void mt_heads(mt_segs *g, const mt_part *P, size_t np) {
    if (!g->rt) return;
    size_t i = 0;
    for (uint32_t k = 0; k < g->k; k++) {
        const unsigned md = mt_dtype(g->kind[k]); if (!md) continue;
        while (i < np && P[i].a < g->ss[k]) i++;
        for (size_t j = i; j < np && P[j].a < g->se[k]; j++)
            if (P[j].md == md) { g->kind[k] |= (uint32_t)((P[j].a - g->ss[k]) & 7) << 16; break; }
    }
}

/* safetensors: an 8-byte header length, a JSON header {"name": {"dtype": "BF16", "shape": [...], "data_offsets": [a, b]},
 * ...}, then the tensors. Neighbouring tensors of one type form a part (one plan per run of a type): a plan per tensor
 * of 1 MiB or more was 0.035% smaller over the four tensor files measured but planned twice as long (RESULTS.md). */
static unsigned mt_st_dtype(const uint8_t *a, size_t l) {
    static const struct { const char *s; uint8_t md; } T[] = {{"F32", MD_F32}, {"F16", MD_F16}, {"BF16", MD_BF16}, {"F64", MD_F64},
        {"I8", MD_I8}, {"U8", MD_U8}, {"BOOL", MD_U8}, {"F8_E4M3", MD_U8}, {"F8_E5M2", MD_U8}, {"I16", MD_I16}, {"U16", MD_I16},
        {"I32", MD_I32}, {"U32", MD_I32}, {"I64", MD_I64}, {"U64", MD_I64}};
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (strlen(T[i].s) == l && !memcmp(T[i].s, a, l)) return T[i].md;
    return MD_NONE;
}
static int mt_safetensors(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < 16) return 0;
    uint64_t hl = mt_le64(s);
    if (hl < 2 || hl > ((uint64_t)100 << 20) || hl > n - 8 || s[8] != '{') return 0;
    const uint8_t *j = s + 8, *je = j + hl; const uint64_t base = 8 + hl;
    size_t cap = 1024, np = 0; mt_part *P = malloc(cap * sizeof *P); if (!P) return 0;
    int depth = 0, key = 0, ok = 1; uint8_t dt = 0, md = 0; int64_t o0 = -1, o1 = -1; const uint8_t *ks = NULL; size_t kl = 0;
    for (const uint8_t *q = j; q < je && ok; q++) {
        uint8_t c = *q;
        if (c == '"') {                                           /* a string: a key, or the dtype's value */
            const uint8_t *a = ++q; while (q < je && *q != '"') { if (*q == '\\') q++; q++; }
            if (q >= je) { ok = 0; break; }
            size_t l = (size_t)(q - a);
            if (key) { ks = a; kl = l; key = 0; }
            else if (depth == 2 && ks && kl == 5 && !memcmp(ks, "dtype", 5)) { dt = 0; for (size_t t = 0; t < l; t++) dt = (uint8_t)(dt * 31 + a[t]); dt |= 1; md = (uint8_t)mt_st_dtype(a, l); }
            continue;
        }
        if (c == '{') { depth++; key = 1; if (depth == 2) { dt = md = 0; o0 = o1 = -1; } ks = NULL; continue; }
        if (c == ',') { if (depth >= 1) key = 1; continue; }
        if (c == ':') { key = 0; continue; }
        if (c == '[' && depth == 2 && ks && kl == 12 && !memcmp(ks, "data_offsets", 12)) {
            uint64_t v[2]; int k = 0; q++;
            while (q < je && *q != ']' && k < 2) {
                while (q < je && (*q == ' ' || *q == ',')) q++;
                uint64_t x = 0; int d = 0; while (q < je && *q >= '0' && *q <= '9' && d < 19) { x = x * 10 + (uint64_t)(*q++ - '0'); d++; }
                if (!d) { ok = 0; break; }
                v[k++] = x; while (q < je && *q == ' ') q++;
            }
            if (k != 2 || q >= je || *q != ']') { ok = 0; break; }
            o0 = (int64_t)(v[0] & INT64_MAX); o1 = (int64_t)(v[1] & INT64_MAX);
            continue;
        }
        if (c == '}') {
            if (depth == 2 && o0 >= 0 && o1 > o0 && (uint64_t)o1 <= n - base) {
                if (np == cap) { mt_part *R = cap < 65536 ? realloc(P, 2 * cap * sizeof *P) : NULL; if (!R) { ok = 0; break; } P = R; cap *= 2; }
                P[np].a = base + (uint64_t)o0; P[np].b = base + (uint64_t)o1; P[np].kind = dt; P[np].md = md; np++;
            }
            depth--; if (depth < 0) ok = 0;
            continue;
        }
    }
    if (!ok || !np) { free(P); return 0; }
    qsort(P, np, sizeof *P, mt_part_cmp);
    mt_emit(g, 0, base, base >= META_MINSEG ? MK_HEADER : MK_DATA, 0);   /* a short header joins the first tensors */
    for (size_t i = 0; i < np; i++) {
        if (P[i].a < g->se[g->k - 1]) continue;
        mt_emit(g, P[i].a, P[i].b, (uint8_t)(MK_TENSOR + P[i].kind % 200) | (g->rt ? (uint32_t)P[i].md << 8 : 0)
                                   | (g->rt == 6 && mt_float_w(P[i].md) >= 4 ? (uint32_t)(MK_L3R | MK_L3P) : 0), 1);   /* level 3 */
    }
    mt_emit(g, g->se[g->k - 1], n, MK_DATA, 1);
    mt_heads(g, P, np);
    free(P);
    return 1;
}

/* GGUF (version 2 and 3): key/value metadata, tensor infos (name, dims, type, offset), then the aligned tensor data.
 * Neighbouring tensors of one type form a part (a quantised type is a record array: its block layout is found by the
 * record trial from the part's start). */
static int mt_gguf_skip(const uint8_t *s, size_t n, size_t *p, uint32_t ty, int depth) {
    static const uint8_t SZ[13] = {1, 1, 2, 2, 4, 4, 4, 1, 0, 0, 8, 8, 8};   /* by type; 8 string, 9 array */
    if (ty < 13 && SZ[ty]) { if (*p + SZ[ty] > n) return 0; *p += SZ[ty]; return 1; }
    if (ty == 8) { if (*p + 8 > n) return 0; uint64_t l = mt_le64(s + *p); if (l > n - *p - 8) return 0; *p += 8 + l; return 1; }
    if (ty == 9 && depth < 2) {
        if (*p + 12 > n) return 0; uint32_t et = mt_le32(s + *p); uint64_t c = mt_le64(s + *p + 4); *p += 12;
        if (et < 13 && SZ[et]) { if (c > (n - *p) / SZ[et]) return 0; *p += c * SZ[et]; return 1; }
        if (c > n) return 0;
        for (uint64_t i = 0; i < c; i++) if (!mt_gguf_skip(s, n, p, et, depth + 1)) return 0;
        return 1;
    }
    return 0;
}
/* GGUF (ggml) tensor types: 0 F32, 1 F16, 30 BF16, 24-28 I8, I16, I32, I64, F64; the others are quantised blocks */
static unsigned mt_gguf_dtype(uint32_t t) {
    switch (t) {
        case 0: return MD_F32; case 1: return MD_F16; case 30: return MD_BF16; case 24: return MD_I8; case 25: return MD_I16;
        case 26: return MD_I32; case 27: return MD_I64; case 28: return MD_F64;
    }
    return t < 64 ? MD_Q + t : MD_NONE;
}
static int mt_gguf(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < 64 || memcmp(s, "GGUF", 4)) return 0;
    uint32_t ver = mt_le32(s + 4); if (ver != 2 && ver != 3) return 0;
    uint64_t nt = mt_le64(s + 8), nkv = mt_le64(s + 16); size_t p = 24; uint64_t align = 32;
    if (nt == 0 || nt > 65536 || nkv > 65536) return 0;
    for (uint64_t i = 0; i < nkv; i++) {
        if (p + 8 > n) return 0; uint64_t kl = mt_le64(s + p); if (kl > 65536 || kl > n - p - 12) return 0;
        const uint8_t *k = s + p + 8; p += 8 + kl; uint32_t ty = mt_le32(s + p); p += 4;
        if (kl == 17 && !memcmp(k, "general.alignment", 17) && ty == 4 && p + 4 <= n) { align = mt_le32(s + p); if (!align || align > 65536 || (align & (align - 1))) return 0; }
        if (!mt_gguf_skip(s, n, &p, ty, 0)) return 0;
    }
    mt_part *P = malloc(nt * sizeof *P); if (!P) return 0;
    for (uint64_t i = 0; i < nt; i++) {
        if (p + 8 > n) { free(P); return 0; } uint64_t kl = mt_le64(s + p); if (kl > 65536 || kl > n - p - 12) { free(P); return 0; }
        p += 8 + kl; uint32_t nd = mt_le32(s + p); p += 4;
        if (nd > 8 || p + 8 * (uint64_t)nd + 12 > n) { free(P); return 0; }
        p += 8 * (size_t)nd; uint32_t ty = mt_le32(s + p); P[i].kind = (uint8_t)ty; P[i].md = (uint8_t)mt_gguf_dtype(ty); P[i].a = mt_le64(s + p + 4); p += 12;
    }
    uint64_t base = (p + align - 1) / align * align;
    if (base > n) { free(P); return 0; }
    for (uint64_t i = 0; i < nt; i++) if (P[i].a > n - base) { free(P); return 0; } else P[i].a += base;
    qsort(P, nt, sizeof *P, mt_part_cmp);
    for (uint64_t i = 0; i < nt; i++) P[i].b = i + 1 < nt ? P[i + 1].a : n;
    mt_emit(g, 0, base, base >= META_MINSEG ? MK_HEADER : MK_DATA, 0);   /* a short header joins the first tensors */
    for (uint64_t i = 0; i < nt; i++) {
        if (P[i].b <= P[i].a) continue;
        mt_emit(g, P[i].a, P[i].b, (uint8_t)(MK_TENSOR + P[i].kind % 200) | (g->rt ? (uint32_t)P[i].md << 8 : 0), 1);
    }
    mt_heads(g, P, (size_t)nt);
    free(P);
    return 1;
}

/* tensor parts P[0..np) (sorted here) as segments: a part per tensor run of one type, the bytes between them as
 * header parts; 0 when no part is long enough to stand alone */
/* which parser parts become their own parts: float parts only. ONNX and TFLite are cut at level 2 alone (the
 * tensor route is for floats, plan/parallel.c rt_tensor_plan); at 3 and up the file is main's one part, and at 4-9 level
 * 2's frame is coded too, the smaller kept (core/compress.c, meta_l2_tensor_file). Cutting at 3 and up made main's planner
 * miss repeats across tensors: an f32 ONNX was 3.8% larger than main at levels 4-7 (#133, third round). */
static int mt_part_kept(unsigned md) { return mt_float_w(md) != 0; }
static int mt_tensor_parts(const uint8_t *s, size_t n, mt_segs *g, mt_part *P, size_t np, int tfl) {
    (void)s; (void)tfl; qsort(P, np, sizeof *P, mt_part_cmp);
    int any = 0;
    for (size_t i = 0; i < np; i++) {
        if (!mt_part_kept(P[i].md)) continue;
        if (P[i].b - P[i].a < META_MINSEG && !(any && P[i].md == mt_dtype(g->kind[g->k - 1]))) continue;
        if (g->k && P[i].a < g->se[g->k - 1]) continue;
        mt_emit(g, g->k ? g->se[g->k - 1] : 0, P[i].a, MK_HEADER, 1);
        mt_emit(g, P[i].a, P[i].b, (uint32_t)(MK_TENSOR + P[i].md) | (uint32_t)P[i].md << 8 | (g->rt == 6 ? (uint32_t)MK_L3R : 0), 1);
        any = 1;
    }
    if (!any) { g->k = 0; return 0; }
    mt_emit(g, g->se[g->k - 1], n, MK_HEADER, 1);
    mt_heads(g, P, np);
    return 1;
}

/* ONNX (a protobuf ModelProto): the tensors of the graph's initializers and of Constant nodes, with raw_data (field 9)
 * or packed float_data / double_data (fields 4, 10), typed by data_type (field 2). There is no magic number: the file
 * is claimed only when every top-level field parses to its end, a graph is present and its tensors are found. Tensors
 * kept in external data files are not in the file and are left alone. */
static int mt_pb_key(const uint8_t *s, size_t e, size_t *p, uint64_t *v) {   /* a varint in s[*p, e) */
    uint64_t x = 0;
    for (int sh = 0; sh < 64; sh += 7) {
        if (*p >= e) return 0;
        const uint8_t c = s[(*p)++]; x |= (uint64_t)(c & 0x7F) << sh;
        if (!(c & 0x80)) { *v = x; return 1; }
    }
    return 0;
}
/* next field of the message s[*p, e): number, wire type, and for LEN fields the payload [*a, *b); 0 at the end or on error (*err) */
static int mt_pb_next(const uint8_t *s, size_t e, size_t *p, uint32_t *f, int *wt, uint64_t *val, size_t *a, size_t *b, int *err) {
    uint64_t k, v;
    if (*p >= e) return 0;
    if (!mt_pb_key(s, e, p, &k) || (k >> 3) == 0 || (k >> 3) > 536870911u) { *err = 1; return 0; }
    *f = (uint32_t)(k >> 3); *wt = (int)(k & 7);
    switch (*wt) {
        case 0: if (!mt_pb_key(s, e, p, &v)) { *err = 1; return 0; } *val = v; return 1;
        case 1: if (e - *p < 8) { *err = 1; return 0; } *p += 8; return 1;
        case 5: if (e - *p < 4) { *err = 1; return 0; } *p += 4; return 1;
        case 2: if (!mt_pb_key(s, e, p, &v) || v > e - *p) { *err = 1; return 0; } *a = *p; *b = *p + (size_t)v; *p = *b; return 1;
    }
    *err = 1; return 0;
}
static unsigned mt_onnx_dtype(uint64_t t) {
    switch (t) {
        case 1: return MD_F32; case 10: return MD_F16; case 16: return MD_BF16; case 11: return MD_F64; case 3: return MD_I8;
        case 2: case 9: case 17: case 18: case 19: case 20: return MD_U8; case 4: case 5: return MD_I16;
        case 6: case 12: return MD_I32; case 7: case 13: return MD_I64;
    }
    return MD_NONE;
}
typedef struct { mt_part *P; size_t np, cap; } mt_plist;
static int mt_plist_add(mt_plist *L, uint64_t a, uint64_t b, unsigned md) {
    if (L->np == L->cap) { size_t c = L->cap ? 2 * L->cap : 256; if (c > ((size_t)1 << 22)) return 0; mt_part *R = realloc(L->P, c * sizeof *R); if (!R) return 0; L->P = R; L->cap = c; }
    L->P[L->np++] = (mt_part){a, b, 0, (uint8_t)md, 0, 0}; return 1;
}
static int mt_onnx_tensor(const uint8_t *s, size_t a, size_t e, mt_plist *L) {
    size_t p = a, x, y, ra = 0, rb = 0; uint32_t f; int wt, err = 0; uint64_t v, dt = 0; unsigned md = MD_NONE;
    while (mt_pb_next(s, e, &p, &f, &wt, &v, &x, &y, &err)) {
        if (f == 2 && wt == 0) dt = v;
        else if (wt == 2 && (f == 9 || f == 4 || f == 10)) { ra = x; rb = y; md = f == 4 ? MD_F32 : f == 10 ? MD_F64 : MD_NONE; }
    }
    if (err) return 0;
    if (rb > ra && !md) md = mt_onnx_dtype(dt);
    if (rb > ra && md && !mt_plist_add(L, ra, rb, md)) return 0;
    return 1;
}
static int mt_onnx(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < META_MINSEG || s[0] != 0x08 || s[1] == 0 || s[1] > 32) return 0;   /* ir_version first, as every writer puts it */
    size_t p = 0, x, y, ga = 0, gb = 0; uint32_t f; int wt, err = 0; uint64_t v;
    while (mt_pb_next(s, n, &p, &f, &wt, &v, &x, &y, &err)) if (f == 7 && wt == 2) { ga = x; gb = y; }
    if (err || p != n || gb <= ga) return 0;
    mt_plist L = {0}; int ok = 1;
    p = ga;
    while (ok && mt_pb_next(s, gb, &p, &f, &wt, &v, &x, &y, &err)) {
        if (f == 5 && wt == 2) ok = mt_onnx_tensor(s, x, y, &L);                     /* initializer */
        else if (f == 1 && wt == 2) {                                               /* node: attribute (5) t (5) */
            size_t q = x, ax, ay; uint32_t nf; int nwt; uint64_t nv;
            while (ok && mt_pb_next(s, y, &q, &nf, &nwt, &nv, &ax, &ay, &err)) {
                if (nf != 5 || nwt != 2) continue;
                size_t r = ax, tx, ty; uint32_t af; int awt; uint64_t av;
                while (ok && mt_pb_next(s, ay, &r, &af, &awt, &av, &tx, &ty, &err)) if (af == 5 && awt == 2) ok = mt_onnx_tensor(s, tx, ty, &L);
            }
        }
    }
    int r = ok && !err && L.np && mt_tensor_parts(s, n, g, L.P, L.np, 0);
    free(L.P);
    return r;
}

/* TFLite (a flatbuffer, identifier TFL3): Model.buffers (field 4), each a byte vector (field 0) or, past 2 GiB, an
 * offset and size into the file (fields 1, 2); the element type of a buffer is that of the first tensor
 * (subgraphs, field 2; tensors, field 0; Tensor.type field 1, buffer field 2) that names it. */
static uint64_t mt_fb_field(const uint8_t *s, size_t n, uint64_t t, unsigned slot, unsigned size) {   /* position, or 0 */
    if (t > n - 4) return 0;
    const int64_t vt = (int64_t)t - (int32_t)mt_le32(s + t);
    if (vt < 0 || (uint64_t)vt > n - 4) return 0;
    const unsigned vs = mt_le16(s + vt); if (vs < 4 || (uint64_t)vt + vs > n || 4 + 2 * slot + 2 > vs) return 0;
    const unsigned fo = mt_le16(s + vt + 4 + 2 * slot); if (!fo || t + fo + size > n) return 0;
    return t + fo;
}
static uint64_t mt_fb_ref(const uint8_t *s, size_t n, uint64_t at) {   /* follow a uoffset, 0 when out of range */
    if (!at || at > n - 4) return 0; uint64_t r = at + mt_le32(s + at); return r <= n - 4 ? r : 0;
}
static unsigned mt_tfl_dtype(unsigned t) {
    switch (t) {
        case 0: return MD_F32; case 1: return MD_F16; case 18: return MD_BF16; case 10: return MD_F64; case 9: return MD_I8;
        case 3: case 6: return MD_U8; case 7: case 16: return MD_I16; case 2: case 15: return MD_I32; case 4: case 12: return MD_I64;
    }
    return MD_NONE;
}
static int mt_tflite(const uint8_t *s, size_t n, mt_segs *g) {
    if (n < META_MINSEG || memcmp(s + 4, "TFL3", 4)) return 0;
    const uint64_t m = mt_le32(s); if (m < 8 || m > n - 4) return 0;
    const uint64_t bv = mt_fb_ref(s, n, mt_fb_field(s, n, m, 4, 4)); if (!bv) return 0;
    const uint64_t nb = mt_le32(s + bv); if (!nb || nb > (n - bv - 4) / 4) return 0;
    uint8_t *ty = malloc(nb); if (!ty) return 0;
    memset(ty, 0xFF, nb);
    const uint64_t sv = mt_fb_ref(s, n, mt_fb_field(s, n, m, 2, 4));
    const uint64_t ns = sv ? mt_le32(s + sv) : 0;
    for (uint64_t i = 0; sv && i < ns && i < (n - sv - 4) / 4 && i < 4096; i++) {
        const uint64_t sg = mt_fb_ref(s, n, sv + 4 + 4 * i), tv = sg ? mt_fb_ref(s, n, mt_fb_field(s, n, sg, 0, 4)) : 0;
        const uint64_t nt = tv ? mt_le32(s + tv) : 0;
        for (uint64_t j = 0; tv && j < nt && j < (n - tv - 4) / 4; j++) {
            const uint64_t t = mt_fb_ref(s, n, tv + 4 + 4 * j); if (!t) continue;
            const uint64_t ft = mt_fb_field(s, n, t, 1, 1), fb = mt_fb_field(s, n, t, 2, 4);
            const unsigned tt = ft ? s[ft] : 0; const uint64_t b = fb ? mt_le32(s + fb) : 0;
            if (b < nb && ty[b] == 0xFF) ty[b] = (uint8_t)mt_tfl_dtype(tt);
        }
    }
    mt_plist L = {0}; int ok = 1;
    for (uint64_t i = 0; ok && i < nb; i++) {
        if (ty[i] == 0xFF || !ty[i]) continue;
        const uint64_t b = mt_fb_ref(s, n, bv + 4 + 4 * i); if (!b) continue;
        const uint64_t d = mt_fb_ref(s, n, mt_fb_field(s, n, b, 0, 4));
        uint64_t a = 0, e = 0;
        if (d) { const uint64_t l = mt_le32(s + d); if (l <= n - d - 4) { a = d + 4; e = a + l; } }
        else { const uint64_t fo = mt_fb_field(s, n, b, 1, 8), fs = mt_fb_field(s, n, b, 2, 8);
               if (fo && fs) { a = mt_le64(s + fo); const uint64_t l = mt_le64(s + fs); if (a > 1 && a <= n && l <= n - a) e = a + l; } }
        if (e > a) ok = mt_plist_add(&L, a, e, ty[i]);
    }
    free(ty);
    int r = ok && L.np && mt_tensor_parts(s, n, g, L.P, L.np, 1);
    free(L.P);
    return r;
}

/* a member of an archive cut by its own format (no nested archives) */
static int mt_nested(const uint8_t *s, size_t n, mt_segs *g) {
    g->k = 0; if (mt_zip(s, n, g)) return 1;
    g->k = 0; if (mt_elf(s, n, g)) return 1;
    g->k = 0; if (mt_macho(s, n, g)) return 1;
    g->k = 0; if (mt_fat(s, n, g)) return 1;
    g->k = 0; if (mt_pe(s, n, g)) return 1;
    g->k = 0; if (mt_safetensors(s, n, g)) return 1;
    g->k = 0; if (mt_gguf(s, n, g)) return 1;
    g->k = 0; if ((g->rt == 1 || g->rt == 6) && mt_onnx(s, n, g)) return 1;
    g->k = 0; if ((g->rt == 1 || g->rt == 6) && mt_tflite(s, n, g)) return 1;
    g->k = 0; return 0;
}

/* The input cut into segments (each planned on its own) by the first format whose headers parse; one segment
 * otherwise. kind[i] (may be NULL): MK_PACKED marks compressed content. */
/* exemin: executables are cut into code and data down to this size. 1 MiB until 0.0.3 kept every smaller executable
 * from its branch filter (75 x86-64 and 75 arm64 tools of 32-256 KiB: -9 +4.1% and +4.5% against the filtered files);
 * the header reads are bounds-checked at any size. Level 1 (speed), which applies no branch filter, keeps 1 MiB: the
 * cut alone cost those tools 0.5% there. */
#define MT_EXE_MIN ((size_t)4 << 10)
#define MT_EXE_MIN_SPEED ((size_t)1 << 20)
static uint32_t meta_segments_x(const uint8_t *s, size_t n, uint64_t *ss, uint64_t *se, uint32_t *kind, uint32_t maxs, size_t exemin, int rt) {
    uint32_t kk[1]; mt_segs g = {ss, se, kind, 0, maxs, exemin, rt};
    if (!kind) { g.kind = kk; g.maxs = 1; }
    if (s && n && kind && maxs >= 4) {
        if (mt_tar(s, n, &g)) return g.k;
        g.k = 0; if (mt_zip(s, n, &g)) return g.k;
        g.k = 0; if (mt_elf(s, n, &g)) return g.k;
        g.k = 0; if (mt_macho(s, n, &g)) return g.k;
        g.k = 0; if (mt_fat(s, n, &g)) return g.k;
        g.k = 0; if (mt_pe(s, n, &g)) return g.k;
        g.k = 0; if (mt_safetensors(s, n, &g)) return g.k;
        g.k = 0; if (mt_gguf(s, n, &g)) return g.k;
        g.k = 0; if ((rt == 1 || rt == 6) && mt_onnx(s, n, &g)) return g.k;
        g.k = 0; if ((rt == 1 || rt == 6) && mt_tflite(s, n, &g)) return g.k;
        g.k = 0;
    }
    ss[0] = 0; se[0] = n; g.kind[0] = s && n && meta_packed(s, n) ? MK_PACKED : MK_DATA;
    return 1;
}
static uint32_t meta_segments(const uint8_t *s, size_t n, uint64_t *ss, uint64_t *se, uint32_t *kind, uint32_t maxs) {
    return meta_segments_x(s, n, ss, se, kind, maxs, MT_EXE_MIN, 0);
}
/* Levels 4-9: whether level 3 takes the file as ONNX (1) or TFLite (2) with float tensor parts, or as safetensors (3)
 * with float32/64 parts (the files where level 3's coding is not main's); 0 otherwise. fb: the bytes of its float32/64,
 * float16 and bfloat16 parts (core/compress.c chooses on them). ONNX and TFLite are read first (most other inputs fail
 * them at their first bytes); only a file they take runs the parsers that meta_segments_x tries before them, any of
 * which taking it means level 3 cuts it as that format instead. Safetensors comes after the container and executable
 * parsers, as in meta_segments_x. */
static int meta_l2_tensor_file(const uint8_t *s, size_t n, uint64_t fb[3]) {
    enum { M = 4096 };
    fb[0] = fb[1] = fb[2] = 0;
    if (!s || n < 4096) return 0;
    uint64_t *ss = malloc(M * sizeof *ss), *se = malloc(M * sizeof *se); uint32_t *kd = malloc(M * sizeof *kd); int r = 0;
    if (ss && se && kd) {
        mt_segs g = {ss, se, kd, 0, M, MT_EXE_MIN, 1};
        r = mt_onnx(s, n, &g) ? 1 : (g.k = 0, mt_tflite(s, n, &g)) ? 2 : 0;
        if (r) for (uint32_t k = 0; k < g.k; k++) {
            const unsigned md = mt_dtype(kd[k]);
            const int i = md == MD_F32 || md == MD_F64 ? 0 : md == MD_F16 ? 1 : md == MD_BF16 ? 2 : -1;
            if (i >= 0) fb[i] += se[k] - ss[k];
        }
        if (r && ((g.k = 0, mt_tar(s, n, &g)) || (g.k = 0, mt_zip(s, n, &g)) || (g.k = 0, mt_elf(s, n, &g)) || (g.k = 0, mt_macho(s, n, &g))
                  || (g.k = 0, mt_fat(s, n, &g)) || (g.k = 0, mt_pe(s, n, &g)) || (g.k = 0, mt_safetensors(s, n, &g)) || (g.k = 0, mt_gguf(s, n, &g)))) {
            r = 0; fb[0] = fb[1] = fb[2] = 0;
        }
        if (!r && (g.k = 0, mt_safetensors(s, n, &g)) && !((g.k = 0, mt_tar(s, n, &g)) || (g.k = 0, mt_zip(s, n, &g)) || (g.k = 0, mt_elf(s, n, &g))
                  || (g.k = 0, mt_macho(s, n, &g)) || (g.k = 0, mt_fat(s, n, &g)) || (g.k = 0, mt_pe(s, n, &g)))) {
            g.k = 0; mt_safetensors(s, n, &g);
            for (uint32_t k = 0; k < g.k; k++) {
                const unsigned md = mt_dtype(kd[k]);
                const int i = md == MD_F32 || md == MD_F64 ? 0 : md == MD_F16 ? 1 : md == MD_BF16 ? 2 : -1;
                if (i >= 0) fb[i] += se[k] - ss[k];
            }
            if (fb[0]) r = 3; else fb[1] = fb[2] = 0;
        }
    }
    free(ss); free(se); free(kd);
    return r;
}

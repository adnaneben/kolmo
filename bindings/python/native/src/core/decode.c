/* The decoder: header and index parsing, block decoding on the pool. */
#include "features.h"         /* kx_find: container extensions after the last payload */
/* ------------------------------------------------------------------ decoding */
typedef struct { uint64_t orig; uint32_t nb; int ver, psum; plan_t pl; const uint8_t *idx; uint64_t *poff; uint64_t *roff;
                 uint64_t memd; int mode; } parsed_t;   /* memd: the decode working set per block the header declares (0: none) */

/* the header's version byte: 0 for version 12, KOLMO_ERR_LEGACY for a frame of an earlier Kolmo (versions 1-11: library
 * codecs, XXH checksums, dictionaries and profiles), KOLMO_ERR_CORRUPT for anything else */
static int frame_version_check(const uint8_t *s, size_t n) {
    if (n >= 4 && !memcmp(s, "CZC1", 4)) return KOLMO_ERR_LEGACY;   /* compact profile frame (trained profiles, before version 12) */
    if (n < HDR || memcmp(s, "CZN1", 4)) return KOLMO_ERR_CORRUPT;
    if (s[4] >= 1 && s[4] < KOLMO_MAX_VERSION) return KOLMO_ERR_LEGACY;
    return s[4] == KOLMO_MAX_VERSION ? 0 : KOLMO_ERR_CORRUPT;
}
/* The header and index of a frame, checked without allocating anything (kolmo_original_size, kolmo_frame_size and the
 * public decoders before they allocate): the version, the flags, the index inside the n bytes given, the header and
 * index checksum, block sizes adding up to the claimed original size (which must fit in int64_t), and stored blocks
 * of the size their index entry says. The block payloads need not be inside the n bytes (a caller may have read the
 * header and index only). 0 with *orig and *end (the offset just past the last payload), or a KOLMO_ERR_* code.
 * A frame's claimed size has no upper bound relative to its own size: one KLZH2 block of 29 bytes codes 16 MiB of
 * zeros, a 92-byte BWT block 128 MiB; so the claim is checked for consistency here, and against the caller's limits
 * (kolmo_decode_limits.max_output_bytes) by the callers. */
static int frame_head(const uint8_t *s, size_t n, uint64_t *orig, uint64_t *end) {
    { int v = frame_version_check(s, n); if (v) return v; }
    if (s[10] & ~1) return KOLMO_ERR_CORRUPT;
    uint64_t o = get64(s + 12); uint32_t nb = get32(s + 20);
    if (o > (uint64_t)INT64_MAX || (uint64_t)nb * IDX + HDR > n) return KOLMO_ERR_CORRUPT;
    uint32_t hc = kolmo_crc32c(0, s, 28); hc = kolmo_crc32c(hc, s + HDR, (size_t)nb * IDX);
    if (hc != get32(s + 28)) return KOLMO_ERR_CHECKSUM;
    uint64_t po = HDR + (uint64_t)nb * IDX, ro = 0;
    for (uint32_t i = 0; i < nb; i++) {
        const uint8_t *e = s + HDR + (size_t)i * IDX; uint32_t raw = get32(e), cl = get32(e + 4);
        if (raw > o - ro || (e[12] == C_STORE && (uint64_t)raw + 4 != cl)) return KOLMO_ERR_CORRUPT;
        ro += raw; po += cl;
    }
    if (ro != o) return KOLMO_ERR_CORRUPT;
    *orig = o; *end = po; return 0;
}
/* bytes after a frame's last payload: none, or container extensions ending in their trailer (core/extension.c) */
static int frame_tail_ok(const uint8_t *s, size_t n, uint64_t end) {
    if (end == n) return 1;
    if (end > n || n - end < 24 || memcmp(s + n - 24, "KEXT", 4)) return 0;
    uint64_t len; int err; kx_find(s, n, end, "\0\0\0\0", &len, &err);
    return !err;
}
static int parse(const uint8_t *s, size_t n, parsed_t *P, const kolmo_decode_limits *limits) {
    { int v = frame_version_check(s, n); if (v) return v; }
    P->ver = s[4]; P->psum = s[10] & 1;
    if (s[10] & ~1) return KOLMO_ERR_CORRUPT;                  /* flag bits 1 and 2 (dictionary, profile) are retired */
    P->orig = get64(s + 12); P->nb = get32(s + 20); P->memd = kmem_declared(s[11]); P->mode = s[5];
    if (P->orig > (uint64_t)INT64_MAX) return KOLMO_ERR_CORRUPT;
    if (limits && ((limits->max_output_bytes && P->orig > limits->max_output_bytes) ||
                   (limits->max_blocks && P->nb > limits->max_blocks))) return KOLMO_ERR_LIMIT;
    P->pl = (plan_t){s[6], s[7], s[8], s[9]};
    if ((uint64_t)P->nb * IDX + HDR > n) return KOLMO_ERR_CORRUPT;
    uint32_t hc = kolmo_crc32c(0, s, 28); hc = kolmo_crc32c(hc, s + HDR, (size_t)P->nb * IDX);
    if (hc != get32(s + 28)) return KOLMO_ERR_CHECKSUM;
    P->idx = s + HDR;
    P->poff = array_alloc((size_t)P->nb + 1, sizeof(uint64_t), 0);
    P->roff = array_alloc((size_t)P->nb + 1, sizeof(uint64_t), 0);
    if (!P->poff || !P->roff) { free(P->poff); free(P->roff); return KOLMO_ERR_ALLOC; }
    uint64_t po = HDR + (uint64_t)P->nb * IDX, ro = 0;
    for (uint32_t i = 0; i < P->nb; i++) {
        P->poff[i] = po; P->roff[i] = ro;
        uint32_t cl = get32(P->idx + (size_t)i * IDX + 4), raw = get32(P->idx + (size_t)i * IDX);
        if (limits && limits->max_block_bytes && raw > limits->max_block_bytes) {
            free(P->poff); free(P->roff); return KOLMO_ERR_LIMIT;
        }
        if (po > n || cl > n - po || ro > P->orig || raw > P->orig - ro) {
            free(P->poff); free(P->roff); return KOLMO_ERR_CORRUPT;
        }
        /* a stored block is its bytes (after the plan prefix): its size cannot claim more than the frame holds */
        if (P->idx[(size_t)i * IDX + 12] == C_STORE && (uint64_t)raw + 4 != cl) {
            free(P->poff); free(P->roff); return KOLMO_ERR_CORRUPT;
        }
        po += cl; ro += raw;
    }
    P->poff[P->nb] = po; P->roff[P->nb] = ro;
    if (po > n || ro != P->orig) { free(P->poff); free(P->roff); return KOLMO_ERR_CORRUPT; }
    return 0;
}

typedef struct { const uint8_t *src; parsed_t *P; uint8_t *dst; uint32_t lo, hi; atomic_uint next; atomic_int err;
                 int input_fd, output_fd, fqthreads; size_t maxraw, maxcompressed; uint64_t clip_lo, clip_hi;
                 uint64_t memcap; const uint32_t *order; int cmmap; } djob_t;   /* order: blocks lo..hi, longest first (review40 #7) */   /* memcap: the call's limit (the governor's cap; old frames' blocks are checked against it) */

/* Rule 1 (docs/MEMORY-MODEL.md): a block's working set, from its index entry and the head of its payload, checked
 * against what the frame declares before the block allocates anything. Returns the bytes to reserve, or an error. */
static int64_t blk_dec_admit(const parsed_t *P, uint32_t i, const uint8_t *pay, uint64_t memcap) {
    const uint8_t *e = P->idx + (size_t)i * IDX; size_t raw = get32(e), cl = (size_t)(P->poff[i + 1] - P->poff[i]);
    int codec = e[12], tflag = e[13];
    uint64_t need = codec == C_STORE ? blk_dec_floor(raw) : blk_dec_need(codec, tflag, raw, pay, cl, P->ver, 0);
    if (!need) return KOLMO_ERR_CORRUPT;                       /* a context-mixing header that no encoder writes */
    if (P->memd) {
        if (need > P->memd) return KOLMO_ERR_CORRUPT;          /* more than the frame declares: forged or damaged */
        if (codec == C_GRAPH && P->mode == KOLMO_ULTRA) {       /* leaves may be context mixing (ultra level 2) */
            uint64_t w = blk_dec_need(codec, tflag, raw, pay, cl, P->ver, 1); need = w < P->memd ? w : P->memd;
        }
    } else if (need > memcap) return KOLMO_ERR_MEMORY;           /* a frame that declares nothing (byte 11 zero) */
    return (int64_t)need;
}

/* fqt: the model jobs a FASTQ family block may run at once (reserved by the caller, fq_threads) */
static int decode_block(const djob_t *J, uint32_t i, codec_ctx *x, tls_t *S, const uint8_t *pay, uint8_t *tbuf, uint8_t *out, int fqt) {
    const parsed_t *P = J->P; const uint8_t *e = P->idx + (size_t)i * IDX;
    size_t len = get32(e), cl = get32(e + 4); int codec = e[12], tflag = e[13];
    size_t meta = 0;
    x->allow_nplane = 0; x->allow_f2 = 0;
    /* graph leaves only (FORMAT.md 8.1): no encoder writes them as a block's codec (rANS and khuf included) */
    if (codec == C_NPLANE || codec == C_PLANES || codec == C_ZRUN || codec == C_RANS || codec == C_KHUF) return KOLMO_ERR_CORRUPT;
    plan_t pl = P->pl;
    if (P->psum) {                                             /* rt: the checksum covers the stored bytes; checked first */
        if (cl < 4 || (uint32_t)kolmo_khash64(pay + 4, cl - 4, 0x637a6e31u ^ get32(pay)) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
    }
    {                                                          /* per-block plan */
        if (cl < 4) return KOLMO_ERR_CORRUPT;
        pl.t = pay[0]; pl.a = pay[1]; pl.b = pay[2]; pl.c = pay[3]; pay += 4; cl -= 4;
        if (pl.t > T_A64 || (pl.t == T_A64 && (pl.b > 15 || pl.c))) return KOLMO_ERR_CORRUPT;   /* T_PDF: whole frames only (run_decode) */
        /* a stored block is its bytes: plan 0, 0, 0, 0 and no transform, as every encoder writes it (FORMAT.md 7.1) */
        if (codec == C_STORE && (pl.t || pl.a || pl.b || pl.c || tflag)) return KOLMO_ERR_CORRUPT;
    }
    x->threads = J->fqthreads;
    if (codec == C_FQ) {                                        /* FASTQ family block (version 10) */
        if (pl.t != T_NONE || pl.a || pl.b || pl.c || tflag) return KOLMO_ERR_CORRUPT;
        if (kf_fastq_decompress(pay, cl, out, len, fqt)) return KOLMO_ERR_CORRUPT;
        if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
        return 0;
    }
    if (codec_is_whole_frame(codec)) return KOLMO_ERR_CORRUPT;   /* whole-frame codecs (video and PDF, SQLite, font, columnar, rebuild) are decoded whole, by run_decode */
    if (codec == C_AUD) {                                       /* audio (kaud) block (version 11) */
        if (pl.t != T_NONE || pl.a > 1 || pl.b || pl.c || tflag) return KOLMO_ERR_CORRUPT;
        if (aud_decompress(pay, cl, out, len)) return KOLMO_ERR_CORRUPT;
        if (pl.a == 1) {                                        /* plan prefix 0, 1: big-endian samples (AIFF), swapped back */
            const uint64_t h = get32(pay + 37), fr = (uint64_t)get32(pay + 22) | (uint64_t)get32(pay + 26) << 32, ch = pay[6];
            if (h > len || ch < 1 || ch > 2 || fr > (len - h) / (2 * ch)) return KOLMO_ERR_CORRUPT;
            aud_swap16(out + h, (size_t)(fr * 2 * ch));
        }
        if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
        return 0;
    }
    if (codec == C_KIMG) {                                      /* kimg image block (version 11) */
        if (pl.t != T_NONE || pl.a || pl.b || pl.c || tflag) return KOLMO_ERR_CORRUPT;
        int k = kimg_decompress(pay, cl, out, len);
        if (k) return k == KIMG_EMEM ? KOLMO_ERR_MEMORY : KOLMO_ERR_CORRUPT;   /* error rows above the call's limit */
        if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
        return 0;
    }
    if (codec == C_KJPG) {                                      /* kjpg block: a JPEG file or stream */
        if (pl.t != T_NONE || pl.a || pl.b || pl.c || tflag) return KOLMO_ERR_CORRUPT;
        if (kjpg_decompress(pay, cl, out, len)) return KOLMO_ERR_CORRUPT;
        if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
        return 0;
    }
    if (codec == C_MP3) {                                       /* kmp3 MP3 block (codec 56) */
        if (pl.t != T_NONE || pl.a || pl.b || pl.c || tflag) return KOLMO_ERR_CORRUPT;
        if (kmp3_decompress(pay, cl, out, len)) return KOLMO_ERR_CORRUPT;
        if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
        return 0;
    }
    if (codec == C_GR6) {                                       /* GR6+ block (version 11) */
        if (pl.t != T_NONE || pl.a || pl.b || pl.c || tflag) return KOLMO_ERR_CORRUPT;
        int r = gr6_decompress(pay, cl, out, len); if (r) return r;
        if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
        return 0;
    }
    if (codec == C_GRAPH || pl.t == T_KG) {                     /* kolmo graph block (version 7) */
        if (codec != C_GRAPH || pl.t != T_KG || tflag) return KOLMO_ERR_CORRUPT;
        /* context-mixing leaves (planes and zero-run sub-streams included) are written by ultra level 2 only: in a frame
         * whose header says another mode they are refused, so the header's mode bounds the decode cost class */
        x->allow_nplane = 1; x->allow_f2 = 1; x->deny_cm = P->mode != KOLMO_ULTRA;
        int r = kg_decode_x(x, pay, cl, out, len, tbuf, tbuf ? len : 0); x->allow_nplane = 0; x->allow_f2 = 0; x->deny_cm = 0; if (r) return KOLMO_ERR_CORRUPT;
        if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
        return 0;
    }
#ifdef KOLMO_FRONTIER
    if (pl.t == T_TBL && (tflag == 10 || tflag == 11)) {   /* experimental wide table / lag (the log plan's flag 10 is minified JSON) */
        if (P->psum || pl.t != T_TBL || codec != C_KLZH2 || cl < 4) return KOLMO_ERR_CORRUPT;
        size_t bytes = get32(pay);
        if (bytes > len + TSLACK || codec_decompress(x, codec, pay + 4, cl - 4, tbuf, bytes)) return KOLMO_ERR_CORRUPT;
        int error = tflag == 10 ? frontier_table_decode(tbuf, bytes, (uint8_t)pl.a, out, len)
                                : frontier_lag_decode(tbuf, bytes, out, len);
        if (error) return KOLMO_ERR_CORRUPT;
        return blk_sum(out, len) == get32(e + 8) ? 0 : KOLMO_ERR_CHECKSUM;
    }
#endif
    if (pl.t == T_TBL && tflag == 13) {                         /* column-split table (transforms/table_cols.c) */
        int64_t tn = tblc_decompress(x, codec, pay, cl, tbuf, len + TSLACK);
        if (tn < 0 || tbl2_decode(tbuf, tn, (uint8_t)pl.a, out, len)) return KOLMO_ERR_CORRUPT;
        if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
        return 0;
    }
    if (tflag && pl.t == T_TP) meta = 4 * (size_t)(pl.c + 1);
    if ((tflag >= 3 && tflag <= 7) || tflag == 9) meta = 4;
    if (tflag == 10) meta = 8;
    if (tflag == 12) meta = 4;
    int maxf = pl.t == T_TP ? 2 : pl.t == T_TBL ? 4 : pl.t == T_LOG ? 10 : pl.t == T_IMG ? 6 : pl.t == T_REC ? 7 : pl.t == T_X86 ? 8 : pl.t == T_WORD ? 9 : pl.t == T_LINES ? 12 : pl.t == T_A64 ? 14 : 1;
    if (tflag > maxf || (pl.t == T_LINES && tflag && tflag != 12) || (pl.t == T_TBL && tflag && tflag < 3) || (pl.t == T_LOG && tflag && tflag != 5 && tflag != 10)
        || (pl.t == T_IMG && tflag && tflag != 6) || (pl.t == T_REC && tflag && tflag != 7) || (pl.t == T_X86 && tflag && tflag != 8) || (pl.t == T_A64 && tflag && tflag != 14) || (tflag == 14 && pl.t != T_A64) || (pl.t == T_WORD && tflag && tflag != 9)
        || (pl.t == T_NONE && tflag)) return KOLMO_ERR_CORRUPT;
    if (meta > cl) return KOLMO_ERR_CORRUPT;
    uint8_t *tgt = (tflag && tflag != 8 && tflag != 14) ? tbuf : out;
    size_t dlen = len;
    if ((tflag >= 3 && tflag <= 7) || tflag == 9 || tflag == 10 || tflag == 12) { dlen = get32(pay); if (dlen > len + (tflag == 4 ? TBL_SLACK(len) : TSLACK)) return KOLMO_ERR_CORRUPT; }
#ifdef KOLMO_FRONTIER
    if (codec == C_PCM) {
        if (tflag || pl.t != T_NONE || frontier_pcm_decode(pay, cl, out, len)) return KOLMO_ERR_CORRUPT;
    } else if (codec == C_DNA || codec == C_DNA_PREFIX || codec == C_DNA_RUNS) {
        if (tflag || pl.t != T_NONE) return KOLMO_ERR_CORRUPT;
        if (codec != C_DNA) {
            if (cl < 4) return KOLMO_ERR_CORRUPT;
            size_t bytes = get32(pay);
            if (bytes > len) return KOLMO_ERR_CORRUPT;
            int error = codec == C_DNA_PREFIX ? frontier_prefix_decode(pay, cl, tbuf, bytes)
                                              : frontier_runs_decode(pay, cl, tbuf, bytes);
            if (error) return KOLMO_ERR_CORRUPT;
            pay = tbuf; cl = bytes;
        }
        if (frontier_dna_decode(pay, cl, out, len)) return KOLMO_ERR_CORRUPT;
    } else
#endif
    if (codec_decompress(x, codec, pay + meta, cl - meta, tgt, dlen)) return KOLMO_ERR_CORRUPT;
    if (tflag == 3) { if (tbl_decode(tbuf, dlen, (uint8_t)pl.a, out, len)) return KOLMO_ERR_CORRUPT; }
    else if (tflag == 4) { if (tbl2_decode(tbuf, dlen, (uint8_t)pl.a, out, len)) return KOLMO_ERR_CORRUPT; }
    else if (tflag == 5) { if (log_decode(tbuf, dlen, out, len)) return KOLMO_ERR_CORRUPT; }
    else if (tflag == 10) {                                    /* minified JSON: decode the split text, drop the newlines */
        size_t k = get32(pay + 4); if (k > len) return KOLMO_ERR_CORRUPT;
        uint8_t *sp = malloc(len + k + 64); if (!sp) return KOLMO_ERR_ALLOC;
        int bad = log_decode(tbuf, dlen, sp, len + k); size_t o = 0;
        for (size_t q = 0, e = len + k; !bad && q < e;) {     /* copy the runs between newlines */
            const uint8_t *nl = memchr(sp + q, '\n', e - q); size_t r = (nl ? (size_t)(nl - sp) : e) - q;
            if (r > len - o) { bad = 1; break; }
            memcpy(out + o, sp + q, r); o += r; q += r + (nl != NULL);
        }
        free(sp);
        if (bad || o != len) return KOLMO_ERR_CORRUPT;
    }
    else if (tflag == 12) { if (lines_decode(tbuf, dlen, out, len)) return KOLMO_ERR_CORRUPT; }
    else if (tflag == 6) { if (img16_decode(tbuf, dlen, out, len)) return KOLMO_ERR_CORRUPT; }
    else if (tflag == 7) { if (rec_decode(tbuf, dlen, out, len)) return KOLMO_ERR_CORRUPT; }
    else if (tflag == 8) e8e9_inv(out, len);
    else if (tflag == 14) a64_inv(out, len, (uint32_t)(pl.a | (pl.b & 15) << 8));   /* ARM64 branches; a, b: the block's page phase */
    else if (tflag == 9) { if (word_decode(tbuf, dlen, out, len)) return KOLMO_ERR_CORRUPT; }
    else if (tflag && pl.t == T_TP) {
        int k = pl.c + 1; int64_t colsz[256];
        if (cl < 4 * (size_t)k) return KOLMO_ERR_CORRUPT;
        for (int j = 0; j < k; j++) colsz[j] = get32(pay + 4 * j);
        if (tflag == 2) {
            int uniform = 1;
            if (k == 256) uniform = tpq_inv_cols(tbuf, len, (uint8_t)pl.a, k, colsz, out, NULL, NULL);
            if (uniform > 0) {
                uint32_t *pos = S->pos = grow(S->pos, &S->pcap, (J->maxraw + 1) * sizeof(uint32_t));
                if (!pos) return KOLMO_ERR_ALLOC;
                if (k != 256) {
                    uint32_t *rows = S->rowbuf = grow(S->rowbuf, &S->rcap, (J->maxraw + 8) * sizeof(uint32_t));
                    if (!rows) return KOLMO_ERR_ALLOC;
                    uniform = tpq_inv_cols(tbuf, len, (uint8_t)pl.a, k, colsz, out, pos, rows);
                }
                if (uniform > 0 && tpq_inv(tbuf, len, (uint8_t)pl.a, k, colsz, out, pos)) return KOLMO_ERR_CORRUPT;
            }
            if (uniform < 0) return KOLMO_ERR_CORRUPT;
        }
        else if (transpose_inv(tbuf, len, (uint8_t)pl.a, k, pl.b, colsz, out)) return KOLMO_ERR_CORRUPT;
    } else if (tflag && pl.t == T_SHUF) {
        size_t u = (size_t)pl.a * pl.b, rows = u ? len / u : 0;
        if (!u || u > 64 * 8 || (pl.a != 2 && pl.a != 4 && pl.a != 8) || pl.b < 1 || pl.b > 8) return KOLMO_ERR_CORRUPT;
        shuffle_inv(tbuf, rows, pl.a, pl.b, pl.c, out);
        memcpy(out + rows * u, tbuf + rows * u, len - rows * u);
    } else if (tflag) return KOLMO_ERR_CORRUPT;
    if (!P->psum && blk_sum(out, len) != get32(e + 8)) return KOLMO_ERR_CHECKSUM;
    return 0;
}

/* A FASTQ family block decodes its stream slices as model jobs on up to J->fqthreads threads, and each job holds a
 * model as large as the one job the frame declares (memneed.c: 4 raw + 32 MiB besides the buffers). The first job
 * is the block's own reservation; each further one is reserved with the governor only if it fits now, so the call
 * stays under its limit (-M) and runs one job at a time when memory is short. The output does not depend on it.
 * Returns the jobs granted; *extra jobs of *each bytes were reserved (kmem_release(*each) once per extra job). */
static int fq_threads(const djob_t *J, uint32_t i, int *extra, uint64_t *each) {
    *extra = 0; *each = 0;
    if (J->P->idx[(size_t)i * IDX + 12] != C_FQ || J->fqthreads <= 1) return J->fqthreads;
    uint64_t raw = get32(J->P->idx + (size_t)i * IDX); *each = 4 * raw + 32 * KMEM_MIB;
    while (1 + *extra < J->fqthreads && kmem_try_reserve(*each, J->memcap)) (*extra)++;
    return 1 + *extra;
}
static void *decompress_worker(void *arg) {
    djob_t *J = arg; tls_t *S = tls_begin();
    if (!S) { atomic_store(&J->err, KOLMO_ERR_ALLOC); return NULL; }
    uint8_t *tbuf = S->tbuf = grow(S->tbuf, &S->tcap, J->maxraw + TBL_SLACK(J->maxraw) + 64);
    int buffered = J->clip_hi || J->output_fd >= 0;
    /* a range read decodes a block that lies wholly inside the range straight into the caller's buffer; the block
     * buffer (rbuf) is taken only for a block cut by the range or written to a descriptor */
    uint8_t *rbuf = NULL;
    uint8_t *packed = J->input_fd >= 0 ? malloc(J->maxcompressed ? J->maxcompressed : 1) : NULL;
    if ((J->input_fd >= 0 && !packed) || !tbuf) { free(packed); atomic_store(&J->err, KOLMO_ERR_ALLOC); tls_end(S); return NULL; }
    codec_ctx *xp = &S->x;
    xp->threads = J->fqthreads;                                            /* threads left over per block (BWT) */
    /* a context-mixing model larger than the frame declares (or, undeclared, than the limit) is refused unallocated */
    kmem_tls_dec_limit = J->P->memd ? J->P->memd : J->memcap == KMEM_UNLIMITED ? 0 : J->memcap;
    kmem_tls_dec_cap = J->memcap == KMEM_UNLIMITED ? 0 : J->memcap;   /* kimg's error rows (codecs/kimg.c) */
    const int cmm0 = kmem_tls_cmmap; kmem_tls_cmmap = J->cmmap;   /* the caller's (font frames' nested frames), restored below */
    for (;;) {
        uint32_t k = atomic_fetch_add(&J->next, 1); if (k >= J->hi - J->lo) break;
        uint32_t i = J->order ? J->order[k] : J->lo + k;   /* every block is written at its own offset: any order */
        if (atomic_load(&J->err)) break;
        int r;
        const uint8_t *payload;
        if (packed) {
            size_t bytes = J->P->poff[i + 1] - J->P->poff[i];
            if (read_block(J->input_fd, packed, bytes, J->P->poff[i])) { atomic_store(&J->err, KOLMO_ERR_IO); break; }
            payload = packed;
        } else payload = J->src + J->P->poff[i];
        /* the governor: this block's working set is reserved before it decodes (fewer blocks at once when memory is
         * short, one always); a figure above the frame's declaration is refused */
        int64_t need = blk_dec_admit(J->P, i, payload, J->memcap);
        if (need < 0) { atomic_store(&J->err, (int)need); break; }
        kmem_reserve((uint64_t)need, J->memcap); kmem_tls_job = 1;
        int fq_extra; uint64_t fq_each; int fqt = fq_threads(J, i, &fq_extra, &fq_each);
        const uint64_t b0 = J->P->roff[i], b1 = J->P->roff[i + 1];
        /* a zero-length block is decoded (its payload, codec and checksum must give no bytes) into a buffer of its own:
         * it writes nothing, and the output may be a null pointer (a frame of original size 0), which no codec's memcpy
         * may receive, not even for 0 bytes */
        uint8_t none[16];
        if (b1 == b0) r = decode_block(J, i, xp, S, payload, tbuf, none, fqt);
        else if (!buffered) r = decode_block(J, i, xp, S, payload, tbuf, J->dst + b0, fqt);
        else if (J->output_fd < 0 && J->clip_lo <= b0 && b1 <= J->clip_hi)   /* whole block inside the range */
            r = decode_block(J, i, xp, S, payload, tbuf, J->dst + (b0 - J->clip_lo), fqt);
        else if (!rbuf && !(rbuf = S->rbuf = grow(S->rbuf, &S->rbcap, J->maxraw + 64))) r = KOLMO_ERR_ALLOC;
        else {                                               /* range read: decode block, copy the overlap */
            r = decode_block(J, i, xp, S, payload, tbuf, rbuf, fqt);
            if (!r && J->output_fd >= 0) {
                r = write_block(J->output_fd, rbuf, J->P->roff[i + 1] - J->P->roff[i], J->P->roff[i]);
            } else if (!r) {
                uint64_t a = J->clip_lo > b0 ? J->clip_lo : b0, z = J->clip_hi < b1 ? J->clip_hi : b1;
                memcpy(J->dst + (a - J->clip_lo), rbuf + (a - b0), z - a);
            }
        }
        while (fq_extra--) kmem_release(fq_each);
        kmem_tls_job = 0; kmem_release((uint64_t)need);
        if (r) atomic_store(&J->err, r);
    }
    kmem_tls_dec_limit = 0; kmem_tls_dec_cap = 0; kmem_tls_cmmap = cmm0;
    free(packed);
    tls_end(S);
    return NULL;
}

/* Rules 1 and 2 (docs/MEMORY-MODEL.md), before anything is allocated: the index must agree with what the header
 * declares (no block's buffers above the declared figure), and the declared figure (or, for a frame that declares
 * nothing, the largest block's buffers) must fit the limit. 0, KOLMO_ERR_CORRUPT or KOLMO_ERR_MEMORY. */
static int frame_admit(const parsed_t *P, uint64_t maxraw, uint64_t memcap) {
    uint64_t floor = blk_dec_floor(maxraw);
    if (P->memd && floor > P->memd) return KOLMO_ERR_CORRUPT;
    if ((P->memd ? P->memd : floor) > memcap) return KOLMO_ERR_MEMORY;
    return 0;
}
/* run_decode's range argument: 0 decodes the whole frame; 1 the bytes [lo, hi) (kolmo_read_range: the blocks that
 * overlap them, so not a zero-length block at either end); RD_BLOCKS the blocks lo .. hi - 1 by index, every one of
 * them, zero-length blocks included (the stream decoder's windows: dst receives their bytes, offsets roff[lo] up to
 * roff[hi] of the original). A decoder of the whole output decodes every block, as kolmo_decompress does. */
#define RD_BLOCKS 2
static int64_t run_decode(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, int threads, uint64_t lo, uint64_t hi, int range,
                          const kolmo_decode_limits *limits);
/* A nested frame inside a whole frame's block (q, n bytes): its header and index checked (frame_head), its payloads
 * ending inside the n bytes (frame_head lets them run past the bytes it is given), and none of its blocks itself a
 * whole frame of any kind (no recursion: codec_is_whole_frame), all before anything is allocated from its figures.
 * *orig: its original size; *end: the offset just past its last payload (a decoder of one nested frame also requires
 * *end == n). 0, or -1 for a frame to refuse. The one check every whole-frame decoder uses. */
static int nested_frame_ok(const uint8_t *q, size_t n, uint64_t *orig, uint64_t *end) {
    if (frame_head(q, n, orig, end) || !*end || *end > n) return -1;
    for (uint32_t i = 0, nb = get32(q + 20); i < nb; i++)
        if (codec_is_whole_frame(q[HDR + (size_t)i * IDX + 12])) return -1;
    return 0;
}
/* the single codec-20 (or 54) block of a frame: the payload's plan bytes are 0, the rest is a Kolmo frame of the kvid
 * layout (or of the font layout, transforms/font.c) */
static int64_t vid_decode_frame(const parsed_t *P, const uint8_t *src, int input_fd, uint8_t *dst, int output_fd, int threads,
                                uint64_t lo, uint64_t hi, int range, const kolmo_decode_limits *limits) {
    const uint8_t *e = P->idx; size_t raw = get32(e), cl = (size_t)(P->poff[1] - P->poff[0]);
    if (P->psum || e[13] || cl < 4 + HDR + IDX || raw != P->orig) return KOLMO_ERR_CORRUPT;
    uint8_t *pb = NULL, *t = NULL, *full = NULL; const uint8_t *pay; int64_t ret = KOLMO_ERR_CORRUPT;
    if (input_fd >= 0) {
        pb = malloc(cl); if (!pb) return KOLMO_ERR_ALLOC;
        if (read_block(input_fd, pb, cl, (off_t)P->poff[0])) { free(pb); return KOLMO_ERR_IO; }
        pay = pb;
    } else pay = src + P->poff[0];
    if (pay[0] != T_NONE || pay[1] || pay[2] || pay[3]) goto out;
    /* the nested frame (nested_frame_ok) never holds a whole frame and ends exactly at the end of this block; the
     * layout is the input plus 4 bytes and one byte per strip, at most one per sample. A font frame (54): the layout
     * is coded as up to KFN_NS + 1 frames one after the other (core/compress.c), each checked the same way; their
     * original sizes add up to the layout's */
    uint64_t pend[KFN_NS + 1], porig[KFN_NS + 1]; int np = 0;
    int64_t tn = 0;
    if (e[12] == C_FONT) {
        uint64_t at = 0;
        while (at < cl - 4) {
            uint64_t o, en;
            if (np == KFN_NS + 1 || nested_frame_ok(pay + 4 + at, (size_t)(cl - 4 - at), &o, &en) || o > 2 * (uint64_t)raw + 4096) goto out;
            at += en; tn += (int64_t)o; pend[np] = at; porig[np++] = o;
        }
        if (!np) goto out;
    } else {
        uint64_t o, en;
        if (nested_frame_ok(pay + 4, cl - 4, &o, &en) || en != (uint64_t)(cl - 4) || o > (uint64_t)INT64_MAX) goto out;
        tn = (int64_t)o;
    }
    if (tn <= 0 || (uint64_t)tn > 2 * (uint64_t)raw + 4096) goto out;
    /* Memory (docs/MEMORY-MODEL.md): the layout (tn), the output and the inverse's copy (2 raw) are this frame's own
     * buffers, as the encoder counts them in the figure it declares (core/compress.c); the nested frame decodes under
     * what is left of the limit. The governor is not used here: the nested blocks reserve with it themselves. */
    uint64_t memcap = kmem_limit_of(limits ? limits->max_memory : 0), own = 2 * (uint64_t)raw + (uint64_t)tn;
    if (own > memcap) { ret = KOLMO_ERR_MEMORY; goto out; }
    /* a font frame also stays inside its own declared figure (frame_admit checked it against the limit): the encoder
     * declares the nested frames' largest figure plus own (core/compress.c, font_compress_frame), so own above it is a
     * damaged frame, the nested frames decode under what the figure leaves beside own, and the layout's model
     * (kfont_inv_budget) gets what it leaves beside the layout and the output */
    uint64_t fcap = memcap;
    if (e[12] == C_FONT && P->memd) {
        if (own > P->memd) goto out;
        if (P->memd < fcap) fcap = P->memd;
    }
    t = malloc((size_t)tn); full = !range && output_fd < 0 ? dst : malloc(raw ? raw : 1);
    if (!t || !full) { ret = KOLMO_ERR_ALLOC; goto out; }
    {   /* the caller's limits apply inside (the size limit to the outer frame, already checked: tn is bounded by raw) */
        kolmo_decode_limits in = limits ? *limits : (kolmo_decode_limits){0}; in.max_output_bytes = 0;
        if (fcap != KMEM_UNLIMITED) in.max_memory = fcap - own > 0 ? fcap - own : 1;
        if (e[12] == C_FONT) {
            /* the nested frames decode one after the other: their context-mixing models take mapped pages, given back
             * when each is freed, so the next frame's model does not sit beside the last one's freed memory */
            uint64_t to = 0; int64_t d = 0;
            const int cmm0 = kmem_tls_cmmap; kmem_tls_cmmap = 1;
            for (int k = 0; k < np; k++) {
                uint64_t a = k ? pend[k - 1] : 0;
                d = run_decode(pay + 4 + a, -1, (size_t)(pend[k] - a), t + to, -1, threads, 0, 0, 0, &in);
                if (d < 0 || (uint64_t)d != porig[k]) break;
                to += porig[k]; tls_drop();
            }
            kmem_tls_cmmap = cmm0;
            if (to != (uint64_t)tn) { if (d == KOLMO_ERR_LIMIT || d == KOLMO_ERR_MEMORY || d == KOLMO_ERR_ALLOC) ret = d; goto out; }
        } else {
            int64_t d = run_decode(pay + 4, -1, cl - 4, t, -1, threads, 0, 0, 0, &in);
            if (d != tn) { if (d == KOLMO_ERR_LIMIT || d == KOLMO_ERR_MEMORY || d == KOLMO_ERR_ALLOC) ret = d; goto out; }
        }
    }
    if (e[12] == C_FONT ? kfont_inv_budget(t, (size_t)tn, full, raw, fcap == KMEM_UNLIMITED ? 0 : fcap - (uint64_t)tn - raw)
                        : kv_inverse(t, (size_t)tn, full, raw, threads > 0 ? threads : default_threads())) goto out;
    if (blk_sum(full, raw) != get32(e + 8)) { ret = KOLMO_ERR_CHECKSUM; goto out; }
    if (range) { if (hi > raw || lo > hi) goto out; memcpy(dst, full + lo, (size_t)(hi - lo)); ret = (int64_t)(hi - lo); }
    else if (output_fd >= 0) { int w = write_block(output_fd, full, raw, 0); ret = w ? w : (int64_t)raw; }
    else ret = (int64_t)raw;
out:
    free(pb); free(t); if (full != dst) free(full); return ret;
}
/* the single codec-57 block of a frame: the payload's plan bytes are 0, the rest is a Kolmo frame of the columnar
 * layout (codecs/kcol.c), whose inverse rebuilds the Parquet or Arrow IPC file */
static int64_t kcol_decode_frame(const parsed_t *P, const uint8_t *src, int input_fd, uint8_t *dst, int output_fd, int threads,
                                 uint64_t lo, uint64_t hi, int range, const kolmo_decode_limits *limits) {
    const uint8_t *e = P->idx; size_t raw = get32(e), cl = (size_t)(P->poff[1] - P->poff[0]);
    if (P->psum || e[13] || cl < 4 + HDR + IDX || raw != P->orig) return KOLMO_ERR_CORRUPT;
    uint8_t *pb = NULL, *t = NULL, *full = NULL; const uint8_t *pay; int64_t ret = KOLMO_ERR_CORRUPT;
    if (input_fd >= 0) {
        pb = malloc(cl); if (!pb) return KOLMO_ERR_ALLOC;
        if (read_block(input_fd, pb, cl, (off_t)P->poff[0])) { free(pb); return KOLMO_ERR_IO; }
        pay = pb;
    } else pay = src + P->poff[0];
    if (pay[0] != T_NONE || pay[1] || pay[2] || pay[3]) goto out;
    /* the rest of the payload is one whole nested frame (nested_frame_ok): it holds no whole frame and ends exactly at
     * the end of this block */
    int64_t tn;
    { uint64_t o, en;
      if (nested_frame_ok(pay + 4, cl - 4, &o, &en) || en != (uint64_t)(cl - 4) || o > (uint64_t)INT64_MAX) goto out;
      tn = (int64_t)o; }
    if (tn <= 0 || (uint64_t)tn > kc_layout_max(raw)) goto out;
    /* Memory (docs/MEMORY-MODEL.md): the layout (tn), the output and, until the layout is decoded, the payload (2 raw at
     * most: its compressed payload is freed before the output is allocated) are this frame's own buffers, as the
     * encoder counts them in the figure it declares (core/compress.c); the nested frame decodes under what is left of
     * the limit. A columnar frame always declares its figure: the nested frame's, these buffers and the scratch of
     * its largest Snappy page (kc_scratch). The layout's size and, in kc_inverse, every page's are read from the
     * stream, so each is checked against the declared figure before it is allocated: a frame that needs more is
     * corrupt. */
    uint64_t memcap = kmem_limit_of(limits ? limits->max_memory : 0), own = 2 * (uint64_t)raw + (uint64_t)tn, scratch = 0;
    {
        const uint64_t inner = kmem_declared(pay[4 + 11]);
        if (!P->memd || inner > P->memd || own > P->memd - inner) goto out;
        scratch = P->memd - inner - own;
    }
    if (own > memcap) { ret = KOLMO_ERR_MEMORY; goto out; }
    t = malloc((size_t)tn);
    if (!t) { ret = KOLMO_ERR_ALLOC; goto out; }
    {   /* the caller's limits apply inside (the size limit to the outer frame, already checked: tn is bounded by raw) */
        kolmo_decode_limits in = limits ? *limits : (kolmo_decode_limits){0}; in.max_output_bytes = 0;
        if (memcap != KMEM_UNLIMITED) in.max_memory = memcap - own > 0 ? memcap - own : 1;
        int64_t d = run_decode(pay + 4, -1, cl - 4, t, -1, threads, 0, 0, 0, &in);
        if (d != tn) { if (d == KOLMO_ERR_LIMIT || d == KOLMO_ERR_MEMORY || d == KOLMO_ERR_ALLOC) ret = d; goto out; }
    }
    free(pb); pb = NULL;                                        /* the payload is decoded: only the layout and the output remain */
    full = !range && output_fd < 0 ? dst : malloc(raw ? raw : 1);
    if (!full) { ret = KOLMO_ERR_ALLOC; goto out; }
    if (kc_inverse(t, (size_t)tn, full, raw, scratch, NULL)) goto out;
    if (blk_sum(full, raw) != get32(e + 8)) { ret = KOLMO_ERR_CHECKSUM; goto out; }
    if (range) { if (hi > raw || lo > hi) goto out; memcpy(dst, full + lo, (size_t)(hi - lo)); ret = (int64_t)(hi - lo); }
    else if (output_fd >= 0) { int w = write_block(output_fd, full, raw, 0); ret = w ? w : (int64_t)raw; }
    else ret = (int64_t)raw;
out:
    free(pb); free(t); if (full != dst) free(full); return ret;
}
/* the single block of a PDF frame (codec 20 with tflag 15): the payload's plan bytes are 12, 0, 0, 0, the rest is a
 * Kolmo frame of the PDX1 layout (algo/pdfflate.h), whose inverse gives the file */
static int64_t pdf_decode_frame(const parsed_t *P, const uint8_t *src, int input_fd, uint8_t *dst, int output_fd, int threads,
                                uint64_t lo, uint64_t hi, int range, const kolmo_decode_limits *limits) {
    const uint8_t *e = P->idx; size_t raw = get32(e), cl = (size_t)(P->poff[1] - P->poff[0]);
    if (P->psum || e[13] != TF_PDF || cl < 4 + HDR + IDX || raw != P->orig) return KOLMO_ERR_CORRUPT;
    uint8_t *pb = NULL, *t = NULL, *full = NULL; const uint8_t *pay; int64_t ret = KOLMO_ERR_CORRUPT; uint64_t sc = 0;
    if (input_fd >= 0) {
        pb = malloc(cl); if (!pb) return KOLMO_ERR_ALLOC;
        if (read_block(input_fd, pb, cl, (off_t)P->poff[0])) { free(pb); return KOLMO_ERR_IO; }
        pay = pb;
    } else pay = src + P->poff[0];
    if (pay[0] != T_PDF || pay[1] > (PDFD_HAS_REFLATE | PDFD_HAS_JPEG) || pay[2] || pay[3]) goto out;
    /* the nested frame (nested_frame_ok) never holds a whole frame and ends exactly at the end of this block */
    uint64_t tno = 0, tend = 0;
    if (nested_frame_ok(pay + 4, cl - 4, &tno, &tend) || tend != (uint64_t)(cl - 4) || tno > (uint64_t)INT64_MAX) goto out;
    int64_t tn = (int64_t)tno;
    if (tn < 6 || (uint64_t)tn > PDF_LAYOUT_MAX(raw)) goto out;
    /* Memory (docs/MEMORY-MODEL.md): the layout, the output and the inverse's state are this frame's own buffers, as
     * the encoder counts them in the figure it declares; the nested frame decodes under what is left of the limit. */
    uint64_t memcap = kmem_limit_of(limits ? limits->max_memory : 0), own = (uint64_t)raw + (uint64_t)tn + PDF_DEC_SCRATCH;
    /* ... and nothing is allocated from the nested header's lengths before they are held against the figure this
     * frame declares (the encoder writes the nested frame's figure, the output, the layout and the recipe's scratch,
     * rounded up: core/compress.c). A frame whose layout or nested frame needs more than it declares is forged or
     * damaged; one that declares nothing is not a PDF frame this encoder wrote. */
    const uint64_t nd = kmem_declared(pay[4 + 11]);
    if (!P->memd || nd + own > P->memd) goto out;
    if (own > memcap) { ret = KOLMO_ERR_MEMORY; goto out; }
    t = malloc((size_t)tn); full = !range && output_fd < 0 ? dst : malloc(raw ? raw : 1);
    if (!t || !full) { ret = KOLMO_ERR_ALLOC; goto out; }
    {
        kolmo_decode_limits in = limits ? *limits : (kolmo_decode_limits){0}; in.max_output_bytes = 0;
        if (memcap != KMEM_UNLIMITED) in.max_memory = memcap - own > 0 ? memcap - own : 1;
        /* No bound of the route's own on the nested frame: its blocks decode side by side, as many as the threads and
         * the caller's limit allow, as in any frame of several blocks. (Until the timing verdict it decoded under the
         * encoder's 256 MiB: two blocks at a time whatever the thread count.) One block at a time fits the declared
         * figure; each more costs one block's tables. */
        int64_t d = run_decode(pay + 4, -1, cl - 4, t, -1, threads, 0, 0, 0, &in);
        if (d != tn) { if (d == KOLMO_ERR_LIMIT || d == KOLMO_ERR_MEMORY || d == KOLMO_ERR_ALLOC) ret = d; goto out; }
    }
    {   /* the recipe names what the inverse allocates (reconstructed streams, font programs): counted before it runs */
        int has = 0; sc = kolmo_pdfd_scratch(t, (size_t)tn, &pdf_codecs, &has);
        if (!sc || has != pay[1]) goto out;                    /* the plan names what the recipe holds (the cost a reader counts) */
        if (nd + (uint64_t)raw + (uint64_t)tn + sc > P->memd) goto out;   /* more scratch than the frame declares */
        if ((uint64_t)raw + (uint64_t)tn + sc > memcap) { ret = KOLMO_ERR_MEMORY; goto out; }
    }
    {   /* The streams are rebuilt side by side when there are threads and memory for it (the bytes are the same):
         * every worker beyond the first needs the recipe's scratch figure again, and a batch's rebuilt streams wait
         * in buffers of their own, about twice `bm` bytes at most, until they are written in order. One worker
         * needs what the frame declares, which was checked above. */
        size_t on = 0; int pw = threads > 0 ? threads : default_threads(); uint64_t bm = PDFD_PAR_MEM;
        if (memcap != KMEM_UNLIMITED) {
            const uint64_t left = memcap - ((uint64_t)raw + (uint64_t)tn + sc);
            while (pw > 1 && (uint64_t)(pw - 1) * sc > left / 2) pw--;      /* the workers' scratch: half of what is left */
            const uint64_t rest = (left - (uint64_t)(pw - 1) * sc) / 2;      /* the buffers: what remains, counted twice */
            if (rest < bm) bm = rest;
            if (bm < (64u << 10)) pw = 1;
        }
        if (kolmo_pdfd_inverse_into_mt(t, (size_t)tn, full, raw, &on, &pdf_codecs, pw, bm) || on != raw) goto out;
    }
    if (blk_sum(full, raw) != get32(e + 8)) { ret = KOLMO_ERR_CHECKSUM; goto out; }
    if (range) { if (hi > raw || lo > hi) goto out; memcpy(dst, full + lo, (size_t)(hi - lo)); ret = (int64_t)(hi - lo); }
    else if (output_fd >= 0) { int w = write_block(output_fd, full, raw, 0); ret = w ? w : (int64_t)raw; }
    else ret = (int64_t)raw;
out:
    free(pb); free(t); if (full != dst) free(full); return ret;
}
/* the single codec-53 block of a frame: the payload's plan bytes are 0, the rest is a Kolmo frame of the SQLite
 * layout (transforms/sqlite.c), whose inverse rebuilds the database */
static int64_t sql_decode_frame(const parsed_t *P, const uint8_t *src, int input_fd, uint8_t *dst, int output_fd, int threads,
                                uint64_t lo, uint64_t hi, int range, const kolmo_decode_limits *limits) {
    const uint8_t *e = P->idx; size_t raw = get32(e), cl = (size_t)(P->poff[1] - P->poff[0]); (void)threads;
    if (P->psum || e[13] || cl < 4 + HDR + IDX || raw != P->orig) return KOLMO_ERR_CORRUPT;
    uint8_t *pb = NULL, *t = NULL, *full = NULL; const uint8_t *pay; int64_t ret = KOLMO_ERR_CORRUPT;
    if (input_fd >= 0) {
        pb = malloc(cl); if (!pb) return KOLMO_ERR_ALLOC;
        if (read_block(input_fd, pb, cl, (off_t)P->poff[0])) { free(pb); return KOLMO_ERR_IO; }
        pay = pb;
    } else pay = src + P->poff[0];
    if (pay[0] != T_NONE || pay[1] || pay[2] || pay[3]) goto out;
    /* the nested frame (nested_frame_ok) never holds a whole frame and ends exactly at the end of this block; the
     * layout is at most 3 raw + 1 MiB */
    int64_t tn;
    { uint64_t o, en;
      if (nested_frame_ok(pay + 4, cl - 4, &o, &en) || en != (uint64_t)(cl - 4)) goto out;
      tn = (int64_t)o; }
    if (tn <= 0 || (uint64_t)tn > 3 * (uint64_t)raw + ((uint64_t)1 << 20)) goto out;
    uint64_t memcap = kmem_limit_of(limits ? limits->max_memory : 0), own = 2 * (uint64_t)raw + (uint64_t)tn;
    /* every allocation below (the layout, the output, the inverse's tables: at most the layout's and the database's
     * sizes) and the nested frame's own figure are covered by the figure this frame declares, which the encoder writes
     * as their sum rounded up: a frame asking for more than it declares is forged or damaged */
    if (!P->memd || own + kmem_declared(pay[4 + 11]) > P->memd) goto out;
    if (own > memcap) { ret = KOLMO_ERR_MEMORY; goto out; }
    t = malloc((size_t)tn); full = !range && output_fd < 0 ? dst : malloc(raw ? raw : 1);
    if (!t || !full) { ret = KOLMO_ERR_ALLOC; goto out; }
    {
        kolmo_decode_limits in = limits ? *limits : (kolmo_decode_limits){0}; in.max_output_bytes = 0;
        if (memcap != KMEM_UNLIMITED) in.max_memory = memcap - own > 0 ? memcap - own : 1;
        /* one thread: the layout's two parts (plan/meta.c, mt_ksql) decoded at once hold two context-mixing models
         * besides the layout and the database (1.105x the normal path's decode peak at -T4 on an 8 MB database); one
         * after the other the peak is the larger model, and the route still decodes faster than the normal path */
        int64_t d = run_decode(pay + 4, -1, cl - 4, t, -1, 1, 0, 0, 0, &in);
        if (d != tn) { if (d == KOLMO_ERR_LIMIT || d == KOLMO_ERR_MEMORY || d == KOLMO_ERR_ALLOC) ret = d; goto out; }
    }
    if (sq_inverse(t, (size_t)tn, full, raw)) goto out;
    if (blk_sum(full, raw) != get32(e + 8)) { ret = KOLMO_ERR_CHECKSUM; goto out; }
    if (range) { if (hi > raw || lo > hi) goto out; memcpy(dst, full + lo, (size_t)(hi - lo)); ret = (int64_t)(hi - lo); }
    else if (output_fd >= 0) { int w = write_block(output_fd, full, raw, 0); ret = w ? w : (int64_t)raw; }
    else ret = (int64_t)raw;
out:
    free(pb); free(t); if (full != dst) free(full); return ret;
}
/* the single codec-58 block of a frame: the payload's plan bytes are 0, the rest is a Kolmo frame of the SRB1 layout
 * (algo/srb.h), whose streams are rebuilt into the original */
static int64_t srb_decode_frame(const parsed_t *P, const uint8_t *src, int input_fd, uint8_t *dst, int output_fd, int threads,
                                uint64_t lo, uint64_t hi, int range, const kolmo_decode_limits *limits) {
    const uint8_t *e = P->idx; size_t raw = get32(e), cl = (size_t)(P->poff[1] - P->poff[0]);
    if (P->psum || e[13] || cl < 4 + HDR + IDX || raw != P->orig) return KOLMO_ERR_CORRUPT;
    uint8_t *pb = NULL, *t = NULL, *full = NULL; const uint8_t *pay; int64_t ret = KOLMO_ERR_CORRUPT;
    if (input_fd >= 0) {
        pb = malloc(cl); if (!pb) return KOLMO_ERR_ALLOC;
        if (read_block(input_fd, pb, cl, (off_t)P->poff[0])) { free(pb); return KOLMO_ERR_IO; }
        pay = pb;
    } else pay = src + P->poff[0];
    if (pay[0] != T_NONE || pay[1] || pay[2] || pay[3]) goto out;
    /* the nested frame (nested_frame_ok) never holds a whole frame and ends exactly at the end of this block */
    int64_t tn;
    { uint64_t o, en;
      if (nested_frame_ok(pay + 4, cl - 4, &o, &en) || en != (uint64_t)(cl - 4) || o > (uint64_t)INT64_MAX) goto out;
      tn = (int64_t)o; }
    /* the layout is at most SRB_LAYOUT_FACTOR x the original + slack (algo/srb.h) */
    if (tn <= 0 || (uint64_t)tn > (uint64_t)SRB_LAYOUT_FACTOR * raw + 2 * (uint64_t)SRB_LAYOUT_SLACK) goto out;
    /* Memory, before anything sized by the stream is allocated. The frame declares (byte 11) the nested frame's figure
     * + 2 x original + layout + 4 x recipe + SRB_DEC_WORK (srb_dec_need, core/compress.c); a frame whose own needs pass what it declares is
     * corrupt. Then each phase against the caller's limit: the nested decode holds the layout (and the payload read
     * from a file) besides its own figure, which it checks under what is left; the rebuild holds the layout, the output
     * (at most the original), one stream's re-encoding (at most the original) and SRB_DEC_WORK (algo/srb.c). */
    const uint64_t nested = kmem_declared(pay[4 + 11]);
    uint64_t rebuild = srb_dec_need(raw, (uint64_t)tn, 0);   /* the parameters' share once the recipe's length is known */
    if (!P->memd || nested + rebuild > P->memd) goto out;
    uint64_t memcap = kmem_limit_of(limits ? limits->max_memory : 0), held = (uint64_t)tn + (pb ? cl : 0);
    if (rebuild > memcap || held >= memcap) { ret = KOLMO_ERR_MEMORY; goto out; }
    t = malloc((size_t)tn);
    if (!t) { ret = KOLMO_ERR_ALLOC; goto out; }
    {
        kolmo_decode_limits in = limits ? *limits : (kolmo_decode_limits){0}; in.max_output_bytes = 0;
        if (memcap != KMEM_UNLIMITED) in.max_memory = memcap - held;
        int64_t d = run_decode(pay + 4, -1, cl - 4, t, -1, threads, 0, 0, 0, &in);
        if (d != tn) { if (d == KOLMO_ERR_LIMIT || d == KOLMO_ERR_MEMORY || d == KOLMO_ERR_ALLOC) ret = d; goto out; }
    }
    free(pb); pb = NULL;   /* the payload is not needed for the rebuild */
    /* the parameters, read from the recipe one stream at a time, take at most SRB_PARAM_FACTOR x its length: counted in
     * the declaration as the encoder counts it, and against the limit */
    { uint64_t rl; if (srb_recipe_len(t, (size_t)tn, &rl)) goto out;
      rebuild = srb_dec_need(raw, (uint64_t)tn, rl);
      if (nested + rebuild > P->memd) goto out;
      if (rebuild > memcap) { ret = KOLMO_ERR_MEMORY; goto out; } }
    { size_t fn = 0; int r = srb_inverse(t, (size_t)tn, raw, &full, &fn);
      if (r == -2) { ret = KOLMO_ERR_ALLOC; goto out; }
      if (r || fn != raw) goto out; }
    free(t); t = NULL;
    if (blk_sum(full, raw) != get32(e + 8)) { ret = KOLMO_ERR_CHECKSUM; goto out; }
    if (range) { if (hi > raw || lo > hi) goto out; memcpy(dst, full + lo, (size_t)(hi - lo)); ret = (int64_t)(hi - lo); }
    else if (output_fd >= 0) { int w = write_block(output_fd, full, raw, 0); ret = w ? w : (int64_t)raw; }
    else { memcpy(dst, full, raw); ret = (int64_t)raw; }
out:
    free(pb); free(t); free(full); return ret;
}
static int64_t run_decode(const uint8_t *src, int input_fd, size_t n, uint8_t *dst, int output_fd, int threads, uint64_t lo, uint64_t hi, int range,
                          const kolmo_decode_limits *limits) {
    parsed_t P; int r = parse(src, n, &P, limits); if (r) return r;
    uint32_t first = 0, last = P.nb;
    if (range == RD_BLOCKS) {                                   /* blocks by index: their bytes are the range */
        if (lo >= hi || hi > P.nb) { free(P.poff); free(P.roff); return KOLMO_ERR_CORRUPT; }
        first = (uint32_t)lo; last = (uint32_t)hi; lo = P.roff[first]; hi = P.roff[last];
    }
    if (P.nb == 1 && codec_is_whole_frame(P.idx[12])) {          /* format 2: a whole frame (codec_is_whole_frame), decoded whole */
        /* admitted like every frame before anything is allocated (its declared figure covers the nested frame) */
        int a = frame_admit(&P, P.orig, kmem_limit_of(limits ? limits->max_memory : 0));
        if (a) { free(P.poff); free(P.roff); return a; }
        const int wc = P.idx[12];
        int64_t vr = wc == C_VID && P.idx[13] == TF_PDF ? pdf_decode_frame(&P, src, input_fd, dst, output_fd, threads, lo, hi, range, limits)
                   : wc == C_VID || wc == C_FONT ? vid_decode_frame(&P, src, input_fd, dst, output_fd, threads, lo, hi, range, limits)
                   : wc == C_SQL ? sql_decode_frame(&P, src, input_fd, dst, output_fd, threads, lo, hi, range, limits)
                   : wc == C_SRB ? srb_decode_frame(&P, src, input_fd, dst, output_fd, threads, lo, hi, range, limits)
                   : wc == C_KCOL ? kcol_decode_frame(&P, src, input_fd, dst, output_fd, threads, lo, hi, range, limits)
                   : KOLMO_ERR_CORRUPT;                         /* a whole-frame id with no decoder in this build */
        free(P.poff); free(P.roff); return vr;
    }
    djob_t J = {0}; J.src = src; J.P = &P; J.input_fd = input_fd; J.dst = dst; J.output_fd = output_fd;
    for (uint32_t i = 0; i < P.nb; i++) {
        size_t raw = P.roff[i + 1] - P.roff[i], stored = P.poff[i + 1] - P.poff[i];
        if (raw > J.maxraw) J.maxraw = raw;
        if (stored > J.maxcompressed) J.maxcompressed = stored;
    }
    /* Rule 1 and 2 (docs/MEMORY-MODEL.md), before anything is allocated: the index must agree with what the header
     * declares, and the declared figure must fit the limit, or the call stops with KOLMO_ERR_MEMORY and
     * kolmo_decode_memory gives the figure. Within it, the governor sets how many blocks decode at once. */
    J.memcap = kmem_limit_of(limits ? limits->max_memory : 0); J.cmmap = kmem_tls_cmmap;
    { int a = frame_admit(&P, J.maxraw, J.memcap); if (a) { free(P.poff); free(P.roff); return a; } }
    if (range == RD_BLOCKS) { J.lo = first; J.hi = last; J.clip_lo = lo; J.clip_hi = hi; }
    else if (range) {
        uint32_t a = 0, b = P.nb;
        while (a < P.nb && P.roff[a + 1] <= lo) a++;
        b = a; while (b < P.nb && P.roff[b] < hi) b++;
        J.lo = a; J.hi = b; J.clip_lo = lo; J.clip_hi = hi;
    } else { J.lo = 0; J.hi = P.nb; }
    atomic_init(&J.next, 0); atomic_init(&J.err, 0);
    int nt = threads > 0 ? threads : default_threads(), nblk = (int)(J.hi - J.lo < 256 ? J.hi - J.lo : 256);
    J.fqthreads = nblk > 0 && nt / nblk > 0 ? nt / nblk : 1;    /* threads left over per block (FASTQ family blocks) */
    uint32_t *order = NULL, *tmp = NULL, m = J.hi - J.lo;
    if (nt > 1 && m > 1 && (order = malloc((size_t)m * 2 * sizeof *order))) {
        /* longest first: the last blocks to start are short ones, so threads do not idle behind one long tail block.
         * A stable bottom-up merge sort (equal blocks keep their order) */
        tmp = order + m;
        for (uint32_t k = 0; k < m; k++) order[k] = J.lo + k;
#define DLEN(b) (P.roff[(b) + 1] - P.roff[(b)])
        for (uint32_t w = 1; w < m; w *= 2) {
            for (uint32_t a = 0; a < m; a += 2 * w) {
                uint32_t b = a + w < m ? a + w : m, e = a + 2 * w < m ? a + 2 * w : m, x = a, y = b, t = a;
                while (x < b || y < e) tmp[t++] = y >= e || (x < b && DLEN(order[x]) >= DLEN(order[y])) ? order[x++] : order[y++];
            }
            uint32_t *sw = order; order = tmp; tmp = sw;
        }
#undef DLEN
        J.order = order;
    }
    run_pool(decompress_worker, &J, nt, J.hi - J.lo);
    free(order < tmp ? order : tmp);
    free(P.poff); free(P.roff);
    r = atomic_load(&J.err);
    return r ? r : (int64_t)(range ? hi - lo : P.orig);
}

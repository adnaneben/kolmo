/* libFuzzer target: PDF frames (plan type 12, tflag 15; FORMAT.md 7.5): the rebuild of src/algo/pdfflate.c on its
 * own, and the framed encoder and decoder of src/core over it.
 *
 * Input: sel u8 | bytes. The low two bits of sel pick what the bytes are:
 *   0  a file. kolmo_pdfd_inverse on it must return 0 or -1; kolmo_pdfd_forward (a 16-byte gate, so small mutated
 *      streams reach the matcher) must give a layout whose inverse is the file.
 *   1  a file, compressed as a PDF ("%PDF-1.4\n" is put in front) at level 5, 7 or 9 (sel bits 2-3) with a 16-byte
 *      gate, 1 or 3 threads (sel bit 4), with the route's test switches on (the library routes behind its switch
 *      only, then at ultra and only PDFs of 64 KiB and more of the right kinds): the frame must decode to the file,
 *      whichever route wrote it.
 *   2  a PDX1 layout (records of every kind: zlib settings, stored blocks, reconstruction diffs, JPEG streams, the
 *      Type 1 flag). It is coded as a nested frame and wrapped in a PDF frame by hand; the framed decoder must
 *      return exactly what kolmo_pdfd_inverse returns for the layout, and refuse the frame when the inverse fails or
 *      the frame claims another length (sel bit 2: one byte more).
 *   3  a frame, decoded under limits; sel bit 2 recomputes the header CRC first so that mutated PDF frames get past it.
 * Seeds: the fixtures of tests/pdfflate with sel 0 and 1, their layouts with sel 2, their frames with sel 3 (build.sh).
 * Built with KOLMO_FUZZ_NO_CM like the other targets that include src/kolmo.c, and with PDFD_CHECK in pdfflate.c. */
#include "../src/kolmo.c"

static void seal(uint8_t *f) { uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, IDX); put32(f + 28, hc); }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static const kolmo_pdfd_opts opts = {.min_comp = 16, .max_inflate = 1u << 20, .codecs = &pdf_codecs};   /* every kind: zlib settings, reconstruction, fonts, JPEG */
    if (size < 1) return 0;
    const int sel = data[0]; data++; size--;
    if (size > (1u << 20)) return 0;
    uint8_t *o = NULL, *r = NULL; size_t on = 0, rn = 0;
    switch (sel & 3) {
    case 0:
        if (kolmo_pdfd_inverse(data, size, &r, &rn, &pdf_codecs) == 0) free(r);
        r = NULL;
        if (kolmo_pdfd_forward(data, size, &opts, &o, &on, NULL) == 0) {
            if (kolmo_pdfd_inverse(o, on, &r, &rn, &pdf_codecs) != 0 || rn != size || (size && memcmp(r, data, size) != 0)) __builtin_trap();
            {   /* the records rebuilt on three threads (sel bit 2: one record per batch): the same file */
                size_t mn = 0;
                if (kolmo_pdfd_inverse_into_mt(o, on, r, size, &mn, &pdf_codecs, 3, sel & 4 ? 1 : 0) != 0 || mn != size || (size && memcmp(r, data, size) != 0)) __builtin_trap();
            }
            free(r);
        }
        free(o);
        break;
    case 1: {
        static const int lv[4] = {5, 7, 9, 5};
        kolmo_params p = {0}; kolmo_params_for_level(lv[(sel >> 2) & 3], &p); p.threads = sel & 16 ? 3 : 1;
        size_t n = size + 9, cap = kolmo_bound(n, &p); uint8_t *s = malloc(n), *f = malloc(cap), *d = malloc(n);
        if (s && f && d) {
            memcpy(s, "%PDF-1.4\n", 9); memcpy(s + 9, data, size);
            kolmo_pdf_gate = 16; kolmo_pdf_modes = 0x3C; kolmo_pdf_force = 1;
            int64_t z = kolmo_compress(s, n, f, cap, &p); kolmo_pdf_gate = 0; kolmo_pdf_modes = 0; kolmo_pdf_force = 0;
            if (z > 0 && (kolmo_decompress(f, (size_t)z, d, n, 1) != (int64_t)n || memcmp(d, s, n) != 0)) __builtin_trap();
        }
        free(s); free(f); free(d);
        break; }
    case 2: {
        int inv = kolmo_pdfd_inverse(data, size, &r, &rn, &pdf_codecs), has = 0;
        const uint64_t sc = kolmo_pdfd_scratch(data, size, &pdf_codecs, &has);
        if (inv == 0 && !sc) __builtin_trap();                  /* a layout that inverts has a scratch figure */
        {   /* the same layout with its records rebuilt on four threads (sel bit 3: one record per batch): the same
             * answer and, when it inverts, the same bytes */
            const size_t mc = inv == 0 ? rn : 16 * size + (1u << 20); uint8_t *m = malloc(mc + 1); size_t mn = 0;
            if (m) {
                const int mi = kolmo_pdfd_inverse_into_mt(data, size, m, mc, &mn, &pdf_codecs, 4, sel & 8 ? 1 : 0);
                if (inv == 0 ? (mi != 0 || mn != rn || (rn && memcmp(m, r, rn) != 0)) : mi == 0) __builtin_trap();
            }
            free(m);
        }
        kolmo_params p = {KOLMO_FAST, 0, 1, 0, 1};
        size_t cap = kolmo_bound(size, &p) + HDR + IDX + 4; uint8_t *f = malloc(cap);
        kolmo_pdf_off = 1; int64_t z = f ? kolmo_compress(data, size, f + HDR + IDX + 4, cap - (HDR + IDX + 4), &p) : -1; kolmo_pdf_off = 0;
        if (z > 0 && (inv != 0 || rn <= UINT32_MAX - 1)) {
            const size_t claim = (inv == 0 ? rn : 100) + ((sel >> 2) & 1);
            memset(f, 0, HDR + IDX + 4); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = KOLMO_ECO;
            put64(f + 12, claim); put32(f + 20, 1); put32(f + 24, (uint32_t)claim);
            put32(f + HDR, (uint32_t)claim); put32(f + HDR + 4, (uint32_t)(4 + z)); put32(f + HDR + 8, inv == 0 ? blk_sum(r, rn) : 0);
            f[HDR + 12] = C_VID; f[HDR + 13] = TF_PDF; f[HDR + IDX] = T_PDF; f[HDR + IDX + 1] = (uint8_t)has;
            /* the working set an encoder declares (the decoder refuses a frame that declares less than it needs) */
            f[11] = kmem_code(kmem_declared(f[HDR + IDX + 4 + 11]) + claim + size + (sc ? sc : PDFD_SCRATCH_BASE)); seal(f);
            uint8_t *d = malloc(claim + 1);
            if (d) {
                int64_t k = kolmo_decompress(f, HDR + IDX + 4 + (size_t)z, d, claim, sel & 16 ? 3 : 1);
                const int want = inv == 0 && claim == rn && size <= PDF_LAYOUT_MAX(rn);
                if (want ? (k != (int64_t)rn || (rn && memcmp(d, r, rn) != 0)) : k >= 0) __builtin_trap();
            }
            free(d);
        }
        free(f); free(r);
        break; }
    default: {
        uint8_t *f = malloc(size + 1); if (!f) break;
        memcpy(f, data, size);
        if ((sel & 4) && size >= HDR + IDX && get32(f + 20) == 1) seal(f);
        int64_t want = kolmo_original_size(f, size);
        if (want >= 0 && want <= (8 << 20)) {
            kolmo_decode_limits L = {8u << 20, 0, 0, 512u << 20};
            uint8_t *d = malloc((size_t)want + 1);
            if (d) (void)kolmo_decompress_limited(f, size, d, (size_t)want, 1, &L);
            free(d);
        }
        free(f);
        break; }
    }
    return 0;
}

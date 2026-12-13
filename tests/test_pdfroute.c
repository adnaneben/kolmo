/* PDF frames (plan type 12, tflag 15; FORMAT.md 7.8): the route of core/compress.c and core/decode.c over
 * src/algo/pdfflate.c.
 *   - what ships: without the route's switch (KOLMO_T_REBUILD, the opt-in bit of the parameters that the rebuild
 *     routes share; the `e` level suffix) every level, ultra included, writes the frame it writes with the route off;
 *     with the switch the route runs at ultra only, on PDFs
 *     of 64 KiB and more whose streams are of the kinds it pays on, and levels 1-9 still write the ordinary frame; a
 *     PDF of JPEG data the JPEG gate refuses, and a small PDF, keep the ordinary path; every PDF frame is compared with
 *     the ordinary frame, which is written when it is smaller;
 *   - the frame itself, exercised at fast levels through the test switches (kolmo_pdf_modes, kolmo_pdf_force): the
 *     fixtures of tests/pdfflate become PDF frames at levels 5, 7, 9 and ultra (ultra: the small one), the same bytes
 *     with 1, 4 and 10 threads, and decode to their originals (buffer, range and file interfaces, 1 and 4 threads);
 *   - levels 1 and 3, analysis none, and the route turned off write the frame they wrote before; inputs that are not
 *     PDFs, and PDFs without a stream to rebuild, are not touched by the route;
 *   - the declared working set: decoded at the figure, refused one byte under it;
 *   - forged frames (a nested PDF or video frame, plan type 12 or tflag 15 in an ordinary block, a wrong plan, a layout
 *     longer than the bound, a layout whose inverse is not the original) are refused;
 *   - damaged frames never crash and never return wrong bytes. */
#include "../src/kolmo.c"
#include <stdio.h>
#include <fcntl.h>

#define FAIL(...) do { fprintf(stderr, "test_pdfroute: " __VA_ARGS__); fprintf(stderr, " (line %d)\n", __LINE__); return 1; } while (0)
static uint64_t st = 0x2545f4914f6cdd1dULL;
static uint64_t rv(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st; }

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 1); if (b && fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f); return b;
}
/* the layout's inverse on 2, 4 and 10 threads, with the default batches and with one record per batch: the file,
 * and a failure when the buffer is one byte short */
static int mt_inverse(const uint8_t *lay, size_t ln, const uint8_t *want, size_t n) {
    uint8_t *o = malloc(n + 1); if (!o) return 1;
    static const int th[3] = {2, 4, 10};
    for (int i = 0; i < 3; i++) for (int pm = 0; pm < 2; pm++) {
        size_t on = 0; memset(o, 0x5A, n + 1);
        if (kolmo_pdfd_inverse_into_mt(lay, ln, o, n, &on, &pdf_codecs, th[i], pm ? 1 : 0) || on != n || memcmp(o, want, n) || o[n] != 0x5A) { free(o); return 1; }
        if (n && kolmo_pdfd_inverse_into_mt(lay, ln, o, n - 1, &on, &pdf_codecs, th[i], pm ? 1 : 0) == 0) { free(o); return 1; }
    }
    free(o); return 0;
}
static size_t raw_jpeg_enc(const uint8_t *in, size_t n, uint8_t *out, size_t cap) { return kjpg_compress(in, n, out, cap, KJPG_ENC_NEED(n)); }   /* the JPEG coder without the route's test */
static int is_pdf_frame(const uint8_t *f, int64_t z) {
    return z > HDR + IDX + 4 && get32(f + 20) == 1 && f[HDR + 12] == C_VID && f[HDR + 13] == TF_PDF && f[HDR + IDX] == T_PDF;
}
static void reseal(uint8_t *f) { uint32_t nb = get32(f + 20), hc = kolmo_crc32c(0, f, 28); if (nb > 64) return;   /* a damaged count: left unsealed */ hc = kolmo_crc32c(hc, f + HDR, (size_t)nb * IDX); put32(f + 28, hc); }

/* an outer PDF frame around a nested frame g (gz bytes) that claims the original s */
static size_t wrap(uint8_t *f, const uint8_t *g, size_t gz, const uint8_t *s, size_t n, uint64_t layout_len) {
    memset(f, 0, HDR + IDX + 4); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = KOLMO_ECO;
    f[11] = kmem_code(kmem_declared(g[11]) + n + layout_len + PDF_DEC_SCRATCH);
    put64(f + 12, n); put32(f + 20, 1); put32(f + 24, (uint32_t)n);
    put32(f + HDR, (uint32_t)n); put32(f + HDR + 4, (uint32_t)(4 + gz)); put32(f + HDR + 8, blk_sum(s, n)); f[HDR + 12] = C_VID; f[HDR + 13] = TF_PDF;
    f[HDR + IDX] = T_PDF; memcpy(f + HDR + IDX + 4, g, gz); reseal(f);
    return HDR + IDX + 4 + gz;
}

/* a PDF the route does not help: text, then one Flate stream of noise in stored blocks (made by the inverse from a
 * hand-written layout), which the forward pass rebuilds for a few bytes' gain and a frame's worth of overhead */
static size_t uv(uint8_t *p, uint64_t v) { size_t k = 0; while (v >= 128) { p[k++] = (uint8_t)(v | 128); v >>= 7; } p[k++] = (uint8_t)v; return k; }
static uint8_t *loser_pdf(size_t *n) {
    enum { TEXT = 24000, NOISE = 100000 };
    uint8_t *lay = malloc(TEXT + NOISE + 256), rec[32], *out = NULL; size_t k = 0, r = 0, gap;
    if (!lay) return NULL;
    uint8_t *body = malloc(TEXT + NOISE + 128); if (!body) { free(lay); return NULL; }
    k += (size_t)sprintf((char *)body, "%%PDF-1.4\n");
    while (k < TEXT) k += (size_t)sprintf((char *)body + k, "%% line %zu of a plain text preamble\n", k);
    k += (size_t)sprintf((char *)body + k, "1 0 obj\n<</Filter/FlateDecode/Length 100023>>\nstream\n");
    gap = k;
    for (size_t i = 0; i < NOISE; i++) body[k++] = (uint8_t)(rv() >> 24);
    k += (size_t)sprintf((char *)body + k, "\nendstream\nendobj\n");
    r += uv(rec + r, 1); r += uv(rec + r, gap); r += uv(rec + r, NOISE); rec[r++] = 1; rec[r++] = 15; r += uv(rec + r, 65535);
    size_t l = 0; memcpy(lay, "PDX1", 4); l = 4; l += uv(lay + l, r); memcpy(lay + l, rec, r); l += r; memcpy(lay + l, body, k); l += k;
    free(body);
    if (kolmo_pdfd_inverse(lay, l, &out, n, &pdf_codecs)) { free(lay); return NULL; }
    free(lay); return out;
}
/* a PDF for the kind gate: a Flate stream of text (zlib level 6 would write it; here stored blocks through the
 * inverse), then 100 KB under /DCTDecode that starts like a JPEG file without a restart interval */
static uint8_t *dct_pdf(size_t *n) {
    enum { TEXT = 24000, NOISE = 100000 };
    uint8_t *lay = malloc(2 * TEXT + NOISE + 512), rec[32], *out = NULL; size_t k = 0, r = 0, gap, l;
    uint8_t *body = malloc(2 * TEXT + NOISE + 512); if (!lay || !body) { free(lay); free(body); return NULL; }
    k += (size_t)sprintf((char *)body, "%%PDF-1.4\n1 0 obj\n<</Filter/FlateDecode/Length 9 0 R>>\nstream\n");
    gap = k;
    for (size_t e = k + TEXT; k < e; ) k += (size_t)sprintf((char *)body + k, "BT /F1 12 Tf %zu 700 Td (line) Tj ET\n", k);
    const size_t un = k - gap;
    k += (size_t)sprintf((char *)body + k, "\nendstream\nendobj\n2 0 obj\n<</Filter/DCTDecode/Length %d>>\nstream\n", NOISE);
    static const uint8_t soi[20] = {0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0};
    memcpy(body + k, soi, 20);
    for (size_t i = 20; i < NOISE; i++) { uint8_t c = (uint8_t)(rv() >> 24); body[k + i] = c == 0xFF ? 0xFE : c; }
    k += NOISE; k += (size_t)sprintf((char *)body + k, "\nendstream\nendobj\n");
    r += uv(rec + r, 1); r += uv(rec + r, gap); r += uv(rec + r, un); rec[r++] = 1; rec[r++] = 15; r += uv(rec + r, 65535);
    memcpy(lay, "PDX1", 4); l = 4; l += uv(lay + l, r); memcpy(lay + l, rec, r); l += r; memcpy(lay + l, body, k); l += k;
    free(body);
    if (kolmo_pdfd_inverse(lay, l, &out, n, &pdf_codecs)) { free(lay); return NULL; }
    free(lay); return out;
}
static int fixture_case(const char *path, int level) {
    size_t n; uint8_t *s = slurp(path, &n); if (!s) FAIL("cannot read %s", path);
    kolmo_params p = {0}; if (kolmo_params_for_level(level, &p)) FAIL("level %d", level);
    size_t cap = kolmo_bound(n, &p); uint8_t *f = malloc(cap), *g = malloc(cap), *o = malloc(n + 1);
    if (!f || !g || !o) FAIL("alloc");
    p.threads = 1; int64_t z = kolmo_compress(s, n, f, cap, &p);
    if (!is_pdf_frame(f, z)) FAIL("%s level %d: no PDF frame (%lld)", path, level, (long long)z);
    {   /* the fixtures shrink: smaller than the frame without the route */
        kolmo_pdf_off = 1; int64_t zp = kolmo_compress(s, n, g, cap, &p); kolmo_pdf_off = 0;
        if (zp <= 0 || z >= zp) FAIL("%s level %d: PDF frame %lld, plain %lld", path, level, (long long)z, (long long)zp);
    }
    for (int th = 4; th <= 10; th += 6) {
        p.threads = th; int64_t z2 = kolmo_compress(s, n, g, cap, &p);
        if (z2 != z || memcmp(f, g, (size_t)z)) FAIL("%s level %d: %d threads write another frame", path, level, th);
    }
    if (kolmo_original_size(f, (size_t)z) != (int64_t)n) FAIL("original size");
    for (int th = 1; th <= 4; th += 3)
        if (kolmo_decompress(f, (size_t)z, o, n, th) != (int64_t)n || memcmp(o, s, n)) FAIL("%s level %d: round trip, %d threads", path, level, th);
    {   /* range reads */
        for (int k = 0; k < 6; k++) {
            uint64_t a = rv() % n, l = 1 + rv() % (n - a); if (k == 0) { a = 0; l = n; }
            if (kolmo_read_range(f, (size_t)z, a, (size_t)l, o, 1) != (int64_t)l || memcmp(o, s + a, l)) FAIL("range read %llu+%llu", (unsigned long long)a, (unsigned long long)l);
        }
    }
    {   /* the declared working set: at it, and one byte under it */
        int64_t d = kolmo_decode_memory(f, (size_t)z); if (d <= 0) FAIL("declared memory");
        kolmo_decode_limits L = {0, 0, 0, (uint64_t)d};
        if (kolmo_decompress_limited(f, (size_t)z, o, n, 1, &L) != (int64_t)n) FAIL("%s level %d: refused at its declared %lld bytes", path, level, (long long)d);
        /* ten threads under the same limit: the streams are rebuilt by as many workers as it leaves room for (one, at the figure) */
        memset(o, 0, n);
        if (kolmo_decompress_limited(f, (size_t)z, o, n, 10, &L) != (int64_t)n || memcmp(o, s, n)) FAIL("%s level %d: ten threads at its declared %lld bytes", path, level, (long long)d);
        L.max_memory = (uint64_t)d + (3u << 20); memset(o, 0, n);   /* and with room for some of them */
        if (kolmo_decompress_limited(f, (size_t)z, o, n, 10, &L) != (int64_t)n || memcmp(o, s, n)) FAIL("%s level %d: ten threads, 3 MiB over the figure", path, level);
        L.max_memory = (uint64_t)d - 1;
        if (kolmo_decompress_limited(f, (size_t)z, o, n, 1, &L) != KOLMO_ERR_MEMORY) FAIL("decoded one byte under the declared figure");
    }
    {   /* a frame that declares less than its layout, its output and its recipe's scratch need (one step of the
         * memory code down, sealed again), or nothing: corrupt, before the layout is allocated */
        uint8_t *h = malloc((size_t)z); if (!h) FAIL("alloc");
        memcpy(h, f, (size_t)z);
        const uint64_t own = (uint64_t)n + (uint64_t)kolmo_original_size(f + HDR + IDX + 4, (size_t)z - HDR - IDX - 4) + (2u << 20);
        uint8_t v = f[11]; while (v > 1 && kmem_declared(v) >= kmem_declared(f[HDR + IDX + 4 + 11]) + own) v--;
        h[11] = v; reseal(h);
        if (kolmo_decompress(h, (size_t)z, o, n, 1) != KOLMO_ERR_CORRUPT) FAIL("%s level %d: decoded a frame that declares less than it needs", path, level);
        h[11] = (uint8_t)(f[11] - 1); reseal(h);
        if (kolmo_decompress(h, (size_t)z, o, n, 1) != KOLMO_ERR_CORRUPT) FAIL("%s level %d: decoded a frame one step under its figure", path, level);
        h[11] = 0; reseal(h);
        if (kolmo_decompress(h, (size_t)z, o, n, 1) >= 0) FAIL("%s level %d: decoded a PDF frame that declares nothing", path, level);
        free(h);
    }
    {   /* decode cost: the nested frame's classes, and the original as block-sorting class work (zlib's deflate) */
        kolmo_decode_cost c; if (kolmo_frame_cost(f, (size_t)z, &c) || c.bytes[KOLMO_COST_SORT] < n) FAIL("frame cost");
    }
    if (level == 5) {   /* files: the same frame, and back */
        char a[] = "/tmp/kolmo-pdfroute-XXXXXX", b[] = "/tmp/kolmo-pdfroute-XXXXXX";
        int fa = mkstemp(a), fb = mkstemp(b); if (fa < 0 || fb < 0) FAIL("mkstemp");
        if (write(fa, s, n) != (ssize_t)n) FAIL("write");
        p.threads = 2; int64_t zf = kolmo_compress_file(fa, fb, n, &p, NULL, 0);
        size_t gn; uint8_t *gf = slurp(b, &gn);
        if (zf != z || !gf || gn != (size_t)z || memcmp(gf, f, gn)) FAIL("%s: the file interface writes another frame (%lld vs %lld)", path, (long long)zf, (long long)z);
        free(gf);
        char c[] = "/tmp/kolmo-pdfroute-XXXXXX"; int fc = mkstemp(c); if (fc < 0) FAIL("mkstemp");
        if (kolmo_decompress_file(fb, fc, (size_t)z, 2, NULL, 0) != (int64_t)n) FAIL("file to file decode");
        gf = slurp(c, &gn); if (!gf || gn != n || memcmp(gf, s, n)) FAIL("file to file decode: bytes");
        free(gf); close(fa); close(fb); close(fc); unlink(a); unlink(b); unlink(c);
    }
    {   /* damage: no crash, and a decode that succeeds returned the original */
        for (int k = 0, kn = level == 5 ? 240 : 24; k < kn; k++) {
            memcpy(g, f, (size_t)z); size_t at = k < kn / 3 ? (size_t)(rv() % (HDR + IDX + 4 + 64)) : (size_t)(rv() % (uint64_t)z);
            g[at] ^= (uint8_t)(1u << (rv() % 8)); if (k & 1) reseal(g);
            size_t gz = k % 5 == 4 ? (size_t)(rv() % (uint64_t)z) : (size_t)z;
            kolmo_decode_limits L = {n, 0, 0, 1ull << 30};
            int64_t d = kolmo_decompress_limited(g, gz, o, n, 1, &L);
            if (d >= 0 && (d != (int64_t)n || memcmp(o, s, n))) FAIL("%s level %d: damaged frame decoded to other bytes (byte %zu)", path, level, at);
        }
    }
    free(s); free(f); free(g); free(o); return 0;
}

/* test-pdfroute --seeds DIR: the fuzz seeds of fuzz/corpus/pdf (fuzz/fuzz_pdfflate.c): each fixture's layout behind
 * selector 2 and its frame behind selector 3 (the small zlib fixture at level 5; the other kinds at level 9, the
 * JPEG fixture at ultra, where JPEG streams with a restart interval are coded).
 * With check set nothing is written: the committed seeds must be the bytes this build writes, and each committed
 * frame must decode to its fixture on 1 and on 4 threads. No shipped level writes a PDF frame (the route's switch
 * is off), so the determinism set does not see one: these five frames are the pinned ones. */
static int same_file(const char *path, int sel, const uint8_t *b, size_t n) {
    size_t hn; uint8_t *h = slurp(path, &hn); if (!h) return 0;
    const int ok = hn == n + 1 && h[0] == sel && !memcmp(h + 1, b, n); free(h); return ok;
}
static int write_seeds(const char *dir, int check) {
    static const struct { const char *file, *name; int level; } sd[5] = {
        {"tests/pdfflate/zlib_settings.pdf", "zlib_settings", 5}, {"tests/pdfflate/other_encoders.pdf", "other_encoders", 9},
        {"tests/pdfflate/dct.pdf", "dct", KOLMO_LEVEL_ULTRA}, {"tests/pdfflate/fonts.pdf", "fonts", 5},
        {"tests/pdfflate/zlib_strategies.pdf", "zlib_strategies", 7}};   /* every zlib strategy, and stored blocks (kind 1) */
    kolmo_pdf_modes = 0x3C; kolmo_pdf_force = 1;   /* small fixtures, fast levels */
    for (int i = 0; i < 5; i++) {
        size_t n; uint8_t *s = slurp(sd[i].file, &n); if (!s) FAIL("fixture");
        uint8_t *lay = NULL; size_t ln = 0; kolmo_pdfd_opts op = {.min_comp = 64, .codecs = &pdf_codecs}; char path[1024];
        if (kolmo_pdfd_forward(s, n, &op, &lay, &ln, NULL)) FAIL("forward");
        kolmo_params p = {0}; kolmo_params_for_level(sd[i].level, &p); p.threads = 1;
        size_t cap = kolmo_bound(n, &p); uint8_t *f = malloc(cap); int64_t z = kolmo_compress(s, n, f, cap, &p);
        if (!is_pdf_frame(f, z)) FAIL("no PDF frame");
        char fpath[1024];
        snprintf(path, sizeof path, "%s/layout-%s", dir, sd[i].name);
        if (sd[i].level == KOLMO_LEVEL_ULTRA) snprintf(fpath, sizeof fpath, "%s/frame-%s.U", dir, sd[i].name);
        else snprintf(fpath, sizeof fpath, "%s/frame-%s.L%d", dir, sd[i].name, sd[i].level);
        if (check) {
            if (!same_file(path, 2, lay, ln)) FAIL("%s is not the layout this build writes (test-pdfroute --seeds %s writes it)", path, dir);
            if (!same_file(fpath, 3, f, (size_t)z)) FAIL("%s is not the frame this build writes (test-pdfroute --seeds %s writes it)", fpath, dir);
            uint8_t *o = malloc(n); if (!o) FAIL("alloc");
            for (int th = 1; th <= 4; th += 3) {
                memset(o, 0, n);
                if (kolmo_decompress(f, (size_t)z, o, n, th) != (int64_t)n || memcmp(o, s, n)) FAIL("%s: decode on %d threads", fpath, th);
            }
            free(o);
        } else {
            FILE *o = fopen(path, "wb"); if (!o) FAIL("cannot write %s", path);
            fputc(2, o); fwrite(lay, 1, ln, o); fclose(o);
            o = fopen(fpath, "wb"); if (!o) FAIL("cannot write %s", fpath);
            fputc(3, o); fwrite(f, 1, (size_t)z, o); fclose(o);
        }
        free(s); free(lay); free(f);
    }
    kolmo_pdf_modes = 0; kolmo_pdf_force = 0;
    return 0;
}

int main(int argc, char **argv) {
    static const char *fx[2] = {"tests/pdfflate/zlib_settings.pdf", "tests/pdfflate/zlib_strategies.pdf"};
    if (argc == 3 && !strcmp(argv[1], "--seeds")) return write_seeds(argv[2], 0);
    static const int levels[4] = {5, 7, 9, KOLMO_LEVEL_ULTRA};
    {   /* what ships (no test switch; the route's own switch where a case says so) */
        size_t n; uint8_t *s = slurp(fx[1], &n); if (!s) FAIL("fixture");
        kolmo_params p = {0}; kolmo_params_for_level(9, &p);
        size_t cap = kolmo_bound(n, &p) + (1u << 20); uint8_t *f = malloc(cap), *g = malloc(cap), *o = malloc(n);
        if (!f || !g || !o) FAIL("alloc");
        for (int lv = 1; lv <= 9; lv++) for (int sw = 0; sw < 2; sw++) {   /* levels 1-9, without and with the switch: the frame of the route turned off */
            kolmo_params q = {0}; kolmo_params_for_level(lv, &q); q.threads = 1; if (sw) q.transforms |= KOLMO_T_REBUILD;
            int64_t z = kolmo_compress(s, n, f, cap, &q); if (z <= 0 || is_pdf_frame(f, z)) FAIL("level %d took the PDF route", lv);
            kolmo_pdf_off = 1; int64_t z2 = kolmo_compress(s, n, g, cap, &q); kolmo_pdf_off = 0;
            if (z2 != z || memcmp(f, g, (size_t)z)) FAIL("level %d: the frame changed", lv);
        }
        {   /* ultra without the switch: the frame of the route turned off, on a PDF the route would take */
            kolmo_params q = {0}; kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &q); q.threads = 1;
            size_t m = 96u << 10; while (m < n && memcmp(s + m, "endobj", 6)) m++;
            if (m + 6 >= n) FAIL("fixture layout");
            m += 6;
            int64_t z = kolmo_compress(s, m, f, cap, &q); if (z <= 0 || is_pdf_frame(f, z)) FAIL("ultra took the PDF route without its switch");
            kolmo_pdf_off = 1; int64_t z2 = kolmo_compress(s, m, g, cap, &q); kolmo_pdf_off = 0;
            if (z2 != z || memcmp(f, g, (size_t)z)) FAIL("ultra without the switch: the frame changed");
            q.transforms = 0; q.transforms |= KOLMO_T_REBUILD;   /* the switch beside analysis none: no route either */
            z = kolmo_compress(s, m, f, cap, &q); if (z <= 0 || is_pdf_frame(f, z)) FAIL("analysis none took the PDF route");
            q.transforms = 4 | KOLMO_T_REBUILD;                  /* and it does not make another value valid */
            if (kolmo_compress(s, m, f, cap, &q) != KOLMO_ERR_PARAM) FAIL("transforms 4 accepted beside the switch");
        }
        {   /* ultra with the switch: a Flate PDF of 64 KiB and more is routed (the first 96 KiB of the fixture's streams, cut at an object) */
            kolmo_params q = {0}; kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &q); q.threads = 1; q.transforms |= KOLMO_T_REBUILD;
            size_t m = 96u << 10; while (m < n && memcmp(s + m, "endobj", 6)) m++;
            if (m + 6 >= n) FAIL("fixture layout");
            m += 6;
            int nets = kolmo_pdf_net_runs;
            int64_t z = kolmo_compress(s, m, f, cap, &q); if (!is_pdf_frame(f, z)) FAIL("ultra: no PDF frame (%lld)", (long long)z);
            if (kolmo_pdf_net_runs != nets + 1) FAIL("ultra: the PDF frame was not compared with the ordinary frame");
            if (kolmo_decompress(f, (size_t)z, o, m, 1) != (int64_t)m || memcmp(o, s, m)) FAIL("ultra: round trip");
            kolmo_pdf_off = 1; int64_t z2 = kolmo_compress(s, m, g, cap, &q); kolmo_pdf_off = 0;
            if (z2 <= z) FAIL("ultra: PDF frame %lld, plain %lld", (long long)z, (long long)z2);
            for (int fail = 1; fail <= 2; fail++) {   /* without the comparison no PDF frame is written, even where it would win */
                kolmo_pdf_net_fail = fail; int64_t zf = kolmo_compress(s, m, f, cap, &q); kolmo_pdf_net_fail = 0;
                if (zf != z2 || memcmp(f, g, (size_t)z2)) FAIL("ultra, comparison failure %d: not the ordinary frame", fail);
            }
            z = kolmo_compress(s, m, f, cap, &q); if (!is_pdf_frame(f, z)) FAIL("ultra: no PDF frame after the failure cases");
            {   /* the nested frame in several blocks (64 KiB ones, the caller's): coded side by side under the outer
                 * call's governor, decoded side by side; the frame is the same with 1, 4 and 10 threads */
                kolmo_params qb = q; qb.block = 64u << 10;
                int64_t zb = kolmo_compress(s, m, f, cap, &qb); if (!is_pdf_frame(f, zb)) FAIL("ultra, 64 KiB blocks: no PDF frame");
                if (get32(f + HDR + IDX + 4 + 20) < 2) FAIL("ultra, 64 KiB blocks: the nested frame has one block: the case tests nothing");
                for (int th = 4; th <= 10; th += 6) {
                    qb.threads = th; int64_t zt = kolmo_compress(s, m, g, cap, &qb);
                    if (zt != zb || memcmp(f, g, (size_t)zb)) FAIL("ultra, 64 KiB blocks: the frame differs with %d threads", th);
                    memset(o, 0, m);
                    if (kolmo_decompress(f, (size_t)zb, o, m, th) != (int64_t)m || memcmp(o, s, m)) FAIL("ultra, 64 KiB blocks: decode on %d threads", th);
                }
                qb.threads = 4; qb.mem_limit = 300ull << 20;   /* an explicit limit over the route's own: the same frame again */
                int64_t zl = kolmo_compress(s, m, g, cap, &qb);
                if (zl != zb || memcmp(f, g, (size_t)zb)) FAIL("ultra, 64 KiB blocks: the frame differs under a 300 MiB limit");
            }
            for (int k = 0; k < 2; k++) {   /* an explicit memory limit (-M): the frame declares no more than it, and decodes under it */
                kolmo_params qm = q; qm.mem_limit = k ? 512ull << 20 : 256ull << 20;
                int64_t zm = kolmo_compress(s, m, g, cap, &qm); if (zm <= 0) FAIL("ultra under a %llu MiB limit: %lld", (unsigned long long)(qm.mem_limit >> 20), (long long)zm);
                kolmo_pdf_off = 1; int64_t zp = kolmo_compress(s, m, f, cap, &qm); kolmo_pdf_off = 0;
                if (zp <= 0 || zm > zp) FAIL("ultra under a limit: %lld bytes with the switch, %lld without", (long long)zm, (long long)zp);
                int64_t dm = kolmo_decode_memory(g, (size_t)zm);
                if (dm <= 0 || (uint64_t)dm > qm.mem_limit) FAIL("ultra under a %llu MiB limit: the frame declares %lld bytes", (unsigned long long)(qm.mem_limit >> 20), (long long)dm);
                kolmo_decode_limits L = {0, 0, 0, qm.mem_limit}; memset(o, 0, m);
                if (kolmo_decompress_limited(g, (size_t)zm, o, m, 4, &L) != (int64_t)m || memcmp(o, s, m)) FAIL("ultra under a limit: decode under the same limit");
                if (k && !is_pdf_frame(g, zm)) FAIL("ultra under a 512 MiB limit: the route gave up on a 96 KiB PDF");
            }
            {   /* Decode memory (owner, 2026-12-13; issue #146): a PDF frame decodes within any limit at or over the
                 * figure it declares, at 1, 4 and 10 threads, and under it is refused with KOLMO_ERR_MEMORY before
                 * a byte of output is written (the destination is left as it was) */
                z = kolmo_compress(s, m, f, cap, &q); if (!is_pdf_frame(f, z)) FAIL("memory: no PDF frame");
                const int64_t d = kolmo_decode_memory(f, (size_t)z); if (d <= 0) FAIL("memory: declared figure");
                for (int th = 1; th <= 10; th += th == 1 ? 3 : 6) {
                    kolmo_decode_limits L = {0, 0, 0, (uint64_t)d - 1};
                    memset(o, 0xA5, m);
                    if (kolmo_decompress_limited(f, (size_t)z, o, m, th, &L) != KOLMO_ERR_MEMORY) FAIL("memory: %d threads decoded under the declared figure", th);
                    for (size_t i = 0; i < m; i++) if (o[i] != 0xA5) FAIL("memory: a refused decode wrote output (%d threads, byte %zu)", th, i);
                    L.max_memory = (uint64_t)d >> 4;
                    if (kolmo_decompress_limited(f, (size_t)z, o, m, th, &L) != KOLMO_ERR_MEMORY) FAIL("memory: %d threads decoded at a sixteenth of the figure", th);
                    for (uint64_t lim = (uint64_t)d; lim <= (uint64_t)d + (64u << 20); lim += 32u << 20) {
                        L.max_memory = lim; memset(o, 0, m);
                        if (kolmo_decompress_limited(f, (size_t)z, o, m, th, &L) != (int64_t)m || memcmp(o, s, m)) FAIL("memory: %d threads refused at %llu bytes", th, (unsigned long long)lim);
                    }
                }
            }
            {   /* the nested frame never holds a whole frame of any kind (codec_is_whole_frame), and its payloads end
                 * exactly where the outer block does: both corrupt, before anything is allocated from them */
                z = kolmo_compress(s, m, f, cap, &q); if (!is_pdf_frame(f, z)) FAIL("nested: no PDF frame");
                uint8_t *h = malloc((size_t)z + 1); if (!h) FAIL("alloc");
                static const int whole[5] = {20, 53, 54, 57, 58};
                for (int c = 0; c < 5; c++) {
                    memcpy(h, f, (size_t)z); h[HDR + IDX + 4 + HDR + 12] = (uint8_t)whole[c]; reseal(h + HDR + IDX + 4);
                    if (kolmo_decompress(h, (size_t)z, o, m, 1) != KOLMO_ERR_CORRUPT) FAIL("nested: a codec-%d block inside a PDF frame was not refused", whole[c]);
                }
                memcpy(h, f, (size_t)z); h[z] = 0;   /* one byte more in the outer block than the nested frame's payloads */
                put32(h + HDR + 4, get32(f + HDR + 4) + 1); reseal(h);
                if (kolmo_decompress(h, (size_t)z + 1, o, m, 1) != KOLMO_ERR_CORRUPT) FAIL("nested: payloads short of the outer block were accepted");
                free(h);
            }
            {   /* KOLMO_T_COLUMNS: the route stands aside, and the frame is the columns path's own */
                kolmo_params qc = q; qc.transforms |= KOLMO_T_COLUMNS;
                int64_t zc = kolmo_compress(s, m, f, cap, &qc); if (zc <= 0 || is_pdf_frame(f, zc)) FAIL("columns: the PDF route ran");
                qc.transforms &= ~KOLMO_T_REBUILD; int64_t zc2 = kolmo_compress(s, m, g, cap, &qc);
                if (zc2 != zc || memcmp(f, g, (size_t)zc)) FAIL("columns: -Ue with columns differs from columns alone");
            }
            /* under 64 KiB: the ordinary frame */
            size_t k = 40u << 10; while (k < n && memcmp(s + k, "endobj", 6)) k++;
            k += 6; if (k >= (64u << 10)) FAIL("fixture layout (small)");
            z = kolmo_compress(s, k, f, cap, &q); kolmo_pdf_off = 1; z2 = kolmo_compress(s, k, g, cap, &q); kolmo_pdf_off = 0;
            if (z <= 0 || is_pdf_frame(f, z) || z2 != z || memcmp(f, g, (size_t)z)) FAIL("ultra: a PDF under 64 KiB took the route");
        }
        {   /* the route must not come out larger than the ordinary path on a JPEG built to beat the JPEG coder
             * (formats/LANE_RULES: direct-path routes): smooth_dct.pdf at ultra with the switch. The file is routed
             * (its Flate streams), the JPEG stream stays as it is. */
            size_t mn; uint8_t *ms = slurp("tests/pdfflate/smooth_dct.pdf", &mn); if (!ms) FAIL("fixture");
            kolmo_params q = {0}; kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &q); q.threads = 1; q.transforms |= KOLMO_T_REBUILD;
            size_t mc = kolmo_bound(mn, &q); uint8_t *a = malloc(mc), *b = malloc(mc), *d = malloc(mn);
            if (!a || !b || !d) FAIL("alloc");
            int64_t za = kolmo_compress(ms, mn, a, mc, &q); kolmo_pdf_off = 1; int64_t zb = kolmo_compress(ms, mn, b, mc, &q); kolmo_pdf_off = 0;
            if (za <= 0 || zb <= 0) FAIL("smooth: compress");
            if (!is_pdf_frame(a, za)) FAIL("smooth: the file was not routed: the case tests nothing");
            if (a[HDR + IDX + 1] & PDFD_HAS_JPEG) FAIL("smooth: the JPEG stream went through the JPEG coder");
            if (za > zb) FAIL("smooth: the PDF frame (%lld) is larger than the ordinary frame (%lld)", (long long)za, (long long)zb);
            if (kolmo_decompress(a, (size_t)za, d, mn, 1) != (int64_t)mn || memcmp(d, ms, mn)) FAIL("smooth: round trip");
            free(a); free(b); free(d); free(ms);
        }
        {   /* the kind gate: 100 KB of DCT data without a restart interval beside 24 KB of Flate text keeps the ordinary
             * path at ultra with the switch; the same file with the stream named Flate is offered to the route */
            size_t dn = 0; uint8_t *dp = dct_pdf(&dn); if (!dp) FAIL("alloc");
            kolmo_params q = {0}; kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &q); q.threads = 1; q.transforms |= KOLMO_T_REBUILD;
            kolmo_pdfd_kinds ck; kolmo_pdfd_census(dp, dn, 1024, pdf_codecs.jpeg_gate, &ck);
            if (ck.dct_other < 100000 || ck.dct_gated || ck.flate < 1000 || ck.flate > 30000 || ck.lzw) FAIL("census: flate %llu, dct %llu + %llu", (unsigned long long)ck.flate, (unsigned long long)ck.dct_gated, (unsigned long long)ck.dct_other);
            size_t dc = kolmo_bound(dn, &q); uint8_t *a = malloc(dc), *b = malloc(dc);
            int64_t za = kolmo_compress(dp, dn, a, dc, &q); kolmo_pdf_off = 1; int64_t zb = kolmo_compress(dp, dn, b, dc, &q); kolmo_pdf_off = 0;
            if (za <= 0 || is_pdf_frame(a, za) || za != zb || memcmp(a, b, (size_t)za)) FAIL("a PDF of refused JPEG data took the route");
            free(a); free(b); free(dp);
        }
        free(s); free(f); free(g); free(o);
    }
    if (write_seeds("fuzz/corpus/pdf", 1)) return 1;   /* the pinned frames */
    kolmo_pdf_modes = 0x3C; kolmo_pdf_force = 1;   /* from here: the frame itself, at fast levels and on small fixtures */
    for (int i = 0; i < 2; i++) for (int l = 0; l < 4 - i; l++) if (fixture_case(fx[i], levels[l])) return 1;   /* ultra: the small fixture */
    {   /* the other kinds: reconstruction diffs and Type 1 fonts at every routed level; JPEG streams at ultra
         * only. The plan's second byte names what the recipe holds. */
        static const char *ox[3] = {"tests/pdfflate/other_encoders.pdf", "tests/pdfflate/dct.pdf", "tests/pdfflate/fonts.pdf"};
        {   /* the font fixture: both programs become the font transform's layout, one under a zlib setting, one under a diff */
            size_t fn; uint8_t *fs = slurp(ox[2], &fn), *lay = NULL; size_t ln = 0; kolmo_pdfd_stats ps;
            kolmo_pdfd_opts op = {.min_comp = 1024, .codecs = &pdf_codecs};
            if (!fs || kolmo_pdfd_forward(fs, fn, &op, &lay, &ln, &ps)) FAIL("fonts: forward");
            if (ps.fonts != 2 || ps.reflated != 1 || ps.rebuilt != 3 || ps.font_out >= ps.font_in) FAIL("fonts: %u fonts, %u reconstructed, %u rebuilt", ps.fonts, ps.reflated, ps.rebuilt);
            if (kolmo_pdfd_scratch(lay, ln, NULL, NULL) != 0 || kolmo_pdfd_scratch(lay, ln, &pdf_codecs, NULL) < PDFD_SCRATCH_BASE + PDFD_SCRATCH_FONT) FAIL("fonts: scratch");
            uint8_t *bk = NULL; size_t bn = 0;
            if (kolmo_pdfd_inverse(lay, ln, &bk, &bn, NULL) == 0) FAIL("fonts: a font record decoded without the font transform");
            if (kolmo_pdfd_inverse(lay, ln, &bk, &bn, &pdf_codecs) || bn != fn || memcmp(bk, fs, fn)) FAIL("fonts: round trip");
            if (mt_inverse(lay, ln, fs, fn)) FAIL("fonts: the inverse on several threads");
            free(fs); free(lay); free(bk);
        }
        {   /* the JPEG fixture: the JPEG lane's gate takes the two streams with a restart interval and leaves the third */
            size_t fn; uint8_t *fs = slurp(ox[1], &fn), *lay = NULL; size_t ln = 0; kolmo_pdfd_stats ps;
            kolmo_pdfd_opts op = {.min_comp = 1024, .codecs = &pdf_codecs};
            if (!fs || kolmo_pdfd_forward(fs, fn, &op, &lay, &ln, &ps)) FAIL("dct: forward");
            if (ps.jpeg_seen != 3 || ps.jpeg != 2) FAIL("dct: %u JPEG streams seen, %u coded", ps.jpeg_seen, ps.jpeg);
            if (mt_inverse(lay, ln, fs, fn)) FAIL("dct: the inverse on several threads");
            free(fs); free(lay);
        }
        {   /* a JPEG the general model codes far better than the JPEG coder (smooth_dct.pdf: a smooth synthetic picture
             * with a restart interval, beside Flate streams for a fifth of the file). The coder alone would take the
             * stream (and the frame would come out larger than the ordinary one); under the JPEG coder's direct-path
             * test (kjpg_direct: the fast LZ coder shortens this stream to 15% of its size, where the test asks
             * for 95% and more) it is left to the general model. */
            size_t fn; uint8_t *fs = slurp("tests/pdfflate/smooth_dct.pdf", &fn), *lay = NULL; size_t ln = 0; kolmo_pdfd_stats ps;
            kolmo_pdfd_codecs raw = pdf_codecs; raw.jpeg_enc = raw_jpeg_enc;
            kolmo_pdfd_opts op = {.min_comp = 1024, .codecs = &raw};
            if (!fs || kolmo_pdfd_forward(fs, fn, &op, &lay, &ln, &ps)) FAIL("smooth: forward");
            if (ps.jpeg_seen != 1 || ps.jpeg != 1) FAIL("smooth: the unbounded coder did not take the stream (%u of %u): the case tests nothing", ps.jpeg, ps.jpeg_seen);
            free(lay); lay = NULL; op.codecs = &pdf_codecs;
            if (kolmo_pdfd_forward(fs, fn, &op, &lay, &ln, &ps)) FAIL("smooth: forward");
            if (ps.jpeg_seen != 1 || ps.jpeg != 0 || ps.rebuilt != 3) FAIL("smooth: %u JPEG streams coded of %u, %u Flate streams rebuilt", ps.jpeg, ps.jpeg_seen, ps.rebuilt);
            free(lay); free(fs);
        }
        for (int i = 0; i < 3; i++) for (int l = i == 1 ? 3 : 0; l < 4; l++) {   /* the JPEG fixture: below ultra its JPEG streams stay and the ordinary frame is smaller */
            if (fixture_case(ox[i], levels[l])) return 1;
            size_t on; uint8_t *os = slurp(ox[i], &on); kolmo_params q = {0}; kolmo_params_for_level(levels[l], &q); q.threads = 1;
            size_t oc = kolmo_bound(on, &q); uint8_t *of = malloc(oc);
            if (!os || !of || kolmo_compress(os, on, of, oc, &q) <= 0) FAIL("fixture %s", ox[i]);
            const int want = i != 1 ? PDFD_HAS_REFLATE : levels[l] == KOLMO_LEVEL_ULTRA ? PDFD_HAS_JPEG : 0;
            if (of[HDR + IDX + 1] != want) FAIL("%s level %d: plan byte %d, expected %d", ox[i], levels[l], of[HDR + IDX + 1], want);
            free(os); free(of);
        }
    }

    size_t n; uint8_t *s = slurp(fx[1], &n); if (!s) FAIL("fixture");
    kolmo_params p = {0}; kolmo_params_for_level(5, &p); p.threads = 1;
    size_t cap = kolmo_bound(4 * n, &p); uint8_t *f = malloc(cap), *g = malloc(cap), *o = malloc(4 * n);
    if (!f || !g || !o) FAIL("alloc");
    int64_t z, z2;
    /* where the route stays out: levels 1 and 3, analysis none, the switch; the frames are those of the route turned off */
    for (int lv = 1; lv <= 3; lv += 2) {
        kolmo_params q = {0}; kolmo_params_for_level(lv, &q); q.threads = 1;
        z = kolmo_compress(s, n, f, cap, &q); if (z <= 0 || is_pdf_frame(f, z)) FAIL("level %d took the PDF route", lv);
        kolmo_pdf_off = 1; z2 = kolmo_compress(s, n, g, cap, &q); kolmo_pdf_off = 0;
        if (z2 != z || memcmp(f, g, (size_t)z)) FAIL("level %d: the frame changed", lv);
    }
    { kolmo_params q = p; q.transforms = 0; z = kolmo_compress(s, n, f, cap, &q); if (z <= 0 || is_pdf_frame(f, z)) FAIL("analysis none took the PDF route"); }
    kolmo_pdf_off = 1; z = kolmo_compress(s, n, f, cap, &p); kolmo_pdf_off = 0;
    if (z <= 0 || is_pdf_frame(f, z)) FAIL("the route is not off");
    int64_t zplain = z;
    z = kolmo_compress(s, n, g, cap, &p); if (!is_pdf_frame(g, z) || z >= zplain) FAIL("the PDF frame (%lld) is not smaller than the plain one (%lld)", (long long)z, (long long)zplain);
    {   /* the gate: with a gate above every stream the route rebuilds nothing and the plain frame is written */
        kolmo_pdf_gate = 1u << 30; z2 = kolmo_compress(s, n, g, cap, &p); kolmo_pdf_gate = 0;
        if (z2 != zplain || memcmp(f, g, (size_t)zplain)) FAIL("a PDF with nothing to rebuild changed");
    }
    {   /* the safety net: a PDF whose frame is most of the file is compared with the ordinary frame, which is written byte for byte when smaller.
         * Here: one small Flate stream of text, then noise that the layout only shifts. */
        size_t tn = 0; uint8_t *t = loser_pdf(&tn);
        if (!t) FAIL("alloc");
        {   kolmo_pdfd_opts op = {.min_comp = 1024}; kolmo_pdfd_stats ps; uint8_t *lay = NULL; size_t ln = 0;
            if (kolmo_pdfd_forward(t, tn, &op, &lay, &ln, &ps) || ps.rebuilt != 1) FAIL("the loser's stream is not rebuilt");
            free(lay); }
        for (int lv = 5; lv <= 9; lv += 4) {
            kolmo_params q = {0}; kolmo_params_for_level(lv, &q); q.threads = 1;
            size_t tc = kolmo_bound(tn, &q); uint8_t *a = malloc(tc), *b = malloc(tc);
            if (!a || !b) FAIL("alloc");
            int nets = kolmo_pdf_net_runs;
            int64_t za = kolmo_compress(t, tn, a, tc, &q);
            if (kolmo_pdf_net_runs != nets + 1) FAIL("level %d: the safety net did not run", lv);
            kolmo_pdf_off = 1; int64_t zb = kolmo_compress(t, tn, b, tc, &q); kolmo_pdf_off = 0;
            if (za <= 0 || zb <= 0 || za > zb) FAIL("level %d: with the route %lld bytes, without %lld", lv, (long long)za, (long long)zb);
            if (is_pdf_frame(a, za) || za != zb || memcmp(a, b, (size_t)za)) FAIL("level %d: the fallback is not the ordinary frame", lv);
            for (int fail = 1; fail <= 2; fail++) {   /* the comparison cannot be made (its buffer is not allocated) or its
                                                       * ordinary coding fails: the ordinary frame, never the PDF frame */
                memset(a, 0, tc); kolmo_pdf_net_fail = fail; int64_t zf = kolmo_compress(t, tn, a, tc, &q); kolmo_pdf_net_fail = 0;
                if (zf != zb || memcmp(a, b, (size_t)zb)) FAIL("level %d, comparison failure %d: %lld bytes, the ordinary frame has %lld", lv, fail, (long long)zf, (long long)zb);
            }
            free(a); free(b);
        }
        free(t);
    }
    {   /* not a PDF: the same bytes without the header */
        uint8_t *t = malloc(n); memcpy(t, s, n); memcpy(t, "%QDF-1.4", 8);
        z = kolmo_compress(t, n, f, cap, &p); kolmo_pdf_off = 1; z2 = kolmo_compress(t, n, g, cap, &p); kolmo_pdf_off = 0;
        if (z <= 0 || is_pdf_frame(f, z) || z2 != z || memcmp(f, g, (size_t)z)) FAIL("an input that is not a PDF changed");
        /* a header after leading bytes (inside the first 1024) is a PDF */
        memmove(t + 100, t, n - 100); memset(t, '\n', 100); memcpy(t + 100, "%PDF-1.4", 8);
        z = kolmo_compress(t, n, f, cap, &p); if (!is_pdf_frame(f, z)) FAIL("a PDF header at offset 100 was not seen");
        if (kolmo_decompress(f, (size_t)z, o, n, 1) != (int64_t)n || memcmp(o, t, n)) FAIL("offset header: round trip");
        free(t);
    }
    /* forged frames */
    z = kolmo_compress(s, n, f, cap, &p); if (!is_pdf_frame(f, z)) FAIL("no PDF frame");
    {   /* a PDF frame whose nested frame is again a PDF frame */
        size_t gz = wrap(g, f, (size_t)z, s, n, n);
        if (kolmo_decompress(g, gz, o, n, 1) >= 0) FAIL("nested PDF frame accepted");
    }
    {   /* plan byte, tflag and block count variants */
        memcpy(g, f, (size_t)z); g[HDR + IDX] = T_NONE; if (kolmo_decompress(g, (size_t)z, o, n, 1) >= 0) FAIL("plan 0 under tflag 15 accepted");
        memcpy(g, f, (size_t)z); g[HDR + IDX + 1] = 1; if (kolmo_decompress(g, (size_t)z, o, n, 1) >= 0) FAIL("plan parameter accepted");
        memcpy(g, f, (size_t)z); g[HDR + 13] = 14; reseal(g); if (kolmo_decompress(g, (size_t)z, o, n, 1) >= 0) FAIL("codec 20 with tflag 14 accepted");
        memcpy(g, f, (size_t)z); g[HDR + 13] = 0; reseal(g); if (kolmo_decompress(g, (size_t)z, o, n, 1) >= 0) FAIL("a PDF payload as a video frame accepted");
        memcpy(g, f, (size_t)z); g[HDR + 12] = C_KLZH2; reseal(g); if (kolmo_decompress(g, (size_t)z, o, n, 1) >= 0) FAIL("tflag 15 on an ordinary block accepted");
        memcpy(g, f, (size_t)z); g[10] = 1; reseal(g); if (kolmo_decompress(g, (size_t)z, o, n, 1) >= 0) FAIL("PDF frame with the rt flag accepted");
        kolmo_pdf_off = 1; z2 = kolmo_compress(s, n, g, cap, &p); kolmo_pdf_off = 0;
        for (int v = 0; v < 2; v++) {   /* an ordinary frame's first block given plan type 12, or tflag 15 */
            uint8_t *h = malloc((size_t)z2); memcpy(h, g, (size_t)z2); uint32_t nb = get32(h + 20);
            if (v) { h[HDR + 13] = TF_PDF; reseal(h); } else h[HDR + (size_t)nb * IDX] = T_PDF;
            if (kolmo_decompress(h, (size_t)z2, o, n, 1) >= 0) FAIL("ordinary block with %s accepted", v ? "tflag 15" : "plan type 12");
            free(h);
        }
    }
    {   /* a valid layout whose inverse is not what the frame claims: a layout of another file, a wrong length */
        uint8_t *lay = NULL; size_t ln = 0; kolmo_pdfd_opts op = {.min_comp = 64};
        if (kolmo_pdfd_forward(s, n, &op, &lay, &ln, NULL)) FAIL("forward");
        kolmo_pdf_off = 1; z2 = kolmo_compress(lay, ln, g, cap, &p); kolmo_pdf_off = 0; if (z2 <= 0) FAIL("nested");
        uint8_t *h = malloc((size_t)z2 + 64); size_t hz = wrap(h, g, (size_t)z2, s, n, ln);
        if (kolmo_decompress(h, hz, o, n, 1) != (int64_t)n || memcmp(o, s, n)) FAIL("a frame built by hand does not decode");
        put32(h + HDR + 8, get32(h + HDR + 8) ^ 1); reseal(h);
        if (kolmo_decompress(h, hz, o, n, 1) != KOLMO_ERR_CHECKSUM) FAIL("wrong checksum accepted");
        put32(h + HDR + 8, get32(h + HDR + 8) ^ 1); put64(h + 12, n - 1); put32(h + HDR, (uint32_t)(n - 1)); reseal(h);
        if (kolmo_decompress(h, hz, o, n, 1) >= 0) FAIL("an inverse longer than the frame's original accepted");
        put64(h + 12, n + 1); put32(h + HDR, (uint32_t)(n + 1)); reseal(h);
        if (kolmo_decompress(h, hz, o, n + 1, 1) >= 0) FAIL("an inverse shorter than the frame's original accepted");
        /* a layout longer than 16 x orig + 2 MiB */
        size_t big = 20u << 20; uint8_t *zb = calloc(big, 1), *zf = malloc(kolmo_bound(big, &p)); memcpy(zb, "PDX1\x01\x00", 6);
        z2 = kolmo_compress(zb, big, zf, kolmo_bound(big, &p), &p); if (z2 <= 0) FAIL("big nested");
        uint8_t *hb = malloc((size_t)z2 + 64); hz = wrap(hb, zf, (size_t)z2, zb + 6, 1000, big);
        if (kolmo_decompress(hb, hz, o, 1000, 1) != KOLMO_ERR_CORRUPT) FAIL("a layout past the bound accepted");
        free(zb); free(zf); free(hb); free(h); free(lay);
    }
    free(s); free(f); free(g); free(o);
    printf("PDF frames (plan type 12, tflag 15): zlib, reconstruction, LZW, Type 1, font and JPEG fixtures at levels 5, 7, 9 and ultra, threads, ranges, files, limits, forged and damaged frames PASSED\n");
    return 0;
}

/* Codec 7 model 4 (codecs/cm.c: 16-byte nibble buckets of bit-history states, a context mask, the 16-bit mixer):
 *   - round trips of text, binary, repetitive and tiny streams, with the text and the binary context sets;
 *   - the same stream at every kernel level this CPU has (C references, SSE4.1, AVX2): the mixer kernels may change
 *     speed, never bytes;
 *   - lazily initialised rows give the same model as a fresh one: two codings of a stream in one process are identical;
 *   - the decode working set the header declares (cm_stream_need) is what the decoder reserves;
 *   - the document contexts (mask bit 0): content, fonts, binary data; the encoder's detector;
 *   - damaged headers (a mask outside contexts 1-29, or 30-31 without bit 0, an unknown prior) are refused, and truncated or altered streams
 *     decode without reading or writing out of bounds (run under AddressSanitizer by `make check-cm4`). */
#include "../src/kolmo.c"
#include <stdio.h>
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 11); }

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static size_t enc(const uint8_t *in, size_t n, uint8_t *out, size_t cap, uint32_t mask) {
    return cm_compress_raced(in, n, out, cap, 4, 0, 1, mask);
}
static void roundtrip(const char *name, const uint8_t *in, size_t n, uint32_t mask) {
    size_t cap = n + n / 8 + 1024; uint8_t *z = malloc(cap), *z2 = malloc(cap), *out = malloc(n + 1);
    size_t zn = enc(in, n, z, cap, mask);
    CHECK(zn > 0, "%s: encode failed", name);
    if (zn) {
        CHECK(n < 64 || (z[3] >> 4 == 8 && z[4] >> 4 == 9), "%s: not a model-4 stream", name);
        memset(out, 0x5A, n + 1);
        CHECK(!cm_decompress(z, zn, out, n) && !memcmp(in, out, n), "%s: round trip", name);
        size_t z2n = enc(in, n, z2, cap, mask);
        CHECK(z2n == zn && !memcmp(z, z2, zn), "%s: a second coding differs", name);
        if (n >= 64) {
            uint64_t need = cm_stream_need(z, zn, n), want = cm_mem4(n, (z[4] & 15) + 2, mask) + cm4_chain(n);
            CHECK(need == want && need <= cm4_need_bound(n, mask), "%s: working set %llu, expected %llu", name, (unsigned long long)need, (unsigned long long)want);
        }
        /* every kernel level writes the same stream */
        for (int l = 0; l <= kolmo_cpu_max_level(); l++) {
            kolmo_kernels k; kolmo_kernels_for_level(l, &k); cm_kk_override = &k;
            size_t zl = enc(in, n, z2, cap, mask);
            CHECK(zl == zn && !memcmp(z, z2, zn), "%s: kernels %s write another stream", name, kolmo_isa_name(l));
            memset(out, 0x5A, n + 1);
            CHECK(!cm_decompress(z, zn, out, n) && !memcmp(in, out, n), "%s: kernels %s do not decode it", name, kolmo_isa_name(l));
            cm_kk_override = NULL;
        }
        printf("%s: %zu -> %zu bytes\n", name, n, zn);
    }
    free(z); free(z2); free(out);
}

int main(void) {
    /* text: words, lines, a few numbers */
    size_t n = 120000; uint8_t *t = malloc(n);
    for (size_t i = 0; i < n; ) {
        int w = (int)(rnd() % 300); size_t l = (size_t)snprintf((char *)t + i, n - i, "%s%d%c", w % 7 ? "word" : "Name", w, rnd() % 9 ? ' ' : '\n');
        i += l < n - i ? l : n - i;
    }
    roundtrip("text", t, n, CM4_MASK_TEXT);
    roundtrip("text, binary contexts", t, n, CM4_MASK_BIN);
    /* binary: a random walk of 16-bit samples and random bytes */
    uint8_t *b = malloc(n); int v = 0;
    for (size_t i = 0; i + 1 < n; i += 2) { v += (int)(rnd() % 61) - 30; b[i] = (uint8_t)v; b[i + 1] = (uint8_t)(v >> 8); }
    roundtrip("walk", b, n, CM4_MASK_BIN);
    for (size_t i = 0; i < 40000; i++) b[i] = (uint8_t)rnd();
    roundtrip("random", b, 40000, CM4_MASK_BIN);
    /* repetitive: long matches, a copy with edits */
    for (size_t i = 0; i < n; i++) b[i] = t[i % 9973];
    for (size_t i = 0; i < n; i += 4099) b[i] ^= 1;
    roundtrip("repeats", b, n, CM4_MASK_TEXT);
    /* every context of model 3 at once, and none */
    roundtrip("all contexts", t, 60000, CM_MASK3);
    roundtrip("no hashed context", t, 60000, 0);
    /* document contexts (mask bit 0, cm_doc.h): page content with literal and hexadecimal strings, kerning arrays and
     * coordinates; a dictionary and a cross-reference table; an sfnt header with a directory and 16- and 32-bit
     * tables; binary data; unbalanced strings. The detector takes the content and leaves prose and binary data alone. */
    {   size_t dn = 0; uint8_t *dc = malloc(n + 4096);
        static const char *const wd[] = {"compress", "stream", "the", "model", "of", "page", "kerning", "font"};
        while (dn < 70000) {
            int k = (int)(rnd() % 8);
            if (k < 4) { dn += (size_t)sprintf((char *)dc + dn, "BT /F%d %d.%02d Tf %d.%d %d Td [(%s)-%d(%s)%d(%.3s)] TJ ET\n", k + 1, 9 + k, (int)(rnd() % 100), 72 + k, (int)(rnd() % 10), 700 - (int)(dn / 100 % 600), wd[rnd() % 8], 250 + (int)(rnd() % 80), wd[rnd() % 8], (int)(rnd() % 40), wd[rnd() % 8]); }
            else if (k < 6) { dn += (size_t)sprintf((char *)dc + dn, "%d.%d %d.%d m %d.%d %d.%d l S <%04X%04X>-%d<%04X> Tj\n", (int)(dn % 500), k, (int)(dn % 300), k, (int)(dn % 500) + 12, k, (int)(dn % 300) + 12, k, (unsigned)(rnd() % 400), (unsigned)(rnd() % 400), (int)(rnd() % 9), (unsigned)(rnd() % 400)); }
            else if (k == 6) { dn += (size_t)sprintf((char *)dc + dn, "%d 0 obj\n<< /Type /Page /Parent 3 0 R /Contents %d 0 R /MediaBox [0 0 612 792] >>\nendobj\n%010d 00000 n \n", (int)(dn % 97), (int)(dn % 89), (int)dn); }
            else { dn += (size_t)sprintf((char *)dc + dn, "(an \\( unbalanced %c string\\) with a \\\\ and ((nesting)) %s\n", rnd() % 2 ? '(' : ' ', rnd() % 3 ? ")Tj" : ""); }
        }
        CHECK(cm_doc_detect(dc, dn) && cm4_mask_for(dc, dn) == CM4_MASK_DOC, "page content not detected");
        CHECK(!cm_doc_detect(t, n) && !cm_doc_detect(b, n), "prose or binary data detected as a document");
        roundtrip("document", dc, dn, CM4_MASK_DOC);
        roundtrip("document, contexts 25-29 only", dc, dn, CM4_MASK_TEXT | CM4_DOC);
        roundtrip("document contexts on prose", t, n, CM4_MASK_DOC);
        /* a font: version, 5 tables, the directory, then GPOS, glyf, head (long loca), hmtx and loca bodies */
        size_t fn = 0; uint8_t *ft = malloc(n);
        static const char tags[5][5] = {"GPOS", "glyf", "head", "hmtx", "loca"}; const uint32_t lens[5] = {6000, 9000, 54, 4000, 4004};
        const uint8_t hd[12] = {0, 1, 0, 0, 0, 5, 0, 64, 0, 2, 0, 16}; memcpy(ft, hd, 12); fn = 12 + 16 * 5;
        for (int k = 0; k < 5; k++) {
            uint8_t *e = ft + 12 + 16 * k; memcpy(e, tags[k], 4); memset(e + 4, 0x5a, 4);
            for (int q = 0; q < 4; q++) { e[8 + q] = (uint8_t)(fn >> (24 - 8 * q)); e[12 + q] = (uint8_t)(lens[k] >> (24 - 8 * q)); }
            uint32_t acc = 0;
            for (uint32_t i = 0; i < lens[k]; i++) {
                uint8_t v = (uint8_t)rnd();
                if (k == 0) v = (uint8_t)(i % 4 == 0 ? 3 : i % 4 == 1 ? i / 4 : i % 4 == 2 ? 0xff : 0xe0 + rnd() % 16);
                if (k == 2) v = (uint8_t)(i == 51 ? 1 : 0);
                if (k == 3) v = (uint8_t)(i % 4 == 0 ? 2 : i % 4 == 1 ? 40 + rnd() % 8 : i % 4 == 2 ? 0 : rnd() % 30);
                if (k == 4) { if (i % 4 == 0) acc += 40 + rnd() % 60; v = (uint8_t)(acc >> (24 - 8 * (i % 4))); }
                ft[fn + i] = v;
            }
            fn += (lens[k] + 3) & ~3u;
        }
        memcpy(ft + fn, dc, 20000); fn += 20000;        /* the lexer picks up again after the font */
        roundtrip("font program", ft, fn, CM4_MASK_DOC);
        ft[5] = 63; ft[6] = 0x02; ft[7] = 0x00; ft[9] = 5; /* 63 tables claimed: the directory runs into the tables */
        roundtrip("font, bad directory", ft, fn, CM4_MASK_DOC);
        roundtrip("repeats, document contexts", b, 40000, CM4_MASK_DOC);
        free(dc); free(ft);
    }
    /* tiny streams */
    for (size_t k = 0; k < 6; k++) { const size_t m = k == 0 ? 0 : k == 1 ? 1 : k == 2 ? 63 : k == 3 ? 64 : k == 4 ? 65 : 4096; char nm[32]; snprintf(nm, sizeof nm, "tiny %zu", m); roundtrip(nm, t, m, CM4_MASK_TEXT); }

    /* damaged headers and streams */
    size_t cap = n + n / 8 + 1024; uint8_t *z = malloc(cap), *out = malloc(n + 64);
    size_t zn = enc(t, 50000, z, cap, CM4_MASK_TEXT);
    uint8_t *d = malloc(zn);
    memcpy(d, z, zn); d[8] |= 1;                        /* mask bit 0: the document contexts; a valid header (other bytes) */
    CHECK(cm_stream_need(d, zn, 50000) == cm_stream_need(z, zn, 50000), "mask bit 0: another working set");
    (void)cm_decompress(d, zn, out, 50000);
    memcpy(d, z, zn); d[8] |= 1; d[11] |= 0xC0;         /* contexts 30 and 31 come with bit 0 only */
    CHECK(cm_stream_need(d, zn, 50000) > cm_stream_need(z, zn, 50000), "mask bits 0, 30, 31 refused");
    (void)cm_decompress(d, zn, out, 50000);
    memcpy(d, z, zn); d[11] |= 0x40;                    /* mask bit 30 */
    CHECK(cm_decompress(d, zn, out, 50000) != 0 && !cm_stream_need(d, zn, 50000), "mask bit 30 accepted");
    memcpy(d, z, zn); d[7] = 3;                         /* prior 3 does not exist */
    CHECK(cm_decompress(d, zn, out, 50000) != 0 && !cm_stream_need(d, zn, 50000), "prior 3 accepted");
    /* the model nibble registry (SPEC.md): every unassigned nibble is refused, and nibbles 14/15 refuse b2 values other
     * than 0 and 1 (W3 prior's token-shape model wrote 15 with bit 7 of b2; it must never decode as anything here) */
    for (int nb = 0; nb < 16; nb++) {
        if (nb == 3 || nb == 5 || nb == 6 || nb == 7 || nb == 9 || nb == 14 || nb == 15) continue;
        memcpy(d, z, zn); d[4] = (uint8_t)(nb << 4 | (d[4] & 15));
        CHECK(cm_decompress(d, zn, out, 50000) != 0 && !cm_stream_need(d, zn, 50000), "reserved model nibble %d accepted", nb);
    }
    for (int nb = 14; nb <= 15; nb++) {
        const uint8_t b2s[] = {2, 3, 0x80, 0x81, 0xff};
        for (size_t k = 0; k < sizeof b2s; k++) {
            memcpy(d, z, zn); d[4] = (uint8_t)(nb << 4 | 3); d[7] = b2s[k];
            CHECK(cm_decompress(d, zn, out, 50000) != 0 && !cm_stream_need(d, zn, 50000), "nibble %d with b2 %#x accepted", nb, b2s[k]);
        }
    }
    for (int it = 0; it < 200; it++) {                  /* altered bytes and truncations: any result, no memory error */
        memcpy(d, z, zn); size_t cut = it % 2 ? zn : 12 + rnd() % (zn - 12);
        for (int k = 0; k < 3; k++) d[12 + rnd() % (zn - 12)] ^= (uint8_t)(1 + rnd() % 255);
        (void)cm_decompress(d, cut, out, 50000);
    }
    free(d); free(z); free(out); free(t); free(b);
    printf(fails ? "FAILED: %d checks\n" : "model 4: all checks passed\n", fails);
    return fails != 0;
}

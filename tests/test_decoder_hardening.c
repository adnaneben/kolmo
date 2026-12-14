/* Regression tests for decoder memory-safety and DoS fixes (review r1 of 0.0.1: D1, D2, D4, D5, D7, E1, E2).
 * One translation unit with the library, like kolmoresource.c, to reach internal decoders and helpers.
 * The ASan build compiles the separately built coders (qlfc, khuf, klzma, ...) with the sanitizers too. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#define KOLMO_TESTING
#define KJPG_TRACK                     /* kjpg's allocations are counted (kjpg_declared_memory, below) */
#include "../src/kolmo.c"
#include "../src/algo/qlfc.h"
#include "../src/algo/khuf.h"
#include "../src/algo/klzma.h"
#include "../src/algo/kbz2.h"

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define HARD_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__)
#define HARD_ASAN 1
#endif

static long peak_mb(void) {
    struct rusage ru; getrusage(RUSAGE_SELF, &ru);
#ifdef __APPLE__
    return ru.ru_maxrss >> 20;     /* bytes */
#else
    return ru.ru_maxrss >> 10;     /* KiB */
#endif
}

/* E1: the log template encoder kept 1 KiB per template (1.5 M templates: 1.35 GB for 60 MB). A 6 MB log of 150 k
 * distinct words, each on four lines, now costs about 10x the input instead of about 34x. Runs first, so the
 * process peak is this test's. Not under ASan (shadow memory and quarantine distort RSS). */
static void log_encoder_memory(void) {
#ifndef HARD_ASAN
    const size_t W = 150000, LINES = 4 * W; size_t cap = LINES * 12 + 64, n = 0;
    uint8_t *in = malloc(cap); assert(in);
    uint64_t s = 12345;
    char (*words)[8] = malloc(W * 8); assert(words);
    for (size_t w = 0; w < W; w++) for (int k = 0; k < 7; k++) { s = s * 6364136223846793005ull + 1442695040888963407ull; words[w][k] = (char)('a' + (s >> 33) % 26); }
    for (size_t l = 0; l < LINES; l++) {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        size_t w = (l * 7919) % W;
        memcpy(in + n, words[w], 7); n += 7; in[n++] = ' '; in[n++] = (uint8_t)('0' + (s >> 40) % 10); in[n++] = '\n';
    }
    free(words);
    uint8_t *dst = malloc(n + TBL_SLACK(n)); assert(dst);
    long before = peak_mb();
    int64_t r = log_encode(in, n, dst, n + TBL_SLACK(n));
    long grew = peak_mb() - before;
    printf("log encoder: %zu bytes -> %lld, peak RSS +%ld MB\n", n, (long long)r, grew);
    assert(r > 0);
    assert(grew < (long)(16 * n >> 20));   /* was about 34x the input */
    free(in); free(dst);
#endif
}

/* E2: 256 identical constant columns made formula discovery run a full-sample check for every (y, a, b) triple. */
static void formula_discovery_cap(void) {
    const int K = 256, R = 1100; size_t cap = (size_t)R * K * 5 + 16, n = 0;
    uint8_t *s = malloc(cap); assert(s);
    for (int r = 0; r < R; r++) for (int j = 0; j < K; j++) { memcpy(s + n, "12.5", 4); n += 4; s[n++] = j + 1 < K ? ',' : '\n'; }
    fset_t *fs = calloc(1, sizeof *fs); assert(fs);
    fs_exact_checks = 0;
    fset_discover_pub(s, n, ',', K, 0, 1, fs);
    printf("formula discovery: %d columns, %ld full-sample checks, %d formulas\n", K, fs_exact_checks, fs->n);
    assert(fs_exact_checks <= (long)K * FS_EXACT_MAX);   /* was 256 * 255 * 254 */
    free(fs); free(s);
}

/* D1: kolmo_query_run with more than 64 threads wrote past pthread_t th[64] (both query paths). */
static int sink(void *c, const uint8_t *p, size_t n) { (void)c; (void)p; (void)n; return 0; }
static void query_threads(void) {
    size_t n = 2 << 20; uint8_t *src = malloc(n); size_t o = 0; int row = 0;
    while (o + 64 < n) o += (size_t)snprintf((char *)src + o, n - o, "line %d some text here\n", row++);
    n = o;
    kolmo_params p = {KOLMO_FAST, 0, 1, 4096, 1, 0};
    size_t cap = kolmo_indexed_bound(n, &p); uint8_t *dst = malloc(cap);
    int64_t c = kolmo_compress_indexed(src, n, dst, cap, &p, NULL);
    assert(c > 0);
    for (int noidx = 0; noidx < 2; noidx++) {
        kolmo_query q = {0}; q.flags = KOLMO_Q_COUNT | (noidx ? KOLMO_Q_NOINDEX : 0); q.threads = 256;
        kolmo_query_stats st; int64_t r = kolmo_query_run(dst, (size_t)c, &q, sink, NULL, &st);
        assert(r == row);
    }
    printf("query: 256 threads, %d rows, both paths\n", row);
    free(src); free(dst);
}

/* D2: the table v1 decoder (block flag 3) allocated 9 * nr bytes for a row count read from the payload. */
static void table_v1_rows(void) {
    uint32_t nr = 200000000u;
    uint8_t tb[29] = {0};                                   /* k=1 | nr | nexc=0 | noNL=0 | column: type 0, size 8, cnt 0 */
    uint32_t h[4] = {1, nr, 0, 0}; memcpy(tb, h, 16); tb[16] = 0; put32(tb + 17, 8);
    size_t dlen = sizeof tb, raw = dlen + 4, cl = 4 + 4 + dlen;
    uint8_t f[HDR + IDX + 64] = {0};
    memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = 1; f[11] = 0;
    put64(f + 12, raw); put32(f + 20, 1); put32(f + 24, 1 << 20);
    uint8_t *e = f + HDR; put32(e, (uint32_t)raw); put32(e + 4, (uint32_t)cl); put32(e + 8, 0); e[12] = C_STORE; e[13] = 3;
    uint8_t *pay = f + HDR + IDX; pay[0] = T_TBL; pay[1] = ','; put32(pay + 4, (uint32_t)dlen); memcpy(pay + 8, tb, dlen);
    uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, IDX); put32(f + 28, hc);
    long before = peak_mb();
    uint8_t out[64]; int64_t r = kolmo_decompress(f, HDR + IDX + cl, out, sizeof out, 1);
    long grew = peak_mb() - before;
    printf("table v1: nr=%u -> %lld, peak RSS +%ld MB\n", nr, (long long)r, grew);
    assert(r < 0);
    assert(grew < 64);                                     /* was about 1 GB */
    /* the decoder itself, a row count above column 0's field count: rejected before the row arrays */
    uint32_t h2[4] = {1, 20, 0, 0}; memcpy(tb, h2, 16);
    uint8_t o2[64]; assert(tbl_decode(tb, (int64_t)dlen, ',', o2, 30) < 0);
}

/* D4: a KLZMA match distance of 0xFFFFFFFF wrapped reps[0] + 1 to 0 and the decoder returned the output buffer's
 * prior contents with rc 0 (payload from review r1, work-codecs/poc_klzma_dist0.c). */
static void klzma_dist_wrap(void) {
    static const uint8_t pl[18] = {0x5d, 0x00, 0x20, 0xdf, 0xfb, 0xff, 0xff, 0xff, 0xff, 0xef, 0xff, 0xbf, 0xfe, 0xa3, 0xbc, 0x21,
                                   0x91, 0x16};
    const size_t N = 1 + 4 * 273; uint8_t *out = malloc(N); memset(out, 0x5A, N);
    int r = kolmo_klzma_decompress(pl, sizeof pl, out, N);
    printf("klzma: distance 0xFFFFFFFF -> rc %d\n", r);
    assert(r != 0);
    /* a valid stream still decodes, and a truncated one fails */
    size_t n = 1 << 16; uint8_t *src = malloc(n), *z = malloc(n * 2 + 64), *back = malloc(n);
    for (size_t i = 0; i < n; i++) src[i] = (uint8_t)("kolmo decoder hardening "[i % 24] ^ (i >> 12));
    size_t zn = kolmo_klzma_compress(src, n, z, n * 2 + 64, 5);
    assert(zn > 6);
    assert(kolmo_klzma_decompress(z, zn, back, n) == 0 && !memcmp(src, back, n));
    assert(kolmo_klzma_decompress(z, zn / 4, back, n) != 0);
    free(out); free(src); free(z); free(back);
}

/* D5: QLFC read MTF table entries the header never set: with a rank above the last entry the header filled, stack
 * bytes reached the output and the decoder returned success (n). These two payloads (mutations of valid streams,
 * found by a fuzzer that pre-filled the table with 0xEE) decoded with rc = n and 31 and 27 such bytes before. */
static const uint8_t qlfc_bad1[] = {   /* coder 1 (static), n 59 */
    0x01, 0x00, 0x00, 0x00, 0x00, 0x39, 0x00, 0x56, 0x86, 0x4d, 0x4f, 0x3b, 0x11, 0x18, 0x6c, 0x14, 0x6e, 0x91, 0x1f, 0xc1,
    0x0d, 0xca, 0x7c, 0x00, 0x00};
static const uint8_t qlfc_bad2[] = {   /* coder 2 (adaptive), n 180 */
    0x01, 0x00, 0x00, 0x00, 0x00, 0xae, 0x00, 0x4e, 0xbf, 0x58, 0x56, 0x9b, 0xfc, 0xbb, 0x3b, 0x91, 0xe5, 0xee, 0x5c, 0x6f,
    0x62, 0x60, 0xcc, 0x3d, 0xb4, 0x1f, 0xf8, 0x90, 0x89, 0x4a, 0x7d, 0xba, 0x0d, 0x30, 0xd1, 0x20, 0x00, 0xfe, 0x13, 0xa1,
    0x69, 0xb9, 0xab};
static void qlfc_mtf(void) {
    uint8_t a[256], b[256];
    int ra = kolmo_qlfc_decompress(qlfc_bad1, (int)sizeof qlfc_bad1, a, 59, 1, 1);
    int rb = kolmo_qlfc_decompress(qlfc_bad2, (int)sizeof qlfc_bad2, b, 180, 2, 1);
    printf("qlfc: crafted rank past the MTF header -> rc %d, %d\n", ra, rb);
    assert(ra < 0 && rb < 0);
    /* valid data still round-trips through both coders */
    int m = 1 << 16; uint8_t *src = malloc(m), *z = malloc(m + 4096), *back = malloc(m);
    for (int i = 0; i < m; i++) src[i] = (uint8_t)("abracadabra "[i % 12] + (i % 997 == 0));
    for (int coder = 1; coder <= 2; coder++) {
        int zn = kolmo_qlfc_compress(src, z, m, coder, 1);
        assert(zn > 0);
        assert(kolmo_qlfc_decompress(z, zn, back, m, coder, 1) == m && !memcmp(src, back, m));
    }
    free(src); free(z); free(back);
}

/* D7: khuf computed stream starts in int: a stream length of 2^31 put stream 1 2 GiB before the input. The input is
 * a mapping of 2^31 + 64 bytes of which only the first page is touched. */
static void khuf_offsets(void) {
    const size_t L0 = (size_t)1 << 31, cn = L0 + 64;
    uint8_t *in = mmap(NULL, cn, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (in == MAP_FAILED) { printf("khuf: no 2 GiB mapping, skipped\n"); return; }
    size_t i = 0; in[i++] = 1; in[i++] = 'a'; in[i++] = 1; in[i++] = 'b'; in[i++] = 1;   /* two symbols, 1 bit each */
    in[i++] = 0x80; in[i++] = 0x80; in[i++] = 0x80; in[i++] = 0x80; in[i++] = 0x08;      /* L0 = 2^31 (uv) */
    in[i++] = 0; in[i++] = 0;                                                             /* L1 = L2 = 0 */
    uint8_t out[64]; int r = kolmo_khuf_decompress(in, cn, out, 64);
    printf("khuf: stream length 2^31 -> rc %d\n", r);
    assert(r != 0);
    munmap(in, cn);
}

/* ---- review40 (SYNTHESIS.md section 2, bugs 6, 7, 8, 10, 16); the vectors are the reviewers' reproducers */
static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); assert(f);
    fseek(f, 0, SEEK_END); long z = ftell(f); rewind(f); assert(z >= 0);
    uint8_t *b = malloc((size_t)z + 1); assert(b);
    assert(fread(b, 1, (size_t)z, f) == (size_t)z); fclose(f); *n = (size_t)z; return b;
}
static void fix_crc(uint8_t *f) {   /* the header and index CRC after a mutation of either */
    uint32_t nb = get32(f + 20), hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, f + HDR, (size_t)nb * IDX); put32(f + 28, hc);
}
static uint64_t payload_at(const uint8_t *f, uint32_t blk) {   /* the offset of block blk's payload (plan prefix first) */
    uint32_t nb = get32(f + 20); uint64_t po = HDR + (uint64_t)nb * IDX;
    for (uint32_t i = 0; i < blk; i++) po += get32(f + HDR + (size_t)i * IDX + 4);
    return po;
}
static int64_t decode_n(const uint8_t *f, size_t n, uint8_t **out, int threads, uint64_t max_memory) {
    int64_t o = kolmo_original_size(f, n); if (o < 0) return o;
    *out = malloc(o ? (size_t)o : 1); assert(*out);
    kolmo_decode_limits L = {0, 0, 0, max_memory};
    return kolmo_decompress_limited(f, n, *out, (size_t)o, threads, &L);
}

/* Bug 6: KAU1 chunk_log2 30 (every encoder writes 18) made the decoder allocate 16 GiB per chunk and abort() when
 * that failed. Refused now before anything is allocated; and no abort() is left in the audio coder. */
static void audio_chunk_cap(void) {
    size_t n; uint8_t *f = slurp("tests/vectors/review40/aud-chunk30.kolmo", &n), *out = NULL;
    /* no memory limit: the frame claims 2 GiB of output, which the auto limit (half of RAM) refuses on small hosts
     * before the KAU1 header is read; this checks the header refusal itself (the output buffer is never touched) */
    int64_t r = decode_n(f, n, &out, 1, KOLMO_MEM_MAX);
    printf("audio: forged chunk_log2 30 -> %lld\n", (long long)r);
    assert(r == KOLMO_ERR_CORRUPT); free(out); free(f);
    size_t on, wn; uint8_t *w = slurp("tests/v12/tone.wav", &wn); f = slurp("tests/v12/tone.wav.eco.kolmo", &on);
    assert(f[HDR + 12] == C_AUD);
    uint64_t k = payload_at(f, 0) + 4;                          /* the KAU1 stream */
    assert(!memcmp(f + k, "KAU1", 4) && f[k + 7] == 18);
    r = decode_n(f, on, &out, 1, 0); assert(r == (int64_t)wn && !memcmp(out, w, wn)); free(out);
    for (int c = 19; c <= 30; c += 11) {
        f[k + 7] = (uint8_t)c; r = decode_n(f, on, &out, 1, 0); free(out);
        printf("audio: chunk_log2 %d -> %lld\n", c, (long long)r);
        assert(r == KOLMO_ERR_CORRUPT);
    }
    free(f); free(w);
}

/* Bug 8: a video frame (codec 20) decoded past max_memory (353 MiB peak under 64 MiB). Admitted like every frame now,
 * and the nested frame decodes under what the outer buffers leave of the limit. */
static void video_memory(void) {
    size_t n; uint8_t *f = slurp("tests/vectors/review40/video-400.kolmo", &n), *out = NULL;
    kolmo_decode_limits L = {0, 0, 0, 64u << 20};
    assert(kolmo_check_frame(f, n, &L) == KOLMO_ERR_MEMORY);
    int64_t r = decode_n(f, n, &out, 2, 64u << 20); free(out); free(f);
    printf("video: 184 MB frame under a 64 MiB limit -> %lld\n", (long long)r);
    assert(r == KOLMO_ERR_MEMORY);
    /* a small clip: refused one byte under its declared figure, decoded at it */
    const int W = 64, H = 48, FR = 24; const char *hd = "YUV4MPEG2 W64 H48 F25:1 Ip A1:1 C420jpeg\n";
    size_t fs = (size_t)W * H * 3 / 2, yn = strlen(hd) + (size_t)FR * (6 + fs), o = 0; uint8_t *y = malloc(yn); assert(y);
    memcpy(y, hd, strlen(hd)); o = strlen(hd);
    for (int t = 0; t < FR; t++) {
        memcpy(y + o, "FRAME\n", 6); o += 6;
        for (size_t i = 0; i < fs; i++) y[o + i] = (uint8_t)(i < (size_t)W * H ? ((i % W) * 3 + (i / W) * 2 + t * 5) : 128 + (int)(i % 7));
        o += fs;
    }
    kolmo_params p = {0}; assert(!kolmo_params_for_level(3, &p)); p.threads = 2;
    size_t cap = kolmo_bound(yn, &p); uint8_t *z = malloc(cap); assert(z);
    int64_t zn = kolmo_compress(y, yn, z, cap, &p); if (zn <= 0) printf("video compress -> %lld\n", (long long)zn); assert(zn > 0);
    assert(get32(z + 20) == 1 && z[HDR + 12] == C_VID);
    int64_t d = kolmo_decode_memory(z, (size_t)zn); assert(d > 0);
    r = decode_n(z, (size_t)zn, &out, 2, (uint64_t)d - 1); free(out);
    assert(r == KOLMO_ERR_MEMORY);
    r = decode_n(z, (size_t)zn, &out, 2, (uint64_t)d);
    printf("video: %zu B clip, declared %lld B: one byte under -> refused, at it -> %lld\n", yn, (long long)d, (long long)r);
    assert(r == (int64_t)yn && !memcmp(out, y, yn)); free(out); free(z); free(y);
}

/* Bug 10: a FASTQ family block ran nt/nblk model jobs at once while the frame declares one (702 MB under -M 240M at
 * -T 8). Extra jobs are reserved with the governor now: none under a limit at the declared figure, some without one. */
static void fastq_threads(void) {
    size_t n; uint8_t *f = slurp("tests/v12/r0.0.2/reads.fastq.LU.kolmo", &n), *out = NULL;
    assert(f[HDR + 12] == C_FQ);
    int64_t d = kolmo_decode_memory(f, n), o = kolmo_original_size(f, n); assert(d > 0 && o > 0);
    int peak;
    kmem_stats_reset_peak();
    int64_t r = decode_n(f, n, &out, 8, (uint64_t)d); free(out); kmem_stats(NULL, &peak, NULL);
    printf("fastq: -T 8 at the declared %lld B -> %lld, %d job(s) reserved at once\n", (long long)d, (long long)r, peak);
    assert(r == o && peak == 1);
    kmem_stats_reset_peak();
    r = decode_n(f, n, &out, 8, KOLMO_MEM_MAX); free(out); kmem_stats(NULL, &peak, NULL);
    printf("fastq: -T 8 unlimited -> %lld, %d job(s) reserved at once\n", (long long)r, peak);
    assert(r == o && peak > 1);
    free(f);
}

/* Bug 16: what no encoder writes is refused (stored blocks with a plan or a transform, rANS and khuf as block codecs);
 * plan 7's a, b and c stay accepted, because 0.0.1 and 0.0.2 can write a shuffle's parameters there. */
static void block_strictness(void) {
    uint8_t in[8192], z[16384], *out = NULL; uint64_t s = 7;
    for (size_t i = 0; i < sizeof in; i++) { s = s * 6364136223846793005ull + 1442695040888963407ull; in[i] = (uint8_t)(s >> 56); }
    kolmo_params p = {0}; assert(!kolmo_params_for_level(3, &p)); p.threads = 1;
    int64_t zn = kolmo_compress(in, sizeof in, z, sizeof z, &p); assert(zn > 0 && z[HDR + 12] == C_STORE && !(z[10] & 1));
    uint64_t k = payload_at(z, 0);
    assert(decode_n(z, (size_t)zn, &out, 1, 0) == (int64_t)sizeof in); free(out);
    for (int m = 0; m < 4; m++) {                               /* plan t, a, b, c of a stored block */
        uint8_t g[16384]; memcpy(g, z, (size_t)zn); g[k + m] = (uint8_t)(m ? 5 : 1);
        int64_t r = decode_n(g, (size_t)zn, &out, 1, 0); free(out);
        assert(r == KOLMO_ERR_CORRUPT);
    }
    {                                                          /* a stored block with plan 1 and tflag 1 (a transpose) */
        uint8_t g[16384]; memcpy(g, z, (size_t)zn); g[k] = T_TP; g[k + 1] = 2; g[HDR + 13] = 1; fix_crc(g);
        int64_t r = decode_n(g, (size_t)zn, &out, 1, 0); free(out);
        assert(r == KOLMO_ERR_CORRUPT);
    }
    uint8_t e[64]; int64_t en = kolmo_compress(in, 0, e, sizeof e, &p);   /* empty input: the header alone, nblocks 0 */
    assert(en == HDR && get32(e + 20) == 0 && kolmo_decompress(e, (size_t)en, e + HDR, 1, 1) == 0);
    {   /* its capacity boundary: 31 bytes are refused, exactly 32 hold the frame, which decodes to nothing */
        uint8_t e32[HDR], back[1];
        assert(kolmo_compress(in, 0, e32, HDR - 1, &p) == KOLMO_ERR_DSTSIZE);
        assert(kolmo_compress(in, 0, e32, HDR, &p) == HDR && !memcmp(e32, e, HDR));
        assert(kolmo_decompress(e32, HDR, back, 0, 1) == 0 && kolmo_check_frame(e32, HDR, NULL) == 0);
        assert(kolmo_compress(in, 1, e32, HDR, &p) == KOLMO_ERR_DSTSIZE);   /* a block needs its index entry */
    }
    en = kolmo_compress(in, 1, e, sizeof e, &p); assert(en > 0 && get32(e + 20) == 1 && e[HDR + 12] == C_STORE);   /* one stored block */
    for (int c = 14; c <= 27; c += 13) {                        /* rANS and khuf are graph leaves, never block codecs */
        uint8_t g[64]; memcpy(g, e, (size_t)en); g[HDR + 12] = (uint8_t)c; fix_crc(g);
        int64_t r = kolmo_decompress(g, (size_t)en, out = malloc(1), 1, 1); free(out);
        printf("block codec %d -> %lld\n", c, (long long)r);
        assert(r == KOLMO_ERR_CORRUPT);
    }
    size_t xn, on; uint8_t *x = slurp("tests/v12/r0.0.2/code.x86.L3.kolmo", &xn), *orig = slurp("tests/v12/r0.0.2/in/code.x86", &on);
    int found = 0;
    for (uint32_t b = 0; b < get32(x + 20); b++) {
        uint64_t q = payload_at(x, b);
        if (x[q] == T_X86) { x[q + 1] = 0x55; x[q + 2] = 0xAA; x[q + 3] = 0x07; found++; }
    }
    assert(found);
    int64_t r = decode_n(x, xn, &out, 1, 0);
    printf("plan 7 with a, b, c = 55 aa 07 (as 0.0.x may write) -> %lld\n", (long long)r);
    assert(r == (int64_t)on && !memcmp(out, orig, on)); free(out); free(x); free(orig);
}

/* Bug 7: decode work. The header's mode now bounds the cost class (a context-mixing leaf in a non-ultra frame is
 * refused), and kolmo_frame_cost reports the decoded bytes per class without decoding. */
static void decode_cost(void) {
    size_t n; uint8_t *f = slurp("tests/vectors/review40/fast-graph-cm-leaf.kolmo", &n), *out = NULL;
    assert(f[5] == KOLMO_FAST && f[HDR + 12] == C_GRAPH);
    kolmo_decode_cost c;
    assert(kolmo_frame_cost(f, n, &c) == KOLMO_ERR_CORRUPT);
    int64_t r = decode_n(f, n, &out, 1, 0); free(out); free(f);
    printf("fast frame with a context-mixing leaf -> %lld\n", (long long)r);
    assert(r == KOLMO_ERR_CORRUPT);
    f = slurp("tests/vectors/review40/cm-16mib-zeros.kolmo", &n);
    assert(!kolmo_frame_cost(f, n, &c));
    printf("5,978 B codec-7 frame: model %llu B, sort %llu, fast %llu, slowest %d\n", (unsigned long long)c.bytes[KOLMO_COST_MODEL],
           (unsigned long long)c.bytes[KOLMO_COST_SORT], (unsigned long long)c.bytes[KOLMO_COST_FAST], c.slowest);
    assert(c.bytes[KOLMO_COST_MODEL] == 16u << 20 && c.slowest == KOLMO_COST_MODEL); free(f);
    f = slurp("tests/vectors/review40/video-400.kolmo", &n);
    assert(!kolmo_frame_cost(f, n, &c) && c.slowest == KOLMO_COST_FAST && c.bytes[KOLMO_COST_FAST] >= 184322435u); free(f);
    /* ultra level 2 writes context-mixing graph leaves: decoded under its own header, refused under a fast one */
    size_t vn = 1u << 20; uint8_t *v = malloc(vn * 8); assert(v); uint64_t s = 1, t = 1700000000000ull;
    for (size_t i = 0; i < vn; i++) { s = s * 6364136223846793005ull + 1442695040888963407ull; t += 1000 + (s >> 58); put64(v + 8 * i, t); }
    kolmo_params p = {KOLMO_ULTRA, 2, 2, 0, 1, 0};
    size_t cap = kolmo_bound(vn * 8, &p); uint8_t *z = malloc(cap); assert(z);
    int64_t zn = kolmo_compress(v, vn * 8, z, cap, &p); assert(zn > 0);
    assert(!kolmo_frame_cost(z, (size_t)zn, &c));
    printf("ultra level 2 int64 series: model %llu B, fast %llu B\n", (unsigned long long)c.bytes[KOLMO_COST_MODEL], (unsigned long long)c.bytes[KOLMO_COST_FAST]);
    r = decode_n(z, (size_t)zn, &out, 2, 0); assert(r == (int64_t)(vn * 8) && !memcmp(out, v, vn * 8)); free(out);
    int graph_cm = 0;
    for (uint32_t b = 0; b < get32(z + 20); b++) graph_cm |= z[HDR + (size_t)b * IDX + 12] == C_GRAPH;
    if (graph_cm && c.bytes[KOLMO_COST_MODEL]) {
        z[5] = KOLMO_FAST; fix_crc(z);
        r = decode_n(z, (size_t)zn, &out, 2, 0); free(out);
        printf("the same frame under a fast header -> %lld\n", (long long)r);
        assert(r == KOLMO_ERR_CORRUPT && kolmo_frame_cost(z, (size_t)zn, &c) == KOLMO_ERR_CORRUPT);
    } else printf("ultra level 2 wrote no context-mixing graph leaf here: header check covered by the vector only\n");
    free(z); free(v);
}

/* kmp3 (codec 56) is decoded at block level only. A graph leaf naming it would run it outside the graph block's memory
 * figure and outside the frame mode's cost class, so it is refused. The frame is the pinned kmp3 frame with its block
 * rewritten as a graph program of one leaf: codec 56 and the kmp3 stream (refused), and as a control codec 0 and the
 * original bytes (decodes). */
static size_t put_uv(uint8_t *p, uint64_t v) { size_t i = 0; while (v >= 128) { p[i++] = (uint8_t)(v | 128); v >>= 7; } p[i++] = (uint8_t)v; return i; }
static void kmp3_graph_leaf(void) {
    size_t fn, on; uint8_t *f = slurp("tests/v12/codecs/kmp3/k3-mono-lsf.mp3.LU.kolmo", &fn);
    uint8_t *orig = slurp("tests/v12/codecs/kmp3/in/k3-mono-lsf.mp3", &on);
    assert(f && orig && get32(f + 20) == 1 && f[HDR + 12] == C_MP3);
    const uint64_t q = payload_at(f, 0); const size_t kn = get32(f + HDR + 4) - 4;   /* the kmp3 stream (after the plan) */
    for (int cc = C_MP3; ; cc = C_STORE) {
        const uint8_t *d = cc == C_MP3 ? f + q + 4 : orig; size_t dn = cc == C_MP3 ? kn : on;
        uint8_t *g = malloc(HDR + IDX + 64 + dn), *out = NULL; assert(g);
        memcpy(g, f, HDR + IDX);
        uint8_t *p = g + HDR + IDX; size_t k = 0;
        p[k++] = T_KG; p[k++] = 0; p[k++] = 0; p[k++] = 0;             /* plan prefix */
        p[k++] = 'G'; p[k++] = 1; k += put_uv(p + k, 0);                 /* no nodes: stream 0 is the output */
        k += put_uv(p + k, 1); k += put_uv(p + k, 0); p[k++] = (uint8_t)cc;   /* one leaf: stream 0, codec cc */
        k += put_uv(p + k, on); k += put_uv(p + k, dn); memcpy(p + k, d, dn); k += dn;
        put32(g + HDR + 4, (uint32_t)k); g[HDR + 12] = C_GRAPH; g[HDR + 13] = 0; fix_crc(g);
        int64_t r = decode_n(g, HDR + IDX + k, &out, 1, 0);
        printf("ultra frame, graph leaf of codec %d -> %lld\n", cc, (long long)r);
        if (cc == C_MP3) assert(r == KOLMO_ERR_CORRUPT);
        else assert(r == (int64_t)on && !memcmp(out, orig, on));
        free(out); free(g);
        if (cc == C_STORE) break;
    }
    free(f); free(orig);
}
/* A graph leaf names its codec with no allow-list (transforms/graph.c), so a codec with a decompress function in the
 * codec table can be run from a leaf in any mode, outside the memory the frame declares. kjpg (codec 52) is therefore
 * in the table by name only and decoded at block level (core/decode.c). Here a pinned kjpg frame is rewritten as a
 * graph block of no nodes and one leaf: with the file stored in the leaf it decodes (the control: the graph is well
 * formed); with the leaf naming codec 52 and holding the frame's own valid kjpg stream it is refused. */
static void graph_leaf_kjpg(void) {
    size_t fn, on; uint8_t *f = slurp("tests/v12/codecs/kjpg/rst_rows.jpg.LU.kolmo", &fn), *o = slurp("tests/v12/codecs/kjpg/in/rst_rows.jpg", &on), *out = NULL;
    assert(get32(f + 20) == 1 && f[HDR + 12] == C_KJPG && get32(f + HDR) == on);
    const uint64_t k = payload_at(f, 0); const size_t zl = get32(f + HDR + 4) - 4;
    assert(k + 4 + zl == fn);
    assert(decode_n(f, fn, &out, 1, 0) == (int64_t)on && !memcmp(out, o, on)); free(out);
    assert(codec_get(C_KJPG) && !codec_get(C_KJPG)->decompress && !codec_get(C_KJPG)->compress);
    out = malloc(on); assert(out && codec_decompress(NULL, C_KJPG, f + k + 4, zl, out, on) == -1); free(out);
    for (int pass = 0; pass < 2; pass++) {
        const uint8_t *leaf = pass ? f + k + 4 : o; const size_t ll = pass ? zl : on;
        uint8_t *g = malloc(k + 64 + on); assert(g); memcpy(g, f, k); size_t q = k;
        g[q++] = T_KG; g[q++] = 0; g[q++] = 0; g[q++] = 0;
        g[q++] = 'G'; g[q++] = 1; g[q++] = 0; g[q++] = 1; g[q++] = 0; g[q++] = (uint8_t)(pass ? C_KJPG : C_STORE);   /* no node, one leaf: stream 0 */
        for (uint64_t v = on; ; v >>= 7) { if (v >= 128) g[q++] = (uint8_t)(v | 128); else { g[q++] = (uint8_t)v; break; } }
        for (uint64_t v = ll; ; v >>= 7) { if (v >= 128) g[q++] = (uint8_t)(v | 128); else { g[q++] = (uint8_t)v; break; } }
        memcpy(g + q, leaf, ll); q += ll;
        put32(g + HDR + 4, (uint32_t)(q - k)); g[HDR + 12] = C_GRAPH; g[HDR + 13] = 0; fix_crc(g);
        int64_t r = decode_n(g, q, &out, 1, 0);
        printf("graph block with one %s leaf -> %lld\n", pass ? "kjpg (codec 52)" : "stored", (long long)r);
        if (!pass) assert(r == (int64_t)on && !memcmp(out, o, on));
        else assert(r == KOLMO_ERR_CORRUPT);
        free(out); free(g);
    }
    free(f); free(o);
}

/* fuzz_ext, 2026-12-06: a kimg block (codec 31) sized its two error rows by the row width it claims, 48 bytes per byte
 * of iw, however few pixels it held. The fuzzer's frame (iw 1,145,241,632, phase 552,545,074, 0 pixels) asked calloc
 * for 55 GB and ASan aborted. The rows now cover the columns the pixels reach (at most 48 npx + 24 bytes, the same
 * values read), and rows above the call's memory limit are KOLMO_ERR_MEMORY. */
static void kimg_error_rows(void) {
    size_t base;
    assert(kimg_rows(0, 1145241632u, 552545074u, &base) == 0 && base == 552545074u);
    assert(kimg_rows(5000, 640, 0, &base) == 1280 && base == 0);                 /* a whole image: both parities */
    /* the fuzzer's input (sel, q, frame); fuzz_ext fixes the header CRC (sel bit 0) */
    size_t n; uint8_t *f = slurp("fuzz/regressions/fuzz_ext/oom-kimg-error-rows", &n), *out = NULL;
    assert(n == 129 && (f[0] & 1)); fix_crc(f + 2);
    assert(get32(f + 2 + 20) == 1 && f[2 + HDR + 12] == C_KIMG);
    for (int i = 0; i < 2; i++) {
        int64_t r = decode_n(f + 2, n - 2, &out, 1, i ? KOLMO_MEM_MAX : 0); free(out);
        printf("kimg: iw 1,145,241,632, phase 552,545,074, 0 pixels (%s limit) -> %lld\n", i ? "no" : "auto", (long long)r);
        /* decoded (nothing), then refused by the block checksum; the frame declares 2.6 GiB, which the auto limit
         * (half of RAM) refuses first on small hosts */
        assert(r == KOLMO_ERR_CHECKSUM || (!i && r == KOLMO_ERR_MEMORY));
    }
    free(f);

    /* Every shape of run against its round trip (under ASan: every entry inside the rows): 1-4 channels, the run within
     * one row, wrapping once, reaching a third row, at its boundaries, and rows of 2^32 - 16 bytes. */
    int shapes = 0;
    for (uint32_t ich = 1; ich <= 4; ich++) {
        const uint32_t ws[] = {ich, 2 * ich, 3 * ich, 16 * ich, 333 * ich, 0xFFFFFFF0u / ich * ich};
        for (size_t wi = 0; wi < sizeof ws / sizeof *ws; wi++) {
            const uint32_t iw = ws[wi];
            const uint32_t ps[] = {0, ich, iw / 2 / ich * ich, iw - ich};
            for (size_t pi = 0; pi < sizeof ps / sizeof *ps; pi++) {
                const uint32_t ph = ps[pi]; int seen = ph >= iw;
                for (size_t q = 0; q < pi; q++) seen |= ps[q] == ph;
                if (seen) continue;
                const uint64_t L1 = (uint64_t)iw - ph, L2 = 2 * (uint64_t)iw - ph;
                const uint64_t ns[] = {0, 1, ich, 7 * ich + 1, L1 - 1, L1, L1 + 1, L2 - 1, L2, L2 + 1, L2 + 3 * (uint64_t)iw + 5};
                for (size_t ni = 0; ni < sizeof ns / sizeof *ns; ni++) {
                    const uint64_t npx = ns[ni]; if (npx > 20000) continue;
                    const size_t head = 5, tail = 3, len = head + (size_t)npx + tail, cap = 2 * len + 256;
                    uint8_t *in = malloc(len), *z = malloc(cap), *back = malloc(len); assert(in && z && back);
                    uint64_t s = 99 + npx * 31 + ph;
                    for (size_t k = 0; k < len; k++) {
                        s = s * 6364136223846793005ull + 1442695040888963407ull;
                        const uint64_t p = ph + (k >= head ? k - head : 0), x = p % iw, y = p / iw;
                        in[k] = (uint8_t)(x * 3 + y * 5 + (x % ich) * 40 + (s >> 62));
                    }
                    size_t zn = kimg_compress(in, len, iw, ich, ph, head, (size_t)npx, z, cap);
                    assert(zn > 0);
                    memset(back, 0xEE, len);
                    assert(kimg_decompress(z, zn, back, len) == 0 && !memcmp(back, in, len));
                    assert(kimg_rows((size_t)npx, iw, ph, &base) <= 2 * npx);    /* at most 48 npx + 24 bytes */
                    free(in); free(z); free(back); shapes++;
                }
            }
        }
    }
    printf("kimg: %d shapes round-trip\n", shapes);
    {   /* the limit on the stream itself: rows of 667 entries (5000 samples of 333-byte rows) are 16,008 bytes */
        const size_t len = 5000; uint8_t *in = malloc(len), *z = malloc(2 * len + 256), *back = malloc(len); assert(in && z && back);
        for (size_t k = 0; k < len; k++) in[k] = (uint8_t)((k % 333) * 3 + (k / 333) * 5 + (k * 7919 >> 3 & 3));
        size_t zn = kimg_compress(in, len, 333, 1, 0, 0, len, z, 2 * len + 256); assert(zn > 0);
        assert((kimg_rows(len, 333, 0, &base) + 1) * KIMG_ES * sizeof(uint16_t) == 16008);
        kmem_tls_dec_cap = 16007; int r1 = kimg_decompress(z, zn, back, len);
        kmem_tls_dec_cap = 16008; int r2 = kimg_decompress(z, zn, back, len);
        kmem_tls_dec_cap = 0;
        printf("kimg: rows of 16,008 B under a limit of 16,007 -> %d, of 16,008 -> %d\n", r1, r2);
        assert(r1 == KIMG_EMEM && r2 == 0 && !memcmp(back, in, len));
        free(in); free(z); free(back);
    }

    /* A valid wide image (4 rows of 400,000 bytes): its rows (19.2 MB) are more than the figure it declares, which does
     * not count them. Refused under a limit at that figure, decoded without one. Then the same block claiming rows
     * of 2^32 - 1 bytes from phase 2^32 - 16: 48 iw would be 206 GB; the rows are 24 npx now. */
    const uint32_t W = 400000, H = 4; char hd[32]; const int hn = snprintf(hd, sizeof hd, "P5\n%u %u\n255\n", W, H);
    const size_t vn = (size_t)hn + (size_t)W * H; uint8_t *v = malloc(vn); assert(v);
    memcpy(v, hd, (size_t)hn);
    {   /* rows of a random walk, the next row a little above it: kimg codes it smaller than the other codecs */
        uint64_t s = 9; int w = 128; uint8_t *row = v + hn;
        for (uint32_t x = 0; x < W; x++) { s = s * 6364136223846793005ull + 1442695040888963407ull; w += (int)((s >> 32) % 7) - 3; w = w < 8 ? 8 : w > 247 ? 247 : w; row[x] = (uint8_t)w; }
        for (uint32_t y = 1; y < H; y++)
            for (uint32_t x = 0; x < W; x++) { s = s * 6364136223846793005ull + 1442695040888963407ull; v[hn + (size_t)y * W + x] = (uint8_t)(row[x] + 2 * (int)y + (int)((s >> 32) % 3) - 1); }
    }
    kolmo_params p = {KOLMO_MAX, 0, 1, 0, 1, 0};
    size_t cap = kolmo_bound(vn, &p); uint8_t *z = malloc(cap); assert(z);
    int64_t zn = kolmo_compress(v, vn, z, cap, &p); assert(zn > 0);
    if (get32(z + 20) == 1 && z[HDR + 12] == C_KIMG) {
        const uint64_t k = payload_at(z, 0) + 4;                               /* the kimg stream */
        const uint32_t iw = kimg_g32(z + k + 4), npx = kimg_g32(z + k + 16);
        const uint64_t rows = (kimg_rows(npx, iw, kimg_g32(z + k + 8), &base) + 1) * KIMG_ES * sizeof(uint16_t);
        int64_t d = kolmo_decode_memory(z, (size_t)zn); assert(d > 0 && rows > (uint64_t)d);
        int64_t r = decode_n(z, (size_t)zn, &out, 1, (uint64_t)d); free(out);
        printf("kimg: %zu B image, rows %llu B, declared %lld B: at the declared figure -> %lld\n", vn, (unsigned long long)rows, (long long)d, (long long)r);
        assert(r == KOLMO_ERR_MEMORY);
        r = decode_n(z, (size_t)zn, &out, 1, rows + (uint64_t)d); assert(r == (int64_t)vn && !memcmp(out, v, vn)); free(out);
        r = decode_n(z, (size_t)zn, &out, 2, 0); assert(r == (int64_t)vn && !memcmp(out, v, vn)); free(out);
        kimg_p32(z + k + 4, 0xFFFFFFFFu); kimg_p32(z + k + 8, 0xFFFFFFF0u);
        r = decode_n(z, (size_t)zn, &out, 1, (uint64_t)d); free(out);
        assert(r == KOLMO_ERR_MEMORY);
        r = decode_n(z, (size_t)zn, &out, 1, KOLMO_MEM_MAX); free(out);
        printf("kimg: the same block as rows of 2^32 - 1 bytes -> %lld under its figure, %lld without a limit\n",
               (long long)KOLMO_ERR_MEMORY, (long long)r);
        assert(r == KOLMO_ERR_CHECKSUM || r == KOLMO_ERR_CORRUPT);
    } else printf("kimg: level 9 kept codec %d for the wide image: the limit is checked on the stream only\n", z[HDR + 12]);
    free(z); free(v);
}

/* A kjpg block under an explicit memory limit (core/blocks.c): the codec's working set follows the picture's blocks,
 * not the bytes of the block, so the encoder asks before the codec runs (from the file's headers) and again for the
 * stream it wrote, with the figure the decoder computes. On a pinned frame: no limit and a limit at the step the
 * frame header rounds the figure up to pass, a limit one byte below that step does not (a decoder holds the declared
 * step against its limit, so the exact figure is not enough), and the second figure is blk_dec_need's. */
static void kjpg_memory_limit(void) {
    size_t fn, on; uint8_t *f = slurp("tests/v12/codecs/kjpg/rst_rows.jpg.LU.kolmo", &fn), *o = slurp("tests/v12/codecs/kjpg/in/rst_rows.jpg", &on);
    assert(f && o && get32(f + 20) == 1 && f[HDR + 12] == C_KJPG && get32(f + HDR) == on);
    const uint64_t k = payload_at(f, 0); const size_t cl = get32(f + HDR + 4), zl = cl - 4;
    const uint64_t dec = blk_dec_need(C_KJPG, 0, on, f + k, cl, KOLMO_MAX_VERSION, 0), enc = kmem_buffers(on) + kjpg_frame_need(o, on);
    printf("kjpg block of %zu bytes: %llu bytes to decode, %llu for the encoder's test before the codec\n", on, (unsigned long long)dec, (unsigned long long)enc);
    assert(dec == kmem_buffers(on) + kjpg_need(f + k + 4, zl, on) && dec > 11 * KMEM_MIB && dec < 16 * KMEM_MIB && enc >= dec && enc < dec + 4 * on);
    const uint64_t decl = kmem_declared(kmem_code(dec)), encl = kmem_declared(kmem_code(enc));
    assert(decl >= dec && decl == kmem_declared(f[11]) && encl >= enc);      /* the frame declares that step */
    assert(kjpg_cap_after(f + k + 4, zl, on, 0) && kjpg_cap_after(f + k + 4, zl, on, decl) && !kjpg_cap_after(f + k + 4, zl, on, decl - 1));
    assert(kjpg_cap_before(o, on, 0) && kjpg_cap_before(o, on, encl) && !kjpg_cap_before(o, on, encl - 1));
    assert(dec == decl || !kjpg_cap_after(f + k + 4, zl, on, dec));           /* the exact figure, below the step: not enough */
    assert(!kjpg_cap_before(o, 1, 256 * KMEM_MIB) && !kjpg_cap_after(f + k + 4, 3, on, 256 * KMEM_MIB));   /* no frame, no stream: not kept */
    /* The block coder reads the limit rounded down to a declarable step (kmem_cap_step, core/compress.c). With that,
     * for limits at a step, one byte to either side of it and one byte under the next: a stream that is kept declares
     * no more than the limit as given, so the frame decodes under the same -M; one byte under the step the figure
     * rounds up to, the stream is not kept; and the working memory the codec is told is within what the stepped limit
     * leaves beside the block's buffers. */
    {
        const uint64_t up = kmem_declared((uint8_t)(kmem_code(dec) + 1)), xs[] = { decl - 1, decl, decl + 1, up - 1, up, encl - 1, encl, encl + 1 };
        for (size_t i = 0; i < sizeof xs / sizeof *xs; i++) {
            const uint64_t x = xs[i], c = kmem_cap_step(x); assert(c <= x && kmem_declared(kmem_code(c)) == c);
            const int after = kjpg_cap_after(f + k + 4, zl, on, c), before = kjpg_cap_before(o, on, c);
            assert(after == (x >= decl) && before == (x >= encl));
            assert(!after || kmem_declared(f[11]) <= x);                         /* kept: the frame's declaration is within the limit */
            assert(kjpg_cap_mem(on, c) <= c - kmem_buffers(on) && (!before || kjpg_cap_mem(on, c) >= kjpg_frame_need(o, on)));
        }
        assert(kmem_cap_step(decl - 1) < decl && !kjpg_cap_after(f + k + 4, zl, on, kmem_cap_step(decl - 1)));
    }
    free(f); free(o);
}

/* kjpg (codec 52) takes no more memory than the figure declared for the call, on both sides. Every allocation of the
 * codec is counted here (KJPG_TRACK, codecs/kjpg.c).
 * Decoder (safety review of #129): the figure of a frame header comes from the block count in the part's header
 * (kjpg_need), while the arrays follow the frame in the part's metadata. A part that declared 0 or 1 blocks over the
 * metadata of a 4096x4096 picture (fuzz/regressions/fuzz_kjpg, 93-byte streams) made the decoder take 42.7 MB against
 * 11.97 MB declared before it refused the part, and 2.2 GiB against 20 MB with a 32768x32768 frame. The count is now
 * checked against the frame before any array that follows the frame is allocated, and a header with no blocks is not
 * a stream.
 * Encoder: the planner counts 24 n + 32 MiB for a kjpg block (core/memneed.c), and the codec's arrays follow the
 * picture's blocks (up to 2 n + 65536 a picture). The codec is given the figure and refuses a picture that needs
 * more, from its headers and before anything is allocated; a picture that follows another in the block is read
 * while the first is held, and is counted beside it.
 * Parts: a stream of n bytes of file has at most 16 + n / 4096, since each is decoded with tables of its own. */
static size_t kj_flat_jpeg(uint8_t *b, int X, int Y, size_t pad) {   /* a grey baseline picture whose blocks are two bits each */
    size_t n = 0; const size_t nb = (size_t)((X + 7) / 8) * (size_t)((Y + 7) / 8);
    b[n++] = 0xFF; b[n++] = 0xD8;
    while (pad) { const size_t l = pad > 60000 ? 60000 : pad; b[n++] = 0xFF; b[n++] = 0xFE; b[n++] = (uint8_t)((l + 2) >> 8); b[n++] = (uint8_t)(l + 2); memset(b + n, 0, l); n += l; pad -= l; }
    b[n++] = 0xFF; b[n++] = 0xDB; b[n++] = 0; b[n++] = 67; b[n++] = 0; memset(b + n, 16, 64); n += 64;
    const uint8_t sof[] = { 0xFF, 0xC0, 0, 11, 8, (uint8_t)(Y >> 8), (uint8_t)Y, (uint8_t)(X >> 8), (uint8_t)X, 1, 1, 0x11, 0 };
    memcpy(b + n, sof, sizeof sof); n += sizeof sof;
    for (int t = 0; t < 2; t++) {                                  /* DC and AC table 0: one code, of one bit, for symbol 0 */
        b[n++] = 0xFF; b[n++] = 0xC4; b[n++] = 0; b[n++] = 20; b[n++] = (uint8_t)(t << 4); b[n++] = 1; memset(b + n, 0, 15); n += 15; b[n++] = 0;
    }
    const uint8_t sos[] = { 0xFF, 0xDA, 0, 8, 1, 1, 0x00, 0, 63, 0 };
    memcpy(b + n, sos, sizeof sos); n += sizeof sos;
    memset(b + n, 0, nb / 4); n += nb / 4;                         /* nb a multiple of 4: whole bytes */
    b[n++] = 0xFF; b[n++] = 0xD9;
    return n;
}
static int kj_parts_of(const uint8_t *z, size_t zl, uint64_t n, uint64_t *blocks) {
    int parts = 0;
    for (;;) {
        kj_head h; if (kj_read_head(z, zl, n, &h)) return -1;
        if (blocks && parts < 2) blocks[parts] = h.nblocks;
        parts++; if (!h.more) return parts;
        z += h.hdr + h.coded; zl -= h.hdr + (size_t)h.coded; n -= h.raw;
    }
}
static void kjpg_declared_memory(void) {
    /* the decoder: the two regression inputs (0 | n, 24 bits | stream) */
    static const char *const reg[2] = { "fuzz/regressions/fuzz_kjpg/oom-kjpg-blocks-declared-0", "fuzz/regressions/fuzz_kjpg/oom-kjpg-blocks-declared-1" };
    for (int t = 0; t < 2; t++) {
        size_t fn; uint8_t *f = slurp(reg[t], &fn); assert(fn > 8 && !f[0]);
        const size_t n = (size_t)f[1] | (size_t)f[2] << 8 | (size_t)(f[3] & 15) << 16; uint8_t *o = malloc(n + 1); assert(o);
        const uint64_t need = kjpg_need(f + 4, fn - 4, n);
        const size_t base = kj_t_live; kj_t_peak = base;
        const int r = kjpg_decompress(f + 4, fn - 4, o, n);
        printf("kjpg part that declares %d blocks over a 4096x4096 frame: figure %llu, decoder peak %zu, ret %d\n", t, (unsigned long long)need, kj_t_peak - base, r);
        assert(r == -1 && kj_t_live == base && kj_t_peak - base <= need);
        assert(t ? need > 11 * KMEM_MIB && need < 12 * KMEM_MIB : need == 0);   /* no blocks: refused from the header, nothing allocated */
        free(f); free(o);
    }
    /* valid streams: the encoder within the planner's figure, the decoder within the stream's */
    static const char *const ok[] = { "tests/v12/codecs/kjpg/in/rst_rows.jpg", "tests/jpeg/two_images.jpg", "tests/jpeg/cmyk_adobe.jpg", "tests/jpeg/tiny_1x1.jpg", NULL };
    for (int t = 0; ok[t]; t++) {
        size_t n; uint8_t *b = slurp(ok[t], &n), *z = malloc(n + 1024), *o = malloc(n); assert(z && o);
        size_t base = kj_t_live; kj_t_peak = base;
        const size_t zl = kjpg_compress(b, n, z, n + 1024, KJPG_ENC_NEED(n));
        const size_t epeak = kj_t_peak - base; assert(zl && kj_t_live == base && epeak <= KJPG_ENC_NEED(n));
        const uint64_t need = kjpg_need(z, zl, n); assert(need);
        base = kj_t_live; kj_t_peak = base;
        assert(!kjpg_decompress(z, zl, o, n) && !memcmp(o, b, n) && kj_t_live == base && kj_t_peak - base <= need);
        printf("%s: encoder peak %zu of %llu, decoder peak %zu of %llu\n", ok[t], epeak, (unsigned long long)KJPG_ENC_NEED(n), kj_t_peak - base, (unsigned long long)need);
        if (t == 1) {
            /* two pictures in one file: with memory for the first and not for both, the second gets no part of its own */
            uint64_t nb[2] = { 0, 0 }; assert(kj_parts_of(z, zl, n, nb) == 2);
            const uint64_t both = 3 * (uint64_t)n + KJ_NEED_FIXED + 132 * (nb[0] + nb[1]);
            uint8_t *z2 = malloc(n + 1024); assert(z2);
            base = kj_t_live; kj_t_peak = base;
            size_t z2l = kjpg_compress(b, n, z2, n + 1024, both);
            assert(z2l == zl && !memcmp(z, z2, zl) && kj_t_peak - base <= both);
            base = kj_t_live; kj_t_peak = base;
            z2l = kjpg_compress(b, n, z2, n + 1024, both - 1);
            assert(z2l && kj_parts_of(z2, z2l, n, NULL) == 1 && kj_t_peak - base <= both - 1 && !kjpg_decompress(z2, z2l, o, n) && !memcmp(o, b, n));
            base = kj_t_live; kj_t_peak = base;                      /* not for the first either: nothing coded, nothing allocated */
            assert(!kjpg_compress(b, n, z2, n + 1024, 3 * (uint64_t)n + KJ_NEED_FIXED + 132 * nb[0] - 1) && kj_t_peak == base);
            free(z2);
        }
        free(b); free(z); free(o);
    }
    /* a picture of 400,000 blocks in 168 KB: 65 MB of working memory against the 37.6 MB the planner counts */
    {
        uint8_t *b = malloc(1 << 20), *z = malloc(1 << 20), *o = malloc(1 << 20); assert(b && z && o);
        const size_t n = kj_flat_jpeg(b, 5120, 5000, 68000);
        const uint64_t fig = 3 * (uint64_t)n + KJ_NEED_FIXED + 132 * (uint64_t)400000;
        size_t base = kj_t_live; kj_t_peak = base;
        assert(fig > KJPG_ENC_NEED(n) && !kjpg_compress(b, n, z, 1 << 20, KJPG_ENC_NEED(n)) && kj_t_peak == base);
        const size_t zl = kjpg_compress(b, n, z, 1 << 20, fig);     /* with the memory it needs it is coded, within it */
        const size_t epeak = kj_t_peak - base;
        assert(zl && epeak <= fig && epeak > KJPG_ENC_NEED(n) && !kjpg_compress(b, n, z + zl, (1 << 20) - zl, fig - 1));
        const uint64_t need = kjpg_need(z, zl, n);
        base = kj_t_live; kj_t_peak = base;
        assert(need > 132 * (uint64_t)400000 && !kjpg_decompress(z, zl, o, n) && !memcmp(o, b, n) && kj_t_peak - base <= need);
        printf("flat 5120x5000 picture of %zu bytes: refused with %llu bytes, coded in %zu with %llu allowed (stream %zu bytes)\n", n, (unsigned long long)KJPG_ENC_NEED(n), epeak, (unsigned long long)fig, zl);
        /* the block coder hands the codec the planner's figure, or what an explicit limit leaves beside the block's buffers */
        assert(kjpg_cap_mem(n, 0) == KJPG_ENC_NEED(n) && kmem_enc_codec(C_KJPG, 0, n) == KJPG_ENC_NEED(n));
        assert(kjpg_cap_mem(n, kmem_buffers(n)) == 0 && kjpg_cap_mem(n, kmem_buffers(n) + 4096) == 4096 && kjpg_cap_mem(n, (uint64_t)1 << 40) == KJPG_ENC_NEED(n));
        free(b); free(z); free(o);
    }
    /* the parts of a stream together (kj_lim): N copies of a picture in a row, as the encoder cuts them and as N
     * one-part streams joined by hand. A 650-byte picture: 18 parts are within 16 + n / 4096 and decode, 20 are not a
     * stream, and the encoder stops cutting at 19. A flat 2048x2048 picture (65536 blocks in 16.5 KB): two are within
     * 2 n + 65536 blocks, three are not, and the encoder gives the third no part. */
    {
        uint8_t *b1 = malloc(1 << 16), *z1 = malloc(1 << 16); assert(b1 && z1);
        for (int c = 0; c < 4; c++) {
            const int N = c == 0 ? 18 : c == 1 ? 20 : c, flat = c >= 2, good = c == 0 || c == 2; size_t n1 = 0;
            if (flat) n1 = kj_flat_jpeg(b1, 2048, 2048, 0); else { uint8_t *t = slurp("tests/jpeg/tiny_1x1.jpg", &n1); assert(n1 < 1000); memcpy(b1, t, n1); free(t); }
            const size_t z1l = kjpg_compress(b1, n1, z1, 1 << 16, KJPG_ENC_NEED(n1)); kj_head h; assert(z1l && !kj_read_head(z1, z1l, n1, &h) && !h.more && h.stop == KJ_ALL);
            const size_t n = n1 * (size_t)N; uint8_t *b = malloc(n), *z = malloc((z1l + 8) * (size_t)N), *o = malloc(n); size_t zl = 0; assert(b && z && o);
            for (int i = 0; i < N; i++) {
                memcpy(b + (size_t)i * n1, b1, n1);
                if (i == N - 1) { memcpy(z + zl, z1, z1l); zl += z1l; break; }
                memcpy(z + zl, z1, h.hdr); z[zl + 1] |= 4; zl += h.hdr;        /* another part follows: its bytes of file and of coded data */
                zl += kj_putv(z + zl, n1); zl += kj_putv(z + zl, h.coded);
                memcpy(z + zl, z1 + h.hdr, (size_t)h.coded); zl += (size_t)h.coded;
            }
            const kj_lim lim = kj_lim_of(n); const uint64_t need = kjpg_need(z, zl, n); const int r = kjpg_decompress(z, zl, o, n), same = !r && !memcmp(o, b, n);
            const size_t el = kjpg_compress(b, n, o, n, KJPG_ENC_NEED(n)); const int ep = el ? kj_parts_of(o, el, n, NULL) : 0;
            printf("%d parts of %llu blocks for %zu bytes of file (at most %llu parts, %llu blocks): figure %llu, ret %d; the encoder writes %d\n", N, (unsigned long long)h.nblocks, n,
                   (unsigned long long)lim.parts, (unsigned long long)lim.blocks, (unsigned long long)need, r, ep);
            if (good) assert(need && same && ep == N); else assert(!need && r == -1 && ep == N - 1);
            assert(good == (N <= (int)lim.parts && N * h.nblocks <= lim.blocks));
            if (el) { uint8_t *o2 = malloc(n); assert(o2 && kjpg_need(o, el, n) && !kjpg_decompress(o, el, o2, n) && !memcmp(o2, b, n)); free(o2); }
            free(b); free(z); free(o);
        }
        free(b1); free(z1);
    }
}

/* LANE_RULES (#130 review): a graph leaf names its codec with no allow-list, so a whole-frame format codec must not be
 * reachable from one. Codec 58 (stream rebuilds) is registered without a decoder and decoded by core/decode.c only:
 * a graph frame whose leaves are renamed 58 must fail cleanly, in its own mode and under an ultra header. */
static void graph_leaf_srb(void) {
    size_t vn = 1u << 18; uint8_t *v = malloc(vn * 8); assert(v); uint64_t s = 7, t = 1700000000000ull;
    for (size_t i = 0; i < vn; i++) { s = s * 6364136223846793005ull + 1442695040888963407ull; t += 1000 + (s >> 58); put64(v + 8 * i, t); }
    kolmo_params p = {0}; assert(!kolmo_params_for_level(3, &p)); p.threads = 1;
    size_t cap = kolmo_bound(vn * 8, &p); uint8_t *z = malloc(cap), *out = NULL; assert(z);
    int64_t zn = kolmo_compress(v, vn * 8, z, cap, &p); assert(zn > 0);
    int64_t r = decode_n(z, (size_t)zn, &out, 1, 0); assert(r == (int64_t)(vn * 8) && !memcmp(out, v, vn * 8)); free(out);
    parsed_t P;
    assert(!scan_whole_frame(z, (size_t)zn, &P));
    assert(!frame_prepare(&P, NULL, frame_codec_budget(kmem_limit_of(0), frame_offset_bytes(P.nb))));
    int leaves = 0;
    for (uint32_t b = 0; b < P.nb; b++) {
        if (P.idx[(size_t)b * IDX + 12] != C_GRAPH) continue;
        uint8_t *g = z + P.poff[b] + 4; size_t gn = (size_t)(P.poff[b + 1] - P.poff[b]) - 4, i = 2; uint64_t nn, u, nin, nout, pl, nl, rl, zl;
        assert(gn > 3 && g[0] == 'G' && g[1] == 1 && !kg_getuv(g, gn, &i, &nn));
        for (uint64_t q = 0; q < nn; q++) {
            i++; assert(!kg_getuv(g, gn, &i, &nin));
            for (uint64_t k = 0; k < nin; k++) assert(!kg_getuv(g, gn, &i, &u));
            assert(!kg_getuv(g, gn, &i, &nout) && !kg_getuv(g, gn, &i, &pl)); i += (size_t)pl;
        }
        assert(!kg_getuv(g, gn, &i, &nl));
        for (uint64_t q = 0; q < nl; q++) {
            assert(!kg_getuv(g, gn, &i, &u)); g[i++] = C_SRB; leaves++;
            assert(!kg_getuv(g, gn, &i, &rl) && !kg_getuv(g, gn, &i, &zl)); i += (size_t)zl;
        }
    }
    free(P.poff); free(P.roff);
    assert(leaves);   /* the payloads are not under the header CRC: the frame is still well formed */
    kolmo_decode_cost c;
    for (int ultra = 0; ultra < 2; ultra++) {
        if (ultra) { z[5] = KOLMO_ULTRA; fix_crc(z); }
        r = decode_n(z, (size_t)zn, &out, 1, 0); free(out);
        int64_t r4 = decode_n(z, (size_t)zn, &out, 4, 0); free(out);
        printf("graph frame (%s header) with %d leaves renamed codec 58 -> %lld / %lld (4 threads), cost %d\n", ultra ? "ultra" : "own",
               leaves, (long long)r, (long long)r4, kolmo_frame_cost(z, (size_t)zn, &c));
        assert(r < 0 && r4 < 0 && kolmo_frame_cost(z, (size_t)zn, &c) == KOLMO_ERR_CORRUPT);
    }
    free(z); free(v);
}

/* #128 decoder audit (2026-12-10): a codec-58 frame declares (byte 11) the nested frame's figure, twice the original,
 * the layout and SRB_DEC_WORK, and the decoder checks that sum against the declaration and the caller's limit before
 * it allocates anything sized by the stream. A frame that declares less than it needs is corrupt (it would otherwise
 * allocate past its own figure, up to the caller's limit); a limit one MiB below the figure is refused with
 * KOLMO_ERR_MEMORY; at the figure it decodes. The frame: a bzip2 stream written by kbz2 (level 9, 1.3 MB of words),
 * coded at level 9 with KOLMO_T_REBUILD. */
static void srb_declared_memory(void) {
    static const char *const w[] = {"stream", "rebuild", "layout", "the", "of", "memory", "figure", "declared", "frame", "a"};
    size_t tn = 1300000, k = 0; uint8_t *txt = malloc(tn); assert(txt); uint64_t s = 58;
    while (k < tn) { s = s * 6364136223846793005ull + 1442695040888963407ull; const char *x = w[(s >> 33) % 10];
                     for (size_t i = 0; x[i] && k < tn; i++) txt[k++] = (uint8_t)x[i]; if (k < tn) txt[k++] = (s >> 60) ? ' ' : '\n'; }
    kbz2_params bp; memset(&bp, 0, sizeof bp); bp.level = 9;
    uint8_t *bz = NULL; size_t bzn = 0; assert(kbz2_encode(txt, tn, &bp, &bz, &bzn) == 0 && bzn > 1024);
    kolmo_params p = {0}; assert(!kolmo_params_for_level(9, &p)); p.threads = 1; p.transforms |= KOLMO_T_REBUILD;   /* = {0}: block and mem_limit are kept from the caller */
    size_t cap = kolmo_bound(bzn, &p); uint8_t *z = malloc(cap), *out = NULL; assert(z);
    int64_t zn = kolmo_compress(bz, bzn, z, cap, &p); assert(zn > 0);
    assert(get32(z + 20) == 1 && z[HDR + 12] == C_SRB);
    const uint64_t fig = kmem_declared(z[11]);
    int64_t r = decode_n(z, (size_t)zn, &out, 1, fig); assert(r == (int64_t)bzn && !memcmp(out, bz, bzn)); free(out);
    r = decode_n(z, (size_t)zn, &out, 4, fig); assert(r == (int64_t)bzn && !memcmp(out, bz, bzn)); free(out);
    r = decode_n(z, (size_t)zn, &out, 1, fig - (1u << 20)); free(out);
    printf("codec 58: %zu-byte bzip2 stream, frame %lld bytes, declares %llu MiB: at it ok, 1 MiB below -> %lld\n",
           bzn, (long long)zn, (unsigned long long)(fig >> 20), (long long)r);
    assert(r == KOLMO_ERR_MEMORY);
    /* the declaration lowered (one step, then halved): refused as corrupt, with any limit, before the layout is made */
    for (int d = 1; d <= 8; d += 7) {
        uint8_t *g = malloc((size_t)zn); assert(g); memcpy(g, z, (size_t)zn); g[11] = (uint8_t)(z[11] - d); fix_crc(g);
        int64_t a = decode_n(g, (size_t)zn, &out, 1, KOLMO_MEM_MAX); free(out);
        printf("codec 58: byte 11 lowered by %d (%llu MiB declared) -> %lld\n", d, (unsigned long long)(kmem_declared(g[11]) >> 20), (long long)a);
        /* the payload of the one block starts after the header and index, then 4 plan bytes, then the nested frame */
        if (kmem_declared(g[11]) < kmem_declared(z[HDR + IDX + 4 + 11]) + 2 * (uint64_t)bzn + SRB_DEC_WORK) assert(a == KOLMO_ERR_CORRUPT);
        free(g);
    }
    free(z); free(bz); free(txt);
}

/* #128 review (10 Dec): KOLMO_T_COLUMNS with KOLMO_T_REBUILD. The route's frames were made from parameters with the
 * columns bit cleared, so with both bits the caller got either the codec-58 frame or a normal frame without the
 * line-aligned blocks it asked for. Codec 58 now steps aside when columns is on: with both bits the frame is the
 * columns frame, byte for byte. Input: CSV, a bzip2 stream of CSV (kbz2, level 9), CSV, which the route takes alone. */
static size_t put_dec(uint8_t *o, uint64_t v) { char t[24]; size_t k = 0, i = 0; do t[k++] = (char)('0' + v % 10); while (v /= 10); while (k) o[i++] = (uint8_t)t[--k]; return i; }
static size_t csv_rows(uint8_t *o, size_t rows, uint64_t s) {
    size_t k = 0;
    for (size_t r = 0; r < rows; r++) {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        k += put_dec(o + k, r); o[k++] = ','; k += put_dec(o + k, (s >> 40) % 100000); o[k++] = ',';
        const char *w = (s >> 20) & 1 ? "alpha" : "beta"; while (*w) o[k++] = (uint8_t)*w++; o[k++] = ',';
        k += put_dec(o + k, (s >> 8) % 1000); o[k++] = '.'; o[k++] = (uint8_t)('0' + (s >> 3) % 10); o[k++] = '\n';
    }
    return k;
}
static void srb_with_columns(void) {
    uint8_t *b = malloc(1u << 20), *a = malloc(2u << 20); assert(a && b);
    size_t bn = csv_rows(b, 15000, 2), an = csv_rows(a, 6000, 1);
    kbz2_params bp; memset(&bp, 0, sizeof bp); bp.level = 9;
    uint8_t *bz = NULL; size_t bzn = 0; assert(kbz2_encode(b, bn, &bp, &bz, &bzn) == 0 && an + bzn < (1u << 20));
    memcpy(a + an, bz, bzn); an += bzn; an += csv_rows(a + an, 6000, 3); free(bz); free(b);
    for (int lv = 8; lv <= 9; lv++) {
        uint8_t *f[3]; int64_t fn[3]; const int t[3] = {KOLMO_T_COLUMNS, KOLMO_T_REBUILD, KOLMO_T_COLUMNS | KOLMO_T_REBUILD};
        for (int i = 0; i < 3; i++) {
            kolmo_params p = {0}; assert(!kolmo_params_for_level(lv, &p)); p.threads = 1; p.transforms |= t[i];
            size_t cap = kolmo_bound(an, &p); f[i] = malloc(cap); assert(f[i]);
            fn[i] = kolmo_compress(a, an, f[i], cap, &p); assert(fn[i] > 0);
            uint8_t *out = NULL; int64_t r = decode_n(f[i], (size_t)fn[i], &out, 2, 0);
            assert(r == (int64_t)an && !memcmp(out, a, an)); free(out);
        }
        printf("columns and rebuild, level %d, %zu bytes of CSV around a %zu-byte bzip2 stream: columns %lld, rebuild %lld "
               "(codec %d), both %lld (codec %d)\n", lv, an, bzn, (long long)fn[0], (long long)fn[1], f[1][HDR + 12],
               (long long)fn[2], f[2][HDR + 12]);
        assert(get32(f[1] + 20) == 1 && f[1][HDR + 12] == C_SRB);                      /* the route takes it alone */
        assert(fn[2] == fn[0] && !memcmp(f[2], f[0], (size_t)fn[0]));               /* both: the columns frame */
        for (int i = 0; i < 3; i++) free(f[i]);
    }
    free(a);
}

/* #128 review R2-R4 (2026-12-13). A one-block frame of codec `codec` around `nested` (the layout of core/compress.c),
 * declaring `memd` */
static uint8_t *wrap_whole(int codec, const uint8_t *nested, size_t nn, uint64_t orig, uint8_t memd, size_t *fn) {
    *fn = HDR + IDX + 4 + nn; uint8_t *f = calloc(1, *fn); assert(f);
    memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = KOLMO_MAX; f[11] = memd;
    put64(f + 12, orig); put32(f + 20, 1); put32(f + 24, (uint32_t)orig);
    uint8_t *e = f + HDR; put32(e, (uint32_t)orig); put32(e + 4, (uint32_t)(4 + nn)); e[12] = (uint8_t)codec;
    f[HDR + IDX] = T_NONE; memcpy(f + HDR + IDX + 4, nested, nn); fix_crc(f);
    return f;
}
static void srb_review_fixes(void) {
    static const char *const w[] = {"bzip2", "route", "frame", "cap", "plain", "nested", "whole", "the", "a", "of"};
    size_t tn = 600000, k = 0; uint8_t *txt = malloc(tn); assert(txt); uint64_t s = 128;
    while (k < tn) { s = s * 6364136223846793005ull + 1442695040888963407ull; const char *x = w[(s >> 33) % 10];
                     for (size_t i = 0; x[i] && k < tn; i++) txt[k++] = (uint8_t)x[i]; if (k < tn) txt[k++] = (s >> 60) ? ' ' : '\n'; }
    kbz2_params bp; memset(&bp, 0, sizeof bp); bp.level = 9;
    uint8_t *bz = NULL, *out = NULL; size_t bzn = 0; assert(kbz2_encode(txt, tn, &bp, &bz, &bzn) == 0); free(txt);
    kolmo_params p = {0}; assert(!kolmo_params_for_level(9, &p)); p.threads = 1; p.transforms |= KOLMO_T_REBUILD;
    kolmo_params q = p; q.transforms &= ~KOLMO_T_REBUILD;
    size_t cap = kolmo_bound(bzn, &p); uint8_t *z = malloc(cap), *pl = malloc(cap); assert(z && pl);
    int64_t zn = kolmo_compress(bz, bzn, z, cap, &p), pn = kolmo_compress(bz, bzn, pl, cap, &q);
    assert(zn > 0 && pn > zn && z[HDR + 12] == C_SRB);
    /* R2 exact_cap: a buffer that holds the routed frame but not the plain one gets the routed frame; one byte less is
     * KOLMO_ERR_DSTSIZE (the plain frame was coded into the caller's buffer and its cap: DSTSIZE at any cap below it) */
    uint8_t *d = malloc((size_t)zn); assert(d);
    int64_t r = kolmo_compress(bz, bzn, d, (size_t)zn, &p);
    printf("codec 58 exact_cap: routed %lld B, plain %lld B: cap = routed -> %lld, ", (long long)zn, (long long)pn, (long long)r);
    assert(r == zn && !memcmp(d, z, (size_t)zn));
    r = kolmo_compress(bz, bzn, d, (size_t)zn - 1, &p); printf("one byte less -> %lld\n", (long long)r);
    assert(r == KOLMO_ERR_DSTSIZE); free(d);
    /* R3: the declaration covers the parameters (SRB_PARAM_FACTOR x the recipe) */
    { int64_t ln = kolmo_original_size(z + HDR + IDX + 4, (size_t)zn - HDR - IDX - 4); assert(ln > 0);
      uint8_t *lay = malloc((size_t)ln); assert(lay);
      assert(kolmo_decompress(z + HDR + IDX + 4, (size_t)zn - HDR - IDX - 4, lay, (size_t)ln, 1) == ln);
      uint64_t rl; assert(!srb_recipe_len(lay, (size_t)ln, &rl) && rl > 0); free(lay);
      assert(kmem_declared(z[11]) >= kmem_declared(z[HDR + IDX + 4 + 11]) + srb_dec_need(bzn, (uint64_t)ln, rl)); }
    /* R3: a layout whose recipe declares 16 MiB: the parameters' 64 MiB are counted once the layout is decoded. Under a
     * limit that covers everything but them the frame is refused for memory (it was decoded into the rebuild before) */
    { const size_t raw = 1u << 20, rl = 16u << 20, ln = 4 + 4 + rl + raw; uint8_t *lay = calloc(1, ln); assert(lay);
      memcpy(lay, "SRB1", 4); size_t o = 4; uint64_t v = rl; while (v >= 128) { lay[o++] = (uint8_t)(v | 128); v >>= 7; } lay[o++] = (uint8_t)v;
      kolmo_params q9 = {0}; assert(!kolmo_params_for_level(9, &q9)); q9.threads = 1;
      size_t nc = kolmo_bound(ln, &q9); uint8_t *nz = malloc(nc); assert(nz);
      int64_t nzn = kolmo_compress(lay, o + rl + raw, nz, nc, &q9); assert(nzn > 0); free(lay);
      const uint64_t lt = (uint64_t)kolmo_original_size(nz, (size_t)nzn), nested = kmem_declared(nz[11]);
      size_t fn; uint8_t *f = wrap_whole(C_SRB, nz, (size_t)nzn, raw, kmem_code(nested + srb_dec_need(raw, lt, rl)), &fn);
      r = decode_n(f, fn, &out, 1, nested + srb_dec_need(raw, lt, 0) + (4u << 20)); free(out);
      printf("codec 58: a 16 MiB recipe, limit without its parameters -> %lld\n", (long long)r);
      assert(r == KOLMO_ERR_MEMORY); free(f);
      /* declared without them: corrupt, whatever the limit */
      f = wrap_whole(C_SRB, nz, (size_t)nzn, raw, kmem_code(nested + srb_dec_need(raw, lt, 0)), &fn);
      if (kmem_declared(f[11]) < nested + srb_dec_need(raw, lt, rl)) { r = decode_n(f, fn, &out, 1, KOLMO_MEM_MAX); free(out); assert(r == KOLMO_ERR_CORRUPT); }
      free(f); free(nz); }
    /* R4: no whole-frame codec nests in another: SRB in SRB, SRB in video, and a nested frame naming 20, 53 or 54 */
    const int outer[2] = {C_SRB, C_VID};
    for (int a = 0; a < 2; a++) {
        size_t fn; uint8_t *f = wrap_whole(outer[a], z, (size_t)zn, bzn, kmem_code((uint64_t)1 << 32), &fn);
        r = decode_n(f, fn, &out, 1, KOLMO_MEM_MAX); free(out);
        printf("codec 58 frame nested in codec %d -> %lld\n", outer[a], (long long)r);
        assert(r == KOLMO_ERR_CORRUPT); free(f);
        const int inner[3] = {20, 53, 54};
        for (int b = 0; b < 3; b++) {
            uint8_t *g = malloc((size_t)zn); assert(g); memcpy(g, z, (size_t)zn); g[HDR + 12] = (uint8_t)inner[b]; fix_crc(g);
            f = wrap_whole(outer[a], g, (size_t)zn, bzn, kmem_code((uint64_t)1 << 32), &fn); free(g);
            r = decode_n(f, fn, &out, 1, KOLMO_MEM_MAX); free(out); assert(r == KOLMO_ERR_CORRUPT); free(f);
        }
        assert(codec_is_whole_frame(outer[a]));
    }
    free(z); free(pl); free(bz);
}
/* Whole-frame codecs (20 video, 57 columnar) are registered without coder functions (codecs/codec.c) and decoded
 * only by core/decode.c as a frame's single block: a graph leaf (transforms/graph.c names its codec from the payload)
 * that names one is refused, in every mode, before any of its decoder runs (formats/LANE_RULES.md, after #130). */
static void graph_leaf_frame_codecs(void) {
    size_t vn = 1u << 18; uint8_t *v = malloc(vn * 4), *out = NULL; assert(v); uint64_t s = 1; uint32_t t = 1000;
    for (size_t i = 0; i < vn; i++) { s = s * 6364136223846793005ull + 1442695040888963407ull; t += 3 + (uint32_t)(s >> 60); put32(v + 4 * i, t); }
    kolmo_params p = {KOLMO_FAST, 0, 1, 0, 1, 0};               /* level 3: this series is a graph block */
    size_t cap = kolmo_bound(vn * 4, &p); uint8_t *z = malloc(cap), *g = malloc(cap); assert(z && g);
    int64_t zn = kolmo_compress(v, vn * 4, z, cap, &p); assert(zn > 0 && get32(z + 20) == 1 && z[HDR + 12] == C_GRAPH);
    assert(decode_n(z, (size_t)zn, &out, 1, 0) == (int64_t)(vn * 4) && !memcmp(out, v, vn * 4)); free(out);
    for (int c = 0; c < 2; c++) for (int mode = KOLMO_FAST; mode <= KOLMO_ULTRA; mode += KOLMO_ULTRA - KOLMO_FAST) {
        const int codec = c ? C_KCOL : C_VID;
        memcpy(g, z, (size_t)zn); g[5] = (uint8_t)mode; fix_crc(g);
        const uint8_t *q = g + payload_at(g, 0); size_t n = (size_t)zn - payload_at(g, 0), i = 0, leaves = 0, at[64]; uint8_t was[64];
        while (i + 1 < n && !(q[i] == 'G' && q[i + 1] == 1)) i++;   /* the graph program after the plan prefix */
        assert(i + 1 < n); i += 2;
        uint64_t nn, nl, u; assert(!kg_getuv(q, n, &i, &nn));
        for (uint64_t k = 0; k < nn; k++) {                    /* nodes: op, inputs, outputs, parameters */
            uint64_t nin, nout, pl; i++; assert(!kg_getuv(q, n, &i, &nin));
            for (uint64_t r = 0; r < nin; r++) assert(!kg_getuv(q, n, &i, &u));
            assert(!kg_getuv(q, n, &i, &nout) && !kg_getuv(q, n, &i, &pl)); i += (size_t)pl;
        }
        assert(!kg_getuv(q, n, &i, &nl));
        for (uint64_t k = 0; k < nl; k++) {                    /* leaves: stream, codec byte, raw and coded lengths */
            uint64_t rl, zl; assert(!kg_getuv(q, n, &i, &u) && i < n);
            assert(leaves < 64); at[leaves] = (size_t)payload_at(g, 0) + i; was[leaves] = g[at[leaves]];
            g[at[leaves]] = (uint8_t)codec; i++; leaves++;
            assert(!kg_getuv(q, n, &i, &rl) && !kg_getuv(q, n, &i, &zl)); i += (size_t)zl;
        }
        assert(leaves);
        int64_t r = decode_n(g, (size_t)zn, &out, 1, 0); free(out);
        printf("graph leaves naming codec %d, mode %d -> %lld\n", codec, mode, (long long)r);
        assert(r == KOLMO_ERR_CORRUPT);
        r = decode_n(g, (size_t)zn, &out, 4, 0); free(out); assert(r == KOLMO_ERR_CORRUPT);
        for (size_t k = 0; k < leaves; k++) g[at[k]] = was[k];  /* control: the leaves as written decode */
        if (mode == KOLMO_FAST) { r = decode_n(g, (size_t)zn, &out, 1, 0); assert(r == (int64_t)(vn * 4) && !memcmp(out, v, vn * 4)); free(out); }
    }
    free(z); free(g); free(v);
}

/* Columnar frames (codec 57): the layout's size and every Snappy page's scratch are read from the stream, so each is
 * checked against the figure the frame declares before it is allocated. The frame is the pinned
 * tests/v12/codecs/kcol frame of the Snappy seed. As written it decodes under a limit at its declared figure and is
 * refused (memory) one byte under; its figure covers the nested frame's, the layout, twice the file and the scratch of
 * its largest page; with any lower figure in header byte 11 (or none) it is corrupt, at any limit; a layout longer than
 * the bound for its file is corrupt before the nested frame is decoded; and kc_inverse refuses a page above the
 * scratch it is given. */
static void kcol_declared_figure(void) {
    size_t fn, on; uint8_t *f = slurp("tests/v12/codecs/kcol/seed_snappy.parquet.LUe.kolmo", &fn);
    uint8_t *orig = slurp("tests/v12/codecs/kcol/in/seed_snappy.parquet", &on), *out = NULL;
    assert(f && orig && get32(f + 20) == 1 && f[HDR + 12] == C_KCOL && get64(f + 12) == on);
    uint8_t *g = f + HDR + IDX + 4; const size_t gn = fn - (HDR + IDX + 4);
    const uint64_t inner = kmem_declared(g[11]), tn = get64(g + 12), D = kmem_declared(f[11]);
    int64_t r = decode_n(f, fn, &out, 1, D); assert(r == (int64_t)on && !memcmp(out, orig, on)); free(out);
    r = decode_n(f, fn, &out, 4, D); assert(r == (int64_t)on && !memcmp(out, orig, on)); free(out);
    r = decode_n(f, fn, &out, 1, D - 1); free(out); assert(r == KOLMO_ERR_MEMORY);
    /* the layout, and what its pages need */
    uint8_t *t = malloc((size_t)tn), *o = malloc(on); uint64_t sc = 0; assert(t && o);
    assert(kolmo_decompress(g, gn, t, (size_t)tn, 1) == (int64_t)tn);
    assert(!kc_inverse(t, (size_t)tn, o, on, UINT64_MAX, &sc) && !memcmp(o, orig, on) && sc > 0);
    assert(!kc_inverse(t, (size_t)tn, o, on, sc, NULL) && kc_inverse(t, (size_t)tn, o, on, sc - 1, NULL) == -1);
    assert(kc_inverse(t, (size_t)tn, o, on, 0, NULL) == -1);
    const uint64_t need = inner + 2 * (uint64_t)on + tn + sc;
    assert(need <= D && tn <= kc_layout_max(on));
    printf("columnar frame: %zu B file, layout %llu B, page scratch %llu B, nested figure %llu B: needs %llu B, declares %llu B\n",
           on, (unsigned long long)tn, (unsigned long long)sc, (unsigned long long)inner, (unsigned long long)need, (unsigned long long)D);
    /* every figure header byte 11 can hold: decodes when it covers the need, corrupt below (never an allocation) */
    const uint8_t was = f[11]; int ok = 0, refused = 0;
    for (int v = 0; v < 256; v++) {
        f[11] = (uint8_t)v; fix_crc(f);
        r = decode_n(f, fn, &out, 1, KOLMO_MEM_MAX);
        if (v && kmem_declared((uint8_t)v) >= need) { assert(r == (int64_t)on && !memcmp(out, orig, on)); ok++; }
        else { assert(r == KOLMO_ERR_CORRUPT); refused++; }
        free(out);
    }
    assert(ok && refused >= was);
    printf("columnar frame: %d declared figures decode, %d below the need are corrupt\n", ok, refused);
    f[11] = was; fix_crc(f);
    /* a nested frame that claims a layout past the bound for the file (10 x the file + 1 MiB) */
    const uint64_t tn0 = get64(g + 12);
    put64(g + 12, kc_layout_max(on) + 1); fix_crc(g);
    r = decode_n(f, fn, &out, 1, KOLMO_MEM_MAX); free(out); assert(r == KOLMO_ERR_CORRUPT);
    put64(g + 12, tn0); fix_crc(g);
    r = decode_n(f, fn, &out, 1, 0); assert(r == (int64_t)on && !memcmp(out, orig, on)); free(out);
    free(t); free(o); free(f); free(orig);
}

/* Columnar layouts whose page lengths wrap (review of #131): a page's levels (lev) and value count (cnt) are varints
 * of up to 64 bits, and their sum sizes the page; lev + cnt that wraps past 2^64 to a few bytes gave a page buffer
 * (or room in the output) of those few bytes, and the levels were then copied into it: a heap overflow on a 120-byte
 * layout. Each is now checked against the layout before the sum. Both forms (plain: in place in the output; Snappy:
 * in the page scratch) and a byte-array page whose length sum is over the stream; the output's tail is a canary. */
static size_t kv_put(uint8_t *b, uint64_t v) { size_t k = 0; while (v >= 128) { b[k++] = (uint8_t)(v | 128); v >>= 7; } b[k++] = (uint8_t)v; return k; }
static void kcol_wrapping_lengths(void) {
    enum { N = 8, LEV = 100 };
    for (int form = 1; form <= 3; form++) {
        uint8_t ctrl[64], t[512], out[N + 256]; size_t c = 0, w = 0;
        const int kind = form == 3 ? 2 : 0;
        c += kv_put(ctrl + c, 1); c += kv_put(ctrl + c, 0); c += kv_put(ctrl + c, form == 3 ? 1 : (uint64_t)form);
        if (form == 2) c += kv_put(ctrl + c, 0);                /* Snappy variant 0 */
        c += kv_put(ctrl + c, 0); c += kv_put(ctrl + c, 0);    /* column 0, no V2 levels */
        c += kv_put(ctrl + c, form == 3 ? 0 : LEV); c += kv_put(ctrl + c, (uint64_t)kind);
        c += kv_put(ctrl + c, form == 3 ? 2 : 0ull - (LEV - 4));   /* lev + cnt = 4 (mod 2^64); or 2 byte arrays */
        c += kv_put(ctrl + c, 2);
        uint8_t lens[8]; put32(lens, 0xFFFFFFF0u); put32(lens + 4, 0x20u);   /* byte arrays: lengths summing past 2^32 */
        const uint64_t sl[10] = {c, 0, form == 3 ? 0 : LEV, 0, 0, 0, 0, form == 3 ? 8 : 0, form == 3 ? 16 : 0, 0};
        memcpy(t, "KCL1", 4); w = 4; w += kv_put(t + w, 1);
        for (int k = 0; k < 10; k++) w += kv_put(t + w, sl[k]);
        memcpy(t + w, ctrl, c); w += c;
        if (form != 3) { memset(t + w, 0x5A, LEV); w += LEV; }
        else { memcpy(t + w, lens, 8); w += 8; memset(t + w, 0x5A, 16); w += 16; }
        memset(out, 0xC3, sizeof out);
        const int r = kc_inverse(t, w, out, N, UINT64_MAX, NULL);
        int canary = 1; for (size_t k = N; k < sizeof out; k++) canary &= out[k] == 0xC3;
        printf("columnar layout of %zu bytes, form %d, lengths that wrap: %d, output tail %s\n", w, form, r, canary ? "untouched" : "WRITTEN");
        assert(r == -1 && canary);
    }
}

/* A columnar (or video) frame's payload is the plan bytes and one whole nested frame: bytes after the nested frame's
 * last payload that are not container extensions make the frame corrupt (FORMAT.md 7.3 and 27.1: "the rest of the
 * payload is a complete nested version-12 frame"), as format_reference.py has it. */
static void kcol_nested_tail(void) {
    size_t fn; uint8_t *f = slurp("tests/v12/codecs/kcol/seed_snappy.parquet.LUe.kolmo", &fn), *out = NULL;
    assert(f && f[HDR + 12] == C_KCOL && fn == HDR + IDX + get32(f + HDR + 4));
    for (int extra = 1; extra <= 24; extra += 23) {
        uint8_t *g = malloc(fn + (size_t)extra); assert(g); memcpy(g, f, fn); memset(g + fn, 0, (size_t)extra);
        put32(g + HDR + 4, get32(f + HDR + 4) + (uint32_t)extra); fix_crc(g);
        int64_t r = decode_n(g, fn + (size_t)extra, &out, 1, 0); free(out);
        printf("columnar frame with %d byte(s) after its nested frame -> %lld\n", extra, (long long)r);
        assert(r == KOLMO_ERR_CORRUPT);
        free(g);
    }
    int64_t r = decode_n(f, fn, &out, 1, 0); assert(r > 0); free(out); free(f);
}

int main(void) {
    log_encoder_memory();
    graph_leaf_frame_codecs();
    kcol_declared_figure();
    kcol_wrapping_lengths();
    kcol_nested_tail();
    formula_discovery_cap();
    query_threads();
    table_v1_rows();
    klzma_dist_wrap();
    qlfc_mtf();
    khuf_offsets();
    audio_chunk_cap();
    video_memory();
    fastq_threads();
    block_strictness();
    decode_cost();
    kmp3_graph_leaf();
    kimg_error_rows();
    graph_leaf_kjpg();
    kjpg_memory_limit();
    kjpg_declared_memory();
    graph_leaf_srb();
    srb_declared_memory();
    srb_with_columns();
    srb_review_fixes();
    printf("test_decoder_hardening: ALL PASSED\n");
    return 0;
}

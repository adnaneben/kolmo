/* SPDX-License-Identifier: Apache-2.0
 *
 * CLAUDE 2026-12-24 (lane U): kwrap_p4j.h, phase4j's copy of the coordinator's bench/wrappers/kwrap.h (Claude code,
 * 2026-12-17, copied at its state of 2026-12-24), with ONE change, on the decompression side only: the compressed
 * file (of 1 MiB or more; smaller ones as before) is read into an anonymous mapping this shell owns (kw_load()), and
 * for each segment whose payload is 1 MiB or more (KW_MAP_MIN), the whole pages up to the end of that payload are
 * unmapped as soon as the codec says it no longer reads it (kw_dec_rel() calls back kw_release()); a payload below
 * 1 MiB gets no release and is decoded exactly as kw_dec() does (lane U's step U1c; kw_decompress(), `rf`).
 * [CLAUDE 2026-12-24 (lane RF): "1 MiB or more" added (R5-verify-review nit 6); was "each segment's payload".]
 * phase4j's decoder calls the release after every block's column is
 * decoded and before the inverse's scratch is allocated (frame.c b4_unpack_ex()),
 * so the compressed bytes no longer sit beside the inverse's scratch at the decoder's peak (plan/ROUND5.md, lane U
 * step 1). Everything else is kwrap.h's: the container ("KWB1") and its bytes are identical, compression is
 * unchanged, the CRC is checked the same way. The mapping is anonymous memory filled with read(), not a file mapping,
 * so before its release it counts in the peak footprint and in the resident size exactly as kwrap.h's malloc does:
 * the saving measured is the release, nothing else. The codec 18 control (bench/wrappers/c18.c) still uses kwrap.h,
 * whose decoder holds the whole compressed file until the end: say so beside any memory comparison.
 * CLAUDE 2026-12-27 (lane SC): a SECOND change, on both sides: the container's CRC-32C of the original bytes is no longer
 * computed by a pass of its own over the whole input (compression) or output (decompression). For each coded segment
 * the codec extends the shell's running CRC from the pass it makes anyway for its frame's CRC word (kw_enc_crc(),
 * kw_dec_rel_crc(); frame.h b4_pack_crc(), b4_unpack_crc()); the shell's own chain (kw_crc32c_more()) covers, on the
 * encoder side, the segments the codec declined or failed (kw_enc_crc() returned 0) and, on the decoder side, the
 * stored segments. [CLAUDE 2026-12-28 (lane M1): wording made exact (lanes/R10-verify-review.md, nit N1). A segment the
 * codec coded but the shell then stores (z >= len) gets its CRC from the codec's pass when it is compressed, and from
 * the shell's chain when it is decompressed. Was: "stored, declined or failed segments are covered by the shell's own
 * chain (kw_crc32c_more())".] The container bytes are identical (the same CRC value), and the decoder still
 * checks both CRCs, the frame's and the container's; only the pass is shared. kw_crc32c() stays (the value's
 * definition and the tests' oracle). Why: the shell's chain cost 0.375 cycles per byte in each direction
 * (probes-sc/sc0.c; plan/ROUND10.md lane SC). Unlike phase4j, the codec 18 control (c18.c, kwrap.h) still makes its
 * own pass: whether the saving counts against codec 18 is the owner's decision 11.
 * Adapter contract: kwrap.h's, plus
 *     static int kw_dec_rel(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads,
 *                           void (*release)(void *), void *ctx);
 *                                            kw_dec() that calls release(ctx) at most once, when it no longer reads y;
 *                                            release may be NULL (then exactly kw_dec(): the shell passes NULL when it
 *                                            has nothing to free, a file or payload below 1 MiB)
 *     static size_t kw_enc_crc(..., int threads, uint32_t *crc);       CLAUDE 2026-12-27 (lane SC): kw_enc() and
 *     static int kw_dec_rel_crc(..., void *ctx, uint32_t *crc);        kw_dec_rel() that also extend the shell's
 *                                            running CRC-32C *crc over the segment on success (see their prototypes)
 *
 * kwrap.h: one command-line shell for every native research codec body.
 *
 * WHAT IT WRAPS: nothing by itself. Each adapter file beside it (hbody.c, p4b1.c, m4c1.c, p4x1.c, tc.c, n59.c,
 * n4.c, pm.c, c18.c) defines the small contract below and then includes this header, which supplies main(), file
 * I/O, a tiny container, a stored fallback and a CRC-32C of the original bytes.
 * WHO WROTE IT: Claude, on 2026-12-17, for the native codec performance programme (bench/wrappers/). It is new
 * code. It contains no Codex code and no code from any compression library.
 *
 * Why it exists: Codex's bodies are library functions that live inside test harnesses. Most take the original
 * length from the caller, decline (return 0) on inputs they cannot shrink, refuse inputs above a size limit and
 * carry no integrity check. A benchmark needs `ENC infile outfile` and `DEC infile outfile` on arbitrary files.
 *
 * Usage of every binary built from it:
 *     NAME c INFILE OUTFILE      compress
 *     NAME d INFILE OUTFILE      decompress
 * Environment: KW_THREADS=N (default 1; passed to bodies that take a thread count, ignored by the others),
 *              KW_VERBOSE=1 (one accounting line on stderr), plus adapter-specific variables named in each adapter.
 * Exit status: 0 success, 1 usage, 2 file or memory error, 3 codec refusal on decode or failed integrity check.
 *
 * Container ("KWB1", all integers little-endian):
 *     0   4  magic "KWB1"
 *     4   8  original length in bytes
 *     12  4  segment size S (original bytes per segment; the last segment may be shorter)
 *     16  .. for each segment: u32 word = payload length | (1<<31 when the payload is the body's own stream,
 *                              0 when it is the segment stored verbatim), then the payload
 *     end 4  CRC-32C of the original bytes
 * Overhead: 20 bytes + 4 per segment (24 bytes for any file of at most S bytes). The accounting line reports the
 * body's own bytes ("payload") separately, so a comparison can use either figure.
 *
 * Fairness notes for whoever measures with these binaries:
 *  - The whole input and the whole output are held in memory, like the one-shot path of the kolmo CLI. "peak
 *    memory footprint" therefore includes n input bytes, the output buffer pages actually touched and the body's
 *    own heap.
 *  - The CRC uses the CPU's CRC-32C instruction where the compiler exposes it (ARMv8 CRC, SSE4.2), so it adds about
 *    one instruction per 8 input bytes. The fallback is a byte table (about 6 instructions per byte): say so if a
 *    build used it (KW_VERBOSE prints "crc=hw" or "crc=table").
 *  - Segments are independent: a file larger than S loses cross-segment redundancy. S is each body's own maximum,
 *    never smaller, so the wrapper adds no splitting that the body would not need anyway.
 *
 * Adapter contract (define all of these, then #include "kwrap.h"):
 *     #define KW_NAME    "hb1"              name printed in messages
 *     #define KW_SEG_MAX ((size_t)1 << 27)   largest original length one body call accepts
 *     static size_t kw_cap(size_t n);        output capacity to offer for an n-byte segment (at least n)
 *     static size_t kw_enc(const uint8_t *x, size_t n, uint8_t *y, size_t cap, int threads);
 *                                            bytes written, or 0 when the body declines or fails
 *     static int    kw_dec(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads);
 *                                            0 on success
 * A body result that is not smaller than the segment is discarded and the segment is stored.
 */
#ifndef KWRAP_P4J_H /* CLAUDE 2026-12-24 (lane U): was KWRAP_H */
#define KWRAP_P4J_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* CLAUDE 2026-12-27 (lane SC): kw_crc32c() (three branches, unchanged) is no longer called by the shell itself (see
 * kw_crc32c_more() and the head of this file); it stays as the value's definition and the tests' oracle, so it is
 * declared unused here to keep the build free of warnings. */
static uint32_t kw_crc32c(const uint8_t *p, size_t n) __attribute__((unused));
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#define KW_CRC_KIND "hw"
static uint32_t kw_crc32c(const uint8_t *p, size_t n) {
    uint32_t c = 0xffffffffu;
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); c = __crc32cd(c, v); }
    for (; n; p++, n--) c = __crc32cb(c, *p);
    return ~c;
}
/* CLAUDE 2026-12-27 (lane SC): kw_crc32c_more(crc, p, n): the CRC-32C of the bytes that gave crc followed by p[0..n)
 * (crc = 0 to start: kw_crc32c_more(0, p, n) == kw_crc32c(p, n)); the same chain as kw_crc32c(). In each of the three
 * branches. The shell uses it for the segments whose CRC the codec did not give (stored, declined, failed). [CLAUDE
 * 2026-12-28 (lane M1), nit N1: that is, declined or failed when compressing, stored when decompressing.] */
static uint32_t kw_crc32c_more(uint32_t crc, const uint8_t *p, size_t n) {
    uint32_t c = ~crc;
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); c = __crc32cd(c, v); }
    for (; n; p++, n--) c = __crc32cb(c, *p);
    return ~c;
}
#elif defined(__x86_64__) && defined(__SSE4_2__)
#include <nmmintrin.h>
#define KW_CRC_KIND "hw"
static uint32_t kw_crc32c(const uint8_t *p, size_t n) {
    uint64_t c = 0xffffffffu;
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); c = _mm_crc32_u64(c, v); }
    for (; n; p++, n--) c = _mm_crc32_u8((uint32_t)c, *p);
    return ~(uint32_t)c;
}
static uint32_t kw_crc32c_more(uint32_t crc, const uint8_t *p, size_t n) { /* CLAUDE 2026-12-27 (lane SC), as above */
    uint64_t c = ~crc;
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); c = _mm_crc32_u64(c, v); }
    for (; n; p++, n--) c = _mm_crc32_u8((uint32_t)c, *p);
    return ~(uint32_t)c;
}
#else
#define KW_CRC_KIND "table"
static uint32_t kw_crc32c(const uint8_t *p, size_t n) {
    static uint32_t t[256];
    if (!t[1]) for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0x82f63b78u & (0u - (c & 1)));   /* Castagnoli, reflected */
        t[i] = c;
    }
    uint32_t c = 0xffffffffu;
    for (; n; p++, n--) c = t[(c ^ *p) & 255] ^ (c >> 8);
    return ~c;
}
static uint32_t kw_crc32c_more(uint32_t crc, const uint8_t *p, size_t n) { /* CLAUDE 2026-12-27 (lane SC), as above */
    if (!crc) return kw_crc32c(p, n);
    static uint32_t t[256];
    if (!t[1]) for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0x82f63b78u & (0u - (c & 1)));   /* Castagnoli, reflected */
        t[i] = c;
    }
    uint32_t c = ~crc;
    for (; n; p++, n--) c = t[(c ^ *p) & 255] ^ (c >> 8);
    return ~c;
}
#endif

static void kw_put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t kw_get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int kw_env_int(const char *name, int dflt) {
    const char *v = getenv(name);
    return v && *v ? atoi(v) : dflt;
}

/* Whole file into memory. Returns NULL on error; an empty file gives a valid 1-byte allocation and *n = 0. */
static uint8_t *kw_slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseeko(f, 0, SEEK_END)) { fclose(f); return NULL; }
    off_t len = ftello(f);
    if (len < 0 || fseeko(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    uint8_t *p = malloc((size_t)len + 1);
    if (!p || fread(p, 1, (size_t)len, f) != (size_t)len) { free(p); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)len;
    return p;
}

static int kw_fail(int status, const char *what, const char *path) {
    fprintf(stderr, "%s: %s%s%s\n", KW_NAME, what, path ? ": " : "", path ? path : "");
    return status;
}

static size_t kw_cap(size_t n);
static size_t kw_enc(const uint8_t *x, size_t n, uint8_t *y, size_t cap, int threads);
static int kw_dec(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads);
/* CLAUDE 2026-12-24 (lane U): the decoder with the release callback (see the head of this file) */
static int kw_dec_rel(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads, void (*release)(void *),
                      void *ctx);
/* CLAUDE 2026-12-27 (lane SC): the two adapters the shell now calls (cli.c), kw_enc() and kw_dec_rel() plus the CRC:
 * *crc is the CRC-32C of the original bytes before this segment (0 for the first); when kw_enc_crc() returns a
 * nonzero length (whether or not the shell keeps the payload) and when kw_dec_rel_crc() returns 0, *crc has become the
 * CRC-32C of those bytes followed by this segment's original bytes, computed by the codec in the pass it makes for its
 * own frame CRC (frame.h b4_pack_crc() / b4_unpack_crc()); otherwise *crc is unchanged and the shell computes it. */
static size_t kw_enc_crc(const uint8_t *x, size_t n, uint8_t *y, size_t cap, int threads, uint32_t *crc);
static int kw_dec_rel_crc(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads, void (*release)(void *),
                          void *ctx, uint32_t *crc);

/* CLAUDE 2026-12-24 (lane U): the whole compressed file in an anonymous mapping of *len bytes (whole pages), filled
 * with read(); NULL on error. *n = the file's length. Was kw_slurp() (malloc) for the decoder. A file below
 * KW_MAP_MIN (1 MiB) is still read by kw_slurp() (*len = 0, no release): a fresh mapping costs whole new pages where
 * malloc reuses its small regions, which made small-file decoder peaks 1 to 3 pages higher than kwrap.h's (lanes/U.md),
 * and releasing less than 1 MiB is not worth it. */
#define KW_MAP_MIN ((size_t)1 << 20)
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
static size_t kw_page(void) { long p = sysconf(_SC_PAGESIZE); return p > 0 ? (size_t)p : 4096; }
static uint8_t *kw_load(const char *path, size_t *n, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseeko(f, 0, SEEK_END)) { fclose(f); return NULL; }
    off_t sz = ftello(f);
    if (sz < 0 || fseeko(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    if ((uint64_t)sz < KW_MAP_MIN) { fclose(f); *len = 0; return kw_slurp(path, n); }
    size_t pg = kw_page();
    *len = ((size_t)sz + 1 + pg - 1) / pg * pg;
    void *p = mmap(NULL, *len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) { fclose(f); return NULL; }
    if (fread(p, 1, (size_t)sz, f) != (size_t)sz) { munmap(p, *len); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)sz;
    return p;
}
/* CLAUDE 2026-12-24 (lane U): the release. The mapping is consumed from its start: *map is the first byte the shell
 * still has mapped (page aligned; [*map, end of mapping) is wholly mapped, everything before it is unmapped). When the
 * decoder of the segment whose payload ends at hi says it no longer reads it, every whole page before hi is unmapped:
 * that payload, and the container header and earlier segments, which the loop has already read. The page holding hi
 * stays (it may hold the next segment's word or the CRC). Only this cursor is ever unmapped again (kw_decompress()'s
 * free_y), never a page released here: the system may reuse a released range for a later allocation (the next
 * segment's heap, a malloc region, the output file's buffer), which a second munmap would destroy. */
typedef struct { uint8_t **map, *hi; } KwRel;
static void kw_release(void *ctx) {
    KwRel *r = ctx;
    if (!r->map) return; /* CLAUDE 2026-12-24 (lane U): a small file read by kw_slurp(): nothing to release */
    size_t pg = kw_page();
    uint8_t *b = (uint8_t *)((uintptr_t)r->hi / pg * pg);
    if (b > *r->map) { munmap(*r->map, (size_t)(b - *r->map)); *r->map = b; }
}

static int kw_compress(const char *in, const char *out, int threads, int verbose) {
    size_t n;
    uint8_t *x = kw_slurp(in, &n);
    if (!x) return kw_fail(2, "cannot read", in);
    FILE *f = fopen(out, "wb");
    if (!f) { free(x); return kw_fail(2, "cannot write", out); }
    const size_t seg = KW_SEG_MAX;
    uint8_t head[16];
    memcpy(head, "KWB1", 4);
    for (int i = 0; i < 8; i++) head[4 + i] = (uint8_t)((uint64_t)n >> (8 * i));
    kw_put32(head + 12, (uint32_t)seg);
    int bad = fwrite(head, 1, 16, f) != 16;
    size_t first = n < seg ? n : seg, cap = kw_cap(first);
    uint8_t *y = malloc(cap ? cap : 1);
    if (!y) { free(x); fclose(f); return kw_fail(2, "out of memory", NULL); }
    size_t coded = 0, stored = 0, payload = 0, total = 16;
    uint32_t crc = 0; /* CLAUDE 2026-12-27 (lane SC): the CRC-32C of x[0..at), segment by segment (see below) */
    for (size_t at = 0; at < n && !bad; at += seg) {
        size_t len = n - at < seg ? n - at : seg;
        /* CLAUDE 2026-12-27 (lane SC): kw_enc_crc() also extends crc over this segment from the codec's own frame CRC
         * pass; when it returns 0 (declined or failed) crc is unchanged and the shell's chain covers the segment.
         * Was: size_t z = kw_enc(x + at, len, y, ..., threads); and one kw_crc32c(x, n) over the whole input after
         * the loop. */
        uint32_t c = crc;
        size_t z = kw_enc_crc(x + at, len, y, kw_cap(len) <= cap ? kw_cap(len) : cap, threads, &c);
        crc = z ? c : kw_crc32c_more(crc, x + at, len);
        uint8_t word[4];
        if (z && z < len) {                                  /* the body's own stream */
            kw_put32(word, (uint32_t)z | 0x80000000u);
            bad |= fwrite(word, 1, 4, f) != 4 || fwrite(y, 1, z, f) != z;
            coded++; payload += z; total += 4 + z;
        } else {                                             /* declined, failed or not smaller: stored verbatim */
            kw_put32(word, (uint32_t)len);
            bad |= fwrite(word, 1, 4, f) != 4 || fwrite(x + at, 1, len, f) != len;
            stored++; payload += len; total += 4 + len;
        }
    }
    uint8_t tail[4];
    /* CLAUDE 2026-12-27 (lane SC): crc from the loop (= kw_crc32c(x, n): for an empty input both are 0; after a write
     * error the file is refused anyway). Was: kw_put32(tail, kw_crc32c(x, n)); */
    kw_put32(tail, crc);
    bad |= fwrite(tail, 1, 4, f) != 4;
    bad |= fclose(f) != 0;
    total += 4;
    if (verbose)
        fprintf(stderr, "%s c raw=%zu segments=%zu coded=%zu stored=%zu payload=%zu file=%zu threads=%d crc=%s\n",
                KW_NAME, n, coded + stored, coded, stored, payload, total, threads, KW_CRC_KIND);
    free(x); free(y);
    return bad ? kw_fail(2, "write error", out) : 0;
}

/* CLAUDE 2026-12-24 (lane U): y is kw_load()'s mapping (was kw_slurp()'s malloc; still that below KW_MAP_MIN, ylen 0);
 * every free(y) below is free_y(): the munmap of what is still mapped from the cursor ymap on, or free(); each coded
 * segment is decoded by kw_dec_rel() with kw_release() over its payload (was kw_dec()) */
static int kw_decompress(const char *in, const char *out, int threads, int verbose) {
    size_t z, ylen = 0;
    uint8_t *y = kw_load(in, &z, &ylen), *ymap = y; /* CLAUDE 2026-12-24 (lane U): ymap, kw_release()'s cursor */
#define free_y(p) (ylen ? (void)munmap(ymap, (size_t)(y + ylen - ymap)) : free(p))
    if (!y) return kw_fail(2, "cannot read", in);
    if (z < 20 || memcmp(y, "KWB1", 4)) { free_y(y); return kw_fail(3, "not a KWB1 file", in); }
    uint64_t n64 = 0;
    for (int i = 0; i < 8; i++) n64 |= (uint64_t)y[4 + i] << (8 * i);
    size_t seg = kw_get32(y + 12), n = (size_t)n64;
    /* every segment costs at least 4 bytes, so a forged length cannot ask for more than this */
    if (!seg || seg > KW_SEG_MAX || n64 != (uint64_t)n || n > SIZE_MAX - seg || (n + seg - 1) / seg > (z - 20) / 4) {
        free_y(y);
        return kw_fail(3, "bad header", in);
    }
    uint8_t *x = malloc(n ? n : 1);
    if (!x) { free_y(y); return kw_fail(2, "out of memory", NULL); }
    size_t pos = 16, end = z - 4, segments = 0;
    int bad = 0;
    uint32_t crc = 0; /* CLAUDE 2026-12-27 (lane SC): the CRC-32C of x[0..at), segment by segment */
    for (size_t at = 0; at < n && !bad; at += seg, segments++) {
        size_t len = n - at < seg ? n - at : seg;
        if (end - pos < 4) { bad = 1; break; }
        uint32_t word = kw_get32(y + pos);
        size_t pz = word & 0x7fffffffu;
        pos += 4;
        if (pz > end - pos) { bad = 1; break; }
        KwRel rel = { ylen ? &ymap : NULL, y + pos + pz }; /* CLAUDE 2026-12-24 (lane U): this segment's payload ends at hi */
        /* CLAUDE 2026-12-24 (lane U): a release callback only when it frees something, the file mapped and this payload
         * of 1 MiB or more; otherwise none, and the codec decodes exactly as kw_dec() (b4_unpack_ex() with release NULL
         * is b4_unpack_limited()): its two-pass schedule cost up to 4 pages more at 4 threads on such files (lanes/U.md) */
        void (*rf)(void *) = ylen && pz >= KW_MAP_MIN ? kw_release : NULL;
        /* CLAUDE 2026-12-27 (lane SC): kw_dec_rel_crc() extends crc over the decoded segment from the pass that checks
         * the frame's own CRC; a stored segment is covered by the shell's chain. Was: kw_dec_rel(..., rf, &rel), and
         * one kw_crc32c(x, n) over the whole output after the loop. */
        if (word >> 31) bad = pz >= len || kw_dec_rel_crc(y + pos, pz, x + at, len, threads, rf, &rel, &crc) != 0;
        else if (pz != len) bad = 1;
        else { memcpy(x + at, y + pos, len); crc = kw_crc32c_more(crc, x + at, len); }
        pos += pz;
    }
    /* CLAUDE 2026-12-27 (lane SC): crc (= kw_crc32c(x, n) when every segment decoded). Was: ... != kw_crc32c(x, n) */
    if (!bad && (pos != end || kw_get32(y + end) != crc)) bad = 1;
    if (bad) { free(x); free_y(y); return kw_fail(3, "corrupt input or decoder refusal", in); }
    FILE *f = fopen(out, "wb");
    if (!f) { free(x); free_y(y); return kw_fail(2, "cannot write", out); }
    int werr = fwrite(x, 1, n, f) != n;
    werr |= fclose(f) != 0;
    if (verbose)
        fprintf(stderr, "%s d raw=%zu segments=%zu file=%zu threads=%d crc=%s\n", KW_NAME, n, segments, z, threads, KW_CRC_KIND);
    free(x); free_y(y);
    return werr ? kw_fail(2, "write error", out) : 0;
#undef free_y
}

int main(int argc, char **argv) {
    if (argc != 4 || (strcmp(argv[1], "c") && strcmp(argv[1], "d"))) {
        fprintf(stderr, "usage: %s c|d INFILE OUTFILE   (KW_THREADS=N, KW_VERBOSE=1)\n", KW_NAME);
        return 1;
    }
    int threads = kw_env_int("KW_THREADS", 1), verbose = kw_env_int("KW_VERBOSE", 0);
    if (threads < 1) threads = 1;
    if (threads > 16) threads = 16;
    return argv[1][0] == 'c' ? kw_compress(argv[2], argv[3], threads, verbose)
                             : kw_decompress(argv[2], argv[3], threads, verbose);
}
#endif

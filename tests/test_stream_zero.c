/* Zero-length blocks: the stream decoder accepts and refuses exactly the frames the one-shot decoders do, and writes the
 * same bytes (phase 4 review, lane A, finding A1).
 *
 * A block whose index entry says raw 0 is still a block: kolmo_decompress decodes it, so its payload, codec and
 * checksum must give no bytes (FORMAT.md sections 5 to 7). The stream decoder decodes a frame in windows of whole
 * blocks and used to read each window as a byte range, whose reader skips a zero-length block at either end. A frame
 * whose block k is forged to raw 0 (orig lowered to match, the header CRC recomputed: every check of section 5 still
 * passes) then decoded there without block k's bytes whenever block k fell on a window's edge, while kolmo_decompress
 * refused it. At max_memory equal to the declared figure the windows can be one block each, and then every such block
 * falls on an edge.
 *
 * The frames are made here from frames the encoder writes:
 *   forged k    block k's raw set to 0, orig lowered by its old raw, CRC fixed (the payload still codes raw bytes);
 *   garbage k   a zero-length KLZH2 entry inserted before block k, its payload plan bytes and noise;
 *   empty k     a zero-length stored block inserted before block k: valid (comp 4, the checksum of no bytes);
 * and frames of zero-length blocks only (0.0.2's empty input, a garbage block alone or beside it).
 * Each is decoded by kolmo_decompress_limited, by kolmo_stream_decompress_limited at 1 and 4 threads as a CZN1 member
 * and inside a CZNS stream, and by kolmo_decompress_file, with max_memory (and the process limit) unlimited, at the
 * declared figure, and a few blocks above it. Unlimited, one window holds the whole frame: k = 0 and the last block
 * are its edges, the others inside it. At the declared figure the level-1 frame and the large-block level-2 frame
 * decode one block per window. Two and three blocks above it, the level-1 frame's windows hold that many blocks, so
 * some k fall on a window's last block and others inside one. Every path must give the same result: the same error,
 * or the header's original size and the same bytes. Forged and garbage frames are refused, empty ones decode to the
 * original. Includes the library for the block checksum and the codec ids. */
#include "../src/kolmo.c"
#include <stdio.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)

static uint8_t *text(size_t n, uint64_t s) {
    static const char *w[] = {"the ", "window ", "holds ", "whole ", "blocks ", "and ", "every ", "one ", "decodes ", "here\n"};
    uint8_t *p = malloc(n); size_t i = 0; CHECK(p);
    while (i < n) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; const char *q = w[s % 10]; while (*q && i < n) p[i++] = (uint8_t)*q++; }
    return p;
}
static void fix_crc(uint8_t *f) {
    uint32_t nb = get32(f + 20), c = kolmo_crc32c(0, f, 28); put32(f + 28, kolmo_crc32c(c, f + HDR, (size_t)nb * IDX));
}
static uint64_t payload_at(const uint8_t *f, uint32_t k) {
    uint64_t at = HDR + (uint64_t)get32(f + 20) * IDX;
    for (uint32_t i = 0; i < k; i++) at += get32(f + HDR + (size_t)i * IDX + 4);
    return at;
}
/* block k's raw forged to 0 and orig lowered to match */
static uint8_t *forge(const uint8_t *f, size_t fn, uint32_t k) {
    uint8_t *g = malloc(fn); CHECK(g); memcpy(g, f, fn);
    uint8_t *e = g + HDR + (size_t)k * IDX;
    put64(g + 12, get64(g + 12) - get32(e)); put32(e, 0); fix_crc(g);
    return g;
}
/* a zero-length entry inserted before block k: a valid stored block, or KLZH2 with a payload of plan bytes and noise */
static uint8_t *insert(const uint8_t *f, size_t fn, uint32_t k, int valid, size_t *gn) {
    const uint32_t nb = get32(f + 20); const uint64_t po = payload_at(f, k);
    const size_t pl = valid ? 4 : 13;
    uint8_t *g = calloc(fn + IDX + pl, 1); CHECK(g);
    size_t at = HDR + (size_t)k * IDX;
    memcpy(g, f, at);
    uint8_t *e = g + at; put32(e + 4, (uint32_t)pl);
    if (valid) put32(e + 8, blk_sum((const uint8_t *)"", 0));   /* of no bytes, or (flag bit 0) of no payload after plan 0 */
    else { put32(e + 8, 0x5a5a1234u); e[12] = C_KLZH2; }
    at += IDX;
    memcpy(g + at, f + HDR + (size_t)k * IDX, (size_t)(po - HDR - (uint64_t)k * IDX)); at += (size_t)(po - HDR - (uint64_t)k * IDX);
    if (!valid) for (size_t q = 4; q < pl; q++) g[at + q] = (uint8_t)(0x9d * q + 7);
    at += pl;
    memcpy(g + at, f + po, fn - (size_t)po); at += fn - (size_t)po;
    put32(g + 20, nb + 1); fix_crc(g);
    *gn = at; return g;
}

/* a descriptor holding b[0, n), at offset 0 */
static int fd_with(const uint8_t *b, size_t n) {
    FILE *t = tmpfile(); CHECK(t);
    int fd = dup(fileno(t)); fclose(t); CHECK(fd >= 0);
    CHECK(!n || write(fd, b, n) == (ssize_t)n); CHECK(lseek(fd, 0, SEEK_SET) == 0);
    return fd;
}
static uint8_t *fd_bytes(int fd, size_t *n) {
    off_t e = lseek(fd, 0, SEEK_END); CHECK(e >= 0);
    uint8_t *b = malloc(e ? (size_t)e : 1); CHECK(b && lseek(fd, 0, SEEK_SET) == 0);
    CHECK(read(fd, b, (size_t)e) == (ssize_t)e); *n = (size_t)e; return b;
}

enum { P_BUF, P_S1T1, P_S1T4, P_S2T1, P_S2T4, P_FILE, NPATH };
static const char *const pname[NPATH] = {"buffer", "stream T1", "stream T4", "CZNS stream T1", "CZNS stream T4", "file to file"};
typedef struct { int64_t r; uint8_t *out; size_t on; } res_t;

static void decode_paths(const uint8_t *f, size_t fn, uint64_t cap, res_t *R) {
    kolmo_decode_limits L; memset(&L, 0, sizeof L); L.max_memory = cap;
    int64_t claim = kolmo_original_size(f, fn); CHECK(claim >= 0);
    /* the one-shot decoder, into a buffer of the claimed size */
    R[P_BUF].out = malloc(claim ? (size_t)claim : 1); CHECK(R[P_BUF].out);
    R[P_BUF].r = kolmo_decompress_limited(f, fn, R[P_BUF].out, (size_t)claim, 4, &L);
    R[P_BUF].on = R[P_BUF].r > 0 ? (size_t)R[P_BUF].r : 0;
    /* the stream decoder: the frame as a CZN1 member, then inside a CZNS stream */
    size_t sn = 12 + 8 + fn + 8; uint8_t *s = malloc(sn); CHECK(s);
    memcpy(s, "CZNS\1\0\0\0\0\0\0\1", 12); put64(s + 12, fn); memcpy(s + 20, f, fn); put64(s + 20 + fn, 0);
    for (int p = P_S1T1; p <= P_S2T4; p++) {
        int in = p <= P_S1T4 ? fd_with(f, fn) : fd_with(s, sn), out = fd_with(NULL, 0);
        R[p].r = kolmo_stream_decompress_limited(in, out, p == P_S1T1 || p == P_S2T1 ? 1 : 4, &L);
        R[p].out = fd_bytes(out, &R[p].on); close(in); close(out);
    }
    free(s);
    /* the file-to-file decoder, under the process limit */
    { int in = fd_with(f, fn), out = fd_with(NULL, 0);
      kolmo_set_memlimit(cap);
      R[P_FILE].r = kolmo_decompress_file(in, out, fn, 4, NULL, 0);
      kolmo_set_memlimit(0);
      R[P_FILE].out = fd_bytes(out, &R[P_FILE].on); close(in); close(out); }
}

static long cells, refused, decoded, failed;
/* every path gives the buffer decoder's result; ok: the frame must decode to want[0, wn), else it must be refused */
static void agree(const char *what, uint32_t k, uint64_t cap, const uint8_t *f, size_t fn, int ok, const uint8_t *want, size_t wn) {
    res_t R[NPATH]; decode_paths(f, fn, cap, R);
    int64_t orig = kolmo_original_size(f, fn);
    for (int p = 0; p < NPATH; p++) {
        int bad = R[p].r != R[P_BUF].r;
        if (ok) bad |= R[p].r != (int64_t)wn || R[p].r != orig || R[p].on != wn || memcmp(R[p].out, want, wn);
        else bad |= R[p].r >= 0;
        if (bad) {
            fprintf(stderr, "FAIL %s k=%u max_memory=%llu: %s returned %lld (%zu bytes), buffer %lld, expected %s\n", what,
                    k, (unsigned long long)cap, pname[p], (long long)R[p].r, R[p].on, (long long)R[P_BUF].r,
                    ok ? "the original" : "a refusal");
            failed++; break;
        }
    }
    for (int p = 0; p < NPATH; p++) free(R[p].out);
    cells++; if (ok) decoded++; else refused++;
}

/* n bytes of text at a level, in blocks of `block` bytes; every forged, garbage and empty frame under each cap */
static void sweep(int level, size_t n, uint32_t block, int extra_caps) {
    uint8_t *in = text(n, 0x5eed + (uint64_t)level * 7 + block);
    kolmo_params p; memset(&p, 0, sizeof p); CHECK(!kolmo_params_for_level(level, &p));
    p.threads = 1; p.block = block; p.transforms = 0;
    size_t cap = kolmo_bound(n, &p); uint8_t *f = malloc(cap); CHECK(f);
    int64_t zn = kolmo_compress(in, n, f, cap, &p); CHECK(zn > HDR);
    const size_t fn = (size_t)zn; const uint32_t nb = get32(f + 20);
    const uint64_t memd = (uint64_t)kolmo_decode_memory(f, fn), B = block;
    CHECK(nb >= 3 && memd > 0);
    for (uint32_t i = 0; i < nb; i++) CHECK(f[HDR + (size_t)i * IDX + 12] != C_STORE);   /* raw 0 must not be caught by comp */
    const uint64_t caps[4] = {KOLMO_MEM_MAX, memd, memd + 2 * B, memd + 3 * B}; const int ncap = extra_caps ? 4 : 2;
    long before = cells;
    for (int c = 0; c < ncap; c++) {
        for (uint32_t k = 0; k < nb; k++) {                    /* forged: block k says raw 0 */
            uint8_t *g = forge(f, fn, k); agree("forged", k, caps[c], g, fn, 0, NULL, 0); free(g);
        }
        for (uint32_t k = 0; k <= nb; k++) {                   /* garbage and valid zero-length blocks before block k */
            size_t gn; uint8_t *g = insert(f, fn, k, 0, &gn); agree("garbage", k, caps[c], g, gn, 0, NULL, 0); free(g);
            g = insert(f, fn, k, 1, &gn); agree("empty", k, caps[c], g, gn, 1, in, n); free(g);
        }
        agree("unchanged", 0, caps[c], f, fn, 1, in, n);
    }
    printf("level %d, %u blocks of %u bytes, declared %llu: %ld cells\n", level, nb, block, (unsigned long long)memd, cells - before);
    free(f); free(in);
}

/* frames of zero-length blocks only (original size 0). 0.0.2 wrote an empty input as one stored block of raw 0
 * (tests/v12/r0.0.2/empty.*), which every path decodes to nothing; a garbage one beside it or alone is refused */
static void lone(void) {
    kolmo_params p; memset(&p, 0, sizeof p); CHECK(!kolmo_params_for_level(2, &p));
    uint8_t e[HDR + 64]; int64_t en = kolmo_compress((const uint8_t *)"", 0, e, sizeof e, &p);
    CHECK(en == HDR && get32(e + 20) == 0);                     /* this encoder writes the header alone */
    const uint64_t caps[2] = {KOLMO_MEM_MAX, 0};
    long before = cells;
    for (int c = 0; c < 2; c++) {
        size_t vn, gn, xn; uint8_t *v = insert(e, HDR, 0, 1, &vn), *g = insert(e, HDR, 0, 0, &gn);
        agree("lone empty", 0, caps[c], v, vn, 1, (const uint8_t *)"", 0);
        agree("lone garbage", 0, caps[c], g, gn, 0, NULL, 0);
        for (uint32_t k = 0; k <= 1; k++) {
            uint8_t *x = insert(v, vn, k, 0, &xn); agree("garbage beside empty", k, caps[c], x, xn, 0, NULL, 0); free(x);
            x = insert(v, vn, k, 1, &xn); agree("two empty", k, caps[c], x, xn, 1, (const uint8_t *)"", 0); free(x);
        }
        free(v); free(g);
    }
    printf("zero-length blocks only: %ld cells\n", cells - before);
}

int main(void) {
    lone();
    sweep(1, 12 * 65536, 65536, 1);                 /* KLZ, block checksums over the payload: windows of 1, 2, 3 and all blocks */
    sweep(2, 12 * 65536 - 1000, 65536, 0);          /* KLZH2, block checksums after decoding: the whole frame in one window */
    sweep(2, 3 * (9u << 18), 9u << 18, 0);          /* KLZH2 blocks of 2.25 MiB: one block per window at the declared figure */
    if (failed) { fprintf(stderr, "%ld of %ld cells: the paths disagree\n", failed, cells); return 1; }
    printf("stream, buffer and file decoders agree on zero-length blocks: %ld cells (%ld refused, %ld decoded), 6 paths each\n",
           cells, refused, decoded);
    return 0;
}

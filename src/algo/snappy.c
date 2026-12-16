/* Snappy, for the columnar route (codecs/kcol.c): a bounds-checked decoder, and the reference compressor's level 1
 * (google/snappy CompressFragment, BSD-3-Clause; the format is in its format_description.txt) rewritten in C so that
 * a page a Parquet writer compressed can be re-created byte for byte. Kolmo keeps the uncompressed page only when
 * snp_compress gives back exactly the writer's bytes; otherwise the page is kept as it is.
 *
 * The reference compressor's output depends on its build: the table index comes from a multiplicative hash, or from
 * a CRC-32C instruction when snappy was compiled with one (ARMv8 CRC, SSE4.2), and releases before 1.1.9 used a
 * 14-bit table indexed by the hash's top bits and a slower skip. A variant names one combination:
 *   bits 0-1 hash: 0 multiply (1.1.9 and later, portable build), 1 CRC-32C (1.1.9 and later with the instruction),
 *            2 multiply, the top 14 bits masked to the table (14-bit table; the snappy bundled with pyarrow 20),
 *            3 multiply, as many top bits as the table has (14-bit table; earlier releases);
 *   bit 2    skip: 0 step = skip >> 5, skip += step (1.1.4 and later); 1 step = skip++ >> 5 (earlier).
 * Every variant is a pure function of the input bytes: the decoder re-creates the page on any machine.
 * File-scope names carry the prefix snp_.
 *
 * Provenance. The compressor is a C rewrite of snappy.cc's compression path, with its names (next_emit, skip,
 * candidate, ...): snp_fragment is CompressFragment, snp_literal and snp_copy are EmitLiteral and EmitCopy, snp_hash
 * the table index, and snp_compress RawCompress's loop over 64 KiB fragments with its table size. With the variants of
 * earlier releases and builds it is an altered version of snappy's code, not the original software. The decoder
 * (snp_length, snp_decompress, written from format_description.txt), the CRC-32C table and the variant switch are
 * written for Kolmo. The changes are Kolmo's contributors' (2026); Kolmo's own parts are Apache-2.0. The parts that
 * follow snappy keep its licence; its notice follows, unaltered, from snappy.cc (see also NOTICE):
 *
 *  Copyright 2005 Google Inc. All Rights Reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions are
 *  met:
 *
 *      * Redistributions of source code must retain the above copyright
 *  notice, this list of conditions and the following disclaimer.
 *      * Redistributions in binary form must reproduce the above
 *  copyright notice, this list of conditions and the following disclaimer
 *  in the documentation and/or other materials provided with the
 *  distribution.
 *      * Neither the name of Google Inc. nor the names of its
 *  contributors may be used to endorse or promote products derived from
 *  this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 *  "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 *  LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 *  A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 *  OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 *  SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 *  LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 *  DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 *  THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 *  (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 *  OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE. */
enum { SNP_NVAR = 8, SNP_BLOCK = 65536 };

static inline uint32_t snp_ld32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }   /* little-endian hosts (kolmo.h) */

/* the CRC-32C instruction on one 32-bit word (crc32cw / _mm_crc32_u32): reflected polynomial 0x82F63B78, no inversion */
static uint32_t snp_crc_tab[256];
static void snp_crc_init(void) {
    for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? (c >> 1) ^ 0x82F63B78u : c >> 1; snp_crc_tab[i] = c; }
}
static pthread_once_t snp_once = PTHREAD_ONCE_INIT;
static inline uint32_t snp_crc32cw(uint32_t crc, uint32_t v) {
    crc ^= v;
    for (int k = 0; k < 4; k++) crc = snp_crc_tab[crc & 0xFF] ^ (crc >> 8);
    return crc;
}

/* table index of the 4 bytes w; ts is the table size (a power of two), tb its log2 */
static inline uint32_t snp_hash(uint32_t w, uint32_t ts, int tb, int v) {
    switch (v & 3) {
    case 0: return (((0x1e35a7bdu * w) >> 16) & (2 * (ts - 1))) >> 1;
    case 1: return (snp_crc32cw(w, 2 * (ts - 1)) & (2 * (ts - 1))) >> 1;
    case 2: return ((0x1e35a7bdu * w) >> 18) & (ts - 1);
    default: return (0x1e35a7bdu * w) >> (32 - tb);
    }
}

static uint8_t *snp_literal(uint8_t *op, const uint8_t *s, size_t len) {
    size_t n = len - 1;
    if (n < 60) *op++ = (uint8_t)(n << 2);
    else {
        int c = n < 256 ? 1 : n < 65536 ? 2 : n < (1u << 24) ? 3 : 4;
        *op++ = (uint8_t)((59 + c) << 2);
        for (int k = 0; k < c; k++) *op++ = (uint8_t)(n >> (8 * k));
    }
    memcpy(op, s, len);
    return op + len;
}
static uint8_t *snp_copy64(uint8_t *op, size_t off, size_t len) {   /* 4 <= len <= 64 */
    if (len < 12 && off < 2048) { *op++ = (uint8_t)(1 | (len - 4) << 2 | (off >> 8) << 5); *op++ = (uint8_t)off; }
    else { *op++ = (uint8_t)(2 | (len - 1) << 2); *op++ = (uint8_t)off; *op++ = (uint8_t)(off >> 8); }
    return op;
}
static uint8_t *snp_copy(uint8_t *op, size_t off, size_t len) {
    if (len < 12) return snp_copy64(op, off, len);
    while (len >= 68) { op = snp_copy64(op, off, 64); len -= 64; }
    if (len > 64) { op = snp_copy64(op, off, 60); len -= 60; }
    return snp_copy64(op, off, len);
}

/* one fragment of at most 64 KiB; tab holds ts zeroed entries */
static uint8_t *snp_fragment(const uint8_t *in, size_t n, uint8_t *op, uint16_t *tab, uint32_t ts, int tb, int v) {
    const uint8_t *ip = in, *const end = in + n, *const base = in;
    if (n >= 15) {
        const uint8_t *const limit = end - 15;
        for (;;) {
            const uint8_t *next_emit = ip++, *cand;
            uint32_t skip = 32;
            for (;;) {                                              /* scan for a 4-byte match */
                uint32_t w = snp_ld32(ip), h = snp_hash(w, ts, tb, v), step;
                if (v & 4) step = skip++ >> 5; else { step = skip >> 5; skip += step; }
                const uint8_t *next = ip + step;
                if (next > limit) { ip = next_emit; goto rem; }
                cand = base + tab[h]; tab[h] = (uint16_t)(ip - base);
                if (snp_ld32(cand) == w) break;
                ip = next;
            }
            op = snp_literal(op, next_emit, (size_t)(ip - next_emit));
            do {                                                    /* copies, while the next position matches too */
                const uint8_t *b = ip, *p = cand + 4, *q = ip + 4;
                while (q < end && *p == *q) { p++; q++; }
                size_t m = (size_t)(q - b);
                ip = q; op = snp_copy(op, (size_t)(b - cand), m);
                if (ip >= limit) goto rem;
                tab[snp_hash(snp_ld32(ip - 1), ts, tb, v)] = (uint16_t)(ip - base - 1);
                uint32_t h = snp_hash(snp_ld32(ip), ts, tb, v);
                cand = base + tab[h]; tab[h] = (uint16_t)(ip - base);
            } while (snp_ld32(ip) == snp_ld32(cand));
        }
    }
rem:
    if (ip < end) op = snp_literal(op, ip, (size_t)(end - ip));
    return op;
}

static size_t snp_bound(size_t n) { return 32 + n + n / 6; }

/* Compresses s[0..n) as snappy::RawCompress does in variant v; d holds snp_bound(n) bytes. Returns the length. */
static size_t snp_compress(const uint8_t *s, size_t n, uint8_t *d, int v) {
    pthread_once(&snp_once, snp_crc_init);
    static _Thread_local uint16_t tab[1 << 15];
    uint8_t *op = d; size_t x = n;
    while (x >= 128) { *op++ = (uint8_t)(x | 128); x >>= 7; }
    *op++ = (uint8_t)x;
    const int maxb = (v & 3) >= 2 ? 14 : 15;
    for (size_t pos = 0; pos < n; ) {
        size_t f = n - pos < SNP_BLOCK ? n - pos : SNP_BLOCK;
        int tb = 8; while (tb < maxb && ((size_t)1 << tb) < f) tb++;   /* the least power of two >= f, 256 .. 2^maxb */
        uint32_t ts = 1u << tb;
        memset(tab, 0, ts * sizeof *tab);
        op = snp_fragment(s + pos, f, op, tab, ts, tb, v);
        pos += f;
    }
    return (size_t)(op - d);
}

/* The uncompressed length a snappy stream declares, or -1. */
static int64_t snp_length(const uint8_t *s, size_t n, size_t *hl) {
    uint64_t v = 0;
    for (size_t i = 0; i < n && i < 5; i++) {
        v |= (uint64_t)(s[i] & 127) << (7 * i);
        if (!(s[i] & 128)) { if (v > UINT32_MAX) return -1; *hl = i + 1; return (int64_t)v; }
    }
    return -1;
}

/* Decodes a snappy stream into d (cap bytes). Returns the length, or -1 when the stream is malformed or larger. */
static int64_t snp_decompress(const uint8_t *s, size_t n, uint8_t *d, size_t cap) {
    size_t i, o = 0; int64_t L = snp_length(s, n, &i);
    if (L < 0 || (uint64_t)L > cap) return -1;
    while (i < n) {
        uint8_t t = s[i++]; size_t len, off;
        if ((t & 3) == 0) {
            len = (size_t)(t >> 2) + 1;
            if (len > 60) {
                size_t c = len - 60; if (c > n - i) return -1;
                len = 0; for (size_t k = 0; k < c; k++) len |= (size_t)s[i + k] << (8 * k);
                len++; i += c;
            }
            if (len > n - i || len > (size_t)L - o) return -1;
            memcpy(d + o, s + i, len); i += len; o += len; continue;
        }
        if ((t & 3) == 1) { if (i >= n) return -1; len = (size_t)((t >> 2) & 7) + 4; off = (size_t)(t >> 5) << 8 | s[i++]; }
        else if ((t & 3) == 2) { if (n - i < 2) return -1; len = (size_t)(t >> 2) + 1; off = (size_t)s[i] | (size_t)s[i + 1] << 8; i += 2; }
        else { if (n - i < 4) return -1; len = (size_t)(t >> 2) + 1; off = snp_ld32(s + i); i += 4; }
        if (!off || off > o || len > (size_t)L - o) return -1;
        for (size_t k = 0; k < len; k++) d[o + k] = d[o - off + k];   /* overlapping copies repeat the pattern */
        o += len;
    }
    return o == (size_t)L ? L : -1;
}

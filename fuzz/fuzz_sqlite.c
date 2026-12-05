/* libFuzzer target for the SQLite route (codec 53, transforms/sqlite.c). The first byte picks the mode:
 *   even: the rest is a layout; the inverse runs on it for the page count and size its header names (capped at
 *         4 MiB of output). Any result is allowed; no crash, no read or write out of bounds.
 *   odd:  the rest becomes a database: a valid 100-byte header with the page size taken from the selector (512 to
 *         4096) is written over its start and it is cut to whole pages. The transform must give back a layout whose
 *         inverse is the input exactly (it checks this itself; a mismatch here traps: a real bug); then the layout is
 *         damaged at positions taken from the input and inverted again (any result is allowed). With bit 4 of the
 *         selector the rest becomes a write-ahead log instead (its 32-byte header written, cut to whole frames).
 * Input that parses as b-tree pages comes from the seeds (fuzz/corpus/sqlite, written by tests/test_sqlite.py).
 * The whole library is included (one translation unit), so the static functions are reachable. */
#include "../src/kolmo.c"

#define FZ_MAXN (4u << 20)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return 0;
    uint8_t sel = data[0]; data++; size--;
    if (!(sel & 1)) {
        if (size < SQ_HDR || data[6] < 9 || data[6] > 16) return 0;
        uint64_t f = sq_le32(data + 12), n = data[5] & 2 ? 32 + f * ((1u << data[6]) + 24) : f << data[6];   /* log or database */
        if (!n || n > FZ_MAXN) return 0;
        uint8_t *o = malloc((size_t)n); if (!o) return 0;
        sq_inverse(data, size, o, (size_t)n);
        free(o); return 0;
    }
    uint32_t P = 512u << ((sel >> 1) % 4);
    if (size > FZ_MAXN) size = FZ_MAXN;
    const int wal = sel & 0x10;                                 /* a write-ahead log: 32-byte header, frames of 24 + P bytes */
    size_t n = wal ? (size >= 32 ? 32 + (size - 32) / (P + 24) * (P + 24) : 0) : size / P * P; if (n < 512) return 0;
    uint8_t *s = malloc(n); if (!s) return 0;
    memcpy(s, data, n);
    if (wal) { sq_put32(s, 0x377f0682u); sq_put32(s + 4, 3007000); sq_put32(s + 8, P); }
    else { memcpy(s, "SQLite format 3", 16); s[16] = (uint8_t)(P >> 8); s[17] = (uint8_t)P; s[20] = 0; s[21] = 64; s[22] = 32; s[23] = 32; }
    size_t tn; uint8_t *t = sq_transform(s, n, &tn);
    if (t) {
        uint8_t *o = malloc(n);
        if (o && (sq_inverse(t, tn, o, n) || memcmp(o, s, n))) __builtin_trap();
        for (size_t k = 0; o && k + 1 < size && k < 64; k += 2) {
            t[(data[k] * 131u + data[k + 1]) % tn] ^= (uint8_t)(data[k + 1] | 1);
            sq_inverse(t, (sel & 2) ? tn : (data[k] * 257u) % tn, o, n);
        }
        free(o); sq_layout_free(t, tn);
    }
    free(s); return 0;
}

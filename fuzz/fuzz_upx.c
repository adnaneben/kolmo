/* libFuzzer target for the Ultra+ (UPX) stream: codec 7 model nibble 11 (FORMAT.md §25), called directly.
 *
 * Input: sel u8 | n u16 (little-endian, the decoded length, capped at UPX_FZ_MAXN) | payload.
 *   sel & 3 == 0: payload is a UPX stream, decoded with upx_allow set (any result but a crash or overread is allowed);
 *                 with sel & 4 the header's size field is first set to n | 8 << 28 and byte 4 to 0xB0, so the mutated
 *                 flags, parameters and coded bytes reach the model instead of failing the size check.
 *   sel & 3 == 1: the same payload decoded with upx_allow clear: nibble 11 must be refused (-1), as every reader of a
 *                 version-12 frame does; a 0 there traps.
 *   sel & 3 >= 2: round trip: the payload (up to UPX_FZ_MAXN bytes) is encoded with the default parameters (sel & 8: with
 *                 a 16-cell LSTM), must decode back exactly (a mismatch traps), then the valid stream is damaged at
 *                 positions taken from the input and decoded again (no crash or overread allowed).
 * Also decodes through cm_stream_need, so the memory-declaration parser sees the same bytes.
 * The whole library is included (one translation unit), so the static functions are reachable. The engine allocates
 * about 150 MB per call; keep -rss_limit_mb at 2048 or more. */
#include "../src/kolmo.c"

#define UPX_FZ_MAXN 2048u

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 3) return 0;
    const uint8_t sel = data[0]; size_t n = (size_t)(data[1] | data[2] << 8) % (UPX_FZ_MAXN + 1);
    const uint8_t *p = data + 3; size_t pn = size - 3;
    uint8_t *out = malloc(UPX_FZ_MAXN + 64); if (!out) return 0;
    if ((sel & 3) < 2) {
        uint8_t *s = malloc(pn + 1); if (!s) { free(out); return 0; }
        memcpy(s, p, pn);
        if ((sel & 4) && pn >= 5) { uint32_t v = (uint32_t)n | 8u << 28; memcpy(s, &v, 4); s[4] = 0xB0; }
        (void)cm_stream_need(s, pn, n + TSLACK);
        upx_allow = (sel & 3) == 0;
        int r = cm_decompress(s, pn, out, n);
        if (!upx_allow && r == 0 && pn >= 5 && s[3] >> 4 == 8 && s[4] >> 4 == 11) __builtin_trap();   /* nibble 11 outside v13 */
        upx_allow = 0; free(s);
    } else {
        size_t m = pn < UPX_FZ_MAXN ? pn : UPX_FZ_MAXN;
        if (m >= 1) {
            size_t cap = m + m / 4 + 1024; uint8_t *z = malloc(cap); uint16_t par[UPX_NPAR]; upx_default_par(par);
            uint32_t fl = upx_default_flags(looks_text(p, m), m) | (sel & 8 ? 16u << 8 : 0);
            size_t zn = z ? upx_compress(p, m, z, cap, fl, par) : 0;
            if (zn) {
                upx_allow = 1;
                if (cm_decompress(z, zn, out, m) || memcmp(out, p, m)) __builtin_trap();   /* a real round-trip bug */
                for (size_t k = 0; k + 1 < 6 && k < pn; k++) z[(p[k] * 131u + k * 977u) % zn] ^= (uint8_t)(1u << (p[pn - 1 - k] & 7));
                (void)cm_decompress(z, zn, out, m);
                upx_allow = 0;
            }
            free(z);
        }
    }
    free(out);
    return 0;
}

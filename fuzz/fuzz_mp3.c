/* libFuzzer target for the MP3 recoder (codec 56, kmp3, src/codecs/mp3.c), called directly.
 * Input: sel u8 | rest.
 *   sel & 1 == 0: decode. rest = n (3 bytes, little-endian, the decoded length, capped at 1 MiB) | payload; the decoder
 *                 must return (any result) without reading or writing out of bounds.
 *   sel & 1 == 1: round trip. rest is an input file (MP3 seeds and their mutations): the -U header reads run on it;
 *                 when kmp3 codes it, the payload must decode back exactly (a mismatch traps: a real bug), then
 *                 copies of the payload damaged at positions taken from sel are decoded (any result is allowed).
 * The whole library is included (one translation unit), so the static codec is reachable. */
#include "../src/kolmo.c"

#define FZ_MAXN (1u << 20)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1) return 0;
    uint8_t sel = data[0]; data++; size--;
    if (!(sel & 1)) {
        if (size < 3) return 0;
        size_t n = (size_t)data[0] | (size_t)data[1] << 8 | (size_t)data[2] << 16;
        if (n > FZ_MAXN) n = FZ_MAXN;
        uint8_t *out = malloc(n ? n : 1);
        if (out) { kmp3_decompress(data + 3, size - 3, out, n); free(out); }
        return 0;
    }
    if (size > FZ_MAXN) size = FZ_MAXN;
    (void)kmp3_detect(data, size); (void)kmp3_gate(data, size);       /* the -U route's header reads (core/compress.c) */
    size_t cap = size + 4096; uint8_t *z = malloc(cap), *o = malloc(size + 1);
    if (!z || !o) { free(z); free(o); return 0; }
    size_t zn = kmp3_compress(data, size, z, cap);
    if (zn) {
        if (kmp3_decompress(z, zn, o, size) || memcmp(o, data, size)) __builtin_trap();
        uint32_t r = 0x9E3779B9u * (sel | 1);
        for (int k = 0; k < 8; k++) {
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            size_t at = r % zn; uint8_t keep = z[at];
            z[at] ^= (uint8_t)(1u << (r >> 29));
            kmp3_decompress(z, (k & 3) == 3 ? at + 1 : zn, o, size);
            z[at] = keep;
        }
    }
    free(z); free(o);
    return 0;
}

/* Fuzz target for kjpg (codec 52, src/codecs/kjpg.c), the JPEG recompressor. The codec is self-contained, so the
 * target includes it and links nothing else. The first byte picks the mode:
 *   0 (mod 4): decode. Bytes 1-3: the output size n (24 bits, little-endian, at most 1 MiB); the rest is a kjpg stream.
 *              Must never crash, read or write out of bounds, or run long; any result is allowed. kjpg_need is
 *              called on the same bytes.
 *   else:      encode the rest as a JPEG file. When it is coded, the decoder must give the input back exactly
 *              (anything else traps: data loss), the encoder is run again with less room than the stream needs and
 *              must give up, and (bit 4 of the first byte) with less working memory, and the stream is then damaged at places and with values taken from the input and
 *              decoded again, so the decoder sees streams that are valid up to a point.
 * Seeds: fuzz/corpus/kjpg (small JPEG files behind a mode byte 1, and their streams behind a mode-0 header;
 * regenerate with benchmark/jpeg/make_fuzz_seeds.sh). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define KJPG_VERIFY 0                  /* the target does the check itself, and must see a mismatch */
#include "../src/codecs/kjpg.c"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 4) return 0;
    if (size > (1u << 20)) size = 1u << 20;
    if (!(data[0] & 3)) {
        const size_t n = (size_t)data[1] | (size_t)data[2] << 8 | (size_t)(data[3] & 15) << 16;
        uint8_t *o = malloc(n + 1); if (!o) return 0;
        (void)kjpg_need(data + 4, size - 4, n);
        kjpg_decompress(data + 4, size - 4, o, n);
        free(o); return 0;
    }
    const uint8_t *in = data + 1; const size_t n = size - 1, cap = n + n / 8 + 1024;
    (void)kjpg_has_restart(in, n);                              /* the block coder's gate: reads headers only */
    (void)kjpg_q_ones(in, n);                                   /* its second gate (quantisation tables all ones) */
    (void)kjpg_frame_need(in, n);                               /* and its figure under a memory limit: the same */
    uint8_t *e = malloc(cap), *o = malloc(n + 1);
    if (e && o) {
        const size_t z = kjpg_compress(in, n, e, cap, KJPG_ENC_NEED(n));
        if (data[0] & 16) {                                     /* with less working memory (room for 0 to 65535 blocks): not coded, or coded and the input comes back */
            uint8_t *e3 = malloc(cap); const uint64_t mem = 3 * (uint64_t)n + KJ_NEED_FIXED + 132 * (uint64_t)(n < 2 ? 0 : (in[n - 1] | in[n - 2] << 8));
            if (e3) { const size_t z3 = kjpg_compress(in, n, e3, cap, mem); if (z3 && (!kjpg_need(e3, z3, n) || kjpg_decompress(e3, z3, o, n) || memcmp(o, in, n))) __builtin_trap(); }
            free(e3);
        }
        if (z) {
            if (!kjpg_need(e, z, n) || kjpg_decompress(e, z, o, n) || memcmp(o, in, n)) __builtin_trap();   /* not the input back */
            {   /* less room than the stream needs (the block coder gives the room of its bar): given up, never overrun */
                const size_t c2 = (z * (size_t)data[0]) >> 8; uint8_t *e2 = malloc(c2 + 1);
                if (e2 && kjpg_compress(in, n, e2, c2, KJPG_ENC_NEED(n))) __builtin_trap();
                free(e2);
            }
            for (size_t k = 0; k + 2 < n && k < 48; k += 3) {
                const size_t at = ((size_t)in[k] << 8 | in[k + 1]) * 2654435761u % z; const uint8_t keep = e[at];
                e[at] ^= (uint8_t)(in[k + 2] | 1);
                kjpg_decompress(e, (data[0] & 4) ? z : (z * (in[k + 2] + 1)) >> 8, o, n);
                if (data[0] & 8) e[at] = keep;                  /* one damaged byte at a time, or accumulating */
            }
        }
    }
    free(e); free(o); return 0;
}

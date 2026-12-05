/* libFuzzer target for the weights route (plan/meta.c, transforms/graph.c): the header readers of tensor files and
 * the level-1 graph shapes, called directly.
 *
 * Input: sel u8 | payload.
 *   sel % 4 == 0: the payload as a whole file: meta_segments_x at every tensor setting (0 none; 1 levels 1-2: PyTorch zip with its
 *                 pickle, ONNX, TFLite, safetensors, GGUF; 2 levels 4-7; 3 ultra; 4 levels 8-9; 5 level 3): the parts must lie in order inside the file.
 *                 Then meta_l2_tensor_file (levels 3 and up: level 2's frame tried on ONNX/TFLite).
 *   sel % 4 == 1: the payload as a pickle (mt_pickle): it must stop, and every key it reports lies inside the pickle.
 *   sel % 4 == 2: the payload as a graph block (kg_decode_x with and without a work buffer), decoded length from the
 *                 next 2 bytes (up to 64 KiB): any result is allowed, no crash or overread.
 *   sel % 4 == 3, bit 6 set: round trip of the RECORDS graph (kg_encode_rec; the next byte: GGUF type in its low 4 bits,
 *                 head in its high 4; bit 0 of sel: the FLOAT split of 2-byte fields): a mismatch traps, then damaged.
 *   sel % 4 == 3: round trip of kg_encode_fast (element width (sel >> 2) % 4 -> 0, 2, 4, 8; head from the next byte)
 *                 and its fast decoder: a mismatch traps (a real bug); then the valid block damaged and decoded again.
 * The whole library is included (one translation unit), so the static functions are reachable. */
#include "../src/kolmo.c"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return 0;
    const uint8_t sel = data[0]; data++; size--;
    if (size > (1u << 20)) size = 1u << 20;
    switch (sel % 4) {
        case 0: {
            enum { MS = 256 }; uint64_t ss[MS], se[MS]; uint32_t kind[MS];
            for (int rt = 0; rt <= 5; rt++) {
                uint32_t k = meta_segments_x(data, size, ss, se, kind, MS, (size_t)4 << 10, rt);
                if (!k || k > MS) __builtin_trap();
                for (uint32_t i = 0; i < k; i++) if (ss[i] > se[i] || se[i] > size || (i && ss[i] != se[i - 1])) __builtin_trap();
            }
            (void)meta_l2_tensor_file(data, size);   /* levels 3 and up: the ONNX/TFLite test (any answer, no crash) */
            break;
        }
        case 1: {
            mt_pkey K[64]; size_t nk = mt_pickle(data, size, K, 64);
            for (size_t i = 0; i < nk; i++) if (K[i].a > size || K[i].b > size - K[i].a) __builtin_trap();
            break;
        }
        case 2: {
            if (size < 3) return 0;
            size_t n = (size_t)data[0] | (size_t)data[1] << 8; data += 2; size -= 2;
            uint8_t *o = malloc(n + 1), *t = malloc(n + 1); codec_ctx x = {0}; x.allow_f2 = 1; x.allow_nplane = 1;
            if (o && t) { kg_decode_x(&x, data, size, o, n, t, n); kg_decode_x(&x, data, size, o, n, NULL, 0); }
            free(o); free(t); zs_trim();
            break;
        }
        default: {
            if (sel & 0x40) {                        /* RECORDS round trip: the GGUF block layout from the next byte */
                uint8_t qw[6]; const int nf = mt_q_layout(data[0] % 16, qw); const size_t h = data[0] >> 4; data++; size--;
                if (!nf || h > size) return 0;
                const size_t cap = size + size / 4 + 4096; uint8_t *e = malloc(cap), *o = malloc(size + 1); codec_ctx x = {0};
                size_t z = e && o ? kg_encode_rec(&x, R_LZH, 1, data, size, qw, nf, h, sel & 1, e, cap) : 0;
                if (z) {
                    x.allow_f2 = 1; x.allow_nplane = 1;
                    if (kg_decode_x(&x, e, z, o, size, NULL, 0) || memcmp(o, data, size)) __builtin_trap();
                    for (size_t k = 0; k + 1 < size && k < 16; k += 2) { e[data[k] * 131u % z] ^= (uint8_t)(data[k + 1] | 1); kg_decode_x(&x, e, z, o, size, NULL, 0); }
                }
                free(e); free(o); zs_trim();
                break;
            }
            static const int W[4] = {0, 2, 4, 8};
            const int w = W[(sel >> 2) % 4]; if (size < 2) return 0;
            const size_t h = data[0] % 16; data++; size--;
            const size_t cap = size + size / 4 + 4096; uint8_t *e = malloc(cap), *o = malloc(size + 1), *t = malloc(size + 1), *scr = malloc(size + 1);
            codec_ctx x = {0};
            if (e && o && t && scr) {
                size_t z = kg_encode_fast(&x, data, size, w, h < size ? h : 0, e, cap, (sel & 0x80) ? scr : NULL, size);
                if (z) {
                    x.allow_f2 = 1; x.allow_nplane = 1;
                    if (kg_decode_x(&x, e, z, o, size, t, size) || memcmp(o, data, size)) __builtin_trap();
                    if (kg_decode(&x, e, z, o, size) || memcmp(o, data, size)) __builtin_trap();
                    for (size_t k = 0; k + 1 < size && k < 32; k += 2) {
                        e[data[k] * 131u % z] ^= (uint8_t)(data[k + 1] | 1);
                        kg_decode_x(&x, e, z, o, size, t, size);
                    }
                }
            }
            free(e); free(o); free(t); free(scr); zs_trim();
        }
    }
    return 0;
}

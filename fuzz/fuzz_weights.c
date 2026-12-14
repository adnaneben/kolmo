/* libFuzzer target for the weights route (plan/meta.c, transforms/graph.c): the header readers of tensor files and
 * the level-2 graph shapes, called directly.
 *
 * Input: sel u8 | payload.
 *   sel % 4 == 0: the payload as a whole file: meta_segments_x at settings 0-5 (0: main's cut, every level but 2; 1: level 2,
 *                 PyTorch zip with its pickle, TFLite, safetensors, GGUF, the route's parts marked MK_L2R; 2-5: the typed cut
 *                 no level uses now), and at 1 meta_l2_unrouted (main's cut when no part routes): the parts must lie in
 *                 order inside the file, and only float tensor parts carry MK_L2R.
 *   sel % 4 == 1: the payload as a pickle (mt_pickle): it must stop, and every key it reports lies inside the pickle; and
 *                 level 2's repeat probe (kw_long_repeats): never more bytes than the payload.
 *   sel % 4 == 2: the payload as a graph block (kg_decode_x with and without a work buffer), decoded length from the
 *                 next 2 bytes (up to 64 KiB): any result is allowed, no crash or overread.
 *   sel % 4 == 3: round trip of kg_encode_fast (element width (sel >> 2) % 4 -> 0, 2, 4, 8; head from the next byte;
 *                 bit 7: the caller's plane buffer) and its fast decoder, both also on the C lanes (kolmo_force_c): the
 *                 same frame, the same bytes, else a trap (a real bug); then the valid block damaged and decoded again.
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
                for (uint32_t i = 0; i < k; i++)
                    if ((kind[i] & 0xFF) >= MK_TENSOR && (kind[i] & MK_L2R) && (rt != 1 || !mt_float_w(mt_dtype(kind[i])))) __builtin_trap();
                if (rt == 1) {   /* level 2's fallback to main's cut when no part routes */
                    k = meta_l2_unrouted(data, size, ss, se, kind, MS, k);
                    if (!k || k > MS) __builtin_trap();
                    for (uint32_t i = 0; i < k; i++) if (ss[i] > se[i] || se[i] > size || (i && ss[i] != se[i - 1])) __builtin_trap();
                }
            }
            break;
        }
        case 1: {
            if (kw_long_repeats(data, size) > size) __builtin_trap();   /* level 2's repeat probe (core/blocks.c): bytes it finds lie inside */
            for (size_t o = 0; o + 65 <= size && o < 4096; o++) {   /* its anchors: the NEON kernel and the C loop agree */
                kolmo_force_c = 1; const uint64_t y = kw_anchors64(data + o); kolmo_force_c = 0;
                if (kw_anchors64(data + o) != y) __builtin_trap();
            }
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
                    kolmo_force_c = 1;                                                     /* the C lanes too */
                    const int rc_ = kg_decode_x(&x, e, z, o, size, t, size);
                    uint8_t *e2 = malloc(cap); const size_t z2 = e2 ? kg_encode_fast(&x, data, size, w, h < size ? h : 0, e2, cap, NULL, 0) : z;
                    kolmo_force_c = 0;
                    if (rc_ || memcmp(o, data, size) || z2 != z || (e2 && memcmp(e2, e, z))) __builtin_trap();
                    free(e2);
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

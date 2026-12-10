/* libFuzzer target for the font table transform (src/transforms/font.c, codec 54), called directly.
 * Input: sel u8 | payload.
 *   sel even: the payload is a font layout; kfont_inv rebuilds n bytes (n from the layout's header, capped at 1 MiB),
 *             with no model budget when sel & 2 is clear, else with a budget of (sel >> 2) * 4 KiB (as core/decode.c
 *             derives it from a frame's declared figure). Any result is allowed; no crash, no read or write out of
 *             bounds, and the model never allocates past the budget (kfn_model_take).
 *   sel odd:  the payload is taken as a font file; when kfont_fwd accepts it the layout must rebuild it exactly (a
 *             mismatch traps: a real bug), then the valid layout is damaged at positions taken from sel and the
 *             payload and decoded again (any result is allowed).
 * The whole library is included (one translation unit), so the static functions are reachable. Seeds: any .ttf,
 * .otf, .ttc or bare CFF file with a leading odd byte, and the layouts tests/test_font -o writes. */
#include "../src/kolmo.c"

#define FZ_MAXN (1u << 20)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2 || size > (8u << 20)) return 0;
    uint8_t sel = data[0]; data++; size--;
    if (!(sel & 1)) {
        kfn_rd H = {data, size, 0, 0}; const uint8_t *m = kfn_get(&H, 4); uint64_t n = kfn_guv(&H);
        if (!m || H.err || n > FZ_MAXN) return 0;
        uint8_t *o = malloc(n ? (size_t)n : 1); if (!o) return 0;
        if (sel & 2) kfont_inv_budget(data, size, o, (size_t)n, (uint64_t)(sel >> 2) * 4096 + 1);
        else kfont_inv(data, size, o, (size_t)n);
        free(o); return 0;
    }
    size_t tn = 0; uint8_t *t = kfont_fwd(data, size, &tn);
    if (!t) return 0;
    uint8_t *o = malloc(size);
    if (!o || kfont_inv(t, tn, o, size) || memcmp(o, data, size)) __builtin_trap();
    uint8_t *d = malloc(tn);
    for (int k = 0; d && k < 8; k++) {
        size_t at = (size_t)(((uint64_t)sel * 2654435761u + (uint64_t)k * 40503u + (size > 8 ? data[k] : 0)) % tn);
        memcpy(d, t, tn); d[at] ^= (uint8_t)(sel | 1);
        kfont_inv(d, tn, o, size);
        kfont_inv(d, at, o, size);
    }
    free(d); free(o); free(t);
    return 0;
}

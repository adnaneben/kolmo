/* libFuzzer target: kreflate (src/algo/kreflate.c), the exact reconstruction of deflate streams. Not part of the
 * shipped library yet, so fuzz/build.sh does not build it; `make check-kreflate` runs it with fuzz/run_local.c under
 * ASan/UBSan (seeds: fuzz/corpus/kreflate). Input: selector u8, then
 *   0, 1  a deflate (0) or zlib (1) stream for the analysis. When the analysis accepts it, the rebuild must return the
 *         same bytes (abort otherwise): the property the format rests on.
 *   2, 3  hostile decoder input: raw length u16 (little-endian) | raw bytes | diff, for the deflate (2) or zlib (3)
 *         rebuild. Any result is fine; it must stay inside its buffers and inside the output bound.
 * Truncated and damaged inputs of both kinds come from the mutations. The inflated size is capped at 1 MiB, so an
 * input cannot ask for more memory than that. */
#include "algo/kreflate.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return 0;
    const int sel = data[0] & 3;
    data++; size--;
    if (sel < 2) {
        uint8_t *raw, *diff, *back = NULL; size_t rn, dn, used, bn = 0;
        krf_opts o = {1u << 20, 1000000, 0};
        if (data[0] & 1 && sel == 0) o.max_diff_permille = 100;   /* the cost bound path, on half of the raw inputs */
        const int e = sel ? kolmo_reflate_zlib_analyse(data, size, &o, &raw, &rn, &diff, &dn, &used, NULL)
                          : kolmo_reflate_analyse(data, size, &o, &raw, &rn, &diff, &dn, &used, NULL);
        if (e) { if (raw || diff) abort(); return 0; }
        const int e2 = sel ? kolmo_reflate_zlib_rebuild(raw, rn, diff, dn, used, &back, &bn) : kolmo_reflate_rebuild(raw, rn, diff, dn, used, &back, &bn);
        if (e2 || used > size || bn != used || memcmp(back, data, used)) abort();
        free(raw); free(diff); free(back);
        return 0;
    }
    if (size < 2) return 0;
    size_t rn = (size_t)data[0] | (size_t)data[1] << 8;
    data += 2; size -= 2;
    if (rn > size) rn = size;
    uint8_t *out = NULL; size_t on = 0;
    const int e = sel == 2 ? kolmo_reflate_rebuild(data, rn, data + rn, size - rn, 1u << 16, &out, &on)
                           : kolmo_reflate_zlib_rebuild(data, rn, data + rn, size - rn, 1u << 16, &out, &on);
    if ((e == KRF_OK) != (out != NULL) || on > (1u << 16)) abort();
    free(out);
    return 0;
}

/* libFuzzer target: the PDF FlateDecode rebuild (src/algo/pdfflate.c), both directions.
 *  - pdfd_inverse on arbitrary bytes (a recipe and a body that are not an output of pdfd_forward) must return 0 or -1;
 *  - pdfd_forward on arbitrary bytes (PDF-like: "stream" keywords and zlib headers come from the mutator) must give
 *    an output that pdfd_inverse turns back into the input exactly. */
#include "algo/pdfflate.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    /* a low gate, so small mutated streams reach the matcher; a small inflate cap, so one input stays within the
     * time limit */
    static const pdfd_opts opts = {.min_comp = 16, .max_inflate = 1u << 20};
    uint8_t *o = NULL, *r = NULL;
    size_t on = 0, rn = 0;
    if (size > (1u << 20)) return 0;
    if (pdfd_inverse(data, size, &r, &rn) == 0) free(r);
    r = NULL;
    if (pdfd_forward(data, size, &opts, &o, &on, NULL) == 0) {
        if (pdfd_inverse(o, on, &r, &rn) != 0 || rn != size || (size && memcmp(r, data, size) != 0))
            __builtin_trap();
        free(r);
    }
    free(o);
    return 0;
}

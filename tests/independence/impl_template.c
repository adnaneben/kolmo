/* Template adapter for a replacement (copy, rename, fill in). Apache-2.0, Kolmo contributors.

   make check-independence INDEP_IMPL=path/to/my_adapter.c INDEP_SRC="src/algo/ksa.c src/algo/kqlfc.c"

   List the stages the replacement provides; leave the others NULL (skipped), or take them from the reference while
   it is still in the tree (as below), so a single stage can be swapped in and tested in the full pipeline. A slot
   keeps the meaning documented in indep.h: a redesigned codec (new layout, other models or coders) plugs its own
   entry points into the c18/qlfc/rc slots and its own parameters; the harness then checks round trip, determinism
   and safety, and reports sizes against the reference (BASELINE.md part 8). */
#include "indep.h"
#include <string.h>

/* int32_t ksa_bwt_aux(const uint8_t *T, uint8_t *U, int32_t *A, int32_t n, int32_t r, int32_t *I, int32_t threads); */

const indep_impl *indep_candidate(void) {
    static indep_impl X;
#ifndef INDEP_NO_REF
    X = indep_reference;              /* start from the reference ... */
#else
    memset(&X, 0, sizeof X);
#endif
    X.name = "template (reference with nothing replaced)";
    /* ... and replace stages one by one, e.g.:
       X.sa = ksa_suffix_array;
       X.bwt_aux = ksa_bwt_aux;
       X.unbwt_aux = kbwt_unbwt_aux;
       X.qlfc_compress = kqlfc_compress; X.qlfc_decompress = kqlfc_decompress; */
    return &X;
}

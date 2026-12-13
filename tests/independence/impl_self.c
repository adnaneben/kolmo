/* Default candidate: the reference itself, so `make check-independence` passes on a tree that still carries the
   derived implementation (reference against itself, plus the oracle and the frozen vectors). A replacement provides
   its own adapter defining indep_candidate() (template: impl_template.c; COMPAT_SPEC.md 8.2) and is selected with
   make check-independence INDEP_IMPL=path/to/adapter.c INDEP_SRC="its sources". */
#include "indep.h"

const indep_impl *indep_candidate(void) { return &indep_reference; }

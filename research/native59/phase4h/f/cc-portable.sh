#!/bin/sh
# Some C libraries do not expose max_align_t incidentally via <stdlib.h>.
exec "${F4JP_CC:-cc}" -include stddef.h "$@"

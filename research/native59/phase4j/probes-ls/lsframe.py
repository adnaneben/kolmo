# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Probe switch LS_BLK for lane LS's stage tables, applied to a COPY
# of the base frame.c (claude/p4j-r9 895f715b), never to the worktree's frame.c: in encode_column_j(), the block sort's
# wall time and one stderr line per sorted block, "LSBLK n N m M copied C lag L counted K inner I ns T": the block's
# input length n, the length m actually sorted (after phase4j's own prefilter: copy-reduced blocks sort m < n bytes;
# lane order (lag) keeps m = n), whether the counted sort ran (bfok) and the sort's ns. Without -DLS_BLK the copy is the
# base's source plus preprocessor lines only (build.sh checks the machine code with otool -t).
# usage: python3 -I lsframe.py BASE_FRAME_C OUT_C
import sys
src = open(sys.argv[1]).read()
pairs = [
    ("    P4J_PROF_IN(PS_SORT);\n    /* CLAUDE 2026-12-26 (lane BF): with a PJM coder the sort also counts",
     "#ifdef LS_BLK\n    uint64_t ls_t0=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);\n#endif\n"
     "    P4J_PROF_IN(PS_SORT);\n    /* CLAUDE 2026-12-26 (lane BF): with a PJM coder the sort also counts"),
    ("    P4J_PROF_OUT();\n    if(sorted) { fz_free_keep(order,ordersize); b->failed=1; return; }\n",
     "    P4J_PROF_OUT();\n"
     "#ifdef LS_BLK\n    fprintf(stderr,\"LSBLK n %u m %u copied %d lag %u counted %d inner %d ns %llu\\n\",n,m,copied,b->lag,bfok,b->inner,"
     "(unsigned long long)(clock_gettime_nsec_np(CLOCK_UPTIME_RAW)-ls_t0));\n#endif\n"
     "    if(sorted) { fz_free_keep(order,ordersize); b->failed=1; return; }\n"),
]
for a, b in pairs:
    if src.count(a) != 1:
        sys.exit("lsframe: not exactly one match: " + a[:80])
    src = src.replace(a, b)
src = src.replace("#include <stdio.h> /* CLAUDE 2026-12-26 (lane BF): BF_CHECK builds only */",
                  "#include <stdio.h> /* CLAUDE 2026-12-26 (lane BF): BF_CHECK builds only */\n#include <time.h>", 1)
open(sys.argv[2], "w").write(src)

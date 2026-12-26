#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# deeppatch.py: the test-only patch of deep.sh (lane DC). Writes a copy of pjm.c in which, under -DDC_DEEP,
# choose_depths() gives a chain tree (depths 1..24, 24) to blocks with exactly 25 present symbols, and the decoder
# prints "DEEP maxd=N preset=P" once when a tree is deeper than LEAN_MAXD. Never used for a bench or a frame.
# WHO: Claude, 2026-12-26, lane DC (round 8). New file, test only.
#   deeppatch.py PJM_C OUT_C
import sys
s = open(sys.argv[1]).read()
old = """    if (deepest > MAX_DEPTH) return 0;
    memcpy(depth, shaped, 256);
    return 1;
}"""
new = """    if (deepest > MAX_DEPTH) return 0;
    memcpy(depth, shaped, 256);
#ifdef DC_DEEP
    if (ns == 25) { for (int i = 0; i < 25; i++) depth[syms[i]] = (uint8_t)(i < 24 ? i + 1 : 24); }
#endif
    return 1;
}"""
assert s.count(old) == 1
s = s.replace(old, new)
old2 = "        if (dec && preset == PJM_FAST && PJM_DEC_LEAN(PJM_FAST) && M->maxd > LEAN_MAXD) (void)tree_from_depths(M, depth, 1, 0);\n"
assert s.count(old2) == 1
s = s.replace(old2, old2 + """#ifdef DC_DEEP
        if (dec && M->maxd > LEAN_MAXD) { static int once; if (!once++) fprintf(stderr, "DEEP maxd=%u preset=%d\\n", M->maxd, preset); }
#endif
""")
open(sys.argv[2], "w").write("#include <stdio.h>\n" + s)

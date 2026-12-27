#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# deeppatch.py: the test-only patch of deep.sh (lane DC). Writes a copy of pjm.c in which, under -DDC_DEEP,
# choose_depths() gives a chain tree (depths 1..24, 24) to blocks with exactly 25 present symbols, and the decoder
# prints "DEEP maxd=N preset=P" once when a tree is deeper than LEAN_MAXD. Never used for a bench or a frame.
# WHO: Claude, 2026-12-26, lane DC (round 8). New file, test only. Lane R9 (2026-12-27): choose_depths() match only.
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
# CLAUDE 2026-12-27 (lane R9): match the block INSIDE choose_depths() only. Lane BF's depths_from_counts() (round 8)
# repeats choose_depths()'s closing block, so on any base tree from claude/p4j-r8 onward the old whole-file count
# (s.count(old) == 1) was 2 and the patch refused the base pjm.c itself (lane HW's proofs, round 9). The function is
# cut from its definition line to the first line that is exactly "}" after it; the block must occur once in it.
# On trees before BF (one occurrence in the file) the result is the same as before.
i = s.index("static int choose_depths(")
j = s.index("\n}\n", i) + 3
body = s[i:j]
assert body.count(old) == 1
s = s[:i] + body.replace(old, new) + s[j:]
old2 = "        if (dec && preset == PJM_FAST && PJM_DEC_LEAN(PJM_FAST) && M->maxd > LEAN_MAXD) (void)tree_from_depths(M, depth, 1, 0);\n"
assert s.count(old2) == 1
s = s.replace(old2, old2 + """#ifdef DC_DEEP
        if (dec && M->maxd > LEAN_MAXD) { static int once; if (!once++) fprintf(stderr, "DEEP maxd=%u preset=%d\\n", M->maxd, preset); }
#endif
""")
open(sys.argv[2], "w").write("#include <stdio.h>\n" + s)

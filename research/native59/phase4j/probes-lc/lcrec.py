#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# lcrec.py: a RECORDING copy of the PJM encoder (lane LC step 0, plan/ROUND10.md section 3 "Lane LC").
#
# WHAT: writes OUT, a copy of PJM_C (model/pjm.c of p4j-r9, whose queue entries are e = p << 48 | bit) in which every
#       decision the coder codes is appended, in coding order, to a caller-owned array (lc_rec, lc_rec_n, lc_rec_cap),
#       and every segment's first decision index to lc_seg (lc_seg_n). The coder itself is unchanged, so the stream
#       is the base's. probes-lc/lcreplay.c links this copy, records each block-sorted string once and replays the
#       recorded decisions through the coder forms under test (coder alone, lane J's replay method, lanes/J.md s1).
# WHO:  Claude, 2026-12-27, lane LC (round 10). New file, not Codex code.
#
# Usage: lcrec.py PJM_C OUT
import sys

src, out = sys.argv[1], sys.argv[2]
s = open(src).read()


def sub(old, new):
    global s
    assert s.count(old) == 1, old
    s = s.replace(old, new)


hook = ("extern uint64_t *lc_rec; extern size_t lc_rec_n, lc_rec_cap, lc_seg[], lc_seg_n;\n"
        "#define LC_REC(e) do { if (lc_rec_n < lc_rec_cap) lc_rec[lc_rec_n] = (e); lc_rec_n++; } while (0)\n")
sub('#include "pjm.h"\n', '#include "pjm.h"\n#include <stddef.h>\n#include <stdint.h>\n' + hook)
# the two coder bodies of p4j-r9 (Coder and EncL)
sub("PJM_INLINE void enc_code(Coder *c, uint64_t e) {\n",
    "PJM_INLINE void enc_code(Coder *c, uint64_t e) {\n    LC_REC(e);\n")
sub("PJM_INLINE void enc_code_l(EncL *k, uint8_t *const out, const size_t lim, const uint64_t e) {\n",
    "PJM_INLINE void enc_code_l(EncL *k, uint8_t *const out, const size_t lim, const uint64_t e) {\n    LC_REC(e);\n")
# segment start (encode_segment(), before the first decision of the segment is coded)
sub("    g.c.qbase = qbuf;\n", "    g.c.qbase = qbuf;\n    if (lc_seg_n < 64) lc_seg[lc_seg_n++] = lc_rec_n;\n")
open(out, 'w').write(s)

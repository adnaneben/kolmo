#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# lcceil2.py: a timing-only CEILING copy of lane LC's pjm.c (commit 986b36c4 on; the (lo, r) EncL form): the range's
#             chain carried across LC_CEIL_LAG decisions instead of one. Wrong bytes on purpose; elcyc times it
#             without -v.
#
# WHAT: with -DLC_CEIL_LAG=N (1..8) enc_code_l() multiplies the range of N decisions ago (a ring of 8 in EncL)
#       instead of the last one (measured: the ring goes through memory and costs +41..44%: not a usable ceiling);
#       with -DLC_CEIL_LAG2R the range of two decisions ago from two EncL fields kept in registers (ra, rb). The lo
#       update and the renormalisation stay on the data (top bytes of lo and lo + r'), so their mispredicts stay. N = 2 bounds what coding two segments in lock step (lane EQ, ROUND9.md) can win
#       from the chain; N = 8 is "no carried chain" inside the encoder.
# WHO:  Claude, 2026-12-27, lane LC (round 10). New file.
#
# Usage: lcceil2.py PJM_C OUT        (build with -DLC_CEIL_LAG2R or -DLC_CEIL_LAG=N, default PJM_LC=1)
import sys

src, out = sys.argv[1], sys.argv[2]
s = open(src).read()


def sub(old, new):
    global s
    assert s.count(old) == 1, old
    s = s.replace(old, new)


sub("    const uint32_t r1 = lc_range(k->r, e);\n    if (e & 2) k->lo += k->r - r1;\n    k->r = r1;\n",
    "#if defined(LC_CEIL_LAG2R)\n    const uint32_t rin = k->rb;\n"
    "    const uint32_t r1 = lc_range(rin, e);\n    if (e & 2) k->lo += rin - r1;\n    k->r = r1;\n#elif defined(LC_CEIL_LAG)\n    const uint32_t rin = k->rr[(k->ri - LC_CEIL_LAG) & 7];\n"
    "    const uint32_t r1 = lc_range(rin | 1u, e);\n    if (e & 2) k->lo += rin - r1;\n    k->r = r1;\n#else\n"
    "    const uint32_t r1 = lc_range(k->r, e);\n    if (e & 2) k->lo += k->r - r1;\n    k->r = r1;\n#endif\n")
sub("        } while (((k->lo ^ (k->lo + k->r)) >> 24) == 0);\n    }\n#else\n",
    "        } while (((k->lo ^ (k->lo + k->r)) >> 24) == 0);\n    }\n"
    "#if defined(LC_CEIL_LAG2R)\n    k->rb = k->ra; k->ra = k->r;\n#elif defined(LC_CEIL_LAG)\n    k->rr[k->ri++ & 7] = k->r;\n#endif\n#else\n")
sub("    size_t pos;      /* bytes written (Coder.pos) */\n} EncL;\n",
    "    size_t pos;      /* bytes written (Coder.pos) */\n#ifdef LC_CEIL_LAG\n    uint32_t rr[8]; unsigned ri;\n#endif\n"
    "#ifdef LC_CEIL_LAG2R\n    uint32_t ra, rb;\n#endif\n} EncL;\n")
sub("PJM_INLINE void lc_l_load(EncL *k, const Coder *c) {\n    k->lo = c->lo;\n",
    "PJM_INLINE void lc_l_load(EncL *k, const Coder *c) {\n    k->lo = c->lo;\n"
    "#ifdef LC_CEIL_LAG\n    for (int i = 0; i < 8; i++) k->rr[i] = c->hi - c->lo;\n    k->ri = 8;\n#endif\n"
    "#ifdef LC_CEIL_LAG2R\n    k->ra = k->rb = c->hi - c->lo;\n#endif\n")
open(out, 'w').write(s)

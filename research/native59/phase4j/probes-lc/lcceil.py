#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# lcceil.py: timing-only CEILING copies of lane LC's pjm.c (step 0, plan/ROUND10.md lane LC). Wrong bytes on purpose;
#            elcyc times them without -v.
#
# WHAT: writes OUT, a copy of PJM_C (lane LC's tree, PJM_LC_CHAIN form) with one of two compile-time switches:
#         -DLC_CEIL_NOCODER  the coder step does nothing (enc_code() and enc_code_l() consume the entry and return):
#                            lane J's / EL's "no coder" take-out; whole minus this = the coder's share in the encoder
#         -DLC_CEIL_PRED     the (lo, r) chain is kept, but the renormalisation is taken on a fixed schedule (one step
#                            every 16th decision, a pattern the branch predictor learns) instead of on the data: the
#                            chain without the renormalisation's mispredicts. Bounds the mispredict term.
#       The "no carried chain" ceiling is measured in the coder-alone replay (lcreplay.c, nochainbr / nochainbf),
#       where the base's ranges can be fed from an array.
# WHO:  Claude, 2026-12-27, lane LC (round 10). New file.
#
# Usage: lcceil.py PJM_C OUT
import sys

src, out = sys.argv[1], sys.argv[2]
s = open(src).read()


def sub(old, new):
    global s
    assert s.count(old) == 1, old
    s = s.replace(old, new)


sub("PJM_INLINE void enc_code(Coder *c, uint64_t e) {\n",
    "#ifdef LC_CEIL_PRED\nstatic unsigned lc_ceil_cnt;\n#endif\n"
    "PJM_INLINE void enc_code(Coder *c, uint64_t e) {\n"
    "#ifdef LC_CEIL_NOCODER\n    __asm__ volatile(\"\" : : \"r\"(e)); (void)c; return;\n#endif\n"
    "#ifdef LC_CEIL_PRED\n    { const uint32_t lo = c->lo, hi = c->hi, r1 = lc_range(hi - lo, e);\n"
    "      if (e & 2) c->lo = hi - r1; else c->hi = lo + r1;\n"
    "      if ((++lc_ceil_cnt & 15) == 0) { if (c->pos < c->lim) c->out[c->pos] = (uint8_t)(c->lo >> 24); c->pos++;\n"
    "          c->lo <<= 8; c->hi = c->hi << 8 | 255u; }\n      return; }\n#endif\n")
sub("PJM_INLINE void enc_code_l(EncL *k, uint8_t *const out, const size_t lim, const uint64_t e) {\n",
    "PJM_INLINE void enc_code_l(EncL *k, uint8_t *const out, const size_t lim, const uint64_t e) {\n"
    "#ifdef LC_CEIL_NOCODER\n    __asm__ volatile(\"\" : : \"r\"(e)); (void)k; (void)out; (void)lim; return;\n#endif\n"
    "#ifdef LC_CEIL_PRED\n    { const uint32_t r1 = lc_range(k->r, e); if (e & 2) k->lo += k->r - r1; k->r = r1;\n"
    "      if ((++k->cnt & 15) == 0) { if (k->pos < lim) out[k->pos] = (uint8_t)(k->lo >> 24); k->pos++;\n"
    "          k->lo <<= 8; k->r = k->r << 8 | 255u; }\n      return; }\n#endif\n")
sub("    size_t pos;      /* bytes written (Coder.pos) */\n} EncL;\n",
    "    size_t pos;      /* bytes written (Coder.pos) */\n#ifdef LC_CEIL_PRED\n    unsigned cnt;\n#endif\n} EncL;\n")
sub("PJM_INLINE void lc_l_load(EncL *k, const Coder *c) {\n",
    "PJM_INLINE void lc_l_load(EncL *k, const Coder *c) {\n#ifdef LC_CEIL_PRED\n    k->cnt = 0;\n#endif\n")
open(out, 'w').write(s)

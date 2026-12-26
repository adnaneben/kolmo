#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# takeout.py: lane J's "take-out" split of the encoder (DESIGN.md 7.1), rebuilt for round 8 (lane EL step 0 (ii)).
#
# WHAT: writes OUT, a copy of PJM_C with two compile-time switches that remove parts of the ENCODER's work, so that
#       elcyc (encode only, no decode) can time what is left:
#         -DEL_TO_NOCODER  the coder step (enc_code) does nothing: decisions are still computed and queued;
#         -DEL_TO_NOMODEL  with it, no prediction and no update either: every decision is queued with p = 1/2
#                          (head_pred_p, head_update, len_bit, direct_bit and the queued header bit return at once).
#       Whole (no switch) - no coder = the coder's share; no coder - skeleton = predictions and updates; skeleton =
#       the walk, the run scan, the queue and the per-run control flow. The streams of the switched builds are wrong
#       on purpose (timing only); the decoder is not run. Without a switch OUT compiles to PJM_C's code.
# WHO:  Claude, 2026-12-26, lane EL (round 8). New file.
#
# Usage: takeout.py PJM_C OUT
import sys

src, out = sys.argv[1], sys.argv[2]
s = open(src).read()

def sub(old, new):
    global s
    assert s.count(old) == 1, old
    s = s.replace(old, new)

# the coder step
sub("PJM_INLINE void enc_code(Coder *c, uint64_t e) {\n",
    "PJM_INLINE void enc_code(Coder *c, uint64_t e) {\n#ifdef EL_TO_NOCODER\n    __asm__ volatile(\"\" : : \"r\"(e)); (void)c; return;\n#endif\n")
# predictions and updates
sub("PJM_INLINE void head_pred_p(const HCtx *h, unsigned v, HPred *o, const int preset, const int part) {\n",
    "PJM_INLINE void head_pred_p(const HCtx *h, unsigned v, HPred *o, const int preset, const int part) {\n"
    "#ifdef EL_TO_NOMODEL\n    (void)h; (void)v; (void)preset; (void)part; o->p = o->pm = 32768; o->u = 0; o->apm = NULL; o->trc = NULL; o->t2p = NULL; o->s0 = o->s1 = o->s2 = o->s3 = 0; return;\n#endif\n")
sub("PJM_INLINE void head_update(const HCtx *h, unsigned v, const HPred *o, int bit, const int preset, const int masked) {\n",
    "PJM_INLINE void head_update(const HCtx *h, unsigned v, const HPred *o, int bit, const int preset, const int masked) {\n"
    "#ifdef EL_TO_NOMODEL\n    (void)h; (void)v; (void)o; (void)bit; (void)preset; (void)masked; return;\n#endif\n")
sub("                       const int preset, const int dec) {\n    const int s0 = S->st[*p0 >> 20], s1 = S->st[*p1 >> 20];\n",
    "                       const int preset, const int dec) {\n"
    "#ifdef EL_TO_NOMODEL\n    (void)S; (void)p0; (void)p1; (void)w; (void)apm; (void)preset; return coder_bit(c, 32768, bit, dec);\n#endif\n"
    "    const int s0 = S->st[*p0 >> 20], s1 = S->st[*p1 >> 20];\n")
sub("PJM_INLINE int direct_bit(const Tables *S, Coder *c, uint32_t *ctr, uint32_t limit, int bit, const int dec) {\n",
    "PJM_INLINE int direct_bit(const Tables *S, Coder *c, uint32_t *ctr, uint32_t limit, int bit, const int dec) {\n"
    "#ifdef EL_TO_NOMODEL\n    (void)S; (void)ctr; (void)limit; return coder_bit(c, 32768, bit, dec);\n#endif\n")
open(out, 'w').write(s)

# CLAUDE 2026-12-17 (lane F): copied unchanged (below this comment) from the lane E verifier's tool
# research/native59/phase4j/verify-e/mk_longrun.py (commit 12cf09c7, worktree wf_09853af2-341-2, not pushed). It writes
# the two inputs of lanes/E-verify.md finding 1; build.sh target `longrun` passes them to longrun_test.c.
# Inputs that make lane C's run coder (runs.h) see a run of at least 2^23 bytes (E-verify.md, finding 1).
# Usage: python3 mk_longrun.py DIR
#   dr-b      (22,020,096 B, sha256 266af229e2f93253...): every PJM policy 8-12 and policy 7 choose DIRECT_RUN.
#             The frame is written (exit 0), but the decoder refuses it. Only the CRC catches the wrong output.
#   motif-40M (41,943,040 B): policy 7 (P4J1): a DIFFERENCE block whose run-coded column cannot be decoded.
import random, sys, os
D = sys.argv[1]; os.makedirs(D, exist_ok=True)
r = random.Random(7)
out = bytearray()
while len(out) < (12 << 20):
    out += bytes([r.randrange(256)]) * r.randrange(20000, 200000)
out = bytearray()  # dr-a (the first construction) is not needed; keep the generator state as in the run
while len(out) < (12 << 20):
    out += bytes([r.randrange(256)]) * r.randrange(2, 6)
open(f"{D}/dr-b", "wb").write(bytes(out[:4 << 20]) + b"\x07" * (9 << 20) + bytes(out[4 << 20:12 << 20]))
motif = bytes(range(32, 96))
s = bytearray(motif * ((40 << 20) // 64))
for k in range(1, 40):
    s[k * (1 << 20) + 17] ^= 1
open(f"{D}/motif-40M", "wb").write(bytes(s))

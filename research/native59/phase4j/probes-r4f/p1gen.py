# CLAUDE 2026-12-18 (lane R4F): copied unchanged from the R4 verifier's verify-r4/p1gen.py (branch claude/p4j-r4-verify). Test only.
# CLAUDE 2026-12-18 (R4 verification): inputs where lane P's strict prefix test (P1) can drop a copy that round 3
# took: the first quarter repeats only a little (prefilter ratio between 7/8 and 31/32 at n/8), the rest repeats the
# first quarter. Test only.
#   python3 -I p1gen.py N EVERY OUT   (N bytes; every EVERY-th 4 KiB piece of the first quarter is a copy of the
#                                      previous piece; quarters 2-4 are copies of quarter 1)
import sys
n, every, out = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
src = open("/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus/webster", "rb").read()
q = n // 4; P = 4096; buf = bytearray(); at = 1 << 20; prev = b""
while len(buf) < q:
    k = len(buf) // P
    if k % every == every - 1 and prev:
        piece = prev
    else:
        piece = src[at:at + P]; at += P
    buf += piece; prev = piece
q1 = bytes(buf[:q]); data = (q1 * 5)[:n]
open(out, "wb").write(data)

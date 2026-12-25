# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-23 (lane SF): new file, test only. Inputs on which lane S's mask_walk() fell back to the chains, or
# that stress the multi-start walk's long pieces and long check walks (lanes/SF.md). Written to OUT (scratch).
#   python3 -I gen_sf.py placed G SEED SRC R OUT     SRC (cut to fit) with two zero runs of G bytes ending 10 + SEED
#                                                    bytes after the sampled positions 2*step and 5*step (R rows;
#                                                    the review's gen_s.py placed, with R and a source cut)
#   python3 -I gen_sf.py placedall G SEED SRC R OUT  as placed, a zero run under EVERY sampled position 1..R-1
#   python3 -I gen_sf.py period P N SEED OUT         a random pattern of P bytes repeated to N bytes
#   python3 -I gen_sf.py pmod P N OUT                the equiv check's pmod(): bytes (7 i mod 256), i < P, repeated
#   python3 -I gen_sf.py runsk K G SRC N OUT         ruler clusters: K runs of 'a' * G, each closed by a different
#                                                    byte, spread through SRC's text (cut to N bytes); the runs'
#                                                    suffixes interleave in rank, so each run's rows fall in one
#                                                    class mod K and K - 1 of the K runs hold no ruler for some
#                                                    primaries
import sys, random

def out(path, d):
    open(path, "wb").write(d)

kind = sys.argv[1]
if kind in ("placed", "placedall"):
    G, seed, src, R, o = int(sys.argv[2]), int(sys.argv[3]), open(sys.argv[4], "rb").read(), int(sys.argv[5]), sys.argv[6]
    at_k = [2, 5] if kind == "placed" else list(range(1, R))
    total = len(src) + len(at_k) * G
    step = -(-total // R)
    d = bytearray()
    used = 0
    for k in at_k:
        end = k * step + 10 + seed          # the run ends here (text position), a sampled position lies inside it
        take = end - G - len(d)
        assert take >= 0, (k, take)
        d += src[used:used + take]; used += take
        d += bytes(G)
    d += src[used:]
    assert len(d) == total, (len(d), total)
    out(o, bytes(d))
elif kind == "period":
    P, n, seed, o = int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
    w = random.Random(seed).randbytes(P)
    out(o, (w * (n // P + 1))[:n])
elif kind == "pmod":
    P, n, o = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    w = bytes((i * 7) % 256 for i in range(P)) if P < 256 else bytes(range(256))
    out(o, (w * (n // P + 1))[:n])
elif kind == "runsk":
    K, G, src, n, o = int(sys.argv[2]), int(sys.argv[3]), open(sys.argv[4], "rb").read(), int(sys.argv[5]), sys.argv[6]
    filler = (n - K * (G + 1)) // K
    assert filler > 0
    d = bytearray()
    used = 0
    for i in range(K):
        d += b"a" * G + bytes([ord("b") + i])
        d += src[used:used + filler]; used += filler
    d += src[used:used + (n - len(d))]
    assert len(d) == n, (len(d), n)
    out(o, bytes(d))
else:
    sys.exit("kind?")

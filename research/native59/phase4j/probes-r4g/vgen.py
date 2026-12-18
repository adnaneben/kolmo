# CLAUDE 2026-12-18 (lane R4G): copy, unchanged below this line, of verify-r4f/gen.py (branch claude/p4j-r4f-verify,
# aab6540d), the R4F verifier's generator; used by p7check.sh for the verifier's P7 and P3 inputs. Test only.
# CLAUDE 2026-12-18 (R4F verification): inputs of my own design for the copy prefilter's keep/drop decision and the
# frame's thresholds. Test only; every input is built from corpus files (webster, akiyo, x-ray) and a seeded PRNG.
#   python3 -I gen.py late N F EVERY OUT   first F (fraction) of the input: webster in 4 KiB pieces, every EVERY-th
#                                           piece a copy of the previous one (EVERY = 0: no repeat at all); the rest:
#                                           the prefix again from its start (cyclic). F = 0.99 = repeats only in the
#                                           last 1%.
#   python3 -I gen.py mid N F EVERY OUT    like late, but the repeated part is a copy of the prefix's LAST bytes
#                                           (distance F*n/2) - long copies at a short distance.
#   python3 -I gen.py tail N EVERY OUT     whole input p1-like (EVERY) except that the last 1% repeats the first 1%.
#   python3 -I gen.py hex N OUT            P7 case: first half webster lines; second half the same lines, each
#                                           followed by a 40-hex-digit hash (halves related by content, not by their
#                                           byte histograms).
#   python3 -I gen.py fqfa N OUT           P7 case: first half fastq, second half the same reads as FASTA.
#   python3 -I gen.py csvjson N OUT        P7 case: first half CSV records, second half the same records as JSON.
#   python3 -I gen.py sig N AMP OUT       smooth 16-bit signal plus noise of amplitude AMP (P3 trial-cap case).
#   python3 -I gen.py mixq N OUT           blocks of 16 KiB alternating x-ray and webster (sample chunk placement).
import sys, random, struct, math
C = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus/"
P = 4096

def pieces(q, every, src, at):
    buf = bytearray(); prev = b""
    while len(buf) < q:
        k = len(buf) // P
        if every and k % every == every - 1 and prev:
            piece = prev
        else:
            piece = src[at:at + P]; at += P
            if at + P > len(src): at = 0
        buf += piece; prev = piece
    return bytes(buf[:q])

kind = sys.argv[1]
if kind in ("late", "mid"):
    n, f, every, out = int(sys.argv[2]), float(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
    src = open(C + "webster", "rb").read()
    q = max(1, int(n * f))
    pre = pieces(q, every, src, 1 << 20)
    rest = n - q
    if kind == "late":
        tail = (pre * (rest // q + 1))[:rest]
    else:
        d = max(64, q // 2)
        seg = pre[q - d:]
        tail = (seg * (rest // len(seg) + 1))[:rest]
    data = pre + tail
elif kind == "tail":
    n, every, out = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    src = open(C + "webster", "rb").read()
    k = n // 100
    body = pieces(n - k, every, src, 1 << 20)
    data = body + body[:k]
elif kind == "hex":
    n, out = int(sys.argv[2]), sys.argv[3]
    src = open(C + "webster", "rb").read()
    lines = src.split(b"\n")
    rnd = random.Random(20261218)
    a = bytearray(); i = 0
    while len(a) < n // 2:
        a += lines[i % len(lines)] + b"\n"; i += 1
    a = a[:n // 2]
    b = bytearray()
    for ln in bytes(a).split(b"\n"):
        if len(b) >= n - n // 2: break
        b += ln + b" " + ("%040x" % rnd.getrandbits(160)).encode() + b"\n"
    data = bytes(a) + bytes(b[:n - n // 2])
elif kind == "fqfa":
    # P7 case, natural shape (a tar of reads.fastq and reads.fasta): first half the fastq file, second half the same
    # reads as FASTA (header and sequence lines, no quality lines; the reads from the first one on, cycled)
    n, out = int(sys.argv[2]), sys.argv[3]
    fq = open(C + "SRR835775.fastq", "rb").read()
    a = fq[:n // 2]
    ls = fq.split(b"\n"); b = bytearray(); i = 0
    while len(b) < n - n // 2:
        b += b">" + ls[i][1:] + b"\n" + ls[i + 1] + b"\n"; i = (i + 4) % (len(ls) // 4 * 4 - 4)
    data = a + bytes(b[:n - n // 2])
elif kind == "csvjson":
    # P7 case, natural shape: first half CSV records (energy_test.csv, cycled), second half the same records as JSON
    # lines {"col": "value", ...}
    n, out = int(sys.argv[2]), sys.argv[3]
    ls = open(C + "energy_test.csv", "rb").read().split(b"\n")
    hdr = ls[0].split(b","); recs = [l for l in ls[1:] if l]
    a = bytearray(); i = 0
    while len(a) < n // 2:
        a += recs[i % len(recs)] + b"\n"; i += 1
    b = bytearray(); i = 0
    while len(b) < n - n // 2:
        f = recs[i % len(recs)].split(b",")
        b += b"{" + b", ".join(b'"' + h + b'": "' + v + b'"' for h, v in zip(hdr, f)) + b"}\n"; i += 1
    data = bytes(a[:n // 2]) + bytes(b[:n - n // 2])
elif kind == "sig":
    n, amp, out = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    rnd = random.Random(7)
    m = n // 2
    v = [int(8000 * math.sin(i / 300.0) + 3000 * math.sin(i / 37.0) + rnd.randint(-amp, amp)) for i in range(m)]
    data = struct.pack("<%dh" % m, *v) + b"\0" * (n - 2 * m)
elif kind == "mixq":
    n, out = int(sys.argv[2]), sys.argv[3]
    a = open(C + "x-ray", "rb").read(); w = open(C + "webster", "rb").read()
    buf = bytearray(); k = 0
    while len(buf) < n:
        s = a if k % 2 == 0 else w
        o = (k // 2) * 16384 % (len(s) - 16384)
        buf += s[o:o + 16384]; k += 1
    data = bytes(buf[:n])
else:
    sys.exit("unknown kind")
assert len(data) == n, (len(data), n)
open(out, "wb").write(data)

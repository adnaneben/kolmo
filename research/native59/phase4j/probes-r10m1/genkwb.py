#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code. Whole KWB1 files of BASE and NEW on generated inputs of lane SC's
# size classes (probes-sc/sc_crc_test.c's "gen" set, as files through the command line): 0-17, 63-65, 255, 256, 300
# bytes; 4 KiB +-1; SC_MIN = 64 KiB -64 / -9 / -8 / -1 / +0 / +1 / +7 / +8 / +9 / +63 / +64; 96 KiB; 128 KiB +-1; the
# CRC thread's CRC_PAR = 1 MiB -1 / +0 / +1; 3 MiB + 5 (a payload of 1 MiB or more: the decoder's release path); and 6
# seeded random lengths up to 1 MiB. Contents alternate by size among SC's four kinds: random (stored-like and RAW
# blocks), text (from a panel file at a seeded offset), runs (random run lengths 1-300 of random bytes) and half text half
# random. For every input, policy and thread count: BASE c and NEW c must write identical files (cmp); BASE d and NEW d
# must both decode the file exactly at the same thread count. Policies 7-12 at THREADS (default 1 2 4 8 16); policies 0-6
# (P4B1 frames: pack_limited()'s own check statement) at 1 and 4 threads. Inputs live in TMP and are deleted at the end.
#   python3 -I genkwb.py BASE NEW TMP OUT.tsv
import os, random, subprocess, sys, filecmp
base, new, tmp, out = sys.argv[1:5]
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
QW = V + "evidence/quiet-window.log"
THREADS = [int(t) for t in os.environ.get("THREADS", "1 2 4 8 16").split()]
os.makedirs(tmp, exist_ok=True)
TXT = open(V + "corpus/webster", "rb").read()
K, M = 1 << 10, 1 << 20
sizes = list(range(0, 18)) + [63, 64, 65, 255, 256, 300, 4 * K - 1, 4 * K, 4 * K + 1]
sizes += [64 * K + d for d in (-64, -9, -8, -1, 0, 1, 7, 8, 9, 63, 64)]
sizes += [96 * K, 128 * K - 1, 128 * K, 128 * K + 1, M - 1, M, M + 1, 3 * M + 5]
r0 = random.Random(20261228)
sizes += [r0.randrange(1, M) for _ in range(6)]


def fill(n, kind, seed):
    r = random.Random(seed)
    if kind == 0: return r.randbytes(n)
    if kind == 1:
        at = r.randrange(len(TXT) - n) if n < len(TXT) else 0
        return (TXT[at:at + n] * (n // len(TXT) + 1))[:n]
    if kind == 2:
        b = bytearray()
        while len(b) < n: b += bytes([r.randrange(256)]) * r.randrange(1, 301)
        return bytes(b[:n])
    h = n // 2
    at = r.randrange(len(TXT) - h) if h < len(TXT) else 0
    return TXT[at:at + h] + r.randbytes(n - h)


def run(binary, mode, i, o, pol, t):
    env = dict(os.environ, KW_POLICY=str(pol), KW_THREADS=str(t))
    return subprocess.run(["nice", "-n", "10", binary, mode, i, o], env=env, stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL).returncode


f = open(out, "a")
cases = fails = 0
for si, n in enumerate(sizes):
    while not open(QW).read().rstrip("\n").split("\n")[-1].count(" end "):
        import time; time.sleep(120)
    kind = si % 4
    x = os.path.join(tmp, "in")
    open(x, "wb").write(fill(n, kind, 1000 + si))
    for pol in range(13):
        for t in (THREADS if pol >= 7 else [1, 4]):
            b, w = os.path.join(tmp, "b.kwb"), os.path.join(tmp, "n.kwb")
            rb, rn = run(base, "c", x, b, pol, t), run(new, "c", x, w, pol, t)
            same = rb == 0 and rn == 0 and filecmp.cmp(b, w, shallow=False)
            ok = same
            if same:
                for binary in (base, new):
                    o = os.path.join(tmp, "o")
                    if run(binary, "d", w, o, pol, t) != 0 or not filecmp.cmp(x, o, shallow=False): ok = False
            cases += 1
            if not ok: fails += 1
            f.write("%d\t%d\t%d\t%d\t%s\t%s\t%d\n" % (n, kind, pol, t, "same" if same else "DIFF", "ok" if ok else "FAIL",
                                                     os.path.getsize(w) if rn == 0 else -1))
            for p in (b, w, os.path.join(tmp, "o")):
                if os.path.exists(p): os.unlink(p)
    f.flush()
    os.unlink(x)
os.rmdir(tmp)
print("GENKWB %s: %d cases, %d inputs, failures %d" % ("ALL SAME" if not fails else "FAIL", cases, len(sizes), fails))
sys.exit(1 if fails else 0)

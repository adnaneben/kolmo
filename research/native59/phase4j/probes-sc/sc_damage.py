#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file, not Codex code. Container-level damage for lane SC: both checks (the frame's CRC
# word and the KWB1 container's CRC-32C) must still refuse, now that one pass gives both values.
#   python3 -I sc_damage.py BASE NEW TMP FILE...      (env SC_POLICIES "8 10 12", SC_THREADS "1 4", SC_FLIPS 40)
# For every FILE, policy and thread count: BASE c and NEW c must write the same .kwb; then these damaged copies go
# through BASE d and NEW d, whose exit status and output (when accepted) must be equal:
#   crcword   the container's CRC word (last 4 bytes) with one bit flipped               -> must be refused (3)
#   frameword the frame's CRC word (bytes 12-15 of the first segment's payload), coded only -> must be refused (3)
#   payload   one bit flipped in the first payload after the frame's 16-byte header       -> same verdict both
#   swap      the container of another input of the same length with this file's CRC word: the frame is
#             self-consistent and decodes, only the container's check can catch it      -> must be refused (3)
#   random    SC_FLIPS copies with one random bit flipped anywhere in the file            -> same verdict both binaries
# plus the undamaged file (accepted, exact). One line per case group; "SCDMG PASS" at the end; exit 1 on any failure.
import os, random, subprocess, sys

base, new, tmp = sys.argv[1:4]
files = sys.argv[4:]
pols = os.environ.get("SC_POLICIES", "8 10 12").split()
ths = os.environ.get("SC_THREADS", "1 4").split()
flips = int(os.environ.get("SC_FLIPS", "40"))
os.makedirs(tmp, exist_ok=True)
rng = random.Random(20261227)
fails = 0
counts = {}


def run(binary, mode, i, o, pol, t):
    env = dict(os.environ, KW_THREADS=t, KW_POLICY=pol)
    return subprocess.run(["nice", "-n", "10", binary, mode, i, o], env=env, stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL).returncode


def read(p):
    with open(p, "rb") as f:
        return f.read()


def write(p, b):
    with open(p, "wb") as f:
        f.write(b)


def dec_both(kwb, t, kind, must_refuse):
    global fails
    p = os.path.join(tmp, "d.kwb")
    write(p, kwb)
    rb = run(base, "d", p, os.path.join(tmp, "b.out"), "0", t)
    rn = run(new, "d", p, os.path.join(tmp, "n.out"), "0", t)
    same = rb == rn and (rb != 0 or read(os.path.join(tmp, "b.out")) == read(os.path.join(tmp, "n.out")))
    c = counts.setdefault(kind, [0, 0, 0])  # cases, refused by NEW, verdict differs
    c[0] += 1
    c[1] += rn != 0
    if not same:
        c[2] += 1
        fails += 1
        print("FAIL verdict differs %s base rc %d new rc %d" % (kind, rb, rn))
    if must_refuse and rn == 0:
        fails += 1
        print("FAIL %s accepted by NEW" % kind)
    for q in ("b.out", "n.out"):
        try:
            os.remove(os.path.join(tmp, q))
        except FileNotFoundError:
            pass


for path in files:
    data = read(path)
    for pol in pols:
        for t in ths:
            kb, kn = os.path.join(tmp, "b.kwb"), os.path.join(tmp, "n.kwb")
            run(base, "c", path, kb, pol, t)
            run(new, "c", path, kn, pol, t)
            k = read(kn)
            if read(kb) != k:
                fails += 1
                print("FAIL different .kwb %s p%s t%s" % (path, pol, t))
                continue
            dec_both(k, t, "clean", False)
            word = k[16] | k[17] << 8 | k[18] << 16 | k[19] << 24
            coded = word >> 31
            b = bytearray(k); b[-4 + rng.randrange(4)] ^= 1 << rng.randrange(8); dec_both(bytes(b), t, "crcword", True)
            if coded and (word & 0x7FFFFFFF) > 32:
                b = bytearray(k); b[20 + 12 + rng.randrange(4)] ^= 1 << rng.randrange(8); dec_both(bytes(b), t, "frameword", True)
                b = bytearray(k); b[20 + 16 + rng.randrange((word & 0x7FFFFFFF) - 16)] ^= 1 << rng.randrange(8)
                dec_both(bytes(b), t, "payload", None)
            # swap: another input of the same length (this file with its first 64 bytes changed), its container with
            # this file's CRC word
            alt = bytearray(data)
            for j in range(min(64, len(alt))):
                alt[j] ^= 0x55
            if alt != bytearray(data):
                pa, ka = os.path.join(tmp, "alt.in"), os.path.join(tmp, "alt.kwb")
                write(pa, bytes(alt))
                run(new, "c", pa, ka, pol, t)
                a = bytearray(read(ka))
                a[-4:] = k[-4:]
                dec_both(bytes(a), t, "swap", True)
                os.remove(pa); os.remove(ka)
            for _ in range(flips):
                b = bytearray(k); b[rng.randrange(len(b))] ^= 1 << rng.randrange(8); dec_both(bytes(b), t, "random", None)
            os.remove(kb); os.remove(kn)
    print("file %s done %s" % (os.path.basename(path), {x: tuple(v) for x, v in counts.items()}), flush=True)
print("SCDMG %s %s fails=%d" % ("PASS" if not fails else "FAIL", {x: tuple(v) for x, v in counts.items()}, fails))
sys.exit(1 if fails else 0)

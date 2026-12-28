#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, analysis only. Reads feat4's dumps (one per input of the tuning sets) and
# logs/oracle3.tsv, computes candidate signals of lite's split guard, version 3, and prints them per input with the
# split's cost r (split bytes / keep bytes - 1).
#   python3 -I ana4.py DUMPDIR [NAME_SUBSTRINGS...]
import sys, os, struct, array
HERE = os.path.dirname(os.path.abspath(__file__))
D = sys.argv[1]; SEL = sys.argv[2:]
O = {}
for l in open(HERE + "/logs/oracle3.tsv"):
    c = l.rstrip("\n").split("\t")
    k = (c[0], c[1]); t = int(c[3])
    sf = list(map(int, c[4:9])); r5 = list(map(int, c[9:14]))
    O.setdefault(k, {"T": {}, "rf": c[14], "r6": c[15]})["T"][t] = (sf, r5)
K, W = 2048, 32

def load(path):
    b = open(path, "rb").read()
    n, h, k, w = struct.unpack("<4I", b[:16]); p = 16
    pos = array.array("I"); pos.frombytes(b[p:p + 4 * K]); p += 4 * K
    wt = array.array("I"); wt.frombytes(b[p:p + 4 * K]); p += 4 * K
    P = K * W
    own = b[p:p + P]; p += P; fst = b[p:p + P]; p += P; o8 = b[p:p + P]; p += P; f8 = b[p:p + P]; p += P
    s8 = None
    if len(b) - p > 108: s8 = b[p:p + P]; p += P   # feat4 with the single-entry 8-gram variant
    tc = [struct.unpack("<9I", b[p + 36 * i:p + 36 * i + 36]) for i in range(3)]
    return dict(n=n, h=h, pos=pos, wt=wt, own=own, fst=fst, o8=o8, f8=f8, s8=s8, tc=tc)

def costf(l, c=16.0, pw=2.0):
    return 1.0 if l <= 16 else min(1.0, (c / l) ** pw)

def sig(d, c=16.0, pw=2.0, ht=False, uniform=False, minlen=17):
    """(two - one) / one: lane G2's rule-1 estimate with options: c, pw (a repeat of l bytes costs min(1, (c/l)^pw) of
    a literal), ht (Horvitz-Thompson: a found repeat shorter than 43 bytes stands for 32/(l-11) repeats, since the
    scan finds one of 12+d bytes with probability (d+1)/32), uniform (every literal costs 1, not 2^(H0-5)), minlen
    (shorter repeats count as literals)."""
    one = two = 0.0
    own, fst, wt, pos, h = d["own"], d["fst"], d["wt"], d["pos"], d["h"]
    for k in range(K):
        lw = 1.0 if uniform else wt[k] / 1024.0
        second = pos[k] >= h
        for w in range(W):
            i = k * W + w; o = own[i]; f = fst[i]
            def sav(l):
                if l < minlen: return 0.0
                s = 1.0 - min(1.0, (c / l) ** pw)
                if ht and l < 43: s = min(1.0, s * 32.0 / max(1, l - 11))
                return s
            so = sav(o); two += lw * (1 - so)
            sf_ = sav(f) if second else 0.0
            one += lw * (1 - max(so, sf_))
    return two / one - 1

def gram8(d):
    o8, f8, pos, h = d["o8"], d["f8"], d["pos"], d["h"]
    Fo = Of = Fs = Os = Aown = 0
    for k in range(K):
        second = pos[k] >= h
        for w in range(W):
            i = k * W + w
            if second:
                Fs += f8[i]; Os += o8[i]
                if f8[i] and not o8[i]: Fo += 1
                if o8[i] and not f8[i]: Of += 1
            else:
                Aown += o8[i]
    return Fo, Of, Fs, Os, Aown

def gram8s(d):
    """the single-entry variant: B positions with a FIRST hit and no OWN hit, and the reverse"""
    s8, pos, h = d["s8"], d["pos"], d["h"]
    Fo = Of = 0
    if s8 is None: return 0, 0
    for k in range(K):
        if pos[k] < h: continue
        for w in range(W):
            v = s8[k * W + w]
            Fo += v == 2; Of += v == 1
    return Fo, Of

import json
CACHE = os.environ.get("CACHE")
cache = json.load(open(CACHE)) if CACHE and os.path.exists(CACHE) else {}
VARS = {"est": {}, "u": dict(uniform=True), "ht": dict(ht=True), "uht": dict(ht=True, uniform=True),
        "ht13c10": dict(ht=True, minlen=13, c=10.0), "ht13c12": dict(ht=True, minlen=13, c=12.0),
        "uht13c12": dict(ht=True, minlen=13, c=12.0, uniform=True), "ht13c8": dict(ht=True, minlen=13, c=8.0)}
rows = []
for fn in sorted(os.listdir(D)):
    s, _, rest = fn.partition("_")
    nm = rest[:-4]
    key = None
    for k in O:
        if k[0] == s and k[1].replace(":", "_").replace("/", "_") == nm: key = k
    if key is None: continue
    if SEL and not any(x in key[1] for x in SEL): continue
    d = load(os.path.join(D, fn))
    o = O[key]; sf1, r51 = o["T"][1]; r = r51[0] / sf1[0] - 1
    tw, ta, tb = d["tc"]
    md = (tw[0], tw[1]) != (ta[0], ta[1]) or (tw[0], tw[1]) != (tb[0], tb[1])
    ck = key[0] + "|" + key[1]
    if ck not in cache:
        cache[ck] = {v: sig(d, **a) for v, a in VARS.items()}
        cache[ck]["g8"] = gram8(d); cache[ck]["tc"] = d["tc"]; cache[ck]["g8s"] = gram8s(d)
    e = cache[ck]
    print("%-5s %-36s r=%+7.2f%% md=%d %s" % (key[0], key[1][:36], 100 * r, md,
          " ".join("%s=%.4f" % (v, e[v]) for v in VARS)), flush=True)
if CACHE: json.dump(cache, open(CACHE, "w"))

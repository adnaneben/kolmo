#!/usr/bin/env python3
"""Cross-check of the baseline vectors with the independent Python decoder of FORMAT.md section 22.

usage: python3 tests/independence/check_vectors.py VECTORS_FILE DUMP_DIR

1. Every small example of the vector file (hex= fields) is decoded with tests/bwt_reference.py: BWT bytes are
   inverted (FORMAT 22.6), QLFC streams decoded (22.4-22.5), LZP streams decoded (22.7), and each must give the
   recorded input (for QLFC over the BWT: the recorded BWT bytes).
2. Every codec 18 and LZP stream that `build/indep-conform --dump DUMP_DIR` wrote (the small vector inputs, written
   by whichever implementation the harness was built with) is decoded the same way and compared with the input.

This ties the black-box vectors of the current implementation to the written format description, so the baseline
does not rest on the reference implementation alone. With a redesigned codec 18 (BASELINE.md part 9) step 2 applies
only while the dumped streams still use the section-22 layout; it is skipped when DUMP_DIR has no manifest.
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import bwt_reference as B  # noqa: E402


def fields(line):
    parts = line.split()
    return parts[0], parts[1], dict(p.split("=", 1) for p in parts[2:] if "=" in p)


def main():
    vec, dump = sys.argv[1], sys.argv[2]
    inputs, bwts, checked, bad = {}, {}, 0, []
    for line in open(vec):
        if line.startswith("#") or not line.strip(): continue
        kind, spec, f = fields(line)
        h = f.get("hex")
        if kind == "input" and h is not None: inputs[spec] = bytes.fromhex(h)
        if spec not in inputs or h is None or int(f.get("rc", "1")) <= 0: continue
        t = inputs[spec]
        try:
            if kind == "bwt":
                u = bytes.fromhex(h); bwts[spec] = u
                if len(t) >= 1: got = B.unbwt(u, int(f["index"]))
                else: got = b""
                if got != t: bad.append("bwt %s r=%s" % (spec, f["r"]))
                checked += 1
            elif kind == "lzp":
                got = B.lzp(bytes.fromhex(h), len(t), int(f["h"]), int(f["m"]))
                if got != t: bad.append("lzp %s" % spec)
                checked += 1
            elif kind == "qlfc":
                want = bwts.get(spec) if f["src"] == "bwt" else t
                got = B.qlfc(bytes.fromhex(h), len(t), f["coder"] == "2")
                if got != want: bad.append("qlfc %s" % spec)
                checked += 1
            elif kind == "c18":
                if B.bwt_stream(bytes.fromhex(h), len(t)) != t: bad.append("c18 %s" % spec)
                checked += 1
        except B.Corrupt as e:
            bad.append("%s %s: refused (%s)" % (kind, spec, e))
    man = os.path.join(dump, "manifest.txt")
    streams = 0
    if os.path.exists(man):
        for line in open(man):
            p = line.split()
            data = open(os.path.join(dump, p[1]), "rb").read(); t = open(os.path.join(dump, p[2]), "rb").read()
            try:
                got = B.bwt_stream(data, int(p[3])) if p[0] == "c18" else B.lzp(data, int(p[3]), int(p[4]), int(p[5]))
                if got != t: bad.append("%s %s: decodes to other bytes" % (p[0], p[1]))
            except B.Corrupt as e:
                bad.append("%s %s: refused (%s)" % (p[0], p[1], e))
            streams += 1
    for b in bad[:30]: print("FAIL:", b)
    print("check_vectors: %d hex examples and %d dumped streams decoded by tests/bwt_reference.py, %d failures"
          % (checked, streams, len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

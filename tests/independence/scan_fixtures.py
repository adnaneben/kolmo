#!/usr/bin/env python3
"""Lists every stored frame that contains codec 5 or codec 18 (docs/independence/BASELINE.md part 8).

usage: python3 tests/independence/scan_fixtures.py [--markdown] [DIR ...]   (default: tests fuzz/corpus)

Walks every *.kolmo file (CZN1 frames and CZNS streams) with the container walk of tests/coder_reference.py and
reports, per file, the codec-5 and codec-18 uses: as a block, as a graph leaf (codec 12), inside a whole-frame
wrapper (20, 53, 54, 57, 58), and inside the sub-leaves of PLANES (21) and ZRUN (23) leaves. These fixtures become
rejection tests when codecs 5 and 18 retire. This is a structural inventory, not decoder validation. Files that
do not parse (the fuzz corpus holds mutated frames on purpose) are counted, not listed.
"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import coder_reference as R  # noqa: E402
import format_reference as F  # noqa: E402

TARGET = (5, 18)


def uv(p, i):
    v, s = 0, 0
    while True:
        b = p[i]; i += 1; v |= (b & 127) << s; s += 7
        if b < 128: return v, i


def sub_leaves(cc, z):
    """codec ids inside a PLANES (21) or ZRUN (23) leaf payload, best effort"""
    out = []
    try:
        if cc == 21:
            np_, i = z[0], 1
            for _ in range(np_):
                c = z[i]; i += 1; ln, i = uv(z, i); out.append(c); i += ln
        elif cc == 23:
            k, i = uv(z, 0); c1 = z[i]; i += 1; rl, i = uv(z, i); rz, i = uv(z, i); i += rz
            out += [c1, z[i]]
    except (IndexError, struct.error):
        pass
    return out


def scan_frame(g, hits, depth=0):
    for raw, ck, codec, tflag, pay, r0 in R.blocks_of(g):
        if codec in TARGET: hits.append(("block" if depth == 0 else "nested block", codec, raw))
        if codec == 12:
            try:
                for sid, cc, rl, z in R.graph_leaves(pay[4:]):
                    if cc in TARGET: hits.append(("graph leaf", cc, rl))
                    for sc in sub_leaves(cc, z):
                        if sc in TARGET: hits.append(("sub-leaf of %d" % cc, sc, rl))
            except (R.Corrupt, IndexError, struct.error):
                hits.append(("graph not parsed", -1, raw))
        if codec in F.WHOLE:
            # FORMAT §§7.3, 7.5–7.8, 27. The plan precedes the nested frame.
            # Only fonts can contain several, and none can wrap another.
            R.need(depth == 0 and F.r32(g, 20) == 1, "invalid whole-frame placement")
            pos = 4
            for _ in range(24 if codec == 54 else 1):
                R.need(pay[pos:pos + 5] == b"CZN1\x0c", "expected nested v12 frame")
                end = pos + F.frame_extent(pay, pos)
                scan_frame(pay[pos:end], hits, 1)
                pos = end
                if pos == len(pay): break
            R.need(pos == len(pay), "trailing nested payload")


def main():
    args = sys.argv[1:]; md = args[:1] == ["--markdown"]
    if md: args = args[1:]
    roots = args or ["tests", "fuzz/corpus"]
    rows, unparsed, total = [], 0, 0
    for root in roots:
        for d, _, files in os.walk(root):
            for f in sorted(files):
                if not f.endswith(".kolmo"): continue
                path = os.path.join(d, f); total += 1
                data = open(path, "rb").read(); hits = []
                try:
                    for g in R.frames_of(data):
                        scan_frame(g, hits)
                except (F.Bad, R.Corrupt, IndexError, struct.error):
                    unparsed += 1; continue
                hits = [h for h in hits if h[1] in TARGET]
                if hits: rows.append((path, hits))
    for path, hits in sorted(rows):
        kinds = {}
        for where, c, _ in hits: kinds[(where, c)] = kinds.get((where, c), 0) + 1
        desc = ", ".join("%d x codec %d %s" % (k, c, w) for (w, c), k in sorted(kinds.items()))
        print(("| `%s` | %s |" if md else "%s: %s") % (path, desc))
    print("%s%d of %d frame files contain codec 5 or 18 (%d did not parse: mutated fuzz inputs)" % ("\n" if md else "", len(rows), total, unparsed))


if __name__ == "__main__":
    main()

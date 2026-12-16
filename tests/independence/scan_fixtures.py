#!/usr/bin/env python3
"""Lists the stored frames that contain codec 5 or codec 18 (docs/independence/BASELINE.md part 8).

usage: python3 tests/independence/scan_fixtures.py [--markdown] [--all] [DIR ...]

Scope. By default the scan reads the *.kolmo files (CZN1 frames and CZNS streams) under tests/ and fuzz/corpus/:
the fixtures that the test suites and the fuzz targets read. It does not read archived fuzz campaigns
(fuzz/campaign3/corpus/, fuzz/campaign3/slow_units/), benchmark inputs, or frames stored without the .kolmo
suffix. --all reads every regular file under the given directories (default: the repository, without .git and
the build outputs build/, target/ and node_modules/) whose first four bytes are CZN1 or CZNS, whatever its name.
Use it before relying on the inventory as complete.

For each file the scan reports the codec-5 and codec-18 uses: as a block, as a graph leaf (codec 12), inside a
whole-frame wrapper (20, 53, 54, 57, 58), and inside the sub-leaves of PLANES (21) and ZRUN (23) leaves, with the
container walk of tests/coder_reference.py. These fixtures become rejection tests when codecs 5 and 18 retire.
This is a structural inventory, not decoder validation. A file that does not parse is counted as unparsed and not
listed. A file whose graph or leaf sub-codecs do not parse is also counted as unparsed, because its inventory may
be incomplete, and the hits found in the rest of it are still listed. The fuzz corpus holds mutated frames on
purpose. Under tests/ the unparsed count must be zero.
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
    """codec ids inside a PLANES (21) or ZRUN (23) leaf payload; raises IndexError when it does not parse"""
    out = []
    if cc == 21:
        np_, i = z[0], 1
        for _ in range(np_):
            c = z[i]; i += 1; ln, i = uv(z, i); out.append(c); i += ln
    elif cc == 23:
        k, i = uv(z, 0); c1 = z[i]; i += 1; rl, i = uv(z, i); rz, i = uv(z, i); i += rz
        out += [c1, z[i]]
    return out


UNPARSED = -1  # codec value of a hit that marks part of a frame the walk could not read


def scan_frame(g, hits, depth=0):
    for raw, ck, codec, tflag, pay, r0 in R.blocks_of(g):
        if codec in TARGET: hits.append(("block" if depth == 0 else "nested block", codec, raw))
        if codec == 12:
            try:
                for sid, cc, rl, z in R.graph_leaves(pay[4:]):
                    if cc in TARGET: hits.append(("graph leaf", cc, rl))
                    try:
                        subs = sub_leaves(cc, z)
                    except (IndexError, OverflowError, ValueError, struct.error):
                        hits.append(("sub-leaves of %d not parsed" % cc, UNPARSED, rl)); continue
                    for sc in subs:
                        if sc in TARGET: hits.append(("sub-leaf of %d" % cc, sc, rl))
            except (R.Corrupt, IndexError, OverflowError, ValueError, struct.error):
                hits.append(("graph not parsed", UNPARSED, raw))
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


SKIP = (".git", "build", "target", "node_modules")  # --all: version control and build outputs


def candidates(roots, everything):
    """(path, bytes) of each file in scope, in a stable order"""
    for root in roots:
        for d, dirs, files in os.walk(root):
            dirs[:] = sorted(x for x in dirs if not (everything and x in SKIP))
            for f in sorted(files):
                path = os.path.join(d, f)
                if everything:
                    if not os.path.isfile(path) or os.path.islink(path): continue
                    with open(path, "rb") as h:
                        if h.read(4) not in (b"CZN1", b"CZNS"): continue
                elif not f.endswith(".kolmo"):
                    continue
                with open(path, "rb") as h:
                    yield path, h.read()


def scan(roots, everything=False):
    """(rows, unparsed, total): files with codec 5/18 hits, files not fully parsed, files read"""
    rows, unparsed, total = [], [], 0
    for path, data in candidates(roots, everything):
        total += 1; hits = []
        try:
            for g in R.frames_of(data):
                scan_frame(g, hits)
        except (F.Bad, R.Corrupt, IndexError, OverflowError, ValueError, struct.error):
            unparsed.append(path); continue
        if any(h[1] == UNPARSED for h in hits): unparsed.append(path)
        hits = [h for h in hits if h[1] in TARGET]
        if hits: rows.append((path, hits))
    return rows, unparsed, total


def main():
    args = sys.argv[1:]
    md = "--markdown" in args
    everything = "--all" in args
    args = [a for a in args if a not in ("--markdown", "--all")]
    roots = args or (["."] if everything else ["tests", "fuzz/corpus"])
    rows, unparsed, total = scan(roots, everything)
    for path, hits in sorted(rows):
        kinds = {}
        for where, c, _ in hits: kinds[(where, c)] = kinds.get((where, c), 0) + 1
        desc = ", ".join("%d x codec %d %s" % (k, c, w) for (w, c), k in sorted(kinds.items()))
        print(("| `%s` | %s |" if md else "%s: %s") % (path, desc))
    print("%s%d of %d frame files contain codec 5 or 18 (%d not fully parsed%s)" % (
        "\n" if md else "", len(rows), total, len(unparsed), "" if everything else ": mutated fuzz inputs"))


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# CLAUDE 2026-12-25 (lane R7): copy of probes-r6/fncmp.py; addition: trailing alignment padding (nop / udf / .long
# words at a function's end, which lane DR's 64-byte aligned decoders put before the next function) is dropped, as
# lane DR's probes-dr/fncmp2.sh does.
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. Function-level machine-code comparison of two builds of the
# command line: `otool -tV` of each, cut at the symbol labels, addresses and literal hex operands normalised (they move
# when any other function changes size). Prints, per function, "same" or "DIFF" (and functions present in one only).
#   python3 -I fncmp.py A B [FUNC...]     (FUNC: only these, e.g. the decoder's functions)
import os, re, subprocess, sys
def funcs(path):
    out = subprocess.run(["otool", "-tV", path], capture_output=True, text=True, check=True).stdout.split("\n")[2:]
    f, cur = {}, None
    for l in out:
        if l.endswith(":") and not l.startswith("\t") and not l.startswith(" ") and not re.match(r"^[0-9a-f]+\s", l):
            cur = l[:-1].lstrip("_"); f[cur] = []; continue
        if cur is None or not l.strip(): continue
        l = re.sub(r"^[0-9a-f]+\s+", "", l)            # address column
        l = re.sub(r"0x[0-9a-f]+", "X", l)              # addresses, page offsets, literals
        if l.startswith("adrp"): l = re.sub(r",\s*-?[0-9]+", ", N", l)   # page deltas move with the layout
        l = re.sub(r", #X\]", "]", l)                  # a page offset of 0 is printed as [xN], others as [xN, #off]
        f[cur].append(l)
    for k in f:
        while f[k] and (f[k][-1].strip().startswith(('nop', 'udf', '.long'))): f[k].pop()
    return f
a, b = funcs(sys.argv[1]), funcs(sys.argv[2])
only = sys.argv[3:]
names = only if only else sorted(set(a) | set(b))
nd = 0
for n in names:
    if n not in a or n not in b: print("ONLY-%s %s" % ("B" if n not in a else "A", n)); nd += 1; continue
    s = a[n] == b[n]; nd += not s
    print("%s %s (%d lines)" % ("same" if s else "DIFF", n, len(a[n])))
    if not s and os.environ.get("FNCMP_SHOW"):
        for x, y in zip(a[n], b[n]):
            if x != y: print("   A: %s\n   B: %s" % (x, y)); break
print("FNCMP %d functions, %d differ or missing" % (len(names), nd))

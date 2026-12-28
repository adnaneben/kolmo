#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, test only. Materialises the held-out set (heldgen.py) in scratch for the
# differential, after the guard is frozen: generates every input, checks its SHA-256 against the committed
# heldout.sha256 (fails on any difference), keeps the files and prints a list "held:NAME TAB path" (g2diff.py list:).
#   python3 -I heldmat.py DIR > held.lst        JOBS (4)
import os, sys, hashlib, subprocess
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__))
W = sys.argv[1]
os.makedirs(W, exist_ok=True)
GEN = os.path.join(HERE, "heldgen.py")
want = {l.split()[1]: (l.split()[0], int(l.split()[2])) for l in open(os.path.join(HERE, "heldout.sha256")) if l.strip()}

def one(nm):
    f = os.path.join(W, nm)
    if not os.path.exists(f):
        subprocess.run([sys.executable, "-I", GEN, nm, f], check=True)
    h = hashlib.sha256()
    with open(f, "rb") as fp:
        for b in iter(lambda: fp.read(1 << 22), b""): h.update(b)
    if (h.hexdigest(), os.path.getsize(f)) != want[nm]:
        raise SystemExit("DIGEST MISMATCH " + nm)
    return "held:%s\t%s" % (nm, f)

with ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as ex:
    rows = list(ex.map(one, sorted(want)))
print("\n".join(rows))
print("HELD-OUT MATERIALISED, %d DIGESTS MATCH" % len(rows), file=sys.stderr)

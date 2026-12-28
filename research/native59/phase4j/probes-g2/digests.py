#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, test only. Writes the SHA-256 digest of every held-out input (heldgen.py) to
# heldout.sha256 (lines "digest  name  bytes"), generating each input in scratch and deleting it at once. Run before
# any tuning. With "check", regenerates every input and compares with the committed digests.
#   python3 -I digests.py [check]        JOBS (4)
import os, sys, hashlib, subprocess
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__))
W = "/private/tmp/claude-501/s/022577916842/scratchpad/g2/held"
os.makedirs(W, exist_ok=True)
GEN = os.path.join(HERE, "heldgen.py")
names = [l.split() for l in subprocess.run([sys.executable, "-I", GEN, "list"], capture_output=True, text=True,
                                           check=True).stdout.split("\n") if l.strip()]

def one(nm):
    f = os.path.join(W, nm[0])
    subprocess.run([sys.executable, "-I", GEN, nm[0], f], check=True)
    d = hashlib.sha256(open(f, "rb").read()).hexdigest(); size = os.path.getsize(f); os.remove(f)
    assert size == int(nm[1]), nm
    return "%s  %s  %d" % (d, nm[0], size)

with ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as ex:
    rows = list(ex.map(one, names))
out = "\n".join(rows) + "\n"
if len(sys.argv) > 1 and sys.argv[1] == "check":
    ref = open(os.path.join(HERE, "heldout.sha256")).read()
    print("HELDOUT DIGESTS MATCH" if ref == out else "HELDOUT DIGESTS DIFFER")
    sys.exit(0 if ref == out else 1)
open(os.path.join(HERE, "heldout.sha256"), "w").write(out)
print(len(rows), "digests written")

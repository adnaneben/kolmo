"""Offline receipt check. No benchmark, transfer generation or host probes."""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import hashlib
import json
import os
import subprocess
import sys

HERE=Path(__file__).resolve().parent
if not __debug__:
    raise SystemExit("verification requires assertions")
os.environ.pop("PYTHONOPTIMIZE",None)
os.environ.pop("PYTHONPATH",None)
manifest={}
for line in (HERE/'SHA256SUMS').read_text().splitlines():
    digest,key=line.split("  ",1)
    assert key not in manifest and len(digest)==64
    manifest[key]=digest
for key,digest in manifest.items():
    path=HERE/key
    assert HERE in path.resolve().parents and not path.is_symlink()
    assert hashlib.sha256(path.read_bytes()).hexdigest()==digest,key

def replay(name,*args):
    return subprocess.check_output([sys.executable,"-B",str(HERE/name),*args],
                                   cwd=HERE.parents[3], text=True)
for name in ("a/verify","b/verify","c/verify","d/review","e/verify","f/verify","f/validate"):
    replay(name+".py",*([str(HERE/"d")] if name=="d/review" else []))
    print(name,"passed")
assert json.loads(replay("path_check.py","audit",str(HERE)))==json.loads((HERE/"path-summary.json").read_text())
assert json.loads(replay("scope.py"))==json.loads((HERE/"costs.json").read_text())
print("Supplement verified:",len(manifest),"files and 192 path receipts. No qualification inference.")

# SPDX-License-Identifier: Apache-2.0
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4g/k/hashes.py: refusing python -O; its checks are assert statements')
from pathlib import Path
import hashlib, sys, csv
root = Path(sys.argv[1])
numeric = len(sys.argv)==3
with (root/('numeric.raw' if numeric else 'frame.raw')).open('rb') as buf, (root/('numeric.csv' if numeric else 'panel.csv')).open() as f:
    rows = csv.reader(f)
    writer = csv.writer(sys.stdout,lineterminator='\n')
    if not numeric: writer.writerow(next(rows))
    writer.writerow(next(rows)+['input_sha256','frame_sha256','restored_sha256'])
    def digest(n):
        data = buf.read(n)
        assert len(data) == n
        return hashlib.sha256(data).hexdigest() if n else '-'
    for r in rows:
        if r[0]=='tail_lengths':
            writer.writerow(r)
            continue
        n,z=(int(r[2]),int(r[4])) if numeric else (int(r[3]),int(r[7]))
        a,p,b=digest(n),digest(z),digest(n if z else 0)
        assert not z or a==b
        writer.writerow(r+[a,p,b])
    assert not buf.read(1)

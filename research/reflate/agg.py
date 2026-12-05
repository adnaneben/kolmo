#!/usr/bin/env python3
"""Per-family table from krfeval rows (research/reflate/README.md).  agg.py ROWS.tsv OUT.files [kind]
Groups by the file's family (OUT.files) and the stream's zlib-exact mark; `kind` groups by the stream kind instead.
Columns: streams, stream bytes, share reconstructed (streams, bytes), diff as % of the reconstructed stream bytes,
share of tokens the reference encoder predicted, inflated/compressed ratio."""
import collections, sys

def main():
    tsv, files = sys.argv[1], sys.argv[2]; bykind = len(sys.argv) > 3
    fam = {l.split('\t')[0]: l.split('\t')[1] for l in open(files)}
    A = collections.defaultdict(lambda: [0] * 8)
    for l in open(tsv):
        t = l.rstrip('\n').split('\t'); fid, _, kind, ex = t[0].split(':')
        for key in ((kind if bykind else fam[fid], ex), ('ALL', ex), ('ALL', '*')):
            a = A[key]; a[0] += 1; a[1] += int(t[2])
            if t[3] == '0':
                a[2] += 1; a[3] += int(t[2]); a[4] += int(t[5]); a[5] += int(t[8]); a[6] += int(t[10]); a[7] += int(t[4])
    print(f"{'family':12s} ex {'n':>5s} {'bytes':>10s} {'ok n%':>6s} {'ok b%':>6s} {'diff%':>7s} {'pred%':>6s} {'raw/comp':>8s}")
    for key in sorted(A):
        a = A[key]
        print(f"{key[0]:12s} {key[1]:2s} {a[0]:5d} {a[1]:10d} {100 * a[2] / a[0]:6.1f} {100 * a[3] / max(a[1], 1):6.1f} "
              f"{100 * a[4] / max(a[3], 1):7.3f} {100 * a[6] / max(a[5], 1):6.1f} {a[7] / max(a[3], 1):8.2f}")

main()

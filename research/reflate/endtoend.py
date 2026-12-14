#!/usr/bin/env python3
"""End result per family (research/reflate/README.md): the reconstructed streams' raw content compressed by kolmo -9
and by xz -9e, plus the diffs, against the streams themselves.

  endtoend.py KRFEVAL KOLMO WORKDIR OUT [permille]     OUT = the prefix extract.py or gen.py wrote

Per family (and zlib-exact mark): streams, stream bytes, reconstructed share of streams and bytes, diff as % of the
reconstructed stream bytes, then (kolmo -9 of the raw content + diffs) and (xz -9e of the raw content + diffs) as % of
the reconstructed stream bytes, and kolmo -9 on the streams as they are (today). The raw content of one family is one
file, so the compressors see the streams back to back, as segments of one container would be. One process at a time;
nothing is timed. Rows are also written to OUT.result.tsv."""
import collections, os, subprocess, sys

def main():
    krfeval, kolmo, work, out = sys.argv[1:5]; permille = sys.argv[5] if len(sys.argv) > 5 else '100'
    fam = {l.split('\t')[0]: l.split('\t')[1] for l in open(out + '.files')}
    groups = collections.defaultdict(list)
    for l in open(out + '.idx'):
        t = l.split(); fid, _, _, ex = t[3].split(':')
        groups[(fam[fid], ex)].append(l)
    pack = open(out + '.pack', 'rb').read()
    rows = []; tot = [0] * 9
    for key in sorted(groups):
        idx = os.path.join(work, 'sub.idx'); raw = os.path.join(work, 'sub.raw'); orig = os.path.join(work, 'sub.orig')
        open(idx, 'w').writelines(groups[key])
        r = subprocess.run(['nice', '-n', '15', krfeval, '-p', permille, '-r', raw, out + '.pack', idx], capture_output=True, text=True)
        if r.returncode: raise SystemExit(f"krfeval failed on {key}: a rebuilt stream differs")
        n = b = okn = okb = diff = 0
        with open(orig, 'wb') as f:
            for l, line in zip(r.stdout.splitlines(), groups[key]):
                t = l.split('\t'); n += 1; b += int(t[2])
                if t[3] == '0':
                    okn += 1; okb += int(t[2]); diff += int(t[5])
                    o, ln = int(line.split()[0]), int(line.split()[1]); f.write(pack[o:o + ln])
        def size(cmd):
            return len(subprocess.run(['nice', '-n', '15'] + cmd, capture_output=True, check=True).stdout)
        rawn = os.path.getsize(raw)
        k = size([kolmo, '-9', '-c', raw]) if rawn else 0
        x = size(['xz', '-9e', '-T1', '-c', raw]) if rawn else 0
        today = size([kolmo, '-9', '-c', orig]) if okb else 0
        row = [key[0], key[1], n, b, okn, okb, diff, rawn, k, x, today]; rows.append(row)
        for i in range(9): tot[i] += row[i + 2]
        print(fmt(row), flush=True)
    row = ['TOTAL', '*'] + tot; rows.append(row); print(fmt(row))
    with open(out + '.result.tsv', 'w') as f:
        f.write('family\texact\tstreams\tbytes\tok_streams\tok_bytes\tdiff\traw\tkolmo9_raw\txz9e_raw\tkolmo9_streams\n')
        for r in rows: f.write('\t'.join(str(v) for v in r) + '\n')

def fmt(r):
    fam, ex, n, b, okn, okb, diff, rawn, k, x, today = r; d = max(okb, 1)
    return (f"{fam:22s} {ex:1s} n={n:5d} bytes={b:10d} ok={100 * okn / max(n, 1):5.1f}%/{100 * okb / max(b, 1):5.1f}% diff={100 * diff / d:6.3f}% "
            f"kolmo9+diff={100 * (k + diff) / d:6.2f}% xz9e+diff={100 * (x + diff) / d:6.2f}% today(kolmo9 on streams)={100 * today / d:6.2f}%")

main()

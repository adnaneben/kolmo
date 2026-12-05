#!/usr/bin/env python3
"""What kinds of JPEG a directory holds (stdlib; run with python3 -I): frame type, components, sampling, restart
interval, scans, bytes after the end marker.

  python3 -I benchmark/jpeg/census.py <dir> [-v]
"""
import collections, os, sys

def info(d):
    p, n = 2, len(d)
    sof = comps = samp = None; ri = 0; scans = 0; app14 = False
    while p + 4 <= n:
        if d[p] != 0xFF: break
        m = d[p + 1]
        if m == 0xFF: p += 1; continue
        if m == 0xD9: p += 2; break
        if 0xD0 <= m <= 0xD7 or m in (0x01, 0xD8): p += 2; continue
        L = d[p + 2] << 8 | d[p + 3]
        if 0xC0 <= m <= 0xCF and m not in (0xC4, 0xC8, 0xCC):
            sof = m - 0xC0; comps = d[p + 9]
            samp = "/".join("%dx%d" % (d[p + 11 + 3 * i] >> 4, d[p + 11 + 3 * i] & 15) for i in range(comps))
        if m == 0xDD: ri = d[p + 4] << 8 | d[p + 5]
        if m == 0xEE and d[p + 4:p + 9] == b"Adobe": app14 = True
        p += 2 + L
        if m == 0xDA:
            scans += 1
            while p + 1 < n and not (d[p] == 0xFF and d[p + 1] != 0 and not 0xD0 <= d[p + 1] <= 0xD7): p += 1
    return sof, comps, samp, ri > 0, scans, app14, n - p

def main():
    d = sys.argv[1]; c = collections.Counter(); b = collections.Counter()
    for f in sorted(os.listdir(d)):
        with open(os.path.join(d, f), "rb") as fh: data = fh.read()
        sof, comps, samp, ri, scans, app14, tail = info(data)
        key = ("SOF%s" % sof, "nc=%s" % comps, samp, "rst" if ri else "-", "scans=%d" % scans if sof != 2 and scans != 1 else "", "adobe" if app14 else "", "tail" if tail > 0 else "")
        c[key] += 1; b[key] += len(data)
        if len(sys.argv) > 2: print(f, len(data), *key, tail)
    for k, v in sorted(c.items(), key=lambda kv: -b[kv[0]]):
        print("%4d files %10d bytes  %s" % (v, b[k], " ".join(x for x in k if x)))

main()

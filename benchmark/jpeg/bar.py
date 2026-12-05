#!/usr/bin/env python3
"""kjpg, quick reference (R_LZH level 3) and general-coder -U payload bytes per JPEG file: the rows behind the
direct-path test of kjpg (kjpg_direct, src/codecs/kjpg.c). Sizes only, no timing.

  python3 -I benchmark/jpeg/bar.py KOLMO out.tsv dir...

KOLMO is a build that codes every JPEG block both ways and prints the three sizes:
  cc -O3 -Isrc -DKOLMO_KJPG_BOTH=1 -DKOLMO_KJPG_GATE=0 -DKJPG_DIRECT_BAR_PCT=0 -c src/kolmo.c   (then link as the Makefile does)
The smooth pictures of the second set were made with benchmark/jpeg/smooth_ppm.py (hgrad dgrad flat wave radial steps,
512x384, cjpeg -quality 50 and 85 with -restart 1, -restart 4B -sample 1x1, -progressive -restart 2, -optimize
-restart 1; hgrad and radial also at 2048x1536, quality 75)."""
import os, re, subprocess, sys, tempfile


def has_restart(b):
    p = 2; ri = 0
    if len(b) < 4 or b[0] != 0xFF or b[1] != 0xD8: return 0
    while p + 4 <= len(b):
        if b[p] != 0xFF: return 0
        m = b[p + 1]
        if m == 0xFF: p += 1; continue
        if m == 1 or 0xD0 <= m <= 0xD8: p += 2; continue
        if m == 0xD9: return 0
        l = b[p + 2] << 8 | b[p + 3]
        if l < 2 or l > len(b) - p - 2: return 0
        if m == 0xDD and l >= 4: ri = b[p + 4] << 8 | b[p + 5]
        if m == 0xDA: return int(ri > 0)
        p += 2 + l
    return 0


kolmo, out = sys.argv[1], sys.argv[2]
with tempfile.TemporaryDirectory() as tmp, open(out, "w") as o:
    o.write("set\tfile\tbytes\trestart\tkjpg\tref\tstock\n")
    for d in sys.argv[3:]:
        for f in sorted(os.listdir(d)):
            if not f.lower().endswith((".jpg", ".jpeg")): continue
            p = os.path.join(d, f); b = open(p, "rb").read()
            r = subprocess.run([kolmo, "-U", "-q", "-f", "-T1", p, "-o", os.path.join(tmp, "x")], capture_output=True, text=True)
            m = re.findall(r"kjpg block (\d+): len (\d+) kjpg (\d+) ref (\d+) stock (\d+)", r.stderr)
            if len(m) != 1:
                o.write("%s\t%s\t%d\t%d\t-\t-\t-\n" % (os.path.basename(d), f, len(b), has_restart(b))); continue
            _, ln, kz, ref, st = m[0]
            o.write("%s\t%s\t%s\t%d\t%s\t%s\t%s\n" % (os.path.basename(d), f, ln, has_restart(b), kz, ref, st)); o.flush()

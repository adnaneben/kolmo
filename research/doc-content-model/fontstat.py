# usage: python3 -I fontstat.py DIR  -- sfnt table sizes over the font streams of each PDF (re-extracted per stream)
import os, re, sys, zlib, glob, struct, collections, lzma
SRC = sys.argv[1]
tot = collections.Counter(); kinds = collections.Counter(); kb = collections.Counter(); xzb = collections.Counter()
for p in sorted(glob.glob(os.path.join(SRC, "*.pdf"))):
    raw = open(p, "rb").read()
    for m in re.finditer(rb"(?<!end)stream\r?\n", raw):
        dstart = raw.rfind(b"obj", max(0, m.start() - 4096), m.start())
        d = raw[dstart if dstart >= 0 else max(0, m.start() - 4096): m.start()]
        if b"/FlateDecode" not in d: continue
        if not (re.search(rb"/Length[123]\s", d) or re.search(rb"/Subtype\s*/(Type1C|CIDFontType0C|OpenType)", d)): continue
        end = raw.find(b"endstream", m.end())
        try: dec = zlib.decompressobj().decompress(raw[m.end():end])
        except Exception: continue
        if dec[:4] in (b"\x00\x01\x00\x00", b"true", b"OTTO"):
            k = "sfnt"; nt = struct.unpack(">H", dec[4:6])[0]
            for i in range(nt):
                tag, cs, off, ln = struct.unpack(">4sIII", dec[12 + 16 * i: 28 + 16 * i])
                tag = tag.decode("latin1"); tot[tag] += ln
                xzb[tag] += len(lzma.compress(dec[off:off + ln], format=lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA2, "preset": 9 | lzma.PRESET_EXTREME}]))
        elif dec[:1] == b"\x01" and len(dec) > 4 and dec[1] == 0: k = "cff"
        elif dec[:2] == b"%!": k = "type1"
        else: k = "other:" + repr(dec[:4])
        kinds[k] += 1; kb[k] += len(dec)
print(kinds); print(kb)
t = sum(tot.values())
for tag, n in tot.most_common(25): print("%-5s %9d %5.1f%%  xz-per-table %8d (%.1f%%)" % (tag, n, 100.0 * n / t, xzb[tag], 100.0 * xzb[tag] / n))
print("sum", t, sum(xzb.values()))

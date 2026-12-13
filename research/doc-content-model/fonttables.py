# usage: python3 -I fonttables.py PDF OUTDIR -- concatenates each sfnt table kind across the PDF's embedded fonts
import os, re, sys, zlib, struct, collections
raw = open(sys.argv[1], "rb").read(); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
tabs = collections.defaultdict(bytearray)
for m in re.finditer(rb"(?<!end)stream\r?\n", raw):
    dstart = raw.rfind(b"obj", max(0, m.start() - 4096), m.start())
    d = raw[dstart if dstart >= 0 else max(0, m.start() - 4096): m.start()]
    if b"/FlateDecode" not in d or not re.search(rb"/Length1\s", d): continue
    end = raw.find(b"endstream", m.end())
    try: dec = zlib.decompressobj().decompress(raw[m.end():end])
    except Exception: continue
    if dec[:4] not in (b"\x00\x01\x00\x00", b"true", b"OTTO"): continue
    nt = struct.unpack(">H", dec[4:6])[0]
    for i in range(nt):
        tag, cs, off, ln = struct.unpack(">4sIII", dec[12 + 16 * i: 28 + 16 * i])
        tabs[tag.decode("latin1").strip().replace("/", "_")] += dec[off:off + ln]
for t, b in tabs.items(): open(os.path.join(out, t + ".tab"), "wb").write(b)
print({t: len(b) for t, b in sorted(tabs.items(), key=lambda x: -len(x[1]))})

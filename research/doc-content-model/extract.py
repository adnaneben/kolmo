# usage: python3 -I extract.py SRC_DIR OUT_DIR
# Writes OUT_DIR/<name>.whole: the PDF in file order with every Flate stream that inflates replaced by its inflated
# bytes; image and non-Flate binary stream payloads removed (the definition draft PR #124 used). Also per-category files.
import os, re, sys, zlib, json, glob
SRC, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)
BIN_RE = re.compile(rb"/Image|/DCTDecode|/JPXDecode|/JBIG2Decode|/CCITT")
def classify(d):
    if re.search(rb"/Type\s*/ObjStm", d): return "objstm"
    if re.search(rb"/Type\s*/XRef", d): return "xref"
    if re.search(rb"/Length[123]\s", d) or re.search(rb"/Subtype\s*/(Type1C|CIDFontType0C|OpenType)", d): return "fonts"
    return "content"
summary = []
for p in sorted(glob.glob(os.path.join(SRC, "*.pdf"))):
    raw = open(p, "rb").read(); name = os.path.basename(p)[:-4]
    segs = []; last = 0; st = {"file": name, "pdf": len(raw), "flate": 0, "fail": 0, "skipped": 0}
    cats = {k: bytearray() for k in ("content", "fonts", "objstm", "xref")}
    for m in re.finditer(rb"(?<!end)stream\r?\n", raw):
        start = m.end()
        if m.start() < last: continue
        dstart = raw.rfind(b"obj", max(0, m.start() - 4096), m.start())
        d = raw[dstart if dstart >= 0 else max(0, m.start() - 4096): m.start()]
        end = raw.find(b"endstream", start)
        if end < 0: continue
        payload = raw[start:end]
        if b"/FlateDecode" not in d or BIN_RE.search(d):
            st["skipped"] += 1; segs.append(("text", raw[last:m.start()])); last = end; continue
        try: dec = zlib.decompressobj().decompress(payload)
        except Exception:
            st["fail"] += 1; segs.append(("text", raw[last:m.start()])); last = end; continue
        st["flate"] += 1; k = classify(d)
        segs.append(("text", raw[last:m.start()])); segs.append((k, dec)); cats[k] += dec; last = end
    segs.append(("text", raw[last:]))
    files = {"whole": b"".join(v for _, v in segs), "dicts": b"".join(v for k, v in segs if k == "text")}
    files.update({k: bytes(v) for k, v in cats.items()})
    for k, v in files.items():
        st[k] = len(v)
        if v: open(os.path.join(OUT, name + "." + k), "wb").write(v)
    summary.append(st)
json.dump(summary, open(os.path.join(OUT, "summary.json"), "w"), indent=1)
for s in summary: print(s["file"], s["pdf"], s["whole"], s["content"], s["fonts"], s["objstm"], s["xref"], s["dicts"], "fail", s["fail"], "skip", s["skipped"])
print({k: sum(s[k] for s in summary) for k in ("pdf", "whole", "dicts", "content", "fonts", "objstm", "xref")})

#!/usr/bin/env python3
"""Build the JPEG corpus of the kjpg lane (stdlib only; run with python3 -I).

  python3 -I benchmark/jpeg/extract_dct.py <review dir> <out dir>

Sources and the fixed split:
  dev      DCTDecode streams of <review>/pdf/corpus/dev/*.pdf, and the JPEG files of <review>/fleet4/work/C19/data/dev
  holdout  DCTDecode streams of <review>/pdf/corpus/holdout/*.pdf, and the JPEG files of
           <review>/fleet4/work/C19/data/{hold,jpg_media,jpg_synth} and <review>/impact/corpus (if any)
A file whose SHA-256 is already in dev is not added to holdout, and duplicates inside a set are dropped. A DCT stream
is taken as stored: the bytes between "stream" and "endstream" of an object whose dictionary names /DCTDecode as its
only filter (a stream behind another filter is skipped and counted). Output: <out>/{dev,holdout}/<name>.jpg and
<out>/manifest.tsv (set, name, bytes, sha256, source).
"""
import hashlib, os, re, sys

STREAM = re.compile(rb"stream\r?\n")

def dct_streams(pdf):
    """yield (object offset, bytes) for every stored DCTDecode stream"""
    for m in STREAM.finditer(pdf):
        d1 = pdf.rfind(b">>", 0, m.start())
        if d1 < 0 or pdf[d1 + 2:m.start()].strip() != b"":
            continue
        o = pdf.rfind(b" obj", 0, d1)
        if o < 0 or d1 - o > 65536:
            continue
        dic = pdf[o:d1 + 2]
        if b"/DCTDecode" not in dic and b"/DCT" not in dic:
            continue
        f = re.search(rb"/Filter\s*(\[[^\]]*\]|/[A-Za-z0-9]+)", dic)
        if not f:
            continue
        names = re.findall(rb"/([A-Za-z0-9]+)", f.group(1))
        if names not in ([b"DCTDecode"], [b"DCT"]):
            yield (o, None)
            continue
        s = m.end()
        L = re.search(rb"/Length\s+(\d+)(\s+\d+\s+R)?", dic)
        e = -1
        if L and not L.group(2):
            e = s + int(L.group(1))
            if pdf[e:e + 20].lstrip(b"\r\n ")[:9] != b"endstream":
                e = -1
        if e < 0:
            e = pdf.find(b"endstream", s)
            if e < 0:
                continue
            if pdf[e - 2:e] == b"\r\n": e -= 2
            elif pdf[e - 1:e] in (b"\n", b"\r"): e -= 1
        yield (o, pdf[s:e])

def main():
    V, out = sys.argv[1], sys.argv[2]
    seen, rows, skipped = set(), [], 0
    def add(st, name, data, src):
        h = hashlib.sha256(data).hexdigest()
        if h in seen or len(data) < 4: return
        seen.add(h)
        os.makedirs(os.path.join(out, st), exist_ok=True)
        with open(os.path.join(out, st, name), "wb") as f: f.write(data)
        rows.append((st, name, len(data), h, src))
    def walk(root):
        r = []
        for dp, _, fn in os.walk(root, followlinks=True):
            for f in fn:
                p = os.path.join(dp, f)
                try:
                    with open(p, "rb") as fh: head = fh.read(3)
                except OSError: continue
                if head == b"\xff\xd8\xff": r.append(p)
        return sorted(r)
    plan = [("dev", "pdf/corpus/dev", ["fleet4/work/C19/data/dev"]),
            ("holdout", "pdf/corpus/holdout", ["fleet4/work/C19/data/hold", "fleet4/work/C19/data/jpg_media",
                                               "fleet4/work/C19/data/jpg_synth", "impact/corpus"])]
    for st, pdfdir, dirs in plan:
        for f in sorted(os.listdir(os.path.join(V, pdfdir))):
            if not f.lower().endswith(".pdf"): continue
            with open(os.path.join(V, pdfdir, f), "rb") as fh: pdf = fh.read()
            k = 0
            for o, data in dct_streams(pdf):
                if data is None: skipped += 1; continue
                add(st, "pdf_%s_%03d.jpg" % (re.sub(r"[^A-Za-z0-9]+", "_", f[:-4])[:40], k), data, "%s@%d" % (f, o)); k += 1
        for d in dirs:
            tag = d.split("/")[-1]
            for i, p in enumerate(walk(os.path.join(V, d))):
                with open(p, "rb") as fh: data = fh.read()
                base = re.sub(r"[^A-Za-z0-9.]+", "_", os.path.relpath(p, os.path.join(V, d)))[-60:]
                add(st, "%s_%03d_%s" % (tag, i, base if base.lower().endswith((".jpg", ".jpeg")) else base + ".jpg"), data, os.path.relpath(p, V))
    with open(os.path.join(out, "manifest.tsv"), "w") as f:
        f.write("set\tname\tbytes\tsha256\tsource\n")
        for r in rows: f.write("%s\t%s\t%d\t%s\t%s\n" % r)
    for st in ("dev", "holdout"):
        rs = [r for r in rows if r[0] == st]
        print(st, len(rs), "files", sum(r[2] for r in rs), "bytes")
    print("DCT streams behind another filter (skipped):", skipped)

main()

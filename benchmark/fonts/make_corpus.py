#!/usr/bin/env python3
"""Font corpus for the R19 font route (benchmark/fonts/README.md).

Copies (never modifies) the public system fonts of /System/Library/Fonts and /Library/Fonts up to 16 MiB, and
extracts the embedded font programs (FontFile2 TrueType, FontFile3 bare CFF or OpenType) of the PDF lane's corpus.
Fixed hash split: SHA-256 of the file's bytes, first byte < 0x33 (20%) -> holdout, else dev. Identical files once.

usage: make_corpus.py OUT_DIR PDF_DIR [PDF_DIR ...]
"""
import hashlib, os, re, sys, zlib

CAP = 16 << 20
SFNT = (b"\x00\x01\x00\x00", b"OTTO", b"true", b"ttcf")


def kind(b):
    if b[:4] in SFNT:
        return "ttc" if b[:4] == b"ttcf" else ("otf" if b[:4] == b"OTTO" else "ttf")
    if len(b) > 4 and b[0] == 1 and b[1] == 0 and b[2] >= 4 and 1 <= b[3] <= 4:
        return "cff"
    return None


def pdf_fonts(path):
    data = open(path, "rb").read()
    for m in re.finditer(rb"stream\r?\n", data):
        head = data[max(0, m.start() - 600):m.start()]
        d = head[head.rfind(b"obj") + 3:] if b"obj" in head else head
        if b"FlateDecode" not in d or b"DecodeParms" in d:
            continue
        end = data.find(b"endstream", m.end())
        if end < 0:
            continue
        try:
            raw = zlib.decompressobj().decompress(data[m.end():end])
        except zlib.error:
            continue
        if kind(raw):
            yield raw


def main():
    out, pdfs = sys.argv[1], sys.argv[2:]
    seen = set()
    rows = []
    srcs = []
    for root in ("/System/Library/Fonts", "/Library/Fonts"):
        for dp, _, fs in os.walk(root):
            for f in sorted(fs):
                p = os.path.join(dp, f)
                if f.lower().endswith((".ttf", ".otf", ".ttc")) and os.path.getsize(p) <= CAP:
                    srcs.append(("sys", f, open(p, "rb").read()))
    for d in pdfs:
        for f in sorted(os.listdir(d)):
            if f.endswith(".pdf"):
                for k, raw in enumerate(pdf_fonts(os.path.join(d, f))):
                    srcs.append(("pdf", "%s.%d" % (f[:-4], k), raw))
    for src, name, b in srcs:
        h = hashlib.sha256(b).hexdigest()
        if h in seen or not kind(b):
            continue
        seen.add(h)
        split = "holdout" if int(h[:2], 16) < 0x33 else "dev"
        base = re.sub(r"[^A-Za-z0-9._-]", "_", name)
        fn = "%s_%s_%s.%s" % (src, h[:8], base, kind(b))
        os.makedirs(os.path.join(out, split), exist_ok=True)
        with open(os.path.join(out, split, fn), "wb") as w:
            w.write(b)
        rows.append((split, fn, len(b), h))
    with open(os.path.join(out, "MANIFEST.tsv"), "w") as w:
        w.write("split\tfile\tbytes\tsha256\n")
        for r in sorted(rows):
            w.write("%s\t%s\t%d\t%s\n" % r)


if __name__ == "__main__":
    main()

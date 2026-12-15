"""Exposed diagnostic recipes, separate from fit and transfer. No time measurements."""
# SPDX-License-Identifier: Apache-2.0
import ast
import bz2
from hashlib import sha256, shake_256
import json
from pathlib import Path
import struct
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[4]
TEST = ROOT / "tests"
SEED = "kolmo.4I.checks.E.1/"
CLIPS = ["pan1", "pan2", "pan4", "pan3", "split", "cut", "strobe", "static", "white"]
JPEG = ["rst_rows", "prog_rst", "base420", "q100_rst", "rst_opt_stored", "damaged_rst_number"]
MP3 = ["k3-st-vbr", "k3-edge", "k3-mono-lsf"]
COL = ["snappy", "v2", "mixed", "none", "gzip", "arrow", "arrow_lz4"]
PDF = ["mixed", "twins", "indirect", "opaque"]
AUDIO = ["1023", "1024", "1025", "silence", "walk"]
WEIGHT = ["fp16", "repeat", "fp32", "bf16"]
SRB = ["members", "incompressible", "gif", "lzw", "packbits", "threshold"]
# Settings are defined without generating any case.
def tasks():
    # name, category, target, level, M-rebuild, team check
    for c in CLIPS:
        yield c, 8, "20", 9, False, c == "split"
    yield "short", 8, "20", 9, False, False
    for c in AUDIO:
        yield c, 8, "19", 5, False, c == "walk"
    for c in JPEG:
        yield c, 6, "52", 10, False, c == "rst_rows"
    for c in MP3:
        yield c, 8, "56", 10, False, c == "k3-st-vbr"
    for c in COL:
        yield c, 10, "57", 10, True, c == "mixed"
    for c in PDF:
        yield c, 7, "20/15", 10, True, c == "mixed"
    for c in WEIGHT:
        for level in ((1, 2, 3) if c == "fp16" else (2,)):
            yield c, 10, "R12", level, False, c == "fp16" and level == 2
    for c in SRB:
        for level in ((8, 9, 10) if c == "members" else (9,)):
            yield c, 6, "58", level, True, c == "members" and level == 9
    for c in ("ttf", "otf_marker"):
        yield c, 12, "54", 10, True, False


def plan():
    for c, cat, target, level, e, teams in tasks():
        key = f"special-{cat:02}-{c}"
        for pin in ("M", "R", "R0"):
            for rb in ([False, True] if e and pin == "M" else [False]):
                for t in ([1, 4, 10] if pin == "M" and teams and rb == e else [1]):
                    yield dict(id=f"{key}-{pin}-{level}{'e' if rb else ''}-T{t}",
                               key=key, split="diagnostic", category=cat, kind=c,
                               system=pin, level=level, t=t, mode="rebuild" if rb else "plain",
                               path="buffer", memory=1 << 30, device="cpu", target=target)


def gen(c, n):
    return shake_256((SEED + c).encode()).digest(n)


def clip(c):
    # Cmono with an odd, partial final strip. One related synthetic group.
    w, h, frames = 97, 51, 9
    header = f"YUV4MPEG2 W{w} H{h} F25:1 Ip A1:1 Cmono\n".encode()
    if c == "short":
        return header + b"FRAME\n" + gen("cut-short", w*h-1)
    def sample(x, y, f):
        if c == "white":
            return noise[(f*h+y)*w+x]
        dx = int(c[-1]) if c.startswith("pan") else 0
        if c == "split":
            dx = (2, -1, 4, -2)[y//16]
        if c == "cut":
            dx = 1
        ix = x + dx*f + 40
        table = tex2 if c == "cut" and f >= 4 else tex
        light = (f & 1)*51 if c == "strobe" else 0
        return (ix*5 + y*7 + (ix*y >> 4) + (table[y*192+ix] & 31) + light) & 255
    tex, tex2 = gen("texture", 192*h), gen("reversal", 192*h)
    noise = gen("noisefloor", w*h*frames)
    return header + b"".join(b"FRAME\n" + bytes(sample(x,y,f) for y in range(h)
                          for x in range(w)) for f in range(frames))


def audio(c):
    count = int(c) if c.isdigit() else 12000
    src = gen("increments", count)
    samples, v = bytearray(), 0
    for x in src:
        if c != "silence":
            v = min(27000, max(-27000, v + x - 128))
        samples.extend(struct.pack("<hh", v, (v*3)//4))
    return struct.pack("<4sI8sIHHIIHH4sI", b"RIFF", 36+len(samples), b"WAVEfmt ",
                       16, 1, 2, 44100, 176400, 4, 16, b"data", len(samples)) + samples


def weights(c):
    width = 4 if c == "fp32" else 2
    dtype = {"fp32":"F32", "bf16":"BF16"}.get(c, "F16")
    n = 300000
    header = json.dumps({"embedding": {"dtype": dtype, "shape": [n//width],
                                         "data_offsets": [0,n]}}, separators=(",",":")).encode()
    x = bytearray(gen("weights",n))
    x[width-1::width] = bytes(60 + (b & 3) for b in x[width-1::width])
    if c == "repeat":
        x[65536:131072] = x[2048:6144] * 16
    return struct.pack("<Q", (len(header)+7)&~7) + header + b" "*(-len(header)%8) + x


def helper(file, names):
    # Import only the named repository generator definitions. Several legacy
    # tests start full test runs on import. Never execute module-level code.
    src = ast.parse((TEST/file).read_text())
    body = [node for node in src.body if isinstance(node, ast.FunctionDef) and node.name in names]
    assert {node.name for node in body} == set(names)
    ns = dict(struct=struct)
    exec(compile(ast.Module(body=body, type_ignores=[]), file, "exec"), ns)
    return ns


def pdf(c):
    # Minimal valid blank page plus independently represented stream objects.
    # Additional objects are deliberately unreferenced scanner controls.
    objs = [b"<< /Type /Catalog /Pages 2 0 R >>",
            b"<< /Type /Pages /Count 1 /Kids [3 0 R] >>",
            b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 64 64] /Resources << >> >>"]
    raw = bytes(65+(b&15) for b in gen("deflate",148000))
    def stream(z, kind, indirect=False, extra=b""):
        length = (b"%d 0 R"%(len(objs)+2)) if indirect else str(len(z)).encode()
        objs.append(b"<< /Filter /"+kind+b" /Length "+length+b" "+extra+
                    b" >>\nstream\n"+z+b"\nendstream")
        if indirect:
            objs.append(str(len(z)).encode())
    if c == "opaque":
        stream(raw.hex().encode()+b">", b"ASCIIHexDecode")
    else:
        stream(zlib.compress(raw, 6), b"FlateDecode", c == "indirect")
        if c == "twins":
            stream(zlib.compress(raw, 6), b"FlateDecode")
        if c == "mixed":
            for j in ("rst_rows", "base420"):
                stream((TEST/"jpeg"/(j+".jpg")).read_bytes(), b"DCTDecode", False,
                       b"/Type /XObject /Subtype /Image /Width 200 /Height 152 /ColorSpace /DeviceRGB /BitsPerComponent 8")
            lzw = helper("test_srb.py", ["lzw"])["lzw"]
            stream(lzw(raw[:12000],8,True,1), b"LZWDecode")
    f = bytearray(b"%PDF-1.5\n%\xd2\xd3\xd4\xd5\n")
    offsets = []
    for i, obj in enumerate(objs,1):
        offsets.append(len(f))
        f.extend(b"%d 0 obj\n"%i + obj + b"\nendobj\n")
    p = len(f)
    f.extend(b"xref\n0 %d\n0000000000 65535 f \n"%(len(objs)+1))
    for o in offsets:
        f.extend(b"%010d 00000 n \n"%o)
    return bytes(f)+b"trailer\n<< /Root 1 0 R /Size %d >>\nstartxref\n%d\n%%%%EOF\n"%(len(objs)+1,p)


def make(row):
    c, cat = row["kind"], row["category"]
    if c in CLIPS or c == "short":
        return clip(c), "translation"
    if c in AUDIO:
        return audio(c), "walk16"
    if c in JPEG:
        return (TEST/"jpeg"/(c+".jpg")).read_bytes(), "synth_ppm"
    if c in MP3:
        return (TEST/"v12/codecs/kmp3/in"/(c+".mp3")).read_bytes(), "k3"
    if cat == 10 and c in COL:
        return (TEST/"kcol"/("seed_"+c+(".feather" if c.startswith("arrow") else ".parquet"))).read_bytes(), "seed_table"
    if cat == 7:
        return pdf(c), "stream_controls"
    if c in WEIGHT:
        return weights(c), "embeddings"
    if c in ("members", "incompressible"):
        if c == "incompressible":
            return bz2.compress(gen("white-member", 22000)), "bz-random"
        return b"".join(bz2.compress(b"".join(b"lat=%02d,id=%04d,sequence=%02d\n" %
                              (x%13, i%2110, x%31) for i,x in enumerate(gen("members"+str(j),3100))), 3+j)
                         for j in range(2)), "bz-pair"
    if c in SRB:
        mod = helper("test_srb.py", ["image","lzw","gif","packbits","tiff"])
        if c in ("threshold", "gif"):
            return mod["gif"](225, 157) if c=="gif" else mod["gif"](24, 24), "lzw"
        return mod["tiff"](191, 112, 5 if c == "lzw" else 32773), "lzw"
    ttf = helper("test_rebuild_switch.py",["synth_ttf"])["synth_ttf"](349)
    assert c in ("ttf","otf_marker")
    return (ttf if c=="ttf" else b"OTTO"+ttf[4:]), "outlines"


def manifest():
    cache = {}
    for row in plan():
        k = row["key"]
        if k not in cache:
            cache[k] = make(row)
        data, group = cache[k]
        row.update(group=group, n=len(data), cap=2*len(data)+4096, source=sha256(data).hexdigest())
        yield row, data

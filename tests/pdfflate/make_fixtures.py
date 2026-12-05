#!/usr/bin/env python3
"""Writes tests/pdfflate/zlib_strategies.pdf and tests/pdfflate/other_encoders.pdf. The first is a PDF-shaped file whose streams were made by the system zlib (1.2.12 or
later) at the strategies and the stored-block shapes that src/algo/pdfflate.c rebuilds. Run from the repository root;
the output is committed, so the tests do not need Python. The second holds streams that no single zlib setting writes
(flushes in the middle: the reconstruction of algo/kreflate.c describes them) and Type 1 font programs (binary and
hex eexec, direct and indirect lengths). The data is fixed (no clock, no random seed from the OS)."""
import zlib

def lcg(seed, n):
    out = bytearray(); x = seed
    for _ in range(n):
        x = (x * 6364136223846793005 + 1442695040888963407) & (2**64 - 1)
        out.append((x >> 33) & 0xFF)
    return bytes(out)

text = b"".join(b"BT /F1 %d Tf %d %d Td (line %d of the fixture) Tj ET\n" % (9 + i % 5, 72, 700 - i, i) for i in range(900))
runs = b"".join(bytes([i % 7]) * (3 + (i * 37) % 300) for i in range(400))
filt = bytes((i * i >> 3) & 0xFF for i in range(30000))
noise = lcg(7, 70000)
mixed = text[:20000] + noise[:9000] + runs[:20000]

streams = []
def z(data, level, strategy, mem=8, wbits=15):
    c = zlib.compressobj(level, zlib.DEFLATED, wbits, mem, strategy)
    streams.append(c.compress(data) + c.flush())

for lv in (4, 6, 9): z(filt, lv, zlib.Z_FILTERED)
z(text, 5, zlib.Z_FILTERED, mem=9)
z(runs, 6, zlib.Z_RLE); z(mixed, 1, zlib.Z_RLE, mem=4, wbits=12)
z(text, 6, zlib.Z_HUFFMAN_ONLY); z(mixed, 9, zlib.Z_HUFFMAN_ONLY, mem=1)
for lv in (1, 6, 9): z(mixed, lv, zlib.Z_FIXED)
z(noise[:300], 3, zlib.Z_FIXED, mem=2, wbits=9)
z(noise, 0, zlib.Z_DEFAULT_STRATEGY)             # stored: 65535 + the rest
z(noise[:65535], 0, zlib.Z_DEFAULT_STRATEGY)     # stored: one full block, final
z(text[:500], 0, zlib.Z_DEFAULT_STRATEGY)
z(b"", 0, zlib.Z_DEFAULT_STRATEGY)               # 11 bytes: under the smallest gate, stays verbatim
def stored(data, bs, extra, fl=0x01):
    out = bytearray([0x78, fl]); pos = 0
    while True:
        left = len(data) - pos; n = min(left, bs); last = left < bs if extra else left <= bs
        out += bytes([1 if last else 0]) + n.to_bytes(2, "little") + (n ^ 0xFFFF).to_bytes(2, "little") + data[pos:pos + n]
        pos += n
        if last: break
    return bytes(out) + zlib.adler32(data).to_bytes(4, "big")
streams.append(stored(noise[:32768], 16384, True))   # a writer with 16 KiB chunks and an empty final block
streams.append(stored(noise[:40000], 8192, False, 0x9C))   # stored blocks under a level-6 header
z(noise[:20000], 6, zlib.Z_DEFAULT_STRATEGY)     # default strategy choosing stored blocks itself
z(text, 6, zlib.Z_DEFAULT_STRATEGY, mem=1, wbits=9)

out = bytearray(b"%PDF-1.4\n")
for k, s in enumerate(streams):
    out += b"%d 0 obj\n<< /Length %d /Filter /FlateDecode >>\nstream\r\n" % (k + 1, len(s)) + s + b"\nendstream\nendobj\n"
out += b"trailer\n<< /Size %d >>\n%%%%EOF\n" % (len(streams) + 1)
open("tests/pdfflate/zlib_strategies.pdf", "wb").write(out)
print(len(streams), "streams,", len(out), "bytes")


# ---- other_encoders.pdf
def flushed(data, level, mode, step):
    c = zlib.compressobj(level); out = b""
    for i in range(0, len(data), step): out += c.compress(data[i:i + step]) + c.flush(mode)
    return out + c.flush()
def t1crypt(plain, r):
    out = bytearray()
    for p in plain:
        c = p ^ (r >> 8); out.append(c); r = ((c + r) * 52845 + 22719) & 0xFFFF
    return bytes(out)
def font(seed, hexform=False):   # each font has its own charstrings, as the fonts of a real file do
    clear = (b"%!PS-AdobeFont-1.0: Fixture 001.000\n11 dict begin\n/FontName /Fixture def\n/Encoding StandardEncoding def\n"
             b"/FontMatrix [0.001 0 0 0.001 0 0] readonly def\ncurrentdict end\ncurrentfile eexec\n")
    priv = bytearray(b"\x9a\x4f\x10\xc3dup /Private 8 dict dup begin\n/RD {string currentfile exch readstring pop} executeonly def\n"
                     b"/lenIV 4 def\n/Subrs 40 array\n")
    for i in range(40):
        body = t1crypt(lcg(100 * seed + i, 4) + bytes((139 + (i * j + seed) % 80) for j in range(6 + i % 9)) + b"\x0b", 4330)
        priv += b"dup %d %d RD " % (i, len(body)) + body + b" NP\n"
    priv += b"ND\n2 index /CharStrings 120 dict dup begin\n"
    for i in range(120):
        body = t1crypt(lcg(1000 * seed + i, 4) + bytes((139 + (i + 3 * j + 7 * seed) % 100) for j in range(20 + (i * 7) % 60)) + b"\x0e", 4330)
        mark = b"-|" if i % 3 == 0 else b"RD"
        priv += b"/glyph%d %d %s " % (i, len(body), mark) + body + b" ND\n"
    priv += b"end\nend\nreadonly put\nnoaccess put\n x RD 12 RD dup/FontName get exch definefont pop\nmark currentfile closefile\n/tail 99999999 RD "
    enc = t1crypt(bytes(priv), 55665)
    if hexform: enc = b"\n".join(enc.hex().encode()[i:i + 64] for i in range(0, 2 * len(enc), 64)) + b"\n"
    trailer = (b"0" * 64 + b"\n") * 8 + b"cleartomark\n"
    return clear, enc, trailer
objs = []
def obj(dic, data): objs.append((dic, data))
obj(b"/Filter /FlateDecode", flushed(text, 6, zlib.Z_FULL_FLUSH, 9000))
obj(b"/Filter /FlateDecode", flushed(mixed, 9, zlib.Z_SYNC_FLUSH, 4096))
c, e, t = font(1)
assert not all(x in b"0123456789abcdefABCDEF" for x in e[:4])
obj(b"/Filter /FlateDecode /Length1 %d /Length2 %d /Length3 %d" % (len(c), len(e), len(t)), zlib.compress(c + e + t, 6))
c, e, t = font(2)
obj(b"/Length3 %d/Length2 %d/Length1 %d/Filter/FlateDecode" % (len(t), len(e), len(c)), flushed(c + e + t, 6, zlib.Z_SYNC_FLUSH, 3000))
ch, eh, th = font(3, True)
obj(b"/Filter /FlateDecode /Length1 %d /Length2 %d /Length3 %d" % (len(ch), len(eh), len(th)), zlib.compress(ch + eh + th, 6))
c, e, t = font(4)
obj(b"/Filter /FlateDecode /Length1 8 0 R /Length2 9 0 R /Length3 10 0 R", zlib.compress(c + e + t, 9))
c, e, t = font(5)
obj(b"/Filter /FlateDecode /Length1 %d /Length2 %d /Length3 %d" % (len(c) - 3, len(e), len(t)), zlib.compress(c + e + t, 1))   # a wrong Length1
def lzw(data, early=1, eod=True):
    """PDF/TIFF LZW as libtiff writes it: codes from the most significant bit, 9 to 12 bits, a clear code first and
    when the table is full; early=0 is PDF's /EarlyChange 0."""
    bits = []
    def emit(code, width): bits.append((code, width))
    table = {bytes([i]): i for i in range(256)}; nxt = 258; width = 9
    emit(256, width); w = b""
    for byte in data:
        wc = w + bytes([byte])
        if wc in table: w = wc; continue
        emit(table[w], width); table[wc] = nxt; nxt += 1
        if nxt == (1 << width) + 1 - early and width < 12: width += 1   # the reader, one entry behind, has 2^width - early
        if nxt == 4094:
            emit(256, width); table = {bytes([i]): i for i in range(256)}; nxt = 258; width = 9
        w = bytes([byte])
    if w: emit(table[w], width)
    if eod: emit(257, width)
    acc = 0; n = 0; out = bytearray()
    for code, width in bits:
        acc = (acc << width) | code; n += width
        while n >= 8: out.append((acc >> (n - 8)) & 255); n -= 8
        acc &= (1 << n) - 1
    if n: out.append((acc << (8 - n)) & 255)
    return bytes(out)
obj(b"/Filter /LZWDecode", lzw(text[:30000]))
obj(b"/Filter [/LZWDecode] /DecodeParms [<< /EarlyChange 0 >>]", lzw(mixed, 0))
obj(b"/Filter /LZWDecode", lzw(runs[:9000], 1, False) + b"\x00\x00tail")   # no end code, bytes after the stream
out = bytearray(b"%PDF-1.4\n")
for k, (dic, s) in enumerate(objs):
    out += b"%d 0 obj\n<< /Length %d %s >>\nstream\n" % (k + 1, len(s), dic) + s + b"\nendstream\nendobj\n"
out += b"trailer\n<< /Size %d >>\n%%%%EOF\n" % (len(objs) + 1)
open("tests/pdfflate/other_encoders.pdf", "wb").write(out)
print(len(objs), "streams,", len(out), "bytes")


# ---- dct.pdf: DCTDecode streams (JPEG files made by macOS sips from generated pictures; the first and the cut one get
# restart intervals from jpegtran, the second has none and stays as it is in the route; the output is committed)
import os, struct, subprocess, tempfile
def png(w, h, f):
    rows = b"".join(b"\x00" + bytes(f(x, y, c) & 255 for x in range(w) for c in range(3)) for y in range(h))
    def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
def jpeg(w, h, f, q, restart):   # restart: MCU rows per restart interval (jpegtran -restart), 0: none (sips writes one)
    d = tempfile.mkdtemp(); a = os.path.join(d, "a.png"); b = os.path.join(d, "a.jpg"); r = os.path.join(d, "r.jpg")
    open(a, "wb").write(png(w, h, f))
    subprocess.run(["sips", "-s", "format", "jpeg", "-s", "formatOptions", str(q), a, "--out", b], check=True, capture_output=True)
    subprocess.run(["jpegtran", "-restart", str(restart), "-outfile", r, b], check=True, capture_output=True); b = r
    return open(b, "rb").read()
# (texture from a hash over ramps, as a photograph has: the fast LZ coder finds nothing in the JPEG (99% of its size)
# and the JPEG coder's stream is 71% of that, inside the direct-path test of codecs/kjpg.c (95% and 78%; photographs
# in the corpus 59% to 76%). smooth_dct.pdf below is the opposite case)
j1 = jpeg(448, 336, lambda x, y, c: (x * (2 + c) // 4 + (y * y) // 90 + ((x // 10) % 3) * 30 + ((((x * 7919 + y * 104729 + c * 31) * 2654435761) >> 22) & 7)), 80, 2)
j2 = jpeg(96, 96, lambda x, y, c: (x * x + y * y) // (40 + 20 * c), 50, 0)
out = bytearray(b"%PDF-1.4\n")
out += b"1 0 obj\n<< /Type /XObject /Subtype /Image /Width 448 /Height 336 /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /DCTDecode /Length %d >>\nstream\n" % len(j1) + j1 + b"\nendstream\nendobj\n"
out += b"2 0 obj\n<< /Type /XObject /Subtype /Image /Width 96 /Height 96 /Filter [/DCTDecode] /Length 3 0 R >>\nstream\r\n" + j2 + b"\r\nendstream\nendobj\n3 0 obj\n%d\nendobj\n" % len(j2)
z1 = zlib.compress(text, 6)
out += b"4 0 obj\n<< /Length %d /Filter /FlateDecode >>\nstream\n" % len(z1) + z1 + b"\nendstream\nendobj\n"
out += b"5 0 obj\n<< /Filter /DCTDecode /Length %d >>\nstream\n" % 3000 + lcg(3, 3000).replace(b"endstream", b"endstreaM") + b"\nendstream\nendobj\n"   # not a JPEG
j3 = jpeg(320, 200, lambda x, y, c: (x * (2 + c) // 4 + (y * y) // 90 + ((x // 10) % 3) * 30 + ((((x * 104729 + y * 7919 + c * 17) * 2654435761) >> 22) & 7)), 80, 1)
out += b"6 0 obj\n<< /Filter /DCTDecode /Length %d >>\nstream\n" % (len(j3) - 700) + j3[:-700] + b"\nendstream\nendobj\n"   # a JPEG cut short
out += b"trailer\n<< /Size 7 >>\n%%EOF\n"
open("tests/pdfflate/dct.pdf", "wb").write(out)
# ---- smooth_dct.pdf: a JPEG the general model codes far better than a JPEG coder does (a smooth synthetic picture,
# with a restart interval so that the JPEG gate accepts it). The route must not make this file larger than the
# ordinary path does (tests/test_pdfroute.c).
js = jpeg(560, 420, lambda x, y, c: (x * 3 + y * 2 + 40 * c + ((x // 16 + y // 16) % 2) * 60), 80, 2)
sm = bytearray(b"%PDF-1.4\n")
sm += b"1 0 obj\n<< /Type /XObject /Subtype /Image /Width 560 /Height 420 /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /DCTDecode /Length %d >>\nstream\n" % len(js) + js + b"\nendstream\nendobj\n"
# Flate streams for a fifth of the file, so that the route takes the file at ultra and the JPEG stream's fate decides
# whether the frame is larger than the ordinary one
smz = [zlib.compress(mixed, 6), zlib.compress(text[:20000] + noise[9000:20000], 6), zlib.compress(filt, 6)]
for k, zz in enumerate(smz):
    sm += b"%d 0 obj\n<< /Length %d /Filter /FlateDecode >>\nstream\n" % (k + 2, len(zz)) + zz + b"\nendstream\nendobj\n"
sm += b"trailer\n<< /Size 5 >>\n%%EOF\n"
open("tests/pdfflate/smooth_dct.pdf", "wb").write(sm)
open("/private/tmp/claude-501/s/940141710752/scratchpad/r2/smooth.jpg", "wb").write(js) if os.path.isdir("/private/tmp/claude-501/s/940141710752/scratchpad/r2") else None
print("smooth_dct.pdf:", len(js), "byte JPEG,", sum(map(len, smz)), "bytes of Flate streams,", len(sm), "bytes")
print("dct.pdf:", len(j1), len(j2), "byte JPEGs,", len(out), "bytes")


# ---- fonts.pdf: sfnt font programs (FontFile2) for the font transform; a generated TrueType font, nothing licensed
def ttf(nglyph, seed):
    rnd = lcg(seed, 16 * nglyph); glyf = bytearray(); offs = [0]; ri = 0
    for g in range(nglyph):
        k = 3 + rnd[ri] % 6; ri += 1
        xs = [1 + rnd[ri + j] % 120 for j in range(k)]; ys = [1 + rnd[ri + 8 + j] % 120 for j in range(k)]; ri += 15
        px = [sum(xs[:j + 1]) for j in range(k)]; py = [sum(ys[:j + 1]) for j in range(k)]
        glyf += struct.pack(">hhhhh", 1, min(px), min(py), max(px), max(py)) + struct.pack(">HH", k - 1, 0) + bytes([0x37] * k) + bytes(xs) + bytes(ys)
        if len(glyf) & 1: glyf.append(0)
        offs.append(len(glyf))
    head = bytearray(54); head[0:4] = b"\x00\x01\x00\x00"; head[12:16] = b"\x5f\x0f\x3c\xf5"; head[18:20] = struct.pack(">H", 1000)
    maxp = struct.pack(">IH", 0x00005000, nglyph)
    hhea = bytearray(36); hhea[0:4] = b"\x00\x01\x00\x00"; hhea[34:36] = struct.pack(">H", nglyph)
    hmtx = b"".join(struct.pack(">Hh", 300 + (rnd[i] % 40) * 10, 1 + rnd[16 * i + 1] % 120) for i in range(nglyph))
    loca = b"".join(struct.pack(">H", o // 2) for o in offs)
    post = bytearray(32); post[0:4] = b"\x00\x03\x00\x00"
    tabs = [(b"glyf", bytes(glyf)), (b"head", bytes(head)), (b"hhea", bytes(hhea)), (b"hmtx", hmtx), (b"loca", loca), (b"maxp", maxp), (b"post", bytes(post))]
    def csum(d):
        d = d + b"\0" * (-len(d) % 4); return sum(struct.unpack(">%dI" % (len(d) // 4), d)) & 0xFFFFFFFF
    out = bytearray(struct.pack(">IHHHH", 0x00010000, 7, 64, 2, 48)); at = 12 + 16 * 7; body = bytearray()
    for tag, d in tabs:
        out += tag + struct.pack(">III", csum(d), at, len(d)); pad = d + b"\0" * (-len(d) % 4); body += pad; at += len(pad)
    return bytes(out + body)
f1, f2 = ttf(1900, 11), ttf(1300, 12)   # the file is over 64 KiB, the smallest PDF the route takes
out = bytearray(b"%PDF-1.4\n")
z1 = zlib.compress(f1, 6); z2 = flushed(f2, 6, zlib.Z_SYNC_FLUSH, 5000); z3 = zlib.compress(text[:12000], 9)
out += b"1 0 obj\n<< /Length %d /Length1 %d /Filter /FlateDecode >>\nstream\n" % (len(z1), len(f1)) + z1 + b"\nendstream\nendobj\n"
out += b"2 0 obj\n<< /Length %d /Length1 %d /Filter /FlateDecode >>\nstream\n" % (len(z2), len(f2)) + z2 + b"\nendstream\nendobj\n"
out += b"3 0 obj\n<< /Length %d /Filter /FlateDecode >>\nstream\n" % len(z3) + z3 + b"\nendstream\nendobj\n"
out += b"trailer\n<< /Size 4 >>\n%%EOF\n"
open("tests/pdfflate/fonts.pdf", "wb").write(out)
print("fonts.pdf:", len(f1), len(f2), "byte fonts,", len(z1), len(z2), "compressed,", len(out), "bytes")

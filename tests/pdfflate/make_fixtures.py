#!/usr/bin/env python3
"""Writes tests/pdfflate/zlib_strategies.pdf: a PDF-shaped file whose streams were made by the system zlib (1.2.12 or
later) at the strategies and the stored-block shapes that src/algo/pdfflate.c rebuilds. Run from the repository root;
the output is committed, so the tests do not need Python. The data is fixed (no clock, no random seed from the OS)."""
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

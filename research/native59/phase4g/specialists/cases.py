"""Local generated development inputs. No fixture discovery."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4g/specialists/cases.py: refusing python -O; its checks are assert statements')
from hashlib import shake_256
from struct import pack, pack_into
import subprocess


def u32(n):
    return pack("<I", n)


def uv(n):
    return bytes([n]) if n < 128 else bytes([128 | (n & 127)]) + uv(n >> 7)


def zz(n):
    return uv(2 * n)


def parquet(work, n, groups=1, compress=True):
    """Compact Thrift, required INT32, one PLAIN V1 page per row group."""
    data = bytearray(b"PAR1")
    rows = bytearray()
    for batch in range(groups):
        raw = b"".join(u32((batch * n + k) * 17 + (k % 7)) for k in range(n))
        if compress:
            (work / "raw").write_bytes(raw)
            subprocess.run([work / "stock", "snappy", work / "raw", work / "body"], check=True)
            body = (work / "body").read_bytes()
        else:
            body = raw
        header = (b"\x15\0\x15" + zz(len(raw)) + b"\x15" + zz(len(body))
                  + b"\x2c\x15" + zz(n) + b"\x15\0\x15\x06\x15\x06\0\0")
        plain_size = zz(len(header) + len(raw))
        meta = (b"\x15\x02\x19\x25\0\x06\x19\x18\x01x\x15" + zz(int(compress))
                + b"\x16" + zz(n) + b"\x16" + plain_size
                + b"\x16" + zz(len(header) + len(body)) + b"\x26" + zz(len(data)) + b"\0")
        rows += (b"\x19\x1c\x26\0\x1c" + meta + b"\0\x16" + plain_size + b"\x16" + zz(n) + b"\0")
        data += header + body
    assert 1 <= groups < 15
    footer = (b"\x15\x02\x19\x2c\x48\x06schema\x15\x02\0\x15\x02\x25\0\x18\x01x\0"
              + b"\x16" + zz(n * groups) + b"\x19" + bytes([groups * 16 + 12]) + rows + b"\0")
    return bytes(data) + footer + u32(len(footer)) + b"PAR1"


class Flat:
    """Small forward writer for the fields used by these Arrow IPC controls."""
    def __init__(self):
        self.s = bytearray(4)

    def pad(self, align=8, extra=0):
        self.s += bytes((-len(self.s) - extra) % align)

    def set(self, at, fmt, *values):
        pack_into("<" + fmt, self.s, at, *values)

    def link(self, at):
        self.set(at, "I", len(self.s) - at)

    def table(self, pointer, size, fields):
        self.pad(2)
        vt = len(self.s)
        self.s += pack("<HH" + "H" * len(fields), 4 + 2 * len(fields), size, *fields)
        self.pad()
        self.link(pointer)
        start = len(self.s)
        self.s += u32(start - vt) + bytes(size - 4)
        return start

    def vector(self, pointer, count, contents):
        self.pad(extra=4)
        self.link(pointer)
        self.s += u32(count)
        start = len(self.s)
        self.s += contents
        return start

    def schema(self, ptr, count):
        schema = self.table(ptr, 8, [0, 4])
        fields = self.vector(schema + 4, count, bytes(count * 4))
        for i in range(count):
            f = self.table(fields + i * 4, 20, [4, 0, 8, 12, 0, 16])
            self.set(f + 8, "B", 2)  # Int
            self.vector(f + 4, 1, bytes([97 + i, 0]))
            t = self.table(f + 12, 8, [4])
            self.set(t + 4, "I", 8)  # unsigned byte
            self.vector(f + 16, 0, b"")

    def message(self, tag, size):
        t = self.table(0, 24, [4, 6, 8, 16])
        self.set(t + 4, "HB", 4, tag)
        self.set(t + 16, "Q", size)
        return t + 8

    def finish(self):
        self.pad()
        return b"\xff" * 4 + u32(len(self.s)) + self.s


def arrow(n, columns, batches=1, compressed_marker=False):
    s = bytearray(b"ARROW1\0\0")
    a = Flat()
    a.schema(a.message(1, 0), columns)
    s += a.finish()
    blocks = bytearray()
    for batch in range(batches):
        body, buffers = bytearray(), bytearray()
        for c in range(columns):
            buffers += pack("<QQQQ", len(body), 0, len(body), n)
            if c % 2:
                body += shake_256(bytes([c, batch])).digest(n)
            else:
                body += bytes((k + n * batch) // 13 % 251 for k in range(n))
            body += bytes(-len(body) % 8)
        a = Flat()
        t = a.table(a.message(3, len(body)), 32, [8, 16, 20, 24 if compressed_marker else 0])
        a.set(t + 8, "Q", n)
        a.vector(t + 16, columns, pack("<QQ", n, 0) * columns)
        a.vector(t + 20, columns * 2, buffers)
        if compressed_marker:  # synthetic rejection probe only
            a.table(t + 24, 4, [])
        m = a.finish()
        blocks += pack("<QI4xQ", len(s), len(m), len(body))
        s += m + body
    s += b"\xff" * 4 + bytes(4)
    a = Flat()
    f = a.table(0, 16, [4, 8, 0, 12])
    a.set(f + 4, "H", 4)
    a.schema(f + 8, columns)
    a.vector(f + 12, batches, blocks)
    a.pad()
    return bytes(s + a.s + u32(len(a.s)) + b"ARROW1")


def generate(work):
    p = parquet(work, 1024, 4)
    a = arrow(256, 4, 8)
    yield "snappy", p, 3
    yield "batches", a, 3
    yield "single", arrow(65536, 1), 3
    for n in (65535, 65536, 65537):
        yield "pair%d" % n, arrow(n, 2), 3 if n < 65536 else 6
    yield "plain", parquet(work, 256, compress=False), 0
    yield "marked", arrow(128, 1, compressed_marker=True), 0
    yield "bad_footer", p[:-8] + b"\xff" * 4 + p[-4:], 0
    yield "bad_magic", a[:-1] + b"!", 0
    yield "tiny63", b"PAR1" + bytes(55) + b"PAR1", 0
    yield "tiny64", b"PAR1" + bytes(56) + b"PAR1", 0

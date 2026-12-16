"""Finite Phase 4I PDF development controls. Inputs are constructed locally, without fixtures."""
import zlib

MIB = 1 << 20
FLOOR = 256 * MIB
AMPLE = 512 * MIB
CASES = ("exact", "flush", "reverse", "adler", "array", "suffix")
PAD = b"+" * 1245813
LOG = b"".join(b"probe/%05d/site=burayda/shift=amber\n" % i for i in range(31127))


def flate(data, flush):
    if not flush:
        return zlib.compress(data, 6)
    encoder = zlib.compressobj(6)
    i = len(data) // 2
    return (encoder.compress(data[:i]) + encoder.flush(zlib.Z_SYNC_FLUSH)
            + encoder.compress(data[i:]) + encoder.flush())


def stream(payload, info=b""):
    return (b"<< " + info + b"/Length %d >>\nstream\n" % len(payload)
            + payload + b"\nendstream")


def page(name):
    if name not in CASES:
        raise ValueError(name)
    a = flate(PAD, False)
    b = flate(LOG, name == "flush")
    if name == "adler":
        b = b[:-1] + bytes([b[-1] ^ 1])
    direct = b"/Type /EmbeddedFile /Filter /FlateDecode "
    alternate = b"/Type /EmbeddedFile /Filter [/FlateDecode] "
    pair = [stream(a, direct), stream(b, alternate if name == "array" else direct)]
    if name == "reverse":
        pair.reverse()
    attachments = []
    for j, filename in enumerate((b"gauge.log", b"pad.bin")):
        obj = 7 + j if name == "reverse" else 8 - j
        attachments.append(b"<< /Type /Filespec /F (%s) /EF << /F %d 0 R >> >>" % (filename, obj))
    objs = [
        b"<< /Type /Catalog /Pages 2 0 R /Names << /EmbeddedFiles << "
        b"/Names [(gauge.log) 5 0 R (pad.bin) 6 0 R] >> >> >>",
        b"<< /Type /Pages /Count 1 /Kids [3 0 R] >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 360 240] "
        b"/Resources << >> /Contents 4 0 R >>",
        stream(b"q 0.13 0.48 0.62 rg 36 95 288 50 re f Q"),
        *attachments, *pair,
    ]
    pdf = b"%PDF-1.6\n%\x81\xcf\x9c\xe2\n"
    xref = b"xref\n0 %d\n0000000000 65535 f \n" % (1 + len(objs))
    for j, obj in enumerate(objs, 1):
        xref += b"%010d 00000 n \n" % len(pdf)
        pdf += b"%d 0 obj\n" % j + obj + b"\nendobj\n"
    if name == "suffix":
        pdf += b"% a later stream marker in a comment\n"
    trailer = b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (1 + len(objs), len(pdf))
    return pdf + xref + trailer


def jobs(name, n, pdx):
    """pdx is the full 4G proved layout length on this very input at ample cap."""
    yield "ample", AMPLE, 1, False
    if name in ("exact", "flush"):
        edge = FLOOR + 2 * MIB + n + pdx
        yield "floor", FLOOR, 1, False
        for label, delta in (("below", -1), ("edge", 0), ("above", 1)):
            yield label, edge + delta, 1, False
        yield "workers", AMPLE, 4, False
    if name == "flush":
        yield "fault", AMPLE, 1, True

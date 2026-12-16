# SPDX-License-Identifier: Apache-2.0
"""Original generated diagnostics only. Every recipe is permanently exposed."""
from hashlib import shake_256


def draw(name, n):
    return shake_256(b"4i/B/" + name.encode("ascii")).digest(n)


def ladder():
    # Distinct, ramp-predicted bytes, plus exactly k isolated repeated pairs.
    # The second distance is the initial b register. Reprice after the first.
    for n in (19, 22, 32, 64):
        for k in (0, 1, 2):
            x = bytearray(range(1, n+1))
            if k:
                x[n//2:n//2+2] = x[2:4]
            if k == 2:
                x[n-3:n-1] = x[n-7:n-5]
            yield f"ladder-{n}-{k}", bytes(x)


def diagnostic():
    # Positions 0,1 at the next epoch reflect 65534,65535. Keep a compressible
    # prefix, unlike a uniform first epoch. The three seams are related.
    p = b"".join(bytes((i % 5, i % 13, v, 97, 98))
                 for i, v in enumerate(draw("cut", 13108)))
    for n in (65535, 65536, 65537):
        yield f"cut-{n}", p[:n]
    yield "edge", p[:65534] + b"QWQW!" + p[7:26000]
    yield "overlap", b"".join(
        bytes((i % 73,))*((i % 137)+3) + b"ca"*22 + bytes((v,))
        for i, v in enumerate(draw("overlap", 618)))
    echo = draw("echo", 154003)
    yield "echo", echo + echo[23:61230] + b"reverse" + echo[1085:12171][::-1]
    yield "translated", b"".join(
        bytes(((v+j*11) & 255 for v in row))
        for j in range(151) for row in (draw("translated", 391),))
    yield "utf8", "".join(
        f"فصل {i} من الكتاب، عدد الصفحات {v}. Où est le livre {i%11}？ 図書館。\n"
        for i, v in enumerate(draw("utf8", 783))).encode()
    yield "sql", "".join(
        f"INSERT INTO a(i,name,val) VALUES ({i},'M''{v % 29}',{v if i % 13 else 'NULL'});\n"
        for i, v in enumerate(draw("sql", 1733))).encode()
    yield "xml", ('<r xmlns:k="urn:k">' + "".join(
        f'<k:p key="{v}" n="{i}">path &amp; size {i*i}</k:p>'
        for i, v in enumerate(draw("xml", 1501))) + "</r>").encode()
    # Hard negative with very weak four-gram support.
    yield "noise", draw("noise", 21467)
    # Each source pair repeats after a gap and a changed third byte.
    y = draw("fragile", 6*3213)
    yield "fragile", b"".join(y[i:i+6] + y[i:i+2] + bytes((255-y[i+2],)) +
                                b":::;" for i in range(0, len(y), 6))

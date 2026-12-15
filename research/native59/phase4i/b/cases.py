"""Public B development generators. Inputs are bytes, not text digits."""
from itertools import product
from random import Random


def words():
    for n in range(3, 8):
        for w in product(range(3), repeat=n):
            if len(set(w)) == 3:
                yield "ternary", bytes(w)
    r = Random(0x4B1102)
    for _ in range(160):
        k = r.randrange(2, 6)
        yield "seeded", bytes(r.randrange(k) for _ in range(r.randrange(12, 20)))
    for _ in range(24):
        k = r.randrange(5, 8)
        yield "longer", bytes(r.randrange(k) for _ in range(r.randrange(32, 41)))
    yield "prior", bytes(map(int, "000111111001101"))


def payloads():
    r = Random(0x4B1103)
    yield "breaks", b"".join(bytes([k, k ^ 83, r.randrange(256)])
                               for k in (r.randrange(13) for _ in range(6144)))
    yield "small", bytes(r.randrange(6) for _ in range(32768))
    yield "records", b"".join(
        f"{i:04d} {i%67:02d} {r.randrange(400):03d} {i//11:03d}\n".encode()
        for i in range(2200))
    yield "uniform", r.randbytes(65538)
    p = r.randbytes(65535)
    yield "seam", p + p[:32768] + p + p[:6]
    yield "tail", bytes(65528) + b"qrstuvqr" + b"st"

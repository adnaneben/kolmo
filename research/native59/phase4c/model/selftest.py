"""Independently digest the complete output of selftest.c."""
import hashlib
import json
import struct
import sys

if not __debug__:
    raise RuntimeError("Assertions required")
counts = [0, 0, 0]
frames = hashlib.sha256()
with open(sys.argv[1], "rb") as f:
    while True:
        header = f.read(8)
        if not header:
            break
        n, z = struct.unpack("<II", header)
        src, encoded, dest = f.read(n), f.read(z), f.read(n)
        assert n == len(src) == len(dest) and z == len(encoded)
        assert hashlib.sha256(src).digest() == hashlib.sha256(dest).digest()
        assert encoded[:4] == b"M4C1"
        frames.update(header + encoded)
        counts[encoded[7] >> 6] += 1
assert sum(counts) == 368 and all(counts)
print(json.dumps(dict(counts=counts, stream_sha256=frames.hexdigest())))

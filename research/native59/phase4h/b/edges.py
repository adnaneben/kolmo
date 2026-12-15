"""Independent SHA and Python read for the large C boundary fixtures. Apache-2.0."""
import ctypes as c
import csv
from hashlib import sha256
import sys
import ref

lib = c.CDLL(sys.argv[1])
rows = csv.writer(sys.stdout, lineterminator="\n")
for size in sys.argv[2:]:
    n = int(size)
    raw = bytes((j*23 ^ (j>>12)) % 5 for j in range(n))
    dest, restored = c.create_string_buffer(n), c.create_string_buffer(n)
    z = lib.h4b_enc(raw, n, dest, n)
    assert z and not lib.h4b_dec(dest, z, restored, n)
    stream = dest.raw[:z]
    independent = ref.decode(stream, n)
    assert raw == independent == restored.raw
    rows.writerow([n, z, *(sha256(x).hexdigest() for x in (raw, stream, independent))])

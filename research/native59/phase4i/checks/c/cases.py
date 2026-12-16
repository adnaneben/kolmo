# SPDX-License-Identifier: Apache-2.0
"""Exposed diagnostics only. No reads of corpus files, names or split manifests."""
from hashlib import shake_256


def seed(name):
    return b"kolmo/4i/checks/c/v1/" + name.encode("ascii")


def draw(name, n):
    return shake_256(seed(name)).digest(n)


def cases():
    # Four jumps at the ULEB128 thresholds, plus one isolated final exception.
    for i in (127, 128, 16383, 16384, 65536):
        yield f"late-{i}", "late", bytes([218]) * i + b"\x00"

    # The modal base can lose if only gap codes are allowed.
    yield "nonmodal", "algebra", (b"A"*128 + b"B"*126)*4 + (b"ABB"*7)
    # A terminating run on each side of the count boundary. One unique exception
    # per 31, with two changes in the modular-difference alphabet for each.
    for k in (127, 128):
        yield f"count-{k}", "count", b"".join(
            bytes(30) + bytes([1+i]) for i in range(k))

    def vectors(label, count, w):
        # Each row has six byte fields including a modular counter, random salts
        # and repeated padding. Different widths imply different row phases.
        salt = draw(label, count*3)
        return [bytes([i % 251, i//251, (13*i+9) % 256]) +
                salt[3*i:3*i+3] + bytes([w])*(w-6) for i in range(count)]

    rows = vectors("rows", 641, 13)
    order = draw("permutation", len(rows)*8)
    perm = sorted(range(len(rows)), key=lambda i: order[8*i:8*i+8])
    yield "ordered", "telemetry", b"".join(rows)
    yield "shuffled", "telemetry", b"".join(rows[i] for i in perm)
    yield "stride-switch", "switch", b"".join(
        row for w in (9, 14, 22) for row in vectors(str(w), 181, w))
    # Front vs back, only one edge padded. Off-grid bursts of bit planes.
    payload = bytes(x & 7 for x in draw("low", 9217))
    yield "front", "padding", bytes(4111) + payload
    yield "back", "padding", payload + bytes(4111)
    # Successive runs change the local slope sharply and repeatedly.
    phase = 0
    drift = bytearray()
    for step, length in ((1, 3217), (248, 99), (13, 2459), (0, 1536), (107, 377)):
        for _ in range(length):
            phase = (phase + step) % 256
            drift.append(phase)
    yield "slope-drift", "drift", bytes(drift)
    # Concatenated headerless PackBits strips, each a 4096-byte page after
    # expansion. All tokens encode repeats of 2..128 bytes. This is a byte
    # fixture, not a TIFF file or test of any production PackBits writer.
    strips = bytearray()
    for page in range(19):
        controls = iter(draw(f"strips-{page}", 4096))
        remaining = 4096
        while remaining:
            length = min(remaining, 2 + next(controls) % 127)
            if remaining - length == 1:
                length = min(remaining, length+1) if length < 128 else 127
            strips.extend((257-length, next(controls)))
            remaining -= length
    yield "packed-pages", "compressed", bytes(strips)

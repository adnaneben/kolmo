# SPDX-License-Identifier: Apache-2.0
"""Phase 4I C. Synthetic byte sources only. No file inputs."""
from hashlib import shake_256


def stream(label, n):
    return shake_256(b"kolmo-i4c-v1/" + label.encode("ascii")).digest(n)


def cases():
    yield "tiny", stream("tiny", 9)
    yield "one-record", stream("short", 19) * 2
    for rate in (1, 8, 64, 177):
        name = f"patch-{rate}"
        n = 12289
        base = stream(name + "/base", 17)
        mask = stream(name + "/mask", n)
        delta = stream(name + "/error", n)
        yield name, bytes(base[i % 17] ^ (delta[i] or 1) if mask[i] < rate
                          else base[i % 17] for i in range(n))

    table = bytearray()
    for row in range(1025):
        # Fixed, diffuse, modulo-256 ramp, carry and rare overwrite fields.
        table.extend(b"IO" + stream(f"field/{row}", 4))
        table.extend(((43 * row + 181) & 255, row >> 3, 255 if row % 97 else 5))
        table.extend(b"/\x7f")
    yield "ragged", bytes(table[:-3])

    n = 16393
    yield "staircase", bytes((i * 23 + 137 + 19 * (i // 701)) % 256
                             for i in range(n))
    patches = bytearray([129]) * n
    for k in range(11):
        start = 55 + 1467 * k
        patches[start:start + 183] = stream(f"island/{k}", 183)
    yield "islands", bytes(patches)
    yield "edge-padding", bytes([27]) * 4033 + stream("middle", 8311) + bytes([27]) * 4021
    yield "drift", stream("pre", 7) * 718 + stream("post", 23) * 433
    yield "wide", stream("wide", 37) * 431
    yield "diffuse", stream("diffuse", 16381)

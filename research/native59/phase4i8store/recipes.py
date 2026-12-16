"""Fixed generated panel. Fresh recipes can run only through the lock-aware driver."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import io
import struct
import zipfile


def noise(seed, lane, size):
    return hashlib.shake_256(f"kolmo-l8store-v1/{seed}/{lane}".encode()).digest(size)


def catalog():
    # key, family, bytes, seed, primary. Alternative edge observations share one family.
    return {
        "dev": (
            ("dictionary", "dictionary", 40960, 109, True),
            ("paths", "paths", 48000, 113, True),
            ("palette", "palette", 32768, 127, True),
            ("channels", "channels", 57344, 131, True),
            ("bursts", "bursts", 61440, 137, True),
            ("slots", "slots", 36864, 139, True),
            ("periodic", "periodic", 18432, 149, True),
            ("noise", "uniform", 49152, 151, True),
            ("zip", "archive", 28672, 157, True),
            ("raster", "image", 32800, 163, True),
            ("text", "text", 20992, 167, True),
            ("edge4095", "edge", 4095, 173, False),
            ("edge4096", "edge", 4096, 173, True),
            ("edge65535", "edge", 65535, 173, False),
        ),
        "fresh": (
            ("paint", "paint", 44800, 179, True),
            ("chains", "chains", 51712, 181, True),
            ("opcodes", "opcodes", 53312, 191, True),
            ("brush", "brush", 29760, 193, True),
            ("couplets", "couplets", 37376, 197, True),
            ("sparse", "sparse", 23552, 199, True),
            ("rotate", "rotate", 46112, 211, True),
            ("edge65536", "upper", 65536, 223, True),
        ),
    }


def development(key, n, seed):
    if key == "dictionary":
        dictionary = [noise(seed, f"entry-{i}", 431) for i in range(73)]
        chunks = [dictionary[(i * i + 13 * i + 11) % 73] if i % 3 else
                  noise(seed, f"patch-{i}", 431) for i in range(n // 431 + 1)]
    elif key == "paths":
        # Random walks assemble overlapping edges from a static labeled graph.
        labels = noise(seed, "vertices", 256 * 48)
        steps = noise(seed, "walk", n // 48 + 1)
        vertex = 0
        chunks = []
        for step in steps:
            vertex = (vertex * 5 + (step % 9) ** 2 + 1) % 256
            chunks.append(labels[48 * vertex:48 * (vertex + 1)])
    elif key == "palette":
        palette = noise(seed, "levels", 89)
        selectors = noise(seed, "positions", n)
        return bytes(palette[v % 89] if i % 11 < 7 else v for i, v in enumerate(selectors))
    elif key == "channels":
        a = noise(seed, "channel-a", n // 4 + 1)
        b = noise(seed, "channel-b", len(a))
        chunks = [bytes((x, b[i], (x + b[i // 3]) & 255, (x ^ (i // 11)) & 255))
                  for i, x in enumerate(a)]
    elif key == "bursts":
        # Insert complete distant copies at a variable cadence in a random carrier.
        carrier = bytearray(noise(seed, "backplane", n))
        for i in range(1, 32):
            start = 405 + i * 1711 + (i * i) % 211
            length = 113 + 3 * i
            source = (i % 7) * 593 + 147
            carrier[start:start + length] = carrier[source:source + length]
        return bytes(carrier)
    elif key == "slots":
        page = noise(seed, "entry-stream", n)
        chunks = [struct.pack("<4I", i, i // 11, i % 7, i // 5) +
                  page[i * 128:i * 128 + 96] + bytes((i % 11,)) * 16
                  for i in range(n // 128)]
    elif key == "periodic":
        motif = b"".join(struct.pack("<h", (i * 187) % 2311 - 1100) for i in range(37))
        chunks = [motif] * (n // len(motif) + 1)
    elif key == "noise":
        return noise(seed, "uniform", n)
    elif key == "zip":
        content = io.BytesIO()
        with zipfile.ZipFile(content, "w", zipfile.ZIP_STORED) as z:
            z.writestr(zipfile.ZipInfo("payload.dat"), noise(seed, "payload", n - 120))
        return content.getvalue()
    elif key == "raster":
        header = b"P5\n# generated PGM!\n256 128\n255\n"
        return header + noise(seed, "pixels", 256 * 128)
    elif key == "text":
        chunks = [f"Thermal conductivity of mineral {i % 29} was plotted on chart {i // 7}.\n".encode()
                  for i in range(n // 40)]
    else:
        return noise(seed, "edge", n)
    return b"".join(chunks)[:n]


def fresh(key, n, seed):
    carrier = noise(seed, key, n)
    if key == "paint":
        # Portion of every second tile is a previously keyed tile fragment.
        tile_width = 160
        return b"".join(carrier[i * tile_width:i * tile_width + tile_width] if i % 2 == 0 else
                        carrier[(i % 9) * 240:(i % 9) * 240 + 48] + carrier[i * tile_width + 48:(i + 1) * tile_width]
                        for i in range(n // tile_width))
    if key == "chains":
        return bytes((v if i % 7 < 4 else carrier[i // 7]) for i, v in enumerate(carrier))
    if key == "opcodes":
        result = bytearray(carrier)
        for i in range(0, n - 10, 52):
            result[i:i + 10] = struct.pack("<HII", i // 52 % 7, i % 73, (n - i) // 1080)
        return bytes(result)
    if key == "brush":
        return bytes((v & 252) if (i // 99) % 2 == 0 else (v & 63) for i, v in enumerate(carrier))
    if key == "couplets":
        return b"".join(a + b + a for i in range(n // 12 + 1)
                        for a, b in [(carrier[4 * i:4 * i + 4], carrier[-4 * i - 8:-4 * i - 4])])[:n]
    if key == "sparse":
        return bytes(v if i % 223 < 39 else 0 for i, v in enumerate(carrier))
    if key == "rotate":
        return b"".join(carrier[3 * i:3 * i + 33] for i in range(n // 33 + 1))[:n]
    if key == "edge65536":
        return carrier
    raise ValueError(key)

"""Preregistered source recipes. The loop in the runner is their only evaluation entry."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import struct
import zlib


def catalog():
    # key, family, size, explicit seed, may contribute to the activation quorum
    return (
        ("fragments", "block-fragments", 52224, 401, True),
        ("remap", "paginated-remap", 57344, 409, True),
        ("knots", "overlapping-phrases", 47104, 419, True),
        ("journal", "independent-records", 53248, 421, True),
        ("channel", "correlated-channel", 45056, 431, True),
        ("adc", "packed-samples", 41280, 433, True),
        ("radix", "restricted-alphabet", 38336, 439, True),
        ("walk", "local-markov-drift", 46080, 443, True),
        ("markup", "structured-control", 22144, 449, False),
        ("pbm", "bitmap-control", 32780, 457, False),
        ("gzip", "container-control", 45056, 461, False),
        ("digest", "random-control", 32000, 463, False),
        ("edge4095", "edge-series", 4095, 467, False),
        ("edge4096", "edge-series", 4096, 467, False),
        ("edge65535", "edge-series", 65535, 467, False),
        ("edge65536", "edge-series", 65536, 467, False),
    )


def stream(seed, name, length):
    key = struct.pack("<I", seed)
    label = f"kolmo/store-eligibility/v1/{name}".encode()
    return b"".join(hashlib.blake2b(label + struct.pack("<I", i), key=key).digest()
                    for i in range((length + 63) // 64))[:length]


def make(key, n, seed):
    if key == "fragments":
        reservoir = stream(seed, "reservoir", 8192)
        # Most bytes are literal; disjoint retransmissions copy short fragments of the reservoir.
        data = bytearray(stream(seed, "fragments", n))
        for i in range(163, n - 128, 379):
            p = (i * 131 + (i >> 2)) % 7900
            m = 29 + i % 41
            data[i:i + m] = reservoir[p:p + m]
            if i + 139 < n:
                data[i + 93:i + 139] = data[i:i + 46]
        return bytes(data)
    if key == "remap":
        pages = [stream(seed, f"page/{k}", 1024) for k in range(31)]
        order = stream(seed, "mapping", 2 * (n // 1024))
        return b"".join(pages[a % 31][:160 + b] + stream(seed, f"new-tail/{i}", 864 - b)
                        for i, (a, b) in enumerate(zip(order[::2], order[1::2])))
    if key == "knots":
        motifs = [stream(seed, f"motif/{k}", 128) for k in range(19)]
        data = stream(seed, "spacers", n)
        chunks = []
        for i in range(n // 64):
            a = data[i * 64]
            shift = a % 73
            chunks.append(data[i * 64:i * 64 + 40] + motifs[a % 19][shift:shift + 24])
        return b"".join(chunks)
    if key == "journal":
        records = []
        salt = stream(seed, "per-record-state", n)
        for i in range(n // 128):
            payload = salt[i * 128:i * 128 + 100]
            records.append(struct.pack("<III", i * 3, zlib.crc32(payload), (i * 7) % 1021) + payload +
                           hashlib.blake2s(payload[:24], digest_size=16).digest())
        return b"".join(records)
    if key == "channel":
        wave = stream(seed, "predictor", n // 8)
        mask = stream(seed, "mask", n)
        return bytes((c ^ wave[(i * 2071) % len(wave)]) if i % 41 < 37 else wave[i // 8]
                     for i, c in enumerate(mask))
    if key == "adc":
        d = stream(seed, "adc-state", n // 3 * 4)
        result = bytearray()
        for i in range(0, len(d), 4):
            a, b = struct.unpack_from("<HH", d, i)
            a = (a ^ (i >> 3)) & 4095
            b = (b ^ ((a << 1) | (i >> 11))) & 4095
            result.extend((a | (b << 12)).to_bytes(3, "little"))
        return bytes(result)
    if key == "radix":
        symbols = b"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_.,:;?!-+=@^%&*(){}[]<>/$#|~"
        return bytes(symbols[h % len(symbols)] for h in stream(seed, "restricted", n))
    if key == "walk":
        d = stream(seed, "deltas", n)
        out = bytearray(n)
        state = 0
        for i, val in enumerate(d):
            state = (state + (val % 9 - 4) + (i // 699) % 16) & 255
            out[i] = state
        return bytes(out)
    if key == "markup":
        header, trailer = b"<entries>\n", b"</entries>\n"
        items = b"".join(f'<entry id="{i}" type="{i % 13}">Delta &amp; stable</entry>\n'.encode()
                         for i in range(340))
        return header + items + b" " * (n - len(header) - len(items) - len(trailer)) + trailer
    if key == "pbm":
        header = b"P4\n512  512\n"
        # 64 bytes per row, 512 rows. Header consumes exactly 12 bytes.
        raster = bytes(((i // 128) * 13 ^ (i // 19) * 7) & 255 for i in range(32768))
        return header + raster
    if key == "gzip":
        # Single uncompressed DEFLATE block in a gzip wrapper, exact portable bytes.
        raw = stream(seed, "gzip-payload", n - 23)
        k = len(raw)
        return b"\x1f\x8b\x08\x00\x00\x00\x00\x00\x00\xff\x01" + struct.pack("<HH", k, k ^ 65535) + raw + struct.pack("<II", zlib.crc32(raw), k)
    if key == "digest":
        return stream(seed, "digest-control", n)
    if key.startswith("edge"):
        data = bytearray(stream(seed, "shared-border-source", n))
        for i in range(803, n - 42, 1009):
            data[i:i + 42] = data[13:55]
        return bytes(data)
    raise ValueError(key)

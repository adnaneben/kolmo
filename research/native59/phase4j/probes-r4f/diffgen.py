# CLAUDE 2026-12-18 (lane R4F): new file, test only. Generator of the differential test of lanes/R4F.md, proof (b):
# inputs below 32 MiB with varied repeat structure, so that the copy prefilter's keep-or-drop decision is exercised
# where lane P's P1 (strict prefix tests at n/8 and n/4) had changed it, and around B3 (31/32 at n/8) and the
# acceptance test (7/8 at the end).
#   python3 -I diffgen.py IDX OUT     writes input number IDX (deterministic: seeded by IDX) to OUT and prints a
#                                     one-line description (kind, n and the parameters).
# Kinds (IDX selects the size class and, with the seed, the kind):
#   onset   pieces of base material; before the onset (a fraction of n: 0 to 3/4) a piece is a copy of earlier
#           content with probability d0 (small), after it with probability d1 (large); copies are taken from the
#           previous piece, from near (within 256 KiB), from anywhere before, or from the part before the onset;
#           optionally every copy is "damaged" every k bytes (so it splits into shorter copies, some below 64);
#   quarter the R4 verifier's shape (p1gen.py) with random material, piece size, EVERY and number of parts
#   ramp    the copy probability rises linearly (or falls) across the input
#   natural a slice of one corpus file, no added repeats; or that slice followed by repeats of its own start
#   noise   random bytes with a share of copies, or copies only late
#   mixed   alternating text, binary and random segments, each with its own copy probability
import random, sys

C = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus/"
TEXT = ["webster", "dickens", "xml", "api.json", "loghub_all.log", "SRR835775.fastq", "energy_test.csv", "wide_test.csv"]
BIN = ["ooffice", "x-ray", "akiyo_cif.y4m", "hubble_deep_field.ppm", "retina.ppm", "magika.onnx",
       "llm_bf16_10mb.safetensors", "owid_energy_f64.npy", "esc50-1-100032-A-0.wav", "population.i64"]
_cache = {}


def src(name):
    if name not in _cache:
        _cache[name] = open(C + name, "rb").read()
    return _cache[name]


def size_of(idx, r):
    # 330 inputs: 0-39 64-256 KiB (no B3), 40-139 256 KiB-1 MiB (B3 and B2), 140-259 1-8 MiB, 260-304 8-16 MiB,
    # 305-329 16 MiB to 32 MiB - 1 (the sampled trial's sample is capped there: lane P's P3)
    def lu(a, b):
        import math
        return int(math.exp(r.uniform(math.log(a), math.log(b))))
    if idx < 40: return lu(65536, 262143)
    if idx < 140: return lu(262144, 1048576)
    if idx < 260: return lu(1048577, 8 << 20)
    if idx < 305: return lu(8 << 20, 16 << 20)
    return r.randint((16 << 20) + 1, (32 << 20) - 1)


class Mat:
    """a stream of fresh base material of one type"""
    def __init__(self, r, kind):
        self.r = r; self.kind = kind
        if kind == "noise":
            self.name = "noise"
        else:
            self.name = r.choice(TEXT if kind == "text" else BIN)
            self.data = src(self.name); self.at = r.randrange(0, max(1, len(self.data) // 2))

    def take(self, k):
        if self.kind == "noise":
            return self.r.randbytes(k)
        if self.at + k > len(self.data):
            self.at = self.r.randrange(0, max(1, len(self.data) - k))
        b = self.data[self.at:self.at + k]; self.at += k
        return b


def damage(b, r, every):
    if not every: return b
    b = bytearray(b)
    for i in range(r.randrange(every), len(b), every):
        b[i] ^= 1 + r.randrange(255)
    return bytes(b)


def copy_from(buf, r, mode, P, lo_end):
    L = len(buf)
    if L < P: return None
    if mode == "prev": s = L - P
    elif mode == "near": s = r.randrange(max(0, L - (256 << 10)), L - P + 1)
    elif mode == "first" and lo_end >= P: s = r.randrange(0, lo_end - P + 1)
    else: s = r.randrange(0, L - P + 1)
    return bytes(buf[s:s + P])


def onset(n, r, desc):
    kind = r.choice(["text", "text", "bin", "noise", "mix"])
    mats = [Mat(r, k) for k in (["text", "bin"] if kind == "mix" else [kind])]
    if kind == "mix" and r.random() < 0.5: mats.append(Mat(r, "noise"))
    on = r.choice([0, 1 / 16, 1 / 8, 3 / 16, 1 / 4, 5 / 16, 3 / 8, 1 / 2, 5 / 8, 3 / 4])
    d0 = r.choice([0, 0.02, 0.05, 0.1, 0.15, 0.25]); d1 = r.choice([0.2, 0.4, 0.6, 0.8, 0.95, 1.0])
    P = r.choice([64, 96, 200, 512, 1024, 4096, 16384, 65536])
    mode = r.choice(["prev", "near", "far", "first"]); dmg = r.choice([0, 0, 0, 40, 100, 300, 2000])
    desc += [f"onset mat={'+'.join(m.name for m in mats)} on={on:.3f} d0={d0} d1={d1} P={P} from={mode} dmg={dmg}"]
    buf = bytearray(); cut = int(n * on)
    while len(buf) < n:
        d = d0 if len(buf) < cut else d1
        piece = None
        if r.random() < d:
            piece = copy_from(buf, r, mode, P, cut)
            if piece is not None: piece = damage(piece, r, dmg)
        if piece is None: piece = r.choice(mats).take(P)
        buf += piece
    return bytes(buf[:n])


def quarter(n, r, desc):
    m = Mat(r, r.choice(["text", "text", "bin", "noise"]))
    P = r.choice([256, 1024, 4096, 16384]); every = r.choice([3, 4, 6, 8, 10, 12, 16, 24, 1000000])
    parts = r.choice([2, 3, 4, 5, 8])
    desc += [f"quarter mat={m.name} P={P} every={every} parts={parts}"]
    q = n // parts; buf = bytearray(); prev = b""
    while len(buf) < q:
        k = len(buf) // P
        piece = prev if (k % every == every - 1 and prev) else m.take(P)
        buf += piece; prev = piece
    q1 = bytes(buf[:q])
    return (q1 * (parts + 1))[:n]


def ramp(n, r, desc):
    m = [Mat(r, r.choice(["text", "bin", "noise"]))]
    P = r.choice([128, 1024, 4096, 16384]); up = r.random() < 0.7
    a, b = (r.choice([0, 0.05, 0.1]), r.choice([0.5, 0.8, 1.0])) if up else (r.choice([0.5, 0.8, 1.0]), r.choice([0, 0.05, 0.1]))
    mode = r.choice(["prev", "near", "far"])
    desc += [f"ramp mat={m[0].name} P={P} {a}->{b} from={mode}"]
    buf = bytearray()
    while len(buf) < n:
        d = a + (b - a) * len(buf) / n
        piece = copy_from(buf, r, mode, P, 0) if r.random() < d else None
        buf += piece if piece is not None else m[0].take(P)
    return bytes(buf[:n])


def natural(n, r, desc):
    name = r.choice(TEXT + BIN); d = src(name)
    if len(d) < n:
        d = (d * (n // len(d) + 1))
    s = r.randrange(0, len(d) - n + 1); x = d[s:s + n]
    late = r.random() < 0.5
    if late:
        f = r.choice([0.25, 0.4, 0.5, 0.6, 0.75]); k = int(n * f)
        head = x[:k]; x = (head + head * (n // max(1, k) + 1))[:n]
        desc += [f"natural {name}@{s} then-repeat-from={f}"]
    else:
        desc += [f"natural {name}@{s}"]
    return x


def noise(n, r, desc):
    late = r.choice([0, 0.125, 0.25, 0.5]); d = r.choice([0.1, 0.3, 0.6, 0.9]); P = r.choice([64, 128, 1024, 8192])
    desc += [f"noise late={late} d={d} P={P}"]
    buf = bytearray(); cut = int(n * late)
    while len(buf) < n:
        piece = copy_from(buf, r, "far", P, 0) if len(buf) >= cut and r.random() < d else None
        buf += piece if piece is not None else r.randbytes(P)
    return bytes(buf[:n])


def mixed(n, r, desc):
    segs = r.randint(2, 8); mats = [Mat(r, r.choice(["text", "bin", "noise"])) for _ in range(segs)]
    ds = [r.choice([0, 0.05, 0.2, 0.5, 0.9]) for _ in range(segs)]; P = r.choice([256, 4096, 16384])
    desc += ["mixed " + " ".join(f"{m.name}:{d}" for m, d in zip(mats, ds)) + f" P={P}"]
    buf = bytearray(); per = n // segs + 1
    for m, d in zip(mats, ds):
        end = min(n, len(buf) + per)
        while len(buf) < end:
            piece = copy_from(buf, r, "far", P, 0) if r.random() < d else None
            buf += piece if piece is not None else m.take(P)
    return bytes(buf[:n])


def main():
    idx, out = int(sys.argv[1]), sys.argv[2]
    r = random.Random(20261218 * 1000 + idx)
    n = size_of(idx, r)
    kinds = [onset] * 5 + [quarter] * 3 + [ramp] * 2 + [natural] * 2 + [noise, mixed, mixed]
    f = r.choice(kinds); desc = []
    x = f(n, r, desc)
    assert len(x) == n
    open(out, "wb").write(x)
    print(f"{idx}\t{n}\t{desc[0]}")


main()

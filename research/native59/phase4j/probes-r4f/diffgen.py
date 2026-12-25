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


# CLAUDE 2026-12-18 (lane R4G): inputs 330-399 are new: 32-64 MiB, where lane P's P7 (now disabled) cut an input into
# two blocks when its halves had different byte histograms. Three groups by idx % 3: related halves (the second half
# holds the first half's content in another byte mix: lines with a suffix, fastq -> FASTA, CSV -> JSON, pieces
# interleaved with other material, or the first half again), unrelated halves (two different materials, each with
# copies of its own), mixed (the second half takes a share of its pieces from the first half, the rest from another
# material; or three parts A B A'). Sizes: uniform in (32 MiB, 64 MiB], with the edges 32 MiB + 1 and 64 MiB.
def size_big(idx, r):
    k = idx - 330
    if k in (0, 1, 2): return (32 << 20) + 1
    if k in (3, 4, 5): return 64 << 20
    return r.randint((32 << 20) + 2, (64 << 20) - 1)


def lines_of(name, r, need):
    d = src(name); at = r.randrange(0, len(d) // 2); at = d.find(b"\n", at) + 1
    out = []; got = 0; ls = d[at:].split(b"\n")[:-1] or d.split(b"\n")
    i = 0
    while got < need:
        ln = ls[i % len(ls)]; out.append(ln); got += len(ln) + 1; i += 1
    return out


def stream(mat, m):
    """m bytes of mat in 64 KiB takes (a file shorter than m is revisited at random places, not cycled)"""
    if mat.kind == "noise": return mat.take(m)
    buf = bytearray()
    while len(buf) < m: buf += mat.take(65536)
    return bytes(buf[:m])


def fit(b, m):
    b = bytes(b)
    return (b * (m // max(1, len(b)) + 1))[:m]


def related(n, r, desc):
    h = n // 2
    kind = r.choice(["suffix", "suffix", "fq2fa", "csv2json", "interleave", "again"])
    if kind == "suffix":
        name = r.choice(["webster", "dickens", "loghub_all.log", "energy_test.csv", "wide_test.csv", "xml"])
        suf = r.choice(["sha", "count", "tabnum"])
        ls = lines_of(name, r, h); a = b"\n".join(ls) + b"\n"
        import hashlib
        b = bytearray(); c = 0
        for ln in ls:
            if suf == "sha": t = b" " + hashlib.sha1(ln).hexdigest().encode()
            elif suf == "count": t = b"\t%d" % c
            else: t = b"\t%d.%03d" % (r.randrange(1 << 20), r.randrange(1000))
            b += ln + t + b"\n"; c += 1
            if len(b) >= n - h: break
        desc += [f"big-related suffix src={name} suffix={suf}"]
        return a[:h] + fit(b, n - h)
    if kind == "fq2fa":
        fq = src("SRR835775.fastq"); s0 = r.randrange(0, len(fq) // 2); s0 = fq.find(b"\n@", s0) + 1
        a = fit(fq[s0:] + fq[:s0], h)
        ls = a.split(b"\n"); b = bytearray(); i = 0
        while i + 1 < len(ls) and len(b) < n - h:
            if ls[i].startswith(b"@"): b += b">" + ls[i][1:] + b"\n" + ls[i + 1] + b"\n"; i += 4
            else: i += 1
        desc += [f"big-related fq2fa at={s0}"]
        return a + fit(b, n - h)
    if kind == "csv2json":
        name = r.choice(["energy_test.csv", "wide_test.csv"]); d = src(name).split(b"\n")
        hdr = d[0].split(b","); ls = lines_of(name, r, h)
        a = b"\n".join(ls) + b"\n"; b = bytearray()
        for ln in ls:
            b += b"{" + b",".join(b'"' + k + b'":"' + v + b'"' for k, v in zip(hdr, ln.split(b","))) + b"}\n"
            if len(b) >= n - h: break
        desc += [f"big-related csv2json src={name}"]
        return a[:h] + fit(b, n - h)
    if kind == "interleave":
        m = Mat(r, r.choice(["text", "bin"])); o = Mat(r, r.choice(["bin", "noise", "text"]))
        P = r.choice([256, 1024, 4096]); a = stream(m, h); b = bytearray(); j = 0
        while len(b) < n - h:
            b += a[j:j + P] + o.take(P); j = (j + P) % (h - P)
        desc += [f"big-related interleave a={m.name} other={o.name} P={P}"]
        return a + fit(b, n - h)
    m = Mat(r, r.choice(["text", "bin"])); a = stream(m, h)
    desc += [f"big-related again a={m.name}"]
    return a + fit(a, n - h)


def own_copies(mat, m, r):
    P = r.choice([256, 4096, 16384]); d = r.choice([0, 0.1, 0.4])
    buf = bytearray()
    while len(buf) < m:
        piece = copy_from(buf, r, "far", P, 0) if r.random() < d else None
        buf += piece if piece is not None else mat.take(P)
    return bytes(buf[:m]), P, d


def unrelated(n, r, desc):
    h = n // 2
    pairs = [("text", "bin"), ("bin", "text"), ("text", "noise"), ("bin", "noise"), ("text", "text"), ("bin", "bin")]
    ka, kb = r.choice(pairs); A = Mat(r, ka); B = Mat(r, kb)
    while kb != "noise" and B.name == A.name: B = Mat(r, kb)
    a, pa, da = own_copies(A, h, r); b, pb, db = own_copies(B, n - h, r)
    desc += [f"big-unrelated a={A.name}(P={pa},d={da}) b={B.name}(P={pb},d={db})"]
    return a + b


def mixedhalves(n, r, desc):
    h = n // 2
    if r.random() < 0.3:
        A = Mat(r, r.choice(["text", "bin"])); B = Mat(r, r.choice(["bin", "noise", "text"]))
        t = n // 3; a = stream(A, t); b = stream(B, t)
        f = r.choice([0.25, 0.5, 1.0]); a2 = a[:int(t * f)]
        desc += [f"big-mixed ABA a={A.name} b={B.name} again={f}"]
        return fit(a + b + a2 + stream(B, n - 2 * t - len(a2)), n)
    A = Mat(r, r.choice(["text", "bin"])); B = Mat(r, r.choice(["bin", "noise", "text"]))
    f = r.choice([0.05, 0.2, 0.5, 0.8]); P = r.choice([1024, 4096, 16384])
    a = stream(A, h); b = bytearray()
    while len(b) < n - h:
        if r.random() < f:
            s0 = r.randrange(0, h - P); b += a[s0:s0 + P]
        else: b += B.take(P)
    desc += [f"big-mixed share={f} a={A.name} b={B.name} P={P}"]
    return a + fit(b, n - h)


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
    if idx >= 330:  # CLAUDE 2026-12-18 (lane R4G): the 32-64 MiB inputs (see size_big())
        n = size_big(idx, r); f = (related, unrelated, mixedhalves)[(idx - 330) % 3]; desc = []
        x = f(n, r, desc)
        assert len(x) == n
        open(out, "wb").write(x)
        print(f"{idx}\t{n}\t{desc[0]}")
        return
    n = size_of(idx, r)
    kinds = [onset] * 5 + [quarter] * 3 + [ramp] * 2 + [natural] * 2 + [noise, mixed, mixed]
    f = r.choice(kinds); desc = []
    x = f(n, r, desc)
    assert len(x) == n
    open(out, "wb").write(x)
    print(f"{idx}\t{n}\t{desc[0]}")


main()

#!/usr/bin/env python3
"""Independent decoder for columnar frames (codec 57), FORMAT.md section 26, in plain Python.

usage: python3 tests/kcol_reference.py [tests/v12 [build/kolmo]]

For every corpus frame whose single block has codec 57 (the frames listed in tests/v12/MANIFEST, the r*/frames.json
files and the codec folders' codecs/*/MANIFEST) it checks the rules of section 26.1 on the outer frame, takes the
nested frame's bytes (the layout), rebuilds the file from the layout as section 26.2 describes, with the Snappy
compressor of section 26.3 written here from that text, and compares the result with the original and with the block
checksum. It also checks the declared figure of section 26.4 against the layout it decoded.

The nested frame is an ordinary version-12 frame, and its coders have their own references (sections 14 to 24). This
script covers what is specific to codec 57, so it asks the kolmo binary given (default build/kolmo) to decode the
nested frame alone; nothing of src/codecs/kcol.c or src/algo/snappy.c runs for that.

It then checks, on layouts it damages itself, that each refusal rule of section 26.2 refuses.
"""
import glob, json, os, struct, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from format_reference import khash64, memd_bytes  # noqa: E402  (FORMAT.md 2.2, 11)


class Corrupt(Exception):
    pass


def need(cond, why):
    if not cond:
        raise Corrupt(why)


M32 = 0xFFFFFFFF
NVAR = 8          # Snappy compressor variants (26.3)
MAXCOL = 4096
NFIX, PERCOL = 6, 4
CTRL, HDRS, LEV, GAP, FOOT, KEEP = range(6)
VAL, LEN, BYT, OTH = range(4)


def ld32(p, i):
    return p[i] | p[i + 1] << 8 | p[i + 2] << 16 | p[i + 3] << 24


# ---- the Snappy compressor (FORMAT.md 26.3)
_CRC = []
for _i in range(256):
    _c = _i
    for _k in range(8):
        _c = (_c >> 1) ^ 0x82F63B78 if _c & 1 else _c >> 1
    _CRC.append(_c)


def table_index(w, ts, tb, v):
    h = v & 3
    if h == 0:
        return ((((0x1E35A7BD * w) & M32) >> 16) & (2 * (ts - 1))) >> 1
    if h == 1:
        c = w ^ (2 * (ts - 1))
        for _ in range(4):
            c = _CRC[c & 0xFF] ^ (c >> 8)
        return (c & (2 * (ts - 1))) >> 1
    if h == 2:
        return (((0x1E35A7BD * w) & M32) >> 18) & (ts - 1)
    return ((0x1E35A7BD * w) & M32) >> (32 - tb)


def put_literal(out, s, a, b):
    n = b - a - 1
    if n < 60:
        out.append(n << 2)
    else:
        c = 1 if n < 256 else 2 if n < 65536 else 3 if n < (1 << 24) else 4
        out.append((59 + c) << 2)
        out += n.to_bytes(c, "little")
    out += s[a:b]


def put_copy1(out, off, ln):   # 4 <= ln <= 64
    if ln < 12 and off < 2048:
        out.append(1 | (ln - 4) << 2 | (off >> 8) << 5); out.append(off & 255)
    else:
        out.append(2 | (ln - 1) << 2); out.append(off & 255); out.append(off >> 8)


def put_copy(out, off, ln):
    if ln >= 12:
        while ln >= 68:
            put_copy1(out, off, 64); ln -= 64
        if ln > 64:
            put_copy1(out, off, 60); ln -= 60
    put_copy1(out, off, ln)


def fragment(s, base, n, out, v, maxb):
    """one fragment s[base, base + n), n <= 65536; positions below are relative to base"""
    tb = 8
    while tb < maxb and (1 << tb) < n:
        tb += 1
    ts = 1 << tb
    tab = [0] * ts
    w32 = lambda i: ld32(s, base + i)
    ip = 0; end = n
    if n >= 15:
        limit = end - 15
        done = False
        while not done:
            next_emit = ip; ip += 1
            skip = 32
            while True:                                   # scan for a 4-byte match
                w = w32(ip); h = table_index(w, ts, tb, v)
                if v & 4:
                    step = skip >> 5; skip += 1
                else:
                    step = skip >> 5; skip += step
                nxt = ip + step
                if nxt > limit:
                    ip = next_emit; done = True; break
                cand = tab[h]; tab[h] = ip
                if w32(cand) == w:
                    break
                ip = nxt
            if done:
                break
            put_literal(out, s, base + next_emit, base + ip)
            while True:                                   # copies, while the next position matches too
                b = ip; p = cand + 4; q = ip + 4
                while q < end and s[base + p] == s[base + q]:
                    p += 1; q += 1
                ip = q
                put_copy(out, b - cand, q - b)
                if ip >= limit:
                    done = True; break
                tab[table_index(w32(ip - 1), ts, tb, v)] = ip - 1
                h = table_index(w32(ip), ts, tb, v)
                cand = tab[h]; tab[h] = ip
                if w32(ip) != w32(cand):
                    break
    if ip < end:
        put_literal(out, s, base + ip, base + end)


def snappy_compress(s, v):
    out = bytearray(); x = len(s)
    while x >= 128:
        out.append((x & 127) | 128); x >>= 7
    out.append(x)
    maxb = 14 if (v & 3) >= 2 else 15
    pos = 0
    while pos < len(s):
        f = min(len(s) - pos, 65536)
        fragment(s, pos, f, out, v, maxb)
        pos += f
    return bytes(out)


def scratch_of(ul):   # 26.4: the scratch of a Snappy page of ul uncompressed bytes
    return ul + 1 + 32 + ul + ul // 6


# ---- the layout (FORMAT.md 26.2)
class Rd:
    def __init__(self, p, a, b): self.p, self.i, self.e = p, a, b

    def uv(self):
        v = 0
        for k in range(10):
            need(self.i < self.e, "varint past the end of its stream")
            c = self.p[self.i]; self.i += 1
            v |= (c & 127) << (7 * k)
            if not c & 128:
                return v & ((1 << 64) - 1)
        raise Corrupt("varint longer than 10 bytes")

    def take(self, n):
        need(n <= self.e - self.i, "read past the end of a stream")
        b = self.p[self.i:self.i + n]; self.i += n
        return b

    def left(self): return self.e - self.i


def inverse(t, n):
    """the file of n bytes a layout rebuilds, and the scratch of its largest Snappy page"""
    need(len(t) >= 5 and t[:4] == b"KCL1", "layout magic")
    H = Rd(t, 4, len(t))
    ncol = H.uv(); need(ncol <= MAXCOL, "column count")
    ns = NFIX + PERCOL * ncol
    lens = []
    for _ in range(ns):
        ln = H.uv(); need(ln <= len(t), "stream length"); lens.append(ln)
    need(sum(lens) == len(t) - H.i, "stream lengths do not add up to the layout")
    S = []; off = H.i
    for ln in lens:
        S.append(Rd(t, off, off + ln)); off += ln
    C = S[CTRL]; out = bytearray(); smax = 0
    while True:
        op = C.uv()
        if op == 2:
            break
        if op == 0:
            a = C.uv(); need(a <= n - len(out), "gap past the file"); out += S[GAP].take(a); continue
        if op == 3:
            col = C.uv(); need(col < ncol, "column"); a = C.uv(); need(a <= n - len(out), "buffer past the file")
            out += S[NFIX + PERCOL * col + VAL].take(a); continue
        need(op == 1, "op")
        hl = C.uv(); need(hl <= n - len(out), "page header past the file"); out += S[HDRS].take(hl)
        form = C.uv()
        if form == 0:
            a = C.uv(); need(a <= n - len(out), "kept page past the file"); out += S[KEEP].take(a); continue
        need(form <= 2, "form")
        var = 0
        if form == 2:
            var = C.uv(); need(var < NVAR, "variant")
        col = C.uv(); need(col < ncol, "column")
        pre = C.uv(); lev = C.uv(); kind = C.uv(); need(kind <= 2, "kind"); cnt = C.uv()
        need(pre <= n - len(out), "levels past the file"); out += S[LEV].take(pre)
        cs = S[NFIX + PERCOL * col: NFIX + PERCOL * col + PERCOL]
        if kind == 2:
            need(cnt <= cs[LEN].left() // 4, "more values than lengths")
            by = sum(ld32(t, cs[LEN].i + 4 * k) for k in range(cnt))
            need(by <= cs[BYT].left(), "more value bytes than the stream holds")
            ulen = lev + 4 * cnt + by
        else:
            ulen = lev + cnt
        need(ulen <= len(t), "page larger than the layout")
        if form == 1:
            need(ulen <= n - len(out), "page past the file")
        else:
            smax = max(smax, scratch_of(ulen))
        u = bytearray(S[LEV].take(lev))
        if kind == 2:
            for _ in range(cnt):
                l4 = cs[LEN].take(4); u += l4; u += cs[BYT].take(ld32(l4, 0))
        else:
            u += cs[VAL if kind == 1 else OTH].take(cnt)
        if form == 1:
            out += u
        else:
            z = snappy_compress(bytes(u), var)
            need(len(z) <= n - len(out), "Snappy page past the file")
            out += z
    need(S[FOOT].left() == n - len(out), "the footer does not end the file")
    out += S[FOOT].take(S[FOOT].left())
    for r in S:
        need(r.left() == 0, "a stream is not used up")
    return bytes(out), smax


def layout_max(n):
    return 10 * n + (1 << 20)


def columnar_frame(f, orig, kolmo):
    """checks one codec-57 frame against its original; returns the layout"""
    nb = struct.unpack_from("<I", f, 20)[0]; o = struct.unpack_from("<Q", f, 12)[0]
    raw, comp, ck, codec, tflag = struct.unpack_from("<IIIBB", f, 32)
    need(nb == 1 and codec == 57 and raw == o and tflag == 0 and not f[10] & 1, "columnar frame shape (26.1)")
    pay = f[48:48 + comp]
    need(comp > 4 + 48 and pay[:4] == b"\0\0\0\0", "plan prefix")
    g = pay[4:]
    need(g[:4] == b"CZN1", "nested frame")
    need(not (struct.unpack_from("<I", g, 20)[0] == 1 and g[44] in (20, 57)), "nested video or columnar frame")
    tn = struct.unpack_from("<Q", g, 12)[0]
    need(0 < tn <= layout_max(raw), "layout length")
    need(f[11] != 0, "a columnar frame declares its working set")
    own = memd_bytes(g[11]) + 2 * raw + tn
    need(own <= memd_bytes(f[11]), "declared figure below the frame's buffers (26.4)")
    r = subprocess.run([kolmo, "-d", "-c"], input=g, capture_output=True)
    need(r.returncode == 0 and len(r.stdout) == tn, "the nested frame does not decode to the layout")
    out, smax = inverse(r.stdout, raw)
    need(own + smax <= memd_bytes(f[11]), "declared figure below the page scratch (26.4)")
    need(out == orig, "bytes differ from the original")
    need((khash64(out, 0x637A6E31) & M32) == ck, "block checksum")
    return r.stdout


def refusals(t, n):
    """every rule of 26.2 on a valid layout t of a file of n bytes: each damaged copy must be refused"""
    good, _ = inverse(t, n)
    cases = {"magic": b"KCL2" + t[4:], "cut": t[:-1], "one more byte": t + b"\0", "file one byte longer": None,
             "file one byte shorter": None}
    H = Rd(t, 4, len(t)); ncol = H.uv(); h0 = H.i
    lens = [H.uv() for _ in range(NFIX + PERCOL * ncol)]
    body = H.i
    b = bytearray(t); b[h0] ^= 1; cases["a stream length changed"] = bytes(b)
    b = bytearray(t); b[4] = (b[4] + 1) & 127; cases["column count changed"] = bytes(b)
    if lens[CTRL]:
        for name, val in (("op 4", 4), ("op 2 first", 2)):
            b = bytearray(t); b[body] = val; cases[name] = bytes(b)
    n_bad = 0
    for name, c in cases.items():
        try:
            if c is None:
                inverse(t, n + 1 if "longer" in name else n - 1)
            else:
                inverse(c, n)
            sys.exit("columnar reference accepted a broken layout: " + name)
        except (Corrupt, IndexError):
            n_bad += 1
    return n_bad


def self_test():
    # Snappy compressor: every variant's output must be a valid Snappy stream of its input (decoded here)
    def snappy_decode(z):
        v = 0; i = 0; k = 0
        while True:
            c = z[i]; i += 1; v |= (c & 127) << (7 * k); k += 1
            if not c & 128: break
        out = bytearray()
        while i < len(z):
            t = z[i]; i += 1
            if t & 3 == 0:
                ln = (t >> 2) + 1
                if ln > 60:
                    c = ln - 60; ln = int.from_bytes(z[i:i + c], "little") + 1; i += c
                out += z[i:i + ln]; i += ln; continue
            if t & 3 == 1: ln = ((t >> 2) & 7) + 4; off = (t >> 5) << 8 | z[i]; i += 1
            elif t & 3 == 2: ln = (t >> 2) + 1; off = z[i] | z[i + 1] << 8; i += 2
            else: ln = (t >> 2) + 1; off = ld32(z, i); i += 4
            assert 0 < off <= len(out)
            for _ in range(ln): out.append(out[-off])
        assert len(out) == v
        return bytes(out)
    s = 1; data = bytearray()
    for i in range(150000):
        s = (s * 6364136223846793005 + 1442695040888963407) & ((1 << 64) - 1)
        data.append((s >> 60) + 97 if i % 700 < 500 else (s >> 33) & 255)
    data = bytes(data) + b"abcabcabc" * 3000
    for ln in (0, 1, 14, 15, 16, 300, 65535, 65536, 65537, len(data)):
        for v in range(NVAR):
            z = snappy_compress(data[:ln], v)
            assert snappy_decode(z) == data[:ln], (ln, v)
            assert len(z) <= 32 + ln + ln // 6


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "v12")
    kolmo = sys.argv[2] if len(sys.argv) > 2 else "build/kolmo"
    self_test()
    entries = [l.split()[:2] for l in open(os.path.join(root, "MANIFEST")) if l.strip()]
    for mf in sorted(glob.glob(os.path.join(root, "codecs", "*", "MANIFEST"))):   # codec folders, root-relative paths
        entries += [l.split()[:2] for l in open(mf) if l.strip()]
    for rel in sorted(d for d in os.listdir(root) if d.startswith("r") and os.path.isdir(os.path.join(root, d))):
        for e in json.load(open(os.path.join(root, rel, "frames.json")))["frames"]:
            entries.append([rel + "/" + e["file"], rel + "/" + e["input"]])
    n = 0; nref = 0; bad = []; seen = set()
    for fr, og in entries:
        if fr in seen: continue
        seen.add(fr)
        f = open(os.path.join(root, fr), "rb").read()
        if f[:4] != b"CZN1" or len(f) < 48 or struct.unpack_from("<I", f, 20)[0] != 1 or f[44] != 57: continue
        o = open(os.path.join(root, og), "rb").read()
        try:
            t = columnar_frame(f, o, kolmo); n += 1
            nref += refusals(t, len(o))
        except (Corrupt, IndexError, struct.error) as e: bad.append("%s: %s" % (fr, e))
    for b in bad: print(b)
    if bad or not n: sys.exit("KCOL REFERENCE FAILED (%d problems, %d columnar frames)" % (len(bad), n))
    print("KCOL REFERENCE PASSED (%d columnar frames rebuilt to their originals, %d damaged layouts refused)" % (n, nref))


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Independent decoder for kjpg (codec 52), FORMAT.md section 26, in plain Python.

usage: python3 tests/kjpg_reference.py [tests/v12]

Decodes every codec-52 block of the pinned frames (tests/v12/codecs/kjpg/frames.json, and any in tests/v12/r*) and compares it with the original, then
the bare kjpg streams of tests/vectors/kjpg (variants the frames lack; the originals are in tests/jpeg), which must
still have the SHA-256 that vectors.json records. The only data it takes from the source tree is the priming header,
src/codecs/kjpg_prime.inc (FORMAT.md 26.4).
"""
import json, os, re, struct, sys
from array import array

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import coder_reference as R  # noqa: E402

need, Corrupt = R.need, R.Corrupt
ALL = 0xFFFFFFFF


def tdiv(a, b):   # C division, truncating toward zero (b > 0)
    return a // b if a >= 0 else -((-a) // b)


def rdiv(a, b):   # rounded division, halves away from zero (b > 0)
    return (a + b // 2) // b if a >= 0 else -((-a + b // 2) // b)


def clamp(v, lo, hi): return lo if v < lo else hi if v > hi else v


# ---- tables (FORMAT.md 26.5)
ZZ = [0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
      35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63]
IZ = [0] * 64
for _k, _n in enumerate(ZZ): IZ[_n] = _k
BASIS = [[2896, 2896, 2896, 2896, 2896, 2896, 2896, 2896],
         [4017, 3406, 2276, 799, -799, -2276, -3406, -4017],
         [3784, 1567, -1567, -3784, -3784, -1567, 1567, 3784],
         [3406, -799, -4017, -2276, 2276, 4017, 799, -3406],
         [2896, -2896, -2896, 2896, 2896, -2896, -2896, 2896],
         [2276, -4017, 799, 3406, -3406, -799, 4017, -2276],
         [1567, -3784, 3784, -1567, -1567, 3784, -3784, 1567],
         [799, -2276, 3406, -4017, 4017, -3406, 2276, -799]]
_T33 = [1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047,
        2549, 2994, 3348, 3607, 3785, 3901, 3975, 4024, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094]
SQ = []
for _i in range(4096):
    _d = _i - 2048; _w = _d & 127; _k = (_d >> 7) + 16
    SQ.append(4095 if _k >= 32 else (_T33[_k] * (128 - _w) + _T33[_k + 1] * _w + 64) >> 7)
ST = [0] * 4096
_pi = 0
for _x in range(-2047, 2048):
    _v = SQ[_x + 2048]
    for _j in range(_pi, _v + 1): ST[_j] = _x
    _pi = _v + 1
for _j in range(_pi, 4096): ST[_j] = 2047
DT = [131072 // (2 * i + 3) for i in range(256)]
AP0 = [SQ[4095 if j == 32 else j * 128] * 16 for j in range(33)]
W0 = 8000


def bitlen(v): return v.bit_length()


def bk(m, cap):   # two buckets per octave
    if m < 4: b = m
    else:
        l = m.bit_length(); b = 2 * l - 2 + ((m >> (l - 2)) & 1)
    return cap if b > cap else b


def b8(m):
    b = (m - 1).bit_length() + 1 if m else 0
    return 7 if b > 7 else b


def sgn(v): return 1 if v > 0 else 2 if v < 0 else 0


def sbk(v):
    if not v: return 0
    b = bk(abs(v), 16)
    return b if v > 0 else 16 + b


def prime_bytes():
    src = open(os.path.join(HERE, "..", "src", "codecs", "kjpg_prime.inc")).read()
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", src))


PRIME = prime_bytes()
need(len(PRIME) == 623, "priming header")

# ---- the counter tables (FORMAT.md 26.6): name -> dimensions; a counter is addressed by its table and indices
TABLES = [("h1", (65536,)), ("h2", (262144,)), ("h3", (262144,)),
          ("z0", (2, 64, 12, 12, 12)), ("z1", (2, 64, 8, 8, 12)), ("z2", (2, 64, 8, 6, 12)), ("z3", (2, 64, 8, 8, 12)),
          ("z4", (2, 12, 4, 8, 12)), ("z5", (2, 64, 12, 12)), ("z6", (3, 64, 12)), ("z7", (2, 64, 33, 4, 12)),
          ("z8", (2, 64, 33, 4, 12)), ("z9", (2, 64, 16, 3, 12)), ("z10", (2, 64, 32, 4, 12)),
          ("zsg", (2, 64, 3, 3, 6)), ("zma", (2, 64, 16, 16)), ("zs0", (2, 64, 33, 4)), ("zs1", (2, 64, 33, 4)),
          ("zs2", (2, 64, 3, 3, 3)),
          ("zm0", (2, 64, 12, 8)), ("zm1", (2, 64, 8, 8)), ("zm2", (2, 64, 12)), ("zm3", (3, 64, 8)), ("zm4", (2, 64, 65)),
          ("d0", (2, 20, 18)), ("d1", (2, 12, 12, 18)), ("d2", (2, 12, 6, 18)), ("d3", (3, 12, 18)), ("d4", (2, 33, 18)),
          ("dsg", (2, 33, 3)), ("dma", (2, 18, 18))]


class Model:
    """Counters, mixer weights, adaptive maps and the range decoder of one part."""

    def __init__(self, data):
        self.base = {}; self.dims = {}; n = 0
        for name, dims in TABLES:
            self.base[name] = n; self.dims[name] = dims
            size = 1
            for d in dims: size *= d
            n += size
        self.P = array("H", [32768]) * n    # slow probability of a 1, in 1/65536
        self.Q = array("H", [32768]) * n    # fast probability
        self.N = bytearray(n)               # updates so far, capped at 250
        self.weights = {}                   # (set name, indices) -> 24 weights (offsets from W0; the last used is the bias)
        self.maps = {}                      # (map name, indices) -> 33 points
        self.hw = [0] * (256 * 4 + 4)       # the metadata mixer's weights: node n uses cells 4n .. 4n + 6 (26.4)
        self.d = data; self.pos = 0; self.over = 0
        self.x1 = 0; self.x2 = 0xFFFFFFFF; self.x = 0
        for _ in range(4): self.x = (self.x << 8) | self.byte()
        self.over = 0

    def byte(self):
        if self.pos < len(self.d):
            self.pos += 1; return self.d[self.pos - 1]
        self.over += 1; return 0

    def at(self, name, *idx):
        i = 0
        for k, d in zip(idx, self.dims[name]):
            i = i * d + k
        rest = len(self.dims[name]) - len(idx)
        for d in self.dims[name][len(idx):]: i *= d
        return self.base[name] + i

    def w(self, name, *idx):
        k = (name,) + idx; v = self.weights.get(k)
        if v is None: v = self.weights[k] = [0] * 24
        return v

    def ap(self, name, *idx):
        k = (name,) + idx; v = self.maps.get(k)
        if v is None: v = self.maps[k] = list(AP0)
        return v

    def decode(self, p):   # p: 12-bit probability of a 1
        x1 = self.x1; x2 = self.x2
        xm = x1 + ((x2 - x1) >> 12) * p
        bit = 1 if self.x <= xm else 0
        if bit: x2 = xm
        else: x1 = xm + 1
        while not ((x1 ^ x2) & 0xFF000000):
            self.x = ((self.x << 8) & 0xFFFFFFFF) | self.byte()
            x1 = (x1 << 8) & 0xFFFFFFFF; x2 = ((x2 << 8) & 0xFFFFFFFF) | 255
        self.x1 = x1; self.x2 = x2
        return bit

    def update(self, c, bit):
        P = self.P; Q = self.Q; N = self.N
        t = 65535 if bit else 0
        p = P[c]; n = N[c]
        P[c] = p + (((t - p) * DT[n]) >> 16)
        if n < 250: N[c] = n + 1
        f = Q[c]; Q[c] = f + ((t - f) >> 4)

    def bit1(self, c):   # one bit under one counter
        p = clamp(self.P[c] >> 4, 1, 4094)
        bit = self.decode(p); self.update(c, bit); return bit

    def mix(self, cs, w, wo=0, w2=None, ap=None):
        """One bit under the counters cs, mixed by the weights w[wo:], optionally a second set and an adaptive map."""
        P = self.P; Q = self.Q
        st = []
        for c in cs:
            st.append(ST[P[c] >> 4]); st.append(ST[Q[c] >> 4])
        n = len(st)
        dot = w[wo + n] * 256
        for i in range(n): dot += (w[wo + i] + W0) * st[i]
        d = clamp(dot >> 16, -2047, 2047)
        p1 = SQ[d + 2048]
        if w2 is not None:
            dot = w2[n] * 256
            for i in range(n): dot += (w2[i] + W0) * st[i]
            d2 = clamp(dot >> 16, -2047, 2047)
            p2 = SQ[d2 + 2048]; d = (d + d2) >> 1
        p = SQ[d + 2048]
        if ap is not None:
            x = d + 2048; ai = x >> 7; aw = x & 127
            p = (p + ((ap[ai] * (128 - aw) + ap[ai + 1] * aw) >> 11) + 1) >> 1
        bit = self.decode(clamp(p, 1, 4094))
        err = ((bit << 12) - p1) * 12
        for i in range(n): w[wo + i] += (st[i] * err + 0x4000) >> 15
        w[wo + n] += (256 * err + 0x4000) >> 15
        if w2 is not None:
            err = ((bit << 12) - p2) * 12
            for i in range(n): w2[i] += (st[i] * err + 0x4000) >> 15
            w2[n] += (256 * err + 0x4000) >> 15
        for c in cs: self.update(c, bit)
        if ap is not None:
            t = 65535 if bit else 0
            ap[ai] += (t - ap[ai]) >> 6; ap[ai + 1] += (t - ap[ai + 1]) >> 6
        return bit


def hmix(a, b):
    h = (a * 0x9E3779B1 + b * 0x85EBCA6B) & 0xFFFFFFFF
    return h ^ (h >> 15)


def meta_byte(M, hist, value):
    """One metadata byte under the three order contexts; value None: decode it, else only train on it (priming)."""
    c1 = hist & 255; c2 = hist & 0xFFFF; c3 = hist & 0xFFFFFF
    node = 1
    for i in range(7, -1, -1):
        cs = [M.base["h1"] + (c1 << 8 | node), M.base["h2"] + (hmix(c2, node) & 0x3FFFF),
              M.base["h3"] + (hmix((c3 + 0x1000000) & 0xFFFFFFFF, node) & 0x3FFFF)]
        if value is None: bit = M.mix(cs, M.hw, 4 * node)
        else:
            bit = (value >> i) & 1
            for c in cs: M.update(c, bit)
        node = node * 2 + bit
    return node & 255


# ---- JPEG structure (FORMAT.md 26.3)
class Huff:
    def __init__(self, bits, vals):
        self.code = {}; code = 0; k = 0
        for l in range(1, 17):
            for _ in range(bits[l - 1]):
                v = vals[k]
                if v not in self.code: self.code[v] = (code, l)
                k += 1; code += 1
            need(code <= (1 << l), "Huffman table: too many codes of one length")
            code <<= 1


class Frame:
    def __init__(self, limit):
        self.sof = -1; self.limit = limit; self.q = [[0] * 64 for _ in range(4)]; self.mq = None
        self.dc = [None] * 4; self.ac = [None] * 4; self.ri = 0; self.comps = []; self.nblocks = 0

    def segment(self, m, s):
        """One marker segment with payload s: 0 read or skipped, 1 a scan header; refuses what the codec does not code."""
        sl = len(s)
        if m == 0xDB:
            p = 0
            while p < sl:
                pq = s[p] >> 4; tq = s[p] & 15; nd = 1 + 64 * (pq + 1)
                need(tq <= 3 and pq <= 1 and sl - p >= nd, "DQT")
                self.q[tq] = [(s[p + 1 + 2 * i] << 8 | s[p + 2 + 2 * i]) if pq else s[p + 1 + i] for i in range(64)]
                p += nd
            return 0
        if m == 0xC4:
            p = 0
            while p < sl:
                need(sl - p >= 17, "DHT")
                tc = s[p] >> 4; th = s[p] & 15; tot = sum(s[p + 1:p + 17])
                need(tc <= 1 and th <= 3 and tot <= 256 and sl - p >= 17 + tot, "DHT")
                (self.ac if tc else self.dc)[th] = Huff(s[p + 1:p + 17], s[p + 17:p + 17 + tot])
                p += 17 + tot
            return 0
        if m == 0xDD:
            need(sl == 2, "DRI"); self.ri = s[0] << 8 | s[1]; return 0
        if m in (0xC0, 0xC1, 0xC2):
            need(self.sof < 0 and sl >= 6 and s[0] == 8, "SOF")
            Y = s[1] << 8 | s[2]; X = s[3] << 8 | s[4]; nc = s[5]
            need(X and Y and 1 <= nc <= 4 and sl == 6 + 3 * nc, "SOF")
            comps = []
            for i in range(nc):
                c = {"id": s[6 + 3 * i], "h": s[7 + 3 * i] >> 4, "v": s[7 + 3 * i] & 15, "tq": s[8 + 3 * i]}
                need(1 <= c["h"] <= 4 and 1 <= c["v"] <= 4 and c["tq"] <= 3, "SOF component")
                need(all(o["id"] != c["id"] for o in comps), "SOF component id")
                comps.append(c)
            hmax = max(c["h"] for c in comps); vmax = max(c["v"] for c in comps)
            self.mcux = (X + 8 * hmax - 1) // (8 * hmax); self.mcuy = (Y + 8 * vmax - 1) // (8 * vmax)
            nb = 0
            for c in comps:
                c["bw"] = self.mcux * c["h"]; c["bh"] = self.mcuy * c["v"]
                c["nbw"] = ((X * c["h"] + hmax - 1) // hmax + 7) // 8; c["nbh"] = ((Y * c["v"] + vmax - 1) // vmax + 7) // 8
                nb += c["bw"] * c["bh"]
            need(nb <= 2 * self.limit + 65536 and nb <= 1 << 24, "frame larger than the part allows")
            self.sof = m - 0xC0; self.comps = comps; self.nblocks = nb
            return 0
        if m == 0xDA:
            need(self.sof >= 0 and sl >= 1, "SOS")
            ns = s[0]
            need(1 <= ns <= 4 and sl == 4 + 2 * ns, "SOS")
            self.sc = []; self.td = []; self.ta = []
            for i in range(ns):
                k = [j for j, c in enumerate(self.comps) if c["id"] == s[1 + 2 * i]]
                need(k and k[0] not in self.sc, "SOS component")
                self.sc.append(k[0]); self.td.append(s[2 + 2 * i] >> 4); self.ta.append(s[2 + 2 * i] & 15)
                need(self.td[i] <= 3 and self.ta[i] <= 3, "SOS table")
            self.Ss = s[1 + 2 * ns]; self.Se = s[2 + 2 * ns]; self.Ah = s[3 + 2 * ns] >> 4; self.Al = s[3 + 2 * ns] & 15
            if self.sof != 2:
                need(self.Ss == 0 and self.Se == 63 and not self.Ah and not self.Al, "sequential scan parameters")
                need(all(self.dc[t] and self.ac[u] for t, u in zip(self.td, self.ta)), "scan without its tables")
            else:
                need(self.Ss <= self.Se <= 63 and self.Al <= 13 and self.Ah <= 13, "progressive scan parameters")
                if self.Ss == 0:
                    need(self.Se == 0, "DC scan with AC coefficients")
                    if not self.Ah: need(all(self.dc[t] for t in self.td), "scan without its tables")
                else: need(ns == 1 and self.ac[self.ta[0]], "AC scan")
            need(self.scan_mcus() > 0, "empty scan")
            return 1
        need(not (0xC3 <= m <= 0xCF or m in (0xDC, 0xDE, 0xDF)), "a JPEG process the codec does not code")
        return 0

    def scan_mcus(self):
        if len(self.sc) == 1:
            c = self.comps[self.sc[0]]; return c["nbw"] * c["nbh"]
        return self.mcux * self.mcuy


def walk(meta, limit, maxscan, left=None):
    """The marker segments of the metadata: yields (position after the segment, frame) at each scan header.
    left: a one-item list, the scan work left to the stream; what the scans take is taken off it."""
    F = Frame(limit); n = len(meta); p = 2; nscan = 0; work = 0
    need(n >= 4 and meta[0] == 0xFF and meta[1] == 0xD8, "metadata does not start a JPEG file")
    while nscan < maxscan:
        if p + 4 > n or meta[p] != 0xFF: break
        m = meta[p + 1]
        if m == 0xFF: p += 1; continue
        if m in (0xD9, 0xD8) or 0xD0 <= m <= 0xD7 or m <= 1: break
        L = meta[p + 2] << 8 | meta[p + 3]
        if L < 2 or L > n - p - 2: break
        r = F.segment(m, meta[p + 4:p + 2 + L])
        p += 2 + L
        if r != 1: continue
        if F.mq is None: F.mq = [list(t) for t in F.q]
        work += F.scan_mcus()
        need(work <= 64 * limit + (1 << 20), "more scan work than the part allows")
        if left is not None:
            left[0] -= F.scan_mcus(); need(left[0] >= 0, "more scan work than the stream allows")
        nscan += 1
        yield p, F
    need(nscan == maxscan, "fewer scans in the metadata than the header says")


# ---- the coefficients (FORMAT.md 26.8 to 26.10)
def deq(z, zo, q):   # dequantised, natural order, clamped
    f = [0] * 64
    for k in range(64): f[ZZ[k]] = clamp(z[zo + k] * q[k], -(1 << 20), 1 << 20)
    return f


def pixels(f, cols, y):   # one pixel row (cols = 0) or column (cols = 1) y of a block, scale 2^24
    V = []
    for u in range(8):
        s = 0
        for v in range(8): s += (f[u * 8 + v] if cols else f[v * 8 + u]) * BASIS[v][y]
        V.append(s)
    return [sum(V[u] * BASIS[u][x] for u in range(8)) for x in range(8)]


def decode_ac(M, z, zo, A, L, AL, AR, X, xz, q, cls, c3, nA, nL):
    """The 63 AC coefficients of the block at z[zo:]; A, L, AL, AR: offsets of the neighbours in z or None; X: offset
    in xz (the component before). Returns the number of non-zero ones."""
    navg = (nA + nL + 1) // 2 if nA >= 0 and nL >= 0 else nA if nA >= 0 else nL if nL >= 0 else 64
    cA = [0] * 65; cL = [0] * 65; cX = [0] * 65          # non-zero coefficients of the neighbour at positions >= k
    for k in range(63, 0, -1):
        cA[k] = cA[k + 1] + (1 if A is not None and z[A + k] else 0)
        cL[k] = cL[k + 1] + (1 if L is not None and z[L + k] else 0)
        cX[k] = cX[k + 1] + (1 if X is not None and xz[X + k] else 0)
    RA = [0] * 8; RL = [0] * 8
    if A is not None:
        fn = deq(z, A, q)
        for u in range(8): RA[u] = sum(fn[v * 8 + u] * ((-4096 if v & 1 else 4096) if v else 2896) for v in range(8))
    if L is not None:
        fn = deq(z, L, q)
        for v in range(8): RL[v] = sum(fn[v * 8 + u] * ((-4096 if u & 1 else 4096) if u else 2896) for u in range(8))
    zrun = prev = esum = sofar = klast = 0; more = 1
    at = M.at
    for k in range(1, 64):
        nat = ZZ[k]; v = nat >> 3; u = nat & 7
        pa = cA[k]; pl = cL[k]
        if more:   # another non-zero coefficient from here on?
            cs = [at("zm0", cls, klast, bk(sofar, 11), b8(prev)), at("zm1", cls, k, b8(pa), b8(pl)),
                  at("zm2", cls, k, bk(esum, 11)), at("zm3", c3, k, b8(cX[k])), at("zm4", cls, klast, navg)]
            if not M.mix(cs, M.w("zmw", cls, k), 0, M.w("zmw2", cls, bk(sofar, 11))): break
            more = 0
        a = abs(z[A + k]) if A is not None else 0; l = abs(z[L + k]) if L is not None else 0
        al = abs(z[AL + k]) if AL is not None else 0; ar = abs(z[AR + k]) if AR is not None else 0
        s = 3 * (a + l) + al + ar if A is not None and L is not None else 6 * a + 2 * ar if A is not None else 8 * l
        m1 = bk((s + 1) >> 2, 11)
        up = abs(z[zo + IZ[nat - 8]]) if nat > 8 else 0
        lf = abs(z[zo + IZ[nat - 1]]) if u and nat > 1 else 0
        dg = abs(z[zo + IZ[nat - 9]]) if u and v and nat > 9 else 0
        x = abs(xz[X + k]) if X is not None else 0
        lb = bk(pa + pl, 11)
        qk = q[k] or 1
        hA = A is not None and u > 0; hL = L is not None and v > 0
        pA = clamp(rdiv(RA[u], (4096 if v else 2896) * qk), -2047, 2047) if hA else 0
        pL = clamp(rdiv(RL[v], (4096 if u else 2896) * qk), -2047, 2047) if hL else 0
        uA = uL = 0
        if hA:
            t = sum(abs(z[A + IZ[w * 8 + u]]) for w in range(v + 1, 8)); uA = 3 if t > 7 else 2 if t > 2 else 1 if t else 0
        if hL:
            t = sum(abs(z[L + IZ[v * 8 + w]]) for w in range(u + 1, 8)); uL = 3 if t > 7 else 2 if t > 2 else 1 if t else 0
        pc = tdiv(pA + pL, 2) if hA and hL else pA if hA else pL
        pat = (a != 0) | (l != 0) << 1 | (al != 0) << 2 | (ar != 0) << 3 | (x != 0) << 4
        agree = (1 if sgn(pA) == sgn(pL) else 2) if hA and hL else 0
        zr = 3 if zrun > 3 else zrun
        cs = [at("z0", cls, k, m1, lb), at("z1", cls, k, b8(up), b8(lf)), at("z2", cls, k, b8(x), min(m1, 5)),
              at("z3", cls, k, b8(a), b8(l)), at("z4", cls, lb, zr, b8(prev)), at("z5", cls, k, bk(esum + dg, 11)),
              at("z6", c3, k), at("z7", cls, k, sbk(pA) if hA else 0, uA), at("z8", cls, k, sbk(pL) if hL else 0, uL),
              at("z9", cls, k, bk(abs(pc), 15), agree), at("z10", cls, k, pat, zr)]
        # magnitude: zero flag (not for k = 63: a coefficient was promised), length in unary, then the lower bits
        if k != 63 and not M.mix(cs, M.w("zw", cls, m1, 0), 0, M.w("zw2", cls, k, 0), M.ap("zap", cls, k, 0)):
            zrun += 1; prev = 0; continue
        e = 1
        while e < 15:
            nd = min(e, 11)
            if not M.mix([c + nd for c in cs], M.w("zw", cls, m1, nd), 0, M.w("zw2", cls, k, nd), M.ap("zap", cls, k, nd)): break
            e += 1
        mag = 1
        for i in range(e - 2, -1, -1): mag = (mag << 1) | M.bit1(at("zma", cls, k, e, i))
        cs = [at("zs0", cls, k, sbk(pA) if hA else 0, uA), at("zs1", cls, k, sbk(pL) if hL else 0, uL),
              at("zs2", cls, k, sgn(z[A + k]) if A is not None else 0, sgn(z[L + k]) if L is not None else 0, sgn(pc)),
              at("zsg", cls, k, sgn(pA), sgn(pL), bk(abs(pc), 5))]
        val = -mag if M.mix(cs, M.w("zsw", cls, k)) else mag
        z[zo + k] = val
        fq = clamp(val * q[k], -(1 << 20), 1 << 20)
        if A is not None: RA[u] -= fq * (4096 if v else 2896)
        if L is not None: RL[v] -= fq * (4096 if u else 2896)
        zrun = 0; prev = mag; esum += mag; more = 1; sofar += 1; klast = k
    return sofar


def decode_dc(M, z, zo, A, L, AL, q, cls, c3, nzac, rA, rL, rX):
    """The DC of the block (its AC coefficients are known). Returns the residual."""
    f = deq(z, zo, q); f[0] = 0
    total = 0; cnt = 0; mn = mx = None
    q0 = q[0] or 1; unit = 2 * q0 * 8386816
    for e, N in ((0, A), (1, L)):
        if N is None: continue
        fn = deq(z, N, q)
        a0 = pixels(fn, e, 6); a1 = pixels(fn, e, 7); b0 = pixels(f, e, 0); b1 = pixels(f, e, 1)
        for x in range(8):
            d = 3 * a1[x] - a0[x] - 3 * b0[x] + b1[x]; total += d; cnt += 1
            mn = d if mn is None or d < mn else mn; mx = d if mx is None or d > mx else mx
    pred = 0; unc = 19; alt = 0
    if cnt:
        pred = clamp(rdiv(total, unit * cnt), -32767, 32767)
        unc = bk(min(65535, (mx - mn) * 2 // unit), 18)
        da = z[A] if A is not None else z[L]; dl = z[L] if L is not None else z[A]; dal = z[AL] if AL is not None else da
        hi = max(da, dl); lo = min(da, dl)
        alt = (lo if dal >= hi else hi if dal <= lo else da + dl - dal) - pred
    ub = 7 if unc > 18 else min(unc // 3, 6)
    at = M.at
    cs = [at("d0", cls, unc), at("d1", cls, bk(abs(rA), 11), bk(abs(rL), 11)), at("d2", cls, bk(nzac, 11), min(ub, 5)),
          at("d3", c3, bk(abs(rX), 11)), at("d4", cls, sbk(alt))]
    res = 0
    if M.mix(cs, M.w("dw", cls, ub, 0), 0, None, M.ap("dap", cls, 0)):
        e = 1
        while e < 17:
            if not M.mix([c + e for c in cs], M.w("dw", cls, ub, e), 0, None, M.ap("dap", cls, e)): break
            e += 1
        m = 1
        for i in range(e - 2, -1, -1): m = (m << 1) | M.bit1(at("dma", cls, e, i))
        res = -m if M.bit1(at("dsg", cls, sbk(alt), sgn(rL) if alt == 0 else 0)) else m
    v = pred + res
    need(-32767 <= v <= 32767, "DC out of range")
    z[zo] = v
    return clamp(res, -32767, 32767)


def decode_coefficients(M, F):
    coef = []; nzs = []; dcrs = []
    for ci, c in enumerate(F.comps):
        bw, bh = c["bw"], c["bh"]; z = [0] * (bw * bh * 64); nz = [0] * (bw * bh); dcr = [0] * (bw * bh)
        coef.append(z); nzs.append(nz); dcrs.append(dcr)
        q = F.mq[c["tq"]]; cls = 1 if ci else 0; c3 = min(ci, 2)
        xp = F.comps[ci - 1] if ci else None
        for by in range(bh):
            for bx in range(bw):
                bi = by * bw + bx; zo = bi * 64
                A = zo - bw * 64 if by else None; L = zo - 64 if bx else None
                AL = A - 64 if A is not None and L is not None else None
                AR = A + 64 if A is not None and bx + 1 < bw else None
                X = xi = None
                if xp:
                    x0 = min(bx * xp["h"] // c["h"], xp["bw"] - 1); y0 = min(by * xp["v"] // c["v"], xp["bh"] - 1)
                    xi = y0 * xp["bw"] + x0; X = xi * 64
                n = decode_ac(M, z, zo, A, L, AL, AR, X, coef[ci - 1] if xp else None, q, cls, c3,
                              nz[bi - bw] if by else -1, nz[bi - 1] if bx else -1)
                nz[bi] = n
                dcr[bi] = decode_dc(M, z, zo, A, L, AL, q, cls, c3, n, dcr[bi - bw] if by else 0, dcr[bi - 1] if bx else 0,
                                    dcrs[ci - 1][xi] if xp else 0)
            need(M.over <= 8, "coded data ends early")
    return coef


# ---- writing the scans (FORMAT.md 26.11)
class Writer:
    def __init__(self, out, pad):
        self.o = out; self.acc = 0; self.nb = 0; self.pad = pad; self.eobrun = 0; self.corr = []

    def put(self, v, s):
        self.acc = (self.acc << s) | (v & ((1 << s) - 1)); self.nb += s
        while self.nb >= 8:
            c = (self.acc >> (self.nb - 8)) & 255; self.o.append(c)
            if c == 255: self.o.append(0)
            self.nb -= 8
        self.acc &= 255

    def sym(self, h, s):
        need(s in h.code, "a symbol without a Huffman code")
        self.put(*h.code[s])

    def flush(self):
        if self.nb: self.put((1 << (8 - self.nb)) - 1 if self.pad else 0, 8 - self.nb)

    def eob(self, h):
        if not self.eobrun: return
        nb = self.eobrun.bit_length() - 1
        self.sym(h, nb << 4)
        if nb: self.put(self.eobrun, nb)
        self.eobrun = 0
        for b in self.corr: self.put(b, 1)
        self.corr = []


def write_block(W, F, si, z, zo, pred):
    ci = F.sc[si]; Al = F.Al; hd = F.dc[F.td[si]]; ha = F.ac[F.ta[si]]
    if F.Ss == 0 and not F.Ah:                       # DC: sequential, or the first DC scan
        v = z[zo] >> Al; d = v - pred[ci]; pred[ci] = v
        s = abs(d).bit_length()
        W.sym(hd, s)
        if s: W.put(d - 1 if d < 0 else d, s)
    elif F.Ss == 0:                                  # DC refinement
        W.put((z[zo] >> Al) & 1, 1); return
    if F.sof != 2:                                   # sequential AC
        run = 0
        for k in range(1, 64):
            v = z[zo + k]
            if not v: run += 1; continue
            while run > 15: W.sym(ha, 0xF0); run -= 16
            s = abs(v).bit_length()
            W.sym(ha, run << 4 | s); W.put(v - 1 if v < 0 else v, s); run = 0
        if run: W.sym(ha, 0)
        return
    if F.Ss == 0: return
    Ss, Se = F.Ss, F.Se
    if not F.Ah:                                     # progressive AC, first pass of a band
        r = 0
        for k in range(Ss, Se + 1):
            a = abs(z[zo + k]) >> Al
            if not a: r += 1; continue
            W.eob(ha)
            while r > 15: W.sym(ha, 0xF0); r -= 16
            s = a.bit_length()
            W.sym(ha, r << 4 | s); W.put(~a if z[zo + k] < 0 else a, s); r = 0
        if r > 0:
            W.eobrun += 1
            if W.eobrun == 0x7FFF: W.eob(ha)
        return
    av = {k: abs(z[zo + k]) >> Al for k in range(Ss, Se + 1)}   # progressive AC refinement
    eob = max([k for k in av if av[k] == 1], default=0)
    r = 0; loc = []
    for k in range(Ss, Se + 1):
        a = av[k]
        if not a: r += 1; continue
        while r > 15 and k <= eob:
            W.eob(ha); W.sym(ha, 0xF0); r -= 16
            for b in loc: W.put(b, 1)
            loc = []
        if a > 1: loc.append(a & 1); continue
        W.eob(ha)
        W.sym(ha, (r << 4) + 1); W.put(0 if z[zo + k] < 0 else 1, 1)
        for b in loc: W.put(b, 1)
        loc = []; r = 0
    if r > 0 or loc:
        W.eobrun += 1; W.corr += loc
        if W.eobrun == 0x7FFF or len(W.corr) > 937: W.eob(ha)


def write_scan(out, F, coef, pad, stop):
    nmcu = F.scan_mcus(); ha = F.ac[F.ta[0]]; acscan = F.sof == 2 and F.Ss > 0
    need(stop == ALL or stop <= nmcu, "early stop beyond the scan")
    W = Writer(out, pad); pred = [0] * 4; rstn = 0
    for m in range(nmcu if stop == ALL else stop):
        if F.ri and m and m % F.ri == 0:
            if acscan: W.eob(ha)
            W.flush(); out.append(0xFF); out.append(0xD0 | (rstn & 7))
            rstn += 1; pred = [0] * 4; W.eobrun = 0
        if len(F.sc) == 1:
            c = F.comps[F.sc[0]]
            write_block(W, F, 0, coef[F.sc[0]], ((m // c["nbw"]) * c["bw"] + m % c["nbw"]) * 64, pred)
        else:
            mx = m % F.mcux; my = m // F.mcux
            for si, ci in enumerate(F.sc):
                c = F.comps[ci]
                for v in range(c["v"]):
                    for h in range(c["h"]):
                        write_block(W, F, si, coef[ci], ((my * c["v"] + v) * c["bw"] + mx * c["h"] + h) * 64, pred)
    if stop == ALL:
        if acscan: W.eob(ha)
        W.flush()


# ---- the stream (FORMAT.md 26.1, 26.2)
def varint(p, pos):
    v = 0
    for s in range(0, 63, 7):
        need(pos < len(p), "header ends early")
        c = p[pos]; pos += 1; v |= (c & 127) << s
        if not c & 128: return v, pos
    raise Corrupt("varint too long")


def kjpg(p, n):
    """The n bytes of file a kjpg stream p stands for."""
    out = bytearray()
    parts = 16 + n // 4096; blocks = 2 * n + 65536; work = [64 * n + (1 << 20)]   # what the parts may come to together
    while True:
        need(len(p) >= 2 and p[0] == 1 and not p[1] & ~7, "version or flags")
        pad = p[1] & 1; more = p[1] >> 2 & 1; stop = ALL; pos = 2
        nmeta, pos = varint(p, pos); nscan, pos = varint(p, pos); nblocks, pos = varint(p, pos)
        if p[1] & 2:
            stop, pos = varint(p, pos); need(stop < ALL, "stop")
        raw = n - len(out); coded = len(p) - pos
        if more:
            raw, pos = varint(p, pos); coded, pos = varint(p, pos)
            need(raw < n - len(out) and coded < len(p) - pos, "part lengths")
        need(0 < nscan < ALL and 4 <= nmeta <= raw and 0 < nblocks <= 2 * raw + 65536 and nblocks <= 1 << 24, "header counts")
        need(parts > 0 and nblocks <= blocks, "more parts or blocks than the stream allows"); parts -= 1; blocks -= nblocks
        M = Model(p[pos:pos + coded])
        hist = 0
        for b in PRIME:
            meta_byte(M, hist, b); hist = (hist << 8 | b) & 0xFFFFFFFF
        hist = 0; meta = bytearray()
        for _ in range(nmeta):
            b = meta_byte(M, hist, None); meta.append(b); hist = (hist << 8 | b) & 0xFFFFFFFF
        F = None
        for _, F in walk(meta, raw, 1): break          # the frame, and the tables in force at its first scan
        need(F is not None and F.nblocks == nblocks, "block count")
        coef = decode_coefficients(M, F)
        part = bytearray(); start = 0; k = 0
        for end, F in walk(meta, raw, nscan, work):
            part += meta[start:end]; start = end; k += 1
            write_scan(part, F, coef, pad, stop if k == nscan else ALL)
        part += meta[start:]
        need(len(part) == raw, "part length")
        out += part
        if not more:
            need(len(out) == n, "stream length"); return bytes(out)
        p = p[pos + coded:]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    root = args[0] if args else os.path.join(HERE, "v12")
    import glob, hashlib
    n = 0; bad = []
    for j in sorted(glob.glob(os.path.join(root, "r*", "frames.json")) + glob.glob(os.path.join(root, "codecs", "*", "frames.json"))):
        d = os.path.dirname(j)
        for e in json.load(open(j))["frames"]:
            f = open(os.path.join(d, e["file"]), "rb").read()
            if f[:4] != b"CZN1": continue
            o = None
            for raw, ck, codec, tflag, pay, r0 in R.blocks_of(f):
                if codec != 52: continue
                if o is None: o = open(os.path.join(d, e["input"]), "rb").read()
                try:
                    need(kjpg(pay[4:], raw) == o[r0:r0 + raw], "bytes differ from the original"); n += 1
                except (Corrupt, IndexError, struct.error) as x: bad.append("%s: %s" % (e["file"], x))
    vdir = os.path.join(HERE, "vectors", "kjpg"); nv = 0
    for v in json.load(open(os.path.join(vdir, "vectors.json")))["vectors"]:
        o = open(os.path.join(HERE, "jpeg", v["original"]), "rb").read()
        z = open(os.path.join(vdir, v["file"]), "rb").read()
        try:
            need(hashlib.sha256(z).hexdigest() == v["sha256"], "the vector changed")
            need(kjpg(z, len(o)) == o, "bytes differ from the original"); nv += 1
        except (Corrupt, IndexError, struct.error) as x: bad.append("%s: %s" % (v["file"], x))
    for b in bad: print(b)
    if bad or not n: sys.exit("KJPG REFERENCE FAILED")
    print("KJPG REFERENCE PASSED (%d kjpg blocks of pinned frames and %d vectors decoded to their originals)" % (n, nv))


if __name__ == "__main__":
    main()

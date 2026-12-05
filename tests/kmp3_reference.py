#!/usr/bin/env python3
"""Independent decoder for kmp3 (codec 56), FORMAT.md section 25, in plain Python.

usage: python3 tests/kmp3_reference.py [tests/v12]

Decodes every corpus block with codec 56 (the frames listed in tests/v12/MANIFEST, the r*/frames.json files and the codec folders' codecs/*/MANIFEST) and
compares it with the original. Integer arithmetic only, as the format requires. The Huffman code tables (ISO/IEC
11172-3 Annex B) are read from src/codecs/mp3_tables.inc, the data file FORMAT.md 25.3 names.
"""
import glob, json, os, re, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import coder_reference as R  # noqa: E402

need, Corrupt = R.need, R.Corrupt
M32 = 0xFFFFFFFF
HERE = os.path.dirname(os.path.abspath(__file__))

# ---- tables (FORMAT.md 25.3)
BRT = [[0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0],
       [0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0]]
SRT = [44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000]
SLEN = [[0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4], [0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3]]
LSFN = [[[6, 5, 5, 5], [9, 9, 9, 9], [6, 9, 9, 9]], [[6, 5, 7, 3], [9, 9, 12, 6], [6, 9, 12, 6]],
        [[11, 10, 0, 0], [18, 18, 0, 0], [15, 18, 0, 0]], [[7, 7, 7, 0], [12, 12, 12, 0], [6, 15, 12, 0]],
        [[6, 6, 6, 3], [12, 9, 9, 6], [6, 12, 9, 6]], [[8, 8, 5, 0], [15, 12, 9, 0], [6, 18, 9, 0]]]
BSL = [[4, 4, 4, 4, 4, 4, 6, 6, 8, 8, 10, 12, 16, 20, 24, 28, 34, 42, 50, 54, 76, 158],
       [4, 4, 4, 4, 4, 4, 6, 6, 6, 8, 10, 12, 16, 18, 22, 28, 34, 40, 46, 54, 54, 192],
       [4, 4, 4, 4, 4, 4, 6, 6, 8, 10, 12, 16, 20, 24, 30, 38, 46, 56, 68, 84, 102, 26],
       [6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54],
       [6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 18, 22, 26, 32, 38, 46, 54, 62, 70, 76, 36],
       [6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54],
       [6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54],
       [6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54],
       [12, 12, 12, 12, 12, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 76, 90, 2, 2, 2, 2, 2]]
BSS = [[4, 4, 4, 4, 6, 8, 10, 12, 14, 18, 22, 30, 56], [4, 4, 4, 4, 6, 6, 10, 12, 14, 16, 20, 26, 66],
       [4, 4, 4, 4, 6, 8, 12, 16, 20, 26, 34, 42, 12], [4, 4, 4, 6, 6, 8, 10, 14, 18, 26, 32, 42, 18],
       [4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 32, 44, 12], [4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18],
       [4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18], [4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18],
       [8, 8, 8, 12, 16, 20, 24, 28, 36, 2, 2, 2, 26]]
PRETAB = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0]
TC = [0, 1, 2, 3, 0, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0, 13, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15]
LB = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 8, 10, 13, 4, 5, 6, 7, 8, 9, 11, 13]
QA_CODE = [1, 5, 4, 5, 6, 5, 4, 4, 7, 3, 6, 0, 7, 2, 3, 1]
QA_BITS = [1, 4, 4, 5, 4, 6, 5, 6, 4, 5, 5, 6, 5, 6, 6, 6]


def _inc_arrays():
    src = open(os.path.join(HERE, "..", "src", "codecs", "mp3_tables.inc")).read()
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    out = {}
    for name, body in re.findall(r"(k3_h\w+)\[\d+\]\s*=\s*\{([^}]*)\}", src):
        out[name] = [int(v, 0) for v in body.replace("\n", " ").split(",") if v.strip()]
    return out["k3_hoff"], out["k3_hlen"], out["k3_hsym"]


HOFF, HLEN, HSYM = _inc_arrays()
ENC = [dict() for _ in range(18)]   # code table -> {symbol: (code, length)}
TMAX = [0] * 18
for _t in range(1, 16):
    _c, _mx = 0, 0
    for _j in range(HOFF[_t - 1], HOFF[_t]):
        _ln, _sym = HLEN[_j], HSYM[_j]
        ENC[_t][_sym] = (_c >> (32 - _ln), _ln); _c += 1 << (32 - _ln)
        _mx = max(_mx, _sym >> 4, _sym & 15)
    TMAX[_t] = _mx + 1
for _s in range(16):
    ENC[16][_s] = (QA_CODE[_s], QA_BITS[_s]); ENC[17][_s] = (15 - _s, 4)
TMAX[16] = TMAX[17] = 2

_T33 = [1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047,
        2549, 2994, 3348, 3607, 3785, 3901, 3975, 4024, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094]
SQ = []
for _i in range(4096):
    _d = _i - 2048; _w = _d & 127; _k = (_d >> 7) + 16
    SQ.append(4095 if _k >= 32 else (_T33[_k] * (128 - _w) + _T33[_k + 1] * _w + 64) >> 7)


def squash(d): return SQ[(2047 if d > 2047 else -2047 if d < -2047 else d) + 2048]


ST = [0] * 4096; _pi = 0
for _x in range(-2047, 2048):
    _v = squash(_x)
    for _j in range(_pi, _v + 1): ST[_j] = _x
    _pi = _v + 1
for _j in range(_pi, 4096): ST[_j] = 2047
RATE = [max(65536 * 2 // (2 * i + 3), 65536 // 400) for i in range(1024)]
LG = [-16] + [0] * 1023
for _i in range(1, 1024):
    _l = 0
    while (2 << _l) <= _i: _l += 1
    LG[_i] = 16 * _l + (16 * (_i - (1 << _l)) + (1 << _l) // 2) // (1 << _l)


def klog(x):
    s = 0
    while x >= 1024: x >>= 1; s += 16
    return LG[x] + s


def qz(x): return x if x < 3 else 3 if x < 5 else 4 if x < 8 else 5 if x < 14 else 6 if x < 24 else 7


def sgn(v): return (v > 0) - (v < 0)


def H2(a, b):
    h = (((a ^ 0x5bd1e995) & M32) * 0x9E3779B1) & M32; h ^= h >> 15
    h = (((h ^ b) & M32) * 0x85EBCA77) & M32; return h ^ (h >> 13)


def H3(a, b, c): return H2(H2(a, b), c)


def H4(a, b, c, d): return H2(H2(H2(a, b), c), d)


def s32(x): x &= M32; return x - (1 << 32) if x >> 31 else x


# ---- the model and the binary arithmetic decoder (FORMAT.md 25.5)
class Model:
    def __init__(self, ac, n):
        hb = 16
        while hb < 22 and (1 << hb) < 4 * n: hb += 1
        self.sh = 32 - hb; self.t = [0x80000000] * (1 << hb)
        self.w = [[8192] * 12 for _ in range(1024)]; self.w2 = [[8192] * 12 for _ in range(1024)]; self.ms2 = -1
        self.apm = [[squash((j - 16) * 128) * 16 for j in range(33)] for _ in range(1024)]
        self.p, self.i, self.err = ac, 0, 0
        self.x1, self.x2, self.x = 0, M32, 0
        for _ in range(4):
            self.x = (self.x << 8) | (ac[self.i] if self.i < len(ac) else 0); self.i += 1

    def code(self, h, ms, ac):
        n = len(h); t = self.t; w = self.w[ms & 1023]
        w2 = self.w2[self.ms2 & 1023] if self.ms2 >= 0 else None
        sl = [((h[k] + k * 0x3C6EF372) & M32) >> self.sh for k in range(n)]
        st = [ST[t[s] >> 20] for s in sl]; st.append(256)
        dot = 0
        for k in range(n + 1): dot += w[k] * st[k]
        pm1 = pm2 = pm = squash(dot >> 16)
        if w2 is not None:
            dot2 = 0
            for k in range(n + 1): dot2 += w2[k] * st[k]
            pm2 = squash(dot2 >> 16); pm = squash((dot + dot2) >> 17)
        s = ST[pm] + 2048; lo, wt = s >> 7, s & 127; a = self.apm[ac & 1023]
        pa = (a[lo] * (128 - wt) + a[lo + 1] * wt) >> 11
        p = (pm * 2 + 2 * pa) >> 2
        p = 1 if p < 1 else 4095 if p > 4095 else p
        xm = self.x1 + ((self.x2 - self.x1) >> 12) * p
        bit = 1 if self.x <= xm else 0
        if bit: self.x2 = xm
        else: self.x1 = xm + 1
        while ((self.x1 ^ self.x2) & 0xFF000000) == 0:
            self.x1 = (self.x1 << 8) & M32; self.x2 = ((self.x2 << 8) | 255) & M32
            if self.i < len(self.p): b = self.p[self.i]
            else: b = 0; self.err += 1
            self.i += 1; self.x = ((self.x << 8) | b) & M32
        err = (bit << 12) - pm1
        for k in range(n + 1): w[k] = s32(w[k] + ((st[k] * err) >> 12))
        if w2 is not None:
            e2 = (bit << 12) - pm2
            for k in range(n + 1): w2[k] = s32(w2[k] + ((st[k] * e2) >> 12))
            self.ms2 = -1
        for s in sl:
            v = t[s]; cnt = v & 0xFFFF; pv = v >> 16; r = RATE[cnt if cnt < 1023 else 1023]
            if bit: pv += ((65535 - pv) * r) >> 16
            else: pv -= (pv * r) >> 16
            if cnt < 1023: cnt += 1
            t[s] = (pv << 16) | cnt
        tg = bit << 16
        a[lo] = (a[lo] + (((tg - a[lo]) * (128 - wt)) >> 13)) & 0xFFFF
        a[lo + 1] = (a[lo + 1] + (((tg - a[lo + 1]) * wt) >> 13)) & 0xFFFF
        return bit

    def num(self, nbits, ha, hb, ms):
        pre = 1
        for _ in range(nbits):
            pre = (pre << 1) | self.code([H2(ha, pre), H2(hb, pre)], ms, (pre & 63) | 64)
        return pre & ((1 << nbits) - 1)

    def big(self, ctx):
        k = 1
        while k < 32:
            if not self.code([H2(ctx, k)], 180 + (k & 15), 32 + k): break
            k += 1
        x = 1
        for b in range(k - 2, -1, -1):
            x = (x << 1) | self.code([H3(ctx + 1, k, x if b < 4 else b)], 196, 256 + (b & 31))
        return (x - 1) & M32


# ---- frames (FORMAT.md 25.4)
class Gi:
    __slots__ = ("p23", "bv", "gg", "sfc", "ws", "bt", "mx", "ts", "sbg", "r0", "r1", "pre", "sfs", "c1")

    def __init__(self, o=None):
        for k in self.__slots__: setattr(self, k, [0, 0, 0] if k in ("ts", "sbg") else 0)
        if o is not None:
            for k in self.__slots__: setattr(self, k, list(getattr(o, k)) if k in ("ts", "sbg") else getattr(o, k))


class Fr:
    pass


def hparse(h, fl):
    b = int.from_bytes(bytes(h), "big")
    if (b >> 21) != 0x7FF: return None
    ver, lay, bri, sri = (b >> 19) & 3, (b >> 17) & 3, (b >> 12) & 15, (b >> 10) & 3
    if ver == 1 or lay != 1 or bri == 15 or sri == 3: return None
    f = Fr(); f.h = bytearray(h)
    f.lsf = int(ver != 3); f.prot = int(not ((b >> 16) & 1)); f.mode = (b >> 6) & 3; f.mxt = (b >> 4) & 3
    f.nch = 1 if f.mode == 3 else 2; f.ngr = 1 if f.lsf else 2
    f.sr9 = (0 if ver == 3 else 3 if ver == 2 else 6) + sri
    f.silen = (9 if f.nch == 1 else 17) if f.lsf else (17 if f.nch == 1 else 32)
    pad = (b >> 9) & 1
    if bri: f.len = (72 if f.lsf else 144) * BRT[f.lsf][bri] * 1000 // SRT[f.sr9] + pad
    else:
        if not fl: return None
        f.len = fl + pad
    if f.len < 48 or f.len < 4 + 2 * f.prot + f.silen: return None
    f.plen = f.len - 4 - 2 * f.prot - f.silen
    return f


def hsame(a, b): return a[1] == b[1] and (a[2] & 0x0C) == (b[2] & 0x0C) and ((a[2] >> 4) == 0) == ((b[2] >> 4) == 0)


def crc16(h, si):
    c = 0xFFFF
    for v in bytes(h[2:4]) + bytes(si):
        for k in range(7, -1, -1):
            x = ((c >> 15) ^ (v >> k)) & 1; c = (c << 1) & 0xFFFF
            if x: c ^= 0x8005
    return c


class BitW:
    def __init__(self, buf, pos, end): self.p, self.pos, self.end, self.err = buf, pos, end, 0

    def wr(self, v, n):
        for i in range(n - 1, -1, -1):
            if self.pos >= self.end: self.err = 1; return
            m = 0x80 >> (self.pos & 7)
            if (v >> i) & 1: self.p[self.pos >> 3] |= m
            else: self.p[self.pos >> 3] &= ~m & 0xFF
            self.pos += 1


def siwrite(f):
    o = bytearray(f.silen); b = BitW(o, 0, f.silen * 8)
    b.wr(f.mdb, 8 if f.lsf else 9)
    b.wr(f.priv, (1 if f.nch == 1 else 2) if f.lsf else (5 if f.nch == 1 else 3))
    if not f.lsf:
        for c in range(f.nch): b.wr(f.scfsi[c], 4)
    for g in range(f.ngr):
        for c in range(f.nch):
            q = f.g[g][c]
            b.wr(q.p23, 12); b.wr(q.bv, 9); b.wr(q.gg, 8); b.wr(q.sfc, 9 if f.lsf else 4); b.wr(q.ws, 1)
            if q.ws:
                b.wr(q.bt, 2); b.wr(q.mx, 1)
                for i in range(2): b.wr(q.ts[i], 5)
                for i in range(3): b.wr(q.sbg[i], 3)
            else:
                for i in range(3): b.wr(q.ts[i], 5)
                b.wr(q.r0, 4); b.wr(q.r1, 3)
            if not f.lsf: b.wr(q.pre, 1)
            b.wr(q.sfs, 1); b.wr(q.c1, 1)
    return o


def sflayout(f, g, c):
    """widths of the granule's scale factors (None: copied from granule 0 by scfsi) and the preflag"""
    q = f.g[g][c]; w = []; pre = q.pre
    if not f.lsf:
        s1, s2 = SLEN[0][q.sfc & 15], SLEN[1][q.sfc & 15]
        if q.ws and q.bt == 2:
            w = [s1] * (17 if q.mx else 18) + [s2] * 18
        else:
            for k in range(4):
                cp = g == 1 and (f.scfsi[c] & (0x8 >> k))
                w += [None if cp else (s1 if k < 2 else s2)] * (6 if k == 0 else 5)
    else:
        ti = (2 if q.mx else 1) if (q.ws and q.bt == 2) else 0; sl = [0, 0, 0, 0]; sf = q.sfc
        if (f.mxt & 1) and c == 1 and f.mode == 1:
            sf >>= 1
            if sf < 180: sl[:3] = [sf // 36, sf % 36 // 6, sf % 6]; t2 = 3
            elif sf < 244: sf -= 180; sl[:3] = [sf >> 4, (sf >> 2) & 3, sf & 3]; t2 = 4
            else: sf -= 244; sl[:2] = [sf // 3, sf % 3]; t2 = 5
        elif sf < 400: sl = [(sf >> 4) // 5, (sf >> 4) % 5, (sf & 15) >> 2, sf & 3]; t2 = 0
        elif sf < 500: sf -= 400; sl[:3] = [(sf >> 2) // 5, (sf >> 2) % 5, sf & 3]; t2 = 1
        else: sf -= 500; sl[:2] = [sf // 3, sf % 3]; t2 = 2; pre = 1
        for k in range(4): w += [sl[k]] * LSFN[t2][ti][k]
    return w, pre


def regions(f, q):
    bv2 = 576 if q.bv > 288 else 2 * q.bv
    if q.ws:
        r0 = (36 if f.sr9 != 8 else 72) if q.bt == 2 else (36 if f.sr9 <= 2 else 54 if f.sr9 != 8 else 108); r1 = 576
    else:
        l = min(q.r0 + q.r1 + 2, 22)
        r0 = sum(BSL[f.sr9][i] for i in range(min(q.r0 + 1, 22))); r1 = sum(BSL[f.sr9][i] for i in range(l))
    e0, e1 = min(r0, bv2), min(r1, bv2)
    return [e0, max(e1, e0), bv2]


def exps(f, q, sf, pre):
    gain = q.gg - 210; sh = q.sfs + 1; ex = []
    if q.ws and q.bt == 2:
        le, ss = ((8 if f.sr9 <= 2 else 6), 3) if q.mx else (0, 0)
    else: le, ss = 22, 13
    for b in range(le):
        if len(ex) >= 576: break
        v = gain - (((sf[b] if b < 21 else 0) + (PRETAB[b] if pre else 0)) << sh)
        ex += [v] * BSL[f.sr9][b]
    k = le
    for b in range(ss, 13):
        for w in range(3):
            v = gain - (q.sbg[w] << 3) - ((sf[k] if k < 39 else 0) << sh); k += 1
            ex += [v] * BSS[f.sr9][b]
    ex = ex[:576]
    return ex + [gain] * (576 - len(ex))


class State:
    def __init__(self, m):
        self.m = m; self.ph = bytearray(4); self.prev = [[0] * 576, [0] * 576]; self.pq = [0, 0]; self.pend = [0, 0]
        self.psf = [[0] * 40, [0] * 40]; self.pg = [Gi(), Gi()]; self.pgg = [0, 0]; self.pex = [[0] * 576, [0] * 576]
        self.pgap = 0; self.popq = 0


def side(S, f, full):
    m = S.m

    def F(nb, id_, g, c, pv): return m.num(nb, H3(0x100 + id_, g, c), H4(0x200 + id_, c, pv & M32, full), 2 + id_)
    f.priv = F((1 if f.nch == 1 else 2) if f.lsf else (5 if f.nch == 1 else 3), 0, 0, 0, 0)
    if not f.lsf:
        for c in range(f.nch): f.scfsi[c] = F(4, 1, 0, c, S.pg[c].ws)
    for g in range(f.ngr):
        for c in range(f.nch):
            q, pq = f.g[g][c], S.pg[c]
            if full: q.p23 = F(12, 2, g, c, pq.p23 >> 6)
            q.bv = F(9, 3, g, c, pq.bv >> 2); q.gg = F(8, 4, g, c, pq.gg)
            q.sfc = F(9 if f.lsf else 4, 5, g, c, pq.sfc); q.ws = F(1, 6, g, c, pq.ws)
            if q.ws:
                q.bt = F(2, 7, g, c, pq.bt); q.mx = F(1, 8, g, c, pq.mx)
                q.ts[0] = F(5, 9, g, c, pq.ts[0]); q.ts[1] = F(5, 10, g, c, q.ts[0])
                for i in range(3): q.sbg[i] = F(3, 11 + i, g, c, q.sbg[i - 1] if i else pq.sbg[0])
            else:
                q.ts[0] = F(5, 14, g, c, pq.ts[0]); q.ts[1] = F(5, 15, g, c, q.ts[0] << 5 | pq.ts[1])
                q.ts[2] = F(5, 16, g, c, q.ts[1] << 5 | pq.ts[2])
                q.r0 = F(4, 17, g, c, pq.r0); q.r1 = F(3, 18, g, c, q.r0 << 3 | pq.r1)
            if not f.lsf: q.pre = F(1, 19, g, c, pq.pre)
            q.sfs = F(1, 20, g, c, pq.sfs); q.c1 = F(1, 21, g, c, pq.c1)
            S.pg[c] = Gi(q)
            if not full: S.pg[c].p23 = 0


def lines(S, f, g, c):
    """the lines, scale factors and stuffing of one decoded granule / channel: (ix, sf, nsf, q, stuff)"""
    m = S.m; q = f.g[g][c]
    w, pre = sflayout(f, g, c); nsf = len(w); sf = [0] * 40
    for i in range(nsf):
        if w[i] is None or not w[i]: continue
        sf[i] = m.num(w[i], H4(0x300, w[i], i, S.psf[c][i]), H4(0x301, w[i], i, sf[i - 1] if i else 99), 30 + (i & 7))
    for i in range(nsf):
        if w[i] is None: sf[i] = S.psf[c][i]
    ex = exps(f, q, sf, pre); pex = S.pex[c]
    e = regions(f, q); pv = S.prev[c]; oc = S.prev[0] if c == 1 else None
    bt = ((3 if q.mx else 2) if q.bt == 2 else 1) if q.ws else 0
    ggd = q.gg - S.pgg[c]
    ggq = 0 if ggd < -6 else 1 if ggd < -2 else 2 if ggd < 0 else 3 if ggd == 0 else 4 if ggd <= 2 else 5 if ggd <= 6 else 6
    ix = [0] * 576; nq = 0; i = 0; band = 0; bend = BSL[f.sr9][0]
    for r in range(4):
        if r < 3:
            t = TC[q.ts[r]]; lb = LB[q.ts[r]]; lim = e[r]; tmax = TMAX[t] if t else 0
            if not t: i = max(i, lim); continue
        else: lim, tmax, lb = 576, 2, 0
        qi = 0; stop = False
        while i < lim:
            if r == 3 and ((i - e[2]) & 3) == 0:
                if i + 4 > 576: more = 0
                else:
                    lastnz = int(any(ix[i - 4:i])) if i >= 4 else 1
                    pe = S.pend[c] - i
                    pq = 0 if pe <= -8 else 1 if pe < 0 else 2 if pe == 0 else 3 if pe < 8 else 4 if pe < 32 else 5
                    more = m.code([H4(0x400, lastnz, pq, q.c1), H3(0x401, qz(abs(pv[i]) + abs(pv[i + 1]) + abs(pv[i + 2]) + abs(pv[i + 3])), lastnz),
                                   H3(0x402, i >> 4, lastnz)], 40 + lastnz, 200 + pq)
                if not more: nq = qi; stop = True; break
                qi += 1
            while i >= bend and band < 21: band += 1; bend += BSL[f.sr9][band]
            A = abs(ix[i - 1]) if i else 0; B = abs(ix[i - 2]) if i > 1 else 0; P = abs(pv[i])
            Pn = (abs(pv[i - 1]) if i else 0) + (abs(pv[i + 1]) if i < 575 else 0); O = abs(oc[i]) if oc else 0
            pos = i if i < 8 else 8 + (i >> 3) if i < 64 else 16 + (i >> 5) if i < 256 else 24 + (i >> 6)
            cap = 16 if lb else tmax - 1
            dend = (e[2] - i) >> 1
            run8 = sum(abs(ix[i - j]) for j in range(1, min(8, i) + 1))
            prun8 = sum(abs(pv[i + j]) for j in range(-3, 5) if 0 <= i + j < 576)
            dex = max(-80, min(80, pex[i] - ex[i]))
            lp = klog(2 * P + (Pn >> 1)) + 3 * dex - 16 if P + (Pn >> 1) else -64
            lq = 0 if lp < -24 else 13 if lp > 72 else (lp + 32) >> 3
            ln = klog(2 * A + B) - 16 if A + B else -64
            lnq = 0 if ln < -24 else 13 if ln > 72 else (ln + 32) >> 3
            r3 = int(r == 3); ocq = qz(O) + 1 if oc else 0
            dq = 15 if dend < 0 else dend if dend < 8 else 8 + qz(dend >> 3)
            k = 0
            while k < cap:
                kk = min(k, 15)
                h = [H4(0x500 + kk, qz(A), qz(B), r3), H4(0x510 + kk, qz(P), qz(Pn), bt), H4(0x520 + kk, qz(A), qz(P), ocq),
                     H4(0x530 + kk, band, q.ts[r if r < 3 else 0] | r << 5, c), H4(0x540 + kk, qz(A + B + P), ggq, bt),
                     H4(0x550 + kk, pos, qz((A + B + 1) >> 1), tmax), H3(0x560 + kk, qz(A + B + P + Pn + O), q.gg >> 2),
                     H4(0x570 + kk, lq, qz(A), r3), H4(0x580 + kk, lq, lnq, ocq), H4(0x590 + kk, qz(A), dq, r3),
                     H4(0x5A0 + kk, klog(run8 + 1) >> 2, klog(prun8 + 1) >> 2, qz(A))]
                m.ms2 = kk * 64 + (63 if r == 3 else band * 2 + int(bt == 2))
                if not m.code(h, 512 + min(kk, 7) * 16 + lq, 512 + kk * 16 + lnq): break
                k += 1
            a = k
            if lb and a >= 15:
                if k >= 16:
                    nbo = 1
                    while nbo < lb:
                        hh = [H3(0x600, nbo, lb), H3(0x601, nbo, klog(A + 1) >> 3), H3(0x602, nbo, lq),
                              H4(0x603, nbo, klog(P + 1) >> 3, klog(B + 1) >> 3)]
                        if not m.code(hh, 100 + nbo, 210 + nbo): break
                        nbo += 1
                    nb = nbo; xv = 1
                    for bb in range(nb - 2, -1, -1):
                        xv = (xv << 1) | m.code([H3(0x610, nb, bb), H4(0x611, nb, bb, xv), H4(0x612, nb, bb, klog(A + P + 1) >> 2)], 120 + bb, 230 + bb)
                    a = 15 + xv
                else: a = 15
            sg = 0
            if a:
                ps = sgn(ix[i - 1]) + 1 if i else 1; pps = sgn(pv[i]) + 1
                sg = m.code([H3(0x700, ps, pos), H3(0x701, pps, sgn(oc[i]) + 1 if oc else 3)], 140 + ps, 300 + pps)
            ix[i] = -a if sg else a
            i += 1
        if stop: break
        if r == 3 and i >= lim: nq = qi
    stuff = []
    if m.code([H2(0x800, c), H2(0x801, int(S.pq[c] == 0))], 150, 250):
        nst = m.num(12, H2(0x802, c), 0x803, 151) + 1; ctx = 0
        for k in range(nst):
            b = m.code([H3(0x804, min(k, 16), ctx & 0xFF), H2(0x805, ctx & 1)], 152, 251)
            stuff.append(b); ctx = (ctx << 1) | b
    S.pend[c] = e[2] + 4 * nq; S.pq[c] = nq; S.pgg[c] = q.gg
    S.psf[c] = list(sf); S.prev[c] = ix; S.pex[c] = ex
    return ix, sf, w, nq, stuff


def gwrite(f, g, c, b, ix, sf, w, nq, stuff):
    """the granule's Huffman bits; returns part2_3_length"""
    q = f.g[g][c]; p0 = b.pos
    for i in range(len(w)):
        if w[i] is not None: need(sf[i] < (1 << w[i]), "kmp3 scale factor width"); b.wr(sf[i], w[i])
    e = regions(f, q); i = 0
    for r in range(3):
        t, lb = TC[q.ts[r]], LB[q.ts[r]]
        while i < e[r]:
            if t:
                x, y = ix[i], ix[i + 1]; ax, ay = abs(x), abs(y)
                cx = 15 if lb and ax >= 15 else ax; cy = 15 if lb and ay >= 15 else ay
                need(cx < TMAX[t] and cy < TMAX[t] and (cx << 4 | cy) in ENC[t], "kmp3 pair outside its table")
                b.wr(*ENC[t][cx << 4 | cy])
                if lb and cx == 15: need(ax - 15 < (1 << lb), "kmp3 escape"); b.wr(ax - 15, lb)
                if ax: b.wr(int(x < 0), 1)
                if lb and cy == 15: need(ay - 15 < (1 << lb), "kmp3 escape"); b.wr(ay - 15, lb)
                if ay: b.wr(int(y < 0), 1)
            i += 2
    for _ in range(nq):
        need(i + 4 <= 576, "kmp3 quadruples")
        s = 0
        for j in range(4): need(-1 <= ix[i + j] <= 1, "kmp3 quadruple value"); s = (s << 1) | (ix[i + j] != 0)
        b.wr(*ENC[16 + q.c1][s])
        for j in range(4):
            if ix[i + j]: b.wr(int(ix[i + j] < 0), 1)
        i += 4
    for v in stuff: b.wr(v, 1)
    need(not b.err and b.pos - p0 <= 4095, "kmp3 granule bits")
    return b.pos - p0


def header(S, h):
    m = S.m; same = 1
    for b in range(32):
        pb = (S.ph[b >> 3] >> (7 - (b & 7))) & 1
        bit = m.code([H4(0x900, b, pb, same), H3(0x901, b, (h[b >> 3] >> (8 - (b & 7))) & 0xFF)], 200 + (b & 31), (b & 31) | (same << 5) | 128)
        msk = 0x80 >> (b & 7)
        h[b >> 3] = (h[b >> 3] | msk) if bit else (h[b >> 3] & ~msk & 0xFF)
        same &= int(bit == pb)
    S.ph = bytearray(h)


def frame(S, fl, Rb, n, P, E):
    """one frame; returns (f, E, Sb)"""
    m = S.m; h = bytearray(S.ph); header(S, h)
    f = hparse(h, fl); need(f is not None and f.plen <= n - P, "kmp3 frame header")
    f.crcok = m.code([H2(0xA00, f.prot)], 170, 252) if f.prot else 0
    f.crc = m.num(16, 0xA01, 0xA02, 171) if f.prot and not f.crcok else 0
    f.opq = m.code([0xA10, H2(0xA11, S.popq)], 172, 253)
    f.g = [[Gi(), Gi()], [Gi(), Gi()]]; f.priv = 0; f.scfsi = [0, 0]
    side(S, f, f.opq); S.popq = f.opq
    if f.opq:
        f.mdb = m.num(8 if f.lsf else 9, H2(0xA20, f.lsf), 0xA21, 173)
        S.prev = [[0] * 576, [0] * 576]
        return f, E, 0
    for g in range(f.ngr):
        for c in range(f.nch):
            q = f.g[g][c]; need(q.bv <= 288 and not (q.ws and q.bt == 0), "kmp3 side information")
    anyg = m.code([0xA30, H2(0xA31, S.pgap)], 174, 254)
    gap = m.big(0xA32) + 1 if anyg else 0
    S.pgap = anyg
    Sb = E + gap
    need(Sb <= P and P - Sb < (256 if f.lsf else 512), "kmp3 main data start")
    f.mdb = P - Sb
    gr = [lines(S, f, g, c) for g in range(f.ngr) for c in range(f.nch)]
    b = BitW(Rb, Sb * 8, (P + f.plen) * 8); gi = 0
    for g in range(f.ngr):
        for c in range(f.nch):
            f.g[g][c].p23 = gwrite(f, g, c, b, *gr[gi]); gi += 1
    endb = Sb * 8 + sum(f.g[g][c].p23 for g in range(f.ngr) for c in range(f.nch)); eB = (endb + 7) // 8
    need(eB <= P + f.plen, "kmp3 main data end")
    for bp in range(endb, eB * 8):
        bit = m.code([H2(0xA40, bp & 7)], 176, 255); msk = 0x80 >> (bp & 7)
        Rb[bp >> 3] = (Rb[bp >> 3] | msk) if bit else (Rb[bp >> 3] & ~msk & 0xFF)
    return f, eB, Sb


def varint(p, i):
    x = s = 0
    while i < len(p) and s < 63:
        b = p[i]; i += 1; x |= (b & 127) << s
        if not b & 128: return x, i
        s += 7
    raise Corrupt("kmp3 varint")


def kmp3(p, n):
    need(len(p) >= 16 and p[0] == 1 and p[1] in (0, 24) and p[2] == 0 and p[3] == 0, "kmp3 header")
    cl, rn, rzn = struct.unpack_from("<3I", p, 4)
    need(cl <= len(p) - 16 and rzn <= len(p) - 16 - cl and rn <= n and (p[1] or rzn == rn), "kmp3 sizes")
    ctl = p[16:16 + cl]; rz = p[16 + cl:16 + cl + rzn]; ac = p[16 + cl + rzn:]
    raw = R.decode(24, rz, rn) if p[1] else rz
    need(len(raw) == rn, "kmp3 raw bytes")
    S = State(Model(ac, n)); Rb = bytearray(n + 8); out = bytearray(); rp = 0
    nr, ci = varint(ctl, 0); need(nr <= n, "kmp3 runs")
    for _ in range(nr):
        gap, ci = varint(ctl, ci); nf, ci = varint(ctl, ci); fl, ci = varint(ctl, ci)
        pos = len(out)
        need(gap <= n - pos and gap <= rn - rp and nf and nf <= (n - pos - gap) // 48 and fl <= 65536, "kmp3 run")
        out += raw[rp:rp + gap]; rp += gap
        frs = []; E = P = 0; fend = len(out)
        for k in range(nf):
            need(P <= n, "kmp3 reservoir")
            E0 = E; f, E, Sb = frame(S, fl, Rb, n, P, E)
            need(not k or hsame(frs[0].h, f.h), "kmp3 run header")
            need(f.len <= n - fend, "kmp3 frame length"); fend += f.len
            if not f.opq:
                need(Sb - E0 <= rn - rp, "kmp3 gap bytes"); Rb[E0:Sb] = raw[rp:rp + Sb - E0]; rp += Sb - E0
            P += f.plen; frs.append(f)
            need(S.m.err <= 8, "kmp3 arithmetic-coded frames end early")
        need(P - E <= rn - rp, "kmp3 tail bytes"); Rb[E:P] = raw[rp:rp + P - E]; rp += P - E
        rq = 0
        for f in frs:
            si = siwrite(f)
            out += f.h
            if f.prot: out += struct.pack(">H", crc16(f.h, si) if f.crcok else f.crc)
            out += si + Rb[rq:rq + f.plen]; rq += f.plen
    tail, ci = varint(ctl, ci)
    need(tail == n - len(out) and tail == rn - rp and ci == cl, "kmp3 tail")
    out += raw[rp:rp + tail]
    return bytes(out)


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "v12")
    entries = [l.split()[:2] for l in open(os.path.join(root, "MANIFEST")) if l.strip()]
    for mf in sorted(glob.glob(os.path.join(root, "codecs", "*", "MANIFEST"))):   # codec folders, root-relative paths
        entries += [l.split()[:2] for l in open(mf) if l.strip()]
    for rel in sorted(d for d in os.listdir(root) if d.startswith("r") and os.path.isdir(os.path.join(root, d))):
        for e in json.load(open(os.path.join(root, rel, "frames.json")))["frames"]:
            entries.append([rel + "/" + e["file"], rel + "/" + e["input"]])
    n = 0; bad = []; seen = set()
    for fr, og in entries:
        if fr in seen: continue
        seen.add(fr)
        f = open(os.path.join(root, fr), "rb").read()
        if f[:4] != b"CZN1": continue
        o = None
        for raw, ck, codec, tflag, pay, r0 in R.blocks_of(f):
            if codec != 56: continue
            o = o or open(os.path.join(root, og), "rb").read()
            try:
                need(pay[:4] == b"\0\0\0\0" and tflag == 0, "kmp3 plan prefix")
                need(kmp3(pay[4:], raw) == o[r0:r0 + raw], "bytes differ from the original"); n += 1
            except (Corrupt, IndexError, struct.error, KeyError) as e: bad.append("%s: %s" % (fr, e))
    for b in bad: print(b)
    if bad or not n: sys.exit("KMP3 REFERENCE FAILED (%d problems, %d kmp3 blocks)" % (len(bad), n))
    print("KMP3 REFERENCE PASSED (%d kmp3 blocks decoded to their originals)" % n)


if __name__ == "__main__":
    main()

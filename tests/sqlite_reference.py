#!/usr/bin/env python3
"""Independent decoder for SQLite frames (codec 53, FORMAT.md 7.5), in plain Python.

usage: python3 tests/sqlite_reference.py [--kolmo BIN] [--full] [tests/v12]

Written from FORMAT.md 7.5, not from src/transforms/sqlite.c. For every codec-53 frame of the frozen corpus (the codec
folder tests/v12/codecs/sqlite/ and any other frame listed in a MANIFEST) it:
  - checks the frame rules of 7.5 (one block, raw = orig, flag bit 0 clear, tflag 0, plan 0,0,0,0, a nested frame
    that is neither a video nor a SQLite frame, a layout of at most 3 raw + 2^20 bytes);
  - decodes the nested frame to the layout. Its blocks are decoded here when their coder has a Python reference:
    stored blocks, codecs 24, 27, 28, 29 and 32 (tests/coder_reference.py) and, for frames whose layout is at most
    16 KiB or with --full, the context-mixing codecs 7, 17 and 25 (tests/cm_reference.py, about 1 KB/s). Other
    blocks are decoded by the kolmo binary given with --kolmo (any version-12 decoder), and each such block is then
    checked against its block checksum here (khash64 of tests/format_reference.py). make check runs it with --kolmo
    (sq-tiny-p512.db, a layout under 16 KiB, is decoded wholly here; about 4 s); make check-sqlite-reference runs
    --full (about 50 s);
  - rebuilds the database from the layout by the rules of 7.5 and compares it with the original and with the outer
    block's checksum.
It also checks, on every layout, that copies broken in one way each (version 2, a page size of 2^17, one byte short
or one more, a class length, the group count, the page count, a page kind of 5) are refused, as 7.5 requires.
"""
import glob, os, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from format_reference import khash64  # noqa: E402  (FORMAT.md 2.2)
import coder_reference as R  # noqa: E402  (native coders, FORMAT.md 14-18)

M64 = (1 << 64) - 1


class Corrupt(Exception):
    pass


def need(cond, why):
    if not cond:
        raise Corrupt(why)


def s64(x):
    x &= M64
    return x - (1 << 64) if x >> 63 else x


def leb(p, i, end):
    """LEB128 of FORMAT.md 7.5: at most 10 bytes, the value modulo 2^64"""
    v = 0
    for k in range(10):
        need(i < end, "varint past the end")
        b = p[i]; i += 1
        v |= (b & 127) << (7 * k)
        if not b & 128:
            return v & M64, i
    raise Corrupt("varint longer than 10 bytes")


# ---- SQLite's own encodings (SQLite file format, sections 1.6 and 2.1)
def sqvar(v):
    """SQLite varint of an unsigned 64-bit value: 1 to 9 bytes, big-endian groups of 7 bits, the ninth byte whole"""
    v &= M64
    if v >> 56:
        out = [v & 255]; v >>= 8
        for _ in range(8): out.append((v & 127) | 128); v >>= 7
        return bytes(reversed(out))
    out = [v & 127]; v >>= 7
    while v: out.append((v & 127) | 128); v >>= 7
    return bytes(reversed(out))


def hsize(h):
    """the record header size SQLite writes for serial types whose varints take h bytes"""
    for l in range(1, 10):
        if len(sqvar(h + l)) == l: return h + l
    raise Corrupt("record header")


def stsize(st):
    return (0, 1, 2, 3, 4, 6, 8, 8, 0, 0, 0, 0)[st] if st < 12 else (st - 12) // 2


def intst(v, f4):
    if f4 and v in (0, 1): return 8 + v
    for st, lim in ((1, 1 << 7), (2, 1 << 15), (3, 1 << 23), (4, 1 << 31), (5, 1 << 47)):
        if -lim <= v < lim: return st
    return 6


def local(p, u, index):
    """the local payload bytes of a cell of payload p on a page of usable size u (SQLite file format 1.6)"""
    x = (u - 12) * 64 // 255 - 23 if index else u - 35
    m = (u - 12) * 32 // 255 - 23
    if p <= x: return p
    k = m + (p - m) % (u - 4)
    return k if k <= x else m


# ---- the layout (FORMAT.md 7.5)
NGLOB, NCLS, MAXCOL, MAXG, MAXGCOLS = 23, 8, 2047, 1024, 262144
GVAL = {2, 3, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 19}                     # value streams among the global streams
GCLS = [0] * 23
GCLS[12], GCLS[15], GCLS[17], GCLS[18], GCLS[20], GCLS[22] = 2, 5, 6, 7, 7, 6
CVAL = {1, 4}                                                            # value streams of a group column
CCLS = {0: 1, 1: 2, 2: 3, 3: 4, 4: 2, 5: 5}
PKIND, PFLAG, NCELL, CPTR, CSTART, FREEB, FRAG, CHILD, IKEY, NCOLT, NCOLI = range(11)
RAWLEN, RAWROW, EXC, OVFP, RAWPAY, HDR100, RESID, RAWPG, OVNEXT, OVDATA, WALHDR, OVTAIL = range(11, 23)
TYPES, INTS, FLT, TXT, LEN, BLOB = range(6)


class Stream:
    def __init__(self, t=b"", a=0, n=0, mode=0):
        self.t, self.i, self.e, self.mode, self.prev = t, a, a + n, mode, 0

    def take(self, k):
        need(self.e - self.i >= k, "stream short")
        b = self.t[self.i:self.i + k]; self.i += k
        return b

    def val(self):
        u, self.i = leb(self.t, self.i, self.e)
        x = s64((u >> 1) ^ -(u & 1))
        if self.mode == 1:
            x = s64(x + self.prev); self.prev = x & M64
        return x

    def done(self):
        return self.i == self.e


ABSENT = None   # a group stream not in the directory: every read of it fails, even of 0 bytes


def gs(G, g, col, st):
    s = G[g][2].get((col + 1, st))
    need(s is not ABSENT, "group stream absent")
    return s


def record(D, G, g):
    """one record of group g from its column streams: (bytes)"""
    nc = G[g][1]; hdr = b""; body = bytearray()
    for j in range(nc):
        c = gs(G, g, j, TYPES).take(1)[0]
        v = None
        if c == 0: st = 0
        elif c == 1: v = gs(G, g, j, INTS).val(); st = intst(v, D["f4"])
        elif c == 2: st = 7; body += gs(G, g, j, FLT).take(8)
        elif c == 3:
            s = gs(G, g, j, TXT); need(s.i < s.e, "text stream short")
            k = s.t.find(b"\n", s.i, s.e); need(k >= 0, "text without its newline")
            body += s.t[s.i:k]; st = 13 + 2 * (k - s.i); s.i = k + 1
        elif c in (4, 5):
            ln = gs(G, g, j, LEN).val(); need(0 <= ln <= D["lim"], "text or blob length")
            body += gs(G, g, j, TXT if c == 4 else BLOB).take(ln); st = (13 if c == 4 else 12) + 2 * ln
        elif c == 6:
            st = D["g"][EXC].val(); need(1 <= st <= 11 and st != 7, "serial type of type code 6")
            if st <= 6: v = gs(G, g, j, INTS).val()
        else: raise Corrupt("type code %d" % c)
        if v is not None and st <= 6:
            w = stsize(st); body += (v & ((1 << (8 * w)) - 1)).to_bytes(w, "big") if w else b""
        need(len(body) <= D["lim"], "record longer than the database")
        hdr += sqvar(st)
    hs = hsize(len(hdr)); need(hs <= D["lim"], "record header")
    rec = sqvar(hs) + hdr + bytes(body)
    need(len(rec) <= D["lim"], "record longer than the database")
    return rec


def chain(D, q, data):
    """the rest of a spilled record into its overflow chain from page q (1-based)"""
    P = D["P"]; out = D["out"]; p = 0
    while p < len(data):
        need(2 <= q <= D["npages"] and D["kind"][q - 1] == 3, "overflow chain")
        o = (q - 1) * P; k = min(len(data) - p, P - 4)
        out[o + 4:o + 4 + k] = data[p:p + k]; p += k; D["kind"][q - 1] = 4
        if p == len(data): out[o + 4 + k:o + P] = D["g"][OVTAIL].take(P - 4 - k)
        q = int.from_bytes(out[o:o + 4], "big")


def btree(D, G, o, h):
    """one b-tree page at out[o:o+P], its b-tree header at h"""
    P = D["P"]; out = D["out"]; g = D["g"]
    f = g[PFLAG].take(1)[0]
    need(f in (2, 5, 10, 13), "b-tree flag")
    interior, index = f in (2, 5), f in (2, 10)
    hsz = 12 if interior else 8
    nc = g[NCELL].val(); need(0 <= nc <= 65535, "cell count")
    fr = g[FRAG].take(1)[0]
    fb = g[FREEB].val(); need(0 <= fb <= 65535, "first freeblock")
    pe = h + hsz + 2 * nc; need(pe <= P, "cell pointer array")
    cov = bytearray(P); cov[:pe] = b"\1" * pe
    out[o + h] = f; out[o + h + 1:o + h + 3] = fb.to_bytes(2, "big"); out[o + h + 3:o + h + 5] = nc.to_bytes(2, "big")
    out[o + h + 7] = fr
    if interior:
        v = g[CHILD].val(); need(0 <= v <= 0xFFFFFFFF, "right child"); out[o + h + 8:o + h + 12] = v.to_bytes(4, "big")
    prev = low = P
    for i in range(nc):
        cell = b""
        if interior:
            v = g[CHILD].val(); need(0 <= v <= 0xFFFFFFFF, "child"); cell = v.to_bytes(4, "big")
        if f == 5:
            cell += sqvar(g[IKEY].val())
        else:
            k = g[NCOLI if index else NCOLT].val(); need(0 <= k <= MAXCOL + 1, "column count")
            if k:
                gi = D["gi"].get((1 if index else 0, k - 1)); need(gi is not None, "no such group")
                rowid = gs(G, gi, -1, INTS).val() if f == 13 else 0
                rec = record(D, G, gi); pl = len(rec); loc = local(pl, P, index)
                cell += sqvar(pl)
                if f == 13: cell += sqvar(rowid)
                need(loc + (4 if loc < pl else 0) <= P - len(cell), "cell larger than the page")
                cell += rec[:loc]
                if loc < pl:
                    v = g[OVFP].val(); need(0 <= v <= 0xFFFFFFFF, "overflow pointer")
                    cell += v.to_bytes(4, "big"); chain(D, v, rec[loc:])
            else:
                pl = g[RAWLEN].val(); need(0 <= pl <= 1 << 40, "payload length")
                cell += sqvar(pl)
                if f == 13: cell += sqvar(g[RAWROW].val())
                loc = local(pl, P, index)
                need(loc + (4 if loc < pl else 0) <= P - len(cell), "cell larger than the page")
                cell += g[RAWPAY].take(loc)
                if loc < pl:
                    v = g[OVFP].val(); need(0 <= v <= 0xFFFFFFFF, "overflow pointer"); cell += v.to_bytes(4, "big")
        z = len(cell); need(z <= P, "cell")
        span = max(z, 4); pred = prev - span if prev >= span else 0
        off = pred + g[CPTR].val()
        need(pe <= off < P and off + z <= P, "cell outside the page")
        need(not any(cov[off:off + z]), "cells overlap")
        cov[off:off + z] = b"\1" * z
        out[o + off:o + off + z] = cell
        out[o + h + hsz + 2 * i:o + h + hsz + 2 * i + 2] = off.to_bytes(2, "big")
        prev = off; low = min(low, off)
    v = g[CSTART].val() + (low & 0xFFFF); need(0 <= v <= 65535, "content start")
    out[o + h + 5:o + h + 7] = v.to_bytes(2, "big")
    k = pe
    while k < P:
        if cov[k]: k += 1; continue
        e = k
        while e < P and not cov[e]: e += 1
        out[o + k:o + e] = g[RESID].take(e - k); k = e


def inverse(t, n, stats=None):
    """the database (n bytes) rebuilt from the layout t; Corrupt when the layout is damaged"""
    tn = len(t)
    need(tn >= 80 and t[:4] == b"KSQL" and t[4] == 1 and t[5] <= 3 and 9 <= t[6] <= 16 and t[7] == NCLS, "layout header")
    P = 1 << t[6]; hn, npages = struct.unpack_from("<II", t, 8); wal = t[5] >> 1
    need(80 <= hn <= tn and npages >= 1, "layout header sizes")
    need((32 + npages * (P + 24) if wal else npages * P) == n, "pages and size")
    cls = struct.unpack_from("<8Q", t, 16)
    need(all(c <= tn for c in cls) and sum(cls) == tn - hn, "class lengths")
    i = 80
    ng, i = leb(t, i, hn); need(ng <= MAXG, "group count")
    G, gi, gcols = [], {}, 0
    for _ in range(ng):
        key, i = leb(t, i, hn); need(key <= (1 << 16 | MAXCOL), "group key")
        kind, ncols = key >> 16, key & 0xFFFF; gcols += ncols + 1
        need(ncols <= MAXCOL and gcols <= MAXGCOLS and (kind, ncols) not in gi, "group table")
        gi[(kind, ncols)] = len(G); G.append([kind, ncols, {}])
    ns, i = leb(t, i, hn); need(ns <= (hn - i) // 3, "stream count")
    g = [Stream() for _ in range(NGLOB)]; seen = set(); at = hn; last = None; cl = [0] * NCLS
    for _ in range(ns):
        sid, i = leb(t, i, hn); need(i < hn, "directory"); mode = t[i]; i += 1
        ln, i = leb(t, i, hn); need(0 < ln <= tn - at, "stream length")
        if sid < NGLOB:
            need(sid not in seen, "stream twice"); seen.add(sid); c, val = GCLS[sid], sid in GVAL
            s = g[sid] = Stream(t, at, ln, mode)
        else:
            need(sid >= 64, "stream id")
            x = sid - 64; st, gc = x % 8, x // 8; gg, col = gc // (MAXCOL + 1), gc % (MAXCOL + 1)
            need(gg < len(G) and col <= G[gg][1] and st <= BLOB and (col or st == INTS), "group stream id")
            need((col, st) not in G[gg][2], "stream twice")
            s = G[gg][2][(col, st)] = Stream(t, at, ln, mode); c, val = CCLS[st], st in CVAL
            need(st != FLT or ln % 8 == 0, "float stream length")
        need(mode <= 1 and (val or not mode), "stream mode")
        need(last is None or c > last[0] or (c == last[0] and sid > last[1]), "directory order")
        last = (c, sid); at += ln; cl[c] += ln
    need(at == tn and i == hn and tuple(cl) == cls, "directory sizes")
    for gr in G:       # absent streams of a group: reads fail
        for col in range(gr[1] + 1):
            for st in range(6): gr[2].setdefault((col, st), ABSENT)
    out = bytearray(n)
    D = {"P": P, "npages": npages, "f4": t[5] & 1, "lim": n, "out": out, "g": g, "gi": gi, "kind": bytearray(npages)}
    if wal: out[:32] = g[WALHDR].take(32)
    base = lambda pg: 32 + pg * (P + 24) + 24 if wal else pg * P
    for pg in range(npages):                     # pass A: kinds, pages kept as bytes, overflow pages
        if wal: out[base(pg) - 24:base(pg)] = g[WALHDR].take(24)
        k = g[PKIND].take(1)[0]; D["kind"][pg] = k; o = base(pg)
        if k == 0: out[o:o + P] = g[RAWPG].take(P)
        elif k in (2, 3):
            need(pg and not wal, "overflow page")
            v = g[OVNEXT].val() + pg + 2; need(0 <= v <= 0xFFFFFFFF, "next pointer")
            out[o:o + 4] = v.to_bytes(4, "big")
            if k == 2: out[o + 4:o + P] = g[OVDATA].take(P - 4)
        else: need(k == 1, "page kind")
    for pg in range(npages):                     # pass B: b-tree pages
        if D["kind"][pg] != 1: continue
        o = base(pg)
        h = (100 if int.from_bytes(out[o - 24:o - 20], "big") == 1 else 0) if wal else (0 if pg else 100)
        if h: out[o:o + 100] = g[HDR100].take(100)
        btree(D, G, o, h)
    need(3 not in D["kind"], "an overflow page of a record not filled")
    need(all(s.done() for s in g), "global stream not consumed")
    need(all(s is ABSENT or s.done() for gr in G for s in gr[2].values()), "group stream not consumed")
    if stats is not None:
        for k in D["kind"]:      # a kind-3 page is marked 4 once its record has filled it
            key = "page of kind %d%s" % (min(k, 3), " (log)" if wal else ""); stats[key] = stats.get(key, 0) + 1
    return bytes(out)


# ---- the frame (FORMAT.md 7.3, 7.5) and its nested frame
def nested_layout(g, args, stats):
    """the nested frame g decoded to the layout"""
    nb = struct.unpack_from("<I", g, 20)[0]; o = struct.unpack_from("<Q", g, 12)[0]
    blocks = list(R.blocks_of(g)); cmok = args["full"] or o <= 16384
    if all(c in (0,) + R.NATIVE or (cmok and c in (7, 17, 25)) for _, _, c, _, _, _ in blocks) and \
            all(tf == 0 and pay[:4] == b"\0\0\0\0" for _, _, _, tf, pay, _ in blocks):
        import cm_reference as CM
        out = b""
        for raw, ck, c, tf, pay, _ in blocks:
            d = pay[4:] if c == 0 else CM.decode_any(c, pay[4:], raw) if c in (7, 17, 25) else R.decode(c, pay[4:], raw)
            need(len(d) == raw, "nested block length")
            need(g[10] & 1 or (khash64(d, 0x637a6e31) & 0xFFFFFFFF) == ck, "nested block checksum")
            out += d
            stats["nested block, codec %d, decoded here" % c] = stats.get("nested block, codec %d, decoded here" % c, 0) + 1
        return out
    need(args["kolmo"], "nested frame needs --kolmo (codecs %s)" % sorted({b[2] for b in blocks}))
    with tempfile.NamedTemporaryFile() as tf:
        tf.write(g); tf.flush()
        d = subprocess.run([args["kolmo"], "-q", "-d", "-c", tf.name], capture_output=True).stdout
    need(len(d) == o, "nested frame: the binary's output length")
    for raw, ck, c, _, _, r0 in blocks:
        need(g[10] & 1 or (khash64(d[r0:r0 + raw], 0x637a6e31) & 0xFFFFFFFF) == ck, "nested block checksum")
        stats["nested block, codec %d, by the binary, checksum checked" % c] = stats.get("nested block, codec %d, by the binary, checksum checked" % c, 0) + 1
    return d


def decode_frame(f, args, stats):
    need(len(f) >= 48 and f[:4] == b"CZN1" and f[4] == 12, "frame")
    o, nb = struct.unpack_from("<QI", f, 12)
    raw, comp, ck, codec, tflag = struct.unpack_from("<IIIBB", f, 32)
    need(nb == 1 and codec == 53 and raw == o and not f[10] & 1 and tflag == 0, "codec-53 frame")
    pay = f[48:48 + comp]
    need(len(pay) == comp and comp >= 4 + 48 and pay[:4] == b"\0\0\0\0", "codec-53 payload")
    g = pay[4:]
    need(not (struct.unpack_from("<I", g, 20)[0] == 1 and g[44] in (20, 53)), "nested video or SQLite frame")
    tn = struct.unpack_from("<Q", g, 12)[0]; need(0 < tn <= 3 * raw + (1 << 20), "layout length")
    t = nested_layout(g, args, stats)
    d = inverse(t, raw, stats)
    need((khash64(d, 0x637a6e31) & 0xFFFFFFFF) == ck, "block checksum of the database")
    return d, t


def broken(t):
    """layouts broken in one way each (name, bytes); every one must be refused"""
    hn = struct.unpack_from("<I", t, 8)[0]
    yield "version 2", t[:4] + b"\2" + t[5:]
    yield "page size 2^17", t[:6] + b"\x11" + t[7:]
    yield "one byte short", t[:-1]
    yield "one byte more", t + b"\0"
    yield "class lengths", t[:16] + struct.pack("<Q", struct.unpack_from("<Q", t, 16)[0] + 1) + t[24:]
    yield "group count", t[:80] + bytes([t[80] + 1]) + t[81:]
    yield "page kind 5", t[:hn] + b"\5" + t[hn + 1:]    # stream 0 comes first in class 0
    yield "pages one more", t[:12] + struct.pack("<I", struct.unpack_from("<I", t, 12)[0] + 1) + t[16:]


def main():
    args = {"kolmo": None, "full": False}; a = sys.argv[1:]
    while a and a[0].startswith("--"):
        if a[0] == "--kolmo": args["kolmo"] = a[1]; a = a[2:]
        elif a[0] == "--full": args["full"] = True; a = a[1:]
        else: sys.exit(__doc__)
    root = a[0] if a else os.path.join(HERE, "v12")
    pairs = [l.split()[:2] for l in open(os.path.join(root, "MANIFEST")) if l.strip()]
    for mf in sorted(glob.glob(os.path.join(root, "codecs", "*", "MANIFEST"))):
        pairs += [l.split()[:2] for l in open(mf) if l.strip()]
    stats, bad, frames, layouts = {}, [], 0, []
    for fr, og in pairs:
        f = open(os.path.join(root, fr), "rb").read()
        if len(f) < 48 or f[:4] != b"CZN1" or struct.unpack_from("<I", f, 20)[0] != 1 or f[44] != 53: continue
        o = open(os.path.join(root, og), "rb").read()
        try:
            d, t = decode_frame(f, args, stats)
            need(d == o, "rebuilt database differs from the original")
            frames += 1; layouts.append((fr, t, len(o)))
        except (Corrupt, struct.error, IndexError) as e:
            bad.append("%s: %s" % (fr, e))
    for fr, t, n in layouts:
        for name, b in broken(t):
            try: inverse(b, n); bad.append("%s: broken layout accepted: %s" % (fr, name))
            except (Corrupt, struct.error, IndexError): stats["broken layout refused"] = stats.get("broken layout refused", 0) + 1
    for b in bad: print(b)
    for k in sorted(stats): print("  %5d %s" % (stats[k], k))
    if bad or not frames: sys.exit("SQLITE REFERENCE FAILED (%d bad, %d frames)" % (len(bad), frames))
    print("SQLITE REFERENCE PASSED (%d codec-53 frames rebuilt byte for byte from FORMAT.md 7.5)" % frames)


if __name__ == "__main__":
    main()

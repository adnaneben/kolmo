#!/usr/bin/env python3
"""Independent reference for the container layer of FORMAT.md (container version 12), in plain Python.

usage: python3 tests/format_reference.py [tests/v12]

It shares no code with the C implementation: CRC-32C, kolmo_khash64, the header, the block index, the plan prefix
and tflag rules, the decode working-set byte, container extensions and the CZNS stream are written here from
FORMAT.md. Run over the frozen corpus it checks, for every frame and its original, that:
  - the header, index and trailer obey every rule of FORMAT.md sections 3-6 and 9-10 (10.1: files of several
    members are checked with stream and frame cases built from two corpus files, and bytes after a member that
    start no member are refused);
  - each block's checksum equals the low 32 bits of khash64 of the original's bytes for that block (or, in a frame
    with flag bit 0, of the stored payload seeded with its plan bytes), which pins down khash64 on real data;
  - the khash64 test vectors of tests/khash64_vectors.txt (every length class, three seeds) are reproduced;
  - stored blocks (codec 0) decode by the rule of section 7, and a codec 20, 53 or 57 payload holds a valid nested frame;
  - a PDF frame (section 7.8) obeys its container rules, and the PDX1 layouts of the fixtures are read by the rules of
    7.8: every record is parsed, and the streams of kinds 0 (zlib settings, through Python's zlib) and 1 (stored
    blocks) and of the Type 1 flag are written again and compared with the fixture. Kinds 2, 3 and 4 and the font
    flag are parsed only: their content belongs to their modules.
The coders' own streams (section 8) are not decoded here.
"""
import os, struct, sys, zlib

M64 = (1 << 64) - 1


# ---- CRC-32C (FORMAT.md 2.1)
def _crc_table():
    t = []
    for i in range(256):
        c = i
        for _ in range(8): c = (c >> 1) ^ 0x82F63B78 if c & 1 else c >> 1
        t.append(c)
    return t
_CT = _crc_table()


def crc32c(data, crc=0):
    c = crc ^ 0xFFFFFFFF
    for b in data: c = (c >> 8) ^ _CT[(c ^ b) & 0xFF]
    return c ^ 0xFFFFFFFF


# ---- kolmo_khash64 (FORMAT.md 2.2)
G = 0x9E3779B97F4A7C15
P1 = 0xD6E8FEB86659FD93


def mix64(z):
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & M64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & M64
    return z ^ (z >> 31)


K0 = [mix64((0 + (i + 1) * G) & M64) for i in range(16)]


def fold(a, b):
    r = a * b
    return (r & M64) ^ (r >> 64)


def aval(h):
    h ^= h >> 32; h = (h * P1) & M64; h ^= h >> 32; h = (h * P1) & M64; return h ^ (h >> 32)


def r64(p, i): return struct.unpack_from("<Q", p, i)[0]
def r32(p, i): return struct.unpack_from("<I", p, i)[0]


def khash64(p, seed):
    n = len(p); L = (n * G) & M64; S = (seed * P1) & M64
    if n <= 16:
        if n >= 8: a, b = r64(p, 0), r64(p, n - 8)
        elif n >= 4: a, b = r32(p, 0), r32(p, n - 4)
        elif n: a, b = p[0] | p[n >> 1] << 8 | p[n - 1] << 16, 0
        else: a = b = 0
        return aval(fold(a ^ K0[0] ^ S, b ^ K0[1] ^ L) ^ seed ^ n)
    if n <= 64:
        h = (fold(r64(p, 0) ^ K0[0] ^ S, r64(p, 8) ^ K0[1]) + fold(r64(p, n - 16) ^ K0[2], r64(p, n - 8) ^ K0[3] ^ L)) & M64
        if n > 32:
            h = (h + fold(r64(p, 16) ^ K0[4], r64(p, 24) ^ K0[5] ^ S) + fold(r64(p, n - 32) ^ K0[6], r64(p, n - 24) ^ K0[7])) & M64
        return aval(h ^ seed ^ n)
    K = [(K0[i] + (-S if i & 1 else S)) & M64 for i in range(16)]
    K += K[:8]
    acc = [K[8 + i] ^ K[i] for i in range(8)]

    def stripe(off, t):
        for i in range(8):
            v = r64(p, off + 8 * i); d = v ^ K[t + i]
            acc[i] = (acc[i] + (d & 0xFFFFFFFF) * (d >> 32) + v) & M64
    ns = (n - 1) // 64; s = 0
    while s + 16 <= ns:
        for t in range(16): stripe((s + t) * 64, t)
        for i in range(8): acc[i] = ((acc[i] ^ (acc[i] >> 47) ^ K[8 + i]) * 0x9E3779B1) & M64
        s += 16
    while s < ns: stripe(s * 64, s & 15); s += 1
    stripe(n - 64, ns & 15)
    h = L ^ seed
    for i in range(0, 8, 2): h = (h + fold(acc[i] ^ K[8 + i], acc[i + 1] ^ K[9 + i])) & M64
    return aval(h)


# ---- the frame (FORMAT.md 3-7, 9-10)
class Bad(Exception): pass

MAXF = {0: 0, 1: 2, 2: 2, 3: 4, 4: 10, 5: 6, 6: 7, 7: 8, 8: 9, 9: 0, 10: 12, 11: 14}   # plan 12: PDF frames only (7.8)
STEPS = [1048576, 1143481, 1246975, 1359835, 1482911, 1617126, 1763488, 1923097]
V12_CODECS = {0, 5, 7, 12, 14, 16, 17, 18, 19, 20, 24, 25, 26, 27, 28, 29, 31, 32, 52, 56, 57}
WHOLE = {20, 53, 54, 57, 58}   # whole-frame codecs (FORMAT.md 7.3): the single block of a frame, never nested
LEAF_ONLY = {14, 15, 21, 23, 27}   # 14 and 27: refused as block codecs from the Unreleased fix (FORMAT.md 8.1)


def memd_bytes(v): return 0 if v == 0 else STEPS[v & 7] << (v >> 3)


def tflag_ok(t, f):
    if f == 0: return True
    if f > MAXF[t] and not (t == 3 and f == 13): return False   # tflag 13 is above the plan's range (FORMAT.md 6.1, 8.3)
    allowed = {1: {1, 2}, 2: {1}, 3: {3, 4, 13}, 4: {5, 10}, 5: {6}, 6: {7}, 7: {8}, 8: {9}, 10: {12}, 11: {14}}
    return f in allowed.get(t, set())


def check_frame(f, orig=None, nested=False):
    """returns the number of blocks whose checksum was verified against orig"""
    if len(f) < 32 or f[:4] != b"CZN1": raise Bad("magic")
    if f[4] != 12: raise Bad("version %d" % f[4])
    if f[10] & ~1: raise Bad("flags")
    rt = f[10] & 1
    o, nb, bsz = struct.unpack_from("<QII", f, 12)
    if o >= 1 << 63: raise Bad("orig")
    if 32 + 16 * nb > len(f): raise Bad("index outside the frame")
    if crc32c(f[:28] + f[32:32 + 16 * nb]) != r32(f, 28): raise Bad("header crc")
    po, ro, checked, blocks = 32 + 16 * nb, 0, 0, []
    for i in range(nb):
        raw, comp, ck, codec, tflag = struct.unpack_from("<IIIBB", f, 32 + 16 * i)   # bytes 14-15: ignored
        if raw > o - ro: raise Bad("raw sizes exceed orig")
        if codec == 0 and comp != raw + 4: raise Bad("stored block size")
        if codec not in V12_CODECS and codec not in (20, 53): raise Bad("codec %d not in version 12" % codec)
        if po + comp > len(f): raise Bad("payload outside the frame")
        blocks.append((raw, comp, ck, codec, tflag, po, ro)); po += comp; ro += raw
    if ro != o: raise Bad("raw sizes do not add up to orig")
    if po != len(f):   # container extensions (section 9)
        tr = f[-24:]
        if len(f) - po < 24 or tr[:4] != b"KEXT" or tr[4] != 1 or tr[5:8] != b"\0\0\0" or crc32c(tr[:20]) != r32(tr, 20):
            raise Bad("bytes after the last payload are not extensions")
        count, total = struct.unpack_from("<IQ", tr, 8)
        if total != len(f) - 24 - po: raise Bad("extension length")
        q = po   # section CRCs belong to the features that read them (FORMAT.md 9), not to frame validity
        for _ in range(count):
            if po + total - q < 16: raise Bad("extension section")
            ln = struct.unpack_from("<Q", f, q + 4)[0]
            if ln > po + total - q - 16: raise Bad("extension section length")
            q += 16 + ln
        if q != po + total: raise Bad("extension sections")
    if f[11]:
        floor = max((2 * b[0] + b[0] // 8 + 16384 + (1 << 20) for b in blocks), default=0)
        if floor > memd_bytes(f[11]): raise Bad("memd below the buffer floor")
    if nb == 1 and blocks[0][3] in (20, 53, 57):   # video, SQLite, columnar: one block, plan bytes 0, then a nested frame (7.3, 7.5, 27.1)
        raw, comp, ck, codec, tflag, p0, _ = blocks[0]
        if tflag == 15:   # PDF frame (section 7.8): codec 20, plan 12, a, 0, 0 with a = what the recipe holds (bits 0 and 1)
            if codec != 20 or rt or raw != o or f[p0] != 12 or f[p0 + 1] > 3 or f[p0 + 2:p0 + 4] != b"\0\0": raise Bad("PDF block")
        elif rt or tflag or raw != o or f[p0:p0 + 4] != b"\0\0\0\0": raise Bad("video block")
        if nested: raise Bad("a whole frame inside one")
        g = f[p0 + 4:p0 + comp]
        if len(g) >= 48 and any(g[32 + 16 * i + 12] in WHOLE for i in range(r32(g, 20)) if 32 + 16 * i + 12 < len(g)):
            raise Bad("a nested frame holding a whole-frame codec")
        check_frame(g, None, nested=True)
        if codec == 57:   # 27.1, 27.4: the layout's length, and a declared figure that covers the frame's own buffers
            tn = struct.unpack_from("<Q", g, 12)[0]
            if not 0 < tn <= 10 * raw + (1 << 20): raise Bad("columnar layout length")
            if not f[11] or memd_bytes(g[11]) + 2 * raw + tn > memd_bytes(f[11]): raise Bad("columnar frame: memd below its buffers")
        if tflag == 15:
            if not 6 <= r64(g, 12) <= 16 * o + (2 << 20): raise Bad("PDF layout length")
            # the declared working set: the nested frame's figure, the output, the layout and at least 2 MiB of scratch
            if memd_bytes(f[11]) < memd_bytes(g[11]) + o + r64(g, 12) + (2 << 20): raise Bad("PDF frame declares less than it needs")
        if orig is not None:
            if (khash64(orig, 0x637a6e31) & 0xFFFFFFFF) != ck: raise Bad("video checksum")
            checked += 1
        return checked
    for raw, comp, ck, codec, tflag, p0, r0 in blocks:
        if codec in WHOLE or codec in LEAF_ONLY: raise Bad("codec %d as a block" % codec)
        if comp < 4: raise Bad("no plan prefix")
        t, a, b, c = f[p0:p0 + 4]
        if t > 11 or (t == 11 and (b > 15 or c)): raise Bad("plan prefix")
        if codec == 0 and (t or a or b or c or tflag): raise Bad("stored block with a plan or a transform")   # 7.1
        if codec in (12,) or t == 9:
            if codec != 12 or t != 9 or tflag: raise Bad("graph block")
        elif codec in (16, 19, 26, 31, 52, 56):
            if t or b or c or tflag or (a and not (codec == 19 and a == 1)): raise Bad("plan of codec %d" % codec)
        elif not tflag_ok(t, tflag): raise Bad("tflag %d under plan %d" % (tflag, t))
        if rt:
            if (khash64(f[p0 + 4:p0 + comp], 0x637a6e31 ^ r32(f, p0)) & 0xFFFFFFFF) != ck: raise Bad("rt checksum")
            checked += 1
        if codec == 0 and orig is not None and f[p0 + 4:p0 + comp] != orig[r0:r0 + raw]: raise Bad("stored bytes")
        if not rt and orig is not None:
            if (khash64(orig[r0:r0 + raw], 0x637a6e31) & 0xFFFFFFFF) != ck: raise Bad("block checksum")
            checked += 1
    return checked


def frame_extent(s, p):
    """the length of the CZN1 member at p (FORMAT.md 10.1): its header, index and payloads, then the extension
    sections and their KEXT trailer when the bytes after the payloads are neither the end nor the next member"""
    if len(s) - p < 32 or s[p:p + 4] != b"CZN1": raise Bad("member")
    nb = r32(s, p + 20)
    if 32 + 16 * nb > len(s) - p: raise Bad("index outside the input")
    q = p + 32 + 16 * nb + sum(r32(s, p + 32 + 16 * i + 4) for i in range(nb))
    if q > len(s): raise Bad("payload outside the input")
    start = q
    while len(s) - q >= 4 and s[q:q + 4] not in (b"CZN1", b"CZNS"):
        if s[q:q + 4] == b"KEXT": return q + 24 - p if len(s) - q >= 24 else len(s) - p   # check_frame checks it
        if len(s) - q < 16: break
        q += 16 + r64(s, q + 4)
        if q > len(s): raise Bad("extension section outside the input")
    if q != start: raise Bad("extension sections without their trailer")
    return start - p


def check_stream(s, p, orig):
    """the CZNS member at p: returns (checked, its end, its original length)"""
    # version 1; the reserved bytes 5-7 and segment_bytes are not read (COMPATIBILITY.md: reserved bytes are ignored)
    if len(s) - p < 12 or s[p:p + 4] != b"CZNS" or s[p + 4] != 1: raise Bad("stream header")
    p += 12; ro = checked = 0
    while True:
        if len(s) - p < 8: raise Bad("stream without its terminator")
        n = r64(s, p); p += 8
        if n == 0: break
        if n > len(s) - p: raise Bad("stream frame outside the input")
        fr = s[p:p + n]
        if len(fr) < 32: raise Bad("stream frame")
        o = r64(fr, 12)
        checked += check_frame(fr, orig[ro:ro + o] if orig is not None else None); ro += o; p += n
    return checked, p, ro


def check_file(s, orig):
    """a file is one or more members, each a CZNS stream or a CZN1 frame, decoded in order (FORMAT.md 10.1);
    any other bytes after a member are refused"""
    p = ro = checked = 0
    if not s: raise Bad("empty input")
    while p < len(s):
        if s[p:p + 4] == b"CZNS":
            c, p2, o = check_stream(s, p, orig[ro:] if orig is not None else None)
        elif s[p:p + 4] == b"CZN1":
            p2 = p + frame_extent(s, p); o = r64(s, p + 12)
            c = check_frame(s[p:p2], orig[ro:ro + o] if orig is not None else None)
        else: raise Bad("bytes after a member" if p else "magic")
        checked += c; ro += o; p = p2
    if orig is not None and ro != len(orig): raise Bad("members' length")
    return checked


STREAM_PROBE = "mixed.bin.L3-stream1M.kolmo"   # a CZNS stream of 0.0.2


def member_cases(stream, frame):
    """files of several members, and stream headers: (name, bytes, accepted)"""
    yield "stream, stream", stream + stream, True
    yield "stream, frame", stream + frame, True
    yield "frame, stream", frame + stream, True
    yield "frame, stream, frame, stream", frame + stream + frame + stream, True
    g = bytearray(stream); g[5:8] = b"\x07\x01\xff"; yield "reserved stream bytes set", bytes(g), True
    g = bytearray(stream); g[8:12] = b"\0\0\0\0"; yield "segment_bytes 0", bytes(g), True
    g = bytearray(stream); g[4] = 2; yield "stream version 2", bytes(g), False
    g = bytearray(stream); g[4] = 0; yield "stream version 0", bytes(g), False
    yield "stream, one byte", stream + b"\0", False
    yield "stream, 8 zero bytes", stream + bytes(8), False
    yield "stream, text", stream + b"hello world", False
    yield "stream, truncated stream", stream + stream[:-1], False
    yield "stream, truncated frame", stream + frame[:-1], False
    yield "stream without terminator", stream[:-8], False
    yield "frame, stray byte", frame + b"C", False
    yield "frame, CZNS magic only", frame + b"CZNS", False


def mutations(f):
    """frames that break one rule each (the header CRC recomputed where the rule is not the CRC itself)"""
    def fix(g):
        g = bytearray(g); nb = r32(g, 20)
        struct.pack_into("<I", g, 28, crc32c(bytes(g[:28] + g[32:32 + 16 * nb]))); return bytes(g)
    def put(off, val, crc=True):
        g = bytearray(f); g[off] = val; return fix(g) if crc else bytes(g)
    yield "version 11", put(4, 11)
    yield "version 13", put(4, 13)
    yield "flag bit 1", put(10, f[10] | 2)
    yield "header crc", put(29, f[29] ^ 1, crc=False)
    yield "retired codec 3", put(32 + 12, 3)
    yield "unknown codec 30", put(32 + 12, 30)
    yield "tflag 6 under plan 0", put(32 + 13, 6)
    yield "tflag 15 on an ordinary block", put(32 + 13, 15)
    yield "plan type 12 on an ordinary block", put(32 + 16 * r32(f, 20), 12, crc=False)
    yield "codec 14 as a block", put(32 + 12, 14)
    yield "codec 27 as a block", put(32 + 12, 27)
    yield "orig one more", fix(f[:12] + struct.pack("<Q", r64(f, 12) + 1) + f[20:])
    yield "truncated", f[:-1]
    yield "stray byte", f + b"\0"


# ---- the PDX1 layout of a PDF frame (FORMAT.md 7.8)
PDX_MAX = 25165824


def uvar(b, i, end):
    """shortest-form little-endian base-128 integer of at most 64 bits"""
    v = sh = 0
    while True:
        if i >= end: raise Bad("uvarint past its field")
        c = b[i]; i += 1
        if sh == 63 and c > 1: raise Bad("uvarint over 64 bits")
        v |= (c & 127) << sh
        if not c & 128:
            if c == 0 and sh: raise Bad("uvarint not in its shortest form")
            return v, i
        sh += 7
        if sh > 63: raise Bad("uvarint over 64 bits")


def t1_encrypt(p, r):
    out = bytearray(len(p))
    for i, x in enumerate(p):
        c = x ^ (r >> 8); out[i] = c; r = ((c + r) * 52845 + 22719) & 0xFFFF
    return bytes(out)


def t1_restore(content, l1, l2):
    """the Type 1 flag: charstrings (key 4330), then the whole eexec section (key 55665)"""
    p = bytearray(content[l1:l1 + l2]); pos = j = 0
    while True:
        a, b = p.find(b" RD ", j), p.find(b" -| ", j)
        j = min(x for x in (a, b) if x >= 0) if max(a, b) >= 0 else -1
        if j < 0: break
        k = j
        while k > pos and j - k < 7 and 48 <= p[k - 1] <= 57: k -= 1
        if k == j or k == pos or p[k - 1] != 32: j += 1; continue
        ln = int(p[k:j])
        if ln > len(p) - (j + 4): break
        p[j + 4:j + 4 + ln] = t1_encrypt(p[j + 4:j + 4 + ln], 4330)
        pos = j = j + 4 + ln
    return content[:l1] + t1_encrypt(bytes(p), 55665) + content[l1 + l2:]


def stored_stream(content, wbits, flevel, extra, B):
    """kind 1: a zlib stream of stored blocks of B bytes"""
    cmf = (wbits - 8) << 4 | 8; flg = flevel << 6; flg += 31 - (cmf * 256 + flg) % 31
    if (cmf * 256 + (flevel << 6)) % 31 == 0: flg = flevel << 6
    out = bytearray([cmf, flg]); i = 0
    while True:
        ln = min(B, len(content) - i)
        final = (ln < B) if extra else (i + ln == len(content))
        out += bytes([1 if final else 0]) + struct.pack("<HH", ln, ln ^ 0xFFFF) + content[i:i + ln]; i += ln
        if final: break
    return bytes(out) + struct.pack(">I", zlib.adler32(content))


def pdx1(layout, rebuild=True):
    """Parse a PDX1 layout and check every rule of its recipe. Returns (output, complete, record kinds seen).
    Kinds 0 and 1 and the Type 1 flag are rebuilt here (kind 0 with this Python's zlib, which must write what zlib
    1.2.12 writes); kinds 2, 3, 4 and the font flag belong to their modules' own references: the output stops
    before the first such record (complete is False), and the records after it are still parsed."""
    n = len(layout)
    if n < 6 or layout[:4] != b"PDX1": raise Bad("PDX1 magic")
    R, pos = uvar(layout, 4, n)
    if R == 0 or R > n - pos: raise Bad("recipe length")
    hend = pos + R
    count, pos = uvar(layout, pos, hend)
    if count > (hend - pos) // 5: raise Bad("record count")
    bp, out, kinds, live = hend, bytearray(), set(), rebuild
    for _ in range(count):
        gap, pos = uvar(layout, pos, hend); ulen, pos = uvar(layout, pos, hend)
        if pos >= hend: raise Bad("record without a kind")
        kb = layout[pos]; pos += 1
        if kb & 0xC0: raise Bad("reserved flag")
        kind, t1, font = kb & 15, bool(kb & 16), bool(kb & 32)
        if t1 and font: raise Bad("Type 1 and font flags together")
        kinds.add(kind | (16 if t1 else 0) | (32 if font else 0))
        par = None
        if kind == 0:
            if hend - pos < 3: raise Bad("kind 0 parameters")
            level, strategy, mem, wbits = layout[pos] & 15, layout[pos] >> 4, layout[pos + 1], layout[pos + 2]; pos += 3
            if not (1 <= level <= 9 and strategy <= 4 and 1 <= mem <= 9 and 9 <= wbits <= 15): raise Bad("kind 0 setting")
            if strategy in (2, 3) and level != 1: raise Bad("kind 0: Huffman-only and RLE are written at level 1")
            if strategy == 1 and level < 4: raise Bad("kind 0: filtered is written at levels 4-9")
            par = (level, strategy, mem, wbits)
        elif kind == 1:
            if pos >= hend: raise Bad("kind 1 parameters")
            b0 = layout[pos]; pos += 1
            if b0 & 0x80 or (b0 & 15) < 8: raise Bad("kind 1 header")
            B, pos = uvar(layout, pos, hend)
            if not 1 <= B <= 65535: raise Bad("kind 1 block size")
            par = (b0 & 15, (b0 >> 4) & 3, (b0 >> 6) & 1, B)
        elif kind in (2, 4):
            D, pos = uvar(layout, pos, hend)
            if D < 3 or D > hend - pos: raise Bad("kind %d parameter length" % kind)
            if kind == 4 and (t1 or font): raise Bad("kind 4 with a flag")
            pos += D
        elif kind == 3:
            if t1 or font: raise Bad("kind 3 with a flag")
            olen, pos = uvar(layout, pos, hend)
            if olen < 64 or olen > PDX_MAX or ulen >= olen: raise Bad("kind 3 length")
        else: raise Bad("reserved kind %d" % kind)
        if ulen > PDX_MAX: raise Bad("content length")
        if t1:
            l1, pos = uvar(layout, pos, hend); l2, pos = uvar(layout, pos, hend)
            if ulen > 4194304 or l1 > ulen or l2 > ulen - l1: raise Bad("Type 1 section")
        if font:
            flen, pos = uvar(layout, pos, hend)
            if flen < 12 or flen > PDX_MAX: raise Bad("font length")
        if gap > n - bp or ulen > n - bp - gap: raise Bad("record past the body")
        content = layout[bp + gap:bp + gap + ulen]
        if live:
            out += layout[bp:bp + gap]
            if font or kind >= 2: live = False
            else:
                if t1: content = t1_restore(content, l1, l2)
                if kind == 0:
                    c = zlib.compressobj(par[0], zlib.DEFLATED, par[3], par[2], par[1])
                    out += c.compress(content) + c.flush()
                else: out += stored_stream(content, *par)
        bp += gap + ulen
    if pos != hend: raise Bad("bytes after the last record")
    if live: out += layout[bp:]
    return bytes(out), live, kinds


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "v12")
    assert crc32c(b"123456789") == 0xE3069283   # the CRC-32C check value
    # khash64 test vectors (FORMAT.md 2.2): input byte i is (31 i + 7) mod 256; every length class and seed
    data = bytes((31 * i + 7) & 255 for i in range(70000))
    vec = os.path.join(os.path.dirname(os.path.abspath(__file__)), "khash64_vectors.txt")
    for line in open(vec):
        n, s, h = line.split()
        if khash64(data[:int(n)], int(s, 16)) != int(h, 16): sys.exit("khash64 vector failed: length %s seed %s" % (n, s))
    import json, glob
    pairs = [l.split() for l in open(os.path.join(root, "MANIFEST")) if l.strip()]
    for mf in sorted(glob.glob(os.path.join(root, "codecs", "*", "MANIFEST"))):   # codec folders (COMPATIBILITY.md)
        pairs += [l.split() for l in open(mf) if l.strip()]
    for j in glob.glob(os.path.join(root, "r*", "frames.json")):
        rel = os.path.basename(os.path.dirname(j))
        pairs += [[rel + "/" + e["file"], rel + "/" + e["input"]] for e in json.load(open(j))["frames"] if "stream1M" in e["file"]]
    probe = open(os.path.join(root, "r0.0.2", "text.txt.L3.kolmo"), "rb").read()   # one block, codec 32, plan 0
    for name, g in mutations(probe):
        try: check_frame(g); sys.exit("reference accepted a broken frame: " + name)
        except (Bad, struct.error): pass
    # a PDF frame (section 7.8; written from 0.0.3 on, so not in a release folder yet): the fuzz seed and its original
    here = os.path.dirname(os.path.abspath(__file__))
    pdf = open(os.path.join(here, "..", "fuzz", "corpus", "pdf", "frame-zlib_settings.L5"), "rb").read()[1:]
    if check_frame(pdf, open(os.path.join(here, "pdfflate", "zlib_settings.pdf"), "rb").read()) != 1: sys.exit("PDF frame: checksum not verified")
    for off, val, name in ((32 + 16, 0, "plan 0"), (32 + 17, 4, "plan parameter a"), (32 + 18, 1, "plan parameter b"), (32 + 13, 14, "tflag 14")):
        g = bytearray(pdf); g[off] = val; g[28:32] = struct.pack("<I", crc32c(bytes(g[:28] + g[32:48])))
        try: check_frame(bytes(g)); sys.exit("reference accepted a broken PDF frame: " + name)
        except (Bad, struct.error): pass
    for v, name in ((0, "no declared working set"), (pdf[11] - 8, "half the declared working set")):
        g = bytearray(pdf); g[11] = v; g[28:32] = struct.pack("<I", crc32c(bytes(g[:28] + g[32:48])))
        try: check_frame(bytes(g)); sys.exit("reference accepted a broken PDF frame: " + name)
        except (Bad, struct.error): pass
    # the PDX1 layouts of the fixtures (the fuzz seeds; a seed is a selector byte and the layout): every record is
    # parsed by the rules of 7.8, and the streams of kinds 0 and 1 and of the Type 1 flag are written again here,
    # kind 0 by this Python's zlib. A layout of those kinds alone must give its fixture byte for byte; another gives
    # the fixture up to its first record of kind 2, 3 or 4 or with the font flag.
    pdx_whole = pdx_kinds = 0
    for name in sorted(os.listdir(os.path.join(here, "..", "fuzz", "corpus", "pdf"))):
        if not name.startswith("layout-"): continue
        lay = open(os.path.join(here, "..", "fuzz", "corpus", "pdf", name), "rb").read()[1:]
        want = open(os.path.join(here, "pdfflate", name[7:] + ".pdf"), "rb").read()
        try: out, whole, kinds = pdx1(lay)
        except Bad as e: sys.exit("PDX1 layout %s: %s" % (name, e))
        if not want.startswith(out) or (whole and out != want):
            zv = zlib.ZLIB_RUNTIME_VERSION   # zlib 1.2.12 to 1.3.x write the same deflate bytes; zlib-ng and others do not
            if "ng" not in zv and tuple(int(x) for x in zv.split(".")[:3] if x.isdigit()) >= (1, 2, 12) and zv.startswith(("1.2.", "1.3")):
                sys.exit("PDX1 layout %s: the streams written from it are not the fixture's" % name)
            print("PDX1 layout %s: not compared (this Python's zlib is %s, not a zlib 1.2.12 deflate)" % (name, zlib.ZLIB_RUNTIME_VERSION))
        pdx_whole += whole
        for k in kinds: pdx_kinds |= 1 << (k & 15) | (k & 16) << 4 | (k & 32) << 4
        for cut in (5, len(lay) // 2):   # a layout cut short inside its recipe or its body is refused
            try: pdx1(lay[:cut], rebuild=False); sys.exit("reference accepted a cut PDX1 layout: %s at %d" % (name, cut))
            except Bad: pass
    if pdx_whole < 2 or pdx_kinds != 0x31F:   # kinds 0-4 and both flags occur; two layouts are rebuilt whole
        sys.exit("PDX1 layouts: kinds and flags %#x seen, %d rebuilt whole" % (pdx_kinds, pdx_whole))
    sprobe = open(os.path.join(root, "r0.0.2", STREAM_PROBE), "rb").read()
    for name, g, good in member_cases(sprobe, probe):
        try: check_file(g, None); ok = True
        except (Bad, struct.error): ok = False
        if ok != good: sys.exit("reference %s %s" % ("refused" if good else "accepted", name))
    frames = blocks = 0; bad = []
    for fr, og in pairs:
        f = open(os.path.join(root, fr), "rb").read(); o = open(os.path.join(root, og), "rb").read()
        try:
            blocks += check_file(f, o)
        except Bad as e:
            bad.append("%s: %s" % (fr, e))
        frames += 1
    for b in bad: print(b)
    if bad: sys.exit("FORMAT REFERENCE FAILED (%d of %d frames)" % (len(bad), frames))
    print("FORMAT REFERENCE PASSED (%d frames, %d block checksums recomputed from FORMAT.md)" % (frames, blocks))


if __name__ == "__main__":
    main()

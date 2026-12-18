# CLAUDE 2026-12-18 (lane R4F): copied unchanged from the R4 verifier's verify-r4/kwparse.py (branch claude/p4j-r4-verify). Test only.
# CLAUDE 2026-12-18 (R3 verification; copied unchanged from verify-r2/kwparse.py at 7c694b33): prints the structure of a KWB1 file holding P4J frames: per frame the
# version, n, block size, and per block mode/coder/rows/K (PJM segments, checked against pjm_segments(m)).
import sys, struct
MODES = "RAW COLUMN DIRECT_RUN STATIC DIFFERENCE COPIED COPIED_COLUMN DELTA MEAN".split()
def segs(m): k = m // (4 << 20); return 1 if k < 1 else 8 if k > 8 else k
y = open(sys.argv[1], "rb").read()
assert y[:4] == b"KWB1"; n = struct.unpack_from("<Q", y, 4)[0]; S = struct.unpack_from("<I", y, 12)[0]
pos, out, bad = 16, [], 0
at = 0
while at < n:
    w = struct.unpack_from("<I", y, pos)[0]; pz = w & 0x7FFFFFFF; pos += 4
    fr = y[pos:pos + pz]; pos += pz; at += S
    if not (w >> 31): out.append("stored"); continue
    if fr[:3] != b"P4J": out.append("P4B1?" + fr[:4].hex()); continue
    v = fr[3]; fn, B = struct.unpack_from("<II", fr, 4)
    cnt = (fn + B - 1) // B if B else 0
    e, ents = 16, []
    for i in range(cnt):
        L, mode, lag, R, cod = struct.unpack_from("<IBBBB", fr, e); e += 8 + 4 * R; ents.append((L, mode, R, cod))
    p, bl = e, []
    for i, (L, mode, R, cod) in enumerate(ents):
        raw = min(B, fn - i * B)
        desc = MODES[mode] if mode < 9 else str(mode)
        if cod and mode in (1, 4, 6):
            m = raw; q = p
            if mode == 6: m = struct.unpack_from("<I", fr, p)[0]; q = p + 4
            K = ((fr[q] >> 4) & 7) + 1
            if K != segs(m): bad += 1
            desc += f"/c{cod}/K{K}" + ("" if K == segs(m) else "!=%d" % segs(m))
        elif mode in (1, 4, 6): desc += "/runs"
        bl.append(f"{desc}:{raw}")
        p += L
    out.append(f"v{v} B={B} " + ",".join(bl))
print(" | ".join(out) + (" KBAD" if bad else ""))

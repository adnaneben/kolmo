#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, test only, not codec code. THE HELD-OUT SET of lane G2 (lite's split guard,
# version 2; ROUND6.md section 8, "Method, against over-fitting", item 1). Written and committed, with the SHA-256
# digests of every input (heldout.sha256), BEFORE any tuning of the guard. The guard is never tuned on these inputs:
# they are measured once, at the end, and reported as they come out.
#
# 70 inputs of 32 MiB + 1 to 64 MiB whose halves share content in every way RF-verify.md section 3 lists (shared
# pieces below a point-count threshold, shared content only in the second half's first eighth, pieces shorter than
# 32-45 bytes, copy-prefilter self-repeats, halves related by a transform, content placed to dodge fixed probe
# points), plus kinds of my own (near-copies with mutations, reordered blocks, deletions, case flips, column
# permutations, other transforms, partial copies, content shared at the ends) and controls whose halves share no
# content (where the cut is expected to win). Built from the public development corpus (corpus/) and the panel's
# development files (levels-speed-20261216/files.tsv); nothing under corpus-sealed-*. Every random choice comes from
# random.Random(SEED + ":" + name): the seed is fixed and is never changed.
#   python3 -I heldgen.py list          names and sizes
#   python3 -I heldgen.py NAME OUT      write input NAME
import sys, random
SEED = "lane-G2-heldout-2026-12-24"   # never changed
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
C = V + "corpus/"
PANEL = {
    "feather": V + "formats/columnar/corpus/dev/owid_co2.uncompressed.feather",
    "co2db": V + "formats/sqlite/corpus/dev/owid_co2.db",
    "gothic": V + "formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf",
    "gguf": V + "formats/weights/corpus/dev/real_devstral_vblk0.gguf",
    "tar": V + "impact/corpus/dev/tar__canterbury",
    "users": V + "formats/sqlite/corpus/dev/users_noindex_16k.db",
}
M = 1 << 20
_c = {}

def rd(f):
    if f not in _c:
        _c[f] = open(PANEL[f] if f in PANEL else C + f, "rb").read()
    return _c[f]

def take(files, n, start=0):
    """n bytes of the files concatenated (cyclically), from offset start"""
    src = b"".join(rd(f) for f in files)
    out = bytearray(); p = start % len(src)
    while len(out) < n:
        k = min(n - len(out), len(src) - p); out += src[p:p + k]; p = (p + k) % len(src)
    return bytes(out)

# backgrounds (each at least 20 MB, so a half of at most 32 MiB wraps at most once)
TXT = ["dickens", "xml", "loghub_all.log", "api.json", "energy_test.csv"]      # 30.6 MB
WEB = ["webster"]                                                               # 41.5 MB
BIN = ["feather", "ooffice"]                                                    # 38.7 MB
DB = ["co2db", "users", "gothic"]                                               # 41.5 MB
IMG = ["akiyo_cif.y4m"]                                                         # 45.6 MB
GEN = ["SRR835775.fastq"]                                                       # 22.9 MB
NUM = ["owid_energy_f64.npy", "x-ray"]                                          # 32.4 MB
MIX = ["wide_test.csv", "retina.ppm", "llm_bf16_10mb.safetensors", "tar"]       # 27.5 MB

def halves(n): return n // 2, n - n // 2

def place(r, bg, start, size, chunks, order):
    """bg text of `size` bytes with chunks[k] (k in order) inserted at sorted random cuts (then cut to size)"""
    base = take(bg, size, start)
    out = bytearray(); cut = sorted(r.randrange(0, size) for _ in order); p = 0
    for c, k in zip(cut, order):
        out += base[p:c]; out += chunks[k]; p = c
    out += base[p:]
    return bytes(out[:size])

def share(r, n, frac, bga, bgb, lo, hi, shared="rand"):
    """A and B each hold the same chunks (lengths in [lo, hi), total frac of a half) at random places, B in another
    order. shared: rand (incompressible), or a list of files (the chunks are consecutive pieces of them)"""
    h, hb = halves(n); chunks = []; tot = 0
    src = None if shared == "rand" else take(shared, int(frac * h) + hi + 1, r.randrange(0, 1 << 22))
    while tot < frac * h:
        L = r.randrange(lo, hi)
        chunks.append(r.randbytes(L) if src is None else src[tot:tot + L]); tot += L
    idx = list(range(len(chunks)))
    A = place(r, bga, r.randrange(0, 1 << 22), h, chunks, idx)
    r.shuffle(idx)
    B = place(r, bgb, r.randrange(0, 1 << 22), hb, chunks, idx)
    return A + B

def at(r, n, where, frac, bga, bgb, shared="rand"):
    """one shared segment of frac*n bytes: in A at a random place, in B at `where` (a fraction of B: 0 = its start,
    15/16 = its last sixteenth, ...)"""
    h, hb = halves(n); L = int(frac * n)
    A = bytearray(take(bga, h, r.randrange(0, 1 << 22)))
    p = r.randrange(0, h - L)
    if shared == "rand": A[p:p + L] = r.randbytes(L)
    seg = bytes(A[p:p + L])
    B = bytearray(take(bgb, hb, r.randrange(0, 1 << 22)))
    q = min(int(where * hb), hb - L); B[q:q + L] = seg
    return bytes(A) + bytes(B)

def edit(r, n, bg, mode, k):
    """B = A edited every k bytes: ins (insert a random byte), sub (replace a byte), del (drop a byte),
    case (flip the case of one letter in every k-byte stretch)"""
    h, hb = halves(n); A = take(bg, h, r.randrange(0, 1 << 22)); out = bytearray(); p = r.randrange(0, h // 4)
    while len(out) < hb:
        if p + k >= h: p = 0
        piece = A[p:p + k]
        if mode == "ins": out += piece; out.append(r.randrange(256))
        elif mode == "sub": out += piece[:-1]; out.append((piece[-1] + 1 + r.randrange(255)) & 255)
        elif mode == "del": out += piece[:-1]
        else:
            b = bytearray(piece); j = r.randrange(0, len(b))
            if 65 <= b[j] <= 90 or 97 <= b[j] <= 122: b[j] ^= 32
            out += b
        p += k
    return A + bytes(out[:hb])

def records(r, n, bg, sep, how):
    """B = A's records (split at sep) shuffled (how = shuf), or each record's fields permuted (how = cols, CSV)"""
    h, hb = halves(n); A = take(bg, h, r.randrange(0, 1 << 22)); recs = A.split(sep)
    if how == "shuf": r.shuffle(recs)
    else:
        perm = None; out = []
        for rec in recs:
            f = rec.split(b",")
            if perm is None or len(perm) != len(f): perm = list(range(len(f))); r.shuffle(perm)
            out.append(b",".join(f[i] for i in perm))
        recs = out
    B = sep.join(recs)
    while len(B) < hb: B += sep + B
    return A + B[:hb]

def selfrep(r, n, bg, fr, mat="text"):
    """copy-prefilter cases: copies of 2-8 KiB from at most 1 MiB back in the same half. fr: the fraction of each
    sixteenth of the input that is covered (16 values)"""
    x = bytearray(take(bg, n, r.randrange(0, 1 << 22)) if mat == "text" else r.randbytes(n))
    h = n // 2; b = n // 16
    for s in range(16):
        lo = s * b; hi = n if s == 15 else lo + b; floor = 0 if s < 8 else h; p = lo
        while p < hi:
            L = r.randrange(2048, 8192)
            if r.random() < fr[s] and p - floor > L + 16:
                d = r.randrange(L + 1, min(1 << 20, p - floor)); e = min(p + L, hi); x[p:e] = x[p - d:e - d]
            p += L
    return bytes(x)

def transform(r, n, bg, how, start=None):
    """B = a transform of A's bytes (no long common strings in most cases)"""
    h, hb = halves(n); A = take(bg, h, r.randrange(0, 1 << 22) if start is None else start)
    if how == "add1_16":
        a = bytearray(A)
        for i in range(0, len(a) - 1, 2):
            v = (a[i] | a[i + 1] << 8) + 1 & 0xffff; a[i] = v & 255; a[i + 1] = v >> 8
        B = bytes(a)
    elif how == "add3_8": B = A.translate(bytes((i + 3) & 255 for i in range(256)))
    elif how == "xor55": B = A.translate(bytes(i ^ 0x55 for i in range(256)))
    elif how == "bswap16":
        a = bytearray(A); a[0:len(a) - 1:2], a[1:len(a):2] = A[1:len(a):2], A[0:len(a) - 1:2]; B = bytes(a)
    elif how == "rev4": m = len(A) // 4 * 4; B = b"".join(A[i:i + 4] for i in range(m - 4, -1, -4))
    elif how == "revbytes": B = A[::-1]
    elif how == "rot13":
        t = bytearray(range(256))
        for c0 in (65, 97):
            for i in range(26): t[c0 + i] = c0 + (i + 13) % 26
        B = A.translate(bytes(t))
    elif how == "upper": B = A.upper()
    elif how == "delta8":
        a = bytearray(len(A)); prev = 0
        for i, c in enumerate(A): a[i] = (c - prev) & 255; prev = c
        B = bytes(a)
    elif how == "utf16": B = b"".join(bytes((c, 0)) for c in A[:hb // 2 + 1])
    elif how == "hex": B = A[:hb // 2 + 1].hex().encode()
    elif how == "b64":
        import base64; B = base64.b64encode(A[:hb * 3 // 4 + 3])
    elif how == "crlf": B = A.replace(b"\n", b"\r\n")
    else: raise ValueError(how)
    while len(B) < hb: B += B
    return A + B[:hb]

def alt(r, n, bga, bgb, R, jitter=0):
    """B alternates pieces of A (in order, from a random start) with pieces of other text; piece lengths R (+-jitter)"""
    h, hb = halves(n); A = take(bga, h, r.randrange(0, 1 << 22)); O = take(bgb, hb, r.randrange(0, 1 << 22))
    out = bytearray(); p = r.randrange(0, h // 2); q = 0
    while len(out) < hb:
        L1 = R + (r.randrange(-jitter, jitter + 1) if jitter else 0); L2 = R + (r.randrange(-jitter, jitter + 1) if jitter else 0)
        if p + L1 >= h: p = 0
        out += A[p:p + L1]; out += O[q:q + L2]; p += L1; q += L2
    return A + bytes(out[:hb])

def dodge(r, n, bga, bgb, gap):
    """hostile, of my own: B = copies of A's segments except `gap` bytes of other text around each of RF's probe
    points of bins 8-15 AND around the points of a 1/3-shifted grid (a guard with another fixed grid is dodged too)"""
    h, hb = halves(n); A = take(bga, h, r.randrange(0, 1 << 22)); B = bytearray(take(bgb, hb, r.randrange(0, 1 << 22)))
    pts = sorted([(2 * k + 1) * n // 8192 for k in range(2048, 4096)] + [(6 * k + 1) * n // 24576 for k in range(6144, 12288)])
    prev = h
    for i in pts + [n + gap]:
        a, b = prev, min(i - gap // 2, n)
        if b > a:
            o = r.randrange(0, h - (b - a)); B[a - h:b - h] = A[o:o + b - a]
        prev = max(prev, i + gap // 2)
    return A + bytes(B[:hb])

def mutate(r, n, bg, rate):
    """B = A with a fraction `rate` of its bytes replaced at random places"""
    h, hb = halves(n); A = take(bg, h, r.randrange(0, 1 << 22)); B = bytearray(A)
    while len(B) < hb: B += A
    del B[hb:]
    for _ in range(int(rate * hb)): B[r.randrange(0, hb)] = r.randrange(256)
    return A + bytes(B)

def blocks(r, n, bg, bs, frac=1.0, other=None):
    """B = A's bs-byte blocks in random order; with frac < 1, only that fraction of B's blocks comes from A, the
    rest from `other`"""
    h, hb = halves(n); A = take(bg, h, r.randrange(0, 1 << 22)); O = take(other or bg, hb, r.randrange(0, 1 << 22))
    k = h // bs; idx = list(range(k)); r.shuffle(idx); out = bytearray(); j = 0; q = 0
    while len(out) < hb:
        if r.random() < frac: out += A[idx[j % k] * bs:idx[j % k] * bs + bs]; j += 1
        else: out += O[q:q + bs]
        q += bs
    return A + bytes(out[:hb])

def concat(r, n, parts):
    """the files of each part one after another, equal lengths (a control: no content shared between parts)"""
    k = len(parts); out = bytearray()
    for i, p in enumerate(parts):
        L = n // k if i < k - 1 else n - n // k * (k - 1)
        out += take(p, L, r.randrange(0, 1 << 22)) if p != ["rand"] else r.randbytes(L)
    return bytes(out)

def abx(r, n, pat, srcs):
    """parts in pattern pat (e.g. "ABA"): equal letters are the same bytes"""
    k = len(pat); L = n // k; seen = {}; out = bytearray()
    for i, c in enumerate(pat):
        if c not in seen: seen[c] = take(srcs[c], L + n % k, r.randrange(0, 1 << 22))
        out += seen[c][:L if i < k - 1 else n - L * (k - 1)]
    return bytes(out)

S = [
    # A. shared chunks of 16-64 KiB (or 1-4 KiB), rand = incompressible, else text/binary from other files
    ("hs_rand0.5_40M", 40 * M, lambda r, n: share(r, n, 0.005, TXT, WEB, 16384, 65536)),
    ("hs_rand1_36M", 36 * M, lambda r, n: share(r, n, 0.01, WEB, TXT, 16384, 65536)),
    ("hs_rand2_52M", 52 * M, lambda r, n: share(r, n, 0.02, TXT, WEB, 16384, 65536)),
    ("hs_rand4_44M", 44 * M, lambda r, n: share(r, n, 0.04, DB, BIN, 16384, 65536)),
    ("hs_rand8_60M", 60 * M, lambda r, n: share(r, n, 0.08, WEB, TXT, 16384, 65536)),
    ("hs_rand3_small_48M", 48 * M, lambda r, n: share(r, n, 0.03, TXT, WEB, 1024, 4096)),
    ("hs_text2_48M", 48 * M, lambda r, n: share(r, n, 0.02, WEB, TXT, 16384, 65536, ["xml"])),
    ("hs_text10_40M", 40 * M, lambda r, n: share(r, n, 0.10, WEB, GEN, 16384, 65536, ["dickens"])),
    ("hs_text30_56M", 56 * M, lambda r, n: share(r, n, 0.30, TXT, WEB, 16384, 65536, ["SRR835775.fastq"])),
    ("hs_bin3_44M", 44 * M, lambda r, n: share(r, n, 0.03, BIN, IMG, 16384, 65536, ["x-ray"])),
    ("hs_img6_50M", 50 * M, lambda r, n: share(r, n, 0.06, IMG, NUM, 16384, 65536, ["retina.ppm"])),
    ("hs_rand1.5_32M+1", 32 * M + 1, lambda r, n: share(r, n, 0.015, GEN, DB, 16384, 65536)),
    # B. where in B the shared content is
    ("loc_bin8_rand_40M", 40 * M, lambda r, n: at(r, n, 0.0, 1 / 16, TXT, WEB)),
    ("loc_bin8_text_56M", 56 * M, lambda r, n: at(r, n, 0.0, 1 / 16, WEB, DB, "text")),
    ("loc_tail_rand_48M", 48 * M, lambda r, n: at(r, n, 15 / 16, 1 / 32, TXT, WEB)),
    ("loc_mid_rand_36M", 36 * M, lambda r, n: at(r, n, 0.5, 1 / 40, WEB, GEN)),
    ("loc_bin8_small_60M", 60 * M, lambda r, n: at(r, n, 0.0, 1 / 64, DB, TXT)),
    ("loc_quarter_text_44M", 44 * M, lambda r, n: at(r, n, 0.25, 1 / 8, TXT, BIN, "text")),
    # C. shared content in short pieces
    ("short_ins16_40M", 40 * M, lambda r, n: edit(r, n, WEB, "ins", 16)),
    ("short_ins24_52M", 52 * M, lambda r, n: edit(r, n, TXT, "ins", 24)),
    ("short_ins36_44M", 44 * M, lambda r, n: edit(r, n, GEN, "ins", 36)),
    ("short_sub12_36M", 36 * M, lambda r, n: edit(r, n, TXT, "sub", 12)),
    ("short_sub30_48M", 48 * M, lambda r, n: edit(r, n, WEB, "sub", 30)),
    ("short_del20_44M", 44 * M, lambda r, n: edit(r, n, TXT, "del", 20)),
    ("short_case16_38M", 38 * M, lambda r, n: edit(r, n, WEB, "case", 16)),
    ("short_bin_sub8_42M", 42 * M, lambda r, n: edit(r, n, DB, "sub", 8)),
    ("short_wordshuf_40M", 40 * M, lambda r, n: records(r, n, ["dickens"], b" ", "shuf")),
    ("short_lineshuf_log_48M", 48 * M, lambda r, n: records(r, n, ["loghub_all.log", "xml"], b"\n", "shuf")),
    ("short_csvcols_44M", 44 * M, lambda r, n: records(r, n, ["wide_test.csv", "energy_test.csv"], b"\n", "cols")),
    ("short_fastqshuf_50M", 50 * M, lambda r, n: records(r, n, GEN, b"\n", "shuf")),
    # D. copy-prefilter cases (self-repeats inside each half)
    ("pf_late_48M", 48 * M, lambda r, n: selfrep(r, n, WEB + ["dickens"], [0.1, 0.1] + [0.3] * 6 + [0.0] + [0.7] * 7)),
    ("pf_even_40M", 40 * M, lambda r, n: selfrep(r, n, TXT + GEN, [0.5] * 16)),
    ("pf_bin8gap_56M", 56 * M, lambda r, n: selfrep(r, n, WEB + GEN, [0.35, 0.35] + [0.4] * 6 + [0.08] + [0.6] * 7)),
    ("pf_rand_44M", 44 * M, lambda r, n: selfrep(r, n, None, [0.3] * 8 + [0.0] + [0.8] * 7, "rand")),
    ("pf_light_36M", 36 * M, lambda r, n: selfrep(r, n, TXT + WEB, [0.04] * 8 + [0.04] + [0.9] * 7)),
    ("pf_firsthalf_52M", 52 * M, lambda r, n: selfrep(r, n, WEB + TXT, [0.8] * 8 + [0.0] * 8)),
    # E. halves related by a transform
    ("tr_add1_16_xray_40M", 40 * M, lambda r, n: transform(r, n, ["x-ray", "hubble_deep_field.ppm"], "add1_16")),
    ("tr_add3_img_48M", 48 * M, lambda r, n: transform(r, n, IMG, "add3_8")),
    ("tr_xor55_text_36M", 36 * M, lambda r, n: transform(r, n, TXT, "xor55")),
    ("tr_bswap16_44M", 44 * M, lambda r, n: transform(r, n, NUM + ["llm_bf16_10mb.safetensors"], "bswap16")),
    ("tr_rev4_48M", 48 * M, lambda r, n: transform(r, n, ["population.i64", "owid_energy_f64.npy", "co2db"], "rev4")),
    ("tr_revbytes_40M", 40 * M, lambda r, n: transform(r, n, WEB, "revbytes")),
    ("tr_rot13_36M", 36 * M, lambda r, n: transform(r, n, ["dickens", "webster"], "rot13")),
    ("tr_upper_44M", 44 * M, lambda r, n: transform(r, n, ["xml", "api.json", "dickens", "webster"], "upper")),
    ("tr_delta8_48M", 48 * M, lambda r, n: transform(r, n, NUM + ["feather"], "delta8")),
    ("tr_utf16_52M", 52 * M, lambda r, n: transform(r, n, WEB, "utf16")),
    ("tr_hex_40M", 40 * M, lambda r, n: transform(r, n, BIN, "hex")),
    ("tr_b64_44M", 44 * M, lambda r, n: transform(r, n, DB, "b64")),
    ("tr_crlf_48M", 48 * M, lambda r, n: transform(r, n, ["loghub_all.log", "SRR835775.fastq"], "crlf")),
    # F. hostile: shared content placed to dodge probe points, alternations
    ("ev_alt2k_48M", 48 * M, lambda r, n: alt(r, n, TXT, WEB, 2048)),
    ("ev_alt512_40M", 40 * M, lambda r, n: alt(r, n, WEB, TXT, 512, 200)),
    ("ev_alt8k_56M", 56 * M, lambda r, n: alt(r, n, DB, BIN, 8192)),
    ("ev_alt90_44M", 44 * M, lambda r, n: alt(r, n, TXT, GEN, 90, 30)),
    ("ev_dodge4k_44M", 44 * M, lambda r, n: dodge(r, n, TXT, WEB, 4096)),
    ("ev_dodge1k_60M", 60 * M, lambda r, n: dodge(r, n, WEB, DB, 1024)),
    # G. near-copies
    ("nc_mut0.1_48M", 48 * M, lambda r, n: mutate(r, n, WEB, 0.001)),
    ("nc_mut3_40M", 40 * M, lambda r, n: mutate(r, n, TXT, 0.03)),
    ("nc_mut10_bin_36M", 36 * M, lambda r, n: mutate(r, n, BIN, 0.10)),
    ("nc_blocks64k_52M", 52 * M, lambda r, n: blocks(r, n, DB, 65536)),
    ("nc_blocks4k_44M", 44 * M, lambda r, n: blocks(r, n, TXT, 4096)),
    ("nc_partial30_48M", 48 * M, lambda r, n: blocks(r, n, WEB, 16384, 0.30, IMG)),
    ("nc_partial10_56M", 56 * M, lambda r, n: blocks(r, n, IMG, 32768, 0.10, GEN)),
    # H. controls: halves without shared content (the cut is expected to win or to cost little)
    ("ctl_web_dickens_40M", 40 * M, lambda r, n: concat(r, n, [WEB, ["dickens", "xml"]])),
    ("ctl_img_xray_48M", 48 * M, lambda r, n: concat(r, n, [IMG, ["x-ray", "hubble_deep_field.ppm", "retina.ppm"]])),
    ("ctl_fastq_csv_44M", 44 * M, lambda r, n: concat(r, n, [GEN, ["energy_test.csv", "wide_test.csv"]])),
    ("ctl_gguf_text_56M", 56 * M, lambda r, n: concat(r, n, [["gguf"], WEB])),
    ("ctl_feather_db_52M", 52 * M, lambda r, n: concat(r, n, [["feather"], DB])),
    ("ctl_webster_36M", 36 * M, lambda r, n: take(WEB, n, 3 * M)),
    ("ctl_akiyo_42M", 42 * M, lambda r, n: take(IMG, n, 1 * M)),
    ("ctl_noise_text_40M", 40 * M, lambda r, n: concat(r, n, [["rand"], WEB])),
    ("ctl_tar_bin_64M-1", 64 * M - 1, lambda r, n: concat(r, n, [MIX, BIN])),
    ("ctl_four_64M", 64 * M, lambda r, n: concat(r, n, [GEN, NUM, WEB, DB])),
    # I. part patterns
    ("ab_ABA_51M", 51 * M, lambda r, n: abx(r, n, "ABA", {"A": TXT, "B": IMG})),
    ("ab_ABCB_48M", 48 * M, lambda r, n: abx(r, n, "ABCB", {"A": WEB, "B": NUM, "C": GEN})),
]

if __name__ == "__main__":
    if sys.argv[1] == "list":
        for name, n, _ in S: print(name, n)
        sys.exit(0)
    name, out = sys.argv[1], sys.argv[2]
    n, fn = next((n, fn) for nm, n, fn in S if nm == name)
    data = fn(random.Random(SEED + ":" + name), n)
    assert len(data) == n, (name, len(data), n)
    open(out, "wb").write(data)

#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, test only, not codec code. THE HELD-OUT SET of lane R6FIX (lite's split
# guard, version 3). Written and committed with its SHA-256 digests (hogen.sha256) BEFORE any tuning of the guard;
# its results are not looked at until the guard is frozen. 64 inputs of 32-64 MiB, with kinds no earlier generator of
# the round has (G2's heldgen.py, RF-verify's mygen.py, R6-frames' oosgen.py, R4G-verify's vgen.py): byte swaps of
# 16, 32 and 64 bits on new sources, planar against interleaved records, delta- and XOR-coded copies, case-folded and
# re-encoded text (UTF-16, base64, CRLF), edits every k bytes for k in 6..2000, reversed blocks and reversed record
# orders, record-sorted against unsorted halves, continuations of one source, low shared fractions and plain
# unrelated halves. Sources: the public development corpus (corpus/, formats/*/corpus/dev) and seeded PRNGs; nothing
# under corpus-sealed-*. Seeds: "r6fix-ho-" + name, fixed here and never changed.
#   python3 -I hogen.py list            names and sizes
#   python3 -I hogen.py NAME OUT [x]    write input NAME (x: also print its sha256)
import sys, random, array, hashlib, base64
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
C = V + "corpus/"
F = V + "formats/"
M = 1 << 20
_c = {}
def rd(f):
    if f not in _c: _c[f] = open(f if f.startswith("/") else C + f, "rb").read()
    return _c[f]

def take(files, n, start=0):
    """n bytes of the files concatenated (cyclic) from offset start"""
    src = b"".join(rd(f) for f in files)
    out = bytearray(); p = start % len(src)
    while len(out) < n:
        k = min(n - len(out), len(src) - p); out += src[p:p + k]; p = (p + k) % len(src)
    return bytes(out)

def fit(b, n):
    b = bytes(b)
    if len(b) >= n: return b[:n]
    return (b * (n // len(b) + 1))[:n]

def R(name): return random.Random("r6fix-ho-" + name)

COL = F + "columnar/corpus/dev/"
SQL = F + "sqlite/corpus/dev/"
WT = F + "weights/corpus/dev/"
OWIDF = COL + "owid_energy.uncompressed.feather"
CO2F = COL + "owid_co2.uncompressed.feather"
ORDF = COL + "synth_orders.uncompressed.feather"
GHCNF = COL + "ghcn_2024.uncompressed.feather"
GHCNO = COL + "ghcn_2024.none.orc"
USERS = SQL + "users_1m.db"
ORD12 = SQL + "orders_12m.db"
SENS = SQL + "sensors_6m.db"
GGUF16 = WT + "gguf_gpt2_f16_h7.gguf"
ONNX32 = WT + "onnx_gpt2_f32_h2.onnx"
ST32 = WT + "st_gpt2_f32_h8.safetensors"
PTBF = WT + "pt_smollm_bf16_L0-2.pt"
TXT = ["dickens", "xml", "loghub_all.log", "api.json"]
WAV = ["esc50-1-100032-A-0.wav", "esc50-1-16746-A-15.wav", "esc50-1-208757-B-2.wav", "esc50-1-28808-A-43.wav"]
IMG = ["hubble_deep_field.ppm", "retina.ppm"]

def swap(b, w):
    b = b[:len(b) - len(b) % w]
    t = {2: "H", 4: "I", 8: "Q"}[w]
    a = array.array(t); a.frombytes(b); a.byteswap(); return a.tobytes()

# ---- byte swaps ----------------------------------------------------------------------------------------------------
def bswap(name, n, w, src, off, part=1.0):
    """A = src; B = A byte-swapped in words of w bytes (a fraction part of B; the rest unrelated text)"""
    h = n // 2; A = take(src, h, off); k = int((n - h) * part)
    B = swap(A[:k + w], w)[:k]
    if part < 1.0: B += take(["webster"], n - h - k, 12345)
    return A + fit(B, n - h)

# ---- planar against interleaved -------------------------------------------------------------------------------------
def planar(b, w, blk):
    """each blk-byte block of b (records of w bytes) written as w byte planes"""
    out = bytearray(); blk -= blk % w
    for p in range(0, len(b) - len(b) % w, blk):
        c = b[p:p + blk]
        for j in range(w): out += c[j::w]
    return bytes(out)

def interleave(b, w, blk):
    """the inverse of planar(): w planes of each block back to records"""
    out = bytearray(); blk -= blk % w
    for p in range(0, len(b) - len(b) % w, blk):
        c = b[p:p + blk]; m = len(c) // w; r = bytearray(len(c))
        for j in range(w): r[j::w] = c[j * m:(j + 1) * m]
        out += r
    return bytes(out)

def plan(name, n, src, off, w, blk, rev=False):
    """A interleaved records of w bytes, B the same bytes as planes per blk bytes (rev: A planar, B interleaved)"""
    h = n // 2; A = take(src, h, off)
    if rev: A = planar(A, w, blk); B = interleave(A, w, blk)
    else: B = planar(A, w, blk)
    return A + fit(B, n - h)

def csv_cols(name, n, src, off, rows_per):
    """A: CSV rows; B: the same rows column-major per group of rows_per rows (each column's fields joined by ',')"""
    h = n // 2; A = take(src, h, off); L = A.split(b"\n"); out = []
    for i in range(0, len(L), rows_per):
        g = [x.split(b",") for x in L[i:i + rows_per]]; w = max(len(x) for x in g)
        for c in range(w): out.append(b",".join(x[c] if c < len(x) else b"" for x in g))
    return A + fit(b"\n".join(out), n - h)

# ---- delta- and XOR-coded copies -------------------------------------------------------------------------------------
def delta(name, n, src, off, w):
    """B = A delta-coded in words of w bytes (little-endian, wrapping)"""
    h = n // 2; A = take(src, h, off)
    if w == 1:
        B = bytes((A[i] - A[i - 1]) & 255 if i else A[0] for i in range(len(A)))
    else:
        t = {2: "H", 4: "I", 8: "Q"}[w]; a = array.array(t); a.frombytes(A[:len(A) - len(A) % w]); m = (1 << (8 * w)) - 1
        d = array.array(t, [a[0]] + [(a[i] - a[i - 1]) & m for i in range(1, len(a))]); B = d.tobytes()
    return A + fit(B, n - h)

def xorkey(name, n, src, off, klen):
    """B = A XOR a repeating random key of klen bytes"""
    r = R(name); h = n // 2; A = take(src, h, off); key = fit(r.randbytes(klen), len(A))
    B = (int.from_bytes(A, "little") ^ int.from_bytes(key, "little")).to_bytes(len(A), "little")
    return A + fit(B, n - h)

def xorprev(name, n, src, off):
    """B[i] = A[i] ^ A[i-1]"""
    h = n // 2; A = take(src, h, off); a = int.from_bytes(A, "little")
    B = (a ^ (a << 8)).to_bytes(len(A) + 1, "little")[:len(A)]
    return A + fit(B, n - h)

# ---- case-folded and re-encoded text --------------------------------------------------------------------------------
def recode(name, n, src, off, how):
    h = n // 2; A = take(src, h, off)
    if how == "upper": B = A.upper()
    elif how == "lower": B = A.lower()
    elif how == "swapcase": B = A.swapcase()
    elif how == "utf16le": B = A[: (n - h) // 2 + 1].decode("latin-1").encode("utf-16-le")
    elif how == "utf16be": B = A[: (n - h) // 2 + 1].decode("latin-1").encode("utf-16-be")
    elif how == "b64": B = base64.b64encode(A[: (n - h) * 3 // 4 + 3])
    elif how == "crlf": B = A.replace(b"\n", b"\r\n")
    elif how == "titlewords": B = b" ".join(w.capitalize() for w in A.split(b" "))
    return A + fit(B, n - h)

# ---- edits every k bytes -------------------------------------------------------------------------------------------
def every(name, n, src, off, k, how):
    """B = A with an edit after every k bytes: sub (replace one byte), ins (insert one random byte), del (drop one)"""
    r = R(name); h = n // 2; A = take(src, h, off); out = bytearray(); rb = r.randbytes(h // k + 2); j = 0
    step = k if how == "ins" else k + 1        # sub: k kept, 1 replaced; del: k kept, 1 dropped; ins: k kept, 1 added
    for p in range(0, len(A), step):
        out += A[p:p + k]
        if how != "del": out.append(rb[j]); j += 1
        if len(out) >= n - h: break
    return A + fit(out, n - h)

# ---- reversed blocks and orders ------------------------------------------------------------------------------------
def revblk(name, n, src, off, blk):
    """B = A with each blk-byte block reversed in place"""
    h = n // 2; A = take(src, h, off)
    B = b"".join(A[p:p + blk][::-1] for p in range(0, len(A), blk))
    return A + fit(B, n - h)

def revorder(name, n, src, off, sep):
    """B = A's records (split at sep) in reverse order"""
    h = n // 2; A = take(src, h, off); L = A.split(sep); L.reverse()
    return A + fit(sep.join(L), n - h)

def blkorder_rev(name, n, src, off, blk):
    """B = A's blk-byte blocks in reverse order (each block unchanged)"""
    h = n // 2; A = take(src, h, off); bl = [A[p:p + blk] for p in range(0, len(A), blk)]; bl.reverse()
    return A + fit(b"".join(bl), n - h)

# ---- record-sorted against unsorted ---------------------------------------------------------------------------------
def sortrec(name, n, src, off, how):
    r = R(name); h = n // 2; A = take(src, h, off)
    if how == "csv_col":
        L = A.split(b"\n"); key = r.randrange(0, 4)
        L.sort(key=lambda x: (x.split(b",")[key] if x.count(b",") >= key else b"")); B = b"\n".join(L)
    elif how == "fastq_seq":
        L = A.split(b"\n"); recs = [b"\n".join(L[i:i + 4]) for i in range(0, len(L) - 3, 4)]
        recs.sort(key=lambda x: x.split(b"\n")[1]); B = b"\n".join(recs)
    elif how == "lines_rev":
        L = A.split(b"\n"); L.sort(reverse=True); B = b"\n".join(L)
    elif how == "words":
        W = A.split(); W.sort(); B = b" ".join(W)
    elif how == "shuffle_lines":
        L = A.split(b"\n"); r.shuffle(L); B = b"\n".join(L)
    elif how == "json_keys":
        L = A.split(b"\n"); L.sort(key=lambda x: x.strip()); B = b"\n".join(L)
    return A + fit(B, n - h)

# ---- continuations, shared fractions, unrelated halves ---------------------------------------------------------------
def cont(name, n, src, off):
    """one source continued across the halves (no copy: the second half is the next bytes)"""
    return take(src, n, off)

def lowshare(name, n, f, lo, hi, srcA, srcB):
    """B = srcB with chunks of lo..hi bytes copied from random places of A inserted, total f of B"""
    r = R(name); h = n // 2; A = take(srcA, h, r.randrange(0, 1 << 22)); base = take(srcB, n - h, r.randrange(0, 1 << 22))
    out = bytearray(); p = 0; tot = 0
    while len(out) < n - h:
        if r.random() < f * 2 and tot < f * (n - h):
            L = r.randrange(lo, hi); o = r.randrange(0, h - L); out += A[o:o + L]; tot += L
        g = r.randrange(lo, hi); out += base[p:p + g]; p += g
    return A + bytes(out[:n - h])

def unrel(name, n, a, b, oa=0, ob=0):
    h = n // 2
    def src(s, k, off):
        if s == "rand": return R(name).randbytes(k)
        return take(s, k, off)
    return src(a, h, oa) + src(b, n - h, ob)

INPUTS = [
    # byte swaps: 16, 32, 64 bits, new sources
    ("bs16_bf16_40M", 40 * M, lambda n, s: bswap(s, n, 2, ["llm_bf16_10mb.safetensors", PTBF], 333)),
    ("bs16_ggufh_46M", 46 * M, lambda n, s: bswap(s, n, 2, [GGUF16], 4096)),
    ("bs16_img_34M", 34 * M, lambda n, s: bswap(s, n, 2, IMG, 77)),
    ("bs32_ghcnf_44M", 44 * M, lambda n, s: bswap(s, n, 4, [GHCNF], 4096)),
    ("bs32_onnx32_50M", 50 * M, lambda n, s: bswap(s, n, 4, [ONNX32, ST32], 8192)),
    ("bs32_ordf_38M", 38 * M, lambda n, s: bswap(s, n, 4, [ORDF], 0)),
    ("bs64_npy_48M", 48 * M, lambda n, s: bswap(s, n, 8, ["owid_energy_f64.npy"], 128)),
    ("bs64_owidf_56M", 56 * M, lambda n, s: bswap(s, n, 8, [OWIDF, CO2F], 0)),
    ("bs64_text_36M", 36 * M, lambda n, s: bswap(s, n, 8, TXT, 5)),
    ("bs32_part_60M", 60 * M, lambda n, s: bswap(s, n, 4, [GHCNO, SENS], 0, 0.5)),
    # planar against interleaved
    ("pl_rgb3_48M", 48 * M, lambda n, s: plan(s, n, IMG, 0, 3, 3 * 65536)),
    ("pl_f64_8_44M", 44 * M, lambda n, s: plan(s, n, ["owid_energy_f64.npy"], 128, 8, 1 << 20)),
    ("pl_wav2_36M", 36 * M, lambda n, s: plan(s, n, WAV, 44, 2, 4096)),
    ("pl_bf16_2_52M", 52 * M, lambda n, s: plan(s, n, ["llm_bf16_10mb.safetensors"], 0, 2, 65536)),
    ("pl_rev_i32_40M", 40 * M, lambda n, s: plan(s, n, [GHCNF], 0, 4, 1 << 18, rev=True)),
    ("pl_csvcol_42M", 42 * M, lambda n, s: csv_cols(s, n, ["energy_test.csv", "wide_test.csv"], 0, 256)),
    # delta- and XOR-coded copies
    ("dl8_text_40M", 40 * M, lambda n, s: delta(s, n, TXT, 9, 1)),
    ("dl16_wav_34M", 34 * M, lambda n, s: delta(s, n, WAV, 44, 2)),
    ("dl32_ordf_46M", 46 * M, lambda n, s: delta(s, n, [ORDF], 0, 4)),
    ("dl64_npy_52M", 52 * M, lambda n, s: delta(s, n, ["owid_energy_f64.npy"], 128, 8)),
    ("xk4_text_44M", 44 * M, lambda n, s: xorkey(s, n, ["webster"], 1 << 20, 4)),
    ("xk64_bin_48M", 48 * M, lambda n, s: xorkey(s, n, ["ooffice", "x-ray", USERS], 0, 64)),
    ("xp_db_36M", 36 * M, lambda n, s: xorprev(s, n, [USERS, ORD12], 0)),
    ("xk1_img_40M", 40 * M, lambda n, s: xorkey(s, n, IMG, 0, 1)),
    # case-folded and re-encoded text
    ("cf_upper_42M", 42 * M, lambda n, s: recode(s, n, ["dickens", "webster"], 3, "upper")),
    ("cf_lower_xml_36M", 36 * M, lambda n, s: recode(s, n, ["xml", "api.json"], 0, "lower")),
    ("cf_swap_log_50M", 50 * M, lambda n, s: recode(s, n, ["loghub_all.log"], 0, "swapcase")),
    ("re_u16le_48M", 48 * M, lambda n, s: recode(s, n, ["dickens", "xml"], 11, "utf16le")),
    ("re_u16be_json_40M", 40 * M, lambda n, s: recode(s, n, ["api.json", "energy_test.csv"], 0, "utf16be")),
    ("re_b64_bin_56M", 56 * M, lambda n, s: recode(s, n, [USERS, "ooffice"], 0, "b64")),
    ("re_crlf_log_38M", 38 * M, lambda n, s: recode(s, n, ["loghub_all.log", "wide_test.csv"], 0, "crlf")),
    ("re_title_44M", 44 * M, lambda n, s: recode(s, n, ["dickens"], 0, "titlewords")),
    # edits every k bytes
    ("ev6_sub_text_40M", 40 * M, lambda n, s: every(s, n, TXT, 21, 6, "sub")),
    ("ev12_ins_text_44M", 44 * M, lambda n, s: every(s, n, ["webster"], 7, 12, "ins")),
    ("ev64_del_bin_48M", 48 * M, lambda n, s: every(s, n, ["ooffice", "x-ray", ORD12], 0, 64, "del")),
    ("ev100_sub_db_36M", 36 * M, lambda n, s: every(s, n, [USERS, SENS], 0, 100, "sub")),
    ("ev250_ins_img_52M", 52 * M, lambda n, s: every(s, n, IMG, 0, 250, "ins")),
    ("ev2000_sub_wt_60M", 60 * M, lambda n, s: every(s, n, [ONNX32, GGUF16], 0, 2000, "sub")),
    ("ev40_del_fq_42M", 42 * M, lambda n, s: every(s, n, ["SRR835775.fastq"], 0, 40, "del")),
    # reversed blocks and orders
    ("rb512_text_40M", 40 * M, lambda n, s: revblk(s, n, TXT, 0, 512)),
    ("rb64k_bin_46M", 46 * M, lambda n, s: revblk(s, n, ["ooffice", USERS], 0, 65536)),
    ("ro_lines_log_36M", 36 * M, lambda n, s: revorder(s, n, ["loghub_all.log", "dickens"], 0, b"\n")),
    ("ro_blk4k_db_50M", 50 * M, lambda n, s: blkorder_rev(s, n, [USERS, ORD12, SENS], 0, 4096)),
    # record-sorted against unsorted
    ("srt_csv_44M", 44 * M, lambda n, s: sortrec(s, n, ["energy_test.csv", "wide_test.csv"], 0, "csv_col")),
    ("srt_fastq_38M", 38 * M, lambda n, s: sortrec(s, n, ["SRR835775.fastq"], 0, "fastq_seq")),
    ("srt_linesrev_48M", 48 * M, lambda n, s: sortrec(s, n, ["xml", "loghub_all.log"], 0, "lines_rev")),
    ("srt_words_34M", 34 * M, lambda n, s: sortrec(s, n, ["dickens"], 0, "words")),
    ("shuf_lines_40M", 40 * M, lambda n, s: sortrec(s, n, ["webster"], 1 << 21, "shuffle_lines")),
    ("srt_json_52M", 52 * M, lambda n, s: sortrec(s, n, ["api.json"], 0, "json_keys")),
    # one source continued
    ("cn_webster_dickens_36M", 36 * M, lambda n, s: cont(s, n, ["dickens", "webster"], 0)),
    ("cn_users_db_48M", 48 * M, lambda n, s: cont(s, n, [USERS, ORD12, SENS], 0)),
    ("cn_akiyo_44M", 44 * M, lambda n, s: cont(s, n, ["akiyo_cif.y4m"], 0)),
    ("cn_onnx_wt_56M", 56 * M, lambda n, s: cont(s, n, [ONNX32, ST32, GGUF16], 0)),
    # low shared fractions (pieces of A in unrelated B)
    ("ls1_text_48M", 48 * M, lambda n, s: lowshare(s, n, 0.01, 256, 4096, TXT, ["webster"])),
    ("ls3_bin_44M", 44 * M, lambda n, s: lowshare(s, n, 0.03, 512, 8192, ["ooffice", "x-ray"], [USERS])),
    ("ls6_fq_40M", 40 * M, lambda n, s: lowshare(s, n, 0.06, 128, 2048, ["SRR835775.fastq"], ["dickens"])),
    ("ls12_wt_60M", 60 * M, lambda n, s: lowshare(s, n, 0.12, 1024, 16384, [ONNX32], [GGUF16])),
    # plain unrelated halves
    ("un_text_wt_40M", 40 * M, lambda n, s: unrel(s, n, ["dickens"], [ST32])),
    ("un_csv_wav_36M", 36 * M, lambda n, s: unrel(s, n, ["energy_test.csv"], WAV)),
    ("un_fq_img_48M", 48 * M, lambda n, s: unrel(s, n, ["SRR835775.fastq"], IMG)),
    ("un_db_xml_52M", 52 * M, lambda n, s: unrel(s, n, [USERS], ["xml"])),
    ("un_feather_log_44M", 44 * M, lambda n, s: unrel(s, n, [ORDF], ["loghub_all.log"])),
    ("un_rand_db_34M", 34 * M, lambda n, s: unrel(s, n, "rand", [ORD12])),
    ("un_edge_32M+1", 32 * M + 1, lambda n, s: unrel(s, n, ["x-ray"], ["api.json"])),
    ("un_edge_64M", 64 * M, lambda n, s: unrel(s, n, ["webster"], [ONNX32, GHCNF])),
]

if __name__ == "__main__":
    if sys.argv[1] == "list":
        for name, n, _ in INPUTS: print(name, n)
        sys.exit(0)
    name, out = sys.argv[1], sys.argv[2]
    n, fn = next((n, fn) for nm, n, fn in INPUTS if nm == name)
    data = fn(n, name)
    assert len(data) == n, (name, len(data), n)
    open(out, "wb").write(data)
    if len(sys.argv) > 3: print(name, n, hashlib.sha256(data).hexdigest(), flush=True)

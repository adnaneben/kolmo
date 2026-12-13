# usage: python3 -I t1proto.py PDF OUTPREFIX
# Prototype of a Type 1 font transform: eexec decryption (r = 55665) of the Length2 section and charstring
# decryption (r = 4330) of each "<n> RD <n bytes>" body. Writes OUT.raw (font streams as stored), OUT.eexec, OUT.cs.
# Both steps are invertible given the plaintext (the cipher is a function of the previous cipher bytes).
import re, sys, zlib
def crypt(b, r):
    out = bytearray(len(b))
    for i, c in enumerate(b):
        out[i] = c ^ (r >> 8); r = ((c + r) * 52845 + 22719) & 0xFFFF
    return bytes(out)
CS_RE = re.compile(rb"(?:/[^\s/\[\]{}()<>]+|dup \d+) (\d+) (RD|-\|) ")
raw = open(sys.argv[1], "rb").read()
o_raw = bytearray(); o_e = bytearray(); o_c = bytearray(); nf = 0
for m in re.finditer(rb"(?<!end)stream\r?\n", raw):
    ds = raw.rfind(b"obj", max(0, m.start() - 4096), m.start()); d = raw[ds: m.start()]
    l1 = re.search(rb"/Length1\s+(\d+)", d); l2 = re.search(rb"/Length2\s+(\d+)", d)
    if b"/FlateDecode" not in d or not l1 or not l2: continue
    end = raw.find(b"endstream", m.end())
    try: dec = zlib.decompressobj().decompress(raw[m.end():end])
    except Exception: continue
    L1, L2 = int(l1.group(1)), int(l2.group(1))
    if not dec.startswith(b"%!") or L1 + L2 > len(dec): continue
    nf += 1
    body = dec[L1:L1 + L2]; priv = crypt(body, 55665)
    cs = bytearray(priv); pos = 0
    while True:
        mm = CS_RE.search(priv, pos)
        if not mm: break
        n = int(mm.group(1)); st = mm.end(); en = st + n
        if en > len(priv): break
        cs[st:en] = crypt(priv[st:en], 4330); pos = en
    o_raw += dec; o_e += dec[:L1] + priv + dec[L1 + L2:]; o_c += dec[:L1] + bytes(cs) + dec[L1 + L2:]
for suf, b in (("raw", o_raw), ("eexec", o_e), ("cs", o_c)): open(sys.argv[2] + "." + suf, "wb").write(b)
print("type1 fonts", nf, "bytes", len(o_raw))

import os, re, zlib, json, glob
SRC = "/Users/adnanbenali/Documents"
OUT = "/private/tmp/claude-501/s/940141710752/scratchpad/inf2"
pdfs = sorted(glob.glob(os.path.join(SRC, "*.pdf")))
BIN_RE = re.compile(rb"/Image|/DCTDecode|/JPXDecode|/JBIG2Decode|/CCITT")

def classify(d):
    if re.search(rb"/Type\s*/ObjStm", d): return "objstm"
    if re.search(rb"/Type\s*/XRef", d): return "xref"
    if re.search(rb"/Length[123]\s", d) or re.search(rb"/Subtype\s*/(Type1C|CIDFontType0C|OpenType)", d): return "fonts"
    return "content"

def eexec_decrypt(b):
    # Type1 eexec: r=55665, c1=52845, c2=22719; first 4 bytes are random, keep them
    r = 55665; out = bytearray(len(b))
    for i, c in enumerate(b):
        out[i] = c ^ (r >> 8)
        r = ((c + r) * 52845 + 22719) & 0xFFFF
    return bytes(out)

def cs_decrypt(b):
    r = 4330; out = bytearray(len(b))
    for i, c in enumerate(b):
        out[i] = c ^ (r >> 8)
        r = ((c + r) * 52845 + 22719) & 0xFFFF
    return bytes(out)

CS_RE = re.compile(rb"(?:/[^\s/\[\]{}()<>]+|dup \d+) (\d+) (RD|-\|) ")

def t1_decode(dec, L1):
    # returns (eexec-decrypted, eexec+charstring-decrypted); size-preserving unless ASCII-hex eexec
    if L1 is None or L1 <= 0 or L1 > len(dec) or b"eexec" not in dec[:L1 + 64]:
        return dec, dec
    s = L1
    while s < len(dec) and dec[s] in b"\r\n \t": s += 1
    e = dec.rfind(b"cleartomark")
    e = len(dec) if e < 0 else e
    while e > s and dec[e - 1] in b"0\r\n \t": e -= 1
    body = dec[s:e]
    if all(c in b"0123456789abcdefABCDEF \r\n\t" for c in body[:8]):
        body = bytes.fromhex(re.sub(rb"[^0-9a-fA-F]", b"", body).decode())
        pre = dec[:s]; post = dec[e:]
    else:
        pre = dec[:s]; post = dec[e:]
    priv = eexec_decrypt(body)
    # charstring decrypt: scan for "<len> RD " tokens and decrypt the following len bytes
    cs = bytearray(priv); pos = 0
    while True:
        m = CS_RE.search(priv, pos)
        if not m: break
        n = int(m.group(1)); st = m.end(); en = st + n
        if en > len(priv): break
        cs[st:en] = cs_decrypt(priv[st:en])
        pos = en
    return pre + bytes(priv) + post, pre + bytes(cs) + post

def strip_text(b):
    # split a decoded content stream into (text-string bytes, operator bytes)
    text = bytearray(); ops = bytearray()
    i = 0; n = len(b)
    while i < n:
        c = b[i]
        if c == 0x28:  # '('
            depth = 1; j = i + 1; buf = bytearray()
            while j < n and depth:
                ch = b[j]
                if ch == 0x5C and j + 1 < n:  # backslash escape
                    buf.append(ch); buf.append(b[j+1]); j += 2; continue
                if ch == 0x28: depth += 1
                elif ch == 0x29: depth -= 1
                if depth: buf.append(ch)
                j += 1
            text += buf; text += b"\n"; ops += b"()"; i = j
        elif c == 0x3C and i + 1 < n and b[i+1] != 0x3C:  # '<' hex string
            j = b.find(b">", i)
            if j < 0: j = n - 1
            text += b[i+1:j]; text += b"\n"; ops += b"<>"; i = j + 1
        else:
            ops.append(c); i += 1
    return bytes(text), bytes(ops)

summary = []
for i, p in enumerate(pdfs):
    raw = open(p, "rb").read()
    segs = []          # file-order list of (kind, bytes): kind in text/content/fonts/objstm/xref
    stats = {"file": os.path.basename(p), "pdf_bytes": len(raw), "flate": 0, "inflated": 0, "fail": 0, "image_skipped": 0}
    last = 0
    cats = {k: bytearray() for k in ("dicts", "content", "fonts", "objstm", "xref")}
    fonts_dec = bytearray()
    fonts_t1 = bytearray()
    for m in re.finditer(rb"(?<!end)stream\r?\n", raw):
        start = m.end()
        dstart = raw.rfind(b"obj", max(0, m.start() - 4096), m.start())
        d = raw[dstart if dstart >= 0 else max(0, m.start() - 4096): m.start()]
        end = raw.find(b"endstream", start)
        if end < 0 or start < last: continue
        payload = raw[start:end]
        if payload.endswith(b"\r\n"): payload = payload[:-2]
        elif payload.endswith(b"\n") or payload.endswith(b"\r"): payload = payload[:-1]
        if b"/FlateDecode" not in d or BIN_RE.search(d):
            if BIN_RE.search(d) or b"/FlateDecode" in d: stats["image_skipped"] += 1
            # non-flate, binary payloads: removed from the study set
            segs.append(("text", raw[last:m.start()])); last = end
            continue
        stats["flate"] += 1
        try:
            dec = zlib.decompressobj().decompress(payload)
        except Exception:
            stats["fail"] += 1
            segs.append(("text", raw[last:m.start()])); last = end
            continue
        stats["inflated"] += 1
        k = classify(d)
        segs.append(("text", raw[last:m.start()]))
        segs.append((k, dec))
        cats[k] += dec
        if k == "fonts":
            l1m = re.search(rb"/Length1\s+(\d+)", d)
            L1 = int(l1m.group(1)) if l1m else None
            e1, e2 = t1_decode(dec, L1)
            fonts_dec += e1
            fonts_t1 += e2
        last = end
    segs.append(("text", raw[last:]))
    # 'text' segments are PDF dictionary text (xref table included)
    dicts = b"".join(v for kk, v in segs if kk == "text")
    whole = b"".join(v for kk, v in segs if kk != "text" or True)
    # whole inflated PDF in file order (excluding skipped binary payloads, which are already absent)
    ct = b"".join(v for kk, v in segs if kk == "content")
    text_part, ops_part = strip_text(ct)
    d_out = os.path.join(OUT, "%03d" % i)
    os.makedirs(d_out, exist_ok=True)
    files = {
        "whole": whole,
        "dicts": dicts,
        "content": ct,
        "content_text": text_part,
        "content_ops": ops_part,
        "fonts": bytes(cats["fonts"]),
        "fonts_eexec": bytes(fonts_dec),
        "fonts_t1": bytes(fonts_t1),
        "objstm": bytes(cats["objstm"]),
        "xref": bytes(cats["xref"]),
    }
    for k, v in files.items():
        stats[k] = len(v)
        with open(os.path.join(d_out, k + ".bin"), "wb") as f: f.write(v)
    stats["dir"] = d_out
    summary.append(stats)
json.dump(summary, open(os.path.join(OUT, "summary.json"), "w"), indent=1)
keys = ["pdf_bytes", "whole", "dicts", "content", "content_text", "content_ops", "fonts", "fonts_eexec", "fonts_t1", "objstm", "xref"]
print({k: sum(s[k] for s in summary) for k in keys})
print("files", len(summary), "flate", sum(s["flate"] for s in summary), "fail", sum(s["fail"] for s in summary), "image_skipped", sum(s["image_skipped"] for s in summary))

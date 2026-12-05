import os, re, zlib, json, struct
# For each PDF in inf2 (same per-file font concatenation), split TrueType streams by sfnt table tag.
# Writes per-PDF: fonts_glyf.bin (glyf tables), fonts_loca.bin, fonts_rest.bin (all other tables incl. header/dir),
# and fonts_cff.bin (CFF/other, unsplit). Bytes are the same as inf2/<n>/fonts.bin, only reordered.
BASE = "/private/tmp/claude-501/s/940141710752/scratchpad/inf2"
SRC = "/Users/adnanbenali/Documents"
import glob
pdfs = sorted(glob.glob(os.path.join(SRC, "*.pdf")))
summary = json.load(open(os.path.join(BASE, "summary.json")))
sizes = {}
for i, p in enumerate(pdfs):
    raw = open(p, "rb").read()
    glyf = bytearray(); loca = bytearray(); rest = bytearray(); cff = bytearray()
    for m in re.finditer(rb"(?<!end)stream\r?\n", raw):
        start = m.end()
        dstart = raw.rfind(b"obj", max(0, m.start() - 4096), m.start())
        d = raw[dstart if dstart >= 0 else max(0, m.start() - 4096): m.start()]
        if b"FlateDecode" not in d: continue
        if not (re.search(rb"/Length[123]\s", d) or re.search(rb"/Subtype\s*/(Type1C|CIDFontType0C|OpenType)", d)): continue
        if re.search(rb"/Image|/DCTDecode|/JPXDecode|/JBIG2Decode|/CCITT", d): continue
        end = raw.find(b"endstream", start)
        payload = raw[start:end]
        if payload.endswith(b"\r\n"): payload = payload[:-2]
        elif payload.endswith(b"\n") or payload.endswith(b"\r"): payload = payload[:-1]
        try: dec = zlib.decompressobj().decompress(payload)
        except Exception: continue
        if dec[:4] in (b"\x00\x01\x00\x00", b"true", b"OTTO"):
            n = struct.unpack(">H", dec[4:6])[0]
            tables = []
            for t in range(n):
                tag, cs, off, ln = struct.unpack(">4sIII", dec[12 + 16 * t: 28 + 16 * t])
                tables.append((tag, off, ln))
            # header + directory goes to rest
            hdr_end = 12 + 16 * n
            rest += dec[:hdr_end]
            hdr_end_ = hdr_end
            spans = []
            for tag, off, ln in tables:
                body = dec[off:off + ln]
                if tag == b"glyf": glyf += body
                elif tag == b"loca": loca += body
                else: rest += body
                spans.append((off, ln))
            cov = sorted(spans); pos = hdr_end
            for off, ln in cov:
                if off > pos: rest += dec[pos:off]
                pos = max(pos, off + ln)
            if pos < len(dec): rest += dec[pos:]
        else:
            cff += dec
    d_out = os.path.join(BASE, "%03d" % i)
    for name, buf in (("fonts_glyf", glyf), ("fonts_loca", loca), ("fonts_rest", rest), ("fonts_cff", cff)):
        with open(os.path.join(d_out, name + ".bin"), "wb") as f: f.write(bytes(buf))
        sizes.setdefault(name, 0); sizes[name] += len(buf)
print(sizes)

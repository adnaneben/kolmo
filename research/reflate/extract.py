#!/usr/bin/env python3
"""Collects deflate streams for krfeval (research/reflate/README.md). Standard library only; run with python3 -I.

  extract.py OUT FILE...        -> OUT.pack (the streams, back to back), OUT.idx (offset length format tag), OUT.files

Per input file, by extension: .pdf (every zlib stream that follows a "stream" keyword and inflates to its end), .gz
(the deflate body of each member), .png (the IDAT chunks joined), anything zip-shaped (each deflated member).
Tag = fileid:number:kind:exact, kind = the PDF stream's role (image, font, objstm, xref, content) or the container,
exact = 1 when a zlib setting reproduces the stream byte for byte (levels 1-9 x memLevel 8, 9, the header's window),
0 when none does, - when not tested (raw deflate, or content over 8 MiB). OUT.files: fileid, family, name, producer.
"""
import re, struct, sys, zipfile, zlib

MAXEXACT = 8 << 20

def zlib_exact(z, raw):
    if len(raw) > MAXEXACT: return '-'
    wb = (z[0] >> 4) + 8
    if wb < 9: return '0'
    hint = {0: [1], 1: [2, 3, 4, 5], 2: [6], 3: [7, 8, 9]}[z[1] >> 6]
    for lv in hint + [l for l in range(1, 10) if l not in hint]:
        for ml in (8, 9):
            c = zlib.compressobj(lv, zlib.DEFLATED, wb, ml)
            if c.compress(raw) + c.flush() == z: return '1'
    return '0'

def family(prod):
    p = prod.lower()
    for key, fam in (('distiller', 'adobe'), ('adobe', 'adobe'), ('acrobat', 'adobe'), ('ghostscript', 'ghostscript'),
                     ('quartz', 'quartz'), ('mac os x', 'quartz'), ('macos', 'quartz'), ('microsoft', 'microsoft'),
                     ('skia', 'skia'), ('pdftex', 'tex'), ('xetex', 'tex'), ('luatex', 'tex'), ('dvipdfm', 'tex'),
                     ('itext', 'itext'), ('libreoffice', 'libreoffice'), ('openoffice', 'libreoffice'), ('cairo', 'cairo'),
                     ('prince', 'prince'), ('wkhtml', 'qt'), ('qt ', 'qt'), ('pdfium', 'pdfium'), ('fpdf', 'fpdf'),
                     ('reportlab', 'reportlab'), ('pdf-xchange', 'pdfxchange'), ('foxit', 'foxit'), ('nitro', 'nitro')):
        if key in p: return fam
    return 'other' if p else 'unknown'

def pdf_streams(d):
    out = []; texts = [d]
    for m in re.finditer(rb'stream\r?\n', d):
        s = m.end()
        if s + 8 > len(d) or (d[s] & 15) != 8 or (d[s] >> 4) > 7 or ((d[s] << 8) | d[s + 1]) % 31 or d[s + 1] & 32: continue
        e = s; raw = None
        while True:
            e = d.find(b'endstream', e + 1)
            if e < 0: e = len(d)
            o = zlib.decompressobj()
            try: r = o.decompress(d[s:e])
            except zlib.error: break
            if o.eof: raw = r; n = e - s - len(o.unused_data); break
            if e >= len(d): break
        if raw is None: continue
        head = d[max(0, s - 1500):s]; k = head.rfind(b' obj'); head = head[k:] if k >= 0 else head
        kind = ('image' if re.search(rb'/Subtype\s*/Image', head) else 'font' if re.search(rb'/Length1|/FontFile|/Subtype\s*/(Type1C|CIDFontType0C|OpenType)', head)
                else 'objstm' if re.search(rb'/Type\s*/ObjStm', head) else 'xref' if re.search(rb'/Type\s*/XRef', head) else 'content')
        if kind == 'objstm' or (len(raw) < (1 << 20) and b'Producer' in raw): texts.append(raw)
        out.append((d[s:s + n], 'z', kind, raw))
    prod = ''
    for t in texts:
        m = re.search(rb'/Producer\s*\(((?:[^()\\]|\\.)*)\)', t) or re.search(rb'<pdf:Producer>([^<]*)<', t) or re.search(rb'/Producer\s*<([0-9A-Fa-f]+)>', t)
        if m:
            b = m.group(1)
            if m.re.pattern.endswith(b'>') and b'pdf:' not in m.re.pattern: b = bytes.fromhex(b.decode() + ('0' if len(b) % 2 else ''))
            prod = b.replace(b'\x00', b'').replace(b'\xfe\xff', b'').decode('latin-1'); break
    return out, prod

def gz_streams(d):
    out = []; p = 0
    while p + 18 <= len(d) and d[p:p + 3] == b'\x1f\x8b\x08':
        f = d[p + 3]; q = p + 10
        if f & 4: q += 2 + struct.unpack_from('<H', d, q)[0]
        if f & 8: q = d.index(b'\0', q) + 1
        if f & 16: q = d.index(b'\0', q) + 1
        if f & 2: q += 2
        o = zlib.decompressobj(-15)
        try: raw = o.decompress(d[q:])
        except zlib.error: break
        if not o.eof: break
        n = len(d) - q - len(o.unused_data)
        out.append((d[q:q + n], 'r', 'gz', raw)); p = q + n + 8
    return out

def png_streams(d):
    if d[:8] != b'\x89PNG\r\n\x1a\n': return []
    p = 8; idat = b''
    while p + 8 <= len(d):
        n, t = struct.unpack_from('>I4s', d, p)
        if t == b'IDAT': idat += d[p + 8:p + 8 + n]
        p += 12 + n
    try: raw = zlib.decompress(idat)
    except zlib.error: return []
    return [(idat, 'z', 'png', raw)]

def zip_streams(path, d):
    out = []
    try: zf = zipfile.ZipFile(path)
    except Exception: return out
    for zi in zf.infolist():
        if zi.compress_type != 8 or zi.compress_size == 0: continue
        h = zi.header_offset
        if d[h:h + 4] != b'PK\x03\x04': continue
        nl, el = struct.unpack_from('<HH', d, h + 26); s = h + 30 + nl + el
        z = d[s:s + zi.compress_size]
        try: raw = zlib.decompress(z, -15)
        except zlib.error: continue
        out.append((z, 'r', 'zip', raw))
    return out

def main():
    out = sys.argv[1]; off = 0
    with open(out + '.pack', 'wb') as pack, open(out + '.idx', 'w') as idx, open(out + '.files', 'w') as files:
        for fid, path in enumerate(sys.argv[2:]):
            d = open(path, 'rb').read(); low = path.lower(); prod = ''
            if low.endswith(('.pdf', '.ai')): st, prod = pdf_streams(d); fam = family(prod)
            elif low.endswith(('.gz', '.tgz')): st = gz_streams(d); fam = 'gz'
            elif low.endswith('.png'): st = png_streams(d); fam = 'png'
            else: st = zip_streams(path, d); fam = 'office' if low.endswith(('x', '.thmx')) else 'zip'
            files.write(f"{fid}\t{fam}\t{path.rsplit('/', 1)[-1]}\t{prod}\n")
            for k, (z, fmt, kind, raw) in enumerate(st):
                ex = zlib_exact(z, raw) if fmt == 'z' else '-'
                pack.write(z); idx.write(f"{off} {len(z)} {fmt} {fid}:{k}:{kind}:{ex}\n"); off += len(z)

main()

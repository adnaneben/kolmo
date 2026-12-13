#!/usr/bin/env python3
"""Generates deflate streams from the encoders that happen to be installed, for krfeval (research/reflate/README.md).

  gen.py OUT WORKDIR INPUT...   -> OUT.pack, OUT.idx, OUT.files (family id -> encoder family)

Always: zlib (the Python module) at levels 0-9, memLevel 8 and 9, the four strategies, small windows, flushes.
When importable: imagecodecs (libdeflate 1-12, zopfli, zlib-ng 1-9). When on PATH: 7zz (gzip and zip, -mx 1/5/9),
node (its bundled zlib, the Chromium fork). When WORKDIR holds the helper binary `applez` (Apple libcompression,
COMPRESSION_ZLIB); it reads a file and writes raw deflate to stdout. Nothing is installed.
Every stream is checked to inflate to its input. Tag = family id:number:input name:-.
"""
import os, shutil, subprocess, sys, zlib

def gz_body(d):
    f = d[3]; q = 10
    if f & 4: q += 2 + int.from_bytes(d[q:q + 2], 'little')
    if f & 8: q = d.index(b'\0', q) + 1
    if f & 16: q = d.index(b'\0', q) + 1
    if f & 2: q += 2
    return d[q:-8]

def zip_body(d):
    nl = int.from_bytes(d[26:28], 'little'); el = int.from_bytes(d[28:30], 'little')
    cs = int.from_bytes(d[18:22], 'little')
    if cs == 0: cs = int.from_bytes(d[d.rindex(b'PK\x01\x02') + 20:][:4], 'little')
    return d[30 + nl + el:30 + nl + el + cs]

def main():
    out, work, inputs = sys.argv[1], sys.argv[2], sys.argv[3:]
    fams = []; rows = []
    def add(fam, name, fmt, z, raw):
        ok = (zlib.decompress(z) if fmt == 'z' else zlib.decompress(z, -15)) == raw
        if not ok: raise SystemExit(f"{fam} {name}: does not inflate to its input")
        if fam not in fams: fams.append(fam)
        rows.append((fams.index(fam), name, fmt, z))
    def comp(d, *a):
        c = zlib.compressobj(*a); return c.compress(d) + c.flush()
    try: import imagecodecs as ic
    except ImportError: ic = None
    for path in inputs:
        d = open(path, 'rb').read(); nm = os.path.basename(path)
        for lv in range(0, 10):
            for ml in (8, 9): add(f'zlib-L{lv}', f'{nm}-m{ml}', 'z', comp(d, lv, zlib.DEFLATED, 15, ml), d)
        for ml in (1, 5, 7): add('zlib-memlevel', f'{nm}-L6-m{ml}', 'z', comp(d, 6, zlib.DEFLATED, 15, ml), d)
        for st, sn in ((zlib.Z_FILTERED, 'filtered'), (zlib.Z_HUFFMAN_ONLY, 'huffman'), (zlib.Z_RLE, 'rle'), (zlib.Z_FIXED, 'fixed')):
            add('zlib-strategy', f'{nm}-{sn}', 'z', comp(d, 6, zlib.DEFLATED, 15, 8, st), d)
        for wb in (9, 12): add('zlib-window', f'{nm}-w{wb}', 'z', comp(d, 9, zlib.DEFLATED, wb, 8), d)
        for fl, fn in ((zlib.Z_SYNC_FLUSH, 'sync'), (zlib.Z_FULL_FLUSH, 'full')):
            c = zlib.compressobj(6, zlib.DEFLATED, -15); b = b''
            for i in range(0, len(d), 50000): b += c.compress(d[i:i + 50000]) + c.flush(fl)
            add('zlib-flush', f'{nm}-{fn}', 'r', b + c.flush(), d)
        if ic:
            for lv in range(1, 13): add(f'libdeflate-L{lv}', nm, 'r', ic.deflate_encode(d, level=lv, raw=True), d)
            add('zopfli', nm, 'z', ic.zopfli_encode(d), d)
            for lv in range(1, 10): add(f'zlibng-L{lv}', nm, 'z', ic.zlibng_encode(d, level=lv), d)
        if shutil.which('7zz'):
            for mx in (1, 5, 9):
                for t, body in (('gzip', gz_body), ('zip', zip_body)):
                    a = os.path.join(work, f'a.{t}')
                    if os.path.exists(a): os.remove(a)
                    subprocess.run(['7zz', 'a', f'-t{t}', f'-mx={mx}', '-bso0', '-bsp0', a, path], check=True)
                    add(f'7zip-mx{mx}', f'{nm}-{t}', 'r', body(open(a, 'rb').read()), d)
        if shutil.which('node'):
            for lv in (1, 3, 6, 9):
                js = f"const z=require('zlib'),fs=require('fs');process.stdout.write(z.deflateSync(fs.readFileSync(process.argv[1]),{{level:{lv}}}))"
                add(f'node-zlib-L{lv}', nm, 'z', subprocess.run(['node', '-e', js, path], check=True, capture_output=True).stdout, d)
        for exe, fam, args in (('applez', 'apple-libcompression', [[]]),):
            x = os.path.join(work, exe)
            if os.path.exists(x):
                for a in args: add(fam, nm, 'r', subprocess.run([x, path] + a, check=True, capture_output=True).stdout, d)
    off = 0
    with open(out + '.pack', 'wb') as pack, open(out + '.idx', 'w') as idx, open(out + '.files', 'w') as files:
        for i, f in enumerate(fams): files.write(f"{i}\t{f}\tgenerated\t\n")
        for k, (fi, name, fmt, z) in enumerate(rows):
            pack.write(z); idx.write(f"{off} {len(z)} {fmt} {fi}:{k}:{name}:-\n"); off += len(z)

main()

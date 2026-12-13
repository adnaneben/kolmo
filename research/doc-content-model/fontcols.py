# usage: python3 -I fontcols.py PDF... -- prototype of per-table font transforms, sizes with kolmo -9 and -U (one thread)
# loca: big-endian 16-bit (or 32-bit) differences; hmtx: the advance and bearing columns apart, each as differences.
# Tables are taken per embedded font and concatenated per PDF (table boundaries are known to a real transform).
import os, re, sys, zlib, struct, subprocess, tempfile
K = os.environ.get("KOLMO", "build/kolmo")
def size(b, lvl):
    if not b: return 0
    with tempfile.NamedTemporaryFile(delete=False) as f: f.write(b); name = f.name
    try: return len(subprocess.run(["nice", "-n", "15", K, lvl, "-T1", "-c", name], stdout=subprocess.PIPE, check=True).stdout)
    finally: os.remove(name)
def delta(vals, w):
    out = bytearray(); p = 0
    for v in vals: out += struct.pack(">H" if w == 2 else ">I", (v - p) & (0xFFFF if w == 2 else 0xFFFFFFFF)); p = v
    return bytes(out)
tot = {}
for pdf in sys.argv[1:]:
    raw = open(pdf, "rb").read(); t = {k: bytearray() for k in ("loca", "loca_d", "hmtx", "hmtx_c", "glyf", "other")}
    for m in re.finditer(rb"(?<!end)stream\r?\n", raw):
        ds = raw.rfind(b"obj", max(0, m.start() - 4096), m.start()); d = raw[ds: m.start()]
        if b"/FlateDecode" not in d or not re.search(rb"/Length1\s", d): continue
        end = raw.find(b"endstream", m.end())
        try: dec = zlib.decompressobj().decompress(raw[m.end():end])
        except Exception: continue
        if dec[:4] not in (b"\x00\x01\x00\x00", b"true"): continue
        nt = struct.unpack(">H", dec[4:6])[0]; tabs = {}
        for i in range(nt):
            tag, cs, off, ln = struct.unpack(">4sIII", dec[12 + 16 * i: 28 + 16 * i]); tabs[tag] = dec[off:off + ln]
        long_loca = len(tabs.get(b"head", b"")) >= 52 and struct.unpack(">h", tabs[b"head"][50:52])[0] == 1
        lo = tabs.get(b"loca", b""); w = 4 if long_loca else 2; lo = lo[: len(lo) // w * w]
        t["loca"] += lo; t["loca_d"] += delta([x[0] for x in struct.iter_unpack(">I" if w == 4 else ">H", lo)], w)
        hm = tabs.get(b"hmtx", b""); nh = struct.unpack(">H", tabs[b"hhea"][34:36])[0] if len(tabs.get(b"hhea", b"")) >= 36 else 0
        nh = min(nh, len(hm) // 4); t["hmtx"] += hm
        adv = [struct.unpack(">H", hm[4 * i: 4 * i + 2])[0] for i in range(nh)]; lsb = [struct.unpack(">H", hm[4 * i + 2: 4 * i + 4])[0] for i in range(nh)]
        t["hmtx_c"] += delta(adv, 2) + delta(lsb, 2) + hm[4 * nh:]
        t["glyf"] += tabs.get(b"glyf", b"")
    for k, v in t.items():
        for lvl in ("-9", "-U"): tot[(k, lvl)] = tot.get((k, lvl), 0) + size(bytes(v), lvl)
        tot[(k, "raw")] = tot.get((k, "raw"), 0) + len(v)
for k in ("loca", "loca_d", "hmtx", "hmtx_c", "glyf"): print("%-7s raw %9d  -9 %8d  -U %8d" % (k, tot[(k, "raw")], tot[(k, "-9")], tot[(k, "-U")]))

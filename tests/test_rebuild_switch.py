"""The rebuild switch `e` (KOLMO_T_REBUILD, src/kolmo.h; docs/ACCEPTANCE.md section 3c) on the command line: every
spelling, and for every level 1-9 and ultra, `-Ne` against `-N` on the test inputs.

usage: python3 tests/test_rebuild_switch.py [build/kolmo]

The inputs are the 0.0.1 originals at the top of tests/v12 (no embedded compressed data), the MP3 files of
tests/v12/codecs/kmp3, tests/v12/r0.0.2/in/bundle.tar, the Parquet and Arrow IPC files of tests/kcol, and files made here that hold compressed data: gzip, bzip2,
zlib streams inside a binary, a PDF with a Flate stream, a tar and a zip with compressed members, and an SQLite
database.

ROUTED (below) lists the (level, input) pairs where a rebuild route may change the bytes. Every other pair must give
the plain level's bytes. A routed pair must follow the rule of the `e` tier instead: never larger than the plain
level, a round trip, and the same bytes at 1 and 4 threads. A route PR adds its pairs to ROUTED (and, if a route takes
one of its synthetic inputs, to rebuild_route in tests/test_levels.c, the library side of this check).

Frames are the same with the bit set or clear until a route reads it, so the frame checks alone would pass a spelling
that never sets it. Section 0 therefore reads the parameters the CLI parsed (the `kolmo: parameters:` line of -vvv)
and checks bit 512 directly: set for every spelling of e, clear for the plain levels and other KOLMO_REBUILD values.
"""
import bz2
import gzip
import io
import os
import random
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
K = str(Path(sys.argv[1]).resolve()) if len(sys.argv) > 1 else str(ROOT / "build/kolmo")
V12 = ROOT / "tests/v12"
LEVELS = ["1", "2", "3", "4", "5", "6", "7", "8", "9", "U"]

# (level, input name) pairs a rebuild route may take; level is "1".."9" or "U". Route PRs add theirs here, e.g.
# ("9", "text.txt.bz2"), ("U", "flate.pdf"). Every pair not listed gives -N's bytes.
ROUTED = {
    ("U", "pages.sqlite"),   # the SQLite route (codec 53, #127): -Ue keeps the smaller of the route and -U
    ("U", "glyphs.ttf"),     # the font route (codec 54, #134): ultra, TrueType (src/core/compress.c)
    # stream rebuilds (codec 58: bzip2, LZW; levels 8, 9 and ultra; #128). The route's gates (CHANGELOG.md) decline
    # members.tar's bzip2 member, so that file stays byte-identical.
    ("8", "text.txt.bz2"), ("9", "text.txt.bz2"), ("U", "text.txt.bz2"),
    # the columnar route (codec 57, tests/test_kcol.py): ultra only; Snappy Parquet and uncompressed Arrow IPC
    ("U", "seed_snappy.parquet"), ("U", "seed_v2.parquet"), ("U", "seed_mixed.parquet"), ("U", "seed_arrow.feather"),
    ("U", "streams.pdf"),   # the PDF route (FORMAT.md 7.8; ultra, PDFs of 64 KiB or more). flate.pdf is below its floor.
}

ENV = {k: v for k, v in os.environ.items() if k not in ("KOLMO_MEMLIMIT", "KOLMO_REBUILD")}
fails = []


def check(cond, what):
    if not cond:
        fails.append(what)
        print("FAIL", what)
    return cond


def run(args, input=None, env=None, cwd=None):
    return subprocess.run([K, *args], input=input, capture_output=True, env=env or ENV, cwd=cwd)


def words(n, seed):
    rnd = random.Random(seed)
    w = ["rebuild", "kolmo", "level", "stream", "the", "of", "deflate", "block", "page", "member", "\n"]
    return " ".join(rnd.choice(w) for _ in range(n // 4)).encode()[:n]


def csv(rows, seed):
    rnd = random.Random(seed)
    return ("id,name,x,y\n" + "".join(f"{i},n{rnd.randint(0, 99)},{rnd.randint(0, 9999)},{rnd.random():.4f}\n"
                                      for i in range(rows))).encode()


def pdf_with_flate(content, more=()):
    """A small, well-formed PDF whose page content is one FlateDecode stream; `more` adds further Flate streams as
    objects of their own, (content, zlib level) each."""
    z = zlib.compress(content, 6)
    objs = [b"<< /Type /Catalog /Pages 2 0 R >>",
            b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 4 0 R >>",
            b"<< /Length %d /Filter /FlateDecode >>\nstream\n" % len(z) + z + b"\nendstream"]
    for c, lv in more:
        z = zlib.compress(c, lv)
        objs.append(b"<< /Length %d /Filter /FlateDecode >>\nstream\n" % len(z) + z + b"\nendstream")
    out, offs = bytearray(b"%PDF-1.4\n%\xe2\xe3\xcf\xd3\n"), []
    for i, o in enumerate(objs, 1):
        offs.append(len(out))
        out += b"%d 0 obj\n" % i + o + b"\nendobj\n"
    x = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1) + b"".join(b"%010d 00000 n \n" % o for o in offs)
    out += b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, x)
    return bytes(out)


def synth_ttf(g=400):
    """A TrueType font of g simple glyphs with smooth pseudo-random outlines (tests/test_font.c synth_ttf_big): the
    kind of input the font route takes at ultra, and where its frame is smaller."""
    import struct
    def s16(v): return struct.pack(">H", v & 0xFFFF)
    r, glyf, loca, hmtx = 12345, bytearray(), bytearray(), bytearray()
    def nxt():
        nonlocal r
        r = (r * 1103515245 + 12345) & 0xFFFFFFFF
        return r
    for _ in range(g):
        loca += struct.pack(">I", len(glyf))
        np_ = 8 + (nxt() >> 16) % 33
        x = y = 0; xs, ys = [], []
        for _k in range(np_):
            x += (nxt() >> 16) % 121 - 60; y += (nxt() >> 16) % 121 - 60
            xs.append(x); ys.append(y)
        x0, y0, x1, y1 = min(xs), min(ys), max(xs), max(ys)
        q = s16(1) + s16(x0) + s16(y0) + s16(x1) + s16(y1) + s16(np_ - 1) + s16(0) + b"\x01" * np_
        q += b"".join(s16(xs[k] - (xs[k - 1] if k else 0)) for k in range(np_))
        q += b"".join(s16(ys[k] - (ys[k - 1] if k else 0)) for k in range(np_))
        q += b"\0" * (-len(q) % 4)
        glyf += q; hmtx += s16(x1 - x0 + 100) + s16(x0)
    loca += struct.pack(">I", len(glyf))
    head = bytearray(54); head[0:4] = b"\0\x01\0\0"; head[51] = 1
    maxp = b"\0\0\x50\0" + s16(g); hhea = bytearray(36); hhea[0:2] = b"\0\x01"; hhea[34:36] = s16(g)
    post = bytearray(32); post[0:2] = b"\0\x03"
    tabs = [(b"glyf", bytes(glyf)), (b"head", bytes(head)), (b"hhea", bytes(hhea)), (b"hmtx", bytes(hmtx)),
            (b"loca", bytes(loca)), (b"maxp", maxp), (b"post", bytes(post))]
    def csum(b):
        b = b + b"\0" * (-len(b) % 4)
        return sum(struct.unpack(">%dI" % (len(b) // 4), b)) & 0xFFFFFFFF
    at, dirs, body = 12 + 16 * len(tabs), b"", b""
    for tag, b in tabs:
        dirs += tag + struct.pack(">III", csum(b), at, len(b))
        pad = b + b"\0" * (-len(b) % 4); body += pad; at += len(pad)
    return struct.pack(">IHHHH", 0x00010000, len(tabs), 64, 2, 48) + dirs + body


def tar_of(members):
    b = io.BytesIO()
    with tarfile.open(fileobj=b, mode="w", format=tarfile.USTAR_FORMAT) as t:
        for name, data in members:
            ti = tarfile.TarInfo(name); ti.size = len(data); ti.mtime = 0; ti.mode = 0o644
            t.addfile(ti, io.BytesIO(data))
    return b.getvalue()


def zip_of(members):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in members:
            z.writestr(zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
    return b.getvalue()


def sqlite_db(work):
    try:
        import sqlite3
    except ImportError:
        return None
    p = os.path.join(work, "pages.sqlite")
    c = sqlite3.connect(p)
    c.execute("PRAGMA page_size=4096")
    c.execute("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT, x INTEGER, y REAL)")
    rnd = random.Random(5)
    c.executemany("INSERT INTO t VALUES (?, ?, ?, ?)",
                  [(i, f"name{rnd.randint(0, 500)}", rnd.randint(0, 10**6), rnd.random()) for i in range(3000)])
    c.commit(); c.close()
    return open(p, "rb").read()


def inputs(work):
    """name -> bytes"""
    out = {}
    for line in open(V12 / "MANIFEST"):   # the 0.0.1 originals at the top: no embedded compressed data
        name = line.split()[1]
        if "/" not in name:
            out.setdefault(name, (V12 / name).read_bytes())
    for p in sorted((V12 / "codecs/kmp3/in").glob("*.mp3")):
        out[p.name] = p.read_bytes()
    out["bundle.tar"] = (V12 / "r0.0.2/in/bundle.tar").read_bytes()
    out["glyphs.ttf"] = synth_ttf()   # a TrueType font: the font route takes it at -Ue (ROUTED)
    for p in sorted((ROOT / "tests/kcol").glob("seed_*")):   # Parquet and Arrow IPC files (the columnar route's seeds)
        out[p.name] = p.read_bytes()
    t1, t2 = words(60000, 1), words(60000, 2)
    out["text.txt.gz"] = gzip.compress(t1, 6, mtime=0)
    out["text.txt.bz2"] = bz2.compress(t2, 9)
    rnd = random.Random(3)
    blob = bytearray()
    for i in range(6):   # binary records with zlib streams between them
        blob += bytes(rnd.getrandbits(8) for _ in range(2000)) + b"ZLIB" + zlib.compress(csv(300, 10 + i), 9)
    out["zlib-in-binary.bin"] = bytes(blob)
    out["flate.pdf"] = pdf_with_flate(words(40000, 4))
    # above the PDF route's 64 KiB floor, four Flate streams at different zlib levels: the route takes it at ultra
    out["streams.pdf"] = pdf_with_flate(words(40000, 5), [(csv(6000, 20 + i), lv) for i, lv in enumerate((1, 6, 9))])
    out["members.tar"] = tar_of([("a.txt.gz", gzip.compress(t1, 9, mtime=0)), ("b.csv", csv(1500, 6)),
                                 ("c.txt.bz2", bz2.compress(t2, 9))])
    out["deflate.zip"] = zip_of([("a.txt", t1), ("b.csv", csv(1500, 7)), ("c.txt", t2)])
    db = sqlite_db(work)
    if db is not None:
        out["pages.sqlite"] = db
    return out


REBUILD = 512   # KOLMO_T_REBUILD, src/kolmo.h
PARAMS = re.compile(rb"^kolmo: parameters: (.*), transforms (-?\d+), (.*)$", re.M)

def parsed(args, env=None):
    """(transforms, the rest of the -vvv parameters line) as the CLI parsed them for `kolmo ARGS`, or None."""
    r = run(["-vvv", *args, "-c", "-"], input=b"parsed parameters\n", env=env)
    m = PARAMS.search(r.stderr)
    if r.returncode != 0 or not m or len(PARAMS.findall(r.stderr)) != 1:
        check(False, f"kolmo -vvv {' '.join(args)}: no single parameters line (exit {r.returncode}) {r.stderr[:200]!r}")
        return None
    return int(m.group(2)), m.group(1) + b", " + m.group(3)

def compress_all(flags, names, d, env=None):
    """kolmo FLAGS on every input in directory d; returns name -> frame (the .kolmo files are removed)."""
    r = run([*flags, "-q", "-f", *names], env=env, cwd=d)
    if not check(r.returncode == 0, f"kolmo {' '.join(flags)}: exit {r.returncode}: {r.stderr[:300]!r}"):
        return {}
    out = {}
    for n in names:
        p = os.path.join(d, n + ".kolmo")
        out[n] = open(p, "rb").read()
        os.unlink(p)
    return out


def run_peak(args, cwd):
    """(stdout, peak resident bytes) of `kolmo ARGS` (ru_maxrss: bytes on macOS, KiB on Linux)."""
    p = subprocess.Popen([K, *args], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env=ENV, cwd=cwd)
    out = p.stdout.read(); p.stdout.close()
    _, status, ru = os.wait4(p.pid, 0)
    p.returncode = os.waitstatus_to_exitcode(status)
    check(p.returncode == 0, f"kolmo {' '.join(args)}: exit {p.returncode}")
    return out, ru.ru_maxrss * (1 if sys.platform == "darwin" else 1024)


def decode(frame):
    r = run(["-dc"], input=frame)
    return r.stdout if r.returncode == 0 else None


def main():
    with tempfile.TemporaryDirectory() as work:
        data = inputs(work)
        d = os.path.join(work, "in")
        os.mkdir(d)
        for n, b in data.items():
            open(os.path.join(d, n), "wb").write(b)
        names = sorted(data)

        # 0. the parsed parameters: bit 512 set by every spelling of e, clear otherwise; nothing else changes
        nbits = 0
        for v in ("-v", "-vv"):   # the line is -vvv only: -v and -vv print what they printed before
            r = run([v, "-9", "-c", "-"], input=b"x\n")
            check(r.returncode == 0 and b"parameters:" not in r.stderr, f"kolmo {v}: prints a parameters line")
        def expect(args, on, ref, env=None, what=None):
            nonlocal nbits
            got = parsed(args, env)
            if got is None:
                return
            nbits += 1
            label = what or "kolmo " + " ".join(args)
            check(bool(got[0] & REBUILD) == on, f"{label}: transforms {got[0]}, bit 512 {'clear' if on else 'set'}")
            if ref is not None:
                check(got[0] & ~REBUILD == ref[0] & ~REBUILD and got[1] == ref[1],
                      f"{label}: other parameters differ from the plain level: {got} against {ref}")
        plain = {}
        for lv in LEVELS:
            plain[lv] = parsed([f"-{lv}"])
            if plain[lv] is None:
                continue
            nbits += 1
            check(not plain[lv][0] & REBUILD, f"kolmo -{lv}: transforms {plain[lv][0]} has bit 512")
            for f in ([f"-{lv}e"], [f"-e{lv}"], [f"-{lv}", "-e"], [f"-{lv}", "--rebuild"], [f"-{lv}", "--extreme"]):
                expect(f, True, plain[lv])
            expect([f"-{lv}"], True, plain[lv], env=dict(ENV, KOLMO_REBUILD="1"), what=f"KOLMO_REBUILD=1 kolmo -{lv}")
            for v in (None, "0", "", "yes"):   # unset, and values other than "1": the bit stays clear
                env = ENV if v is None else dict(ENV, KOLMO_REBUILD=v)
                expect([f"-{lv}"], False, plain[lv], env=env, what=f"KOLMO_REBUILD={v!r} kolmo -{lv}")
        for f in (["-e"], ["--rebuild"], ["--extreme"], ["-0e"], ["-Xe"], ["-Le"], ["-ke"], ["--max", "-e"], ["--best", "-e"],
                  ["--ultra", "-e"], ["--level", "ultra", "--extreme"], ["--level=max", "--rebuild"], ["-3e", "-9"],
                  ["-e", "-1", "-9"], ["-9e", "-T4"]):
            expect(f, True, None)
        for f in (["-0"], ["-X"], ["-L"], ["--max"], ["--best"], ["--fast"], ["--ultra"], ["-9", "-T4"], ["-9", "-v"]):
            expect(f, False, None)
        print(f"parsed parameters: {nbits} command lines, bit 512 set exactly where e is given")

        # 1. every level: -Ne against -N, every input
        same = routed = 0
        for lv in LEVELS:
            plain = compress_all([f"-{lv}"], names, d)
            withe = compress_all([f"-{lv}e", "-T1"], names, d)
            if not plain or not withe:
                continue
            for n in names:
                a, b = plain[n], withe[n]
                if (lv, n) not in ROUTED:
                    if check(a == b, f"-{lv}e {n}: {len(b)} bytes, -{lv} gives {len(a)} (or the same size, other bytes)"):
                        same += 1
                    continue
                routed += 1
                check(len(b) <= len(a), f"-{lv}e {n} (routed): {len(b)} bytes, larger than -{lv} ({len(a)})")
                check(decode(b) == data[n], f"-{lv}e {n} (routed): round trip")
                t4 = run([f"-{lv}e", "-T4", "-q", "-c", n], cwd=d)
                check(t4.returncode == 0 and t4.stdout == b, f"-{lv}e {n} (routed): -T4 differs from -T1")
        print(f"-Ne against -N: {same} identical, {routed} routed ({len(names)} inputs x {len(LEVELS)} levels)")

        # 2. the spellings of e: one input with compressed data and one without, at levels 3, 9 and ultra
        sp = ["text.txt", "text.txt.gz"]
        base = {lv: compress_all([f"-{lv}e"], sp, d) for lv in ("3", "9", "U")}
        forms = [("9", ["-9e"]), ("9", ["-e9"]), ("9", ["-9", "-e"]), ("9", ["-e", "-9"]), ("9", ["-9", "--rebuild"]),
                 ("9", ["--rebuild", "-9"]), ("9", ["-9", "--extreme"]), ("9", ["--level", "9", "-e"]),
                 ("9", ["--level=max", "--rebuild"]), ("9", ["-Xe"]), ("9", ["--max", "-e"]), ("9", ["--best", "-e"]),
                 ("9", ["-9e", "-T4"]), ("9", ["-e", "-1", "-9"]),
                 ("9", ["-3e", "-9"]),                      # e is kept when a later option changes the level, as xz -e
                 ("3", ["-e"]), ("3", ["--rebuild"]), ("3", ["-3e"]), ("3", ["-Le"]), ("3", ["-ke"]),
                 ("U", ["-Ue"]), ("U", ["-eU"]), ("U", ["-U", "--rebuild"]), ("U", ["--ultra", "-e"]),
                 ("U", ["--level", "ultra", "--extreme"])]
        for lv, f in forms:
            got = compress_all(f, sp, d)
            check(got == base[lv], f"kolmo {' '.join(f)} differs from -{lv}e")
        env1 = dict(ENV, KOLMO_REBUILD="1")
        for lv in ("3", "9", "U"):
            check(compress_all([f"-{lv}"], sp, d, env=env1) == base[lv], f"KOLMO_REBUILD=1 kolmo -{lv} differs from -{lv}e")
        for v in ("0", "", "yes", "true"):   # only "1" sets the bit; any other value is ignored
            got = compress_all(["-9"], sp, d, env=dict(ENV, KOLMO_REBUILD=v))
            check(got == compress_all(["-9"], sp, d), f"KOLMO_REBUILD={v!r} changed -9")
        check(compress_all(["-0e"], sp, d) == compress_all(["-1e"], sp, d), "-0e differs from -1e")
        print(f"{len(forms)} spellings of e, KOLMO_REBUILD=1 and -0e: as -Ne")

        # 3. other paths: standard input, --stream, several files to -c, round trips, -d/-t ignore e
        src = os.path.join(d, "text.txt.gz")
        for lv in ("3", "9"):
            f = run([f"-{lv}e", "-c", src]).stdout
            check(run([f"-{lv}e"], input=data["text.txt.gz"]).stdout == f, f"-{lv}e: standard input differs from the file")
            check(decode(f) == data["text.txt.gz"], f"-{lv}e: round trip")
            st, ste = run([f"-{lv}", "--stream=1", "-c", src]).stdout, run([f"-{lv}e", "--stream=1", "-c", src]).stdout
            check(st[:4] == b"CZNS" and (st == ste or (lv, "text.txt.gz") in ROUTED), f"-{lv}e --stream differs from -{lv} --stream")
            check(decode(ste) == data["text.txt.gz"], f"-{lv}e --stream: round trip")
        frame = run(["-9e", "-c", src]).stdout
        for args in (["-de", "-c", "-"], ["-d", "--rebuild", "-c", "-"], ["-te"]):
            r = run(args, input=frame)
            check(r.returncode == 0 and (args[0] == "-te" or r.stdout == data["text.txt.gz"]), f"kolmo {' '.join(args)}: e on decode")
        r = run(["--rebuild=1", "-c", src])
        check(r.returncode == 2 and b"takes no value" in r.stderr, f"--rebuild=1: exit {r.returncode} {r.stderr[:120]!r}")
        h = run(["-h"]).stdout.decode()
        check("--rebuild" in h and "-9e" in h and "KOLMO_REBUILD=1" in h, "kolmo -h does not describe e / --rebuild")
        print("standard input, --stream, -d/-t with e, --rebuild=1 refused, help: ok")

        # 4. routed pairs under a memory limit (-M; docs/ACCEPTANCE.md section 3c): at ultra's floor, 1 GiB and 1100M,
        # -Ne -M is never larger than -N -M, the same at 1 and 4 threads, decodes back (also under the same -M), and the process's peak resident
        # memory stays under the limit
        nm = 0
        for lv, n in sorted(ROUTED):
            if n not in data:
                continue
            for m, mb in (("256M", 256 << 20), ("1G", 1 << 30), ("1100M", 1100 << 20)):
                ra = run([f"-{lv}", "-M", m, "-q", "-c", n], cwd=d); a = ra.stdout
                if ra.returncode and b"below the floor" in ra.stderr:   # a cap under the level's floor (256M at 8-9)
                    re_ = run([f"-{lv}e", "-M", m, "-q", "-c", n], cwd=d)
                    check(re_.returncode == ra.returncode and not re_.stdout, f"-{lv}e -M {m} {n}: not refused as -{lv} -M {m}")
                    continue
                b, peak = run_peak([f"-{lv}e", "-M", m, "-T1", "-q", "-c", n], d)
                b4, peak4 = run_peak([f"-{lv}e", "-M", m, "-T4", "-q", "-c", n], d)
                check(a and b and len(b) <= len(a), f"-{lv}e -M {m} {n}: {len(b)} bytes, -{lv} -M {m} gives {len(a)}")
                check(b == b4, f"-{lv}e -M {m} {n}: -T4 differs from -T1")
                check(decode(b) == data[n], f"-{lv}e -M {m} {n}: round trip")
                r = run(["-d", "-M", m, "-c"], input=b)   # #139: a frame written under -M X decodes under -M X
                check(r.returncode == 0 and r.stdout == data[n], f"-{lv}e -M {m} {n}: -d -M {m} exit {r.returncode}")
                check(0 < peak <= mb and 0 < peak4 <= mb, f"-{lv}e -M {m} {n}: peak RSS {peak} / {peak4} bytes over the limit")
                nm += 1
        print(f"routed pairs under -M: {nm} checked")

    if fails:
        print(f"test_rebuild_switch: FAILED ({len(fails)})")
        sys.exit(1)
    print("test_rebuild_switch: OK")


if __name__ == "__main__":
    main()

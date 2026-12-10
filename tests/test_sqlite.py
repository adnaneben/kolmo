#!/usr/bin/env python3
"""The SQLite route (codec 53, src/transforms/sqlite.c): round trips, thread independence, and fallbacks. The route is
behind the `e` switch at ultra (-Ue, KOLMO_T_REBUILD): plain -U never writes codec 53, and neither does -Ne below ultra.

    python3 tests/test_sqlite.py build/kolmo [SEED_DIR]

Databases are generated with the standard library's sqlite3 module. With SEED_DIR, the small databases are also
written there (the fuzz seeds of fuzz/fuzz_sqlite.c).
"""
import os, random, sqlite3, subprocess, sys, tempfile

K = sys.argv[1]
SEEDS = sys.argv[2] if len(sys.argv) > 2 else None
tmp = tempfile.mkdtemp()
fails = 0


def run(args, data=None):
    """-U+ stands for -Ue (the `e` switch); KOLMO_REBUILD is cleared so plain levels stay plain"""
    env = dict(os.environ); env.pop("KOLMO_REBUILD", None)
    args = ["-Ue" if a == "-U+" else a for a in args]
    return subprocess.run([K] + args, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True, env=env).stdout


def codecs(frame):
    """codec ids of the outer frame's blocks"""
    nb = int.from_bytes(frame[20:24], "little")
    return {frame[32 + 16 * i + 12] for i in range(nb)}


def make(name, page_size=4096, rows=300, deletes=0.0, blobs=False, pragmas=(), vacuum=False, seed=1):
    r = random.Random(seed)
    p = os.path.join(tmp, name)
    c = sqlite3.connect(p)
    c.execute(f"PRAGMA page_size={page_size}")
    for q in pragmas:
        c.execute(q)
    c.execute("CREATE TABLE t(id INTEGER PRIMARY KEY, name TEXT, n INTEGER, x REAL, note TEXT, b BLOB)")
    for i in range(rows):
        note = None if i % 7 == 0 else ("line one\nline two" if i % 11 == 0 else f"note {r.randint(0, 50)}")
        b = r.randbytes(r.randint(1, 3 * page_size)) if blobs and i % 5 == 0 else (bytes([i % 256]) * 3 if i % 3 else None)
        c.execute("INSERT INTO t VALUES(?,?,?,?,?,?)", (i, f"name{i:05}", r.choice([0, 1, -1, 127, 128, -129, 70000, 2**40, -2**62]),
                                                      r.random() * 1000, note, b))
    c.execute("CREATE INDEX t_name ON t(name, n)")
    c.commit()
    if deletes:
        c.execute(f"DELETE FROM t WHERE id % {int(1 / deletes)} = 0")
        c.commit()
    if vacuum:
        c.execute("VACUUM")
    c.close()
    return p


def check(name, path, expect_route=None, levels=("-2", "-3", "-9", "-U", "-U+")):
    """the route runs at -U+ only: elsewhere, -U included, codec 53 never appears; at -U+, expect_route (None: either)"""
    global fails
    data = open(path, "rb").read()
    for lv in levels:
        f1 = run(["-q", "-T1", lv, "-c"], data)
        f4 = run(["-q", "-T4", lv, "-c"], data)
        back = run(["-q", "-d", "-c"], f1)
        ok = back == data and f1 == f4
        want = (expect_route if lv == "-U+" else False)
        if want is not None and (53 in codecs(f1)) != want:
            ok = False
            print(f"  {name} {lv}: route {'not ' if want else ''}taken, expected otherwise")
        if not ok:
            fails += 1
            print(f"FAIL {name} {lv}: round trip {back == data}, T1 == T4 {f1 == f4}")
    # file input (the mapped path) must give the same frame as standard input
    out = os.path.join(tmp, "o.kolmo")
    for lv in ("-3", "-U", "-U+"):
        run(["-q", "-T2", lv, "-f", "-o", out, path])
        if open(out, "rb").read() != run(["-q", "-T2", lv, "-c"], data) or run(["-q", "-d", "-c", out]) != data:
            fails += 1
            print(f"FAIL {name} {lv}: file input differs from standard input")


dbs = {
    "basic": make("basic.db"),
    "p512": make("p512.db", page_size=512, rows=200),
    "deleted": make("deleted.db", rows=2000, deletes=0.3),
    "blobs": make("blobs.db", page_size=1024, rows=80, blobs=True),
    "autovac": make("autovac.db", rows=1500, deletes=0.25, pragmas=["PRAGMA auto_vacuum=FULL"]),
    "secure": make("secure.db", rows=1500, deletes=0.25, pragmas=["PRAGMA secure_delete=ON"]),
    "p64k": make("p64k.db", page_size=65536, rows=3000),
    "format1": make("format1.db", rows=500, pragmas=["PRAGMA legacy_file_format=ON"]),
}


def make_wal(name, rows=4000, seed=2):
    """a write-ahead log, copied while the connection that wrote it is open (no checkpoint)"""
    r = random.Random(seed)
    p = os.path.join(tmp, name)
    c = sqlite3.connect(p)
    c.execute("PRAGMA journal_mode=WAL"); c.execute("PRAGMA wal_autocheckpoint=0")
    c.execute("CREATE TABLE t(id INTEGER PRIMARY KEY, a TEXT, b INTEGER, x REAL)")
    for k in range(0, rows, 500):
        c.executemany("INSERT INTO t(a, b, x) VALUES(?,?,?)", [(f"row {i} {r.choice(['x', 'yy', 'zzz'])}", r.randint(0, 1000), r.random()) for i in range(500)])
        c.commit()
    c.execute("DELETE FROM t WHERE id % 3 = 0"); c.commit()
    data = open(p + "-wal", "rb").read()
    c.close()
    open(p + ".wal", "wb").write(data)
    return p + ".wal"


dbs["wal"] = make_wal("w.db")
for k, p in dbs.items():
    check(k, p, expect_route=True if k in ("deleted", "p64k") else None)   # basic (300 rows) is below the probe's bar
if SEEDS:
    os.makedirs(SEEDS, exist_ok=True)
    for k in ("p512", "blobs"):
        d = open(dbs[k], "rb").read()
        with open(os.path.join(SEEDS, k + ".db"), "wb") as w:   # fuzz_sqlite odd selector: 512-byte pages (sel 1), 1024 (sel 3)
            w.write(bytes([1 if k == "p512" else 3]) + d)

# fallbacks: not taken, still exact
base = open(dbs["basic"], "rb").read()
weird = {
    "reserved": base[:20] + b"\x08" + base[21:],              # reserved bytes per page
    "truncated": base[:len(base) - 100],                      # not whole pages
    "odd_page": base[:16] + b"\x03\x00" + base[18:],          # page size 768
    "encrypted": b"SQLite format 3\x00" + random.Random(5).randbytes(len(base) - 16),
    "header_only": base[:100],
}
for k, d in weird.items():
    p = os.path.join(tmp, k + ".db")
    open(p, "wb").write(d)
    check(k, p, expect_route=False if k != "encrypted" else None, levels=("-3", "-U", "-U+"))
# a damaged page: still exact (the page or the route falls back)
d = bytearray(base); d[4096 + 3:4096 + 5] = b"\xff\xff"; d[3 * 4096 + 1000] ^= 0x55
p = os.path.join(tmp, "damaged.db"); open(p, "wb").write(bytes(d)); check("damaged", p)

# -Ue under -M (docs/ACCEPTANCE.md 3c): the frame decodes under the cap it was written with, and the encoder's peak
# resident set stays within it. kolmo is started by a small interpreter that reports its peak (as test_bounded_cli.py)
cap = 300
big = make("mcap.db", rows=12000, deletes=0.2)
probe = ("import os, sys; pid = os.posix_spawn(sys.argv[1], sys.argv[1:], os.environ); _, st, ru = os.wait4(pid, 0); "
         "print(os.waitstatus_to_exitcode(st), ru.ru_maxrss if sys.platform == 'darwin' else ru.ru_maxrss * 1024)")
out = os.path.join(tmp, "m.kolmo")
env = dict(os.environ); env.pop("KOLMO_REBUILD", None)
r = subprocess.run([sys.executable, "-I", "-c", probe, K, "-q", "-T2", "-Ue", "-M", f"{cap}M", "-f", "-o", out, big],
                   capture_output=True, text=True, env=env)
code, peak = map(int, r.stdout.split())
fm = open(out, "rb").read()
back = subprocess.run([K, "-q", "-d", "-M", f"{cap}M", "-c", out], capture_output=True).stdout
if code or back != open(big, "rb").read() or peak > cap << 20:
    fails += 1
    print(f"FAIL -Ue -M {cap}M: exit {code}, peak {peak >> 20} MiB, decodes under the cap {back == open(big, 'rb').read()}")
else:
    print(f"-Ue -M {cap}M on a {os.path.getsize(big) >> 10} KiB database: codec {sorted(codecs(fm))}, peak {peak >> 20} MiB, decodes under the cap")

print("sqlite route:", "FAIL" if fails else "ok", f"({len(dbs) + len(weird) + 2} databases)")
sys.exit(1 if fails else 0)

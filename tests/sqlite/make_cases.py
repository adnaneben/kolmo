#!/usr/bin/env python3
"""Make the small SQLite inputs of the codec-53 tests, from seeded random data with the standard library's sqlite3
module (no third-party data). Run with `python3 -I`:

    python3 -I tests/sqlite/make_cases.py OUTDIR

Writes into OUTDIR:
  - the inputs frozen in tests/v12/codecs/sqlite/in/ (tests/make_v12_frames.py --codec sqlite), each taken by the
    route at -U:
      sq-users-p512.db   512-byte pages: a table and two indexes, rows deleted afterwards (freeblocks, residue), and
                         long rows whose records spill to overflow chains (page kinds 2 and 3, stream 22);
      sq-mixed-p1k.db    1 KiB pages: NULLs, floats, 64-bit extremes, blobs, text with newlines, a WITHOUT ROWID
                         table, interior pages of every kind, free pages;
      sq-log.wal         a write-ahead log (1 KiB pages) of three transactions;
      sq-tiny-p512.db    16 pages of 512 bytes, a table and an index: its layout is under 16 KiB, so make check
                         decodes its nested frame in Python too (tests/sqlite_reference.py);
  - the adversarial inputs of tests/sqlite/ (make check, test-sqlite-net): content the normal path models very well
    (frames of 1-10% of the database), where the route has the least to gain:
      adv-smooth.db      slowly varying readings, the same few columns on every row;
      adv-repeat.db      one row repeated;
      adv-counter.db     consecutive integers only.
    The route still wins on all three (2782/7778, 628/942, 908/1638 bytes at -U); test-sqlite-net checks that the
    normal path is coded too and the smaller kept, and its "+random" variants (pages replaced by random bytes) are
    the cases where the normal path's frame is the one kept.
The bytes depend on the SQLite library that writes them: the committed files are the record, this script how they
were made (SQLite 3.54.1 here). The log's header holds random salts, so sq-log.wal differs on every run.
"""
import os, random, sqlite3, sys

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)
WORDS = ("alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma tau upsilon phi "
         "chi psi omega red green blue north south east west order invoice payment shipped pending refund").split()


def sentence(r, n):
    return " ".join(r.choice(WORDS) for _ in range(n))


def connect(name, page_size, pragmas=()):
    path = os.path.join(OUT, name)
    for ext in ("", "-wal", "-journal", "-shm"):
        if os.path.exists(path + ext): os.remove(path + ext)
    c = sqlite3.connect(path)
    c.execute("PRAGMA page_size=%d" % page_size)
    for p in pragmas: c.execute(p)
    return c, path


def done(c, path):
    c.commit(); c.close()
    print("%8d %s" % (os.path.getsize(path), path))


def users_p512():
    r = random.Random(53)
    c, path = connect("sq-users-p512.db", 512)
    c.execute("CREATE TABLE users(id INTEGER PRIMARY KEY, name TEXT, email TEXT, age INTEGER, score REAL, bio TEXT)")
    rows = []
    for i in range(1, 161):
        n = r.choice(["ada", "alan", "grace", "linus", "ken", "barbara", "edsger", "donald"])
        bio = sentence(r, r.randint(60, 140)) if i % 9 == 0 else sentence(r, r.randint(0, 12)) or None
        rows.append((i, n, "%s%d@example.org" % (n, i), r.randint(18, 90), round(r.random() * 100, 2), bio))
    c.executemany("INSERT INTO users VALUES(?,?,?,?,?,?)", rows)
    c.execute("CREATE INDEX users_email ON users(email)")
    c.execute("CREATE INDEX users_age ON users(age, score)")
    c.commit()
    c.executemany("DELETE FROM users WHERE id=?", [(x,) for x in r.sample(range(1, 161), 20)])
    done(c, path)


def mixed_p1k():
    r = random.Random(54)
    c, path = connect("sq-mixed-p1k.db", 1024)
    c.execute("CREATE TABLE t(id INTEGER PRIMARY KEY, a INTEGER, b REAL, c TEXT, d BLOB, e)")
    ext = [0, 1, -1, 127, -128, 32767, -32768, 2**23 - 1, -2**23, 2**31 - 1, -2**31, 2**47 - 1, -2**47, 2**63 - 1, -2**63]
    rows = []
    for i in range(1, 401):
        a = ext[i % len(ext)] if i % 3 == 0 else r.randint(-1000, 1000)
        b = None if i % 7 == 0 else r.choice([0.0, 1.5, -2.25, float(i), r.random() * 1e6])
        txt = sentence(r, r.randint(1, 6))
        if i % 5 == 0: txt += "\nline two " + sentence(r, 2)
        d = None if i % 4 else bytes(r.randrange(256) for _ in range(r.randint(0, 40)))
        e = r.choice([None, i, "x%d" % i, 2.5, b"\x00\x01"])
        rows.append((i, a, b, txt, d, e))
    c.executemany("INSERT INTO t VALUES(?,?,?,?,?,?)", rows)
    c.execute("CREATE TABLE kv(k TEXT PRIMARY KEY, v INTEGER, w TEXT) WITHOUT ROWID")
    c.executemany("INSERT INTO kv VALUES(?,?,?)", [("key.%s.%04d" % (r.choice(WORDS), i), r.randint(0, 99), sentence(r, 2)) for i in range(300)])
    c.execute("CREATE INDEX t_a ON t(a, c)")
    c.commit()
    c.execute("DELETE FROM t WHERE id > 330")          # leaves free pages (no vacuum)
    done(c, path)


def log_wal():
    r = random.Random(55)
    c, path = connect("sq-log.db", 1024, ["PRAGMA journal_mode=WAL", "PRAGMA wal_autocheckpoint=0"])
    c.execute("CREATE TABLE msg(id INTEGER PRIMARY KEY, thread INTEGER, ts INTEGER, sender TEXT, body TEXT)")
    c.execute("CREATE INDEX msg_thread ON msg(thread, ts)")
    t = 1_700_000_000
    for b in range(3):
        rows = []
        for i in range(r.randint(80, 120)):
            t += r.randint(1, 300)
            rows.append((r.randint(1, 9), t, r.choice(["ada", "alan", "grace", "ken"]), sentence(r, r.randint(2, 20))))
        c.executemany("INSERT INTO msg(thread, ts, sender, body) VALUES(?,?,?,?)", rows)
        c.commit()
    data = open(path + "-wal", "rb").read()
    c.close()
    dst = os.path.join(OUT, "sq-log.wal")
    open(dst, "wb").write(data)
    for ext in ("", "-wal", "-shm"):
        if os.path.exists(path + ext): os.remove(path + ext)
    print("%8d %s" % (len(data), dst))


def tiny_p512():
    r = random.Random(46080)
    c, path = connect("sq-tiny-p512.db", 512, ["PRAGMA journal_mode=OFF"])
    words = "alpha beta gamma delta red green blue north south east west order invoice payment shipped pending".split()
    c.execute("CREATE TABLE t(id INTEGER PRIMARY KEY, name TEXT, qty INTEGER, price REAL, note TEXT)")
    c.executemany("INSERT INTO t VALUES(?,?,?,?,?)", [(i, r.choice(words), r.randint(0, 50), round(r.random() * 100, 2),
                  " ".join(r.choice(words) for _ in range(r.randint(0, 8))) or None) for i in range(1, 91)])
    c.execute("CREATE INDEX t_name ON t(name)")
    done(c, path)


def adv_smooth():
    r = random.Random(56)
    c, path = connect("adv-smooth.db", 4096, ["PRAGMA journal_mode=OFF"])
    c.execute("CREATE TABLE s(ts INTEGER, v REAL, w REAL, q INTEGER)")
    v = w = 0.0
    rows = []
    for i in range(2400):
        v += 0.001; w = round(20 + 5 * ((i % 200) / 200.0), 3)
        rows.append((1_700_000_000 + 10 * i, round(v, 3), w, i % 4))
    c.executemany("INSERT INTO s VALUES(?,?,?,?)", rows)
    done(c, path)


def adv_repeat():
    c, path = connect("adv-repeat.db", 4096, ["PRAGMA journal_mode=OFF"])
    c.execute("CREATE TABLE r(a TEXT, b INTEGER, c REAL)")
    c.executemany("INSERT INTO r VALUES(?,?,?)", [("the same row every time, word for word", 42, 3.25)] * 1500)
    done(c, path)


def adv_counter():
    c, path = connect("adv-counter.db", 4096, ["PRAGMA journal_mode=OFF"])
    c.execute("CREATE TABLE n(x INTEGER PRIMARY KEY, y INTEGER)")
    c.executemany("INSERT INTO n VALUES(?,?)", [(i, i * 2) for i in range(1, 6001)])
    done(c, path)


users_p512(); mixed_p1k(); log_wal(); tiny_p512(); adv_smooth(); adv_repeat(); adv_counter()

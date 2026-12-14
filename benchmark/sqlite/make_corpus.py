#!/usr/bin/env python3
"""Generate the SQLite corpus of the R14 lane (SQLite pages, codec 53).

Every database is made here with the standard library's sqlite3 module, from seeded random data or from public files
of the review corpus (CSV, logs, text, JSON). No personal application database is read. Run with `python3 -I`:

    python3 -I benchmark/sqlite/make_corpus.py OUTDIR [PUBLIC_CORPUS_ROOT]

OUTDIR gets dev/ and holdout/: the split is fixed by the SHA-256 of the file name (first byte even: dev).
"""
import csv, hashlib, io, json, os, random, sqlite3, sys

OUT = sys.argv[1]
PUB = sys.argv[2] if len(sys.argv) > 2 else None
os.makedirs(os.path.join(OUT, "dev"), exist_ok=True)
os.makedirs(os.path.join(OUT, "holdout"), exist_ok=True)
TMP = os.path.join(OUT, "tmp")
os.makedirs(TMP, exist_ok=True)

WORDS = ("alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma tau upsilon phi chi psi "
         "omega red green blue cyan magenta yellow black white north south east west paris london berlin madrid rome tokyo "
         "lagos cairo lima quito oslo kyiv order invoice payment shipped pending cancelled refund customer account").split()
FIRST = "ada alan grace linus ken dennis barbara edsger donald john margaret tim guido bjarne james niklaus frances".split()
LAST = "lovelace turing hopper torvalds thompson ritchie liskov dijkstra knuth mccarthy hamilton lee rossum stroustrup gosling wirth allen".split()


def where(name):
    h = hashlib.sha256(name.encode()).digest()[0]
    return os.path.join(OUT, "dev" if h % 2 == 0 else "holdout", name)


def connect(name, page_size=4096, pragmas=()):
    path = os.path.join(TMP, name)
    for ext in ("", "-wal", "-journal", "-shm"):
        if os.path.exists(path + ext):
            os.remove(path + ext)
    c = sqlite3.connect(path)
    c.execute(f"PRAGMA page_size={page_size}")
    for p in pragmas:
        c.execute(p)
    return c, path


def finish(c, path, name, vacuum=False):
    c.commit()
    if vacuum:
        c.execute("VACUUM")
    c.close()
    dst = where(name)
    os.replace(path, dst)
    print(f"{os.path.getsize(dst):>11} {dst}")


def sentence(r, n):
    return " ".join(r.choice(WORDS) for _ in range(n))


def users(name, rows, seed, page_size=4096, delete_frac=0.0, vacuum=False, pragmas=(), index=True):
    r = random.Random(seed)
    c, path = connect(name, page_size, pragmas)
    c.execute("CREATE TABLE users(id INTEGER PRIMARY KEY, first TEXT, last TEXT, email TEXT, age INTEGER, created INTEGER,"
              " score REAL, balance REAL, country TEXT, bio TEXT, active INTEGER)")
    t = 1_600_000_000
    batch = []
    for i in range(1, rows + 1):
        f, l = r.choice(FIRST), r.choice(LAST)
        t += r.randint(1, 600)
        batch.append((i, f, l, f"{f}.{l}{i}@example.org", r.randint(18, 90), t, round(r.random() * 100, 2),
                      round(r.gauss(1000, 400), 2), r.choice(["FR", "DE", "US", "MA", "JP", "BR", "IN"]),
                      sentence(r, r.randint(0, 25)) or None, r.randint(0, 1)))
        if len(batch) == 5000:
            c.executemany("INSERT INTO users VALUES(?,?,?,?,?,?,?,?,?,?,?)", batch); batch = []
    c.executemany("INSERT INTO users VALUES(?,?,?,?,?,?,?,?,?,?,?)", batch)
    if index:
        c.execute("CREATE INDEX users_email ON users(email)")
        c.execute("CREATE INDEX users_country_age ON users(country, age)")
    if delete_frac:
        c.commit()
        ids = r.sample(range(1, rows + 1), int(rows * delete_frac))
        c.executemany("DELETE FROM users WHERE id=?", [(x,) for x in ids])
        c.executemany("UPDATE users SET bio=? WHERE id=?", [(sentence(r, 30), x) for x in r.sample(range(1, rows + 1), rows // 10)])
    finish(c, path, name, vacuum)


def orders(name, rows, seed, page_size=4096):
    """a large star-schema-like database: orders, items, products"""
    r = random.Random(seed)
    c, path = connect(name, page_size, ["PRAGMA journal_mode=OFF", "PRAGMA synchronous=OFF"])
    c.execute("CREATE TABLE products(sku INTEGER PRIMARY KEY, title TEXT, price REAL, weight_g INTEGER, category TEXT)")
    c.executemany("INSERT INTO products VALUES(?,?,?,?,?)",
                  [(i, sentence(r, 4).title(), round(r.uniform(1, 500), 2), r.randint(10, 20000), r.choice(WORDS)) for i in range(1, 20001)])
    c.execute("CREATE TABLE orders(id INTEGER PRIMARY KEY, customer INTEGER, ts INTEGER, status TEXT, total REAL, note TEXT)")
    c.execute("CREATE TABLE items(order_id INTEGER, line INTEGER, sku INTEGER, qty INTEGER, unit REAL, PRIMARY KEY(order_id, line)) WITHOUT ROWID")
    t = 1_650_000_000
    ob, ib = [], []
    for i in range(1, rows + 1):
        t += r.randint(0, 120)
        n = r.randint(1, 6)
        tot = 0.0
        for k in range(n):
            sku = r.randint(1, 20000); q = r.randint(1, 5); u = round(r.uniform(1, 500), 2); tot += q * u
            ib.append((i, k + 1, sku, q, u))
        ob.append((i, r.randint(1, 200000), t, r.choice(["shipped", "pending", "cancelled", "refund", "delivered"]), round(tot, 2),
                   sentence(r, r.randint(0, 8)) or None))
        if len(ob) >= 20000:
            c.executemany("INSERT INTO orders VALUES(?,?,?,?,?,?)", ob); c.executemany("INSERT INTO items VALUES(?,?,?,?,?)", ib); ob, ib = [], []
    c.executemany("INSERT INTO orders VALUES(?,?,?,?,?,?)", ob); c.executemany("INSERT INTO items VALUES(?,?,?,?,?)", ib)
    c.execute("CREATE INDEX orders_customer ON orders(customer)")
    c.execute("CREATE INDEX orders_ts ON orders(ts)")
    finish(c, path, name)


def blobs(name, rows, seed, page_size=4096):
    r = random.Random(seed)
    c, path = connect(name, page_size)
    c.execute("CREATE TABLE files(id INTEGER PRIMARY KEY, name TEXT, mime TEXT, data BLOB, thumb BLOB)")
    for i in range(rows):
        kind = r.randrange(3)
        if kind == 0:   # random bytes (incompressible)
            data = r.randbytes(r.randint(100, 20000))
        elif kind == 1:  # structured binary: little-endian counters
            data = b"".join((x * 7 + r.randint(0, 3)).to_bytes(4, "little") for x in range(r.randint(10, 3000)))
        else:            # text-like payload stored as blob
            data = sentence(r, r.randint(10, 2000)).encode()
        c.execute("INSERT INTO files VALUES(?,?,?,?,?)", (i, f"file{i:05}.{['bin','dat','txt'][kind]}", ["application/octet-stream", "application/x-counters", "text/plain"][kind], data, data[:64]))
    finish(c, path, name)


def kv(name, rows, seed, page_size=4096):
    r = random.Random(seed)
    c, path = connect(name, page_size)
    c.execute("CREATE TABLE kv(key TEXT PRIMARY KEY, value TEXT, updated INTEGER)")
    c.executemany("INSERT INTO kv VALUES(?,?,?)", [(f"setting.{r.choice(WORDS)}.{i}", r.choice(["true", "false", str(r.randint(0, 9999)), sentence(r, 3)]), 1700000000 + i) for i in range(rows)])
    finish(c, path, name)


def from_csv(name, src, seed, page_size=4096, limit=None, index_cols=(), delete_frac=0.0):
    r = random.Random(seed)
    c, path = connect(name, page_size, ["PRAGMA journal_mode=OFF"])
    with open(src, newline="", encoding="utf-8", errors="replace") as f:
        rd = csv.reader(f)
        head = next(rd)
        cols = [f'"c{i}_{"".join(ch for ch in h if ch.isalnum())[:20]}"' for i, h in enumerate(head)]
        rows = []
        for k, row in enumerate(rd):
            if limit and k >= limit:
                break
            vals = []
            for v in row[:len(cols)] + [""] * (len(cols) - len(row)):
                if v == "":
                    vals.append(None); continue
                try:
                    vals.append(int(v)); continue
                except ValueError:
                    pass
                try:
                    vals.append(float(v)); continue
                except ValueError:
                    vals.append(v)
            rows.append(vals)
    c.execute(f"CREATE TABLE t({', '.join(cols)})")
    c.executemany(f"INSERT INTO t VALUES({','.join('?' * len(cols))})", rows)
    for i in index_cols:
        c.execute(f"CREATE INDEX t_i{i} ON t({cols[i]})")
    if delete_frac:
        c.commit()
        c.execute(f"DELETE FROM t WHERE rowid % {int(1 / delete_frac)} = 0")
    finish(c, path, name)


def from_log(name, src, page_size=4096, fts=False):
    c, path = connect(name, page_size, ["PRAGMA journal_mode=OFF"])
    c.execute("CREATE TABLE log(id INTEGER PRIMARY KEY, line TEXT, len INTEGER)")
    with open(src, encoding="utf-8", errors="replace") as f:
        c.executemany("INSERT INTO log(line, len) VALUES(?, ?)", ((l.rstrip("\n"), len(l)) for l in f))
    if fts:
        c.execute("CREATE VIRTUAL TABLE log_fts USING fts5(line, content='log', content_rowid='id')")
        c.execute("INSERT INTO log_fts(log_fts) VALUES('rebuild')")
    finish(c, path, name)


def from_text(name, src, page_size=4096, fts=False, limit=None):
    c, path = connect(name, page_size, ["PRAGMA journal_mode=OFF"])
    c.execute("CREATE TABLE para(id INTEGER PRIMARY KEY, chapter INTEGER, body TEXT)")
    with open(src, encoding="latin-1") as f:
        text = f.read(limit) if limit else f.read()
    paras = [p for p in text.split("\n\n") if p.strip()]
    c.executemany("INSERT INTO para(chapter, body) VALUES(?, ?)", ((i // 50, p) for i, p in enumerate(paras)))
    if fts:
        c.execute("CREATE VIRTUAL TABLE para_fts USING fts5(body)")
        c.execute("INSERT INTO para_fts SELECT body FROM para")
    finish(c, path, name)


def from_json(name, src, page_size=4096):
    c, path = connect(name, page_size, ["PRAGMA journal_mode=OFF"])
    c.execute("CREATE TABLE doc(id INTEGER PRIMARY KEY, path TEXT, body TEXT)")
    text = open(src, encoding="utf-8").read()
    data, i, dec = [], 0, json.JSONDecoder()
    while i < len(text):                                       # one or more JSON documents
        while i < len(text) and text[i].isspace():
            i += 1
        if i < len(text):
            v, i = dec.raw_decode(text, i); data.append(v)
    rows = []
    def walk(x, p):
        if isinstance(x, dict):
            for k, v in x.items():
                if isinstance(v, (dict, list)) and len(json.dumps(v)) > 400:
                    walk(v, p + "/" + str(k))
                else:
                    rows.append((p + "/" + str(k), json.dumps(v)))
        elif isinstance(x, list):
            for i, v in enumerate(x):
                walk(v, p + f"[{i}]") if isinstance(v, (dict, list)) and len(json.dumps(v)) > 400 else rows.append((p + f"[{i}]", json.dumps(v)))
    walk(data, "")
    c.executemany("INSERT INTO doc(path, body) VALUES(?, ?)", rows)
    c.execute("CREATE INDEX doc_path ON doc(path)")
    finish(c, path, name)


def sensors(name, rows, seed, page_size=4096):
    """time series: integer timestamps, float readings, small ints"""
    r = random.Random(seed)
    c, path = connect(name, page_size, ["PRAGMA journal_mode=OFF"])
    c.execute("CREATE TABLE reading(ts INTEGER, sensor INTEGER, temp REAL, hum REAL, pressure REAL, status INTEGER)")
    t = 1_700_000_000
    temp = [20.0] * 16
    batch = []
    for i in range(rows):
        s = i % 16
        if s == 0:
            t += 10
        temp[s] += r.gauss(0, 0.05)
        batch.append((t, s, round(temp[s], 3), round(50 + 10 * r.random(), 1), 1013.25 + r.gauss(0, 0.5), 0 if r.random() < 0.99 else r.randint(1, 9)))
    c.executemany("INSERT INTO reading VALUES(?,?,?,?,?,?)", batch)
    c.execute("CREATE INDEX reading_ts ON reading(ts, sensor)")
    finish(c, path, name)


def wal_log(name, batches, seed, page_size=4096):
    """a write-ahead log (the -wal file) after many small transactions, copied before any checkpoint"""
    r = random.Random(seed)
    c, path = connect(name + ".db", page_size, ["PRAGMA journal_mode=WAL", "PRAGMA wal_autocheckpoint=0"])
    c.execute("CREATE TABLE msg(id INTEGER PRIMARY KEY, thread INTEGER, ts INTEGER, sender TEXT, body TEXT, flags INTEGER)")
    c.execute("CREATE INDEX msg_thread ON msg(thread, ts)")
    t = 1_700_000_000
    for b in range(batches):
        rows = []
        for i in range(r.randint(1, 40)):
            t += r.randint(1, 300)
            rows.append((r.randint(1, 50), t, r.choice(FIRST), sentence(r, r.randint(2, 30)), r.randint(0, 3)))
        c.executemany("INSERT INTO msg(thread, ts, sender, body, flags) VALUES(?,?,?,?,?)", rows)
        if b % 7 == 0:
            c.execute("UPDATE msg SET flags = flags | 4 WHERE thread = ?", (r.randint(1, 50),))
        c.commit()
    data = open(path + "-wal", "rb").read()
    c.close()
    dst = where(name)
    open(dst, "wb").write(data)
    for ext in ("", "-wal", "-shm"):
        if os.path.exists(path + ext):
            os.remove(path + ext)
    print(f"{os.path.getsize(dst):>11} {dst}")


P = lambda *a: os.path.join(PUB, *a) if PUB else None

kv("kv_tiny.db", 120, 1)                                      # 8-16 KiB
kv("kv_small_1k.db", 900, 2, page_size=1024)
users("users_64k.db", 400, 3)
users("users_1m.db", 6000, 4)
users("users_8m.db", 50000, 5, page_size=8192)
users("users_deleted.db", 30000, 6, delete_frac=0.3)
users("users_deleted_vacuum.db", 30000, 6, delete_frac=0.3, vacuum=True)
users("users_secure_delete.db", 20000, 7, delete_frac=0.3, pragmas=["PRAGMA secure_delete=ON"])
users("users_autovacuum.db", 20000, 8, delete_frac=0.2, pragmas=["PRAGMA auto_vacuum=FULL"])
users("users_p64k.db", 20000, 9, page_size=65536)
users("users_p512.db", 3000, 10, page_size=512)
users("users_noindex_16k.db", 30000, 11, page_size=16384, index=False)
blobs("blobs_4m.db", 600, 12)
blobs("blobs_p1k.db", 200, 13, page_size=1024)
sensors("sensors_6m.db", 120000, 14)
sensors("sensors_32k.db", 1000, 15)
orders("orders_100m.db", 560000, 16)
orders("orders_12m.db", 40000, 17)
wal_log("messages_small.wal", 40, 18)
wal_log("messages_large.wal", 300, 19)
if PUB:
    from_csv("energy.db", P("corpus", "energy_test.csv"), 20, index_cols=(0,))
    from_csv("wide.db", P("corpus", "wide_test.csv"), 21)
    from_csv("owid_co2.db", P("corpus-holdout", "owid-co2-data.csv"), 22, index_cols=(0, 1), delete_frac=0.1)
    from_csv("energy_small.db", P("corpus", "energy_test.csv"), 23, limit=2000)
    from_log("loghub.db", P("corpus", "loghub_all.log"))
    from_log("loghub_fts.db", P("corpus", "loghub_all.log"), fts=True)
    from_text("dickens.db", P("corpus", "dickens"))
    from_text("reymont_fts.db", P("corpus-holdout", "reymont"), fts=True)
    from_text("webster_2m.db", P("corpus", "webster"), page_size=2048, limit=2_000_000)
    from_json("api_json.db", P("corpus", "api.json"))
os.rmdir(TMP) if not os.listdir(TMP) else None

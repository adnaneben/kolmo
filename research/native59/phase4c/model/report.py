"""Print one comparison per panel and arm with worst individual rows."""
import csv
import sys
from collections import Counter, defaultdict

if not __debug__:
    raise RuntimeError("Assertions required")

groups = defaultdict(list)
with open("evidence/panel.csv") as panel:
    for row in csv.DictReader(panel):
        n = int(row["n"])
        assert len(bytes.fromhex(row["sha256"])) == 32
        assert int(row["encode_heap"]) == int(row["decode_heap"]) <= 44047362
        for name in ("reference", "backoff", "mix"):
            rc = int(row[name + "_rc"])
            price = int(row[name + "_price"])
            if rc == -3:
                assert name == "reference" and row[name + "_method"] == "decline"
                assert price == n and not row[name + "_restore_sha256"]
            else:
                assert rc > 0 and price == min(rc, n)
                assert row[name + "_restore_sha256"] == row["sha256"]
                assert len(bytes.fromhex(row[name + "_wire_sha256"])) == 32
                if name != "reference":
                    assert rc <= n + 16
                    if row[name + "_method"] == "raw":
                        assert rc == n + 16
                    else:
                        assert row[name + "_method"] == name and rc < n + 16
        groups[row["panel"]].append(row)

assert {k: len(v) for k, v in groups.items()} == dict(
    synthetic=8, repository=9, archive=1, extra=5, cut=15)
w = csv.writer(sys.stdout, lineterminator="\n")
w.writerow(["panel", "arm", "count", "reference_price", "frame", "price",
            "delta", "wins", "losses", "ties", "worst_name", "worst_n", "worst_delta"])
for group, rows in groups.items():
    for arm in ("backoff", "mix"):
        def diff(r):
            return int(r[arm + "_price"]) - int(r["reference_price"])

        reference = sum(int(r["reference_price"]) for r in rows)
        emitted = sum(int(r[arm + "_rc"]) for r in rows)
        price = sum(int(r[arm + "_price"]) for r in rows)
        worst = max(rows, key=diff)
        count = Counter((diff(r) > 0) - (diff(r) < 0) for r in rows)
        w.writerow([group, arm, len(rows), reference, emitted, price,
                    price - reference, count[-1], count[1], count[0],
                    worst["name"], worst["n"], diff(worst)])

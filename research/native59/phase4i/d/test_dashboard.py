"""Synthetic dashboard invariants. No codec runs, corpora or timing."""
# SPDX-License-Identifier: Apache-2.0
import base64
import csv
import gzip
import json
from pathlib import Path
import tempfile
import unittest

import dashboard as d


def sample():
    m = dict(id="one", split="demo", key="synthetic", category=1, kind="test",
             system="M", level=9, t=4, mode="plain", path="buffer", cap=1500,
             memory=1 << 30, device="example", n=1024, source="a"*64)
    o = dict(id="one", status="ok", reason="", size=510, wire="b"*64, restored=m["source"],
             workers=None, blocks=[
                 dict(codec="12", flag=0, raw=512, leaves=["18", "18"], nested=[]),
                 dict(codec="18", flag=1, raw=512, leaves=[], nested=[])],
             calls=[dict(codec="18", size=0, raw=512), dict(codec="18", size=201, raw=512),
                    dict(codec="7", size=300, raw=512, outcome="rejected"),
                    dict(codec="31", size=0, raw=512, outcome="bypassed")],
             eligible=["18","7"], alternatives=[
                 dict(arm="p", size=500, wire="c"*64, restored=m["source"]),
                 dict(arm="q", size=540, wire="d"*64, restored=m["source"])])
    return m, o


def dump(path, rows):
    path.write_text("".join(json.dumps(r)+"\n" for r in rows), encoding="utf-8")
    return path


def csv_rows(path):
    with path.open(encoding="utf-8") as src:
        return list(csv.DictReader(src))


def embedded(path):
    html = path.read_text(encoding="utf-8")
    p = html.split('id="data">', 1)[1].split("</script>", 1)[0]
    return json.loads(p if p.startswith("[") else gzip.decompress(base64.b64decode(p)))


class TestDashboard(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name)
        self.m, self.o = sample()

    def files(self, plans, obs):
        return dump(self.out / "plan.jsonl", plans), dump(self.out / "obs.jsonl", obs)

    def test_empty_rc(self):
        m, o = sample()
        m.update(n=0, system="R")
        o.update(blocks=[dict(codec="0", flag=0, raw=0, leaves=[], nested=[])],
                 size=52, calls=[], alternatives=[])
        d.check_observation(m, o)
        for bad in (dict(o, size=53), dict(o, blocks=o["blocks"]*2),
                    dict(o, blocks=[dict(o["blocks"][0], codec="18")])):
            with self.assertRaises(ValueError):
                d.check_observation(m, bad)
        with self.assertRaises(ValueError):
            d.check_observation(dict(m, system="M"), o)

    def test_coverage(self):
        m, o = self.m, self.o
        o["bypassed"] = ["52"]
        pending = dict(m, key="</script>", id="pending")
        failed = dict(m, key="failed", id="failed")
        failure = dict(o, id="failed", status="failed", reason="lost", alternatives=[])
        paths = self.files([m,pending,failed], [o,failure])
        d.render(*paths, self.out)
        rows = csv_rows(self.out / "cells.csv")
        self.assertEqual([r["status"] for r in rows], ["ok", "pending", "failed"])
        self.assertEqual((rows[1]["raw_line"], rows[2]["auto_B"]), ("", ""))
        self.assertEqual(rows[0]["regret_B"], "10")
        self.assertEqual(rows[0]["regret_pct_best"], "2.0")
        self.assertEqual(rows[0]["cause"], "unknown")
        self.assertEqual(rows[0]["workers"], "")
        routes = {r["route"]: r for r in csv_rows(self.out / "routes.csv")}
        self.assertEqual(routes["18"]["graph_leaves"], "2")
        self.assertEqual(routes["18"]["selected_pct"], "50.0")
        self.assertEqual(routes["18"]["calls"], "2")
        self.assertEqual(routes["18"]["declined"], "1")
        self.assertEqual(routes["7"]["rejected"], "1")
        self.assertEqual(routes["31"]["calls"], "")
        self.assertEqual(routes["52"]["bypassed"], "1")
        self.assertEqual(routes["p"]["missed_files"], "1")
        self.assertEqual(sum(int(v["selected_bytes"] or "0") for k,v in routes.items() if "/t" not in k), m["n"])
        self.assertEqual(embedded(self.out / "index.html")[1][1][2], pending)

    def test_empty_and_missing_alternative(self):
        m, o = self.m, self.o
        m.update(n=0)
        o.update(alternatives=[], blocks=[], calls=[], eligible=[])
        row, metrics, _, _ = next(d.join(*self.files([m], [o])))
        self.assertEqual(row["comparison"], "unknown")
        self.assertNotIn("regret_B", row)
        self.assertFalse(metrics)

    def test_best_is_automatic(self):
        m, o = self.m, self.o
        for n,label in ((499,"smaller"),(500,"tied")):
            o["size"] = n
            result = d.compare(o)
            self.assertEqual((result["regret_B"], result["comparison"]), (0,label))

    def test_invalid_join(self):
        m, o = self.m, self.o
        for plans, obs in (([m,m],[]), ([m,dict(m,id="clone")],[]), ([m],[o,o]), ([m],[dict(o,id="other")])):
            with self.assertRaises(ValueError):
                list(d.join(*self.files(plans, obs)))

    def test_bad_observations(self):
        m, o = self.m, self.o
        for plan, obs in (
                (m,dict(o, restored="b"*64)), (m,dict(o, wire="bad")),
                (dict(m,system="R",mode="rebuild"),o),
                (m,dict(o, blocks=[dict(o["blocks"][0], codec="31", raw=m["n"])])),
                (m,dict(o, blocks=[dict(o["blocks"][1], codec="53", flag=0, raw=m["n"])])),
                (m,dict(o, blocks=o["blocks"][:1])),
                (m,dict(o, calls=[dict(o["calls"][1],outcome="declined")])),
                (m,dict(o, alternatives=[dict(o["alternatives"][0],cap=100)])),
                (m,dict(o, alternatives=[dict(o["alternatives"][0],eligible=False)])),
                (m,dict(o, alternatives=[dict(o["alternatives"][0],size=0)]))):
            with self.assertRaises(ValueError):
                list(d.join(*self.files([plan], [obs])))

    def test_gzip(self):
        m, o = self.m, self.o
        m.update(key="x"*800000)
        paths = self.files([m], [o])
        d.render(*paths, self.out)
        self.assertEqual(embedded(self.out / "index.html")[1][0][3], o)

    def test_thresholds(self):
        self.assertEqual([d.bucket(n) for n in (4095,4096,(1<<20)-1,1<<20,64<<20,(64<<20)+1)],
                         ["S0","S1","S1","S2","S2","S3"])


if __name__ == "__main__":
    report = unittest.TestResult()
    unittest.defaultTestLoader.loadTestsFromTestCase(TestDashboard).run(report)
    if not report.wasSuccessful():
        raise RuntimeError(report.failures,report.errors)
    print(report.testsRun, "dashboard tests passed")

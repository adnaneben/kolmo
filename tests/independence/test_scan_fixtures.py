#!/usr/bin/env python3
"""Run with python3 tests/independence/test_scan_fixtures.py from any directory."""
from pathlib import Path
import subprocess
import sys
import unittest

import scan_fixtures as scanner

ROOT = Path(__file__).resolve().parents[2]


class FixtureInventory(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        lines = subprocess.check_output(
            [sys.executable, "-B", "tests/independence/scan_fixtures.py"], cwd=ROOT, text=True
        ).splitlines()
        cls.rows = lines[:-1]

    def test_rebuild(self):
        for name in ("t1", "t2"):
            path = f"fuzz/corpus/srbframe/{name}.9e.kolmo"
            self.assertIn(f"{path}: 1 x codec 18 nested block", self.rows)
            self.assertFalse(any(row.startswith(f"fuzz/corpus/srbframe/{name}.Ue.kolmo:") for row in self.rows))

    def test_prior_inventory(self):
        # BASELINE §8.2. Keep the original 44 hits and allow new fixtures.
        for directory, kind, names in [
            ("tests/v12", "block", "doc.json.max log.log.max reads.fastq.max table.csv.max text.txt.max"),
            ("tests/v12", "graph leaf", "pic.ppm.max"),
            ("tests/v12/r0.0.2", "block",
             "bigprog-x86_64.L9 bundle.tar.L9 events.jsonl.L8 events.jsonl.L9 genome.fa.L8 genome.fa.L9 "
             "gray12.pgm.L9 gray16.pgm.L8 minified.json.L8 minified.json.L9 prog-arm64.L8 prog-x86_64.L8 "
             "reads.fastq.L8 reads.fastq.L9 records.bin.L8 service.log.L8 stamps.i64.L8 table.csv.L8 "
             "text.txt.L8 text.txt.L9 zeros.bin.L8 zeros.bin.L9 zeros.bin.LU"),
            ("tests/v12/r0.0.2", "graph leaf", "gray.pgm.L8 gray.pgm.L9 gray.pgm.LU"),
            ("tests/v12/r0.0.2", "nested block", "clip.y4m.L8 clip.y4m.L9"),
            ("fuzz/corpus/v12", "block",
             "fastq.max fastq.max1 image.max1 jsonl.max1 log.max1 table.max1 text.max text.max1 zeros.max1"),
            ("fuzz/corpus/v12", "nested block", "video.max1"),
        ]:
            for name in names.split():
                self.assertIn(f"{directory}/{name}.kolmo: 1 x codec 18 {kind}", self.rows)

    def test_wrapper_boundaries(self):
        # Structural probes only. Reuse real children without claiming a valid layout or CRC.
        outer = (ROOT / "fuzz/corpus/srbframe/t1.9e.kolmo").read_bytes()
        child = outer[52:]

        def walk(codec, body):
            wrapper = bytearray(outer[:52])
            wrapper[44] = codec
            wrapper[36:40] = (len(body) + 4).to_bytes(4, "little")
            hits = []
            scanner.scan_frame(wrapper + body, hits)
            return [h[:2] for h in hits]

        for codec in (20, 53, 54, 57, 58):
            self.assertEqual(walk(codec, child), [("nested block", 18)])
        second = bytearray(child)
        second[44] = 5
        self.assertEqual(walk(54, child + second), [("nested block", 18), ("nested block", 5)])
        for codec, body in [(54, child * 25), (58, child * 2), (58, outer), (58, child[:-1])]:
            with self.assertRaises((scanner.R.Corrupt, scanner.F.Bad)):
                walk(codec, body)


if __name__ == "__main__":
    unittest.main()

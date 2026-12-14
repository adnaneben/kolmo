# SPDX-License-Identifier: Apache-2.0
"""Tiny synthetic index records exercise the walker, not the production decoder."""
from contextlib import redirect_stdout
import io
from struct import pack
import unittest

from audit import MIRRORS, PIN, inventory, read, tree
from fixtures import scan
from packages import inspect


def block(codec, body=b"", flag=0):
    header = b"CZN1\x0c" + bytes(15) + pack("<I", 1) + bytes(8)
    entry = pack("<IIIBBxx", 1, len(body) + 4, 0, codec, flag)
    return header + entry + bytes(4) + body


class FixtureTests(unittest.TestCase):
    def test_all_wrappers(self):
        child = block(18)
        for codec, flag, name in [(20, 0, "video"), (20, 15, "pdf"), (53, 0, "sqlite"),
                                  (54, 0, "font"), (57, 0, "columnar"), (58, 0, "rebuild")]:
            count = 2 if codec == 54 else 1
            observed = scan(block(codec, child * count, flag))
            self.assertEqual(observed[name + "/block", 18], count)
        with self.assertRaises(ValueError):
            scan(block(58, child * 2))

    def test_graph_plane_and_zero_runs(self):
        runs = bytes([0, 18, 0, 0, 5, 0])
        planes = bytes([2, 18, 0, 23, len(runs)]) + runs
        graph = b"G\x01" + bytes([0, 1, 0, 21, 2, len(planes)]) + planes
        hits = scan(block(12, graph))
        self.assertEqual(hits["leaf/plane", 18], 1)
        self.assertEqual(hits["leaf/plane/runs", 18], 1)
        self.assertEqual(hits["leaf/plane/literals", 5], 1)

    def test_column_directory_and_extension(self):
        directory = pack("<IH", 2, 2) + b"".join(pack("<BIII", c, 1, 1, 0) for c in (0, 18))
        section = b"IDX1" + pack("<Q", 3) + b"xyz" + bytes(4)
        trailer = b"KEXT" + pack("<IIQI", 1, 1, len(section), 0)
        payload = block(18, directory + b"xx", 13) + section + trailer
        self.assertEqual(scan(payload)["segment", 18], 1)
        with self.assertRaises(ValueError):
            scan(payload[:-1])

    def test_stream_and_concatenation(self):
        child = block(5)
        stream = b"CZNS\x01" + bytes(7) + pack("<Q", len(child)) + child + bytes(8)
        self.assertEqual(scan(stream + child + stream)["block", 5], 3)
        for invalid in (b"", stream[:-1], child[:-1], stream + b"extra"):
            with self.assertRaises(ValueError):
                scan(invalid)


class PackageTests(unittest.TestCase):
    def test_archive_comparison(self):
        expected = {"algo/lzp.c": b"x", "algo/qlfc.c": b"y", "missing": b"z"}
        sample = [("pkg/native/src/algo/lzp.c", b"x"), ("pkg/native/src/algo/qlfc.c", b"changed"),
                  ("pkg/native/src/extra", b"z"), ("pkg/x.o", b"kolmo_sais"), ("pkg/src/lib.rs", b"")]
        counts = inspect(sample, "native/src/", expected)
        for key in ("source_same", "source_changed", "source_missing", "source_extra", "binary_marker"):
            self.assertEqual(counts[key], 1, key)
        self.assertEqual(counts["review_src"], 2)
        with self.assertRaises(ValueError):
            inspect(sample * 2, "native/src/", expected)
        wheel = inspect([("native/src/algo/lzp.c", b"x")], None, {})
        self.assertEqual(wheel["review_src"], 1)


class PinnedTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        _, cls.blobs = tree(PIN)

    def test_two_rebuilds(self):
        paths = [f"fuzz/corpus/srbframe/t{i}.9e.kolmo" for i in (1, 2)]
        for data in read(self.blobs, paths).values():
            self.assertEqual((data[44], data[52:57], data[96]), (58, b"CZN1\x0c", 18))
            self.assertEqual(scan(data)["rebuild/block", 18], 1)

    def test_mirror_drift(self):
        for prefix in MIRRORS:
            for how in ("extra", "missing", "changed"):
                bad = self.blobs.copy()
                if how == "missing":
                    del bad[prefix + "algo/kbz2.c"]
                else:
                    bad[prefix + ("other" if how == "extra" else "algo/kbz2.c")] = "changed"
                with redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, "mismatches"):
                    inventory(bad)


if __name__ == "__main__":
    unittest.main()

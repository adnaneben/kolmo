"""Untimed single-thread development panel. Run with assertions enabled."""
import csv
import ctypes as c
import hashlib
import subprocess
import sys
from pathlib import Path

if not __debug__:
    raise RuntimeError("Assertions required")
libc = c.CDLL(None)
if sys.platform == "darwin":
    assert libc.pthread_set_qos_class_self_np(9, 0) == 0
    assert libc.qos_class_self() == 9
base = c.CDLL("./tmp/baseline.so")
native = c.CDLL("./tmp/model.so")
base.indep_make_input.restype = c.c_void_p
base.indep_fnv.restype = c.c_uint64
for name in ("m4_encode_heap", "m4_decode_heap", "m4_bound", "m4_pack", "m4_pack_variant"):
    getattr(native, name).restype = c.c_size_t
root = Path("../../../..")
fixtures = "tests/v12/r0.0.2/in/"
pinned = "8e2d15029a09eebb9060f473a774c944774304c8"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def cases():
    with open("../../phase4b/evidence/final.csv") as prev:
        for row in csv.DictReader(prev):
            panel, name = row["panel"], row["name"]
            if panel == "synthetic":
                n = c.c_int()
                ptr = base.indep_make_input(name.encode(), c.byref(n))
                assert ptr
                data = c.string_at(ptr, n.value)
                libc.free(c.c_void_p(ptr))
            elif panel == "archive":
                data = subprocess.check_output(
                    ["git", "archive", "--format=tar", pinned, "src"], cwd=root)
            else:
                data = (root / name).read_bytes()
            assert len(data) == int(row["n"])
            assert base.indep_fnv(data, len(data)) == int(row["fnv"], 16)
            yield panel, name, data, row
    for name in ["prog-x86_64", "prog-arm64", "text.txt", "service.log", "random.bin"]:
        yield "extra", fixtures + name, (root / fixtures / name).read_bytes(), None
    for name in ["FORMAT.md", "src/cli/cli.c", fixtures + "code.x86",
                 fixtures + "bigprog-arm64", fixtures + "mixed.bin"]:
        for size in (1024, 3072, 16384):
            yield "cut", name, (root / name).read_bytes()[:size], None


def compare(data, mode):
    n = len(data)
    restored = c.create_string_buffer(n)
    if mode == "reference":
        cap = 2 * n + 1024
        wire = c.create_string_buffer(cap)
        z = base.reference_write(data, n, wire, cap)
        if z == -3:
            return [z, n, "decline", "", ""]
        assert 0 < z <= cap
        assert not base.reference_read(wire, z, restored, n)
        kind = "default"
    else:
        cap = native.m4_bound(n)
        wire = c.create_string_buffer(cap)
        if mode == "mix":
            z = native.m4_pack(data, n, wire, cap)
        else:
            z = native.m4_pack_variant(data, n, wire, cap, 1)
        assert 0 < z <= cap
        assert not native.m4_unpack(wire, z, restored, n)
        kind = ("raw", "backoff", "mix")[wire.raw[7] >> 6]
        assert kind in (mode, "raw")
    assert data == restored.raw and sha(data) == sha(restored.raw)
    return [z, min(n, z), kind, sha(wire.raw[:z]), sha(restored.raw)]


modes = ("reference", "backoff", "mix")
columns = ("rc", "price", "method", "wire_sha256", "restore_sha256")
writer = csv.writer(sys.stdout, lineterminator="\n")
writer.writerow(["panel", "name", "n", "sha256", "encode_heap", "decode_heap",
                 "b4_predict_price"] + [mode + "_" + key for mode in modes for key in columns])
for panel, name, raw, old in cases():
    n = len(raw)
    row = [panel, name, n, sha(raw), native.m4_encode_heap(n), native.m4_decode_heap(n),
           old["predict"] if old else ""]
    for mode in modes:
        result = compare(raw, mode)
        if old and mode == "reference":
            assert result[:2] == [int(old["c18_rc"]), int(old["c18"])]
        row.extend(result)
    writer.writerow(row)
    sys.stdout.flush()

# SPDX-License-Identifier: Apache-2.0
"""Fresh, deterministic development panel. One binary per invocation."""
import csv
import hashlib
import os
from pathlib import Path
import subprocess
import sys

if not __debug__:
    raise RuntimeError("Assertions required")

d = Path(sys.argv[1])
raw, wire, back = (d / x for x in ("raw", "wire", "back"))
os.environ["H_RESTORED"] = str(back)
models = ("H", "compact", "sparse")
counts = ["model_heap", "scatter", "features", "dot_terms", "steps", "tag_changes",
          "cold_pages", "bits", "observes"]


def corpus():
    def stream(name, n):
        return hashlib.shake_256(("4g-h-dev/" + name).encode()).digest(n)

    def alphabet(name, n, symbols):
        return bytes(symbols[v % len(symbols)] for v in stream(name, n))

    yield "tiny", b"m4:2026"
    yield "spaces", alphabet("spaces", 4096, b"abcdefghijklmnopqrstuvwxyz      ")
    yield "drift", bytes((i // 9 + (i // 101) * 2) % 256 for i in range(16386))
    yield "noise", stream("noise", 32771)
    yield "ascii", alphabet("ascii", 16385, bytes(range(32, 127)) + b"    ")
    yield "log", b"".join(
        b"job=%05d  region=%c  sample=%s\n" %
        (i, 65 + i % 26, stream(str(i), 7).hex().encode()) for i in range(1691))
    yield "padded", alphabet("padded", 131073, b"ABCDxyz_0987654321,=:   abcdefghijklmno" + bytes(14))
    yield "tokens", alphabet("tokens", 262145, b"etaoin shrdlu \tabcdefghijklmnopqrstuvwxyz   ")


def run(*args):
    back.unlink(missing_ok=True)
    p = subprocess.run(args, capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError((args, p.returncode, p.stderr))
    return p.stdout.split(), p.stderr.strip()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def verify(x):
    y = back.read_bytes()
    assert x == y and digest(x) == digest(y)
    return digest(y)


def panel(name, x):
    n = len(x)
    raw.write_bytes(x)
    baseline = {}
    for t in ("1", "2", "4", "10"):
        prices = {}
        for arm in ("A", "A2", *models, "no_mix", "main", "c18"):
            info = []
            wire.unlink(missing_ok=True)
            prefix = [name, n, digest(x), t, arm, 2*n + 1024]
            if arm in ("main", "c18"):
                (cap, size), err = run(d / "control", arm, t, raw, wire)
                assert not err and int(cap) == 2*n + 1024
                if size == "decline":
                    assert arm == "c18" and not back.exists() and not wire.exists()
                    if t == "1":
                        baseline[arm] = None
                    assert baseline[arm] is None
                    writer.writerow(prefix + ["decline"] + [""] * 10 +
                                    [""] * len(counts))
                    continue
                route = [""] * 7
                z = int(size)
            else:
                exe = d / arm if arm in ("A", "A2") else d / (arm if arm in models else "H") / "plain"
                method = "4" if arm in ("A", "A2") else ("off" if arm == "no_mix" else "safe")
                fields, err = run(exe, method, t, raw, wire)
                assert not err
                _, proposal, emitted, size, enc, dec, reason, sample, probes = fields
                route = [proposal, emitted, enc, dec, reason, sample, probes]
                z = int(size)
            restored = verify(x)
            frame = wire.read_bytes()
            assert len(frame) == z <= 2*n + 1024
            if t == "1":
                baseline[arm] = frame
            assert frame == baseline[arm], (name, arm, t)
            prices[arm] = z
            if arm == "A2":
                assert frame == baseline["A"]
            if arm in models:
                assert frame == baseline["H"]
                # Unmodified reader + independent counter build, against same bytes.
                read, err = run(d / "p4x/full", "read", t, raw, wire)
                assert not err and int(read[3]) == z
                observed, err = run(d / arm / "count", "read", t, raw, wire)
                assert observed == read or (observed[:5] == read[:5] and emitted == "6")
                assert observed[5] == dec and verify(x) == restored
                if emitted == "6":
                    info = list(map(int, err.split()))
                    heap, hashes, features, terms, steps, clears, cold, bits, obs = info
                    assert heap == int(dec) == int(enc)
                    assert hashes == (21*n - 5 if arm == "H" else 13*n - 5 + 4352)
                    assert features == 80*n - (4*cold if arm == "sparse" else 0)
                    assert terms == steps == features + bits and bits == 8*n and obs == 80*n
                    if arm == "H":
                        original = info
                    else:
                        assert original[5:] == info[5:] and original[0] > heap
                else:
                    assert not err
            writer.writerow(prefix + ["ok", z, digest(frame), restored] + route +
                            (info or [""] * len(counts)))
        assert prices["A"] == prices["A2"] and prices["H"] == prices["compact"] == prices["sparse"]


writer = csv.writer(sys.stdout, lineterminator="\n")
writer.writerow(["case", "raw", "raw_sha256", "threads", "arm", "capacity", "status",
                 "bytes", "wire_sha256", "decoded_sha256", "proposal", "emitted", "encoder_heap",
                 "decoder_heap", "reason", "sample", "probes", *counts])
for case, data in corpus():
    panel(case, data)

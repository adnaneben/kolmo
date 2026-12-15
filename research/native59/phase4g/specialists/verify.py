"""Untimed paired whole-frame checks. Run under guard, from repo root."""
import csv
import hashlib
import io
import os
import subprocess
import sys
from pathlib import Path
from cases import generate

if not __debug__:
    raise SystemExit("verification requires assertions")
work = Path(sys.argv[1]).resolve()
arm = sys.argv[2]
threads_for = {"traced": (1, 2), "workers": (4, 10), "checked": (1,)}
assert arm in threads_for
exe = "checked" if arm == "checked" else "traced"
os.environ["UBSAN_OPTIONS"] = "halt_on_error=1"
os.environ["ASAN_OPTIONS"] = "halt_on_error=1"
mib = 1 << 20
src, frame, decoded = [work / name for name in ("input", "frame", "out")]


def sha(b):
    return hashlib.sha256(b).hexdigest()


def encode(exe, skip, params):
    raw = subprocess.check_output([work / exe, str(skip), src, frame, *map(str, params)])
    data = io.BytesIO(raw)
    trials = {}
    while True:
        fields = data.readline().split()
        if fields[0] == b"end":
            z = int(fields[1])
            assert not data.read()
            b = frame.read_bytes() if z > 0 else b""
            assert len(b) == max(0, z)
            return (z, b), trials
        mode, cut, limit, size, z = map(int, fields)
        assert (mode, cut) not in trials and (z > 0 or z == -12)
        inner = data.read(max(0, z))
        assert len(inner) == max(0, z)
        trials[mode, cut] = (limit, size, z, inner)


def check(name, b, count, level=10, rebuild=1, limit=1280*mib, dst=0, fd=0, err=0):
    src.write_bytes(b)
    previous = None
    for threads in threads_for[arm]:
        params = level, rebuild, limit, threads, dst, fd
        stock, empty = encode("stock", 0, params)
        ref, all_cuts = encode(exe, 0, params)
        changed, cuts = encode(exe, 1, params)
        assert stock == ref == changed and not empty
        assert previous is None or previous == stock
        previous = stock
        z, output = stock
        assert (z == err if err else z > 0), (name, z, err)
        assert len(cuts) == count and len(all_cuts) == (6 if count else 0), (name, cuts.keys())
        mem = code = recovery = ""
        if z > 0:
            mem = int(subprocess.check_output([work / "stock", "read", src, frame, str(limit), str(threads), decoded]))
            assert decoded.read_bytes() == b
            code, recovery = output[44], sha(decoded.read_bytes())
        unequal = 0
        for key, trial in all_cuts.items():
            mode, cut = key
            same = trial == all_cuts[mode, 0]
            if not same:
                unequal += 1
            if key not in cuts:
                assert cut == 1 and same
            else:
                assert trial == cuts[key]
            cap, size, result, inner = trial
            nested.writerow([name, threads, mode, cut, cap, size, result, int(key in cuts), sha(inner) if inner else ""])
        whole.writerow([name, *params, len(b), len(all_cuts), len(cuts), unequal, z, code, mem,
                        sha(b), sha(output) if output else "", recovery])
    print(name, len(b), z, code, len(all_cuts), len(cuts), unequal, flush=True)
    return z


with (work / (arm + ".csv")).open("w") as w, (work / (arm + "-nested.csv")).open("w") as n:
    whole = csv.writer(w, lineterminator="\n")
    nested = csv.writer(n, lineterminator="\n")
    whole.writerow("case level rebuild limit T dst fd n baseline_trials candidate_trials differing_pairs frame_or_error first_codec declared input_sha256 shared_frame_sha256 decoded_sha256".split())
    nested.writerow("case T mode cut nested_limit layout_bytes bytes_or_error retained frame_sha256".split())
    for name, b, count in generate(work):
        if arm == "workers" and name not in {"snappy", "pair65535", "pair65536", "plain"}:
            continue
        if arm == "checked" and name not in {"snappy", "batches", "plain", "marked", "bad_footer", "bad_magic", "tiny63", "tiny64"}:
            continue
        z = check(name, b, count)
        if name == "snappy" and arm == "traced":
            check("descriptor", b, count, fd=1)
            check("plain_U", b, 0, rebuild=0)
            check("level9e", b, 0, level=9)
            check("below_floor", b, 0, limit=256*mib-1, err=-12)
            check("at_floor", b, count, limit=256*mib)
            check("under_max", b, count, limit=512*mib)
            check("auto", b, count, limit=0)
            check("exact_dst", b, count, dst=z)
            check("short_dst", b, count, dst=z-1, err=-3)

if arm in ("workers", "checked"):
    for suffix, thread_index in ((".csv", 4), ("-nested.csv", 1)):
        rows = (work / (arm + suffix)).read_text().splitlines()
        reference = set((work / ("traced" + suffix)).read_text().splitlines())
        assert len(rows) > 1 and rows[0] in reference
        for row in rows[1:]:
            fields = row.split(",")
            fields[thread_index] = "1"
            assert ",".join(fields) in reference, row

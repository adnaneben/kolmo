"""No timers, no external corpus. Run from the guarded recipe in README.md."""
import csv
import ctypes as ct
import hashlib
import itertools
import json
import os
from pathlib import Path
import platform
import random
import subprocess
import sys
from collections import Counter
from functools import lru_cache

from ref import decode


ROOT = Path(__file__).resolve().parent
OUT = Path(sys.argv[1]).resolve()
assert OUT != ROOT and OUT.is_dir() and __debug__
SEED = 0xe40a
CC = os.environ.get("CC", "cc")
arms = dict(default=[], local=["LOCAL"], plain=["PLAIN"],
            once=["ONCE"], once_plain=["ONCE", "PLAIN"])
manifest = {}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def build(label, defs, test=False):
    binary = OUT / (label + ".so")
    flags = ["-std=c11", "-O0" if test else "-O3", "-fPIC", "-shared",
             "-Wall", "-Wextra", "-Werror", "-pedantic"]
    cmd = [CC] + flags + ["-DH4E_" + d for d in defs]
    cmd += ["probe.c" if test else "e.c", "-o", str(binary)]
    subprocess.run(cmd, check=True, cwd=ROOT)
    manifest[label] = dict(command=cmd[:-1]+["$OUT/"+binary.name],
                           binary=sha(binary.read_bytes()))
    lib = ct.CDLL(str(binary))
    lib.h4e_enc.restype = ct.c_size_t
    lib.h4e_enc.argtypes = lib.h4e_dec.argtypes = [
        ct.c_void_p, ct.c_size_t, ct.c_void_p, ct.c_size_t]
    return lib


def prices(x):
    return (x, 0) if x < 8 else (x.bit_length() + 4, x.bit_length() - 1)


def objective(p, result):
    """Whole legal prefix graph with 2 recent distances and unpruned edges."""
    imprecise, mode = result[:2]
    oc, dc, lc = result[2:44], result[44:74], result[74:330]
    n = len(p)

    def cost(i, a, b, d, length):
        cl, extras = prices(length - 1 - int(d > 0))
        if d:
            check = p[i:i+length] == p[i-d:i-d+length]
            assert check and d <= i and length >= 2
            k = 0 if d == a else 1 if d == b else d.bit_length()+1
            return oc[21+cl]+extras+dc[k]+max(k-2, 0), d, b if d == a else a
        stride = (0, a, 1, 4)[mode]
        charge = oc[cl]+extras
        for pos in range(i, i+length):
            pred = p[pos-stride] if 0 < stride <= pos else 0
            charge += lc[(p[pos]-pred) % 256]
        return charge, a, b

    @lru_cache(None)
    def solve(i, a, b):
        if i == n:
            return 0
        best = 10**9
        for d in range(i+1):
            for length in range(2 if d else 1, n-i+1):
                if d and p[i:i+length] != p[i-d:i-d+length]:
                    break
                edge, aa, bb = cost(i, a, b, d, length)
                best = min(best, edge + solve(i+length, aa, bb))
        return best

    i, a, b, charge = 0, 1, 4, 0
    for j in range(result[330]):
        d, length = result[331+2*j:333+2*j]
        edge, a, b = cost(i, a, b, d, length)
        i += length
        charge += edge
    assert i == n and charge == imprecise
    exact = solve(0, 1, 4)
    assert exact <= charge
    return exact, charge


def oracle(portable):
    r = random.Random(SEED)
    corpus = [bytes(word) for n in range(1, 11)
              for word in itertools.product(range(2), repeat=n)]
    corpus += [bytes(r.randrange(2) for _ in range(r.randrange(11, 17)))
               for _ in range(128)]
    result = (ct.c_uint32 * 400)()
    with (OUT/"oracle.csv").open("w", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["word", "fixed_exact", "fixed_E", "pilot_exact", "pilot_E"])
        for p in corpus:
            row = ["".join(map(str, p))]
            for pilot in (0, 1):
                assert portable.h4e_probe(p, len(p), pilot, result)
                row.extend(objective(p, result))
            writer.writerow(row)


def generated():
    r = random.Random(SEED)
    yield "empty", b""
    yield "one", b"k"
    for n in (18, 24, 25, 4095, 4096, 65535, 65536, 65537):
        yield "run-"+str(n), bytes(n)
    records = b"".join(
        f"{i:06d},sensor-{i%67:02d},{r.randrange(40):03d},{i%7:02d}\n".encode()
        for i in range(1250))
    yield "records", records
    yield "drift", bytes((i//19 + r.randrange(4)) % 256 for i in range(24576))
    yield "stride4", b"".join((i*i).to_bytes(4, "little") for i in range(6000))
    yield "mixed", records + r.randbytes(24011) + bytes(2023) + records[::-1]
    yield "skew", bytes(r.choices(range(4), weights=(71, 14, 10, 5), k=19337))
    yield "prefix", b"".join(b"n"*67 + r.randbytes(5) for _ in range(614))
    yield "period", (b"aaaabbaababbabba"*4400)[:65537]
    yield "uniform", r.randbytes(65537)
    for offset in (131087, 220569):
        remote = r.randbytes(offset)
        yield "far-"+str(offset), remote + remote[:92001] + r.randbytes(331)
    x = r.randbytes(177038)
    noisy = bytearray(x[:89007])
    for i in range(0, len(noisy), 79):
        noisy[i] ^= 0x27
    yield "far-edits", x + noisy


def trial(lib, portable, name, arm, p):
    n, cap = len(p), 2*len(p)+4096
    dest = ct.create_string_buffer(b"!"*cap, cap)
    z = lib.h4e_enc(p, n, dest, cap)
    row = dict(case=name, arm=arm, n=n, stored_or_payload=z or n, accepted=bool(z),
               input=sha(p))
    if not z:
        assert dest.raw == b"!"*cap
        return row
    q = dest.raw[:z]
    costs, events = {}, []
    expected = decode(q, n, costs, events)
    assert len(q) < n and expected == p and sum(costs.values()) == 8*z
    for reader in (lib, portable):
        out = ct.create_string_buffer(n)
        assert not reader.h4e_dec(q, z, out, n) and out.raw == expected
    row.update(payload=sha(q), restored=sha(out.raw), scalar=sha(expected),
               bits=costs, repeats=sum(int(0 <= k < 2) for _, _, _, k in events),
               modes=sorted({r for r, _, _, _ in events}),
               distance_counts=dict(Counter(d.bit_length() for _, _, d, _ in events if d)),
               length_counts=dict(Counter(l.bit_length() for _, l, d, _ in events if d)))
    if arm == "default":
        check = ct.create_string_buffer(z)
        assert portable.h4e_enc(p, n, check, z) == z and check.raw == q
        assert not lib.h4e_enc(p, n, check, z-1) and check.raw == q
    return row


def mutations(lib):
    totals = Counter()
    for name, p in generated():
        if name not in ("run-4096", "prefix", "skew"):
            continue
        dest = ct.create_string_buffer(2*len(p)+4096)
        z = lib.h4e_enc(p, len(p), dest, len(dest))
        assert z
        original = dest.raw[:z]
        r = random.Random(SEED)
        for bit in range(min(120, z*8)):
            pos = bit if bit < 72 else r.randrange(z*8)
            q = bytearray(original)
            q[pos//8] ^= 1 << (pos % 8)
            q = bytes(q)
            out = ct.create_string_buffer(len(p))
            bad = lib.h4e_dec(q, z, out, len(p))
            try:
                check = decode(q, len(p))
            except ValueError:
                assert bad and not any(out.raw)
                totals["refused"] += 1
            else:
                assert not bad and out.raw == check
                totals["legal_unchanged" if p == check else "legal_changed"] += 1
    return totals


def main():
    portable = build("portable", [], True)
    if sys.argv[2] == "oracle":
        oracle(portable)
    else:
        assert sys.argv[2] == "screen"
        libs = {k: build(k,v) for k,v in arms.items()}
        with (OUT/"screen.jsonl").open("w") as f:
            for name,p in generated():
                for k,lib in libs.items():
                    row = trial(lib, portable, name, k, p)
                    print(json.dumps(row, sort_keys=True, separators=(",", ":")), file=f)
        manifest["mutation"] = mutations(libs["default"])
    manifest["compiler"] = subprocess.check_output([CC, "--version"], text=True)
    manifest["machine"] = platform.system()+"/"+platform.machine()
    manifest["python"] = platform.python_version()
    manifest["work_bytes"] = portable.work_bytes()
    manifest["seed"] = SEED
    manifest["source"] = {f:sha((ROOT/f).read_bytes()) for f in
                          ("e.c","build.sh","probe.c","ref.py","check.py","san.c")}
    suffix = ".jsonl" if sys.argv[2]=="screen" else ".csv"
    manifest["rows_sha256"] = sha((OUT/(sys.argv[2]+suffix)).read_bytes())
    (OUT/(sys.argv[2]+".json")).write_text(json.dumps(manifest, indent=2, sort_keys=True)+"\n")


if __name__ == "__main__":
    main()

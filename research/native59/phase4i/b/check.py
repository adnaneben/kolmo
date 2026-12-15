"""Reproduce B's public development checks. Run serialized under the project guard."""
import csv
import ctypes as ct
from functools import lru_cache
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys

from cases import words, payloads

HERE = Path(__file__).resolve().parent
E = HERE.parents[1] / "phase4h/e"
sys.path.insert(0, str(E))
from ref import decode

OUT = Path(sys.argv[1]).resolve()
assert OUT.is_dir() and OUT != HERE and __debug__
DEPTHS = (0, 1, 8)
ARMS = ("E0", "E1", "E2")
OBJECTIVES = ("fixed", "pilot0", "sparse")
CC = os.environ.get("CC", "cc")
FLAGS = [CC, "-std=c11", "-Wall", "-Wextra", "-pedantic", "-Werror"]
SAN = ["-g", "-O1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
       "-fno-sanitize-recover=all"]
SOURCES = ("b.c", "cases.py", "check.py", "oracle.c", "index.c",
           "../../phase4h/e/e.c", "../../phase4h/e/san.c", "../../phase4h/e/ref.py")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def dump(path, data):
    path.write_text(json.dumps(data, sort_keys=True, indent=2) + "\n")


def build():
    report = {
        "compiler": subprocess.check_output([CC, "--version"], text=True),
        "machine": [platform.system(), platform.machine()],
        "python": platform.python_version(),
        "source": {s: sha((HERE/s).read_bytes()) for s in SOURCES},
        "commands": [], "binaries": {},
    }
    for arm, depth in zip(ARMS, DEPTHS):
        binary = OUT / (arm + ".so")
        cmd = FLAGS + ["-O3", "-shared", "-fPIC", f"-DI4B_DEPTH={depth}",
                       "oracle.c", "-o", str(binary)]
        subprocess.run(cmd, cwd=HERE, check=True)
        report["commands"].append(cmd[:-1]+["$OUT/"+binary.name])
        report["binaries"][arm] = sha(binary.read_bytes())
    report["work_bytes"] = {name: lib.b_work_size() for name, lib in libraries().items()}
    dump(OUT/"build.json", report)


def libraries():
    libs = {}
    for arm in ARMS:
        lib = ct.CDLL(str(OUT/(arm+".so")))
        lib.b_model_size.restype = lib.b_work_size.restype = ct.c_size_t
        lib.b_paths.argtypes = [ct.c_void_p, ct.c_uint32, ct.c_void_p, ct.c_void_p]
        lib.h4e_enc.restype = ct.c_size_t
        lib.h4e_dec.restype = ct.c_int
        lib.h4e_enc.argtypes = lib.h4e_dec.argtypes = [
            ct.c_void_p, ct.c_size_t, ct.c_void_p, ct.c_size_t]
        libs[arm] = lib
    assert len({lib.b_model_size() for lib in libs.values()}) == 1
    return libs


def c_paths(libs, p):
    pilot = ct.create_string_buffer(libs["E0"].b_model_size())
    paths = {model: [] for model in OBJECTIVES}
    models = {}
    for lib in libs.values():
        buf = (ct.c_uint32 * (3*(331+2*len(p))))()
        assert lib.b_paths(p, len(p), pilot, buf)
        at = 0
        for model in OBJECTIVES:
            price = buf[at]
            values = tuple(buf[at+1:at+330])
            assert models.setdefault(model, values) == values
            count = buf[at+330]
            assert 1 <= count <= len(p)
            at += 331
            path = [tuple(buf[j:j+2]) for j in range(at, at+count*2, 2)]
            paths[model].append((price, path))
            at += 2*count
    return models, paths


def candidate_table(p):
    """All legal edges (distance,length,rank). Rank 0 admits all baseline edges."""
    edges = []
    for i in range(len(p)):
        row = [(0, n, 0) for n in range(1, len(p)-i+1)]
        rank = 0
        for d in range(1, i+1):
            size = 0
            while i+size < len(p) and p[i+size] == p[i+size-d]:
                size += 1
            if size >= 2:
                rank += 1
                for n in range(2, size+1):
                    row.append((d, n, rank if size == 2 else 0))
        edges.append(row)
    return edges


def solve(p, edges, frozen, paths):
    """Relax the complete forward DAG plus three nested restrictions."""
    mode = frozen[0]
    op, dist, lit = frozen[1:43], frozen[43:73], frozen[73:]
    n = len(p)

    @lru_cache(None)
    def prefix(a):
        stride = (0, a, 1, 4)[mode]
        sums = [0]
        for j, symbol in enumerate(p):
            pred = p[j-stride] if 0 < stride <= j else 0
            sums.append(sums[-1] + lit[(symbol-pred) % 256])
        return sums

    def step(i, a, b, d, size, rank):
        x = size-1-int(d > 0)
        bits = x.bit_length()-1 if x >= 8 else 0
        c = bits+5 if bits else x
        if not d:
            sums = prefix(a)
            return (a, b), op[c]+bits+sums[i+size]-sums[i], 0
        k = 0 if d == a else 1 if d == b else d.bit_length()+1
        price = op[c+21]+bits+dist[k]+max(k-2, 0)
        return (d, b if d == a else a), price, rank if k >= 2 else 0

    # Four coordinates for unrestricted, E0, E1 and E2 graph minima.
    inf = 10**8
    dp = [{} for _ in range(n+1)]
    dp[0][1, 4] = [0]*4
    for i, row in enumerate(edges):
        for (a, b), old in dp[i].items():
            for d, size, rank in row:
                state, cost, need = step(i, a, b, d, size, rank)
                to = dp[i+size].setdefault(state, [inf]*4)
                for k, depth in enumerate((n, *DEPTHS)):
                    if depth >= need and old[k]+cost < to[k]:
                        to[k] = old[k]+cost
    exact, r0, r1, r8 = map(min, zip(*dp[n].values()))
    assert exact <= r8 <= r1 <= r0
    actual = []
    for depth, bound, (predicted, path) in zip(DEPTHS, (r0, r1, r8), paths):
        i, a, b, total = 0, 1, 4, 0
        for d, size in path:
            assert i < n and size > 0
            # Reconstruct the legal rank from source bytes, including overlap.
            match = [rank for dd, nn, rank in edges[i] if (dd, nn) == (d, size)]
            assert len(match) == 1
            (a, b), cost, need = step(i, a, b, d, size, match[0])
            assert need <= depth
            total += cost
            i += size
        assert i == n and bound <= total == predicted
        actual.append(total)
    return [exact, r0, r1, r8, *actual]


def oracle():
    libs = libraries()
    with (OUT/"oracle.csv").open("w", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["group", "word", "objective", "exact", "r0", "r1", "r8", *ARMS])
        for group, p in words():
            models, paths = c_paths(libs, p)
            edges = candidate_table(p)
            for name in OBJECTIVES:
                scores = solve(p, edges, models[name], paths[name])
                writer.writerow([group, "".join(map(str, p)), name, *scores])


def payload():
    libs = libraries()
    with (OUT/"payload.jsonl").open("w") as f:
        for name, p in payloads():
            n = len(p)
            for arm, lib in libs.items():
                sentinel = b"!"*(2*n+4096)
                dst = ct.create_string_buffer(sentinel, len(sentinel))
                z = lib.h4e_enc(p, n, dst, len(dst))
                row = dict(case=name, arm=arm, n=n, input=sha(p), accepted=bool(z),
                           charged=z or n)
                assert dst.raw[z:] == sentinel[z:]
                if not z:
                    row["bits"] = {"declined_raw": n*8}
                else:
                    q = dst.raw[:z]
                    assert z < n
                    bits, events = {}, []
                    assert decode(q, n, bits, events) == p
                    row.update(payload=sha(q), bits=bits, copies2=sum(
                        count == 2 and d > 0 for _, count, d, _ in events),
                        nonrepeat2=sum(count == 2 and k >= 2 for _, count, _, k in events))
                    for reader in (lib, libs["E0"]):
                        out = ct.create_string_buffer(n)
                        assert reader.h4e_dec(q, z, out, n) == 0 and out.raw == p
                    row["restored"] = sha(out.raw)
                    retry = ct.create_string_buffer(sentinel, len(sentinel))
                    assert not lib.h4e_enc(p, n, retry, z-1) and retry.raw == sentinel
                    assert lib.h4e_enc(p, n, retry, z) == z and retry.raw == q+sentinel[z:]
                assert sum(row["bits"].values()) == row["charged"]*8
                print(json.dumps(row, sort_keys=True, separators=(",", ":")), file=f)


def sanitize(depth):
    assert depth in (1, 8)
    # Preserve every Phase 4H E fault case but compile against the selected depth.
    source = (E/"san.c").read_text()
    assert source.count('#include "e.c"') == 1
    test = OUT/f"fault{depth}.c"
    test.write_text(source.replace('#include "e.c"', '#include "b.c"'))
    report = {}
    for file in (test, HERE/"index.c"):
        binary = OUT/(file.stem + "-" + str(depth))
        cmd = FLAGS + SAN + [f"-DI4B_DEPTH={depth}", "-I", str(HERE),
                             str(file), "-o", str(binary)]
        subprocess.run(cmd, cwd=OUT, check=True)
        output = subprocess.check_output([str(binary)], cwd=OUT, text=True).strip()
        report[file.name] = dict(summary=output, binary=sha(binary.read_bytes()),
                                 command=[s.replace(str(OUT), "$OUT").replace(str(HERE), "$B")
                                          for s in cmd])
    dump(OUT/f"san{depth}.json", report)


if __name__ == "__main__":
    action = sys.argv[2]
    if action == "san":
        sanitize(int(sys.argv[3]))
    else:
        {"build": build, "oracle": oracle, "payload": payload}[action]()

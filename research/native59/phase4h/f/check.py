"""Untimed F4JP differential tests. Run under phase4cdef/guard.py."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import platform
import struct
import subprocess
import sys
import tempfile
import zlib

if not __debug__:
    raise RuntimeError("checks need Python assertions")
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
B = 8192
MAX = 16*B
MODES = {
    "opt": "-O3",
    "asan": "-O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all",
    "tsan": "-O1 -fno-omit-frame-pointer -fsanitize=thread",
    "scalar": "-O2 -fno-vectorize -fno-slp-vectorize",
}
CC = os.environ.get("CC", "cc")


def digest(b):
    return hashlib.sha256(b).hexdigest()


def generated():
    # Original, public deterministic development fixtures. No external I/O.
    def noise(s, n):
        return hashlib.shake_256(("F4JPv1/20261215/" + s).encode()).digest(n)

    def repeat(s, n):
        return (s*((n+len(s)-1)//len(s)))[:n]

    base = b'<row key="ring">\0' + bytes(range(13)) + b'</row>\n'
    result = {"empty": b"", "one": b"\xff"}
    for n in (64, 256, 1024, 4096, B):
        result["prefix" + str(n)] = repeat(base, n)
    result["echo"] = repeat(noise("tile", B+17), 12*B-16) + b"unrelated-trailer"
    result["ties"] = repeat(b'\xff\0\0\xff\xff', 14*B-1)
    result["drift"] = b''.join(
        (repeat(base, B), noise(f"noise/{j}", B),
         bytes((i*i//256+j) & 255 for i in range(B)), bytes(B))[j % 4]
        for j in range(16))
    assert [len(result[k]) for k in ("echo", "ties", "drift")] == [12*B+1, 14*B-1, MAX]
    return result


def reader(module):
    spec = importlib.util.spec_from_file_location("ref", module)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod.decode


def inspect(frame, arm, variant, data, decode):
    magic, tag, version, split, reserved, n, crc, check = struct.unpack_from("<4scBBBIII", frame)
    assert (magic, tag, version, split, reserved, n) == (
        b"F4JP", arm.encode(), 1, variant, 0, len(data))
    assert n <= MAX and crc == zlib.crc32(data) and check == zlib.crc32(frame[:16]+frame[20:])
    width = B if split else MAX
    count = (n+width-1)//width
    pos = 20+4*count
    lengths = []
    for j, (t,) in enumerate(struct.iter_unpack("<I", frame[20:pos])):
        raw, size = divmod(t, 1 << 31)
        plain = data[j*width:(j+1)*width]
        assert 0 < size <= len(plain) and raw == int(size == len(plain))
        chunk = frame[pos:pos+size]
        assert len(chunk) == size
        if raw:
            assert chunk == plain
        elif decode:
            assert decode(chunk, len(plain)) == plain
        pos += size
        lengths.append([len(plain), size, raw])
    assert pos == len(frame) and len(lengths) == count
    return lengths


def build(arm, mode, root, tmp):
    rel = Path("research/native59/phase4h") / arm
    home = root / rel
    inputs = [HERE / name for name in ("driver.c", "trace.h", "check.py")]
    inputs += [home / name for name in ("build.sh", "ref.py")]
    inputs += [home / name for name in dict(b=["sort.c", "order.h", "runs.h"],
               c=["entropy.c"], d=["d.c"], e=["e.c"])[arm]]
    sources = {p.name: digest(p.read_bytes()) for p in inputs}
    # No spaces in CFLAGS include path. Copy the local header verbatim.
    flags = MODES[mode]
    if " " in str(tmp):
        raise ValueError("set TMPDIR to a scratch path without spaces")
    (tmp / "trace.h").write_bytes((HERE / "trace.h").read_bytes())
    env = dict(os.environ, CC=CC, CFLAGS=flags + " -include " + str(tmp / "trace.h"))
    subprocess.run(["sh", str(rel / "build.sh"), str(tmp)], cwd=root, env=env, check=True)
    archive, exe = tmp / (arm + ".a"), tmp / "fcheck"
    subprocess.run([CC, *flags.split(), "-std=c11", "-pthread", "-Wall", "-Wextra",
                    "-Werror", "-DARM="+arm, str(HERE / "driver.c"), str(archive),
                    "-o", str(exe)], check=True)
    assert all(sources[p.name] == digest(p.read_bytes()) for p in inputs)
    return exe, {
        "arm": arm, "mode": mode, "flags": flags, "sources": sources,
        "archive": digest(archive.read_bytes()), "binary": digest(exe.read_bytes()),
        "compiler": subprocess.check_output([CC, "--version"], text=True).strip(),
        "system": [platform.system(), platform.release(), platform.machine()],
    }


def collect(arm, mode, root, tmp):
    exe, manifest = build(arm, mode, root, tmp)
    data = generated()
    for name, src in data.items():
        (tmp / name).write_bytes(src)
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0:halt_on_error=1",
               UBSAN_OPTIONS="halt_on_error=1", TSAN_OPTIONS="halt_on_error=1")
    out = subprocess.check_output([str(exe), *data], text=True, cwd=tmp, env=env).splitlines()
    decode = reader(root / "research/native59/phase4h" / arm / "ref.py") if mode == "opt" else None
    layout = out.pop(0).split()
    assert layout[0] == "layout"
    plan, arg, prefix, stack, overhead = map(int, layout[1:])
    rows, assignments = {}, {}
    for name, src in data.items():
        assert src == (tmp / name).read_bytes()
        n = len(src)
        for variant in ([0, 1] if n > B else [1]):
            key = name + ("-split" if variant else "-whole")
            packed, restored = [(tmp / f"{name}.{variant}.{i}").read_bytes() for i in (0, 1)]
            assert restored == src and digest(src) == digest(restored)
            blocks = inspect(packed, arm, variant, src, decode)
            rows[key] = entry = dict(n=n, z=len(packed), blocks=blocks,
                                     src=digest(src), wire=digest(packed), restored=digest(restored))
            for read, direction in enumerate(("enc", "dec")):
                entry[direction] = stats = dict(pool={})
                for t in ([1,4,10] if len(blocks) >= 10 else [1]):
                    line = out.pop(0).split()
                    fmt, action, req, actual, fixed, need, length, peak = map(int, line[1:9])
                    assert (line[0],fmt,action,req,actual,length) == (
                        name, variant, read, t, min(t,len(blocks)), n if read else len(packed))
                    jobs = [list(map(int,b.split(","))) for b in line[9:]]
                    assert [b[1:4] for b in jobs] == blocks
                    assert peak == max([0]+[b[-1] for b in jobs])
                    assert all(b[-1] <= b[-3] + prefix*b[4] and b[-2] <= b[-3] for b in jobs)
                    staging = n if read else 2*n + 4096*len(blocks)
                    assert fixed == n + len(packed) + max(1,staging) + plan + 10*arg + overhead
                    assert need == fixed + actual * (stack + overhead + peak)
                    who = [b[0] for b in jobs]
                    assert sorted(set(who)) == list(range(actual))
                    assert who[:actual] == list(range(actual))
                    if t > 1:
                        assignments[f"{key}-{direction}-{t}"] = who
                    invariant = [b[4:] for b in jobs]
                    assert stats.setdefault("requests", invariant) == invariant
                    assert stats.setdefault("fixed", fixed) == fixed
                    stats["pool"][str(t)] = need
    assert not out
    return dict(manifest=manifest, assignments=assignments, rows=rows, layout=list(map(int,layout[1:])))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=MODES, default="opt")
    parser.add_argument("--arm", choices=list("bcde"))
    parser.add_argument("--root", type=Path, default=ROOT, help="detached codec checkout")
    parser.add_argument("--record", type=Path, help="write new observations here")
    parser.add_argument("--expected", type=Path, default=HERE / "evidence")
    args = parser.parse_args()
    for arm in args.arm or "bcde":
        with tempfile.TemporaryDirectory(prefix="f4jp-") as path:
            result = collect(arm, args.mode, args.root.resolve(), Path(path).resolve())
        reference = args.expected / f"{arm}-opt.json"
        if args.mode != "opt" or not args.record:
            baseline = json.loads(reference.read_text())
            assert result["manifest"]["sources"] == baseline["manifest"]["sources"]
            if result["layout"] == baseline["layout"]:
                assert result["rows"] == baseline["rows"]
            else:
                # Different ABI may alter prefix alignment, stack allowance and totals.
                assert result["rows"].keys() == baseline["rows"].keys()
                for key, entry in result["rows"].items():
                    for field in ("n","z","blocks","src","wire","restored"):
                        assert entry[field] == baseline["rows"][key][field]
        if args.mode != "opt":
            del result["rows"]  # exact comparison above, retain assignments and provenance
        if args.record:
            args.record.mkdir(exist_ok=True)
            with (args.record / f"{arm}-{args.mode}.json").open("x") as f:
                json.dump(result, f, sort_keys=True, separators=(",",":"))
                f.write("\n")
        print("F4JP", arm, args.mode, "PASS", result["manifest"]["binary"], flush=True)


if __name__ == "__main__":
    main()

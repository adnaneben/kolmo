# SPDX-License-Identifier: Apache-2.0
"""Guarded development replay. Supply an empty scratch subdirectory and B source."""
import ctypes as ct
from hashlib import sha256
import json
from pathlib import Path
import platform
from subprocess import check_output, run
import sys

from cases import diagnostic, ladder
from exact import exact

ROOT = Path(__file__).resolve().parent
H = ROOT.parents[2] / "phase4h" / "e"
F = ROOT.parent / "f"
sys.path[:0] = [str(H), str(F)]
from ref import decode
from independent import pair
from inspect_path import evaluate


def sha(data):
    return sha256(data).hexdigest()


def pack(obj):
    return json.dumps(obj, separators=(",", ":"), sort_keys=True)


def build(d, source, depth, fast):
    bridge = ROOT/"cost.c"
    base = H/"e.c"
    c = base if depth == 0 else source
    key = str(depth) + ("opt" if fast else "portable")
    out = d/key
    out.mkdir()
    (out/"e.c").write_bytes(c.read_bytes())
    (out/"cost.c").write_bytes(bridge.read_bytes())
    flags = ["cc", "-std=c11", "-fPIC", "-shared", "-Wall", "-Wextra", "-Werror"]
    flags += ["-O3"] if fast else ["-O0"]
    if depth:
        flags += ["-DI4B_DEPTH="+str(depth)]
    # Keep one clean shared object per fast path. Test bridge is portable only.
    flags += ["e.c" if fast else "cost.c", "-o", "check.so"]
    run(flags, cwd=out, check=True)
    so = out/"check.so"
    lib = ct.CDLL(str(so))
    p, n, i = ct.c_void_p, ct.c_size_t, ct.c_uint32
    lib.h4e_enc.restype = n
    lib.h4e_enc.argtypes = lib.h4e_dec.argtypes = [p, n, p, n]
    if not fast:
        lib.work_bytes.restype = n
        lib.refit_charge.argtypes = [p, i, i, p, i]
        lib.refit_charge.restype = i
    return lib, dict(flags=flags, binary=sha(so.read_bytes()), source=sha(c.read_bytes()))


def one(raw, index, libs):
    n = len(raw)
    cap = 2*n+4096
    encodings = []
    for lib in libs:
        canary = b"?"*cap
        dst = ct.create_string_buffer(canary, cap)
        z = lib.h4e_enc(raw, n, dst, cap)
        assert 0 <= z < n and dst.raw[z:] == canary[z:]
        encodings.append(dst.raw[:z])
    assert encodings[0] == encodings[1]
    wire = encodings[0]
    row = dict(case=index, n=n, cap=cap, source=sha(raw), accepted=bool(wire),
               charged=z or n, portable_same=True, payload=z or None,
               work=libs[1].work_bytes(), epochs=[])
    if not wire:
        return row
    bits, events = {}, []
    decoded = decode(wire, n, bits, events)
    independent = pair(wire, n)
    assert sum(bits.values()) == 8*z and decoded == raw == independent
    for lib in libs:
        dst = ct.create_string_buffer(n)
        assert lib.h4e_dec(wire, z, dst, n) == 0 and dst.raw == raw
    row.update(wire=sha(wire), restored=sha(dst.raw), scalar=sha(decoded),
               independent=sha(independent), bits=bits)
    row.update(evaluate(raw, wire, events, libs[1].refit_charge))
    return row


def main(d, source):
    assert __debug__ and not any(d.iterdir()) and d.is_absolute()
    h = sha((H/"e.c").read_bytes())
    assert h == "64fb402151f07ced18ef4e57a0183bb1e432bce2d4bb9531d1306bab7bca90f9"
    assert sha(source.read_bytes()) == "8305ac01025c4e28c686b10d8c32d7faeb4856828a756e0f687ae0e7ee5e10d0"
    if sys.platform == "darwin":
        assert ct.CDLL(None).pthread_set_qos_class_self_np(9, 0) == 0
    builds, env = {}, {}
    for arm, depth in enumerate((0, 1, 8)):
        k = f"E{arm}"
        cases = [build(d, source, depth, fast) for fast in (True, False)]
        builds[k] = [v for v, spec in cases]
        env[k] = [spec for v, spec in cases]
    env.update(cc=check_output(["cc", "--version"], text=True),
               host=platform.system()+"/"+platform.machine(), python=platform.python_version())
    env["scripts"] = {x.name:sha(x.read_bytes())
                      for x in [ROOT/y for y in ("cases.py", "run.py", "cost.c",
                                "exact.py","inspect_path.py")] + [H/"ref.py", F/"independent.py"]}
    (d/"build.json").write_text(json.dumps(env, indent=2, sort_keys=True)+"\n")
    with (d/"ladder.jsonl").open("x") as cert, (d/"rows.jsonl").open("x") as out:
        for key, raw in (*ladder(), *diagnostic()):
            lower = 0
            if key.startswith("ladder"):
                result = exact(raw, int(key[-1]))
                lower = result["charged"]
                print(pack(dict(case=key, source=sha(raw), **result)), file=cert, flush=True)
            for arm, libs in builds.items():
                row = one(raw, key, libs)
                row.update(arm=arm, oracle=lower or None)
                print(pack(row), file=out, flush=True)
                assert row["charged"] >= lower
    print("Completed supplementary B development cells")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]) if len(sys.argv)>2 else ROOT.parents[1]/"b"/"b.c")

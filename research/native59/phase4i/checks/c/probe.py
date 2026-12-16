# SPDX-License-Identifier: Apache-2.0
"""Build the two unmodified sources and compare externally matched services."""
import ctypes as ct
from hashlib import sha256
import importlib.util
import json
import os
from pathlib import Path
import platform
import subprocess as sp
import sys
from tempfile import TemporaryDirectory
from zlib import crc32

from cases import cases
from oracle import alphabet, bounds, oracle

HERE = Path(__file__).resolve().parent
F = HERE.parent/"f/independent.py"
J = HERE.parents[2]/"phase4h/j"


def digest(data):
    return sha256(data).hexdigest()


def reader(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def build(work, sources):
    flags = ["cc", "-std=c11", "-O2", "-fPIC", "-Wall", "-Wextra", "-Werror"]
    objects = []
    for stem, path, more in sources:
        obj = stem+".o"
        sp.run(flags + more + ["-c", str(path), "-o", obj], check=True, cwd=work)
        objects.append(obj)
    name = "ic-check.dylib" if sys.platform == "darwin" else "ic-check.so"
    link = ["cc", "-dynamiclib" if sys.platform == "darwin" else "-shared",
            *objects, "-o", name]
    sp.run(link, cwd=work, check=True)
    lib = ct.CDLL(str(work/name))
    manifest = dict(flags=flags, link=link, compiler=sp.check_output(
        ["cc", "--version"], text=True).splitlines()[0],
        machine=platform.machine(), system=platform.system(),
        arms={s: extras for s, _, extras in sources},
        sources={k: digest(p.read_bytes()) for k, p in (
            ("c/c.c", sources[0][1]), ("phase4h/j/j.c", J/"j.c"),
            ("phase4h/j/ref.py", J/"ref.py"), ("checks/f/independent.py", F),
            *[(p.name,p) for p in HERE.glob("*.py")])},
        objects={p:digest((work/p).read_bytes()) for p in objects+[name]})
    return lib, manifest


def native(lib, name, x, cap, decode=False):
    fn = getattr(lib, name+("_dec" if decode else "_enc"))
    fn.argtypes = [ct.c_void_p,ct.c_size_t,ct.c_void_p,ct.c_size_t]
    fn.restype = ct.c_int if decode else ct.c_size_t
    poison = b"\x9a"*(cap+1)
    dst = ct.create_string_buffer(poison, cap+1)
    z = fn(x,len(x),dst,cap)
    if decode:
        assert z == 0
        z = cap
    assert 0 <= z <= cap and dst.raw[z:] == poison[z:]
    return dst.raw[:z]


def score(lib, creader, jreader, arm, x):
    n = len(x)
    header = n.to_bytes(3,"little")
    crc = crc32(x).to_bytes(4,"little")
    body = native(lib, arm, x, n)
    r = dict(status="accepted" if body else "decline", z=len(body),
             body_sha256=digest(body) if body else None)
    if arm != "h4j":
        cost, width, cols = oracle(x, arm=="i4c")
        r.update(optimum=cost, width=width, lanes=cols)
        assert len(body) == (cost if cost < n else 0)
        if body:
            assert body[5] == width
            offset = 10
            for length, tag, seed, step in cols:
                assert body[offset] == tag
                if tag:
                    assert body[offset+1] == seed
                if tag >= 4:
                    assert body[offset+2] == step
                offset += length
            assert len(body) == offset
    if not body:
        wire = b"IR"+header+b"\0"+crc+x
        restored = wire[10:]
    else:
        wire = b"IJ"+header+body[:1]+crc+body[1:] if arm=="h4j" else body
        packet = wire[5:6]+wire[10:] if arm=="h4j" else wire
        assert packet == body
        restored = native(lib, arm, packet, n, True)
        ref = jreader.decode(packet,n) if arm=="h4j" else creader.sparse(packet,n)
        assert ref == restored == x
    assert wire[:2] == (b"IR" if not body else b"IJ" if arm=="h4j" else b"IC")
    assert wire[2:5] == header and wire[6:10] == crc and restored == x
    r.update(paid=len(wire), wire_sha256=digest(wire), restored_sha256=digest(restored))
    return r


def main(folder, c_dir):
    if not __debug__:
        raise RuntimeError("assertions required")
    if sys.platform == "darwin":
        assert ct.CDLL(None).pthread_set_qos_class_self_np(0x09,0) == 0
    folder.mkdir(parents=True, exist_ok=True)
    creader, jreader = reader(F), reader(J/"ref.py")
    sources = [("i4c", c_dir/"c.c", []),
               ("step", c_dir/"c.c", ["-DI4C_NO_MODAL", "-Di4c_enc=step_enc",
                                     "-Di4c_dec=step_dec"]),
               ("h4j", J/"j.c", [])]
    with TemporaryDirectory() as d:
        lib, manifest = build(Path(d),sources)
        manifest["binary_strings"] = bounds()
        prior = {r["sha256"] for r in map(json.loads,
                  (c_dir/"panel.jsonl").read_text().splitlines())}
        manifest["primary_digests_checked"] = len(prior)
        assert len(prior) == 13
        with (folder/"rows.jsonl").open("x") as f:
            for case,group,x in cases():
                assert digest(x) not in prior
                prior.add(digest(x))
                if case == "nonmodal":
                    a, b = alphabet(x)
                    assert a[1] < b[1] and a[3] > b[3] and a[2] < min(b[2:])
                    manifest["nonmodal"] = [a,b]
                row = dict(case=case,group=group,n=len(x),raw_sha256=digest(x))
                for arm, _, _ in sources:
                    row[arm] = score(lib,creader,jreader,arm,x)
                assert row["i4c"]["paid"] <= row["step"]["paid"]
                print(json.dumps(row, separators=(",",":")),file=f,flush=True)
        (folder/"build.json").write_text(json.dumps(
            manifest,indent=2,sort_keys=True)+"\n")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(),
         Path(sys.argv[2]).resolve() if len(sys.argv)>2 else HERE.parents[1]/"c")

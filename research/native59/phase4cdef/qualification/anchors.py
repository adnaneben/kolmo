#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Offline, single-job complete-file sizes on the fixed Phase 4B development panel."""
import argparse
from collections import Counter
import csv
import hashlib
import io
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from audit import PIN, P4B, ROOT, check

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "devguard"))
import devguard  # noqa: E402

BASE = "8e2d15029a09eebb9060f473a774c944774304c8"
# CLI, encoder flags, decoder flags. All files use the same neutral input name.
TOOLS = {
    "gzip": ("gzip", "-9 -n -c raw", "-d -c packed"),
    "xz": ("xz", "-9e -T1 -c raw", "-d -T1 -c packed"),
    "bzip2": ("bzip2", "-9 -c raw", "-d -c packed"),
    "zstd": ("zstd", "-q -19 --single-thread -c raw", "-q -d -c packed"),
    "lz4": ("lz4", "-q -1 -T1 -c raw", "-q -d -c packed"),
    "brotli": ("brotli", "-q 11 -c raw", "-d -c packed"),
    "bsc": ("bsc", "e raw packed", "d packed restored"),
    "bzip3": ("bzip3", "-e -j 1 -c raw", "-d -j 1 -c packed"),
    "main": ("kolmo", "-9 -T1 -q -c raw", "-d -T1 -q -c packed"),
    "release": ("kolmo", "-9 -T1 -q -c raw", "-d -T1 -q -c packed"),
}
ENV = {"PATH": os.environ["PATH"], "LC_ALL": "C", "OMP_NUM_THREADS": "1", "OMP_THREAD_LIMIT": "1"}
HERE = Path(__file__).resolve().parent


def idle():
    # Since 2026-12-16 the shared guard decides (finding B155-1): this process must
    # run under devguard.py, still hold both development slots, and see quiet logs.
    # The earlier copy skipped every check off macOS, used set semantics and took no
    # slot. Evidence under qualification/ was produced with that earlier copy.
    try:
        devguard.poll()
    except devguard.Refused as error:
        check(False, f"stop for exclusive queue: {error}")


def run(cwd, args, version=False, observe=False):
    idle()
    child = subprocess.Popen(args, cwd=cwd, env=ENV, stdin=subprocess.DEVNULL,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT if version else subprocess.PIPE,
                             start_new_session=True)
    try:
        while True:
            try:
                out, err = child.communicate(timeout=0.4)
                break
            except subprocess.TimeoutExpired:
                idle()
    finally:
        if child.poll() is None:
            devguard.stop(child)  # SIGTERM, then SIGKILL after a bounded grace
        for stream in (child.stdout, child.stderr):
            if stream:
                stream.close()
    if observe:
        return child.returncode, out, err
    if child.returncode and not version:
        raise RuntimeError(f"{Path(args[0]).name} failed: {err.decode()[:400]}")
    return out


def git(*args):
    return run(ROOT, ["git", *args])


def sha(data):
    return hashlib.sha256(data).hexdigest()


def panel():
    csv_data = git("show", PIN + ":" + P4B + "evidence/final.csv")
    rows = list(csv.DictReader(io.StringIO(csv_data.decode())))
    check(Counter(r["panel"] for r in rows) == {"synthetic": 8, "repository": 9, "archive": 1},
          "panel changed")
    return rows


def inputs(d, rows):
    # Use the pinned generator and its precise project-specific FNV offset basis.
    for file in ("indep.h", "inputs.c"):
        (d / file).write_bytes(git("show", BASE + ":tests/independence/" + file))
    (d / "get.c").write_text(r"""
#include "inputs.c"
#include <inttypes.h>
int main(int argc,char **argv) {
    if(argc!=2) return 1;
    int n;
    uint8_t *x=indep_make_input(argv[1], &n);
    if(!x) {
        FILE *f=fopen("raw","rb");
        if(!f || fseek(f,0,SEEK_END)) return 2;
        long len=ftell(f);
        if(len<1 || len>(1<<27)) return 3;
        n=(int)len;
        rewind(f);
        x=malloc(n);
        if(!x || fread(x,1,n,f)!=(size_t)n || fclose(f)) return 4;
    }
    printf("%016" PRIx64 "\n",indep_fnv(x,n));
    int bad=fwrite(x,1,n,stdout)!=(size_t)n;
    free(x);
    return bad;
}
""")
    run(d, ["cc", "-std=c11", "-O2", "get.c", "-o", "get"])
    for i, row in enumerate(rows):
        name = row["name"]
        raw = d / "raw"
        if row["panel"] == "repository":
            raw.write_bytes(git("show", BASE + ":" + name))
        elif row["panel"] == "archive":
            raw.write_bytes(git("archive", "--format=tar", BASE, "src"))
        result = run(d, ["./get", name])
        fnv, data = result.split(b"\n", 1)
        check(len(data) == int(row["n"]) and fnv.decode() == row["fnv"], "input mismatch " + name)
        (d / str(i)).write_bytes(data)
        raw.unlink(missing_ok=True)
        yield [row["panel"], name, len(data), fnv.decode(), sha(data)]


def executable(d, tool, main):
    cli, enc, dec = TOOLS[tool]
    path = main if tool == "main" else Path(shutil.which(cli) or "")
    check(path.is_file(), "missing " + tool)
    args = [] if tool == "bsc" else ["-V" if cli == "kolmo" else "--version"]
    # Some CLIs append compressed stdin to the diagnostic when given --version.
    version = run(d, [path, *args], version=True).strip().splitlines()[0].decode()
    return path, [tool, version, sha(path.read_bytes()), enc, dec]


def compare(d, tool, paths, raw):
    _, enc, dec = TOOLS[tool]
    packed = d / "packed"
    (d / "raw").write_bytes(raw)
    data = run(d, [paths[tool], *enc.split()])
    if tool != "bsc":
        packed.write_bytes(data)
    data = packed.read_bytes()
    check(data, "empty output")
    recovered = run(d, [paths[tool], *dec.split()])
    if tool == "bsc":
        recovered = (d / "restored").read_bytes()
        (d / "restored").unlink()
    check(recovered == raw and sha(recovered) == sha(raw), "decode mismatch " + tool)
    peer = {"release": "main", "main": "release"}.get(tool)
    if peer:
        check(run(d, [paths[peer], *dec.split()]) == raw, "cross-decode mismatch " + tool)
    check(packed.read_bytes() == data, "changed frame")
    packed.unlink()
    return [tool, len(data), sha(data), sha(recovered), peer or "-"]


def save(folder, name, keys, rows):
    with (folder / (name + ".tsv")).open("w", newline="") as f:
        output = csv.writer(f, delimiter="\t", lineterminator="\n")
        output.writerow(keys.split())
        output.writerows(rows)


def produce(folder, main):
    folder.mkdir(exist_ok=False)
    with tempfile.TemporaryDirectory() as temporary:
        d = Path(temporary)
        rows = panel()
        records = list(inputs(d, rows))
        save(folder, "inputs", "panel name bytes fnv sha256", records)
        paths, meta = {}, []
        for tool in TOOLS:
            paths[tool], fields = executable(d, tool, main)
            meta.append(fields)
        save(folder, "tools", "tool version binary_sha256 encode decode", meta)
        frames = []
        for i, record in enumerate(records):
            raw = (d / str(i)).read_bytes()
            check(sha(raw) == record[-1], record[1])
            for tool in TOOLS:
                frames.append([*record[:2], *compare(d, tool, paths, raw)])
            print("restored", record[1], flush=True)
        for tool, _, digest, _, _ in meta:
            check(sha(paths[tool].read_bytes()) == digest, "binary changed " + tool)
        save(folder, "frames", "panel name tool bytes sha256 decoded_sha256 peer_decoder", frames)


def verify(folder):
    def load(name):
        with (folder / (name + ".tsv")).open() as f:
            return list(csv.DictReader(f, delimiter="\t"))
    rows = panel()
    records, frames, meta = map(load, ("inputs", "frames", "tools"))
    check(len(records) == len(rows) and len(frames) == len(rows) * len(TOOLS), "missing rows")
    check([m["tool"] for m in meta] == list(TOOLS), "tool set")
    for m in meta:
        check((m["encode"], m["decode"]) == TOOLS[m["tool"]][1:], "command mismatch")
    for i, (record, row) in enumerate(zip(records, rows)):
        check(all(record[k] == row[k] for k in ("panel", "name", "fnv")) and record["bytes"] == row["n"],
              "raw fingerprint")
        for j, tool in enumerate(TOOLS):
            item = frames[i * len(TOOLS) + j]
            check(item["panel"] == record["panel"] and item["name"] == record["name"] and
                  item["tool"] == tool and item["decoded_sha256"] == record["sha256"] and
                  int(item["bytes"]) > 0 and len(bytes.fromhex(item["sha256"])) == 32 and
                  item["peer_decoder"] == {"main": "release", "release": "main"}.get(tool, "-"),
                  "missing or inconsistent frame")
    print("panel tool complete_bytes largest_delta_vs_main name")
    sizes = {(f["name"], f["tool"]): int(f["bytes"]) for f in frames}
    for group in ("synthetic", "repository", "archive"):
        names = [r["name"] for r in rows if r["panel"] == group]
        for tool in TOOLS:
            delta, worst = max((sizes[n, tool] - sizes[n, "main"], n) for n in names)
            print(group, tool, sum(sizes[n, tool] for n in names), delta, worst)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--folder", type=Path, default=HERE / "anchors")
    p.add_argument("--main", type=Path, help="supply the CLI built from the pinned base to generate a new folder")
    args = p.parse_args()
    if args.main:
        produce(args.folder, args.main.resolve())
    verify(args.folder)

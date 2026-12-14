#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")"
. ./guard.sh
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
run python3 overlay.py "$d"
base=../phase4b
src=../../../src
build() {
    dest=$1
    shift
    if [ "$(uname -m)" = x86_64 ]; then set -- "$@" -march=x86-64; fi
    run "${CC:-cc}" -std=c11 -O3 -Wall -Wextra -Werror -pthread -I. -I"$base" -I"$src" \
        frame_test.c "$base"/sort.c "$base"/inverse.c "$src"/algo/krans.c "$src"/algo/par.c \
        "$@" -o "$d/$dest"
}
build original "$base/frame.c"
build portable "$d/frame.c" kernels.c -DE4_PORTABLE
build dispatch "$d/frame.c" kernels.c
printf 'build,threads,raw_bytes,raw_sha256,frame_bytes,frame_sha256,modes,roundtrip,equals_original_t1\n'
for name in original portable dispatch; do
    for team in 1 4 10; do
        run python3 - "$d" "$name" "$team" <<'PY'
import hashlib, subprocess, sys
from pathlib import Path

def digest(stream, length):
    h = hashlib.sha256()
    while length:
        data = stream.read(min(length, 1 << 20))
        if not data:
            raise ValueError("Truncated checker output")
        length -= len(data)
        h.update(data)
    return h.hexdigest()

root, name, team = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
n = 9 * (1 << 22) + 65539
with subprocess.Popen([root / name, team], stdout=subprocess.PIPE) as proc:
    raw = digest(proc.stdout, n)
    decoded = digest(proc.stdout, n)
    p = proc.stdout.read()
    if proc.wait() or raw != decoded or p[:4] != b"P4B1" or int.from_bytes(p[4:8], "little") != n:
        raise ValueError("Failed P4B1 round trip")
reference = root / "original-1.p4b"
if (name, team) == ("original", "1"):
    reference.write_bytes(p)
if p != reference.read_bytes():
    raise ValueError("Different frame bytes")
modes = "".join("RBDKLCHGM"[p[i]] for i in range(19, 96, 8))
print(name, team, n, raw, len(p), hashlib.sha256(p).hexdigest(), modes, "pass", "yes", sep=",")
PY
    done
done

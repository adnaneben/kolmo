#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Inspect this Mac toolchain's generated code, including cross-compiled x86.
set -eu
cd "$(dirname "$0")"
. ./guard.sh
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for cpu in arm64 x86_64; do
    set --
    if [ "$cpu" = x86_64 ]; then set -- -march=x86-64; fi
    run "${CC:-cc}" -arch "$cpu" "$@" -O3 -std=c11 -S kernels.c -o "$d/$cpu.s"
    run "${CC:-cc}" -arch "$cpu" "$@" -O3 -std=c11 -DE4_PORTABLE -fno-vectorize -fno-slp-vectorize \
        -S kernels.c -o "$d/$cpu-scalar.s"
done
run python3 - "$d" <<'PY'
import re, sys
from pathlib import Path

print("arch,backend,function,selected_mnemonics")
for path in sorted(Path(sys.argv[1]).glob("*.s")):
    cpu = path.stem.split("-")[0]
    required = {"c"}
    if "-scalar" not in path.stem:
        required.update(["neon"] if cpu == "arm64" else ["sse2", "avx2", "avx512bw"])
    symbols = {}
    current = None
    for line in path.read_text().splitlines():
        m = re.match(r"^_(\w+)_(select|delta|restore|prefix):", line)
        if m:
            current = m.groups()
            symbols[current] = set()
        if ".cfi_endproc" in line:
            current = None
        if current and re.match(r"^\s+[a-z]", line):
            op = line.split()[0]
            if cpu == "x86_64" and current[0] in ("e4", "c", "sse2"):
                if op.startswith("v") or op == "pshufb" or "%ymm" in line or "%zmm" in line:
                    raise ValueError(f"Optional ISA in baseline {current}: {op}")
            if re.match(r"^(?:(?:add|sub|ext|dup|eor|umaxv)\.\d+b|v?p(?:subb|addb|slldq|shufb|cmp\w+b|movmskb)|vperm\w+|vshuf\w+|kmovq)$", op):
                symbols[current].add(op)
    for backend in sorted(required):
        name = "scalar" if "-scalar" in path.stem else ("auto" if backend == "c" else backend)
        for func in ("delta", "restore", "prefix"):
            ops = symbols[backend, func]
            if name == "scalar" and ops:
                raise ValueError("Vector instructions in scalar control")
            print(cpu, name, func, " ".join(sorted(ops)) or "-", sep=",")
PY

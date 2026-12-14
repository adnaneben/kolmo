#!/bin/sh
# Identify the executed architecture, retain the original producer checks.
set -eu
p=research/native59/phase4cdef
out=$1
n4=$2
mkdir -p "$out"
{
    uname -sm
    case $(uname -s) in
        Linux) LC_ALL=C lscpu | grep -E '^(Architecture|Vendor ID|Model name|Hypervisor vendor):' ;;
        Darwin) sysctl -n machdep.cpu.brand_string ;;
    esac
    "${CC:-cc}" --version | head -n 1
} >"$out/cpu.txt"
cat "$out/cpu.txt"
sh "$p/build.sh"
python3 -B "$p/peers.py" produce "$out/x4"
cmp "$p/evidence/peers.csv" "$out/x4/frames.csv"
sh "$p/architecture/check.sh" > "$out/features.csv"
cat "$out/features.csv"
sh "$p/n4/exchange.sh" produce "$n4" "$out/n4"

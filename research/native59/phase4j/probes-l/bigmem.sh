#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md).
# lane L: big-input memory proof. Makes 32/64/128 MiB +-1 and 130 MiB inputs from big/cat (panel files), runs
# mem.sh for BIN at policies 9 and 12 and for codec 18, decode at 1 and 4 threads. Deletes the inputs afterwards.
here=$(cd "$(dirname "$0")" && pwd)
bin=$1; c18=$2
cd "$here/big" || exit 1
M=1048576
for s in $((32*M-1)) $((32*M)) $((32*M+1)) $((64*M-1)) $((64*M)) $((64*M+1)) $((128*M-1)) $((128*M)) $((128*M+1)) $((130*M)); do
    head -c $s cat > in.$s
    for p in 9 12; do nice -n 10 sh "$here/mem.sh" "$bin" $p in.$s 1 4; done
    nice -n 10 sh "$here/mem.sh" "$c18" 0 in.$s 1 4
    rm -f in.$s in.$s.*.kwb
done

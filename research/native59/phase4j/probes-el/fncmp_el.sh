#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# fncmp.sh: compare the machine code of named functions in two binaries (addresses and literals normalised).
#
# WHAT: for each FUNCTION, disassembles it from OLD and NEW (otool -tv, Mach-O; objdump -d elsewhere is not handled),
#       drops the address column, replaces every hexadecimal literal by X (branch targets and pc-relative
#       addresses move when code elsewhere grows), and prints "same" or "DIFF" with the instruction counts.
#       Lane D2 uses it to show that the encoder's functions (enc_*, encode_*) and the decoders it does not touch
#       compile to the same instructions.
# WHO:  Claude, 2026-12-24, lane D2 (round 6). New file.
# CLAUDE 2026-12-26 (lane EL): copy as probes-el/fncmp_el.sh with two more normalisations, both for code that moved
#       only because other code grew: a load's page offset (", #X]" and "]" are the same after an adrp: a literal or
#       table that moved to the start of its page) and alignment nops are dropped. Everything else as fncmp.sh.
#
# Usage: sh fncmp.sh OLD NEW FUNCTION...     exit status 1 when any function differs
set -u
old=$1
new=$2
shift 2
tmp=${TMPDIR:-/tmp}/fncmp.$$
mkdir -p "$tmp"
st=0
for f in "$@"; do
    for side in old new; do
        eval bin=\$$side
        otool -tv "$bin" | awk -v fn="_$f:" '$0 == fn {g = 1; next} /^_[A-Za-z0-9_.]+:$/ {g = 0} g' |
            awk '{$1 = ""; print}' | sed -E -e 's/0x[0-9a-f]+/X/g' -e 's/adrp (x[0-9]+), -?[0-9]+/adrp \1, P/' \
                -e 's/, #X\]/]/' | grep -v '^ nop$' > "$tmp/$side"
    done
    if cmp -s "$tmp/old" "$tmp/new"; then r=same; else r=DIFF; st=1; fi
    echo "$f $r $(wc -l < "$tmp/old" | tr -d ' ') $(wc -l < "$tmp/new" | tr -d ' ')"
done
rm -rf "$tmp"
exit $st

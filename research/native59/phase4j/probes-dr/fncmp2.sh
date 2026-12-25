#!/bin/sh
# CLAUDE 2026-12-25 (lane DR): D2's fncmp.sh normalisation (otool -tv, addresses and hex literals -> X, adrp pages ->
# P), plus: trailing alignment padding (nop / udf / .long 0 words after the function's last instruction, which otool
# lists under the function before an aligned one) is dropped before the comparison. Prints same / DIFF and, with
# SHOW=1, the diff.   fncmp2.sh OLD NEW FUNCTION...
set -u
old=$1; new=$2; shift 2
tmp=${TMPDIR:-/tmp}/fncmp2.$$
mkdir -p "$tmp"; st=0
for f in "$@"; do
    for side in old new; do
        eval bin=\$$side
        otool -tv "$bin" | awk -v fn="_$f:" '$0 == fn {g = 1; next} /^_[A-Za-z0-9_.]+:$/ {g = 0} g' |
            awk '{$1 = ""; print}' | sed -E -e 's/0x[0-9a-f]+/X/g' -e 's/adrp (x[0-9]+), -?[0-9]+/adrp \1, P/' |
            awk '{l[NR] = $0} END {n = NR; while (n > 0 && (l[n] ~ /^ *nop *$/ || l[n] ~ /^ *udf/ || l[n] ~ /\.long/)) n--; for (i = 1; i <= n; i++) print l[i]; print "# padding " NR - n > "/dev/stderr"}' > "$tmp/$side" 2> "$tmp/$side.pad"
    done
    if cmp -s "$tmp/old" "$tmp/new"; then r=same; else r=DIFF; st=1; fi
    echo "$f $r $(wc -l < "$tmp/old" | tr -d ' ') $(wc -l < "$tmp/new" | tr -d ' ') ($(cat "$tmp/old.pad") / $(cat "$tmp/new.pad"))"
    [ "${SHOW:-0}" = 1 ] && [ $r = DIFF ] && diff "$tmp/old" "$tmp/new" | head -20
done
rm -rf "$tmp"
exit $st

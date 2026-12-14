#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Run one native baseline build. Every optional path goes through e4_select.
set -eu
cd "$(dirname "$0")/../../phase4e"
. ./guard.sh
os=$(uname -s)
arch=$(uname -m)
cc=${CC:-cc}
case "$os-$arch" in
    Linux-x86_64|Darwin-x86_64)
        if [ "$os" = Darwin ] && [ "$(sysctl -in sysctl.proc_translated 2>/dev/null || :)" = 1 ]; then
            echo "Rosetta cannot establish native x86-64 coverage" >&2
            exit 1
        fi
        baseline=sse2
        set -- -march=x86-64 ;;
    Linux-aarch64|Darwin-arm64)
        baseline=neon
        set -- ;;
    *) echo "Unsupported runner $os-$arch" >&2; exit 1 ;;
esac
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
echo "$os-$arch, required backend $baseline" >&2
"$cc" --version >&2
run "$cc" -std=c11 -O3 -Wall -Wextra -pthread "$@" kernels.c test.c -o "$d/test"
run "$d/test" "$os-$arch" > "$d/rows"
printf 'build,request,selected,threads,delta_restore_cases,prefix_cases,status\n'
cat "$d/rows"
awk -F, -v required="$baseline" '
    $7 == "pass" && $5 > 0 {
        if ($2 == "shards") team[$4] = 1
        else if ($6 > 0) passed[$2] = $3
    }
    END {
        chosen = passed["dispatch"]
        if (passed["c"] != "c" || passed[required] != required ||
            chosen == "" || passed[chosen] != chosen ||
            !team[1] || !team[4] || !team[10]) exit 1
    }
' "$d/rows" || { echo "Incomplete host coverage" >&2; exit 1; }

#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Guarded, untimed. From the repository root with an empty absolute scratch path.
set -eu
case "$1" in /*) ;; *) echo absolute scratch path required >&2; exit 1;; esac
D=$1
mkdir "$D"
export TMPDIR="$D"
here=research/native59/phase4i4bc/f
compile() {
    cc -std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
       -fsanitize=address,undefined -fno-sanitize-recover=all "$@"
}
cc --version >"$D/toolchain"
compile -Dcalloc=f_alloc -Dfree=f_release -c "$here/../b/tc.c" -o "$D/tc.o"
compile "$here/probe.c" "$D/tc.o" -o "$D/test"
python3 -B "$here/probes.py" "$D"
"$D/test" <"$D/raw" >"$D/frame.log" 2>"$D/stderr"

#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Re-link the local P4X1 research control and its safe no-MIX ablation.
set -eu
d=$1
case "$d" in /*) test -d "$d" ;; *) exit 2 ;; esac
p=research/native59
b="$d/p4x"
P4X_BUILD="$b" sh "$p/phase4cdef/build.sh"
cc=${CC:-cc}
sed 's/2 \* n + 1024/2 * n + 4096/' "$p/phase4g/h/worker.c" > "$d/hworker.c"
grep -q '2 \* n + 4096' "$d/hworker.c"
"$cc" -std=c11 -O3 -ffp-contract=off -Wall -Wextra -Werror -Itests/independence \
  -I"$p/phase4g/h" -c "$d/hworker.c" -o "$d/hworker.o"
set -- "$b"/research_native59_phase4b_*.o "$b"/research_native59_phase4c_transform_*.o \
  "$b"/research_native59_phase4cdef_exchange.c.o "$b"/research_native59_phase4[ef]_*.o \
  "$b"/src_*.o "$b"/tests_*.o "$d"/hworker.o "$b"/research_native59_phase4c_model_model.c.o
"$cc" "$@" "$b/full.o" -lpthread -o "$d/H"
"$cc" "$@" "$b/ref.o" -lpthread -o "$d/A"

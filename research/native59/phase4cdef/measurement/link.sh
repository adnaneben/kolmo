#!/bin/sh
# Compile only the adapter against existing integrated objects. No execution.
set -eu
[ "$#" = 3 ] || exit 2
root=$1
objs=$2
out=$3
here=$(CDPATH='' cd "$(dirname "$0")" && pwd -P)
p=$root/research/native59
mkdir "$out"
set -- "$objs"/research_native59_phase4cdef_exchange.c.o \
  "$objs"/research_native59_phase4b_sort.c.o "$objs"/research_native59_phase4b_inverse.c.o \
  "$objs"/research_native59_phase4c_transform_inverse.c.o "$objs"/research_native59_phase4c_model_model.c.o \
  "$objs"/research_native59_phase4e_kernels.c.o "$objs"/research_native59_phase4f_route.c.o \
  "$objs"/research_native59_phase4f_safe.c.o "$objs"/src_algo_krans.c.o \
  "$objs"/src_algo_par.c.o "$objs"/tests_independence_inputs.c.o
for arm in A G H; do
    case "$arm" in
        A) id=0; frame=ref ;;
        G) id=1; frame=full ;;
        H) id=2; frame=full ;;
    esac
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O3 -ffp-contract=off -DTRACK="$id" \
        -I"$p/phase4cdef" -I"$p/phase4f" -I"$root/tests/independence" \
        "$here/driver.c" "$@" "$objs/$frame.o" -lpthread -o "$out/p4x-$arm"
done
cp "$out/p4x-A" "$out/p4x-A2"
cp "$here/cell.sh" "$out/cell.sh"
chmod 555 "$out"/p4x-* "$out/cell.sh"
(cd "$out" && shasum -a 256 p4x-A p4x-A2 p4x-G p4x-H cell.sh > binaries.sha256)

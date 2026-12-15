#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
d=$1
h=research/native59/phase4g/h
for arm in H compact sparse; do
    echo "$arm"
    opt=-DCHECK_MAP
    if [ "$arm" = H ]; then opt=; fi
    cc -std=c11 -O1 -Wall -Wextra -Werror -ffp-contract=off -fsanitize=address,undefined \
       -fno-sanitize-recover=all -I"$d/$arm" -Iresearch/native59/phase4c/model $opt \
       "$h/audit.c" -o "$d/$arm/audit"
    "$d/$arm/audit" > "$d/$arm/audit.bin"
    cmp "$d/H/audit.bin" "$d/$arm/audit.bin"
    shasum -a 256 "$d/$arm/audit.bin" | cut -d' ' -f1
done

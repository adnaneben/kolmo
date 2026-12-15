#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
d=$1
case "$d" in /*) test -d "$d" ;; *) exit 2 ;; esac
"${CC:-cc}" ${CFLAGS:--O3} -std=c11 -Wall -Wextra -Werror \
    -c research/native59/phase4h/d/d.c -o "$d/d.o"
ZERO_AR_DATE=1 "${AR:-ar}" rcs "$d/d.a" "$d/d.o"

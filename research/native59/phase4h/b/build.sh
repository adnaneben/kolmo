#!/bin/sh
# Apache-2.0. Run with an existing, dedicated scratch directory.
set -eu
case "$1" in /*) test -d "$1";; *) exit 2;; esac
dir=$(dirname "$0")
${CC:-cc} ${CFLAGS:--O3 -Wall -Wextra} -std=c11 -c "$dir/sort.c" -o "$1/h4b.o"
# Start an empty archive to exclude any stale members.
rm -f "$1/b.a"
ZERO_AR_DATE=1 ${AR:-ar} rcs "$1/b.a" "$1/h4b.o"

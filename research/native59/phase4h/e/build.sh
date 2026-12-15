#!/bin/sh
set -eu
case "${1-}" in /*) test -d "$1" ;; *) exit 2 ;; esac
src=$(dirname "$0")
: "${CC:=cc}" "${CFLAGS:=-O3}"
# CFLAGS is a list of compiler arguments.
$CC $CFLAGS -std=c11 -c "$src/e.c" -o "$1/e.o"
ZERO_AR_DATE=1 ar rcs "$1/e.a" "$1/e.o"

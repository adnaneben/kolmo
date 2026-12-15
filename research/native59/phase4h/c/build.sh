#!/bin/sh
set -eu
case "${1:-}" in
    /*) test -d "$1" ;;
    *) echo "expected an absolute scratch directory" >&2; exit 2 ;;
esac
here=$(dirname "$0")
${CC:-cc} ${CFLAGS:--O3} -std=c11 -Wall -Wextra -Werror -c "$here/entropy.c" -o "$1/c.o"
rm -f "$1/c.a"
ar rcs "$1/c.a" "$1/c.o"

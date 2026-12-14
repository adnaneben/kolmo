#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cc -std=c11 -Wall -Wextra -Werror -O3 -I../../../src -I../../../tests/independence sort.c inverse.c \
   ../../../src/algo/par.c ../../../tests/independence/oracle.c transform_test.c -lpthread -o "$d/test"
"$d/test" large

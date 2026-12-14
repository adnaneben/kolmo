#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")"
. ./guard.sh
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cc=${CC:-cc}
trial() {
    name=$1
    shift
    if [ "$(uname -m)" = x86_64 ]; then set -- "$@" -march=x86-64; fi
    run "$cc" -std=c11 -Wall -Wextra -Werror -pedantic -pthread "$@" kernels.c test.c -o "$d/test"
    run "$d/test" "$name"
}
printf 'build,request,selected,threads,delta_restore_cases,prefix_cases,status\n'
if "$cc" --version | grep -qi clang; then
    trial scalar -DE4_PORTABLE -O3 -fno-vectorize -fno-slp-vectorize
else
    trial scalar -DE4_PORTABLE -O3 -fno-tree-vectorize
fi
trial auto -DE4_PORTABLE -O3
trial native -O3
trial asan-ubsan -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
trial tsan -O1 -g -fsanitize=thread
if [ "$(uname -sm)" = "Darwin arm64" ]; then
    if run arch -x86_64 /usr/bin/true; then
        trial rosetta -O3 -arch x86_64 -march=x86-64
    else
        echo 'Rosetta unavailable, skipping translated x86-64' >&2
    fi
fi

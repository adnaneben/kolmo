#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")"
. ./guard.sh
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
run "${CC:-cc}" -O2 -fobjc-arc -Wall -Wextra -Werror metal_test.m -framework Foundation -framework Metal -o "$d/probe"
run "$d/probe"

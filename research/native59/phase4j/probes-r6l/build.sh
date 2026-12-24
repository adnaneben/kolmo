#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D2, R6-LMS probe): new file. Builds probes-r6l/r6l.c (which includes ../sort.c, so the
# reference b4_sa() and the probe are compiled from the same source with the same flags) into build/p4j/:
#   r6l       -O3 -mcpu=native -ffp-contract=off (the bench binaries' flags)
#   r6l_san   the same under AddressSanitizer and UndefinedBehaviorSanitizer (-O1 -g)
# Usage: sh probes-r6l/build.sh [r6l] [r6l_san]
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j
mkdir -p "$d"
case "$(uname -s)-$(uname -m)" in Darwin-arm64) NATIVE="-mcpu=native" ;; *) NATIVE="-march=native" ;; esac
W="-std=c11 -Wall -Wextra -Werror -Wno-unused-function"
INC="-I$here -I$root/src"
PAR="$root/src/algo/par.c -lpthread"
for t in ${*:-r6l r6l_san}; do
  case $t in
    r6l) cc -O3 $NATIVE -ffp-contract=off $W $INC probes-r6l/r6l.c $PAR -o "$d/r6l" ;;
    r6l_san) cc -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all $W $INC \
                 probes-r6l/r6l.c $PAR -o "$d/r6l_san" ;;
  esac
done
echo "built $*"

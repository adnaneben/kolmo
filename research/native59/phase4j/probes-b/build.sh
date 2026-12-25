#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-17: new file, not Codex code (lane B). Builds the research probes of lane B into build/p4j/.
# Each probe #includes phase4j's frame.c; none is part of the codec, none links a derived file.
#   sh research/native59/phase4j/probes-b/build.sh
set -eu
cd "$(dirname "$0")/.."
root=$(cd ../../.. && pwd -P)
mkdir -p "$root/build/p4j"
for p in probes-b/*.c; do
    n=$(basename "$p" .c)
    cc -std=c11 -Wall -Wextra -O2 -Wno-unused-function -I. -I"$root/src" "$p" sort.c inverse.c \
       "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$root/build/p4j/$n"
    echo "built build/p4j/$n"
done

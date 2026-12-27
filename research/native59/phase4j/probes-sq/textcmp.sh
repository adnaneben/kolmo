#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only. Switch-off check: compare the __text sections of two
# Mach-O binaries (otool -t, the address column kept: identical text at identical addresses). Prints SAME or DIFFER.
#   sh probes-sq/textcmp.sh A B
set -eu
a=$(otool -t "$1" | tail -n +2 | shasum -a 256 | cut -c1-16)
b=$(otool -t "$2" | tail -n +2 | shasum -a 256 | cut -c1-16)
if [ "$a" = "$b" ]; then echo "SAME __text $a  $(basename "$1") $(basename "$2")"; else echo "DIFFER __text $a $b  $(basename "$1") $(basename "$2")"; exit 1; fi

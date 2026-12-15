#!/bin/sh
# Invoke through phase4cdef/guard.py on the Mac. Use a fresh absolute scratch directory.
set -eu
cd "$(dirname "$0")"/../../../..
exec python3 -B research/native59/phase4h/a/build.py "$@"

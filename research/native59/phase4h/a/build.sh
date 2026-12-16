#!/bin/sh
# Invoke through research/native59/devguard/devguard.py on the Mac (was phase4cdef/guard.py before 2026-12-16). Use a fresh absolute scratch directory.
set -eu
cd "$(dirname "$0")"/../../../..
exec python3 -B research/native59/phase4h/a/build.py "$@"

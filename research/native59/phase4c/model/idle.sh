#!/bin/sh
# Untimed work only. Do not overlap existing reserved runs.
# Since 2026-12-16 this delegates to the shared slot-and-log guard
# (../../devguard/devguard.py, finding B155-1), which holds both development
# slots for the whole job. The earlier version only read the last log line at
# launch. Evidence in this directory was produced with that earlier version.
set -eu
exec python3 -B "$(dirname "$0")/../../devguard/devguard.py" nice -n 19 "$@"

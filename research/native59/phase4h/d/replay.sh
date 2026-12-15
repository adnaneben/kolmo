#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# From the repository root, inside the development quiet-window guard.
set -eu
d=$1
case "$d" in /*) test -d "$d" ;; *) exit 2 ;; esac
p=research/native59/phase4h/d
python3 -B "$p/verify.py"
mkdir "$d/wave" "$d/second" "$d/audit"
python3 -B "$p/study.py" "$d/wave"
python3 -B "$p/d2.py" "$d/second"
python3 -B "$p/audit.py" "$d/audit" > "$d/audit.log"
python3 -B "$p/verify.py" "$d"

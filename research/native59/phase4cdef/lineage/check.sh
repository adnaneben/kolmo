#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")"/../../../..
i=research/native59/phase4cdef
python3 "$i/guard.py" python3 -B "$i/lineage/trace.py" \
    --package ../p4cf/build/p4x-review-189f6373/package \
    --guarded ../native59-phase4-guarded --peer ../p4cf-n4-review \
    --controls ../p4-control-review/build/controls/package \
    --main ../p4-control-review/build/controls/main --installed "$(command -v kolmo)"

# SPDX-License-Identifier: Apache-2.0
# Source from the untimed checks, from this directory. One foreground job per invocation.
# Since 2026-12-16 run() delegates to the shared slot-and-log guard
# (../devguard/devguard.py, finding B155-1). The earlier version only read the
# last log line at launch and ran the job when no log existed. Evidence in
# this directory was produced with that earlier version.
_p4e_guard=$(pwd -P)/../devguard/devguard.py
run() {
    _p4e_rc=0
    python3 -B "$_p4e_guard" nice -n 19 "$@" || _p4e_rc=$?
    if [ "$_p4e_rc" -eq 75 ]; then
        echo "Quiet window active, slot busy or guard state unknown" >&2
        exit 75
    fi
    return "$_p4e_rc"
}

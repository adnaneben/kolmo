#!/bin/sh
# Untimed work only. Do not overlap existing reserved runs.
set -eu
for log in "$HOME"/Kolmo-Reviews/review-*/evidence/quiet-window.log; do
  [ -r "$log" ] || exit 1
  tail -n 1 "$log" | grep -q ' end ' || { echo "Quiet run active" >&2; exit 1; }
done
exec nice -n 19 "$@"

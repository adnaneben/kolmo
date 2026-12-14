#!/bin/sh
set -eu
for f in "${HOME}"/Kolmo-Reviews/review-*/evidence/quiet-window.log; do
  [ -f "$f" ] || continue
  if tail -1 "$f" | grep -q ' start '; then
     echo "Mac timing queue active, stopping" >&2
     exit 75
  fi
done
exec "$@"

#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Run only under the host guard, with permission to recreate this diagnostic.
# Arguments must be absolute. Use a fresh destination and A's three stock builds.
set -eu
[ "$#" -eq 2 ]
case "$1:$2" in /*:/*) ;; *) exit 2;; esac
[ ! -e "$2" ]
cd "$(dirname "$0")"
python3 -B observe.py "$1" "$2"
python3 -B stock.py "$1" "$2" manifest
cmp manifest.jsonl "$2/manifest.jsonl"
cc -std=c11 -O3 -Wall -Wextra -Werror residual.c ../../../phase4h/b/sort.c -o "$2/residual"
cc -std=c11 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined residual.c ../../../phase4h/b/sort.c -o "$2/checked"
i=0
while [ "$i" -le 18 ]; do
    python3 -B stock.py "$1" "$2" "$i"
    i=$((i+1))
done
python3 -B video.py "$1" "$2"
python3 -B verify.py "$2" --write
for file in summary.json stock.csv video.csv raw.jsonl video.jsonl; do
    cmp "$file" "$2/$file"
done

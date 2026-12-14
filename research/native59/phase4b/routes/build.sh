#!/bin/sh
set -eu
cd "$(dirname "$0")/../../../.."
base=8e2d15029a09eebb9060f473a774c944774304c8
trial=research/native59/phase4b/routes
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p build/p4b
git archive "$base" src Makefile experimental.mk > "$tmp/stock.tar"
tar xf "$tmp/stock.tar" -C "$tmp"
python3 "$trial/overlay.py" | cmp - "$trial/trial.patch"
make -s -C "$tmp" -j3 CFLAGS=-O1 build/kolmo
cp "$tmp/build/kolmo" build/p4b/stock
(cd "$tmp" && git apply -p1 -) < "$trial/trial.patch"
make -s -C "$tmp" -j3 CFLAGS=-O1 build/kolmo
cp "$tmp/build/kolmo" build/p4b/route
cmp -s build/p4b/stock build/p4b/route && exit 1
(cd "$tmp" && git apply -R -p1 -) < "$trial/trial.patch"
python3 "$trial/overlay.py" --ultra-only | cmp - "$trial/ultra.patch"
(cd "$tmp" && git apply -p1 -) < "$trial/ultra.patch"
make -s -C "$tmp" -j3 CFLAGS=-O1 build/kolmo
cp "$tmp/build/kolmo" build/p4b/ultra
exit 0

#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Invoke from repository root, under guard, with a fresh temporary directory.
set -eu
d=$1
mkdir "$d/main"
git archive -o "$d/main.tar" 8e2d15029a09eebb9060f473a774c944774304c8 Makefile experimental.mk src
tar -xf "$d/main.tar" -C "$d/main"
make -s -C "$d/main" -j1 build/libkolmo.a
P4X_BUILD="$d/p4x" sh research/native59/phase4cdef/build.sh

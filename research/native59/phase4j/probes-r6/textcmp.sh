#!/bin/sh
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. textcmp.sh A B: compare the machine code (otool -tv text,
# first line = the file name dropped) of two binaries; prints IDENTICAL or the count of differing lines.
S=${TMPDIR:-/tmp}/r6textcmp.$$
otool -tv "$1" | tail -n +2 > $S.a
otool -tv "$2" | tail -n +2 > $S.b
if cmp -s $S.a $S.b; then echo "TEXT IDENTICAL: $1 $2"; else echo "TEXT DIFFERS ($(diff $S.a $S.b | grep -c '^[<>]') lines): $1 $2"; fi
rm -f $S.a $S.b

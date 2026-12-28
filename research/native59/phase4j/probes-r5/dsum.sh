#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code; an integration helper kept as a record (scratch paths as used).
# dsum.sh LOG: totals of build.sh damage: refused frames on the three round-4 files and on the walk input,
# damage_rows accepted, sanitizer reports
L=$1
grep '^damage_test:' "$L" | grep -v damage-walk | sed -E 's/.*: ([0-9]+) damaged frames refused.*/\1/' | awk '{s+=$1} END{print "three files: refused", s}'
grep '^damage_test:' "$L" | grep damage-walk | sed -E 's/.*: ([0-9]+) damaged frames refused.*/\1/' | awk '{s+=$1} END{print "walk input: refused", s}'
grep '^damage_rows: total' "$L" | awk '{d+=$3; a+=$NF} END{print "damage_rows: decodes", d, "accepted", a}'
echo "sanitizer reports: $(grep -cE 'ERROR: AddressSanitizer|runtime error|UndefinedBehaviorSanitizer' "$L")"

#!/bin/sh
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code. hunkcmp.sh over the four round-7 merges (GT, DW, DR, EN);
# EP and DA were not merged (step-0 NO-GO, no codec change). Run from the repository root.
H=$(cd "$(dirname "$0")" && pwd)
echo "== GT (merge 1b63e081)"; sh $H/hunkcmp.sh b56dd3a4 1b63e081 b56dd3a4 claude/p4j-gt frame.c copy.h CHANGES.md README.md
echo "== DW (merge f6418f45)"; sh $H/hunkcmp.sh 1b63e081 f6418f45 b56dd3a4 claude/p4j-dw inverse.c FORMAT.md CHANGES.md README.md
echo "== DR (merge ebcd4411)"; sh $H/hunkcmp.sh f6418f45 ebcd4411 b56dd3a4 claude/p4j-dr model/pjm.c model/DESIGN.md CHANGES.md README.md
echo "== EN (merge 162a474c)"; sh $H/hunkcmp.sh ebcd4411 162a474c b56dd3a4 claude/p4j-en sort.c CHANGES.md README.md

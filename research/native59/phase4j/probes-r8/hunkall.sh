#!/bin/sh
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code. hunkcmp.sh over the four round-8 merges in ROUND8.md section 5's
# order (RX, IL, BF, EL, TF, DC); RX and TF were not merged (step-0 NO-GO, no codec file changed). Run from the
# repository root. The lanes' base is claude/p4j-r7c ef762266.
H=$(cd "$(dirname "$0")" && pwd)
echo "== IL (merge 21e458ec)"; sh $H/hunkcmp.sh ef762266 21e458ec ef762266 claude/p4j-il sort.c CHANGES.md README.md
echo "== BF (merge 6be051b5)"; sh $H/hunkcmp.sh 21e458ec 6be051b5 ef762266 claude/p4j-bf sort.c transform.h frame.c model/pjm.c model/pjm.h model/DESIGN.md CHANGES.md
echo "== EL (merge 448baf5b)"; sh $H/hunkcmp.sh 6be051b5 448baf5b ef762266 claude/p4j-el model/pjm.c model/DESIGN.md CHANGES.md README.md
echo "== DC (merge 2a4dd824)"; sh $H/hunkcmp.sh 448baf5b 2a4dd824 ef762266 claude/p4j-dc model/pjm.c model/DESIGN.md CHANGES.md README.md

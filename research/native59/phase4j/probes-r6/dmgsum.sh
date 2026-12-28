#!/bin/sh
# CLAUDE 2026-12-24 (lane R6): new file. Totals of a build.sh damage log: refused damaged frames on the three panel
# files and on the generated walk input (round 4: 37,878 and 22,401), damage_rows' accepted count (must be 0).
grep '^damage_test:' "$1" | awk '{w=($0 ~ /damage-walk/); for(i=1;i<=NF;i++) if($i=="damaged" && $(i+1)=="frames") {if(w) W+=$(i-1); else P+=$(i-1)}} END {printf "panel files refused %d, walk input refused %d\n", P, W}'
grep '^damage_rows: total' "$1" | awk '{n+=$3; for(i=1;i<=NF;i++) if($i=="accepted") a+=$(i+1)} END {printf "damage_rows decodes %d, accepted %d\n", n, a}'
grep -cE 'ERROR: AddressSanitizer|runtime error' "$1" | sed 's/^/sanitizer reports /'

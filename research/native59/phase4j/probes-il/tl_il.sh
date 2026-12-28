#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): copy of probes-e1/tl.sh (lane E1) for p4j-r7c's frame.c: the join span starts after
# lane R6FIX's `if(b->trial!=2) trial(b);` and ends after the ring is freed (pre_ring_free(), R6FIX). Only those two
# patterns differ from E1's file. E1's header follows.
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Builds and runs the four-thread timeline probe (tl.h, tl.c;
# plan/ROUND6.md lane E1 step 0). Measurement only; the codec sources are copied to $TMP and marks are inserted into
# the COPIES (sed, each insertion checked); nothing in phase4j is edited.
#   sh probes-e1/tl.sh build [NAME]          -> $TMP/NAME (default tl): the command line of bench/bin/p4j-* + timeline
#                                               FRAME=..., SORT=... select other sources (default: this tree's)
#   sh probes-e1/tl.sh run OUTDIR INPUT...   -> for each input, KW_POLICY in $POLICIES (default "8 9 10"), KW_THREADS in
#                                               $THREADS (default "4 1"): encode and decode once each under
#                                               /usr/bin/time -l; events in OUTDIR/<file>.p<policy>.t<threads>.{c,d}.tsv,
#                                               the time output beside them (.time). $REPS runs (default 1), suffix .r<k>.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$here/../../.." && pwd -P)
WRAP=${WRAP:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers}
TMP=${TMP:-/private/tmp/claude-501/s/022577916842/scratchpad/il/tl}
mkdir -p "$TMP"
cmd=$1; shift
ins() { # FILE PATTERN BEFORE AFTER: wrap the single line matching PATTERN (fixed string) as BEFORE line AFTER
    n=$(grep -cF -- "$2" "$1" || true)
    # CLAUDE 2026-12-26 (lane IL): frame.c patterns that moved since E1 (the decoder spans) are skipped with a warning;
    # sort.c patterns stay fatal (lane IL reads only the encoder's sort stages)
    if [ "$n" != 1 ]; then echo "tl.sh: pattern found $n times in $1: $2" >&2; case $1 in *sort.c) exit 1 ;; esac; return 0; fi
    python3 -I - "$1" "$2" "$3" "$4" <<'EOF'
import sys
f, pat, b, a = sys.argv[1:5]
s = open(f).read().split("\n")
for i, l in enumerate(s):
    if pat in l:
        ind = l[:len(l) - len(l.lstrip())]
        s[i] = ind + "{ " + b + " " + l.strip() + " " + a + " }"
open(f, "w").write("\n".join(s))
EOF
}
if [ "$cmd" = build ]; then
    name=${1:-tl}
    s=$TMP/src-$name; mkdir -p "$s/model"
    cp "${FRAME:-$here/frame.c}" "$s/frame.c"; cp "${SORT:-$here/sort.c}" "$s/sort.c"
    cp "$here"/*.h "$s/"; cp "$here/cli.c" "$here/inverse.c" "$s/"; cp "$here"/model/*.h "$here/model/pjm.c" "$s/model/"
    if grep -qF 'reduce_step_ring(&p->at' "$s/frame.c"; then
        # CLAUDE 2026-12-24 (lane E1): frame.c with lane E1's prefilter ring (E1c): the pre-run span is the whole
        # prerun_main() body, the join span runs from the end of the trial to the end of the helpers' join
        python3 -I - "$s/frame.c" <<'PY'
import sys
f = sys.argv[1]; s = open(f).read()
a = "    PreRun *p=(PreRun *)arg;\n"
assert s.count(a) == 1, "prerun start"
s = s.replace(a, a + "    TL_BEGIN(K_PRERUN);\n")
b = "    } else p->step=reduce_step(&p->at,p->b->in,p->b->n,p->b->out,p->dict,p->cap,p->pause);\n"
assert s.count(b) == 1, "prerun end"
s = s.replace(b, b + "    TL_END(K_PRERUN);\n")
c = "        if(b->trial!=2) trial(b); /* CLAUDE 2026-12-25 (lane R6FIX): 2 = chosen by lite's guard (plan_encode()); was trial(b) */\n"
assert s.count(c) == 1, "join start"
s = s.replace(c, c + "        TL_BEGIN(K_JOIN);\n")
d = "            if(pre.ring.e) { pre_ring_free(&pre.ring); fz_free(pre.ring.e,pre_ring_heap(b)); pre.ring.e=NULL; } /* CLAUDE 2026-12-25 (lane R6FIX): pre_ring_free() */\n        }\n"
assert s.count(d) == 1, "join end"
s = s.replace(d, d + "        TL_END(K_JOIN);\n")
open(f, "w").write(s)
PY
    else
    ins "$s/frame.c" 'p->step=reduce_step(&p->at,p->b->in' 'TL_BEGIN(K_PRERUN);' 'TL_END(K_PRERUN);'
    ins "$s/frame.c" 'if(started) pthread_join(pre.th,NULL);' 'TL_BEGIN(K_JOIN);' 'TL_END(K_JOIN);'
    fi
    ins "$s/frame.c" 'c->raw=p4j_crc_raw(c->src,c->n);' 'TL_BEGIN(K_CRCTH);' 'TL_END(K_CRCTH);'
    ins "$s/frame.c" '    decode_col(ctx,id,worker);' 'TL_BEGIN(K_DCOL);' 'TL_END(K_DCOL);'
    ins "$s/frame.c" 'kolmo_par_for(threads,count,decode_col,jobs);' 'TL_BEGIN(K_DCOL);' 'TL_END(K_DCOL);'
    ins "$s/frame.c" '        decode_inv(jobs+i,s);' 'TL_BEGIN(K_DINV);' 'TL_END(K_DINV);'
    python3 -I - "$s/frame.c" <<'EOF'
import sys
f = sys.argv[1]; s = open(f).read()
s = s.replace("        else decode_inv(b,c->scratch);", "        else { TL_BEGIN(K_DINV); decode_inv(b,c->scratch); TL_END(K_DINV); }", 1)
old = "    return want==p4j_crc32c(release?head:check(src,z),out,n)?0:-1;"
new = "    TL_BEGIN(K_DCRC); int tl_r=want==p4j_crc32c(release?head:check(src,z),out,n)?0:-1; TL_END(K_DCRC); return tl_r;"
assert s.count(old) == 1, "crc line"
open(f, "w").write(s.replace(old, new))
EOF
    ins "$s/sort.c" 'seq_L(s,order,lo,hi);' 'TL_BEGINV(K_SEQL,hi-lo);' 'TL_END(K_SEQL);'
    ins "$s/sort.c" 'seq_S(s,order,lo,hi,emit,clean);' 'TL_BEGINV(K_SEQR,hi-lo);' 'TL_END(K_SEQR);'
    # WIN=1: also record every byte-level window's length as thread 0 computed it (before the K_MINW test), a TL_B/TL_E
    # pair K_IWIN with b = length (positive: left-to-right sweep, negative: right-to-left)
    if [ "${WIN:-0}" = 1 ]; then
        ins "$s/sort.c" 'if(cur[x]>lo && cur[x]<hi) hi=cur[x];' '' 'TL_BEGINV(K_IWIN,hi-lo); TL_END(K_IWIN);'
        ins "$s/sort.c" 'if(cur[x]<hi && cur[x]>lo) lo=cur[x];' '' 'TL_BEGINV(K_IWIN,lo-hi); TL_END(K_IWIN);'
    fi
    # par.c is compiled without the header (it is the real crew)
    cc -O3 -mcpu=native -ffp-contract=off -std=c11 -I"$root/src" -c "$root/src/algo/par.c" -o "$TMP/par-$name.o"
    cc -O3 -mcpu=native -ffp-contract=off -std=c11 -I"$here/probes-e1" -I"$root/src" -c "$here/probes-e1/tl.c" -o "$TMP/tl-$name.o"
    cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -Wno-unused-function -DP4J_CLI_POLICY=B4_PJM_MIX \
        -include "$here/probes-e1/tl.h" -I"$WRAP" -I"$s" -I"$root/src" \
        "$s/cli.c" "$s/frame.c" "$s/sort.c" "$s/inverse.c" "$s/model/pjm.c" \
        "$root/src/algo/krans.c" "$TMP/par-$name.o" "$TMP/tl-$name.o" -lpthread -o "$TMP/$name"
    echo "built $TMP/$name"
    exit 0
fi
OUT=$1; shift
mkdir -p "$OUT"
BIN=${BIN:-$TMP/tl}
for in in "$@"; do
    b=$(basename "$in")
    # CLAUDE 2026-12-26 (lane IL): $RSTART numbers the runs from RSTART+1 (alternated arms, one run per call)
    for r in $(seq $((${RSTART:-0}+1)) $((${RSTART:-0}+${REPS:-1}))); do
    for p in ${POLICIES:-8 9 10}; do for t in ${THREADS:-4 1}; do
        o=$OUT/$b.p$p.t$t.r$r
        TL_OUT=$o.c.tsv KW_POLICY=$p KW_THREADS=$t /usr/bin/time -l "$BIN" c "$in" "$TMP/f" 2> "$o.c.time"
        TL_OUT=$o.d.tsv KW_THREADS=$t /usr/bin/time -l "$BIN" d "$TMP/f" "$TMP/o" 2> "$o.d.time"
        cmp -s "$TMP/o" "$in" || { echo "ROUND TRIP WRONG $in p$p t$t"; exit 1; }
        echo "$(uptime | sed 's/.*load averages*: //') $b p$p t$t r$r $(wc -c < "$TMP/f" | tr -d ' ')" >> "$OUT/run.log"
    done; done; done
    rm -f "$TMP/f" "$TMP/o"
done

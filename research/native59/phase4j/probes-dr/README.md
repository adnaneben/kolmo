# probes-dr: lane DR (round 7) scripts and logs

Claude, 2026-12-25. Not Codex code; measurement tools only (nothing here is compiled into the codec). Report:
`native-perf-20261217/lanes/DR.md`. Paths inside the scripts point at the lane's scratch folder
(`/private/tmp/claude-501/s/022577916842/scratchpad/dr/`) and worktree; adjust them to re-run.

| file | what |
|---|---|
| mkvar.sh | builds one command-line variant with build.sh cli's flags plus extra -D flags |
| dab.py | decode-only A/B of several CLI builds, files and arms alternated, rows per decode |
| ana.py | totals of dab.py rows with the per-file minimum or median over rounds |
| fncmp2.sh | D2's fncmp.sh normalisation, trailing alignment padding dropped (object-code proof of step 0) |
| fshow.py, loops.py | otool listing diff of one function; loop heads and their offsets mod 64 |
| perfile.py | per-file decode-cycle deltas of two codecs from bench.py rows |
| stats.sh, fit.py | decision counts per block-sorted string (pjdrive-stats -b), least-squares fit of cycles on them |
| pjpair.c, mkpair.sh | in-process paired A/B: two copies of pjm.c (A_ / B_ names), alternated per string |
| pjm_candidates.c | pjm.c with the lane's candidate switches (PJM_DEC_LA0C, PJM_DEC_MANT1, PJM_DEC_RSEL), all off by default; NOT the codec's source |
| session.sh | one bench.py session under the final-session lock, arms alternated file by file |
| mkjson.py | codecs.d entries for bench.py |
| bsum.py | totals of bench.py rows per codec, and each codec against a reference prefix |
| proofs_dr.sh | the base proofs of ROUND7.md section 3 at the final commit (lane DA's proofs_da.sh plus pjtest_links, the round-6 review tests and the object-code comparison) |
| drdiff.py | the differential (lane DA's dadiff.py with NEW = p4j-dr) |
| logs/ | rows and outputs named in DR.md |

# Control harness deviations

On the first M level 2 plain CLI input, the precommitted unsigned diagnostic
regex rejected the valid signed internal sublevel. It received
`p4i: 1 -1 1 0 3 1073741824`. The script failed before saving the level and
before C API comparison. The two CLI calls completed but their archive and
restore digests are unavailable. No compressor failure can be inferred.
The corrected expression allows a minus sign only on the sublevel.
Level 1 remained in the original ledger and was not rerun. Two extra
unscored invocations are charged in addition to 560 planned calls.

An initial inspection of historical perfgraph records assumed the round-trip
field was a scalar. It is a list. The first strict digest check also stopped
because the saved zpaq outputs vary. The corrected historical projection
counts each affected input and preserves the 7-Zip version capture failure.
It performs no codec calls.

The initial offline validator omitted the explicit `-c` output flag from
its expected argument vector. It correctly refused a mismatch. Comparing
the generator and the stored argv showed the check was incorrect. The
validator now requires that exact flag. This involved no input rerun.

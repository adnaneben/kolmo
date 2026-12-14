# Scalar KSA and KBWT harness bridge

From the merged candidate root run `research/native59/adapter/check.sh /path/to/kolmo`.
The argument is a local Git repository containing Claude's PR #149 commit
`a17e897820d26f779a4a292ae178a443b9196d21`, defaulting to the enclosing project
two directories above the clone. The script exports only the independent
harness, input generator, oracle and vectors to a temporary directory.
It filters vectors to input, suffix array and BWT records and runs quick mode.
The test compares mathematical outputs including primary and sampled rows.
The summary's encoder-identity tallies refer to other codec stages.

The adapter ignores thread counts. Test-only sampling records the one-based
rank of offsets divisible by the stride. The inverse checks all sample ranges,
then uses only the primary row. In-place requests use an additional n-byte
temporary output. Neither the samples nor this copy are part of codec 59.
This check does not qualify threading, wire compatibility, or performance.

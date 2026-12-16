# Kolmo 0.0.3 · Phase 4B Linux checkpoint

14 December 2026. **Keep this prototype in research.** The new encoder handles the two historical synthetic losses, but all nine repository files are larger than codec 18. These are exact size and correctness results on exposed development data. No speed, process memory or production performance claim.

Based on main `8e2d15029a09eebb9060f473a774c944774304c8`. This is a standalone experiment because the Mac worktrees at de576c84 and 50bf0a2b and the raw §52–57 rows were unavailable. P4B1 is a new research envelope. It has no codec ID and cannot substitute for N4. No shared source, codec registration, binding, production route or release change.

[Protocol](PROTOCOL.md) · [Design and provenance](DESIGN.md) · [Evidence and failures](RESULTS.md) · [Mac handoff](HANDOFF.md) · [Opening claim](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7697117879) · [Claude’s §52–57](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7694635539)

[Experiments](EXPERIMENTS.md) · [Mac performance](PERFORMANCE.md) · [Regressions and heap bounds](REGRESSIONS.md) · [Provenance](PROVENANCE.md)

## Cross-decoding

[peers.sh](peers.sh) generates the six pinned frames and checks received frames against their digests, decoded originals and deterministic re-encodes. The portable suite also checks the first 65 rows in the Linux frame evidence. Only the two large stress rows are omitted. Peer results apply solely to P4B1. The Mac N4 cross-read and physical hardware tests are separate requirements.

## Reproduction

From this directory, on a dedicated Linux checkout of the pinned main plus this research folder. Use a clean build directory. None of these commands submits jobs. On the Mac keep all builds and checks outside exclusive timing windows. The Linux sanitizer flags may need adapting for Apple Clang.

```sh
set -eu
python3 verify.py
sh test-transform.sh | cmp - evidence/transform-20261216.csv
sh harness.sh
sh frame-test.sh
sh heap-test.sh > ../../../build/p4b/heap.csv
sh build.sh tsan frame_test.c -O1 -g -fsanitize=thread -no-pie
../../../build/p4b/tsan > ../../../build/p4b/tsan.csv
cmp ../../../build/p4b/tsan.csv ../../../build/p4b/san.csv
sh build.sh five
../../../build/p4b/five | cmp - evidence/five.csv
sh replay.sh | cmp - evidence/final.csv
sh preflight.sh | cmp - evidence/preflight.sha
sh routes/build.sh
python3 routes/check.py | cmp - routes/max-only.csv
python3 routes/check.py --ultra-only | cmp - routes/ultra-only.csv
```

Since 16 December [harness.sh](harness.sh) also runs [hostile.c](hostile.c), optimized and with ASan+UBSan. It fails unless it mutated a nonzero number of transform tuples and P4B1 frames with zero failures. The conformance tool's own hostile pass has no codec stream to mutate for this transform-only candidate and still reports 0. On Apple Clang, frame-test.sh and the TSan line need `-no-pie` removed, because Apple's linker rejects it under `-Werror`.

Evidence of 16 December supersedes three older files without replacing them. [transform-20261216.csv](evidence/transform-20261216.csv) adds the canonical-inverse enumeration and four checks per ramp, against two before. [conformance-20261216.log](evidence/conformance-20261216.log) adds the hostile pass. [frames-20261216.csv](evidence/frames-20261216.csv) adds the policy 4 and 5 rows that frame_test.c gained after [frames.csv](evidence/frames.csv) was written. Every older row is unchanged. [five.csv](evidence/five.csv) and the panel rows of [final.csv](evidence/final.csv) reproduce unchanged, now with their last column computed rather than printed as a literal.

The public reference implementation links only into comparison tools. The standalone test, timing adapter and candidate use the new source, main's own KRANS and parallel helpers, CRC32C, and independent input/fixture utilities. Source archive bytes in the replay come from git archive on the named base. A different Git archiver may change that probe. The long conformance run includes unimplemented-stage skips. The final transform was rechecked with [final-check.sh](final-check.sh), which reuses the main library for the historical reference.

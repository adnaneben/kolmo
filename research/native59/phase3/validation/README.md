# Phase 3 overnight validation • 14 December 2026, Riyadh

**Keep codec 59 in research.** On twelve additional repository files, the fixed adaptive recipe grew output by 5,282 bytes (1.80%) against default codec 18. Eight files regressed. No production routing, model, timing package, shared file, release gate or acceptance criterion changed.

## Record

1. Read the [Phase 3 checkpoint](../README.md) and [timing request](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7680555595). [Claimed validation only](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7680598527). Committed the [protocol](PLAN.md) and [file list](inputs.txt) at a9a6065c before measuring them.
2. Verified the native package and its A/A copy, the reference binary, the source manifest and source blobs against 3e56814c8681199d614523a870a0e0cb554021a9. [Reproduced](replay.txt) both synthetic tables byte for byte. Both builds passed 4,844 pipeline trials with fingerprint 77b99701. The log omits temporary directory prefixes.
3. [Compared five recipes](cross.tsv) on all twelve whole files at c89c88f26e4998b1166c3957dfc8df06e790a025. Reported [the regressions on #57](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7680621334) before any further experiments. No tuning.
4. [Checked all 39 synthetic inputs](frozen.tsv) with the fixed adaptive recipe in separate processes. Across both sets, all 99 input and recipe pairs produced identical frames on macOS ARM64 and macOS x86-64 via Rosetta. Each build decoded the other build's frame exactly. The twelve sampled repository cases also passed four-worker decoding. Native x86-64 hardware remains outstanding.
5. Rechecked Claude's queue and [earlier timing evidence](window2-cells.tsv). No Phase 3 paired timing results were available at this checkpoint. No local timings were run.

## Size evidence

Count full frames including the 24-byte native header, capped at the original length by external raw fallback. Exclude the common container overhead. The two synthetic sets use the best of five frozen reference configurations or raw. The repository set uses the default codec 18 reference or raw. Keep the sets separate. All are development evidence. Sealed qualification is outstanding.

| Set and recipe | Codec 18 bytes | Native bytes | Delta | Wins / losses / ties |
|---|---:|---:|---:|---:|
| 30 original, adaptive | 517,254 | 496,895 | −20,359 | 15 / 0 / 15 |
| 9 larger, adaptive | 2,723,202 | 2,412,663 | −310,539 | 6 / 2 / 1 |
| 12 repository, adaptive | 292,779 | 298,061 | +5,282 | 3 / 8 / 1 |
| 12 repository, mixed | 292,779 | 298,061 | +5,282 | 3 / 8 / 1 |
| 12 repository, fast | 292,779 | 304,507 | +11,728 | 2 / 9 / 1 |
| 12 repository, split | 292,779 | 298,553 | +5,774 | 3 / 8 / 1 |
| 12 repository, sampled | 292,779 | 298,681 | +5,902 | 3 / 8 / 1 |

The two [large losses](../scale.tsv) remain runs (+728) and skew (+2,154). On repository files, the JSONL and PNG together account for 3,520 bytes of the 5,282-byte net increase. The one tie used raw on both sides. The native JPEG frame alone was 12,683 bytes.

| Repository file | Raw | Codec 18 | Adaptive with fallback | Delta |
|---|---:|---:|---:|---:|
| README.md | 23,569 | 9,120 | 9,050 | -70 |
| FORMAT.md | 178,316 | 53,090 | 53,454 | +364 |
| Makefile | 29,947 | 6,426 | 6,798 | +372 |
| src/cli/cli.c | 72,005 | 17,784 | 18,212 | +428 |
| tests/check_v12_frames.py | 2,530 | 1,246 | 1,158 | -88 |
| docs/paper/data/archivers.jsonl | 141,617 | 24,038 | 26,310 | +2,272 |
| docs/paper/data/holdout-panel.json | 61,497 | 11,814 | 12,207 | +393 |
| benchmark/effectmap/validation/pr121/cells.csv | 62,744 | 12,618 | 13,025 | +407 |
| benchmark/ledger/sizes.tsv | 65,294 | 25,894 | 25,934 | +40 |
| benchmark/electricity/decision.png | 127,558 | 116,924 | 118,172 | +1,248 |
| tests/jpeg/base444.jpg | 12,659 | 12,659 | 12,659 | 0 |
| tests/khash64_vectors.txt | 3,489 | 1,166 | 1,082 | -84 |

## Memory and timing

Each synthetic operation ran in a fresh process with the pinned input generator from a17e8978. Darwin peak RSS includes resident allocations, executable and runtime costs, generator and test buffers. Reserved scratch can remain untouched. The largest observed RSS occurred on the 8 MiB text case in each column.

| Architecture | Encode peak MiB | Decode peak MiB |
|---|---:|---:|
| ARM64 | 33.09 | 36.89 |
| x86-64 via Rosetta | 34.48 | 38.32 |

The largest requested arenas on this set were 48.23 MiB for encoding and 39.38 MiB for decoding on the 9 MiB LZP case. These diagnostics cannot establish a planner cap, paired improvement, or the 128 MiB production bound. See [workspace accounting](../DESIGN.md).

[Claude's window 2](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7678108608) covered Phase 2 only. All 552 runs restored, but 40 of 46 cells were flagged for timing overlap, load or A/A spread. The table keeps every flag. Its six empty final fields use quoted empty strings. The original file digest is checked by verify.py. The old output equality column records equal lengths only. Unflagged 32 MiB tar forward and inverse wall ratios were 4.191× and 19.949× reference. The 128 MiB tar inverse ratio was 18.098×. Require paired Phase 3 measurements, frame hashes and per-case review before drawing speed conclusions.

## Reproduction

Run from research/native59/phase3. The first command checks saved evidence offline. The remaining commands require an idle Mac queue, the reference checkout and the frozen sibling package native59-phase3-window1. Set REVIEW to Claude's corresponding review directory. Leave official timing to Claude.

```sh
python3 validation/verify.py
export QUEUE_LOG="$REVIEW/evidence/quiet-window.log"
ref="$REVIEW/independence/baseline-c89c88f2/bin/stage_bench-ref"
out=$(mktemp -d)
validation/replay.sh
python3 validation/cross.py "$ref" "$QUEUE_LOG" > "$out/cross.tsv"
cmp validation/cross.tsv "$out/cross.tsv"
python3 validation/frozen.py ../../../../.. "$QUEUE_LOG" > "$out/frozen.tsv"
cut -f1-7 "$out/frozen.tsv" > "$out/stable.tsv"
cut -f1-7 validation/frozen.tsv | cmp - "$out/stable.tsv"
```

RSS varies across runs. Compare it by case. The committed tables retain the observed values.

## Astra Light continuation prompt

Continue Kolmo 0.0.3 on codex/native-independence-integration in work/native59 from the verified Phase 3 validation checkpoint. Read research/native59/phase3/validation/README.md and the latest #57 comments. Verify saved results with validation/verify.py from the phase3 directory. Collect Claude's paired Phase 3 measurements for the frozen 3e56814c build, review every timing flag and RSS by case, and arrange physical x86-64 validation with Claude. Preserve the eight repository losses and both scale losses, all prior branches and evidence, and the two mandatory freeze gates covering the eight SQLite/GIF dispositions and native replacement, qualification and removal. Report gaps on #57. No tuning, shared edits, independent timing, acceptance changes, tagging or publication.

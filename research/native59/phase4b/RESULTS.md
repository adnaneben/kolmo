# Phase 4B decisions and evidence

**Do not promote the complete encoder.** All 18 inputs are exposed development cases. All 108 final policy/input combinations restored exactly. The original Phase 3 and 4 binaries were not run. These Linux byte counts exclude the outer Kolmo container and charge the complete research frame or raw, whichever is smaller, against default codec 18 or raw. The small and large columns force a transform except for incompressible fallback. The selected policy is the fixed, single-sort policy 4, without any case-specific choice among the six runs.

| Panel | Default 18 | 1 MiB | 4 MiB | Automatic | With copies | With prediction | Wins / losses / ties vs 18 |
|---|---:|---:|---:|---:|---:|---:|---:|
| Eight synthetic | 2,109,646 | 2,279,013 | 2,278,799 | 2,018,096 | 1,932,289 | 1,932,289 | 6 / 1 / 1 |
| Nine repository | 1,315,596 | 1,659,819 | 1,408,652 | 1,408,652 | 1,404,979 | 1,396,070 | 0 / 9 / 0 |
| Source archive | 722,830 | 822,652 | 778,976 | 778,976 | 771,323 | 771,323 | 0 / 1 / 0 |

- **Known losses.** Reproduced all [ten codec 18 outputs](evidence/five.csv) against their pinned input and encoded FNV fingerprints, sizes and restores. On runs:1048577:16 the best of five was 1,762 B and direct runs used 1,633 B (−129 B). On skew:3000000:20 the best was 417,480 B and the static path used 406,370 B (−11,110 B). These are independent experiments. The frozen N4 results of +728 B and +2,154 B are unchanged.
- **Copy policy.** Relative to the corrected no-copy policy the changes were −40,160 B on synthetic text, −45,596 B on long copies, −51 B on period, −3,673 B on mixed.bin and −7,653 B on the source archive. Synthetic text still lost by 4,817 B against codec 18. The largest repository loss was code.x86 at +23,004 B. The source archive lost 48,493 B. The raw choice caused a tie on random.
- **Prediction.** Static differences saved 8,909 B over the copy policy on gray-big.pgm yet remained 10,381 B above codec 18. The three-value mean variant matched the prior policy hashes on all 18 cases. Keep the simpler control. A separate purpose-built smooth input exercises the alternative. No measured performance advantage follows from fewer transforms.
- **Block cost.** On mixed.bin independent 1 MiB blocks used 466,316 B versus 210,860 B with the larger history. Smaller blocks can increase available parallelism but sacrifice cross-boundary context.

[First attempt](evidence/attempt1.csv) · [Corrected control](evidence/attempt2.csv) · [Prediction trial](evidence/attempt3.csv) · [Final replay](evidence/final.csv)

## Checks and failure record

- The first static entropy attempt reserved n bytes when KRANS requires its full bound at entry. Five inputs took an unintended raw fallback. After correcting the reservation and the independence test, their smaller results were retained separately. No old row was overwritten.
- [Transform suite](evidence/transform.csv) covered all 65,535 binary words of lengths 0–15 and structured ramps around the 24-bit boundary through 128 MiB. The final code also checks the reserved link. The 128 MiB whole-frame test is a distinct zero input.
- [#149](evidence/conformance.log) ran the SA and BWT slots. 1,426 checks passed, 1,336 skipped. The quick ASan/UBSan run passed 799 and skipped 1,144. No full-pipeline slot was registered in that adapter. The separate frame test covers the new envelope. Initial [LeakSanitizer startup failed](evidence/first149.log) in this environment. Leak detection was disabled for subsequent ASan runs. Leak freedom is unverified.
- [Final frame suite](evidence/final-threads.log) checked 154 optimised and 142 sanitised cross-thread restorations, 62 one-byte-short refusals and 4,960 altered frames per build. All nine modes ran. The [first fixture](evidence/coverage-failure.log) failed to exercise the mean predictor because the deterministic alternating input selected a different path. A generated noisy ramp corrected the fixture. [ThreadSanitizer](evidence/thread-sanitizer.log) passed the 142-check subset. [Frame records](evidence/final-threads.csv) include T1/2/4/8/10/16, with the thread count varying independently of block placement.
- 16 December: the inverse now rejects non-canonical tuples itself (review finding B153-1, [design](DESIGN.md)). The new exhaustive test ran 1,403,510 binary tuples through n=8 at steps 2, 4 and 8, and accepted exactly the 1,530 canonical ones. The new [hostile pass](evidence/conformance-20261216.log) mutated 23,373 streams optimized and 9,341 under ASan+UBSan. It found 0 failures, and no accepted tuple or frame differed from its original. The old inverse failed both tests.
- The reduced-copy and packed-rank concepts require independent timing before adoption. The benchmarks in Claude's §52–57 apply only to the older Mac builds.

## Route follow-ups on pinned main

The two patch variants are mutually exclusive. They change existing routing in temporary checkouts only. Both retain the normal frame comparison. The first build script asked git archive for an absent vendor directory. Removing that unused argument fixed preparation. GCC emitted the existing table.c vector ABI warning. Never infer speed from these untimed builds.

- **SQLite.** Probe at the first layout, free it before normal coding, and rebuild only if eligible. The [20 comparisons](routes/max-only.csv) across 12 databases matched stock bytes. This is separate from Claude's KSQL v2 predictor and early-stop measurements. The code does not instrument avoided layouts or prove a speedup.
- **GIF.** [Max-only](routes/max-only.csv) kept just the nested level-9 pass when available. Reject this approach. Four of five default -Ue cases grew by 413–2,423 B. [Ultra-only](routes/ultra-only.csv) omitted the nested level-9 pass. All 16 cases matched stock bytes including tested 256 and 512 MiB caps, T1/T4 and level controls. The stock decoder read every output. This small sample contains four generated GIFs and a repository seed, including a repeated image control. It does not establish that Ultra-only universally beats level 9. Wider data, caps and paired RSS/timing are needed. The historical experimental GIF failures in §55 remain open.

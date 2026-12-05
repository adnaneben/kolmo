# Effect map: pr37 against main

**Verdict: ROUTE (passes on some conditions only: gate it)**

- middle tier: mixed: 2 of 40 cells pass
- gain of 0.5% or more on: code, numeric, tar, tsv, weights
- suggested gate: none: no condition where it wins on dev; in any case keep it where it removes an inversion: tar S2 -7>-6
- cells: FAIL 29, KEEP-ID 2, NEUTRAL 50, TRADE 9

## Builds and method

- A: `/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-main` sha256 `b67bbddb88d78d26` env {}
- B: `/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-pr37` sha256 `74110accc6d15430` env {}
- A2: `/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-main` sha256 `b67bbddb88d78d26` env {}
- cost basis: **wall** (wall time, interleaved rounds under timed.sh)
- 108 condition rows (file x level x threads); arms A, B and A2 (A again) rotate per round; speed ratios inside the A/A band count as 1.00
- command: `/Users/adnanbenali/Projects/kolmo/.claude/worktrees/optimistic-allen-fdcd30/benchmark/effectmap/effectmap.py run --mode timing --locked --out /Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/pr37 --a main=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-main --b pr37=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-pr37 --levels 6,7 --sets dev --size-classes S2 --cuts `

## Never allowed

- level inversions (threads 1, >0.5% and >16 B): A 1, B 0
  - removed -7>-6 canterbury (tar S2, +1.64% on A)
- violations: 0
- to confirm in the timed run (not counted yet): 3
  - RSS 1.12x (median file 1.12x, n=1) at -7: log S2 T4
  - RSS 1.14x (median file 1.14x, n=1) at -7: log S2 T10
  - RSS 1.14x (median file 1.14x, n=1) at -7: tar S2 T10

## Memory (median peak footprint of the encoder, MB)

| level | threads | size | files | A | B | A2 |
|---|---|---|---:|---:|---:|---:|
| 6 | 1 | S2 | 90 | 68.0 | 68.0 | 68.0 |
| 6 | 4 | S2 | 90 | 75.9 | 75.9 | 75.9 |
| 6 | 10 | S2 | 90 | 77.8 | 78.1 | 77.7 |
| 7 | 1 | S2 | 90 | 68.6 | 68.5 | 68.6 |
| 7 | 4 | S2 | 90 | 77.8 | 78.6 | 77.6 |
| 7 | 10 | S2 | 90 | 80.2 | 80.7 | 79.6 |

## A/A noise band (p95 of |A/A2 - 1| per threads and size class, pooled over levels)

| level | threads | size | enc | dec | comb | rss |
|---|---|---|---:|---:|---:|---:|
| all | 1 | S2 | 1.00% | 2.33% | 1.00% | 2.00% |
| all | 4 | S2 | 1.00% | 4.81% | 1.00% | 2.00% |
| all | 10 | S2 | 1.00% | 2.71% | 1.00% | 2.00% |

## Effect per type, size class and level (threads 1)

bytes: B/A - 1 (sum over files; negative = smaller). enc: B's encode speed change (positive = faster; the raw geometric mean, with the A/A band in brackets).

| type | size | files | -6 bytes | -6 enc | -7 bytes | -7 enc |
|---|---|---:|---:|---:|---:|---:|
| code | S2 | 1 | +0.000% | -32.1% (±1.0) | +0.000% | -42.9% (±1.0) |
| csv | S2 | 2 | +0.000% | +0.8% (±1.0) | +0.000% | +0.3% (±1.0) |
| exe | S2 | 1 | +0.000% | +0.0% (±1.0) | +0.000% | -0.1% (±1.0) |
| genomics | S2 | 1 | +0.000% | +0.0% (±1.0) | +0.000% | +0.4% (±1.0) |
| img16 | S2 | 1 | +0.000% | +0.6% (±1.0) | +0.000% | -5.2% (±1.0) |
| img8 | S2 | 2 | +0.000% | -9.6% (±1.0) | +0.000% | -7.8% (±1.0) |
| json | S2 | 1 | +0.000% | +0.2% (±1.0) | +0.000% | +0.8% (±1.0) |
| log | S2 | 1 | +0.000% | -32.6% (±1.0) | +0.000% | -35.4% (±1.0) |
| numeric | S2 | 1 | -0.040% | -25.3% (±1.0) | -0.019% | -5.3% (±1.0) |
| tar | S2 | 1 | +0.000% | -33.7% (±1.0) | -1.636% | -42.4% (±1.0) |
| text | S2 | 1 | +0.000% | +0.2% (±1.0) | +0.000% | +0.7% (±1.0) |
| tsv | S2 | 1 | +0.000% | +0.4% (±1.0) | +0.000% | +0.1% (±1.0) |
| video | S2 | 1 | +0.000% | +0.1% (±1.0) | +0.000% | -1.9% (±1.0) |
| weights | S2 | 2 | +0.000% | +0.7% (±1.0) | +0.000% | +0.9% (±1.0) |
| xml | S2 | 1 | +0.000% | -0.3% (±1.0) | +0.000% | +0.1% (±1.0) |

## Cells (threads 1)

| level | type | size | n | bytes | enc | dec | comb | rss | class | worst file | why |
|---|---|---|---:|---:|---:|---:|---:|---:|---|---|---|
| 6 | code | S2 | 1 | +0.000% | -32.110% | +0.000% | -31.607% | 1.00 | FAIL | flac-c +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | csv | S2 | 2 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | energy-130col +0.000% |  |
| 6 | exe | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | ooffice-x86 +0.000% |  |
| 6 | genomics | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | srr835775 +0.000% |  |
| 6 | img16 | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | x-ray +0.000% |  |
| 6 | img8 | S2 | 2 | +0.000% | -9.628% | +0.000% | -9.601% | 1.00 | FAIL | retina +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | json | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | api +0.000% |  |
| 6 | log | S2 | 1 | +0.000% | -32.608% | +0.000% | -31.608% | 1.00 | FAIL | loghub +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | numeric | S2 | 1 | -0.040% | -25.285% | +0.000% | -24.968% | 1.00 | TRADE | owid-f64 -0.040% | encode 0.747 < 0.80; 0.040% smaller for 33.8% more encode time (needs 3.384%) |
| 6 | tar | S2 | 1 | +0.000% | -33.680% | +0.000% | -33.181% | 1.00 | FAIL | canterbury +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | text | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | dickens +0.000% |  |
| 6 | tsv | S2 | 1 | +0.000% | +0.000% | +3.129% | +0.000% | 1.00 | KEEP-ID | ghcn-rows +0.000% |  |
| 6 | video | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | akiyo +0.000% |  |
| 6 | weights | S2 | 2 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | bf16-10mb +0.000% |  |
| 6 | xml | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | silesia-xml +0.000% |  |
| 7 | code | S2 | 1 | +0.000% | -42.887% | +0.000% | -42.526% | 1.00 | FAIL | flac-c +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | csv | S2 | 2 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | energy-130col +0.000% |  |
| 7 | exe | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | ooffice-x86 +0.000% |  |
| 7 | genomics | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | srr835775 +0.000% |  |
| 7 | img16 | S2 | 1 | +0.000% | -5.237% | +0.000% | -5.218% | 1.06 | FAIL | x-ray +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | img8 | S2 | 2 | +0.000% | -7.758% | +0.000% | -7.763% | 1.00 | FAIL | retina +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | json | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | api +0.000% |  |
| 7 | log | S2 | 1 | +0.000% | -35.395% | +0.000% | -35.017% | 1.00 | FAIL | loghub +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | numeric | S2 | 1 | -0.019% | -5.321% | +4.291% | -5.300% | 1.00 | TRADE | owid-f64 -0.019% | 0.019% smaller for 5.6% more encode time (needs 0.562%) |
| 7 | tar | S2 | 1 | -1.636% | -42.362% | +0.000% | -42.076% | 1.00 | TRADE | canterbury -1.636% | encode 0.576 < 0.80; 1.636% smaller for 73.5% more encode time (needs 7.350%) |
| 7 | text | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | dickens +0.000% |  |
| 7 | tsv | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | ghcn-rows +0.000% |  |
| 7 | video | S2 | 1 | +0.000% | -1.949% | +0.000% | -1.951% | 1.00 | FAIL | akiyo +0.000% | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | weights | S2 | 2 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | bf16-10mb +0.000% |  |
| 7 | xml | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | silesia-xml +0.000% |  |

## Threads 4 and 10: cells whose class differs from threads 1 (9)

| level | type | size | threads | enc | dec | class (T1) | class | why |
|---|---|---|---:|---:|---:|---|---|---|
| 6 | genomics | S2 | 4 | -1.014% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | img16 | S2 | 4 | -4.508% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | img16 | S2 | 10 | -11.132% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | tsv | S2 | 4 | +0.000% | +0.000% | KEEP-ID | NEUTRAL |  |
| 6 | tsv | S2 | 10 | +0.000% | +0.000% | KEEP-ID | NEUTRAL |  |
| 7 | genomics | S2 | 10 | -1.354% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | video | S2 | 4 | +0.000% | +0.000% | FAIL | NEUTRAL |  |
| 7 | video | S2 | 10 | +0.000% | +0.000% | FAIL | NEUTRAL |  |
| 7 | weights | S2 | 10 | +1.289% | +0.000% | NEUTRAL | KEEP-ID |  |

Full table: `cells.csv` (every level, type, size class and thread count).

## Stacking (sizes, threads 1)

alone: B/A - 1 without the partner; with: (B+partner)/(A+partner) - 1. Rows: each partner's total, then every type that is not plain `stacks`/`none`.

| partner | type | n | alone | with | label |
|---|---|---:|---:|---:|---|
| bwt | (all) | 36 | -0.028% | -0.001% | absorbed |
| bwt | tar | 2 | -0.824% | +0.000% | absorbed |
| klzma | (all) | 36 | -0.028% | -0.001% | absorbed |
| klzma | tar | 2 | -0.824% | +0.000% | absorbed |
| notf | (all) | 36 | -0.028% | -0.025% | stacks |
| stack-bwt | (all) | 36 | -0.028% | -0.001% | absorbed |
| stack-bwt | tar | 2 | -0.824% | +0.000% | absorbed |
| stack-klzma | (all) | 36 | -0.028% | -0.001% | absorbed |
| stack-klzma | tar | 2 | -0.824% | +0.000% | absorbed |
| tf-none | (all) | 36 | -0.028% | +0.000% | absorbed |
| tf-none | numeric | 2 | -0.030% | +0.000% | absorbed |
| tf-none | tar | 2 | -0.824% | +0.000% | absorbed |

## Rules (depth-2 tree on dev, checked on holdout)

Samples: condition rows (file x level x threads) labelled with their cell's class, NEUTRAL left out; win = PASS/KEEP. Features: kind, size class, level. Holdout accuracy: n/a.

| rule | dev rows | dev wins | holdout rows | holdout wins | predicts |
|---|---:|---:|---:|---:|---|
| always | 47 | 3 | 0 | 0 | off |

**Suggested gate:** none: no condition where it wins on dev; in any case keep it where it removes an inversion: tar S2 -7>-6

A gate that changes output bytes must not use thread count; it must be explained (why the change wins there) before it is implemented, and its files added to the CI ledger.

# Effect map: pr121 against main

**Verdict: FAIL (never allowed)**

- middle tier: mixed: 97 of 115 cells pass
- gain of 0.5% or more on: code, csv, exe, genomics, img16, img8, json, log, numeric, tar, text, tsv, video, weights, xml
- suggested gate: on when (kind == log and level == 6) OR (not (kind == log) and not (kind == tsv))
- cells: FAIL 18, KEEP-ID 97, NEUTRAL 20

## Builds and method

- A: `/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-main` sha256 `b67bbddb88d78d26` env {}
- B: `/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-pr121` sha256 `b443680ddc8afe70` env {}
- A2: `/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-main` sha256 `b67bbddb88d78d26` env {}
- cost basis: **wall** (wall time, interleaved rounds under timed.sh)
- 162 condition rows (file x level x threads); arms A, B and A2 (A again) rotate per round; speed ratios inside the A/A band count as 1.00
- command: `/Users/adnanbenali/Projects/kolmo/.claude/worktrees/optimistic-allen-fdcd30/benchmark/effectmap/effectmap.py run --mode timing --locked --out /Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/pr121 --a main=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-main --b pr121=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/effectmap/bins/kolmo-pr121 --levels 5,6,7 --sets dev --size-classes S2 --cuts `

## Never allowed

- level inversions (threads 1, >0.5% and >16 B): A 1, B 1
- violations: 2
  - decode slower beyond noise at -6: video S2 T10 (-3.151% speed)
  - decode slower beyond noise at -7: img16 S2 T10 (-3.878% speed)
- to confirm in the timed run (not counted yet): 3
  - RSS 1.23x (median file 1.23x, n=1) at -7: log S2 T1
  - RSS 1.10x (median file 1.10x, n=1) at -7: log S2 T4
  - RSS 1.15x (median file 1.15x, n=1) at -7: log S2 T10

## Memory (median peak footprint of the encoder, MB)

| level | threads | size | files | A | B | A2 |
|---|---|---|---:|---:|---:|---:|
| 5 | 1 | S2 | 90 | 65.8 | 65.4 | 65.8 |
| 5 | 4 | S2 | 90 | 73.5 | 73.0 | 73.5 |
| 5 | 10 | S2 | 90 | 75.0 | 74.1 | 75.2 |
| 6 | 1 | S2 | 90 | 68.0 | 66.8 | 68.0 |
| 6 | 4 | S2 | 90 | 75.9 | 75.4 | 76.1 |
| 6 | 10 | S2 | 90 | 78.0 | 77.8 | 77.8 |
| 7 | 1 | S2 | 90 | 68.6 | 67.8 | 68.6 |
| 7 | 4 | S2 | 90 | 77.8 | 78.2 | 78.3 |
| 7 | 10 | S2 | 90 | 79.9 | 79.3 | 79.7 |

## A/A noise band (p95 of |A/A2 - 1| per threads and size class, pooled over levels)

| level | threads | size | enc | dec | comb | rss |
|---|---|---|---:|---:|---:|---:|
| all | 1 | S2 | 1.00% | 3.78% | 1.00% | 2.00% |
| all | 4 | S2 | 1.50% | 4.24% | 1.50% | 2.00% |
| all | 10 | S2 | 1.38% | 2.99% | 1.08% | 2.00% |

## Effect per type, size class and level (threads 1)

bytes: B/A - 1 (sum over files; negative = smaller). enc: B's encode speed change (positive = faster; the raw geometric mean, with the A/A band in brackets).

| type | size | files | -5 bytes | -5 enc | -6 bytes | -6 enc | -7 bytes | -7 enc |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| code | S2 | 1 | +0.000% | +20.7% (±1.0) | +0.000% | +24.0% (±1.0) | +0.000% | +18.7% (±1.0) |
| csv | S2 | 2 | +0.000% | +6.1% (±1.0) | +0.000% | +7.6% (±1.0) | +0.000% | +10.7% (±1.0) |
| exe | S2 | 1 | +0.000% | +8.8% (±1.0) | +0.000% | +8.2% (±1.0) | +0.000% | +5.8% (±1.0) |
| genomics | S2 | 1 | +0.000% | +8.2% (±1.0) | +0.000% | +10.1% (±1.0) | +0.000% | +6.6% (±1.0) |
| img16 | S2 | 1 | +0.000% | +8.7% (±1.0) | +0.000% | +7.5% (±1.0) | +0.000% | +3.9% (±1.0) |
| img8 | S2 | 2 | +0.000% | +11.8% (±1.0) | +0.000% | +11.5% (±1.0) | +0.000% | +12.9% (±1.0) |
| json | S2 | 1 | +0.000% | +12.9% (±1.0) | +0.000% | +15.5% (±1.0) | +0.000% | +18.9% (±1.0) |
| log | S2 | 1 | +0.000% | +0.1% (±1.0) | +0.000% | +6.2% (±1.0) | +0.000% | +5.0% (±1.0) |
| numeric | S2 | 1 | +0.000% | +82.3% (±1.0) | +0.000% | +105.7% (±1.0) | +0.000% | +96.0% (±1.0) |
| tar | S2 | 1 | +0.000% | +13.4% (±1.0) | +0.000% | +18.6% (±1.0) | +0.000% | +10.7% (±1.0) |
| text | S2 | 1 | +0.000% | +9.8% (±1.0) | +0.000% | +9.7% (±1.0) | +0.000% | +9.4% (±1.0) |
| tsv | S2 | 1 | +0.000% | +0.1% (±1.0) | +0.000% | +2.6% (±1.0) | +0.000% | +2.0% (±1.0) |
| video | S2 | 1 | +0.000% | -0.6% (±1.0) | +0.000% | +3.3% (±1.0) | +0.000% | +2.9% (±1.0) |
| weights | S2 | 2 | +0.000% | +39.5% (±1.0) | +0.000% | +0.9% (±1.0) | +0.000% | +1.0% (±1.0) |
| xml | S2 | 1 | +0.000% | +11.5% (±1.0) | +0.000% | +13.6% (±1.0) | +0.000% | +15.7% (±1.0) |

## Cells (threads 1)

| level | type | size | n | bytes | enc | dec | comb | rss | class | worst file | why |
|---|---|---|---:|---:|---:|---:|---:|---:|---|---|---|
| 5 | code | S2 | 1 | +0.000% | +20.668% | +0.000% | +19.872% | 1.00 | KEEP-ID | flac-c +0.000% |  |
| 5 | csv | S2 | 2 | +0.000% | +6.101% | +0.000% | +5.663% | 1.00 | KEEP-ID | energy-130col +0.000% |  |
| 5 | exe | S2 | 1 | +0.000% | +8.756% | +0.000% | +8.489% | 1.00 | KEEP-ID | ooffice-x86 +0.000% |  |
| 5 | genomics | S2 | 1 | +0.000% | +8.184% | +0.000% | +7.963% | 1.00 | KEEP-ID | srr835775 +0.000% |  |
| 5 | img16 | S2 | 1 | +0.000% | +8.710% | +0.000% | +8.504% | 1.00 | KEEP-ID | x-ray +0.000% |  |
| 5 | img8 | S2 | 2 | +0.000% | +11.788% | +0.000% | +11.562% | 1.00 | KEEP-ID | retina +0.000% |  |
| 5 | json | S2 | 1 | +0.000% | +12.893% | +0.000% | +12.618% | 1.00 | KEEP-ID | api +0.000% |  |
| 5 | log | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | loghub +0.000% |  |
| 5 | numeric | S2 | 1 | +0.000% | +82.333% | +0.000% | +75.406% | 1.00 | KEEP-ID | owid-f64 +0.000% |  |
| 5 | tar | S2 | 1 | +0.000% | +13.366% | +0.000% | +13.236% | 1.00 | KEEP-ID | canterbury +0.000% |  |
| 5 | text | S2 | 1 | +0.000% | +9.815% | +0.000% | +9.582% | 1.00 | KEEP-ID | dickens +0.000% |  |
| 5 | tsv | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | ghcn-rows +0.000% |  |
| 5 | video | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | akiyo +0.000% |  |
| 5 | weights | S2 | 2 | +0.000% | +39.514% | +0.000% | +38.105% | 1.00 | KEEP-ID | bf16-10mb +0.000% |  |
| 5 | xml | S2 | 1 | +0.000% | +11.543% | +0.000% | +11.101% | 1.00 | KEEP-ID | silesia-xml +0.000% |  |
| 6 | code | S2 | 1 | +0.000% | +23.961% | +0.000% | +23.248% | 1.00 | KEEP-ID | flac-c +0.000% |  |
| 6 | csv | S2 | 2 | +0.000% | +7.594% | +0.000% | +7.161% | 1.00 | KEEP-ID | energy-130col +0.000% |  |
| 6 | exe | S2 | 1 | +0.000% | +8.179% | +0.000% | +8.014% | 1.00 | KEEP-ID | ooffice-x86 +0.000% |  |
| 6 | genomics | S2 | 1 | +0.000% | +10.137% | +0.000% | +10.004% | 1.00 | KEEP-ID | srr835775 +0.000% |  |
| 6 | img16 | S2 | 1 | +0.000% | +7.508% | +0.000% | +6.927% | 1.00 | KEEP-ID | x-ray +0.000% |  |
| 6 | img8 | S2 | 2 | +0.000% | +11.539% | +0.000% | +11.417% | 1.00 | KEEP-ID | retina +0.000% |  |
| 6 | json | S2 | 1 | +0.000% | +15.526% | +0.000% | +15.108% | 1.00 | KEEP-ID | api +0.000% |  |
| 6 | log | S2 | 1 | +0.000% | +6.207% | +0.000% | +5.969% | 1.00 | KEEP-ID | loghub +0.000% |  |
| 6 | numeric | S2 | 1 | +0.000% | +105.657% | +0.000% | +101.505% | 1.00 | KEEP-ID | owid-f64 +0.000% |  |
| 6 | tar | S2 | 1 | +0.000% | +18.594% | +0.000% | +17.963% | 1.00 | KEEP-ID | canterbury +0.000% |  |
| 6 | text | S2 | 1 | +0.000% | +9.721% | +0.000% | +9.533% | 1.00 | KEEP-ID | dickens +0.000% |  |
| 6 | tsv | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.07 | NEUTRAL | ghcn-rows +0.000% |  |
| 6 | video | S2 | 1 | +0.000% | +3.282% | +0.000% | +3.203% | 1.00 | KEEP-ID | akiyo +0.000% |  |
| 6 | weights | S2 | 2 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | bf16-10mb +0.000% |  |
| 6 | xml | S2 | 1 | +0.000% | +13.552% | +0.000% | +13.219% | 1.00 | KEEP-ID | silesia-xml +0.000% |  |
| 7 | code | S2 | 1 | +0.000% | +18.674% | +0.000% | +18.345% | 1.00 | KEEP-ID | flac-c +0.000% |  |
| 7 | csv | S2 | 2 | +0.000% | +10.750% | +0.000% | +10.708% | 1.00 | KEEP-ID | energy-130col +0.000% |  |
| 7 | exe | S2 | 1 | +0.000% | +5.805% | +0.000% | +5.707% | 1.00 | KEEP-ID | ooffice-x86 +0.000% |  |
| 7 | genomics | S2 | 1 | +0.000% | +6.560% | +0.000% | +6.505% | 1.00 | KEEP-ID | srr835775 +0.000% |  |
| 7 | img16 | S2 | 1 | +0.000% | +3.869% | +0.000% | +3.841% | 1.00 | KEEP-ID | x-ray +0.000% |  |
| 7 | img8 | S2 | 2 | +0.000% | +12.943% | +0.000% | +12.805% | 1.00 | KEEP-ID | retina +0.000% |  |
| 7 | json | S2 | 1 | +0.000% | +18.913% | +0.000% | +18.730% | 1.00 | KEEP-ID | api +0.000% |  |
| 7 | log | S2 | 1 | +0.000% | +5.038% | +0.000% | +4.946% | 1.23 | FAIL | loghub +0.000% | RSS 1.23x > 1.1 |
| 7 | numeric | S2 | 1 | +0.000% | +96.031% | +0.000% | +95.533% | 1.00 | KEEP-ID | owid-f64 +0.000% |  |
| 7 | tar | S2 | 1 | +0.000% | +10.666% | +0.000% | +10.572% | 1.00 | KEEP-ID | canterbury +0.000% |  |
| 7 | text | S2 | 1 | +0.000% | +9.390% | +0.000% | +9.289% | 1.00 | KEEP-ID | dickens +0.000% |  |
| 7 | tsv | S2 | 1 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | ghcn-rows +0.000% |  |
| 7 | video | S2 | 1 | +0.000% | +2.851% | +0.000% | +2.854% | 1.09 | KEEP-ID | akiyo +0.000% |  |
| 7 | weights | S2 | 2 | +0.000% | +0.000% | +0.000% | +0.000% | 1.00 | NEUTRAL | bf16-10mb +0.000% |  |
| 7 | xml | S2 | 1 | +0.000% | +15.704% | +0.000% | +15.545% | 1.00 | KEEP-ID | silesia-xml +0.000% |  |

## Threads 4 and 10: cells whose class differs from threads 1 (22)

| level | type | size | threads | enc | dec | class (T1) | class | why |
|---|---|---|---:|---:|---:|---|---|---|
| 5 | exe | S2 | 4 | -10.778% | +0.000% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 5 | exe | S2 | 10 | +0.000% | +0.000% | KEEP-ID | NEUTRAL |  |
| 5 | genomics | S2 | 4 | -5.055% | +0.000% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 5 | img16 | S2 | 10 | -6.397% | +0.000% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 5 | log | S2 | 4 | -5.178% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 5 | log | S2 | 10 | -8.417% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 5 | tsv | S2 | 4 | -3.922% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 5 | tsv | S2 | 10 | -9.520% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 5 | video | S2 | 10 | -13.447% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | exe | S2 | 4 | -4.543% | +0.000% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | genomics | S2 | 4 | +0.000% | +0.000% | KEEP-ID | NEUTRAL |  |
| 6 | img16 | S2 | 10 | -5.724% | +0.000% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | text | S2 | 10 | +0.000% | +0.000% | KEEP-ID | NEUTRAL |  |
| 6 | tsv | S2 | 10 | -6.834% | +0.000% | NEUTRAL | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 6 | video | S2 | 4 | +0.000% | +0.000% | KEEP-ID | NEUTRAL |  |
| 6 | video | S2 | 10 | -7.890% | -3.151% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | exe | S2 | 4 | +0.000% | +0.000% | KEEP-ID | NEUTRAL |  |
| 7 | genomics | S2 | 4 | -2.540% | +0.000% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | img16 | S2 | 4 | -9.732% | +0.000% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | img16 | S2 | 10 | -9.600% | -3.878% | KEEP-ID | FAIL | byte-identical frames, slower beyond noise: cost with no gain |
| 7 | tar | S2 | 10 | +0.000% | +0.000% | KEEP-ID | NEUTRAL |  |
| 7 | tsv | S2 | 4 | +2.736% | +0.000% | NEUTRAL | KEEP-ID |  |

Full table: `cells.csv` (every level, type, size class and thread count).

## Stacking (sizes, threads 1)

alone: B/A - 1 without the partner; with: (B+partner)/(A+partner) - 1. Rows: each partner's total, then every type that is not plain `stacks`/`none`.

| partner | type | n | alone | with | label |
|---|---|---:|---:|---:|---|
| notf | (all) | 54 | +0.000% | +0.000% | none |
| stack-klzma | (all) | 54 | +0.000% | +0.000% | none |
| tf-none | (all) | 54 | +0.000% | +0.000% | none |

## Rules (depth-2 tree on dev, checked on holdout)

Samples: condition rows (file x level x threads) labelled with their cell's class, NEUTRAL left out; win = PASS/KEEP. Features: kind, size class, level. Holdout accuracy: n/a.

| rule | dev rows | dev wins | holdout rows | holdout wins | predicts |
|---|---:|---:|---:|---:|---|
| kind == log and level == 6 | 3 | 3 | 0 | 0 | on |
| kind == log and not (level == 6) | 5 | 0 | 0 | 0 | off |
| not (kind == log) and kind == tsv | 4 | 1 | 0 | 0 | off |
| not (kind == log) and not (kind == tsv) | 124 | 114 | 0 | 0 | on |

**Suggested gate:** on when (kind == log and level == 6) OR (not (kind == log) and not (kind == tsv))

A gate that changes output bytes must not use thread count; it must be explained (why the change wins there) before it is implemented, and its files added to the CI ledger.

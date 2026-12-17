# phase4j CHANGES, lane I (Claude, 2026-12-17/18): frame decisions

Lane I of round 2 of the native performance programme. Start: `claude/p4j-f` (64a28fa7). Every change carries a
`CLAUDE 2026-12-17 (lane I):` comment in the code. Full report, with every measurement and the attempts that failed:
`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/I.md`.

**How the numbers were taken.** `bench/bench.py`, `BENCH_REPS=3` (median of three by cycles), one thread, one process
per direction, `/usr/bin/time -l`, Apple-silicon Mac; rows `bench/rows-p4j-i.tsv` (30 panel files; p4j-f-mix,
p4j-f-fast re-measured in the same run, and c18). The metric is **cycles**. The machine was busy (other lanes; load
up to 15): the A/A of p4j-f-mix between lane F's run and this one is 0.977 (enc) / 0.943 (dec) in total and 0.82 to
1.63 per file, so per-file cycle differences below about 1.3x and total differences below about 6% are noise. Where a
difference mattered it was re-measured interleaved (p4j-f, p4j-i, p4j-f, ... five times each, median).

No library source was consulted. The techniques are textbook: block-sorting with independent blocks (Burrows and
Wheeler 1994), trial coding with a cheap screen, a run-count statistic to choose a model order.

## Frame format

No new version. Three changes, all in `FORMAT.md` (top note, header table, "Long runs", Memory, Threads):

1. The decoder accepts any equal split of n into k blocks, 1 <= k <= ceil(n / 32 MiB) (`j_valid_block()`); the
   encoder writes k = 1 up to 64 MiB and k = 2 above. Every frame lanes C to F wrote stays valid and decodes as
   before (checked: p4j-f frames of webster, akiyo and devstral, policies 7, 9, 12, decoded by p4j-i at 1 and 4
   threads). A lanes C-F decoder refuses the new frames above 32 MiB; no valid frame changed meaning.
2. lanes/F-verify.md finding 1 closed: versions 1 and 2 refuse a run of exactly 2^23 - 1 in a run-coded stream
   (`runs.h` `runs_j_plain_decode()`), so the relabelled 1/2 form of a version 3/4 frame is refused. The encoder
   never wrote such a 1/2 frame (it writes 3/4 for any run of 2^23 - 1 or more), so no frame it writes changes.
3. Policy 12 (auto) now chooses strong, fast or mix per block by runs per byte of the column (`auto_coder()`); the
   coder byte already allowed 3 (fast). Policy-12 frames change bytes; the format does not.

## Changes and numbers

| change | file | bytes | cycles (encode unless said) |
|---|---|---|---|
| I1 blocks up to 64 MiB (`J_ONE`, `j_enc_count()`, `j_valid_block()`) | frame.c | webster mix 6,820,835 -> 6,591,336 (-3.36%), akiyo 8,891,208 -> 8,650,697 (-2.71%), devstral 24,096,214 -> 24,219,709 (**+0.51%**) | interleaved, p4j-i/p4j-f: akiyo 1.055, webster 1.132, devstral 1.078 (one larger sort) |
| I2 DIRECT_RUN tried in the exact trial only when >= half the bytes repeat their predecessor | frame.c | identical frames (27 panel files x policies 7, 9, 12; 33 dev files x 7, 9) | in-process encode of 16 KiB files 0.55-0.68 of p4j-f (with I3) |
| I3 B2 (copy trial) before the rest of the prefilter for 256 KiB - 1 MiB blocks; prefilter can pause (`reduce_step()`) | frame.c, copy.h | identical frames | loghub-1m 0.86, xml-1m 0.88 in process |
| I4 auto rule | frame.c | auto vs fast, 30 files: +4,098 bytes (+0.005%) | auto vs fast: enc 0.941, dec 0.998 |
| I5 finding 1 closed | runs.h, frame.c | none | none |

Totals, 30 files, same run (`bench.py sum rows-p4j-i.tsv`):

| codec | out bytes | enc cyc/B | dec cyc/B | enc MiB (max) | dec MiB (max) |
|---|---|---|---|---|---|
| p4j-f-mix (before) | 77,658,809 | 164.2 | 166.1 | 202 | 141 |
| p4j-i-mix | 77,312,294 (-0.45%) | 188.9 | 170.1 | 282 | 219 |
| p4j-f-fast (before) | 77,012,572 | 190.8 | 206.4 | 203 | 142 |
| p4j-i-fast | 76,667,194 (-0.45%) | 215.4 | 209.8 | 283 | 220 |
| p4j-i-auto | 76,671,292 | 202.7 | 209.4 | 282 | 219 |
| c18 | 77,450,761 | 141.8 | 135.4 | 303 | 220 |

The 18 quick files (all below 32 MiB, so I1 does not touch them): p4j-i-mix writes the same bytes as p4j-f-mix,
encode 6,338 -> 6,301 M cycles (0.994), decode 0.987. Small files gain most (bench, same run): kv_small 0.60,
csv-16k 0.78, flac-16k 0.87, loghub-1m 0.88, loghub-16k 0.92, xml-1m 0.92.

## Targets

- Problem 1 (blocks up to 128 MiB within codec 18's encoder memory): **64 MiB**, because one 128 MiB block took 881
  MiB against codec 18's 835. Encoder peak at or below codec 18 on all 30 panel files and on the 32/64/128 MiB +-1
  and 130 MiB inputs. Cost: encode cycles on the files that became one block (above).
- Problem 2 (small-input encode at or below codec 18 on each quick file, bytes +0.1%/+0.5%): bytes met (no change).
  Cycles **not met**: p4j-i-mix is at or below codec 18 on 1 of 18 quick files (kv_small), p4j-i-runs on 6, lite on 7.
  The remaining cost is in the sort and the model (lanes H and G) and in the exact copy-or-plain double coding,
  which cannot be screened without losing bytes (copy loses up to 32% on ghcn-128k and wins up to 4.6% on flac-16k).
- Problem 3 (auto bytes <= fast's at no more cycles): **missed by 4 KB** (+0.005%) at 0.941 encode / 0.998 decode
  cycles. Lane F's auto: -74 KB at 1.051 / 1.082. Three attempts documented in lanes/I.md.
- Problem 4 (finding 1): closed.

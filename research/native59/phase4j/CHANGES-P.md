# Lane P (Claude 2026-12-18): the frame - small files, four threads, encoder memory

CLAUDE 2026-12-18 (lane P): new file, not Codex code. Base: `claude/p4j` at 7514f1ad (round 3, `bench/bin/p4j-r3`).
Report: `.../native-perf-20261217/lanes/P.md`. Bench rows: `bench/rows-p4j-p.tsv` (binary `bench/bin/p4j-p`, codecs
`p4j-p-runs/lite/mix/fast/auto`, with `p4j-r3-lite`, `p4j-r3-mix` and `c18` in the same session).

Encoder only. No frame version, no decoder change. On the 30 panel files every frame of policies 7-12, at 1, 2, 4
and 8 threads, is byte-identical to `p4j-r3`'s (no verdict changed on the panel). One new encoder choice (P7) changes
the frames of 32-64 MiB inputs whose halves are unrelated (none on the panel).

## Changes

| id | where | what | bytes |
|---|---|---|---|
| P1 | `copy.h` `reduce_step()`, `frame.c` `prefilter_args()` | strict prefix test for blocks >= 256 KiB under the trial: the prefilter stops when its output is above 7/8 of the input read at n/8 or at n/4 (was: above 31/32 at n/8 only). A block is taken only at <= 7n/8 - 4, so these runs were wasted (users_noindex: 7.9 c/B of prefilter that was thrown away) | same on the panel; a verdict can change on an input whose prefix copies badly and whose rest copies well |
| P2 | `copy.h` | fast literal loop (no tag/valid branches per byte; stops at the next check, pause, cap or n - 64); tag = hash of the 64-byte window (was its first 8 bytes); rolling hash as `a*33 + (in - out*33^6)` (same value mod 2^32) | identical prefilter output (hash-checked on 8 prefilter-heavy files; whole panel frames identical) |
| P3 | `frame.c` `trial_sample_capped()` | sampled trial reads at most 256 KiB (was n/64: up to 1 MiB). Only blocks above 16 MiB change; every panel verdict is kept (akiyo's DIFFERENCE/COLUMN ratio 1.057, threshold 0.95; feather 2.66) | same on the panel |
| P5 | `frame.c` `PreRun`, `encode()` | block thread share > 1: the prefilter's first step (to the n/8 check) runs on a second thread during the trial; its dictionary and state are handed over when the trial picks a column mode | same (the step is the same function on the same input) |
| P6 | `frame.c` `pack_j()`, `crc.h` | 3+ threads and n >= 1 MiB: the input's CRC on its own thread while the blocks are coded, combined with the header's CRC (`p4j_crc32c_cat()`, CRC-32C linearity; `p4j_multmodp`/`p4j_x8nmodp` were already in `crc.h` under the zlib notice) | same CRC value |
| P7 | `frame.c` `j_enc_split()` | a 32-64 MiB input whose sampled chunks of the first half all differ from those of the second (order-0 histograms, L1 distance >= len/2 for every pair) is two blocks | panel unchanged; the four-file 64 MiB input of R3-verify: 16,437,750 -> 16,143,281 bytes (mix) |

Tried and rejected (lanes/P.md): B2 copy trial at P = 32 or 64 KiB (flips ttf and loghub-1m verdicts); a branch-free
candidate test in the prefilter (slower); B2 before the trial (helps ttf only); a cap on the flat-case sample (zip only,
~0.1%); sequential blocks for a two-block input at 4 threads (four16: 285 instead of 428-442 MiB, but 15-35% more
wall time, also on devstral).

## Before / after

Machine shared with other lanes throughout (load 2.5 to 8). Cycles by `probes-p/abcyc.py`: the binaries run
interleaved, min of N runs per file; A/A pair r3mix/r3mix2 in the same run. bench.py medians from the same day are
in `rows-p4j-p.tsv`, but were too noisy to compare (r3-lite and p-lite differ by 7% in opposite directions on two
codecs that run the same sorter); instructions retired there are stable and agree with abcyc.

**One thread, encode cycles per input byte** (abcyc, 3 runs, min; A/A r3mix vs r3mix2: 0.31% all, 0.36% small, 0.30% larger):

| panel | c18 | r3 mix | p mix | change | r3 lite | p lite | change |
|---|---|---|---|---|---|---|---|
| all 30 | 127.87 | 121.35 / 121.73 | 120.16 | -1.1% | 105.12 | 103.35 | -1.7% |
| 18 small | 134.40 | 139.46 / 139.96 | 137.60 | -1.5% | 119.24 | 118.28 | -0.8% |
| 12 larger | 126.92 | 118.72 / 119.08 | 117.62 | -1.1% | 103.07 | 101.18 | -1.8% |

Six files that looked slower in that run (kv_small_1k, loghub-16k, xml-1m, the parquet file, canterbury, the fastq)
re-run with 9 interleaved runs: p at or below both r3 runs on each (e.g. xml-1m 101.5 vs 101.8 / 101.5).

**Encode instructions per byte** (bench.py, rows-p4j-p.tsv; same bytes on every file):

| panel | r3 mix | p mix | r3 lite | p lite |
|---|---|---|---|---|
| all 30 | 487.0 | 479.1 (-1.6%) | 381.2 | 374.2 (-1.8%) |
| 18 small | 608.1 | 599.3 (-1.4%) | 477.0 | 468.4 (-1.8%) |
| 12 larger | 469.4 | 461.6 (-1.7%) | 367.2 | 360.5 (-1.8%) |

**Four threads, wall** (abcyc AB_THREADS=4 AB_METRIC=wall, 3 runs, mix; r3 vs a build with P1-P6, which writes the
same frames and runs the same code as p4j-p on the panel at 4 threads): totals in MB/s, min of 3 (median):

| panel | r3 | p | change in wall time |
|---|---|---|---|
| all 30 | 44.90 (42.76) | 47.01 (44.45) | -4.5% (-3.8%) |
| 18 small | 28.52 (27.16) | 29.01 (28.29) | -1.7% (-4.0%) |
| 12 larger | 48.99 (46.66) | 51.68 (48.49) | -5.2% (-3.8%) |

Second session, final binary `bench/bin/p4j-p` against `bench/bin/p4j-r3` twice (A/A: 0.3% all, 0.9% small, 0.2% larger):

| panel | r3 / r3 again | p | change in wall time |
|---|---|---|---|
| all 30 | 43.95 / 43.80 (41.32 / 41.07) | 46.61 (43.66) | -5.9% (-5.6%) |
| 18 small | 30.84 / 30.56 (29.51 / 28.76) | 30.29 (29.25) | +1.4% (-0.4%): within the A/A spread |
| 12 larger | 46.85 / 46.75 (43.87 / 43.79) | 50.57 (47.03) | -7.5% (-6.8%) |

Where 4T wall goes (profiler build, ms, mix): webster sort 698 model 144 prefilter 8; akiyo sort 390 model 186
prefilter 51 trial ~15; devstral (two blocks) sort and model; owid_co2.db sort 259 model 102 prefilter 29; fastq sort
272 model 94 prefilter 31; feather sort 192 model 84 prefilter 21 trial ~12. The frame's own part is the prefilter,
the trial and the CRC; P5 and P6 hide most of them, the rest is sort and model.

**Encoder memory** (whole command line, `/usr/bin/time -l` peak footprint, MiB, mix):

| input | threads | c18 enc | r3 enc | p enc | c18 dec | r3 dec | p dec |
|---|---|---|---|---|---|---|---|
| four16 (16 MiB each of webster, akiyo, devstral, feather) | 1 | 376.3 | 403.8 | **268.7** | 275.2 | 337.7 | 209.3 |
| four16 | 4 | 397.2 | 422.8 | 428.3 | 285.6 | 339.4 | 211.1 |
| wa64 (webster + akiyo, first 64 MiB; gen3.py big-67108864) | 1 | 422.7 | 394.2 | 390.3 | 302.7 | 333.1 | 333.1 |
| wa64 | 4 | 441.4 | 407.1 | 405.6 | 313.2 | 334.8 | 334.8 |

Panel encoder peaks (bench rows, mix, one thread): at or below codec 18's on all 30 files (largest: webster 241 MiB;
codec 18's largest 303). Against r3: at or below on 19 files (AppleGothic 105.9 -> 96.6, users 32.0 -> 28.4, akiyo 204.1 ->
197.9), within 0.05 MiB on 8, higher by more than 0.1 MiB on 3 (feather 101.9 -> 103.9, canterbury 18.2 -> 19.3,
loghub-1m 7.6 -> 7.8).

**Auto** (policy 12) against fast, 18 small files, encode cycles (abcyc 5 runs, min): fast 154.65 / 154.40 (A/A),
auto 156.19 (+1.0%); 30 files bytes: -9,898 (all on the small files). The extra cycles are the strong model on the
five small files auto gives to strong (kennedy-xls +20%, loghub_all +13%, audio +12%, xml-1m +11%, loghub-1m +8%);
on the other files auto and fast run the same code (runs count: one pass over the column). Nothing in the frame makes
strong cheaper; auto is not changed (see lanes/P.md: not worth keeping as a separate preset).

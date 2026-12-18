# CHANGES, lane N (round 4): the suffix sort by a different route (Claude, 2026-12-18)

Owned files: `sort.c` (every change carries a `CLAUDE 2026-12-18 (lane N)` comment, marked N1 to N6), new
`probes-n/` (`ls_check.c`, `build.sh`). `transform.h` is unchanged. No frame, format or interface change: the
suffix array of a text is unique (implicit smallest terminal), so every frame is byte-identical to p4j-r3's (checked,
see "Proof"). Notes with all tables: `lanes/N.md` in the programme folder.

Base: `claude/p4j` 7514f1ad (binary `bench/bin/p4j-r3`, sha256 d7126f78...). New binary: `bench/bin/p4j-n`
(sha256 ba78b15c...; the first build, with N1's peak regression, is kept as `bench/bin/p4j-n-v1`), codecs `p4j-n-runs/lite/mix` (KW_POLICY 7/8/9) in `bench/codecs.d/p4j-n.json`.

## What changed, per route

The starting profile (lane H's stage table, `probes-k/build.sh stage_k`, 32 MiB blocks, one thread) showed four
things lanes H and K had not attacked: (1) below the byte level SA-IS recurses through 4 to 7 integer levels whose
reduced strings are nearly all distinct symbols (webster levels 3-5: 91%, 99.7%, 99.7% distinct; devstral level 2:
94.6%), yet each level pays the whole pipeline again; (2) the final seeding of the byte level reads the text at
random for every boundary although their buckets are already implied by their sorted order; (3) the classification
is a serial per-byte dependency with one histogram; (4) the sort runs at about 3 instructions per cycle (measured with
`/usr/bin/time -l` on the stage probe: about 215 instructions per input byte), so data-dependent branches and
instruction counts matter more than memory latency in naming and compaction.

- **N1, prefix doubling for nearly unique reduced strings** (`ls_sort()`, `try_ls()`). When a level's reduced
  string R has at least 55% distinct symbols and a free region for its rank array exists (the slots [m, n-m) of an
  ancestor's order array, unused while the deeper levels run), R's suffix array is computed by Larsson and Sadakane's
  prefix doubling ("Faster suffix sorting", Theoretical Computer Science 387(3), 2007) instead of the SA-IS
  recursion: one bucket sort by the first symbol, then only the groups of equal symbols are refined. The keys of a
  group are read into a buffer before the group is split (the paper splits in place). A work budget (4 element
  visits per symbol) bounds the worst case: past it the code gives up and runs SA-IS on the intact R. The bucket
  array of the first symbol lives in the same free region (the first build allocated it: +8.8 MiB encoder peak on
  devstral; fixed, now -7.0 MiB vs r3). Measured work
  on the 12 larger files: 0.01 to 1.34 visits per symbol. Stage table: webster levels 3+ 0.77 -> 0.27 ns/B, devstral
  levels 2+ 3.14 -> 0.68 ns/B (32 MiB prefixes; on the whole 40.7 MB devstral the sort went 22.5 -> 19.3 ns/B with N1-N4).
  Threshold: at 0.36 distinct (devstral level 1) doubling made the whole sort 4.1 times slower, at 0.44 (webster
  level 2) 9-20% slower; from 0.6 it was faster on every file; 0.45 and 0.60 measured alike.
- **N2, final seeding of the byte level by block moves.** The sorted boundaries are grouped by first byte, so the
  seeding (Codex's loop: put each boundary p at --cursor[T[p]], reading T[p] at random) is one memmove per bucket
  plus clearing; the per-byte boundary counts come from the compaction. fseed 0.37-0.65 -> 0.05 ns/B.
- **N3, word-parallel classification** (`classify_range()`, byte level, one thread and lane K's threaded chunks).
  Masks lt and eq per 64 positions, the S/L recurrence solved as an adder's carry chain on the bit-reversed masks
  (carry-lookahead identity; Baeza-Yates and Gonnet, CACM 35(10) 1992; Myers, JACM 46(3) 1999), four histograms.
  classify 0.45-0.79 -> 0.31-0.35 ns/B. Integer levels unchanged.
- **N4, naming test without data-dependent branches** for substrings that fit one 8-byte load (`newclass()`).
  naming at the byte level -0.1 to -0.2 ns/B on fastq, akiyo, owid_co2.db, devstral; no change on webster.
- **N5 (dropped)**: sweeps split at H_DIST from their end (no clamp of the look-ahead slot) and `p == 0` handled by
  a branch in predflag(): the left-to-right sweeps gained a little, the emitting right-to-left sweep got slower
  (akiyo find_S 2.30 -> 2.68-2.92 ns/B in every round). Reverted; lane H's induce() and predflag() are unchanged.
- **N6, branch-free compaction** after the first induction (store always, advance by the test). compaction, all
  levels: devstral 1.22 -> 0.55-0.61 ns/B, akiyo 0.80 -> 0.30-0.37.

Routes of the brief NOT done: naming fused into the induced sort (designed, see lanes/N.md, estimated net
0.2-0.6 ns/B, not built), deferred-write induction (Wassenberg and Sanders 2011; lane H's batching trial found no
gain and N5 shows the sweeps are sensitive to code shape), two-byte bucket seeding, the improved two-stage sort.

## Numbers (development cycles on a shared machine, not official timing)

`bench/rows-p4j-n.tsv`, BENCH_REPS=3, one thread, r3 and N back to back per file, load 4.4. Output bytes equal.

| codec | all 30 enc / dec cyc/B | 12 larger enc / dec | 18 small enc / dec |
|---|---|---|---|
| p4j-r3-runs | 110.1 / 77.3 | 107.3 / 75.5 | 129.7 / 89.9 |
| p4j-n-runs | 102.6 / 77.2 | 100.1 / 75.6 | 119.4 / 88.0 |
| p4j-n-runs-aa (A/A) | 103.1 / 78.1 | 100.6 / 76.6 | 120.3 / 88.7 |
| p4j-r3-lite | 106.5 / 94.8 | 103.9 / 92.1 | 124.5 / 113.3 |
| p4j-n-lite | 98.4 / 95.1 | 96.0 / 92.6 | 114.4 / 112.3 |
| p4j-r3-mix | 120.8 / 113.4 | 117.6 / 110.5 | 142.5 / 133.3 |
| p4j-n-mix | 111.6 / 113.0 | 108.3 / 109.8 | 134.5 / 134.8 |

Encode (runs): -6.8% all 30, -6.7% the 12 larger (target -15%: **not met**), -7.9% the 18 small; A/A spread 0.5%
(0.75% small). Mix -7.6% / -7.9% / -5.6%. Decode unchanged (no sort in the decoder). Encode instructions per byte
(12 larger, runs) 301.9 -> 283.0. Encoder peak per file: -9.5 to +0.09 MiB. Sort alone (stage table, 32 MiB):
webster 19.26 -> 17.49 ns/B, akiyo 13.30 -> 11.99, devstral 23.43 -> 18.56, fastq 16.80 -> 14.90. Threads: the
4T/1T ratio of the sort is unchanged (N 1.06-1.35x, r3 1.12-1.30x at load 2; target 1.6x **not met**; the integer levels were not
threaded). Tables and the per-route split: lanes/N.md.

## Proof of same output (final sort.c, binary bench/bin/p4j-n)

- Frames identical to p4j-r3: 30 files x policies 7 and 9 x threads 1, 2, 4, 8 (240 of 240, `panel_cmp.sh`), and
  output bytes equal in all 210 bench rows.
- 200 repeated encodes of ooffice, users_noindex_16k.db and owid feather at 4 and 8 threads: 1200, all identical.
- `build.sh equiv` in its six builds (rc 0), `suite` (rows identical to phase4b's evidence), `ttest` and `ttest big`
  (ramps to 128 MiB at up to 16 threads), `heap` (every frame within its bound).
- `sa_par` at 1-16 threads (default, and with doubling forced on every level), lane K's tiny-window `sa_par_tiny`
  at 2-16 threads; `probes-n/ls_check` in six builds (default, all levels, forced give-up, 2-element buffer,
  allocated bucket array, tiny windows) at 1-8 threads; ThreadSanitizer (`sa_par_tsan_n`, 4 threads, no warnings);
  AddressSanitizer + UBSan (`ls_check_asan`, no errors).
- Encoder peak at 1T: every file -9.5 to +0.09 MiB against p4j-r3.

## Provenance

Sources read: phase4j's own files and lane notes, the verifier's scripts of round 3. Not opened: src/algo/sais,
lzp, qlfc, rangecoder.h, src/codecs/bwt*.c, their bindings copies, or the source of bsc, libbsc, libsais, bzip3,
bzip2, divsufsort, zstd. Notes for the integrator: prefix doubling (N1) is the algorithm of Larsson and Sadakane's
qsufsort, and libdivsufsort's second stage is publicly described (Fischer and Kurpicz, "Dismantling DivSufSort",
2017) as a tandem-repeat sort based on it; N1 was written from the TCS 2007 paper's description, with its own buffer
and give-up rule. The carry-chain classification (N3) and the branch-free compaction (N6) are textbook bit and
branch techniques; libsais may use similar ones, it was not read. Nothing here was written from memory of a
library's code.

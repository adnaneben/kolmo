# CHANGES, lane M (Claude, 2026-12-18): the inverse transform: less memory on large single blocks, real use of threads

Base: `claude/p4j` 7514f1ad (`bench/bin/p4j-r3`). Files: `inverse.c` (changed), `inverse.h` (new),
`probes-m/` (new: `frame-m.patch`, `build.sh`, `inv_bench.c`, `len_test.c`, `panel_m.sh`, `memwall.sh`,
`m_tables.py`). The encoder does not
change: every frame is byte-identical to p4j-r3's. Every change in `inverse.c` carries a `CLAUDE 2026-12-18
(lane M)` comment; the long ones (M1, M2, M3) explain the method, the literature and the proof of "same bytes".
Report with all tables: `native-perf-20261217/lanes/M.md`. Nothing here is official timing.

## M1: compact links for columns above 32 MiB (`inverse.c`, "Compact links"; `inverse.h`)

- Was: one 32-bit link per row, 4(n+1) bytes beside the n-byte output (about 5n).
- Now, for n > INV_COMPACT_MIN = 32 MiB: rows cut into blocks of 2^16; each row holds its byte and its rank among
  the rows of its block with the same byte (24 bits, packed); a table `chk` holds per block and byte the next row of
  the block's first such row. Next row = chk[row >> 16][c] + local. 3(n+2) + n/64 bytes (193 MiB instead of 256 for
  64 MiB). Columns of at most 32 MiB keep the 32-bit links (unchanged path).
- `b4_inverse_scratch(n)` (new, inverse.h) is the scratch in bytes; never more than 4(n+1), so callers that still
  allocate 4(n+1) stay correct. Only the frame's decoder allocates less: `probes-m/frame-m.patch`.
- Damaged frames: the primary row now holds entry 0 (was: a copy of row 0's link) and one extra row n+1 is added, so
  every next row is at most n+1. A damaged chain that runs through the primary row may walk on differently than
  with the old links; it fails either way (end check or CRC). The verdict of the new code does not depend on the
  thread count (len_test).
- Literature: a rank directory (Jacobson, "Space-efficient static trees and graphs", FOCS 1989; Ferragina and
  Manzini, "Opportunistic data structures with applications", FOCS 2000), with the in-block rank stored, not scanned.
- Tried and dropped (inv_bench, big64, one thread): blocks of 2^14 rows (22-bit entries, 4 MiB chk) +42% inverse,
  2^12 rows +78%: chk misses the cache on the walk's critical path. 2^16 rows: +3% before M3. Not tried in code
  (estimated): full 27-bit packed LF links (3.375n: 216 MiB of links beside 64 MiB of output and the input, about 298 MiB in all, above 275); Karkkainen-Puglisi style
  medium-space inversion (scans per step, far beyond the 3% allowed).

## M2: the walk on two or more threads by a ruling set (`inverse.c`, "The walk on several threads")

- Was: 16 chains (the frame's 16 sampled rows) split over the threads: 0.455 s at one thread, 0.428 s at four.
- Now, with threads >= 2 and n >= 1 MiB: list ranking with a ruling set (Reid-Miller, "List ranking and list scan on the Cray C-90",
  SPAA 1994; Sibeyn, "Ultimate parallel list ranking?", HiPC 1999; JaJa, "An Introduction to Parallel Algorithms",
  1992, chapter 3):
  n/16384 extra start rows (4096 at 64 MiB; at least 4 per lane, at most 65536), each piece walked until the next start row, bytes parked in the output buffer in
  16 KiB chunks, then moved to their positions through the dead links. Accepted only when the pieces form one path
  that meets every sampled row at its position (exactly the chains' check); otherwise the chains run as before.
- `b4_inverse_heap(n, threads)` (new, inverse.h): the heap this walk mallocs (pool, pieces, rulers; 1.30 MiB at 32
  MiB, 1.58 MiB at 64 MiB, four threads; 0 at one thread); the frame patch adds it to the decoder bound.

## M3: four tiles in lockstep in the counting passes (`inverse.c` histogram(), links(), hist_c(), fill_c())

- Was: one counting loop per thread, h[c]++ per byte; in a BWT column's runs every increment waits for the last.
- Now: four independent tiles (or four 64K-row blocks) per task, one byte of each per step. Same counts, same ranks.
  Several tables against this dependency are folklore; zstd's histogram is publicly known to use four. This code
  follows the idea, not any source. The compact fill writes four 24-bit entries as three 32-bit words.

## Numbers (Apple M5, 10 cores, shared: load 8-29 during the runs; development measurements, not timing evidence)

Decoder peak footprint (MiB, /usr/bin/time -l, largest of 3; frames written by p4j-r3, identical for p4j-m):

| input | c18 1T | c18 4T | p4j-r3 1T | p4j-r3 4T | p4j-m 1T | p4j-m 4T |
|---|---:|---:|---:|---:|---:|---:|
| big64 (64 MiB, policy 7 / 9) | 303.2 | 314.0 | 333.4 / 333.1 | 333.4 / 334.8 | 270.4 / 270.1 | 271.5 / 273.0 |
| mix4 (64 MiB, policy 7 / 9) | 275.3 | 286.4 | 338.2 / 337.7 | 338.3 / 339.4 | 275.3 / 274.7 | 276.4 / 277.5 |
| 128 MiB (policy 7 / 9) | 607.3 | 618.1 | 427.2 / 425.2 | 427.2 / 426.9 | 364.2 / 362.2 | 366.0 / 365.8 |

- big64: below codec 18 at both thread counts. mix4: equal to codec 18 at one thread (275.3 against 275.3; 274.7
  with policy 9), below codec 18's four-thread 286.4 at four threads but 1.1-2.2 MiB above its one-thread 275.3.
  Peak parts (mix4, policy 9, 1T): 1.6 process + 16.9 compressed input + 64 output + 193.0 links = 275.5.
- Four threads against one: +0.4% to +1.1% peak (limit +5%): the ruling-set heap (1.6 MiB) and PJM thread state.

Inverse alone (probes-m/inv_bench, median of 5, old = inverse.c of 7514f1ad, alternated; cycles of all threads):

| input | 1T old -> new (cyc/B) | 4T new wall | 1T/4T new | 8T new wall |
|---|---|---:|---:|---:|
| big64 | 0.603 s -> 0.501 s (35.90 -> 29.59) | 0.211 s (old 0.494) | 2.37x | 0.152 s |
| mix4 | 0.615 s -> 0.523 s (36.48 -> 31.69) | 0.227 s (old 0.492) | 2.30x | 0.155 s |
| webster | 0.367 s -> 0.302 s (35.74 -> 29.48) | 0.144 s (old 0.282) | 2.10x | 0.095 s |
| feather | 0.346 s -> 0.279 s (44.41 -> 34.75) | 0.101 s (old 0.217) | 2.76x | 0.075 s |
| fastq | 0.173 s -> 0.136 s (31.06 -> 24.41) | 0.062 s (old 0.114) | 2.19x | 0.048 s |

Whole decode at one thread on the 64 MiB inputs (cycles, median of 5, alternated): big64 p7 72.21 -> 65.54 c/B
(-9.2%), p9 109.57 -> 104.94 (-4.2%); mix4 p7 88.74 -> 87.67 (-1.2%), p9 132.61 -> 133.26 (+0.5%, within the 3%
allowed and within noise: minimum 131.76 -> 127.87).

bench.py, BENCH_REPS=3, rows-p4j-m.tsv (run 1) and rows-p4j-m-rep.tsv (run 2, codecs in reverse order); same output
bytes for every codec pair:

| decode cyc/B | all 30 run 1 / run 2 | 18 small | 12 larger |
|---|---|---|---|
| p4j-r3-runs -> p4j-m-runs | 80.51 -> 78.47 / 82.94 -> 79.17 | 92.83 -> 87.86 / 93.31 -> 89.23 | 78.71 -> 77.11 / 81.43 -> 77.71 |
| p4j-r3-mix -> p4j-m-mix | 119.63 -> 118.73 / 123.35 -> 124.82 | 141.63 -> 139.91 / 147.10 -> 148.50 | 116.43 -> 115.65 / 119.89 -> 121.38 |

Noise: the encoder did not change, yet its 30-file cycles moved -2.9% to +2.8% between the binaries, and the same
binary moved 3-5% between the two runs. So: runs (where the inverse is the larger share) is faster in both runs on
every panel (-2.0% to -5.4%); mix is within noise on every panel (-0.8% / +1.2% on 30 files). The largest decoder
peak on the panel: 205.7 -> 166.8 MiB (webster, one 41 MiB block, compact links).

Multi-block frames: frame.c already gives each block threads/blocks threads (j_inner()), so a block with two or more
gets the ruling-set walk with no frame change beyond the patch. 128 MiB (two 64 MiB blocks) at four threads, decode
wall median of 3: policy 7 2.59 -> 2.24 s, policy 9 2.79 -> 2.40 s (codec 18: 1.96 s).

## Proofs (all passed)

- Panel: all 30 files, policies 7-12: frames of p4j-m (encoded at 1 and 4 threads) identical to p4j-r3's, decoded
  exactly at 1, 2, 4 and 8 threads: 720 cases (probes-m/panel_m.sh).
- 64 MiB and 128 MiB, each also -1 and +1 byte, policies 7-12: frames identical, decoded at 1, 2, 4, 8: 144 cases.
- Lengths 0..65537 (probes-m/len_test.c, test scale so that compact links, threaded counting and the ruling walk all
  run): 264,852 cases x 4 thread counts, native and scalar; ASan+UBSan on 0..20000 and 60000..65537; same bytes as
  the old inverse; 37,835 damaged cases with the same verdict and bytes at every thread count (old differs: 0).
- build.sh equiv ttest suite heap: rc 0 (native, scalar, test scale, ASan+UBSan, x86-64; every frame within its
  heap bound, 143 probes). build.sh damage under ASan+UBSan (4 files, policies 7-12, normal and test scale): 40,119
  damaged frames refused, none crashed.
- TSan: the command line decoding a 64 MiB frame (policy 9) and a 128 MiB + 1 frame (policy 7) at 4 threads, exact,
  no report; inv_bench under TSan at 2, 4 and 8 threads, no report.
- Scalar, x86-64 (Rosetta) and x86-64 scalar builds: 384 decodes (32 files x 2 policies x 3 builds x 1 and 4
  threads), all exact.

## For the integrator

- Apply `probes-m/frame-m.patch` to frame.c (lane P owns it): `#include "inverse.h"`; the lag offset and
  j_scratch_size() use b4_inverse_scratch() (COPIED_COLUMN only when m <= n); j_decode_bound() adds the largest
  b4_inverse_heap(len, inner) of the frame's blocks. Without the patch the decoder still works (scratch is never more
  than 4(n+1)) but allocates the old 4(n+1) bytes and its bound misses the 1.3-2.1 MiB ruling heap.
- Build lists are unchanged: inverse.h is header-only, inverse.c already linked.
- Exploratory p4j-mc (threshold 1 MiB instead of 32 MiB): peaks of mid-size files drop 15-18% (owid_co2.db 86.6 ->
  71.7, AppleGothic 78.3 -> 64.0, akiyo 154.4 -> 129.8 MiB); 30-file decode cycles runs 77.99 vs 78.47, mix 121.87
  vs 118.73 (+2.6%, within this run's noise). Not adopted: the task allows no cost at 32 MiB or less; it needs a
  quiet back-to-back measurement first.

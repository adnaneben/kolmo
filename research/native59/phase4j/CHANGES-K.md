# Lane K (Claude, 2026-12-18): the suffix sort on several threads, the inverse without a copy

Owned files: `sort.c`, `transform.h`, `inverse.c`, new `probes-k/`. Every change carries a
`CLAUDE 2026-12-18 (lane K)` comment. `frame.c` is not changed here: `probes-k/frame-k.patch` is the
patch for the integrator (section "For the integrator").

Bytes: the suffix array is unique, so no change in this lane can change a frame. Checked: frames at
policies 7 and 9 byte-identical to `bench/bin/p4j-r2` on all 30 panel files at 1, 2 and 4 threads
(`panel_cmp.sh`, 180 cases, with the threaded sort wired into the frame by the patch).

## Result in one paragraph

Task 1 (12% fewer one-thread encode cycles) was **not reached**: the one-thread sort is unchanged
(K2, the only one-thread attempt, gained nothing and was dropped), and the bench shows the same cycles
as p4j-r2 within the noise (panel-rest, runs coder: 118.2 -> 116.4 enc cyc/B, -1.5%, while two
builds with the same one-thread code differ by 4%). Task 2 (one block sorted on several threads,
same suffix array) is done and verified, but the speed-up is far below the 1.8x target: 1.15-1.33x
at 4 threads on the five largest files with a load average of 2.9 on the 10-core machine (1.02-1.20x
at load 7). Task 3 (decoder memory) is done: the decoder peak drops by the column's
length on every COPIED_COLUMN block of 512 KiB or more, akiyo 180.1 -> 154.9 MiB and the feather file 89.9 -> 79.0 MiB
(codec 18: 171.5 and 82.6), at no decode-cycle cost (-1.4% to +0.6%, 7 alternating runs); it needs
the frame.c patch.

## K1: one block sorted by a team of threads (sort.c)

`b4_sa()`, `b4_forward()` and `b4_forward_col()` now use their `threads` argument (it was ignored).
With threads >= 2 and n >= K_MIN (256 Ki) the sort creates a crew (`src/algo/par.c`, Kolmo's own
code) once per block and runs, at every level of at least K_MIN symbols:

- the four induction sweeps of the byte level (`pind()`), by windows. Thread 0 picks the next window
  so that no insertion can land inside it: left to right it ends at lo + kwin(n) or at the lowest
  bucket cursor above lo (right to left, mirrored), so every slot of the window is final when it is
  read. Phase 1 (parallel): each thread computes, for its share of the window, the word to insert and
  its bucket (the two random text reads of the sweep) into window arrays (5 bytes per slot) and counts
  its insertions per bucket. Phase 2: each thread inserts its share at cursors offset by the counts of
  the threads before it (prefix sum per bucket, `plan_block()`): exactly the sequential insertion
  order. A window shorter than K_MINW (16 Ki slots) is swept by thread 0 alone (`seq_L`/`seq_S`).
  The column and sampled-row writes of lane H's H1 happen in phase 1 (each thread's own slots).
- classification, boundary bitmap and seeding (`pclassify()`: per-thread histograms and cursors; the
  type at a chunk end is resolved from the next chunk);
- naming (`pname()`: bitmap of class starts, prefix of per-thread counts, then the names);
- the map-back of the reduced suffix array and the clearing of order[m..n) (`pmap()`).

Still on one thread: compaction, the reduced text, the final seeding, and classification, seeding and
induction of the integer levels (per-thread bucket arrays over up to millions of classes would cost
too much memory). One-thread path: unchanged code (`par == NULL`), no allocation.

Safety net: `plan_block()` re-checks that nothing lands inside the window; if it ever did (excluded
by construction, never seen) `P->bad` is set, the level reports failure and `sort_bytes()` redoes the
whole sort on one thread, so the result never depends on the team.

Memory: `b4_sort_par_heap(n, threads)` (new in transform.h) = window arrays (5 x kwin(n), at most
2.5 MiB) + naming bitmap (n/16 bytes) + the team struct (about 33 KiB). For a 64 MiB block: about
6.5 MiB; measured at 4 threads on the five largest files: encoder peak +0.8 to +3.0 MiB over p4j-r2 (medians of 3, 0.8-1.3%; limit 10%).

Literature: Nong, Zhang and Chan, "Two efficient algorithms for linear time suffix array
construction", IEEE Trans. Computers 60 (2011) (SA-IS); Labeit, Shun and Blelloch, "Parallel
lightweight wavelet tree, suffix array and FM-index construction", J. Discrete Algorithms 43 (2017)
(parallel read/compute phase, writes at offsets from per-bucket prefix sums); Lao, Nong, Chan and Xie,
"Parallel suffix sorting for large string analytics", PPAM 2017 (block-wise pipelined induction).
The window bounded by the bucket cursors is this lane's (the papers use fixed blocks and treat a
block that feeds itself separately). Provenance note: parallel induced sorting is also publicly known
as a feature of libsais; its source was not read, nor any other file BRIEF rule 3 forbids.

### Why the speed-up is small (measured)

Stage profile (lane H's stage table, `probes-k/build.sh stage_k`, webster, one thread, p4j-r2's
sort): 17.5 ns/B = level 0 11.0 + level 1 4.24 + level 2 and below 1.47 (akiyo: 11.9 ns/B in all).
With K1 v2 at 4 threads, webster went from 18.69 to 14.90 ns/B in one paired run: classification,
naming and map-back about halved, the byte-level sweeps improved little, and levels 1 and below (about
a third of the time) did not change, as they stay on one thread.

- The sweeps are memory-bound: phase 1 costs 2-2.8 ns per slot per thread against 1.4 ns per slot
  for the fused one-thread sweep (two passes over the window instead of one, plus the 5-byte arrays),
  and its aggregate time falls only from 83 ms (2 threads) to 58 ms (4 threads) on webster: the four
  threads share the memory bandwidth and the P-cluster's L2, and three of them may land on E-cores.
- 4 barriers per window, about 10-13 µs each when a thread has gone to sleep (par.c's barrier yields
  4000 times, then waits on a condition variable): 466 windows on webster = about 20 ms.
- The integer levels (about a third of the sort on webster and akiyo) stay on one thread (Amdahl).
- The machine was shared with other lanes throughout (load average 3.7 to 7).

## K3: the inverse in wide mode without a copy (inverse.c)

In wide mode (some byte occurs more than 2^24 times) `visit()` read the output byte from the column,
`src[row - (row >= rows[0])]`, so an in-place inverse (src == out) had to copy the column first (n
bytes). Now the byte is derived from the LF value already computed: the byte whose LF range holds
v-1, i.e. the largest c with starts[c] <= v-1, found from a 4 Ki-entry table (`tbl`, cells of 2^sh
rows) and, when a cell holds a range boundary, a binary search between the bytes at the cell's two
ends. The chain (v) is unchanged and the byte is off its critical path. The primary row gives the
byte of the row before it, as the old read did. Same output bytes; the n-byte copy is gone. Verified
by the large ramps of `ttest big` (ramp256: 128 MiB of zeros, wide, in place, 16 threads) and by
`equiv`. With the patch, frame.c's decoder heap bound drops the matching `+ (n > wide ? n : 0)`.

## For the integrator (probes-k/frame-k.patch, against frame.c of claude/p4j-r2)

1. `encode_column_j()`: pass `b->inner` instead of 1 to `b4_forward_col()` (K1).
2. `encode_task()`: add `b4_sort_par_heap((int)n, b->inner)` to the column path's sorter heap.
3. COPIED_COLUMN decode: the column is decoded into the last m bytes of the block's output buffer and
   inverted there in place. The copy stream (m bytes) must then leave the output buffer (it cannot
   be expanded from its own tail in general: an escaped literal after a copy can move the write
   position past the unread stream). With m >= 512 KiB (the dictionary's size) it is moved into the
   links buffer (4m + 4 bytes, no longer needed), freed after expand(); a smaller one is copied into
   t = malloc(m) after the links are freed. New `copied_heap(m, dict)`: links + dict, or
   max(links, m + dict); was m + max(links, dict). (A first version always moved the stream into the
   links buffer; Codex's heap check, `build.sh heap`, caught that links + dict exceeds the old bound
   for m < 512 KiB. A second version always freed the links and used t: same count, but macOS kept
   the freed links' pages in the footprint and the measured peak did not drop at all. Hence the two
   cases.)
4. `decode_task_j()`: COPIED_COLUMN = max(PJM state, copied_heap()) (was m + max(links + wide copy,
   dict, state)); `decode_task()` COPIED_COLUMN = copied_heap() (was m + max(links, dict)); COLUMN
   without lag no longer adds n in wide mode (K3).

With the patch: frames identical (above), decoder peaks below codec 18 on akiyo and the feather file,
`build.sh equiv suite heap` pass on the patched tree (see lanes/K.md for the exact list).

Other notes: lane H's `probes-h/build.sh` builds `stage_ab` and `sort_bench` without `src/algo/par.c`
and without `-I src`; since K1 sort.c needs both, those two targets no longer link. `probes-k/build.sh
stage_k` builds lane H's stage table against this sort.c.

## Tried and dropped

- K1 v1: fixed blocks of 64 Ki slots, a block that could feed itself replayed by thread 0 with the
  phase-1 results. On 32-64 MiB blocks most blocks were unsafe; 0.94-1.15x. Replaying showed that the
  sequential write phase alone costs as much as the whole fused one-thread sweep.
- K1 with 12 bytes per slot (value seen, word, bucket): replaced by 5 (word, bucket), as windows are
  safe by construction.
- K2 (one thread): keep the bucket cursor in a register across consecutive inserts into the same
  bucket. webster 19.80 vs 19.75, akiyo 13.23 vs 13.50, owid_co2.db 13.77 vs 13.51 ns/B: nothing.
- Window sizes: 64 Ki fixed (more barriers and shared cache lines at range edges than it saved);
  kwin(n) = n/64 clamped to [64 Ki, 512 Ki] kept.

## Files

- `sort.c`: K1 (section between `sort_ids` and the threaded helpers; `sort_level` call sites;
  `sort_bytes`, `b4_sa`, `b4_forward_col`).
- `transform.h`: `b4_sort_par_heap()` prototype and comment.
- `inverse.c`: K3.
- `probes-k/sa_par.c`: `check` (threaded sort against the p4j-f sorter and against itself at one
  thread, files, slices and 8 generated kinds up to 3,000,001 bytes) and `time`.
- `probes-k/build.sh`: sa_par, sa_par_tiny (K_MIN=64, K_MINW=16, K_WIN=256: the threaded path with
  tiny windows on small inputs), sa_par_tsan, stage_k.
- `probes-k/frame-k.patch`: the frame.c patch above.

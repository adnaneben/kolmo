# phase4j CHANGES (Claude, for Codex)

Every change to Codex's P4B1 code (`research/native59/phase4b`, commit `e998066d`) made in phase4j, why, and its
before/after numbers. Each change is also marked in the code with a `CLAUDE 2026-12-17:` comment.

**How the numbers were taken.** `bench/bench.py` of the performance programme
(`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/`), one process per direction, one thread,
`/usr/bin/time -l` on an Apple-silicon Mac: **instructions retired per input byte** (enc i/B, dec i/B) and **peak
memory footprint**. These are development proxies, not timings; official timings go through the coordinator's queue.
The binaries are Codex's frame behind the same command-line shell (`bench/wrappers/p4b1.c` + `kwrap.h`), default
policy 4 (`B4_PREDICT`), compiled with the same flags (`-O3 -mcpu=native -ffp-contract=off`). Panels: `panel-quick.tsv`
(18 files, 38 MB) and `panel-rest.tsv` (12 larger files, 235 MB). Rows: `bench/rows-p4j-a.tsv`; P4B1's rows:
`rows-quick.tsv`, `rows-rest.tsv`. To attribute the gains, three binaries were measured:

- `p4j-a-step1`: phase4b's frame, run coder and prefilter with phase4j's sorter (C1-C5 only);
- `p4j-a-step2`: phase4j's sorter and run coder (C1-C5, R1-R5);
- `p4j-a`: everything below (C1-C7, R1-R5, heap bound). This is lane A's result.

All four (p4b1 and the three) write output of identical size on all 30 files; p4j-a and p4j-a-step2 were also
checked byte for byte with `cmp` (180 cases each, policies 0, 1, 4 and threads 1, 4).

## Lane A, 2026-12-17: same bytes, faster

### Summary (instructions per input byte, one thread)

| panel | P4B1 enc | + C1-C5 | + R1-R5 | + C6-C7 = p4j-a | change | P4B1 dec | + C1-C5 | + R1-R5 | p4j-a | change |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| quick (18) | 533.2 | 427.7 | 321.4 | 312.6 | **-41.4%** | 228.8 | 229.2 | 176.6 | 173.8 | **-24.0%** |
| rest (12) | 431.7 | 344.7 | 257.4 | 250.3 | **-42.0%** | 168.2 | 168.4 | 126.8 | 124.7 | **-25.9%** |
| all 30 | 444.6 | | | 258.2 | **-41.9%** | 175.9 | | | 130.9 | **-25.6%** |

Output bytes: 11,971,406 (quick) and 85,583,436 (rest), unchanged. Peak memory: encode +0 to +1.1 MiB per file (the
sorter's second bitmap, see C2), decode unchanged; the panel maxima are unchanged (134 MiB encode, 84 MiB decode).

The same 30 files, other codecs (rows-quick/rest.tsv): codec 18 543.4 / 435.4, bsc (default) 362.6 / 203.6, bzip3
524.4 / 393.5 enc / dec i/B. In total p4j-a now retires the fewest instructions in both directions of all of them,
and per file fewer than codec 18 and bzip3 on all 30 files; against bsc it still loses encode on the log files and
two 1 MB files, and decode on AppleGothic.ttf (lanes/A.md lists them). Its output is still 26% larger than codec
18's (97,554,842 vs 77,450,761 B); that is for lanes B to D.

### C1-C5: the suffix sorter (`sort.c`, from phase4b `sort.c` through the probe `sort_fast.c`)

Why: a stage probe of Codex's sorter (4 MiB blocks, understand/p4b.md 3.5) put 27% of its instructions in naming
and 30% in the recursion, and only 19% in the two induction sweeps that do the real work. The algorithm (SA-IS,
Nong, Zhang and Chan 2009/2011) and the suffix order are unchanged; only the bookkeeping is.

- **C1** naming compares stored LMS-substring lengths plus symbols, not symbols plus types with four bitmap lookups
  per step (the argument why types need not be compared is in the code comment);
- **C2** a second bitmap of the boundaries (LMS positions); the four text-order scans walk its set bits;
- **C3** the compaction after the first sweep reads only the small-type tail of each bucket;
- **C4** type bits are assembled in a register and stored once per 64 positions;
- **C5** byte level and integer levels are two compile-time instantiations of one body (no per-symbol `bytes?` test).

Numbers: whole codec, enc 533.2 -> 427.7 i/B (quick), 431.7 -> 344.7 (rest); decode unchanged (the sorter is
encode-only). In isolation (the probe, 4 MiB blocks): `b4_sa` 283.7 -> 138.1 i/B on webster, -49% to -52% on six
files. Memory: +8*ceil(n/64) bytes per recursion level (boundary bitmap) and the type bitmap rounded to words; about
n/4 in total over the levels, so +1 MiB for a 4 MiB block. Measured encode peak: -0.2 to +1.1 MiB per file.

Differences from the probe: the `-DSORT_PROBE` instruction hooks are left out; comments expanded; nothing else.

### Heap bound for C2 (`frame.c` `encode_task`)

Why: the probe's known defect. Codex's bound counted one byte bitmap of (m+7)/8 per level; phase4j's sorter keeps two
word bitmaps, 2*8*ceil(m/64). Not counting them would let `b4_pack_limited()` accept a budget the codec can exceed
and make `b4_encode_heap()` stop being an upper bound. The fix counts both bitmaps at every level.

Numbers: bound for one 4 MiB COLUMN block 55,576,393 -> 56,625,032 B (+1,048,639, +1.9%). Checked with
`heap_check.c` + Codex's `frame_test.c -DCHECK_HEAP` (every frame, every team: peak <= bound, one byte less refused).
Note, honestly: with Codex's old formula the same check also passed, because Codex's bound already assumes the worst
case at every level at once (m = n/2 and m-1 classes everywhere), which no input reaches; the fix makes the bound
correct by construction instead of by slack.

### R1-R5: the run coder (`runs.h`, from phase4b `runs.h` through the probe `runs_fast.h`)

Why: about 60 instructions per coded binary event, most of them around the interval arithmetic, and a 12-19 step
linear move-to-front search per byte on binary data (understand/p4b.md 3.3-3.4). Model, events, probabilities,
interval arithmetic and termination are Codex's; the bytes and the failure verdicts are identical.

- **R1** separate encoder and decoder functions and states (Codex tests `a->src` twice per event);
- **R2** decoder writes short runs with one 16-byte store instead of `memset`;
- **R3** move-to-front by vector compare and a vector blend for ranks below 16;
- **R4** length class and rank category from a leading-zero count;
- **R5** run length measured eight bytes at a time.

Numbers: enc 427.7 -> 321.4 i/B (quick), 344.7 -> 257.4 (rest); dec 229.2 -> 176.6 (quick), 168.4 -> 126.8 (rest).
Largest on binary and weights (weights bf16 enc 816.4 -> 502.9, dec 442.7 -> 326.3). Memory unchanged (stack only).

Differences from the probe (its known defect: NEON only): SSE2 versions of R2 and R3 for x86-64, a portable scalar
path for everything else, a `-DP4J_SCALAR` switch to force it, and an endian-exact R5 (`rf_first_byte`). The probe's
scalar decoder stored runs of length 1 only; phase4j's scalar path uses two 8-byte stores for runs up to 16. The entry
point is `runs_fast()`; `frame.c` calls it at the five places where Codex called `runs()`.

### C6-C7: the long-copy prefilter (`copy.h`)

Why: under policy 4 the prefilter runs on every 4 MiB block and was measured at about 80 i/B for `reduce` and 37 for
`expand` (understand/p4b.md 3.3), and on most panel files its result is thrown away (it does not reach 7/8).

- **C6** rolling hash: Codex's 6-byte polynomial hash `sum s[k]*33^(5-k) mod 2^32` is updated by one multiply-add
  after each literal instead of six; recomputed in full after a copy. Exact identity in unsigned arithmetic, so the
  slots, the matches and the bytes are the same. In `reduce` and `expand`.
- **C7** `reduce` gets the largest output its caller can accept (`n*7/8-4`, frame.c's test) and returns 0 ("no gain")
  as soon as it is exceeded; its output only grows, so the frame takes the same decision.

Numbers (C6 and C7 together): enc 321.4 -> 312.6 i/B (quick), 257.4 -> 250.3 (rest); dec 176.6 -> 173.8 (quick),
126.8 -> 124.7 (rest), from `expand` on files that use the COPIED modes (loghub_all.log dec 76.9 -> 71.0, fastq 142.5
-> 134.2, webster enc 295.8 -> 279.6). Memory unchanged.

### Proof of identity (details and commands in lanes/A.md)

- `panel_cmp.sh`: P4B1 (bench/bin/p4b1) and p4j-a write byte-identical frames on all 30 panel files at policies 0, 1
  and 4 and threads 1 and 4 (180 cases); each frame decodes exactly with both binaries. Also identical: the
  `-DP4J_SCALAR` build (policies 0, 1, 4, one thread; 90 cases), the x86-64 SSE2 build and the x86-64 scalar build
  (policy 4; run under Rosetta; 60 and 30 cases).
- `equiv_test.c` (fixed seed, 6,600 inputs, 49.8 MB, lengths 0-70,000): suffix arrays, columns, sampled rows,
  inverse, run coder (12,589 streams, 95,824 damaged streams with equal verdicts) and prefilter (5,989 inputs,
  13,280 damaged streams) equal to Codex's; native, scalar, ASan+UBSan (both paths), x86-64 SSE2 and scalar.
- Codex's `frame_test.c` against phase4j: frame rows identical to `phase4b/evidence/final-threads.csv` (native and
  scalar); `transform_test.c` exhaustive and `large` (ramps to 128 MiB at 16 threads) pass.

## Lane B, 2026-12-17: choose the block mode by trial (policy `B4_TRIAL` = 6)

**Format: unchanged.** Lane B adds an encoder policy only. Its frames are ordinary P4B1 frames (same header, block
sizes, entries and modes); Codex's original decoder decodes them. Policies 0-5 are untouched and still give P4B1's
bytes exactly (checked again with `panel_cmp.sh` against `bench/bin/p4b1`, policies 0, 1, 4). The bench binary
`p4j-b` is phase4j with the new adapter `cli.c`, whose default policy is `B4_TRIAL`.

### Summary (bench.py, one thread, instructions per input byte; p4j-a = lane A at policy 4)

| panel | p4j-a out | p4j-b out | change | p4j-a enc | p4j-b enc | change | p4j-a dec | p4j-b dec | change |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| quick (18) | 11,971,406 | 11,686,510 | -2.4% | 312.6 | 335.8 | +7.4% | 173.8 | 186.9 | +7.5% |
| rest (12) | 85,583,436 | 72,557,724 | -15.2% | 250.3 | 242.6 | -3.1% | 124.7 | 136.7 | +9.6% |
| all 30 | 97,554,842 | 84,244,234 | **-13.6%** | 258.2 | 254.4 | **-1.5%** | 130.9 | 143.0 | +9.2% |

The output is now 8.8% above codec 18 (77,450,761 B; it was 26% above), 6.7% above bsc (78,935,358) and 9.0% above
bzip3 (77,278,574). Encode and decode still retire far fewer instructions than all three (c18 543 / 435, bsc 363 /
204, bzip3 524 / 394). Decode instructions rise because blocks that policy 4 sent to order-0 KRANS by mistake are now
column blocks, whose inverse BWT costs more than KRANS (akiyo 28 -> 119 dec i/B, hubble 45 -> 245, esc50 128 -> 166);
for the same reason the decode peak of the panel rises from 84 to 103 MiB (akiyo). Encode peak: 134 -> 128 MiB.

Per file against the better of policies 0 and 4 (lane A's sizes): 26 files equal or smaller (akiyo -17.5%,
population-i64 -40.7%, esc50 -19.6%, hold_highway.ttf -4.3%, AppleGothic -2.3%, hubble -2.4%), devstral gguf +0.49%,
and two files larger by more than 0.5%: **tar__canterbury +0.66% and loghub_all.log +1.72%**. Both are cases where
policy 0's 1 MiB blocks beat 4 MiB blocks (concatenations of unrelated files or logs). The P4B1 frame has one block
size per frame, so choosing it needs the whole file sorted at both sizes; that is not done here (lanes/B.md, "Not
done").

### Cause (probe `probes-b/mode_oracle.c`: every mode, coded for real, on every 4 MiB block of the 30 files)

`choose()` (Codex) picks the mode from 4,096 sampled byte pairs and never codes anything. Under policy 4 it chose
COLUMN for 64 of the 83 blocks, DELTA for 13 (all 11 of akiyo, hubble, esc50) and DIFFERENCE for 6 (all 4 of
AppleGothic, lag 8 or 4; hold_highway.ttf, lag 4; owid_co2.db's last block, lag 8, where it was right). Where it left COLUMN it was nearly always wrong: akiyo DELTA about
1.93 MB per block against 1.00 MB for the column; AppleGothic DIFFERENCE 2.43/2.83/1.47/0.86 MB against
1.67/1.71/0.80/0.47 MB; hubble DELTA 1.62 MB against 1.40 MB (column) and 1.38 MB (lag 1); esc50 DELTA 49.6 KB against
25.3 KB (column) and 20.3 KB (lag 2). And it missed population-i64 (lag 8: 47.5 KB against 72.6 KB). The order-0
modes (STATIC, DELTA, MEAN) never won by more than 0.01% on any panel block.

### B1-B4 and the trial (`frame.c`, `copy.h`, `frame.h`; each marked `CLAUDE 2026-12-17 (lane B)` / `B1`-`B4`)

- **trial()** (blocks above 128 KiB): codes a 1/64 sample (16 chunks, at least 32 KiB) for real: order-0 entropies of
  the raw bytes, six lane deltas and MEAN's residual (integer log2, `lg16()`/`h0_bytes()`), then, only when a
  challenger is plausible, the column of the sample, the column of the best lane delta and the run coder. COLUMN is the
  default; DIFFERENCE/DIRECT_RUN must be 5% smaller on the sample, the order-0 modes 15%. Most blocks have no
  challenger and cost about 1 instruction per byte.
- **B1** `flat`: a block whose sample looks incompressible in every mode and that the prefilter cannot reduce is stored
  RAW without a suffix sort (policy 4 sorted it, run-coded it, then stored it anyway). The stored zip: 644.6 -> 25.9
  enc i/B.
- **B2** `copy_pays()` (blocks of 128 KiB to 1 MiB): a fair trial of the long-copy prefilter on the first 128 KiB
  (column of the raw prefix against the column of `reduce()`'s output for the same bytes); the copy is kept only when
  it is more than 1/64 smaller. Codex's rule (keep whenever the block shrinks to 7/8) lost 2.3% on xml-1m and 0.8% on
  loghub-1m; now both are coded without the copy, and hold_highway.ttf keeps it (-4.3%).
- **B3** prefix stop in `copy.h` (`reduce_until()`; `reduce()` is unchanged in behaviour): under `B4_TRIAL`, blocks of at
  least 256 KiB stop the prefilter at n/8 when the output so far is above 31/32 of the input so far. On the panel
  every block that later passes the 7/8 test was at most 0.949 at n/8. Saves the prefilter on blocks it cannot help
  (webster 279.6 -> 226.6 enc i/B, devstral -6.3%, weights -5.4%, ooffice -9.9%). Earlier stop: same decision, so
  for the frame it only removes work, except on blocks the test stops wrongly, which lose only the copy.
- **B4** `exact_trial()` (blocks of at most 128 KiB): codes the block with Codex's own `encode()` in each candidate mode
  (column with and without the copy, the best lane delta, the run coder, the best order-0 mode when close) and keeps
  the smallest; nothing is coded twice. The frame is never larger than the plain column (checked in equiv_test part 4).
- Heap bound (`encode_task`): a `B4_TRIAL` block's mode is known only inside the job, so its bound covers every path
  (any mode, B4's two buffers on one attempt, the sample, B2 on top of the column path). `sorter_heap()` factors out
  Codex's sorter term. The bound for a 4 MiB block equals Codex's COLUMN bound.

All decisions use integer arithmetic on the block's own bytes only: the frame does not depend on the thread count or
the CPU (checked: threads 1 and 4 on the panel; scalar, x86-64 SSE2 and x86-64 scalar builds on the panel; native,
scalar, ASan+UBSan and x86-64 builds of equiv_test part 4).

### Checks (commands in lanes/B.md)

- `panel_cross.sh` (new): every p4j-b frame of the 30 panel files decodes exactly with Codex's original `bench/bin/p4b1`
  and with p4j-b; frames equal at threads 1 and 4.
- `panel_cmp.sh`: p4j-b at policies 0, 1, 4 is byte-identical to `bench/bin/p4b1` (90 cases); p4j-b's `B4_TRIAL`
  frames are byte-identical in the scalar, x86-64 SSE2 and x86-64 scalar builds (60 cases each, threads 1 and 4).
- `equiv_test.c` part 4 (new; parts 1-3 unchanged and still pass): 640 seeded inputs (0 to 5 MB, incl. lane-structured
  integers, byte random walks and mixtures) packed with `B4_TRIAL`: equal at 1 and 3 threads, decoded by Codex's
  phase4b decoder (linked as `ref_b4_unpack`) and by phase4j, `b4_pack_limited` succeeds at `b4_encode_heap` and
  refuses one byte less, exact blocks never larger than the column; all six builds give the same frames.
- `trial_heap.c` (new, `build.sh heap`): measured codec heap of `B4_TRIAL` within `b4_encode_heap()` at threads 1, 2, 4
  for 80 generated inputs around every threshold and the 30 panel files.
- Codex's `frame_test.c` (policies 0-5) rows still equal his committed evidence; `transform_test.c` passes.

## Lane C, 2026-12-17: large blocks and a multi-lane inverse (policy `B4_P4J` = 7, frame P4J1)

**Format: new.** Policy `B4_P4J` writes the P4J1 frame, documented in `FORMAT.md`: magic `P4J` + version 1; one block
when the input is at most 32 MiB, otherwise equal blocks of at most 32 MiB; 32-bit entry fields (P4B1: 24-bit length
and primary); per column block R = 1 (column < 64 KiB), 8 (< 16 MiB) or 16 sampled rows. Block modes, payloads and
CRC are P4B1's; the mode is chosen by lane B's trial, unchanged. `b4_unpack()` reads both frames (by magic).
Policies 0-6 still write P4B1 frames with the same bytes (equiv_test part 4 gives lane B's exact totals; panel_cmp
against `bench/bin/p4b1` and lane B's `p4j-b`, see lanes/C.md). The bench binary `p4j-c` is `cli.c` with its new
default `B4_P4J`; `p4j-b` is rebuilt from the same file with `-DP4J_CLI_POLICY=6`.

### Summary (bench.py, one thread; p4j-b = lane B; rows `bench/rows-p4j-c.tsv`)

| panel | p4j-b out | p4j-c out | change | enc i/B b -> c | dec i/B b -> c | enc peak MiB b -> c (c18) | dec peak MiB b -> c (c18) |
|---|---:|---:|---:|---|---|---|---|
| quick (18) | 11,686,510 | 11,681,820 | -0.04% | 335.8 -> 337.3 (+0.4%) | 186.9 -> 186.4 | 38 -> 32 (36) | 25 -> 25 (28) |
| rest (12) | 72,557,724 | 70,831,840 | -2.38% | 242.6 -> 247.3 (+1.9%) | 136.7 -> 136.3 | 128 -> 203 (303) | 103 -> 142 (220) |
| all 30 | 84,244,234 | **82,513,660** | **-2.05%** | 254.4 -> 258.7 (+1.7%) | 143.0 -> 142.7 (-0.2%) | 128 -> 203 (303) | 103 -> 142 (220) |

Against the others (all 30 files): codec 18 77,450,761 B (p4j-c is 6.5% larger; lane B 8.8%), bsc 78,935,358 (4.5%;
lane B 6.7%), bsc -b128e2 77,542,813 (6.4%), bzip3 77,278,574 (6.8%; lane B 9.0%). p4j-c still retires far fewer
instructions: enc / dec i/B 258.7 / 142.7 against c18 543.4 / 435.4, bsc 362.6 / 203.6, bsc -b128e2 501.6 / 381.9,
bzip3 524.4 / 393.5. Decode cycles (hint only, not timing): 88.1 -> 78.5 per byte over the 30 files (webster 79.3 ->
66.1, devstral 164.7 -> 146.3) although the blocks are up to 8 times larger; encode cycles (hint) 112 -> 126.

Per file (output): akiyo -10.1% (10,932,584 -> 9,832,804), webster -7.6% (7,796,486 -> 7,206,434), feather -6.7%,
AppleGothic.ttf -2.6%, users_noindex_16k.db -0.8%, owid_co2.db -0.3%; larger: **devstral gguf +1.11%**
(25,004,365 -> 25,282,282), loghub_all.log +0.74%, ooffice +0.19%, SRR835775.fastq +0.18%; files of 64 KiB to 16 MiB
with one block in both lanes are +32 B (the 7 extra rows), files below 64 KiB +4 B (u32 entry fields). The losers
are files where the adaptive run coder does better on smaller, more local blocks (lane B saw the same between 1 MiB
and 4 MiB blocks on tar and loghub_all); the block size is fixed by the input length, as specified for this lane.

Encode peak: at or below codec 18 on **every one of the 30 files** (largest: devstral 202.9 MiB vs 302.6; webster
149.9 vs 292.8; AppleGothic 104.8 vs 109.0; feather 101.9 vs 111.1; the parquet file 23.1 vs 25.6, where lane B was
31.4). Decode peak rises with the block size (4(n+1) for the inverse's links): above codec 18 on feather (89.9 vs
82.6) and AppleGothic (78.3 vs 78.1), below it elsewhere.

### What changed, where (each marked `CLAUDE 2026-12-17 (lane C)` / `C8` in the code)

- `frame.h`: `B4_P4J` = 7; `b4_bound()` now the larger of the P4B1 and P4J1 bounds.
- `frame.c`:
  - P4J1 constants (`J_BIG` 32 MiB, `J_ROWS8` 64 KiB, `J_ROWS16` 16 MiB; `-DP4J_TEST_SCALE` shrinks them for tests),
    `j_rows()`, `j_count()`, `j_block()`; `Block` gains `j`, `inner`, `nrows`, `rows[16]`.
  - `encode_column_j()`: the column modes of a P4J1 block. Same decisions and coded bytes as Codex's column path
    (prefilter with lane B's B2/B3, lane delta, sort, run coder, COPIED/COPIED_COLUMN/RAW fallbacks), with sampled rows
    and less memory: prefilter output and the lane delta go into the block's own output area, the sort order is
    allocated after the prefilter for m bytes, the column and the coded column live inside the sort order. Per block
    4m + sorter instead of 5n + m + sorter, and no n-byte staging buffer (`pack_j()` codes the blocks in place in the
    caller's output when cap >= `b4_bound(n)`, then moves the payloads down behind the real table).
  - `exact_trial()` counts a P4J1 candidate's rows (4 B each) in the comparison; the RAW fallback too. P4B1 blocks
    have no rows, so their choices are unchanged.
  - `invert()`: P4J1 blocks pass R rows, step ceil(m/R) and their thread share to `b4_inverse()`; P4B1 blocks pass
    Codex's single row as before.
  - `encode_task()` (P4J1 bound), `pack_j()`, `prepare_j()` (validation, FORMAT.md), `decode_task_j()` (adds the
    inverse's n-byte copy in `wide` mode, possible above 2^24 bytes), `prepare_any()`; `prepare()` keeps Codex's
    bound as `p4b_bound()`. `b4_unpack_limited()` gives each P4J1 block's inverse threads/count threads.
- `sort.c`: `column()` factored out of `b4_forward()`; rows for any step >= 1 (power of two: Codex's mask, same
  instructions; else one division per suffix); new `b4_forward_col()` leaves the column in the sort order.
  **C8**: on the integer recursion levels the bucket array is freed while the next level sorts and counted again
  afterwards (exact: the level's text is not touched by deeper levels), so the sorter's peak is the largest level
  instead of the sum of all levels. Measured codec heap of one P4J1 pack (heap_check.c): parquet 7.20n -> 5.60n,
  ooffice 6.17n -> 5.18n, AppleGothic 5.50n -> 4.83n, hubble 5.85n -> 5.19n, same frames. Same suffix order
  (equiv_test part 1 against Codex's sorter). It also lowers the heap of every P4B1 policy; `sorter_heap()` (the
  bound, a sum over levels) is unchanged and still an upper bound.
- `inverse.c`: `group()`/`LANES=4` replaced by `chains()`: up to 16 chains per task walked in lockstep (literal 16, 8
  and 4-lane loops), unequal chains in rounds, at least one task per thread when there are enough chains. Any step
  >= 1 accepted (Codex: power of two or n). Inside the P4B1 frame there is one row per block, so P4B1 decoding is the
  single-chain walk as before.
- `runs.h`: run lengths above 2^23-1 (only possible above 8 MiB) are coded as several runs of the same byte
  (`RF_RUN_MAX`); the decoder is unchanged and P4B1 blocks never reach the cap. **(CLAUDE 2026-12-17, lane F:
  wrong. The continuation runs had rank 0, which the number coder writes with the bits of rank 1, so every such
  frame was refused by every decoder; see the lane F section below.)**
- `cli.c`: default policy `B4_P4J` unless `-DP4J_CLI_POLICY=6`; KW_POLICY 0..7.
- Tests: `equiv_test.c` part 5 (new; parts 1-4 unchanged), `damage_test.c` (new), `trial_heap.c` (B4_P4J encode and
  decode bounds), `panel_threads.sh` (new), `build.sh` (test-scale twins of the equiv builds, targets `damage`, cli
  builds p4j-c). Results in lanes/C.md.

## Lane E, 2026-12-17: lane D's model PJM as the column coder (policies 8-12, frame P4J2)

**Format: new version.** Policies `B4_PJM_LITE` (8), `B4_PJM_MIX` (9), `B4_PJM_FAST` (10), `B4_PJM_STRONG` (11) and
`B4_PJM_AUTO` (12) write **P4J2** (`FORMAT.md`, "Version 2"): P4J1 with version byte 2 and the column coder in entry
byte 7 (0 runs, 1 lite, 2 mix, 3 fast, 4 strong). The BWT column of COLUMN, DIFFERENCE and COPIED_COLUMN blocks is
coded by PJM (`model/pjm.c`, lane D, brought in unchanged from `claude/p4j-d` e8981c1c in its own commit); every other
mode is coded as in P4J1 with byte 7 = 0. The decoder dispatches on byte 7 and refuses any other value (and a P4J1
frame with byte 7 != 0). Policies 0-7 are unchanged: policy 7 still writes P4J1 with lane C's bytes (the `p4j-e-runs`
rows equal `p4j-c`'s 82,513,660 B on the 30 files; equiv_test parts 1-5 give lane C's totals). Bench binary
`bench/bin/p4j-e` (sha256 2dd130ac...9b5b) is `cli.c` with default policy 9; KW_POLICY=7..12 selects the preset.

### Summary (bench.py, one thread, all 30 files; rows `bench/rows-p4j-e.tsv`)

| codec | policy | out bytes | vs p4j-c | enc i/B | dec i/B | enc peak MiB max | dec peak MiB max |
|---|---:|---:|---:|---:|---:|---:|---:|
| p4j-e-runs (= p4j-c) | 7 | 82,513,660 | 0 | 259.0 | 142.9 | 202.9 | 141.9 |
| p4j-e-lite | 8 | 78,487,520 | -4.88% | 321.8 | 215.3 | 202.5 | 141.6 |
| p4j-e-mix | 9 | 77,658,809 | -5.88% | 389.3 | 284.5 | 202.3 | 141.4 |
| p4j-e-fast | 10 | 77,012,572 | -6.67% | 494.0 | 383.6 | 202.3 | 142.0 |
| p4j-e-strong | 11 | 76,701,371 | -7.04% | 610.2 | 510.3 | 202.3 | 142.9 |
| p4j-e-auto | 12 | 76,938,335 | -6.76% | 516.0 | 414.2 | 202.3 | 141.4 |
| c18 | | 77,450,761 | | 543.4 | 435.4 | 302.6 | 220.1 |
| bsc | | 78,935,358 | | 362.6 | 203.6 | 156.4 | 165.6 |
| bsc -b128e2 | | 77,542,813 | | 501.6 | 381.9 | 244.1 | 257.7 |
| bzip3 | | 77,278,574 | | 524.4 | 393.5 | 99.7 | 100.2 |
| bzip3 -b128 | | 76,646,467 | | 552.2 | 429.0 | 611.8 | 612.3 |

On all three 30-file totals (bytes, encode and decode instructions): **fast beats codec 18 and bzip3; auto beats
codec 18.** Nothing beats bsc (it always retires fewer instructions); fast loses to bsc -b128e2 on decode (384 vs
382); strong and auto lose to bsc -b128e2 on both instruction counts; mix and lite are larger than codec 18, bsc
-b128e2 and bzip3; bzip3 -b128 stays smaller than every preset (strong +0.07%). Per-file counts and the full verdict
table: lanes/E.md.

**Per panel (corrected by lane F, CLAUDE 2026-12-17; lanes/E-verify.md finding 2).** The sentence above holds for
the 30-file totals and for the rest panel (12 larger files: fast 66,207,209 B, 476.8/371.0 i/B against codec 18
66,524,689 B, 534.2/425.8 and bzip3 66,449,414 B, 511.7/382.5). **On the quick panel (18 files) fast retires
slightly more instructions than codec 18 and bzip3**: 10,805,363 B, encode 612.2 i/B against 606.7 (codec 18) and
611.5 (bzip3), decode 470.5 against 469.6 (bzip3; codec 18 501.8); it is smaller than both, but beats neither on
all three there, and auto (611.2 encode) does not beat codec 18 there either. On the quick panel mix (10,898,550 B,
487.9/352.7) is the preset that beats codec 18 and bsc -b128e2 on all three. Table: lanes/E.md, "Per panel".

Encode peak: at or below codec 18 on every one of the 30 files for every preset. Decode peak is above codec 18 on
2 (runs, lite), 3 (mix), 4 (fast) and 9 (strong, auto) files, by at most 9.4 MiB (feather 92.0 vs 82.6, the inverse's
links of one 32 MiB block, as in lane C) and 0.1-1.7 MiB on the others (esc50 5.4 vs 4.7; a 478-byte CFF font 2.8 vs 1.1, where the model state dominates).

### What changed, where (each marked `CLAUDE 2026-12-17 (lane E)` in the code)

- `model/pjm.c`, `model/pjm.h` (lane D's files):
  - `pjm_enc_ws()`: lane D's encoder body with an error flag and an optional caller-owned work area for the state
    (`pjm_enc_ex()`, `pjm_enc_preset()` are wrappers; same bytes).
  - `t2_bits(n)`: strong's second hash table uses 2^16 slots for blocks up to 512 KiB, 2^17 up to 1 MiB, 2^18 (lane
    D's `T2_BITS`) above, and only those slots are initialised. Bytes change only for strong on blocks up to 1 MiB.
    Before -> after on the 13 BWT strings of at most 1 MiB from the panels (`model/mkbwt.sh`, pjdrive): strong
    389,688 -> 390,056 B (+0.09%; kennedy-xls +193 B, kv_small_1k.db +62, esc50 +54, the rest under +25); lite,
    mix and fast identical. Reason: the 1 MiB table (4 B slots) dominated the peak of small files.
  - State fields reordered so that lite and mix touch only the leading part of the 2,504,772-byte allocation (the
    footprint counts touched pages); no change in bytes.
- `frame.c`: `col_enc()` / `col_dec()` (the coder dispatch); `encode_column_j()` allocates one buffer of
  max(4n, 2n rounded to 64 + state) bytes for a PJM block and uses it for the copy trial's scratch, the sort order
  and the model state; `copy_pays()` / `copy_pays_j()` take that scratch (NULL keeps Codex's malloc path);
  `pack_j()` writes version 1 or 2; `prepare_j()` / `prepare_any()` accept both; `encode_task()` /
  `decode_task_j()` count the model state in `b4_encode_heap()` / `b4_decode_heap()`; the trial's candidate
  costing stays on the run coder (a PJM-costed trial gave the same frames on all 30 files for mix, 77,658,809 B
  either way, and cost up to 65 more encode i/B). Exact trials (blocks up to 128 KiB) code with the block's coder.
- Encode peak before -> after the memory work (strong, bench footprint, MB): 16 KB files 4.3 -> 3.4-3.5 (c18 4.2),
  esc50 6.48 -> 4.36 (c18 4.81), hold_highway font 5.46 -> 4.00 (c18 4.39). Steps that did not help (freeing the
  order buffer early, a separate state allocation) are listed in lanes/E.md. (CLAUDE 2026-12-17, lane F: they were
  not; lanes/E.md "Memory" now lists the two that the code comments record with numbers: a separate state
  allocation, esc50 strong 6.5 MB against codec 18's 4.8; freeing the copy trial's scratch before the order buffer,
  hold_highway strong still 0.4 MB above codec 18 because macOS kept the freed pages in the footprint. "Freeing the
  order buffer early" has no recorded measurement.)
- `frame.h`: policies 8-12. `cli.c`: KW_POLICY 0..12, binary `p4j-e` (default 9).
- Tests: `equiv_test.c` part 6 (new; parts 1-5 unchanged), `damage_test.c -p` and every other coder byte,
  `trial_heap.c` and `heap_check.c` with the PJM policies, `panel_builds.sh` (new), `build.sh` (links the model,
  builds p4j-e in four variants, damage per policy). Results in lanes/E.md.

## Lane F, 2026-12-17: long runs (frame versions 3 and 4), encoder self-check

Code marked `CLAUDE 2026-12-17 (lane F):`. Report: `.../native-perf-20261217/lanes/F.md`. Binary `bench/bin/p4j-f`
(default policy 9, mix), rows `bench/rows-p4j-f.tsv`, codec entries `bench/codecs.d/p4j-f.json`.

- **The bug (lanes/E-verify.md, finding 1).** Lane C's `runs.h` coded a run longer than 2^23 - 1 bytes as several
  runs of the same byte, the later ones with move-to-front rank 0. `rf_put_number()` writes 0 with the bits of 1, so
  the decoder read rank 1 and went on with another byte. Every P4J1/P4J2 frame with a run-coded run of 2^23 bytes or
  more was written with exit 0 and refused by every decoder: DIRECT_RUN blocks under every policy 7-12, COLUMN,
  DIFFERENCE and COPIED_COLUMN columns under policy 7. Before -> after on the verifier's inputs: `dr-b` (22 MiB, a
  9 MiB run, DIRECT_RUN), policies 7-12: frame written, undecodable -> 4,564,158 B (version 3 under policy 7, 4
  under 8-12), exact at 1 and 4 threads; `motif-40M` (40 MiB, DIFFERENCE lag 1, a column run of 14,417,877 B),
  policy 7: undecodable -> 244 B, version 3, exact; policies 8-12 (PJM, not affected): 241-242 B, unchanged.
- **The fix.** `runs.h` has two modes. Plain mode (P4B1, P4J versions 1 and 2) is the old coder; it now refuses
  (returns 0, "does not fit") a run longer than 2^23 - 1 instead of writing an undecodable stream; P4B1's blocks of
  at most 4 MiB never reach that. Escape mode (P4J versions 3 and 4): a run of L >= 2^23 - 1 bytes codes the length
  2^23 - 1 as before, then E = L - 2^23 + 2 (1 .. 2^32 - 1) with a number coder of its own (31 stop bits, up to 31
  bits, 12-bit adaptive probabilities). `frame.c` codes every P4J run-coder stream in escape mode and writes version
  3 (P4J1 layout) or 4 (P4J2 layout) exactly when a stream used the escape; otherwise version 1 or 2, byte for byte
  as before. The decoder reads 1/2 plain and 3/4 with the escape, and refuses a 3/4 frame without an escape.
  `FORMAT.md`, "Long runs: versions 3 and 4"; the false lane C paragraph of "Payloads" is corrected.
- **Which frames change.** Only P4J frames whose run-coded streams hold a run of exactly 2^23 - 1 bytes: valid
  before as version 1/2, now written as 3/4 with the E = 1 decision (the lane F decoder still reads the old ones).
  Frames with longer runs were not decodable before. On the 30 panel files no frame changes: policies 0, 1, 4, 6
  and 7-12 at one thread, `bench/bin/p4j-f` against `bench/bin/p4j-e`, 300 cases identical (`cmp`); policies 0, 1,
  4 against `bench/bin/p4b1`, 90 cases identical; both decoders exact on every frame.
- **Other length fields checked** at 32 MiB blocks (no other limit below 2^32 - 1): entry length, rows and m (u32,
  sums in 64 bits), the copy prefilter's lengths (`copy.h`, up to 2^28 - 1, each checked against the bytes left),
  PJM's run lengths (`model/pjm.c`, exponent up to 31, 32-bit mantissa), ranks (at most 255), KRANS (size_t), the
  sampled row indices (u32 below n), the inverse's counts (wide mode above 2^24, lane C). `FORMAT.md` lists them.
- **Self-check (`-DP4J_SELFCHECK`, debug only).** `b4_pack_limited()` decodes the frame it just wrote (same thread
  count) and compares; on a mismatch it prints `P4J_SELFCHECK: ...` to stderr and aborts. Compiled into every
  equiv, damage and longrun build and into `build/p4j/p4j-f-check`; not into `p4j-f` (no `P4J_SELFCHECK` string in
  the binary). `-DP4J_TEST_HOOKS` (tests only) forces a block mode, lag and prefilter for `longrun_test.c`.
- **Instructions and sizes, p4j-e -> p4j-f** (bench, one thread; sizes identical on every file and preset):
  30-file totals, encode / decode i/B: runs 259.0/142.9 -> 258.9/142.8, lite 321.8/215.3 -> 321.8/215.3, mix
  389.3/284.5 -> 389.6/284.7, fast 494.0/383.6 -> 494.1/383.6, strong 610.2/510.3 -> 610.4/510.5, auto 516.0/414.2
  -> 516.0/414.3. All within 0.1%; per-file counts move by up to +-1.5% on files above 1 MiB, and repeated runs of
  the same binary on one file move by about 1% (silesia-xml-1m, fast, decode: p4j-e 184.1-184.3 M, p4j-f
  184.2-186.0 M), so these are run-to-run noise. Peak memory unchanged (MiB, rounded).
- **Tests.** `longrun_test.c` (new; `build.sh longrun`, native and ASan+UBSan): the escape's number coder on 4019
  values up to 2^32 - 1; the run coder alone on lengths 1, 16, 17, 2^23 - 3 .. 2^23 + 2, 2^24 - 1, 2^24, 2^24 + 5,
  2^25 - 1, 2^25, 2^25 + 1 in five layouts (escapes counted, exact capacity, truncations and wrong n refused); three
  hand-built streams from `FORMAT.md` equal to the encoder's and three overlong ones refused; 402 frames: runs of
  2^23 - 1, 2^23, 2^23 + 1, 2^24 + 5 and 2^25 (32 MiB) bytes through the trial and forced RAW, DIRECT_RUN, COLUMN,
  DIFFERENCE (lags 1 and 32), STATIC, DELTA, MEAN and the copy prefilter (COPIED, COPIED_COLUMN), policies 7-12,
  packed at 1 and 4 threads (equal) and decoded at 1 and 4, every stream decoded on its own, relabelled versions
  and cuts refused; and the verifier's two inputs (`longrun_inputs.py`). Native: 5083 checks, 0 failures.
  `equiv_test.c`, `damage_test.c`: built with the self-check (equiv part 5's "20 MiB of zeros" never reached the run
  coder: it is a COPIED block, which is why it missed the bug).
- **Docs.** `model/pjm.h` and `model/DESIGN.md` brought in line with the code (lanes/E-verify.md finding 3); the
  lane E verdict above corrected per panel and the memory-steps sentence (finding 2 and 4); lanes/E.md corrected
  (per-panel verdict, memory steps that did not help, lane B table 4 bytes too large).

## Lane H, 2026-12-17/18: the suffix sort, cheaper in cycles, same output

(Folded in from `CHANGES-H.md` by the round-2 integration, lane R2; text unchanged except heading levels.)

Branch `claude/p4j-h`, on top of `claude/p4j-f` 64a28fa7. Files changed: `sort.c` only (plus the new
`sort_probe.h` and `probes-h/`). `transform.h`, `inverse.c`, `frame.c` and the frame format are unchanged.
Every frame is byte-identical to p4j-f (proof below). Full report: `native-perf-20261217/lanes/H.md`.

### What changed in sort.c (each change is marked H1-H6 in the file, with a CLAUDE 2026-12-17 (lane H) comment)

The algorithm is still Codex's SA-IS (Nong, Zhang and Chan 2009/2011) with lane A's C1-C8; the seeds, the names, the
reduced texts and the insertions of every induction sweep are the same, step for step. Only the cost per step
changed.

| | change | why it is cheaper |
|---|---|---|
| H1 | the BWT column and the sampled rows are written by the last right-to-left induction sweep (`b4_forward_col()`) | that sweep already reads T[SA[j]-1] for every slot; the separate column pass (a second random read of the whole text) is gone |
| H2 | bit 30 of every slot holding suffix q says whether q-1 is small (or q == 0); set when q is inserted, from T[q-1], which is on the cache line of T[q] just read | a sweep reads the text only for the slots that induce (about half); Codex read T[q-1] and the type bitmap for every slot, and the type branch waited for that read |
| H3 | look-ahead prefetch in the sweeps (the text byte or name of the slot 64 ahead) and a write prefetch of the next line of each bucket | the remaining random reads overlap; 256 bucket write streams are too many for the hardware prefetcher |
| H4 | the compaction after the first induction takes boundaries from the H2 flags | no random read of the boundary bitmap per small suffix |
| H5 | naming takes substring lengths from the boundary bitmap (no lengths pass, no random read of the length slot) and compares 8 bytes per step at the byte level | |
| H6 | look-ahead prefetch in naming, map-back and final seeding | |

Memory: no new allocation; the bitmaps and the order array are as before. Bit 30 is free because positions are
< 2^27 (B4_MAX). Output does not depend on CPU or threads: integer arithmetic only, prefetches are hints, no SIMD.

### Numbers (development hints on a loaded M5, not timing)

Block sort alone, 32 MiB block (first 32 MiB of the file), ns per input byte, minimum of 5 runs
(`probes-h/stage_ab`, p4j-f sorter built from the same file with the probe; two rounds, both shown):

| file | p4j-f | lane H | change |
|---|---:|---:|---:|
| webster | 27.87 / 27.98 | 17.35 / 17.40 | -38% |
| SRR835775.fastq | 22.16 / 24.57 | 16.44 / 16.38 | -26% / -33% |
| akiyo_cif.y4m | 16.47 / 16.43 | 12.21 / 12.16 | -26% |
| owid_co2.db | 17.34 / 17.66 | 14.61 / 13.34 | -16% / -24% |

Whole encoder, `bench.py` (BENCH_REPS=3, median of 3 by cycles), all 30 panel files, one thread, the old and the new
binary run back to back per file (rows: `bench/rows-p4j-h.tsv`):

| codec (policy) | set | p4j-f enc cyc/B | p4j-h enc cyc/B | change | dec cyc/B f / h | bytes out | enc peak f / h |
|---|---|---:|---:|---:|---:|---:|---:|
| runs (7) | 12 larger | 122.8 | 106.7 | -13.1% | 75.7 / 76.2 | 74,137,168 both | 202.9 / 202.9 MiB |
| runs (7), repeat | 12 larger | 119.9 | 105.3 | -12.2% | 76.1 / 76.1 | same | same |
| runs (7) | all 30 | 125.7 | 110.2 | -12.3% | 77.7 / 78.2 | 82,513,660 both | |
| mix (9) | 12 larger | 146.3 | 131.7 | -10.0% | 173.2 / 171.7 | 69,843,393 both | 202.3 / 202.3 MiB |
| mix (9) | all 30 | 149.5 | 135.5 | -9.4% | 177.7 / 175.9 | 77,658,809 both | |
| fast (10) | 12 larger | 160.8 | 146.8 | -8.7% | 191.9 / 191.7 | 69,255,301 both | 202.3 / 202.3 MiB |
| fast (10) | all 30 | 164.8 | 151.2 | -8.3% | 197.3 / 197.1 | 77,012,572 both | |

Per file (runs, first round): webster -20.9%, SRR835775.fastq -15.9%, owid_co2.db -16.0%, real_devstral gguf -12.8%,
AppleGothic.ttf -10.8%, akiyo -8.4%, feather -8.9%; small files -1% to -5%; one 441 KB file +4.3% (noise range).
Peak memory per file differs by at most 80 KiB either way (limit: +2 MiB). Decoder cycles are unchanged (the
decoder is unchanged; single-file swings such as exe__ooffice-x86 +19% are noise and do not repeat).

**The lane target (-25% encode cycles on the 12 larger files, policy 7) is NOT met: -12 to -13%.** The sort itself
fell 16-38% (table above), but on p4j-f it is only 52-78% of the encode (sampled profile: webster 78%, fastq 64%,
owid_co2.db 60%, akiyo 52%); the run coder and the mode trial are the rest and are not in this lane's files.

Instructions per byte go UP (prefetch and flag instructions) while cycles go down; instructions are not the metric.

### Tried and dropped (all measured; details in lanes/H.md and the H7 list in sort.c)

Branch-free insertion; the bucket-region type test (first version of H2) and the same at the integer levels;
two-stage prefetch at the integer levels; type in the sign bit of the names; batching reads of 64 slots per
bucket region; prefetching the boundary bitmap in naming; look-ahead 16/24 (slower) and 96/128 (no better);
writing column bytes early into the slots (H1b: faster on webster only); in `inverse.c`, walking 32/64 chains in
lockstep with 32-128 sampled rows per block: 5-10%, within the noise, so `inverse.c` is unchanged.

### Verification

- `panel_cmp.sh` p4j-f vs p4j-h, all 30 panel files, policies 0 1 4 6 7 8 9 10 11 12, threads 1 and 4: ALL SAME,
  600 cases (frames identical, both decoders exact).
- `build.sh equiv`: native, scalar, ASan+UBSan, ASan+UBSan scalar, x86-64 SSE2 and x86-64 scalar (Rosetta), each
  with its test-scale twin: all pass (6600 cases each; parts 4, 5, 6).
- `build.sh ttest` (Codex's exhaustive binary strings 0-15): pass. `build.sh suite` (native and scalar): frame rows
  identical to phase4b/evidence. `build.sh heap`: every frame within its bound.
- `probes-h/sa_cmp`: suffix array, column and rows equal to the p4j-f sorter: SA_CMP PASS, 326,503 checks (exhaustive small and generated inputs, slices of the four files).

## Lane I, 2026-12-17/18: frame decisions (blocks up to 64 MiB, small-input trial, auto rule, finding 1)

(Folded in from `CHANGES-I.md` by the round-2 integration, lane R2; text unchanged except heading levels.)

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

### Frame format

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

### Changes and numbers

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

### Targets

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

## Lane G, 2026-12-17/18: the PJM model, cheaper in cycles (PJM stream version 2)

(Folded in from `CHANGES-G.md` by the round-2 integration, lane R2; text unchanged except heading levels.)

Branch `claude/p4j-g` (local, not pushed), started from `claude/p4j-f` (64a28fa7). Only `model/` changed, plus this
file. Every change to existing code is marked `CLAUDE 2026-12-17 (lane G):`. Lane report:
`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/G.md`.

**The metric is cycles.** Two kinds of measurement are used below:

- **Model alone.** `model/pjcyc.c` (new) runs `pjm_enc`/`pjm_dec` on block-sorted strings and reads the process's
  cycles and instructions through `proc_pid_rusage`, taking the minimum over 3 runs. Lane F's model (`pjm.c` of
  64a28fa7) and lane G's were built with the same flags and run back to back on the same strings. The noise between
  two runs of one binary was at most 0.7% (encode) and 1.7% (decode). Across sessions it was up to about 2%.
- **Whole codec.** `bench.py` with `BENCH_REPS=3`, one thread. The rows are in `bench/rows-p4j-g.tsv`. p4j-f-mix,
  p4j-f-fast and p4j-f-lite were measured again in the same run, just before their lane G counterparts. Two other
  lanes were running on the machine (Apple M5) throughout, so whole-codec cycles drift by a few percent between
  sessions. For example, p4j-f-mix decode was 171.9 c/B in lane F's rows and 175.9 c/B here.

### 1. Where the decode cycles went (lane F's model, measured before any change)

The test strings were 4 block-sorted strings (text, table, weights, media; 45.6 MB): webster.b1, owid_co2.db.b0,
weights__bf16.b0 and akiyo.b1. The variants were built from a copy of lane F's model with switches: `noupd` skips
every model update, `small` keeps the tables in L1, `bf` makes the coder branch-free, and `la`/`pm` replace parts
of the walk.

| preset | decode c/B | no updates | tables in L1 | branch-free coder | decisions/B | c/decision |
|---|---:|---:|---:|---:|---:|---:|
| lite | 94.3 | 42.5 | 92.5 | 93.7 | 2.1-3.0 (weights 7.1) | about 42 |
| mix | 117.0 | 50.4 | 118.4 | 114.0 | same | about 45 |
| fast | 152.0 | 130.1 | 146.7 | 146.4 | same | about 55 |

What this shows:

- **The cost is the serial chain.** Each decision needs the prediction, then the coder, then the update, and the
  next prediction depends on the bit just decoded.
- **Cache misses are not the cost.** Shrinking the tables so they fit in L1 saved only 2-4%.
- **Branch mispredictions are not the cost either.** A branch-free coder saved only 1-4%.
- **Encode is about half the cost of decode,** because the encoder knows every bit in advance, so its chain is not
  serial.

### 2. Changes kept

| # | change | effect (model alone, 4 strings, decode c/B unless noted) |
|---|---|---|
| G1 | **Look-ahead in the symbol walk.** While the decision at node v is being decoded, the predictions at both children are computed; the bit then selects one, without a branch. Nothing the update at v writes is read by a child's prediction. The one exception, strong's shared `tr` cell, is handled by recomputing the prediction. This is speculative precomputation (Roth and Sohi, HPCA 2001). | the main gain |
| G2 | **Mask update for lite and mix, branch for fast and strong** (`PJM_DEC_MASK`). | mix -3.7%; with a mask, fast is 2% slower |
| G3 | **Leaf children are not predicted.** The branch on the tree's shape is well predicted. | lite -4%, mix -2%, fast -4% |
| G4 | **Model state split into `Tables` and `Model`.** `Tables` holds the squash, stretch and rate tables, shared and read-only (27 KB). `Model` holds one segment's state. Rows are initialised only when they are first used: a symbol's rows when it first heads a run, a node's rows when the tree is built. | small blocks; see section 5 |
| G5 | **Cached row pointers in `HPred`** (APM row, `tr` cell, `t2` slot), so the update does not compute the addresses again. | strong encode +13% → +1% |
| G6 | **No per-run copy of the segment state.** | encode instructions: lite -4.5%, strong -3.3% |
| G7 | **The encoder initialises every run head's rows before the first run** (`choose_depths` reports the heads). This removes the `seen[]` test from its loop. | lite encode 42.5 → 41.9 |
| G8 | **Segments (stream version 2).** K = min(8, max(1, n/4 MiB)) independent segments per block. The stream describes itself, and `pjm_enc_t`/`pjm_dec_t` run the segments on threads. | see sections 3 and 4 |

### 3. Results

#### Model alone: lane F vs lane G, same 4 strings (71.3 MB), back to back (`build/g/abfinal.txt`)

| preset | enc c/B F → G | dec c/B F → G | dec change | dec i/B F → G | bytes F → G |
|---|---|---|---:|---|---|
| lite | 40.6 → 41.9 | 83.7 → 58.3 | **-30.3%** | 143 → 187 | 14540816 → 14535261 |
| mix | 58.9 → 57.7 | 107.0 → 71.2 | **-33.5%** | 198 → 313 | 14331613 → 14324911 |
| fast | 71.8 → 70.3 | 135.6 → 97.8 | **-27.9%** | 278 → 440 | 14159632 → 14165472 |
| strong | 89.9 → 91.9 | 175.3 → 137.0 | **-21.8%** | 377 → 688 | 14064270 → 14062800 |
| auto | 84.6 → 86.2 | 162.7 → 124.6 | **-23.4%** | 345 → 615 | 14076088 → 14074618 |

Decode now retires more instructions (the look-ahead does the work for both children) in fewer cycles. Decode IPC
is 4-5.7.

#### Whole codec, `bench.py`, one thread (`rows-p4j-g.tsv`)

The 12 larger files (panel-rest):

| codec | out bytes | enc c/B | dec c/B | dec i/B | dec MiB |
|---|---:|---:|---:|---:|---:|
| c18 | 66524689 | 144.2 | 136.1 | 425.9 | 220 |
| p4j-f-lite | 67440589 | 162.9 | 139.9 | 208.1 | 142 |
| **p4j-g-lite** | 67477182 | 149.4 | **105.0** | 262.2 | 142 |
| p4j-f-mix | 66760259 | 164.2 | 175.9 | 274.9 | 141 |
| **p4j-g-mix** | 66772553 | 175.9 | **121.7** | 413.1 | 141 |
| p4j-f-fast | 66207209 | 179.1 | 198.3 | 371.2 | 142 |
| **p4j-g-fast** | 66239747 | 187.5 | **156.3** | 570.5 | 142 |
| p4j-g-strong | 65971376 | 225.8 | 218.4 | 877.5 | 143 |
| p4j-g-auto | 66169390 | 203.9 | 175.1 | 676.4 | 141 |

p4j-f-strong and p4j-f-auto were not re-measured here. In lane F's own rows they were 204.2/243.9 and 189.0/218.0
(enc/dec c/B).

All 30 files: every codec round-trips (`failures: none`).

| preset | bytes F → G | change |
|---|---|---:|
| lite | 78487520 → 78524113 | +0.047% |
| mix | 77658809 → 77671103 | +0.016% |
| fast | 77012572 → 77045110 | +0.042% |
| strong | 76701371 → 76731729 | +0.040% |
| auto | 76938335 → 76971208 | +0.043% |

The 18 quick files give identical bytes in every preset: their blocks are under 8 MiB, so K = 1.

#### Against the targets

| target | result |
|---|---|
| mix decode at or below codec 18 (123.1 c/B on the larger 12) | **met**: 121.7 (c18 measured 136.1 in the same run) |
| fast decode within 20% of codec 18 | **met against the same-run c18** (156.3 / 136.1 = +14.8%). **Missed against the quoted 123.1** (+27%). |
| encode no slower for any preset | **missed, model alone:** lite +3.2%, strong +2.2%, auto +1.9%; mix -2.0%, fast -2.1%. In the whole codec this is under the noise (section 4). |
| total bytes within 0.1% | **met**: at most +0.047% (all 30 files); +0.054% for lite on the larger 12 |
| decoder peak at most 4 MiB above p4j-f | **met**: at most +560 KiB (auto, akiyo); most files are lower (down to -576 KiB) |

### 4. Encode, whole codec

On the larger 12, `bench.py` shows lite -8%, mix +7% and fast +5% in encode c/B. These differences are not
reliable. The whole-codec encode is dominated by the sorter, and the sorter's timing moves with the load from the
other lanes.

To check, an alternating A/B was run (`build/g/encab.sh`: f g f g f g on webster, owid_co2.db and akiyo). Encode
c/B per run:

| policy | p4j-f | p4j-g |
|---|---|---|
| 8 (lite) | 147.3, 152.0, 130.1 | 132.2, 132.6, 129.3 |
| 9 (mix) | 138.3, 147.4, 164.9 | 157.3, 136.4, 149.1 |
| 10 (fast) | 156.6, 164.4, 172.8 | 168.5, 163.1, 163.6 |
| 11 (strong) | 198.8, 207.5, 211.8 | 193.4, 203.7, 206.6 |

The spread within one binary is up to ±12%, far larger than the model's encode change of 1-3%.

### 5. Segments and threads (stream version 2)

**Stream layout.**
- Byte 0 is `0x80 | (K-1)<<4 | shaped0<<2 | preset`, with bit 3 zero.
- When K > 1, byte 1 holds `shaped` for segments 1..K-1, followed by K-1 u32 LE lengths, each at least 4. The last
  segment is the rest of the stream, also at least 4.
- A block under 8 MiB therefore keeps lane F's length exactly.
- The decoder refuses a K that is not `pjm_segments(n)`, unused shaped bits, bit 3 set, a version-1 first byte, a
  length under 4 or past the end, and a segment that does not end on its own flush.

**Size cost of K.** On the 26 panel files at 32 MiB blocks (model alone), compared with lane F:

| preset | change |
|---|---:|
| lite | +0.010% |
| mix | -0.024% |
| fast | +0.033% |
| strong | +0.026% |
| auto | +0.014% |

The worst block is owid_co2.uncompressed.feather.b0, at +0.20% to +0.26%.

**Threads.**
- `pjm_enc_t(…, threads)` and `pjm_dec_t(…, threads)` give the same bytes at every thread count. Each test checks
  this at 1, 2, 3, 4 and 8 threads, and `panel_builds.sh` checks it at the frame level at 1 and 4 threads.
- The encoder writes each segment into its proportional slice of the output and compacts afterwards. If a slice
  overflows, it falls back to one thread.
- Model alone, mix, webster.b0 + akiyo.b1 (45.6 MB, K = 8), wall-clock decode MB/s:

  | threads | decode MB/s |
  |---:|---:|
  | 1 | 65.1 |
  | 2 | 110.3 |
  | 4 | 144.5 |

  Encode goes from 78.7 to 172.8 MB/s. The machine was shared with other lanes during this run.
- `frame.c` still calls the one-thread entry points (`pjm_enc_ws`, `pjm_dec`); see "For the integrator".

**Lockstep interleaving in one thread** (Giesen, "Interleaved entropy coders", arXiv 1402.3392) was implemented
(`PJM_LOCKSTEP`) and measured:

| preset | 1 segment | 2 segments | 4 segments |
|---|---:|---:|---:|
| mix | 73.8 | 76.1 | 77.2 |
| fast | 98.9 | 103 | 106 |

It is slower: after G1 the decoder is limited by throughput, not by latency (IPC 4-5.7). The default is 1, so each
thread decodes its segments one after another.

### 6. Small blocks

- `Model` is sized by use: the strong-only `t2`/`tr` tables and the fast/strong final-map rows are only
  initialised when used, and rows only for symbols that occur.
- Model set-up per call is about 300K instructions (lite), 420-520K (fast) and 490-660K (strong).
- On 16 KiB files, about 3,600 i/B occur for every codec, including codec 18 and the runs coder. This is process
  start-up, not model state.
- Decoder peaks are equal or lower than lane F's on the quick panel. For example, loghub-16k mix goes from 2400 to
  2160 KiB. A few fast/strong cases are +16 to +64 KiB, because `Tables` is a separate allocation.
- Still above codec 18:

  | file | preset | lane G | codec 18 |
  |---|---|---:|---:|
  | pdf (478 B) | mix | 1760 KiB | 1152 KiB |
  | pdf (478 B) | fast | 2608 KiB | 1152 KiB |
  | esc50 | fast | 5280 KiB | 4800 KiB |
  | esc50 | strong | 5536 KiB | 4800 KiB |

- Not done: compacting the `t1`/`la`/`apl` rows by symbol slot (estimated about 1.5% speed cost), and lazy `apt`
  rows.

### 7. Tried and dropped (all measured back to back, model alone)

| idea | result |
|---|---|
| Lockstep interleaving of 2 or 4 segments in one thread | +3% to +7% decode (section 5) |
| Root prediction computed before the run length | lite -1.6%, mix +0.5%, fast +4% |
| Branch-free recency update (XA) | lite -3%, mix +0.7%, fast -1%: noise, mixed |
| 8-byte stores for short runs (XB) | lite -2%, mix +2%, fast +1.5%: noise, mixed |
| Mask update for fast/strong | fast +2% |
| `la`/`apl` stored per symbol (`[s][e]`) instead of per step (`[e][s]`) | no change; lane D's order kept |
| Hoisting the head-walk context before the run length | no change (lite encode 42.5 both ways) |

### 8. Proofs

- **`model/test.sh`**: all 12 steps PASS, natively and under ASan+UBSan. The steps are seeds, roundtrip, corrupt,
  seg-segments, seg-seeds, seg-corrupt, san-seeds, san-corrupt, san-seg-segments, san-seg-seeds, san-seg-corrupt
  and san-roundtrip.
  - The pjtest-seg builds use 4 KiB segments (`-DPJM_SEG_BYTES=4096`), so every K from 1 to 8 occurs.
  - `segments 600` reports, by K, 1:62 2:22 3:32 4:30 5:25 6:25 7:28 8:76. It checks capacity exact and minus one,
    and identical bytes at 1/2/3/4/8 threads. It refused 85,850 damaged segment tables. Of 11,010 lengths moved by
    one byte, all were refused and none decoded.
- **`panel_builds.sh`**: `ALL SAME: 180 cases` covers all 30 files, policies 7-12, threads 1 and 4. The frames are
  identical in the native, scalar, x86-64 (Rosetta) and x86-64 scalar builds, and decode exactly.
- **`equiv_test`**, built from a copy with the one version check changed (see below): native, scalar, x86-64 and
  ASan+UBSan, full and test scale, all exit 0.
- **Bench**: every codec round-trips on all 30 files.

### For the integrator

1. **Bump the frame version.** PJM streams are now version 2, and version 1 streams (first byte `0x40..0x47`) are
   refused. A P4J2 frame with a PJM column from lane F cannot be decoded by lane G's model.
2. **`equiv_test.c` part 6** checks `(st[0]&0xF8)!=0x40`. It must become `(st[0]&0x88)!=0x80`; `(st[0]&3u)+1` is
   unchanged. With that change, the part 6 totals are:

   | scale | lane F | lane G |
   |---|---|---|
   | full | 63084644 → 15540145 | 63084644 → **15549949** (+9804 B, +0.063%, from blocks of 8 MiB or more that now have K ≥ 2) |
   | test scale (`P4J_TEST_SCALE`) | | 37918820 → **7006481** |

   The other counts are unchanged: 251 frames; column coded by runs/lite/mix/fast/strong 0/21/29/25/43; 2040 bit
   flips, 2040 cuts and 9945 coder bytes refused.
3. **Use the thread entry points.** `frame.c` should call `pjm_enc_t(…, inner)` and `pjm_dec_t(…, inner)` with the
   block's thread share. The bytes do not depend on it.
4. **Heap accounting.** Count one `Model` per running thread (`pjm_state_bytes()` still gives one full state), plus
   the 27 KB `Tables` in the decoder.

### Provenance

- Ideas come from published papers: speculative precomputation (Roth and Sohi 2001) and interleaved entropy coders
  (Giesen 2014), together with lane D's and lane F's code and my own measurements.
- No file on the excluded list was opened. No library-specific technique is used.

## Lane R2, 2026-12-17/18: integration of round 2 (lanes H, I, G merged, in that order)

Branch `claude/p4j-r2` (local). Merge commits: H `47d32025` (sort.c, same bytes), I `fa81e995` (frame), G `3c4a5f8a`
(model, plus the integration below). No textual conflict: the three lanes touched disjoint files. Each change below is
marked `CLAUDE 2026-12-17 (lane R2):` in the code. Report with all tables:
`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/R2.md`.

### What the integration changed

- **Frame versions 5 and 6** (`frame.c` `j_magic()`, `j_layout()`, `j_escaped()`, `pack_j()`, `prepare_j()`,
  `b4_unpack_limited()`; FORMAT.md "Versions 5 and 6"). Lane G's PJM writes stream version 2 and refuses version 1, so
  PJM frames are now version 5 (6 with the long-run escape) and versions 2 and 4 are refused. 1 and 3 are unchanged.
- **Segments on the block's threads** (`col_enc()`/`col_dec()` call `pjm_enc_t()`/`pjm_dec_t()` with `j_inner()` =
  threads / blocks; `encode_task()` and `decode_task_j()` count min(inner, K) model states when inner > 1). Same
  bytes at any thread count; nothing changes at one thread.
- **Tests**: `equiv_test.c` part 6 expects `P4J\5`, the version 2 stream byte (`(b & 0x88) == 0x80`) and refuses a
  frame relabelled 2 or 4; `damage_test.c` and `longrun_test.c` know versions 5 and 6; `build.sh` builds `p4j-r2`.
- `CHANGES-G.md`, `CHANGES-H.md`, `CHANGES-I.md` folded in above (sections "Lane H", "Lane I", "Lane G").

### Proofs after each merge (all pass)

| merge | build.sh equiv suite ttest heap cli | damage (3 files x policies 7-12, two builds) | longrun (native, ASan+UBSan) | panel_builds.sh (30 files x policies 7-12, threads 1/4, 4 builds) | model/test.sh |
|---|---|---|---|---|---|
| +H | pass | pass | pass, 5083 checks | ALL SAME, 180 | (model unchanged) |
| +H+I | pass | pass (37,878 refused) | pass, 5109 checks | ALL SAME, 180 | (model unchanged) |
| +H+I+G | pass | pass (37,878 refused) | pass, 5109 checks | ALL SAME, 180 | 12 of 12 PASS |

equiv_test part 6 totals: full 63,084,644 -> 15,550,455 (H+I: 15,540,651; +9,804 B from blocks of 8 MiB or more,
the same delta lane G reported); test scale 37,918,820 -> 7,006,588 (unchanged by G: small blocks have K = 1).

### Before and after (bench.py, BENCH_REPS=3, one thread, 30 files, one quiet session; A/A within 0.3% in total)

| preset | bytes p4j-f -> p4j-r2 | enc cycles/B | dec cycles/B |
|---|---|---|---|
| mix (same session) | 77,658,809 -> 77,296,211 (-0.47%) | 148.8 -> 137.4 (-7.7%) | 160.8 -> 115.0 (-28.5%) |
| fast (same session) | 77,012,572 -> 76,691,048 (-0.42%) | 165.2 -> 152.9 (-7.4%) | 197.1 -> 146.4 (-25.7%) |
| runs (p4j-f from the reference figures, other session) | 82,513,660 -> 82,167,788 | 132 -> 113.7 | 80 -> 78.4 |
| lite (idem) | 78,487,520 -> 78,142,212 | 143 -> 118.9 | 136 -> 99.8 |
| strong (idem) | 76,701,371 -> 76,387,095 | 207 -> 180.1 | 250 -> 195.9 |
| codec 18 (same session) | 77,450,761 | 123.7 | 124.5 |

Stacking for mix (enc / dec cycles per byte, bytes): p4j-f 148.8 / 160.8, 77,658,809; +H 134.9 / 159.9, same bytes;
+I 139.6 / 162.2, 77,312,294; +G 137.4 / 115.0, 77,296,211. Lane I's 64 MiB blocks cost +4.7 encode cycles/B
(webster, devstral) and raise the peak memory maxima to 282 / 219 MiB (codec 18: 303 / 220); with 32 MiB blocks mix
would be 77,671,103 bytes, larger than codec 18, so the 64 MiB rule is kept.

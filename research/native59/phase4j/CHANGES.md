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

## Lane K, 2026-12-18: the suffix sort on several threads, the inverse without a copy

CLAUDE 2026-12-18 (lane R3): folded in from `CHANGES-K.md` (removed) by the round-3 integrator; text unchanged except the heading levels.

Owned files: `sort.c`, `transform.h`, `inverse.c`, new `probes-k/`. Every change carries a
`CLAUDE 2026-12-18 (lane K)` comment. `frame.c` is not changed here: `probes-k/frame-k.patch` is the
patch for the integrator (section "For the integrator").

Bytes: the suffix array is unique, so no change in this lane can change a frame. Checked: frames at
policies 7 and 9 byte-identical to `bench/bin/p4j-r2` on all 30 panel files at 1, 2 and 4 threads
(`panel_cmp.sh`, 180 cases, with the threaded sort wired into the frame by the patch).

### Result in one paragraph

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

### K1: one block sorted by a team of threads (sort.c)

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
CLAUDE 2026-12-18 (round-3 verification): the PPAM 2017 citation was **not checked** against the programme's
survey (`understand/LITERATURE-PERF.md`), which lists Lao, Nong, Chan and Xie, "Fast in-place suffix sorting on a
multicore computer", IEEE Transactions on Computers 67(12), 2018 (and Xie, Nong, Lao and Xu, IEEE TC 2020), not a
PPAM 2017 paper; lanes/K.md does not name its source, and downloads are not allowed, so it is not known which one
lane K used. Treat the PPAM entry as unverified.
The window bounded by the bucket cursors is this lane's (the papers use fixed blocks and treat a
block that feeds itself separately). Provenance note: parallel induced sorting is also publicly known
as a feature of libsais; its source was not read, nor any other file BRIEF rule 3 forbids.

#### Why the speed-up is small (measured)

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

### K3: the inverse in wide mode without a copy (inverse.c)

In wide mode (some byte occurs more than 2^24 times) `visit()` read the output byte from the column,
`src[row - (row >= rows[0])]`, so an in-place inverse (src == out) had to copy the column first (n
bytes). Now the byte is derived from the LF value already computed: the byte whose LF range holds
v-1, i.e. the largest c with starts[c] <= v-1, found from a 4 Ki-entry table (`tbl`, cells of 2^sh
rows) and, when a cell holds a range boundary, a binary search between the bytes at the cell's two
ends. The chain (v) is unchanged and the byte is off its critical path. The primary row gives the
byte of the row before it, as the old read did. Same output bytes; the n-byte copy is gone. Verified
by the large ramps of `ttest big` (ramp256: 128 MiB of zeros, wide, in place, 16 threads) and by
`equiv`. With the patch, frame.c's decoder heap bound drops the matching `+ (n > wide ? n : 0)`.

### For the integrator (probes-k/frame-k.patch, against frame.c of claude/p4j-r2)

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

### Tried and dropped

- K1 v1: fixed blocks of 64 Ki slots, a block that could feed itself replayed by thread 0 with the
  phase-1 results. On 32-64 MiB blocks most blocks were unsafe; 0.94-1.15x. Replaying showed that the
  sequential write phase alone costs as much as the whole fused one-thread sweep.
- K1 with 12 bytes per slot (value seen, word, bucket): replaced by 5 (word, bucket), as windows are
  safe by construction.
- K2 (one thread): keep the bucket cursor in a register across consecutive inserts into the same
  bucket. webster 19.80 vs 19.75, akiyo 13.23 vs 13.50, owid_co2.db 13.77 vs 13.51 ns/B: nothing.
- Window sizes: 64 Ki fixed (more barriers and shared cache lines at range edges than it saved);
  kwin(n) = n/64 clamped to [64 Ki, 512 Ki] kept.

### Files

- `sort.c`: K1 (section between `sort_ids` and the threaded helpers; `sort_level` call sites;
  `sort_bytes`, `b4_sa`, `b4_forward_col`).
- `transform.h`: `b4_sort_par_heap()` prototype and comment.
- `inverse.c`: K3.
- `probes-k/sa_par.c`: `check` (threaded sort against the p4j-f sorter and against itself at one
  thread, files, slices and 8 generated kinds up to 3,000,001 bytes) and `time`.
- `probes-k/build.sh`: sa_par, sa_par_tiny (K_MIN=64, K_MINW=16, K_WIN=256: the threaded path with
  tiny windows on small inputs), sa_par_tsan, stage_k.
- `probes-k/frame-k.patch`: the frame.c patch above.

## Lane L, 2026-12-18: the verifier's findings, encoder overhead, small files, auto, block count by content

CLAUDE 2026-12-18 (lane R3): folded in from `CHANGES-L.md` (removed) by the round-3 integrator; text unchanged except the heading levels.

CLAUDE 2026-12-18 (lane L): new file, not Codex code. Report: `.../native-perf-20261217/lanes/L.md`. Start:
`claude/p4j-r2` (92cdd7e9). A file of its own (as CHANGES-I.md was) so that the round-3 lanes do not collide in
`CHANGES.md`. Files changed: `frame.c`, `copy.h`, `FORMAT.md`, `README.md`, `equiv_test.c`, `longrun_test.c`,
`build.sh`; new: `crc.h`, `prof.h`, `probes-l/`. Not touched: `sort.c`, `transform.h`, `inverse.c`, `model/`.

### What changed

| # | change | bytes | where |
|---|---|---|---|
| 1a | Decoder in two phases: every block's column decoded in parallel (as before), then the inverses ONE AT A TIME in one scratch buffer per frame; the last inverse gets all threads | same | `frame.c` `decode_col()`, `decode_inv()`, `decode_chain()`, `j_decode_bound()` |
| 1b | Decoder refuses a block above 64 MiB (`j_valid_block()`) | valid frames of lanes C-I unchanged | `frame.c`, FORMAT.md |
| 1c | One layout per frame: a P4J2 frame (5/6) must contain a column block and name a coder (1-4) in every column entry; a column-free frame of policies 8-12 is written as version 1 (3 with escapes) | column-free frames of policies 8-12: version byte and CRC only | `frame.c` `pack_j()`, `prepare_j()`; tests |
| 1d | F-verify finding 1: confirmed closed by lane I (longrun test, native and ASan) | - | - |
| 2a | Copy prefilter: a 6-bit tag of the next 8 bytes in the top bits of each dictionary slot, an 8-byte check at offset MIN_COPY-8 and an 8-byte-at-a-time match length; candidates that cannot match are rejected without touching the text | same (proved: equiv prefilter 5,989 inputs equal, all panel frames identical) | `copy.h` `reduce_step()` |
| 2b | Frame CRC-32C in three interleaved streams (Gopal et al. 2011), combined in GF(2) | same value | `crc.h`, `frame.c` |
| 2c | Stage profiler (`-DP4J_PROF`; `p4j-l-prof`) | - | `prof.h`, hooks in `frame.c` |
| 4 | Auto (policy 12): strong when the column has < 0.24 runs per byte, fast below 0.98, else mix (was 0.55 / 0.70) | policy 12 only | `frame.c` `auto_coder()` |
| 5 | Inputs of 32-64 MiB split in two equal blocks when 16 sampled chunks look like order-0 noise (mean of per-chunk min entropy >= 5.5 bits/byte): devstral only on the panel | devstral -0.43% (mix) | `frame.c` `j_enc_split()` |

No frame version changes: every frame written here decodes with the round-2 decoder (the decoder rules only got
stricter). FORMAT.md, section "Lane L", states the rules and the decoder's worst-case memory.

### Measurements

Bench rows: `bench/rows-p4j-l.tsv` (BENCH_REPS=3, one thread, 30 panel files, cycles = median of three; the machine
was shared with other agents, load 3-6). Binaries: `bench/bin/p4j-l` = commit 56e15fc2 (lane L work in progress:
every change above except the final auto thresholds, which were 0.45 / 0.80, and the per-chunk form of the split
rule, which then took the 16 chunks together; on all 30 panel files its frames for policies 7-11 are byte-identical
to the final commit's); `bench/bin/p4j-lf` = the final commit (auto measured with it). Old: `bench/bin/p4j-r2`.

#### Session 1 (all presets, old and new back to back; codec after codec)

| preset | bytes r2 | bytes L | enc c/B r2 | enc c/B L | dec c/B r2 | dec c/B L |
|---|---:|---:|---:|---:|---:|---:|
| runs (7) | 82,167,788 | 82,040,478 | 114.0 | 107.4 (-5.8%) | 77.4 | 76.8 (-0.8%) |
| lite (8) | 78,142,212 | 78,043,555 | 134.9 | 123.8 (-8.2%) | 105.8 | 103.8 (-1.9%) |
| mix (9) | 77,296,211 | 77,191,058 | 147.7 | 136.5 (-7.6%) | 120.2 | 117.8 (-2.0%) |
| fast (10) | 76,691,048 | 76,579,400 | 156.3 | 147.1 (-5.9%) | 146.7 | 145.8 (-0.6%) |
| auto (12), WIP rule 0.45/0.80 | 76,680,393 | 76,488,891 | 156.3 | 151.9 | 149.7 | 152.9 |
| codec 18 | 77,450,761 | | 127.3 | | 129.7 | |
| bzip3 | 77,278,574 | | 270.1 | | 174.0 | |

A/A (p4j-l-mix twice, same binary, same session): encode 136.5 / 135.6 (0.7%), decode 117.8 / 116.1 (1.4%).
The byte change of every preset is devstral (item 5); all other files are byte-identical to round 2 for policies
7-11. Mix against codec 18: -0.33% bytes, encode +7.2% (round 2: +16.0%), decode -9.2%.

#### Encoder overhead outside the sort and the model (item 2; p4j-l-prof, mix, one thread, cycles per input byte)

| | before (r2 code + profiler) | after |
|---|---:|---:|
| all 30 files | 10.89 | 6.59 |
| copy prefilter, all files | 7.80 | 3.58 |
| CRC | 0.48 | 0.25 |

Files of 1 MiB and more, overhead after (target 5): webster 2.6, devstral 2.9, ooffice 2.6, ooffice-x86 2.5,
weights 2.7, parquet 2.9, canterbury 2.3, kennedy-xls 4.0 meet it; users_noindex 9.3 (before 21.4), genomics 8.1
(17.3), fastq 8.4 (17.1), owid_co2.db 7.8 (15.1), AppleGothic 9.0 (19.3), loghub_all 7.8 (17.6), akiyo 10.1
(14.1), feather 7.3 (11.3), hubble 7.9 (9.4), the zip 7.2 (7.8), loghub-1m 17.4 (19.9), xml-1m 17.2 (19.5) do
not. What is left there: the prefilter itself (5-8 c/B on databases, logs, fastq and the font: one hash, one slot
and one 8-byte compare per input byte), the sampled trial's sort and run coder on non-copy blocks (3-5 c/B on
akiyo, feather, hubble, the zip) and, on the two 1 MiB files, lane B's copy trial (two sorts of 128 KiB: 10.6 c/B
of sort plus 3 of run coder), whose size P was chosen for its verdicts (lanes/B.md). Everything else (frame, moves,
allocation, auto's count, lane delta) is below 0.2 c/B. About 1 c/B is the command-line shell's (kwrap.h, not
lane L's: file I/O and its own single-chain CRC).

#### Small files (item 3; panel-quick.tsv, 18 files, session 1, Mcycles)

| | round 2 | lane L |
|---|---:|---:|
| lite encode / codec 18 encode | 5,068 / 4,734 (+7.1%) | 4,744 / 4,734 (+0.2%) |
| fast decode / bzip3 decode | 5,914 / 5,966 (-0.9%) | 5,910 / 5,966 (-0.9%) |
| auto decode / bzip3 decode | 6,054 / 5,966 (+1.5%) | final rule, session 3: 6,179 against fast 6,047 |

The fixed (per-process) costs are the same for every codec here (about 15 Mcycles of start-up). The encode gap to
codec 18 was the per-byte overhead (prefilter, trials) on the 1-5 MB files of this panel, cut by item 2. The decode
gap to bzip3 is the model's decode cost on weights, parquet, ooffice-x86, hubble and genomics (model/, lane J's).

#### Auto (item 4; session 3: final binary, back to back with fast)

| | bytes | enc c/B | dec c/B |
|---|---:|---:|---:|
| p4j-l-fast-aa | 76,579,400 | 149.0 | 146.9 |
| p4j-lf-fast | 76,579,400 | 148.5 | 147.2 |
| p4j-lf-auto (0.24 / 0.98) | 76,569,502 | 149.2 | 147.6 |

Auto is 9,898 bytes smaller than fast at +0.48% encode and +0.28% decode cycles against p4j-lf-fast (+0.14% /
+0.50% against the other fast run; the two fast runs differ by 0.3% / 0.2%). The target (at most fast's bytes and
cycles) is therefore met on bytes and missed on cycles by less than the measurement spread, i.e. not shown to be
met. No threshold rule on r meets it with a margin: fit on session 1's rows (`probes-l/autofit2.py`): lane I's
rule -4,160 bytes at +3.5% / +3.1%; 0.45 / 0.80 -90,509 at +3.0% / +4.8% (measured +3.2% / +4.8%); 0.30 / 0.75
-43,000 at +1.2% / +1.2%; 0.24 / 0.98 -9,915 at +0.20% / +0.34%. r does not tell what strong gains: webster
(r = 0.29) gains 0.6% for +735 Mcycles encode, owid_co2.db (0.30) 1.3% for +461.

#### Block count by content (item 5)

devstral, mix: 24,225,259 -> 24,120,106 bytes (-0.43%); every preset gains 0.1-0.2% of the panel total from it.
webster and akiyo stay one block. Per-chunk means: devstral 5.83 bits, webster 4.95, akiyo 3.57; prefixes of
40-64 MiB of webster + akiyo + devstral + feather 4.40-4.95 (not split). The first form of the rule (entropy of the
16 chunks together, in `p4j-l`) split a 56 MiB prefix of webster + akiyo and lost 1.78% there; the per-chunk form
does not (`probes-l/splitmix.sh`: 36, 48, 56, 60, 64 MiB all identical to one block).

#### Decoder memory (item 1a; peak footprint of the whole command, MiB, `/usr/bin/time -l`; machine shared)

Inputs: prefixes of a concatenation of panel files (webster, akiyo, devstral, feather; deleted afterwards).
Encode at one thread, decode at 1 and 4 threads (`probes-l/bigmem.sh`, final commit; codec 18 = `bench/bin/c18`).

| input | mix enc | mix dec 1T / 4T | auto enc | auto dec 1T / 4T | codec 18 enc | codec 18 dec 1T / 4T |
|---|---:|---:|---:|---:|---:|---:|
| 32 MiB - 1, 32 MiB, + 1 | 194 | 167 / 168 | 194 | 167 / 170 | 239 | 170 / 181 |
| 64 MiB - 1, 64 MiB | 394 | 333 / 335 | 394 | 334 / 338 | 420-423 | 302-303 / 313 |
| 64 MiB + 1 (two blocks) | 245 | 205 / 207 | 245 | 206 / 209 | 423 | 303 / 313 |
| 128 MiB - 1, 128 MiB, + 1 | 585-586 | 428 / 430 | 585 | 429 / 433 | 835 | 607 / 617 |
| 130 MiB | 588 | 434 / 436 | 587 | 435 / 439 | 844 | 612 / 620 |

Round 2 (`p4j-r2`) on the same 128 MiB input and frames: mix 478 / 479, auto 479 / **690** (finding 1); lane L
decodes those same frames in 428 / 430 and 430 / 434. Codec 18 decodes it in 607 / 617. The peak no longer moves
with the thread count (at most +5 MiB from 1 to 4 threads: the PJM states of the running segments).
Single-block inputs of 32 to 64 MiB are unchanged from round 2 and still above codec 18 when decoding (333 against
302 at 64 MiB): one 64 MiB block needs 4(n+1) bytes of links next to its n-byte output.

Speed cost (`probes-l/samedec.sh`: the round-2 frames decoded by both binaries, three runs each, wall seconds):
128 MiB auto frame (two blocks, strong + mix): one thread 5.45-5.53 against 5.45-5.60 (none); four threads
2.36-2.40 against 2.03-2.09 (+15%). 128 MiB mix: one thread 4.44-4.48 / 4.42-4.49, four threads 1.83-1.94 /
1.84-1.87 (none). Single-block frames (64 MiB, akiyo, devstral): no difference. The cost appears when one block's
column decode (strong is the slowest) used to overlap with the other block's inverse; now the inverses wait for
each other, and `inverse.c` gains little from the extra threads.

#### Four threads (KW_THREADS=4, wall seconds, three runs each, old and new alternated; machine shared)

Wall seconds of three runs (machine shared, load 3-5), `probes-l/t4.sh`; old = `p4j-r2`, new = `p4j-lf`; each
binary encodes and decodes its own frame (so auto and devstral differ in frame too):

| input | policy | encode old | encode new | decode old | decode new | decode peak old / new (MiB) |
|---|---|---|---|---|---|---|
| 128 MiB | mix | 2.81-2.85 | 2.74-2.80 | 1.81-1.88 | 1.80-1.85 | 479 / 430 |
| 128 MiB | auto | 2.90-2.92 | 3.12-3.14 | 2.04-2.07 | 2.44-2.46 | 690 / 433 |
| akiyo | mix | 0.77-0.85 | 0.74-0.77 | 0.48-0.50 | 0.48-0.49 | 182 / 181 |
| akiyo | auto | 0.82-0.88 | 0.79 | 0.58-0.61 | 0.58-0.59 | 185 / 184 |
| webster | mix | 1.02-1.04 | 0.99-1.14 | 0.47-0.48 | 0.46-0.49 | 207 / 207 |
| webster | auto | 1.13-1.14 | 1.04-1.09 | 0.65-0.66 | 0.54-0.56 | 213 / 209 |
| devstral | mix | 1.54-1.62 | 1.06-1.14 | 0.86-0.87 | 0.79-0.85 | 221 / 143 |
| devstral | auto | 1.47-1.50 | 1.15-1.17 | 0.84 | 1.04-1.12 | 221 / 146 |

devstral is now two blocks (encoded on two threads; -31% encode wall with mix) and auto codes them fast instead of
mix (slower to decode, 54 KB smaller); webster's auto is now fast instead of strong; the 128 MiB auto frame went
from strong + mix (COLUMN, COPIED_COLUMN) to fast + fast: its 4-thread decode is slower both because fast decodes
more slowly than mix and because of the two-phase schedule (on the same frame: +15%, above).

### Proofs (final commit)

All on the final commit, `build.sh equiv suite ttest heap damage longrun` (rc 0) plus the panel scripts:

- **Randomized test** (`equiv_test`, seed 20261217) in six builds (native, -DP4J_SCALAR, ASan+UBSan, ASan+UBSan
  scalar, x86-64 under Rosetta, x86-64 scalar), each at normal and test scale: 6,600 cases equal; prefilter 5,989
  inputs equal (the tagged dictionary gives the same output); part 6: 251 PJM frames, 130 column-free frames
  written as version 1, every frame relabelled to the other layout refused; auto's preset checked against the
  decoded column with the new thresholds.
- **Long-run test**: 402 frame cases, 5,511 checks, 0 failures, natively and under ASan+UBSan (F-verify finding 1:
  0 relabelled frames accepted).
- **Damage test**: policies 7-12 on the three damage files, under ASan+UBSan (normal and test scale) and natively
  (-O2, `probes-l/damage_native.sh`): every damaged frame refused.
- suite and suite_scalar: frame rows identical to phase4b's evidence; ttest exhaustive binary pass; heap: every
  frame within its bound; trial_heap: every frame within b4_encode_heap at 1, 2, 4 threads and decoded within
  b4_decode_heap (the new two-phase bound).
- **30 panel files, policies 7-12**: frames identical at 1, 2 and 4 threads and decoded exactly at each
  (`panel_threads.sh`, 180 cases); frames identical in the scalar, x86-64 and x86-64 scalar builds, decoded exactly
  (`panel_builds.sh`, 180 cases, ALL SAME).
- **Block limit**: a scratch copy of frame.c with J_ONE = 128 MiB (test only) writes a 65 MiB input as one block;
  lane L's decoder refuses it, round 2's accepts it (`probes-l/one128.sh`, policies 7 and 9).
- **Big inputs** 32, 64, 128 MiB +-1 and 130 MiB (made from panel files, deleted): round trip at 1 and 4 threads,
  peaks in the table above; lane L below codec 18 when encoding at every size, and when decoding at 32 MiB and at
  64 MiB + 1 and above; above it at 64 MiB (one block).
- **Encoder peak <= codec 18 on every panel file**, policies 7-12, one thread (`probes-l/encpeak.py`): no exception.
  Decoder peak above codec 18 on 3-7 files per policy by 1-9 MiB (akiyo 180 / 172, feather 91 / 83, AppleGothic
  79 / 78, a 478-byte PDF 3 / 1, owid_co2.db 104 / 103 and canterbury 18 / 17 with strong), as in round 2.

### For the integrator

- `bench/wrappers/kwrap.h` computes its own single-chain CRC-32C over every input and output (about 0.4 c/B per
  direction); `crc.h`'s three-stream form gives the same value at about a third of the cost and would help every
  codec measured through the shell. Not changed here (not lane L's file).
- `inverse.c` scales poorly with threads (a 64 MiB policy 7 block: 1.14 s at one thread, 0.97 s at four); with the
  inverses now one at a time this is what is left of the 4-thread decode time.
- Decoder peak above codec 18 on some single-block files (akiyo 180 against 172 MiB, the feather file 90 against
  83, a 64 MiB input 333 against 303): 4(n+1) bytes of links plus the n-byte output for one block of up to 64 MiB.
  Lowering it needs the inverse (`inverse.c`) to work in less than 4 bytes per symbol.
- The small-file decode gap to bzip3 is the model's (lane J).

## Lane J, 2026-12-18: the model's encoder (same bytes)

CLAUDE 2026-12-18 (lane R3): folded in from `CHANGES-J.md` (removed) by the round-3 integrator; text unchanged except the heading levels.

CLAUDE 2026-12-18 (lane J). New file. Lane J changed only `model/` (`pjm.c`, `pjm.h`, `DESIGN.md`). The frame,
the stream and every byte are unchanged: no stream version, no `frame.c` change. Report: lanes/J.md in the
native-perf-20261217 folder. Every code change carries a "CLAUDE 2026-12-18 (lane J)" comment.

Nothing measured here is official timing. The machine was shared throughout (load 5 to 7, other lanes running
sanitizer and equivalence tests).

### What changed (all same bytes)

Encoder (`model/pjm.c`):

1. **Path table.** `Model.path[256][MAX_DEPTH]`, filled by `tree_from_depths(..., with_path = 1)` (encoder only).
   The encoder's head walk reads its nodes from it instead of descending by `child[bit]` and comparing ranges.
   The state grows by 6,144 bytes (`pjm_state_bytes()`: 2,505,292 -> 2,511,436 on arm64).
2. **Decision queue** ("THE ENCODER'S DECISION QUEUE" in `pjm.c`). The encoder's `coder_bit()` stores
   `p << 48 | bit` in a linear 64-bit queue and codes the entry stored `PJM_ENC_LAG` = 8 calls earlier. The coding
   step is `umulh(hi - lo, entry)`, equal to lane D's `(hi - lo) * p >> 16` for every input (proof in the comment;
   a plain formula is used where `__int128` is missing). `seg_begin()` queues the header and first symbol and codes
   them in bulk (`enc_push()`, `enc_drain()`); `enc_room()` rewinds the queue once per run; `encode_segment()`
   codes the last entries before the flush. The queue lives on the stack (512 x 8 = 4 KB per segment task).
   `PJM_ENC_LAG=0` restores direct coding (built and checked to compile with `-Werror`).
3. **Branch-free small steps.** `run_len()` (8-byte XOR and count-trailing-zeros; a byte loop is the scalar twin
   under `P4J_SCALAR`, big-endian and non-GCC builds), `ilog2_32()` for the length exponent, `len_class()` from a
   33-entry table (shared with the decoder, same values), the recency update with selects (lite skips it: lite
   never reads c1..c3, rcls or plc). The exponent bound check is now the decoder's only.
4. **Skip rule by mask in the encoder**, `PJM_ENC_MASK(preset)`: lite, mix and fast; strong keeps the branch.

Decoder:

5. **Grandchild ids one level ahead**, `PJM_DEC_GRAND(preset)`: lite and mix only.

Kept as switches, off (measured worse): `PJM_DEC_LATE_APM` (final map on the chosen child only).
`pjm.h`: lane D's "largest block tested is 45,621,044 bytes" corrected (R2-verify's nit), and the state size note.

### Numbers

#### Model alone (pjcyc, four strings of lane G, 71 MB; median of 3; two runs of each binary back to back)

Cycles per byte. "Spread" is the larger difference between the two runs of the same binary.

| Preset | encode r2 | encode J | change | decode r2 | decode J | change | spread |
|---|---:|---:|---:|---:|---:|---:|---:|
| lite | 41.95 | 32.80 | -21.8% | 58.55 | 55.05 | -6.0% | enc 0.1, dec 0.1 |
| mix | 57.90 | 46.00 | -20.6% | 71.15 | 69.70 | -2.0% | enc 0.4, dec 1.0 |
| fast | 71.00 | 57.00 | -19.7% | 98.60 | 96.40 | -2.2% | enc 0.6, dec 0.2 |
| strong | 93.00 | 81.95 | -11.9% | 139.00 | 134.05 | -3.6% | enc 1.1, dec 3.5 |

Instructions per byte rose for the encoder (mix 194.9 -> 234.0: the masked skip rule does the update's arithmetic
every time) while cycles fell.

#### Whole codec (bench.py, BENCH_REPS=3, CYCLES, 30 panel files, one thread; rows-p4j-j.tsv)

| Codec | out bytes | enc c/B | dec c/B |
|---|---:|---:|---:|
| p4j-r2-mix | 77,296,211 | 143.8 | 116.5 |
| p4j-j-mix | 77,296,211 | 129.3 (-10.1%) | 113.3 (-2.7%) |
| p4j-r2-fast | 76,691,048 | 155.5 | 148.5 |
| p4j-j-fast | 76,691,048 | 147.0 (-5.5%) | 149.5 (+0.7%, within the noise) |
| p4j-j-lite | 78,142,212 | 114.8 | 96.9 |
| p4j-j-strong | 76,387,095 | 168.5 | 189.1 |
| p4j-j-auto | 76,680,393 | 149.0 | 149.5 |

#### Four threads (wall seconds, /usr/bin/time, KW_THREADS=4, medians of 3, alternated; shared machine)

webster, akiyo_cif.y4m and real_devstral_vblk0.gguf at policies 8-11: encode -2% to -17% in 11 of 12 cases;
webster at lite read +5% in the first set and equal (1.16 s against 1.16 s, five more runs each) in a re-run.
Decode -6% to +4%, within the noise of 0.01 s timers at load 5. Details in lanes/J.md.

### Targets

| Target | Result |
|---|---|
| lite model-alone encode <= 32 c/B | missed: 32.8 |
| mix <= 43 | missed: 46.0 |
| fast -15% | met: -19.7% |
| decode no slower | met in the model alone (every preset faster); whole codec fast +0.7% within the noise |
| fast decode -15% more | missed: -2.2% (three attempts, see DESIGN.md 7.1) |
| bytes identical | yes |

### Proofs

- `model/test.sh` (12 steps, native and ASan+UBSan, segment build): all PASS.
- All 33 block-sorted panel strings, 5 presets, 1 and 4 threads: stream hashes identical to lane G's code, round
  trip exact; one 67,108,864-byte string (two joined): identical, exact.
- `panel_builds.sh` p4j-j with -scalar, -x86, -x86-scalar, policies 8-12, 30 files: 150 cases ALL SAME.
- `panel_cmp.sh` bench/bin/p4j-r2 against bench/bin/p4j-j, policies 8-12, threads 1 and 4: 300 cases ALL SAME.

### Provenance

Ideas: software pipelining (Lam, PLDI 1988) for the queue; the high-half multiply is plain arithmetic; the rest
are standard branch-free forms. No file of BRIEF rule 3 and no source of bsc, libbsc, libsais, bzip3, bzip2,
divsufsort or zstd was opened. Lane J did not check whether any of those libraries uses a delayed coder or the
same multiply; it is not claimed as new.

## Lane R3, 2026-12-18: integration of round 3 (lanes K, L, J merged, in that order)

Branch `claude/p4j-r3` (local). Start `claude/p4j-r2` (92cdd7e9). Commits: merge K `264c6a69` (sort.c, inverse.c,
transform.h, probes-k/), K's `frame-k.patch` applied `23709152`, merge L `d32d69ca` (frame, with the conflict
resolution below), merge J `968843f3` (model/), integration `a55a1eed` (build.sh, CHANGES folded, probes-h). Each
change of this lane is marked `CLAUDE 2026-12-18 (lane R3):` in the code. Report with all tables:
`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/R3.md`. No frame or stream version changes:
K and J keep every byte, L's byte changes are its own (devstral as two blocks, auto 0.24/0.98, column-free frames of
policies 8-12 written as version 1/3).
CLAUDE 2026-12-18 (round-3 verification): "no frame or stream version changes" is wrong in one case: this decoder
refuses the column-free version 5 frames that round-2 encoders wrote (section "Round 3 verification" below).

### What the integration changed

- **Lane K's frame patch** (`probes-k/frame-k.patch`) applied to round 2's frame.c: the sort gets the block's thread
  share (`b4_forward_col(..., b->inner)`, inner = `j_inner()` = threads / blocks, so a frame of k blocks at T threads
  never runs more than T sort threads), `encode_task()` adds `b4_sort_par_heap(n, inner)`, `copied_heap()`.
- **Conflicts in frame.c** (lane L rewrote the decoder in two phases): the sort call keeps lane L's profiling hooks and
  lane K's thread share; `copied_heap()` (K) and the now unused `decode_task_j()` (L) are both kept.
- **Lane K's decoder saving carried into lane L's phase 2.** K's patch decoded a COPIED_COLUMN block in place inside
  `decode()`, but lane L's P4J decoder no longer calls `decode()` for column blocks. `decode_inv()` now inverts the
  column in place in the block's output region (links at the start of the frame's scratch), moves the m-byte copy
  stream into the links' place and puts the dictionary after it; `j_scratch_size()` is max(al16(4(m+1)), al16(m) +
  512 KiB) instead of al16(m) + max(4(m+1), 512 KiB); `j_decode_bound()` drops the wide-copy term (inverse.c K3).
  Decoder peak, one thread, mix: akiyo 179.8 (r2) / 179.3 (lane L alone) -> **154.1 MiB** (codec 18: 171.5); the
  feather file 90.3 -> 78.9 (82.6); fastq 111.5 -> 94.4; owid_co2.db 102.6 -> 86.8. Same bytes; the heap tests pass.
- `build.sh cli` builds `p4j-r3` (four variants); the old names (b c e f i r2 l) are built only with
  `CLI_NAMES=...` (they were all built from the same merged sources: 28 compiles for one program).
- `probes-h/build.sh`: stage_ab and sort_bench link `src/algo/par.c` (lane K's note: sort.c needs it now).
- `CHANGES-K.md`, `CHANGES-L.md`, `CHANGES-J.md` folded in above; `r3_tables.py` (new) prints lanes/R3.md's tables.

### Proofs after each merge (all pass; each from an exported copy of its commit)

| merge | equiv (6 builds + test-scale twins) | suite, ttest | heap + trial_heap (30 files, threads 1, 2, 4) | damage (3 files x policies 7-12, ASan+UBSan, 2 scales) | longrun (native, ASan+UBSan) | panel_builds.sh (30 files x 7-12, threads 1/4, 4 builds) | model/test.sh |
|---|---|---|---|---|---|---|---|
| +K (`23709152`) | pass; part 6 15,550,455 / 7,006,588 | pass | within bounds | 37,878 refused | 5109 checks, 0 failures | ALL SAME, 180 | (model unchanged) |
| +K+L (`d32d69ca`) | pass; part 6 15,549,277 / 7,005,801 (lane L's) | pass | within bounds | 37,878 refused | 5511 checks, 0 failures | ALL SAME, 180 | (model unchanged) |
| +K+L+J (`a55a1eed`) | pass; part 6 15,549,277 / 7,005,801 | pass | within bounds | 37,878 refused | 5511 checks, 0 failures | ALL SAME, 180 | 12 of 12 PASS |

Also on the final build: frames identical at 1, 2, 4 and 8 threads and decoded exactly at 1 and 8 (30 files x
policies 7-12, 180 cases); p4j-r3 frames byte-identical to lane L's `p4j-lf` (`panel_cmp.sh`, 30 files x 7-12, 180
cases, both decoders exact); 64 MiB (one block) and 128 MiB (two blocks) inputs, policies 7, 9, 10, 12: frames identical
at 1, 2, 4, 8 threads.

### Before and after (bench.py, BENCH_REPS=3, one thread, 30 files, one quiet session; cycles per input byte)

| preset | p4j-r2 bytes / enc / dec | p4j-r3 bytes / enc / dec | codec 18 (same session) |
|---|---|---|---|
| lite | 78,142,212 / 118.8 / 99.5 | 78,043,555 / 101.4 / 94.5 | 77,450,761 / 123.8 / 124.3 |
| mix | 77,296,211 / 136.9 / 114.6 | **77,191,058 / 117.3 / 111.3** | |
| fast | 76,691,048 / 152.8 / 146.3 | 76,579,400 / 131.1 / 144.6 | |

A/A in the same session: codec 18 123.8 / 123.9 and 124.3 / 124.4, p4j-r3 mix 117.3 / 117.5 and 111.3 / 111.4. **mix
is now smaller than codec 18 and faster in both directions over the 30 files** (-0.34% bytes, -5.3% encode, -10.5%
decode cycles; peak memory at most codec 18's on every file when encoding, above it by at most 0.6 MiB on 2 small files
when decoding). On the 18 small files mix still encodes 2.8% slower than codec 18. Stacking (mix, 30 files): +K
137.5 / 115.4 (no one-thread change, as lane K said), +L 131.0 / 114.6, +J 117.3 / 111.3.
CLAUDE 2026-12-18 (round-3 verification): corrected in the next section: per file, mix beats codec 18 on all three
on 4 of 30 files in the verifier's run, not 5; of the two files where mix's decoder peak is above codec 18's,
AppleGothic (15 MB) is in the 12-larger panel; and single-block inputs of 32 to 64 MiB need more memory than codec 18.

## Round 3 verification (2026-12-18)

An independent verifier checked `claude/p4j-r3` (1a0df106): report
`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/R3-verify.md`, coordinator's errata at the
end of `lanes/R3.md`. No correctness problem: the verifier's build is bit-identical to `bench/bin/p4j-r3` (sha256
d7126f78...608f), the bytes are exact on all six presets and every rival, every 30-file cycle total is within 0.6% of
R3's, frames are identical at 1-16 threads (180 + 150 cases, 1,200 repeated encodes), 210 round trips are exact,
ThreadSanitizer, ASan and UBSan found nothing, and `build.sh equiv` passes in all six builds. This commit changes
comments and documents only (crc.h, FORMAT.md, README.md, this file); the command-line binary is bit-identical.

| finding | severity | what this commit does |
|---|---|---|
| Memory on 64 MiB single-block inputs: a 64 MiB input coded as ONE column block decodes in 333-338 MiB against codec 18's 275-303 MiB (+10% at 1T, +7% at 4T on webster + akiyo prefix; +23% on 16 MiB each of four panel files), and on the mixed input encodes in 404 against 376 MiB. R3's 64 MiB row (274 / 208 MiB) was not a one-block frame. "No more memory than codec 18" fails for single-block inputs of 32 to 64 MiB | major | documented: FORMAT.md ("Decoder memory, worst case"), README.md. **Still open** (round 4; `frame.c` `decode_inv()` / `j_scratch_size()`: 4(n+1) bytes of links plus the output; encoder: the SA plus the trial buffers) |
| p4j-r3 refuses the column-free version 5 frames that p4j-r2 and earlier P4J2 encoders wrote under policies 8-12 (e.g. 4 MiB of one byte, `v5 COPIED`), with no version bump; R3 said "no frame or stream version change" | minor | documented: compatibility note in FORMAT.md ("Versions 5 and 6", "Lane L"), statements in README.md and in "Lane R3" above corrected. No code change: P4J frames are research frames and not stable between rounds |
| "mix beats bsc -e2" (R3's all-30 table: YES) is a tie: mix encodes 0.3% slower in the verifier's run (117.8 against 117.4 cycles per byte); it holds on the 12 larger files (-0.8% encode, near noise) | minor | documented here and in README.md (R3's table is outside the repository; corrected in lanes/R3.md's errata) |
| A/A spread up to 0.55% in 30-file totals (per file 0.935-1.040), not "at most 0.2%" | minor | documented here and in README.md: treat differences below about 0.6% of a total as noise |
| crc.h: `p4j_multmodp()` is zlib's crc32.c `multmodp()` statement for statement and `p4j_x8nmodp()` follows `x2nmodp()`; not marked as zlib-derived | minor | **fixed**: crc.h's header now says Apache-2.0 except the parts following zlib, which keep zlib's licence; both functions are marked as altered versions (zlib 1.2.12, crc32.c by Mark Adler: renamed, CRC-32C polynomial, exponent computed directly instead of from zlib's table); zlib's notice is reproduced unaltered, as in the repository's NOTICE. README.md says NOTICE must list the file if it moves into src/ |
| R3 said the decoder peak is above codec 18's "on 2 small files"; AppleGothic (15 MB) is in the 12-larger panel | nit | documented (note at the end of "Lane R3" above) |
| Per file, mix beats codec 18 on all three on 4 of 30 files (R3: 5; csv-16k is within noise) | nit | documented (same note) |
| Lane K's citation "Lao, Nong, Chan and Xie, PPAM 2017" is not in the programme's survey | nit | marked as not checked in lane K's literature list |

Binary check: `build.sh cli` (the same command and flags that built `bench/bin/p4j-r3`) rebuilt `build/p4j/p4j-r3`
from this commit; its SHA-256 equals `bench/bin/p4j-r3`'s. `build.sh equiv` was run once as a smoke test.

## Lane N, 2026-12-18 (round 4): the suffix sort by a different route (same bytes)

(Folded in from `CHANGES-N.md` by lane R4; its title was "CHANGES, lane N (round 4): the suffix sort by a different route (Claude, 2026-12-18)"; subsections demoted one level.)

Owned files: `sort.c` (every change carries a `CLAUDE 2026-12-18 (lane N)` comment, marked N1 to N6), new
`probes-n/` (`ls_check.c`, `build.sh`). `transform.h` is unchanged. No frame, format or interface change: the
suffix array of a text is unique (implicit smallest terminal), so every frame is byte-identical to p4j-r3's (checked,
see "Proof"). Notes with all tables: `lanes/N.md` in the programme folder.

Base: `claude/p4j` 7514f1ad (binary `bench/bin/p4j-r3`, sha256 d7126f78...). New binary: `bench/bin/p4j-n`
(sha256 ba78b15c...; the first build, with N1's peak regression, is kept as `bench/bin/p4j-n-v1`), codecs `p4j-n-runs/lite/mix` (KW_POLICY 7/8/9) in `bench/codecs.d/p4j-n.json`.

### What changed, per route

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

### Numbers (development cycles on a shared machine, not official timing)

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

### Proof of same output (final sort.c, binary bench/bin/p4j-n)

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

### Provenance

Sources read: phase4j's own files and lane notes, the verifier's scripts of round 3. Not opened: src/algo/sais,
lzp, qlfc, rangecoder.h, src/codecs/bwt*.c, their bindings copies, or the source of bsc, libbsc, libsais, bzip3,
bzip2, divsufsort, zstd. Notes for the integrator: prefix doubling (N1) is the algorithm of Larsson and Sadakane's
qsufsort, and libdivsufsort's second stage is publicly described (Johannes Fischer and Florian Kurpicz, "Dismantling
DivSufSort", Proceedings of the Prague Stringology Conference 2017) as a tandem-repeat sort based on it; N1 was written
from the TCS 2007 paper's description, with its own buffer
and give-up rule. The carry-chain classification (N3) and the branch-free compaction (N6) are textbook bit and
branch techniques; libsais may use similar ones, it was not read. Nothing here was written from memory of a
library's code.
CLAUDE 2026-12-18 (lane R4F, note rewritten by lane R4G): the venue of Fischer and Kurpicz (Prague Stringology
Conference 2017) was added by lane R4F, first as a bracket "[lane R4F: ...]" inside the sentence; lane R4G put the
whole citation into the sentence and completed it in lanes/N.md too.

## Lane P, 2026-12-18 (round 4): the frame - small files, four threads, encoder memory

(Folded in from `CHANGES-P.md` by lane R4; its title was "Lane P (Claude 2026-12-18): the frame - small files, four threads, encoder memory"; subsections demoted one level.)

CLAUDE 2026-12-18 (lane P): new file, not Codex code. Base: `claude/p4j` at 7514f1ad (round 3, `bench/bin/p4j-r3`).
Report: `.../native-perf-20261217/lanes/P.md`. Bench rows: `bench/rows-p4j-p.tsv` (binary `bench/bin/p4j-p`, codecs
`p4j-p-runs/lite/mix/fast/auto`, with `p4j-r3-lite`, `p4j-r3-mix` and `c18` in the same session).

Encoder only. No frame version, no decoder change. On the 30 panel files every frame of policies 7-12, at 1, 2, 4
and 8 threads, is byte-identical to `p4j-r3`'s (no verdict changed on the panel). One new encoder choice (P7) changes
the frames of 32-64 MiB inputs whose halves are unrelated (none on the panel).
CLAUDE 2026-12-18 (lane R4G): P7 is disabled (section "Lane R4G"): it also split inputs whose halves share content in
another byte mix, at a cost of 9-14.5% in bytes; 32-64 MiB inputs are again coded as round 3 coded them.

### Changes

| id | where | what | bytes |
|---|---|---|---|
| P1 | `copy.h` `reduce_step()`, `frame.c` `prefilter_args()` | strict prefix test for blocks >= 256 KiB under the trial: the prefilter stops when its output is above 7/8 of the input read at n/8 or at n/4 (was: above 31/32 at n/8 only). A block is taken only at <= 7n/8 - 4, so these runs were wasted (users_noindex: 7.9 c/B of prefilter that was thrown away) | same on the panel; a verdict can change on an input whose prefix copies badly and whose rest copies well. **Removed by lane R4F** (see "Lane R4F" below) |
| P2 | `copy.h` | fast literal loop (no tag/valid branches per byte; stops at the next check, pause, cap or n - 64); tag = hash of the 64-byte window (was its first 8 bytes); rolling hash as `a*33 + (in - out*33^6)` (same value mod 2^32) | identical prefilter output (hash-checked on 8 prefilter-heavy files; whole panel frames identical) |
| P3 | `frame.c` `trial_sample_capped()` | sampled trial reads at most 256 KiB (was n/64: up to 1 MiB). Only blocks above 16 MiB change; every panel verdict is kept (akiyo's DIFFERENCE/COLUMN ratio 1.057, threshold 0.95; feather 2.66) | same on the panel |
| P5 | `frame.c` `PreRun`, `encode()` | block thread share > 1: the prefilter's first step (to the n/8 check) runs on a second thread during the trial; its dictionary and state are handed over when the trial picks a column mode | same (the step is the same function on the same input) |
| P6 | `frame.c` `pack_j()`, `crc.h` | (lane R4F: now only when the blocks leave a thread free) 3+ threads and n >= 1 MiB: the input's CRC on its own thread while the blocks are coded, combined with the header's CRC (`p4j_crc32c_cat()`, CRC-32C linearity; `p4j_multmodp`/`p4j_x8nmodp` were already in `crc.h` under the zlib notice) | same CRC value |
| P7 | `frame.c` `j_enc_split()` | a 32-64 MiB input whose sampled chunks of the first half all differ from those of the second (order-0 histograms, L1 distance >= len/2 for every pair) is two blocks. **Disabled by lane R4G** (see "Lane R4G" below) | panel unchanged; the four-file 64 MiB input of R3-verify: 16,437,750 -> 16,143,281 bytes (mix) |

Tried and rejected (lanes/P.md): B2 copy trial at P = 32 or 64 KiB (flips ttf and loghub-1m verdicts); a branch-free
candidate test in the prefilter (slower); B2 before the trial (helps ttf only); a cap on the flat-case sample (zip only,
~0.1%); sequential blocks for a two-block input at 4 threads (four16: 285 instead of 428-442 MiB, but 15-35% more
wall time, also on devstral).

### Before / after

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

## Lane M, 2026-12-18 (round 4): the inverse - less memory on large single blocks, real use of threads (same bytes)

(Folded in from `CHANGES-M.md` by lane R4; its title was "CHANGES, lane M (Claude, 2026-12-18): the inverse transform: less memory on large single blocks, real use of threads"; subsections demoted one level.)

Base: `claude/p4j` 7514f1ad (`bench/bin/p4j-r3`). Files: `inverse.c` (changed), `inverse.h` (new),
`probes-m/` (new: `frame-m.patch`, `build.sh`, `inv_bench.c`, `len_test.c`, `panel_m.sh`, `memwall.sh`,
`m_tables.py`). The encoder does not
change: every frame is byte-identical to p4j-r3's. Every change in `inverse.c` carries a `CLAUDE 2026-12-18
(lane M)` comment; the long ones (M1, M2, M3) explain the method, the literature and the proof of "same bytes".
Report with all tables: `native-perf-20261217/lanes/M.md`. Nothing here is official timing.

### M1: compact links for columns above 32 MiB (`inverse.c`, "Compact links"; `inverse.h`)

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

### M2: the walk on two or more threads by a ruling set (`inverse.c`, "The walk on several threads")

- Was: 16 chains (the frame's 16 sampled rows) split over the threads: 0.455 s at one thread, 0.428 s at four.
- Now, with threads >= 2 and n >= 1 MiB: list ranking with a ruling set (Reid-Miller, "List ranking and list scan on the Cray C-90",
  SPAA 1994; Sibeyn, "Ultimate parallel list ranking?", HiPC 1999; JaJa, "An Introduction to Parallel Algorithms",
  1992, chapter 3):
  n/16384 extra start rows (4096 at 64 MiB; at least 4 per lane, at most 65536), each piece walked until the next start row, bytes parked in the output buffer in
  16 KiB chunks, then moved to their positions through the dead links. Accepted only when the pieces form one path
  that meets every sampled row at its position (exactly the chains' check); otherwise the chains run as before.
- `b4_inverse_heap(n, threads)` (new, inverse.h): the heap this walk mallocs (pool, pieces, rulers; 1.30 MiB at 32
  MiB, 1.58 MiB at 64 MiB, four threads; 0 at one thread); the frame patch adds it to the decoder bound.

### M3: four tiles in lockstep in the counting passes (`inverse.c` histogram(), links(), hist_c(), fill_c())

- Was: one counting loop per thread, h[c]++ per byte; in a BWT column's runs every increment waits for the last.
- Now: four independent tiles (or four 64K-row blocks) per task, one byte of each per step. Same counts, same ranks.
  Several tables against this dependency are folklore; zstd's histogram is publicly known to use four. This code
  follows the idea, not any source. The compact fill writes four 24-bit entries as three 32-bit words.

### Numbers (Apple M5, 10 cores, shared: load 8-29 during the runs; development measurements, not timing evidence)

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

### Proofs (all passed)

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

### For the integrator

- Apply `probes-m/frame-m.patch` to frame.c (lane P owns it): `#include "inverse.h"`; the lag offset and
  j_scratch_size() use b4_inverse_scratch() (COPIED_COLUMN only when m <= n); j_decode_bound() adds the largest
  b4_inverse_heap(len, inner) of the frame's blocks. Without the patch the decoder still works (scratch is never more
  than 4(n+1)) but allocates the old 4(n+1) bytes and its bound misses the 1.3-2.1 MiB ruling heap.
- Build lists are unchanged: inverse.h is header-only, inverse.c already linked.
- Exploratory p4j-mc (threshold 1 MiB instead of 32 MiB): peaks of mid-size files drop 15-18% (owid_co2.db 86.6 ->
  71.7, AppleGothic 78.3 -> 64.0, akiyo 154.4 -> 129.8 MiB); 30-file decode cycles runs 77.99 vs 78.47, mix 121.87
  vs 118.73 (+2.6%, within this run's noise). Not adopted: the task allows no cost at 32 MiB or less; it needs a
  quiet back-to-back measurement first.

## Lane Q, 2026-12-18 (round 4): the model's decoder (same bytes)

(Folded in from `CHANGES-Q.md` by lane R4; its title was "phase4j CHANGES, lane Q (Claude, 2026-12-18): the model's decoder, same bytes"; subsections demoted one level.)

CLAUDE 2026-12-18 (lane Q). New file. Lane Q changed only `model/`: `pjm.c`, `pjm.h`, `DESIGN.md`, `build.sh`,
`test.sh`, and two new files, `gentables.c` and the generated `pjm_tables.h`. The frame, `frame.c`, `build.sh` of
phase4j and every other file are unchanged; no patch for them is needed (`build.sh cli` compiles `model/pjm.c`, which
includes `pjm_tables.h` from its own folder). Every change in the code carries a `CLAUDE 2026-12-18 (lane Q):`
comment. Notes with all measurements: `lanes/Q.md`.

**Bytes: unchanged.** All 30 panel files, policies 8 to 12, 1 and 4 threads: frames byte-identical to
`bench/bin/p4j-r3` (300 cases). Scalar, x86-64 and x86-64 scalar builds (Rosetta): byte-identical (150 cases).
The PJM stream version stays 2. The allowed byte change (fast, strong, auto) was not used.

### Numbers

Whole codec, `bench.py`, BENCH_REPS=3, one thread, cycles per input byte; r3 and Q run back to back, twice (the
second pass in reverse order, codecs `*-qaa`); rows `bench/rows-p4j-q.tsv`. Machine shared (load about 4), not
official timing. Below 0.6% is noise.

| Codec | decode r3 | decode Q | change | encode r3 | encode Q |
|---|---:|---:|---:|---:|---:|
| lite, all 30 | 93.7 / 94.8 | 83.8 / 84.3 | **-10.6% / -11.1%** | 102.1 / 103.0 | 102.4 / 103.1 |
| lite, 18 small | 106.7 / 108.4 | 94.2 / 95.9 | -11.7% / -11.5% | 120.9 / 122.5 | 121.2 / 123.1 |
| lite, 12 larger | 91.8 / 92.8 | 82.3 / 82.6 | -10.3% / -11.0% | 99.4 / 100.2 | 99.6 / 100.2 |
| mix, all 30 | 111.4 / 111.4 | 105.0 / 105.7 | **-5.7% / -5.1%** | 118.0 / 118.7 | 118.4 / 118.7 |
| mix, 18 small | 128.4 / 130.1 | 120.3 / 122.2 | -6.3% / -6.1% | 140.6 / 142.7 | 140.5 / 142.2 |
| mix, 12 larger | 108.9 / 108.7 | 102.8 / 103.3 | -5.6% / -5.0% | 114.7 / 115.2 | 115.2 / 115.2 |
| fast, all 30 | 144.5 / 144.8 | 134.9 / 135.4 | **-6.6% / -6.5%** | 132.4 / 132.7 | 132.4 / 132.8 |
| fast, 18 small | 169.2 / 172.0 | 158.1 / 158.3 | -6.6% / -8.0% | 158.6 / 160.8 | 158.8 / 160.9 |
| fast, 12 larger | 140.9 / 140.9 | 131.5 / 132.0 | -6.7% / -6.3% | 128.5 / 128.6 | 128.5 / 128.7 |
| strong, all 30 | 188.3 | 188.6 / 188.9 | +0.2% / +0.3% (noise) | 161.3 | 160.1 / 160.6 |
| auto, all 30 | 146.2 | 135.4 / 136.2 | -7.4% / -6.8% | 135.1 | 133.3 / 133.7 |

Model alone (`pjcyc`, four block-sorted strings, 45.6 MB, base = round 3, back to back, quiet machine):

| Preset | decode before -> after | change | encode before -> after |
|---|---:|---:|---:|
| lite | 60.4 -> 51.0 | -15.6% | 35.0 -> 35.1 |
| mix | 75.8 -> 70.3 | -7.3% | 49.4 -> 49.4 |
| fast | 107.6 -> 97.7 | -9.2% | 62.5 -> 62.3 |
| strong | 148.3 -> 148.3 | 0% | 88.4 -> 88.6 |

Fixed cost of one call (2-byte block, thousands of instructions, encode / decode): lite 241 / 231 -> 60 / 56, mix
241 / 231 -> 60 / 57, fast 303 / 321 -> 124 / 134, strong 325 / 343 -> 146 / 167.

Four threads (KW_THREADS=4, wall seconds for all 30 files, median of three interleaved runs, machine shared):
decode lite 3.46 -> 3.14, mix 4.03 -> 3.84, fast 5.22 -> 5.19; encode unchanged within noise (fast was re-run five
times alternated: 5.82 against 5.72).

### Targets

| Target | Result |
|---|---|
| Fast decode -15% (model alone), same bytes | **missed**: -9.2% (whole codec -6.5%) |
| Lite decode 55.1 -> 47 or less (-15%) | **met** in the model (-15.6%); whole codec -11% |
| Mix decode -8% | **missed narrowly**: -7.3% in the model (-8.0% in an earlier run of the same code); whole codec -5.4% |
| Mix encode 46 -> 43 | **not reached**: unchanged |
| Small blocks: remove fixed costs | constant tables moved to build time: -170 to -180 thousand instructions per call; what remains is listed below |

### What changed (pjm.c)

1. **THE LEAN DECODER WALK** (`lean_pred`, `lean_update`, `lean_walk`; lite, mix and fast decoders). Lane G's
   one-level look-ahead kept; same arithmetic.
   - Stretch caches `Node.s0c` (st[t0 >> 4]) and `Model.s1c[s][v]` (st[t1 >> 20]), refreshed after every update:
     a prediction no longer waits for a counter load followed by a table load. The largest single gain.
   - A prediction is two registers: R = p << 48 | pm, and for fast the knot address. The coder takes R directly
     (lane J's high-half multiply proof).
   - Fast: the recency state (which of s, c1, c2 lie below a node, and on which side) is carried down the walk
     (`Tables.t90`, `Model.spread`) instead of read from `ins`; proof in the code. Trees deeper than 21 levels
     (never produced on the panel, possible in a valid stream) take lane G's path; the decoder builds the 64 KiB
     `ins` only for them.
   - Fast: lane D's skip rule by mask (3% fewer cycles than the branch in this form).
   - Fast: the two final-map knots as one 32-bit load and store (16-bit fallback for big-endian or other compilers).
2. **Lite decoder:** skips the recency list (lite never reads it; its encoder has skipped it since lane J), and
   writes runs with 8-byte stores instead of a call of memset() (never past the segment's end).
3. **CONSTANT TABLES** at build time: `gentables.c` compiles `pjm.c` with `PJM_GEN_TABLES`, runs `tables_init()` and
   prints `pjm_tables.h`, which every other build includes as the static `const Tables PJM_TB`. `test.sh` step
   `tables` regenerates it and compares. `pjm_state_bytes()` is one Model: 2,511,436 -> 2,621,008 bytes on arm64
   (+131,072 for `s1c`, +2,048 for `spread`, -23,552 tables). The encoder never touches `s1c` or `spread`.
4. `Node.aptoff` (the node's first final-map row in bytes) is set in `seg_begin()` for the lean fast decoder only.
   Setting it in `nodes_init()` for every preset (first version) made the strong decoder retire 5.6% more
   instructions (register allocation; found by bisection).

### Not done

- Fast decode -15% and mix encode 43: see lanes/Q.md, "Not done", for every attempt and why the stream-changing
  route cannot pay (removing fast's head final map altogether costs +1% bytes and saves only 21% of the decode).
- Remaining fixed costs: the 620 KB of final maps that fast and strong initialise per segment (about 47 thousand
  cycles), the plain tree of blocks under 131,072 bytes.

### Provenance

No file listed in the programme's provenance rule was opened; no source of bsc, libbsc, libsais, bzip3, bzip2,
divsufsort or zstd was read. The stretch and squash functions and logistic mixing are lane D's (Mahoney's
construction, cited in `pjm.c` and DESIGN.md). Keeping a stretched copy next to a counter is lane Q's engineering
step, written from the arithmetic in `pjm.c`; lane Q cites no source for it and did not check whether any of the
libraries named above does the same.

## Lane R4, 2026-12-18: integration of round 4 (lanes N, P, M, Q merged, in that order)

Branch `claude/p4j-r4` (local). Start `claude/p4j` (7514f1ad). Steps: merge N `63cb9d88` (sort.c, probes-n/),
merge P `8ce8d422` (frame.c, copy.h, crc.h, build.sh, FORMAT.md, README.md, probes-p/), merge M `964d6b60`
(inverse.c, inverse.h, probes-m/), M's `probes-m/frame-m.patch` applied to lane P's frame.c `01ee8d7a` (clean, with
offsets), merge Q `3697da63` (model/), integration `964f0dd1` (the four CHANGES-X.md folded in above; `build.sh cli`
builds `p4j-r4`; README references), then this record, README "Round 4 merged", FORMAT.md's decoder-memory note,
`r4_tables.py` and `probes-r4/` (test runner, memory, thread-identity and thread-count probes, the bench session, logs).
Every change of this lane is marked `CLAUDE 2026-12-18 (lane R4):`. Report with all tables:
`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/R4.md`. No textual conflict; no frame or
stream version change (lane P's two-block choice uses a split every P4J decoder accepts).

Proofs after every merge, each from an archive of its own tree (`probes-r4/runtests.sh`): `build.sh equiv` (6
builds + test-scale twins; part 6 still 15,549,277 / 7,005,801 bytes), `suite`, `ttest`, `heap` + `trial_heap` (30
files, threads 1, 2, 4), `longrun` (5511 checks, 0 failures, native and ASan+UBSan), `damage` (37,878 damaged frames
refused), `panel_builds.sh` (ALL SAME, 180); `model/test.sh` 13 of 13 on the final tree. Panel frames are
byte-identical to `bench/bin/p4j-r3` at 1, 2, 4, 8 threads (180 of 180); decode exact at 1, 3, 8 threads.

Found in integration (not changed): (1) equiv part 5 (not pinned) moved 26,335,271 -> 26,341,626 bytes with lane P:
one generated 722,962-byte input, 222,261 -> 228,616 bytes (+2.9%), most likely lane P's P1 strict prefix test (the
only lane P change acting on a block of that size). (2) Lane P's input-CRC thread (P6) runs beside `threads` block
workers: one extra thread for a few milliseconds; a 5 ms sampler never saw more than `threads` runnable threads.

Before / after, one thread, development cycles per input byte (bench.py, BENCH_REPS=3, one session; A/A: mix 0.0% /
0.1%, codec 18 0.5% / 0.1% on the 30-file totals), encode / decode:

| preset, panel | p4j-r3 | +N | +N+P | +N+P+M | p4j-r4 | codec 18 |
|---|---|---|---|---|---|---|
| mix, 30 files | 117.3 / 111.6 | 109.4 / 111.7 | 107.7 / 111.7 | 107.7 / 107.9 | **108.0 / 101.4** | 123.4 / 124.5 |
| mix, 18 small | 140.7 / 128.3 | 130.3 / 128.1 | 128.8 / 128.5 | 128.8 / 123.6 | **128.9 / 115.5** | 136.9 / 147.3 |
| mix, 12 larger | 113.9 / 109.1 | 106.4 / 109.3 | 104.7 / 109.3 | 104.7 / 105.6 | **104.9 / 99.4** | 121.4 / 121.2 |
| lite, 30 files | 101.5 / 94.5 | 93.6 / 94.5 | 92.0 / 94.4 | 92.1 / 90.7 | **92.1 / 80.2** | |
| fast, 30 files | 131.2 / 144.3 | 123.1 / 144.7 | 121.7 / 144.7 | 121.7 / 140.6 | **121.7 / 132.2** | |

Bytes unchanged on the panel (mix 77,191,058; codec 18 77,450,761). Peak memory, largest panel file: 234 / 167 MiB
(r3 240 / 206; codec 18 303 / 220). Single 64 MiB block (webster + akiyo), mix: encode / decode 384 / 270 MiB at one
thread and 398 / 273 at four (codec 18 423 / 303 and 441 / 313; round 3 396 / 333 and 408 / 335). Four-file 64 MiB
input: 265 / 210 at one thread (codec 18 376 / 276), but the encoder at four threads 422 against codec 18's 394 (open,
lane P). Four threads (wall, three runs, median, all 30 files, not timing): mix 66.4 / 95.9 MB/s, codec 18 63.4 / 70.9,
round 3's mix 58.9 / 75.5.

## Lane R4F, 2026-12-18: repairs after the independent verification of round 4

CLAUDE 2026-12-18 (lane R4F). Branch `claude/p4j-r4f` (local), from `claude/p4j-r4` (6163cf71). Input:
`lanes/R4-verify.md`. Report: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/R4F.md`.
Scripts and logs: `probes-r4f/`. Encoder only; no format change; decoder unchanged.

| id | where | what | bytes |
|---|---|---|---|
| F1 | `copy.h` `ReduceAt`, `reduce_step()`; `frame.c` `prefilter_args()` | lane P's P1 removed: no `strict` field; the prefix test is lane B's B3 alone (31/32 at n/8), as in round 3. P1's 7/8 tests at n/8 and n/4 dropped copies that round 3 took when a block's first quarter repeats little and its later quarters repeat it (R4-verify section 3: frames 3.3-6.2% larger, 2.3-2.9x encode and 2.0-2.5x decode cycles). No sound earlier give-up exists: the rest of a block can always be one copy of 2-5 output bytes, so C7's `used > cap` is the earliest stop that never changes a round-3 decision | panel: same as p4j-r4; elsewhere: the copy decision and the frame are round 3's again. CLAUDE 2026-12-18 (lane R4G): corrected: the copy decision is round 3's on every input, but in p4j-r4f the frame is round 3's only up to 32 MiB; lane P's P7 still split some 32-64 MiB inputs (lanes/R4F-verify.md section 3.3). With P7 disabled (lane R4G) the frame is round 3's on every input tested (section "Lane R4G") |
| F2 | `frame.c` `pack_j()` | lane P's input-CRC thread (P6) starts only when `min(threads, count) * j_inner(threads, count) < threads` (a thread the blocks leave free); otherwise the CRC is computed after the blocks, as before lane P. A frame never runs more than the thread count asked for | same CRC, same frames |
| F3 | `crc.h`, `copy.h`, `sort.c`, this file | attributions, comments only: `p4j_crc32c_cat()` follows zlib's `crc32_combine()` (added to the zlib-derived list of crc.h; was "Kolmo's own"); `tag64()`'s constants are MurmurHash3's fmix64 multiplier (Austin Appleby, public domain) and floor(2^64 / golden ratio); lane N's four histograms are the folklore technique also known from zstd; Fischer-Kurpicz citation completed (Prague Stringology Conference 2017) | none |

**P1 history.** Lane P added P1 to stop the prefilter early on users_noindex_16k.db and AppleGothic.ttf (about 90% of
the prefilter wasted there) and found no panel decision changed; lane R4 saw one equiv part 5 frame grow 2.9% (part
5 total 26,335,271 -> 26,341,626 bytes); the round-4 verifier built the failing shape (verify-r4/p1gen.py). Lane R4F
removed P1. With F1 equiv part 5 is **26,335,271 bytes again** (round 3's figure); the pinned part 6 totals stay
15,549,277 / 7,005,801.

**Proofs** (final binary `bench/bin/p4j-r4f`): the verifier's P1 inputs (1/4/16 MiB x EVERY 6/8/10/16 x policies
8/9/10): 36 of 36 frames identical to p4j-r3 (p4j-r4 differed on 18). Differential test (`probes-r4f/diffgen.py`,
`difftest.py`; 330 generated inputs from 64 KiB to 32 MiB with varied repeat onset, density, distance, damaged copies,
text/binary/noise mixtures and natural slices; policies 7-11): 1,650 of 1,650 frames identical to p4j-r3 and
decoded exactly; p4j-r4 differed on 155 (31 inputs; 147 larger, median +9.2%, up to 5.5x where the block was then
stored; 8 smaller). Panel (30 files x policies 7-12 x threads 1, 4): 360 of 360 frames identical to p4j-r4. CRC
thread (webster and a two-block 34 MiB input, policies 7 and 9, threads 1, 2, 3, 4, 5, 8): 24 of 24 identical,
decoded exactly.

**Before / after** (one thread, bench.py BENCH_REPS=3, p4j-r4 and p4j-r4f back to back, codec 18 in the same
session; development rows `bench/rows-p4j-r4f.tsv`, not timing). Encode cycles per byte, all 30 / 18 small / 12
larger: lite 92.06 -> 92.65 (+0.64%) / 109.16 -> 109.85 / 89.57 -> 90.14; mix 107.84 -> 108.17 (+0.30%) / 128.92 ->
129.41 / 104.77 -> 105.08; fast 121.82 -> 122.33 (+0.42%) / 146.40 -> 146.98 / 118.24 -> 118.74; codec 18 123.67 /
136.89 / 121.75 (A/A +0.02%). The cost is on users_noindex_16k.db (+4.3-5.4%) and AppleGothic.ttf (+3.3-4.2%), which
run the prefilter to the cap again; decode and bytes unchanged. F2 at four threads, encode wall of the 12 larger
files (`probes-r4f/t4crc.py`, three runs, two passes, lite/mix/fast): +0.13% to +0.51% (A/A up to 0.30%), below the
1% limit set for it.

**Corrections to lane R4's report** (also in README and in the errata of lanes/R4.md): "mix beats codec 18 on all
three on 10 of 30 files" - five of the ten rest on margins under 3%, inside the per-file noise; "every decoder peak
below codec 18's" - not on the panel: AppleGothic.ttf (+0.2 to +2.3 MiB by preset over 78.1) and the 478-byte PDF
(+0.75 to +1.7 MiB over 1.1), and with strong canterbury (+0.6) and ooffice (+0.1).

**Tests** on the final tree (`probes-r4f/runtests.sh`, logs `probes-r4f/logs/tests/`): `build.sh equiv` (6 builds + test-scale twins) pass, part 5 26,335,271 bytes, part 6 15,549,277 / 7,005,801; `suite` (frame rows identical to Codex's evidence, native and scalar) pass; `ttest` pass; `heap` + `trial_heap` (30 files, threads 1, 2, 4) within bounds; `longrun` native and ASan+UBSan 5511 checks, 0 failures; `damage` (policies 7-12, ASan+UBSan, two scales) 37,878 damaged frames refused; `cli` rebuilds `bench/bin/p4j-r4f` bit for bit; `panel_builds.sh` (native, scalar, x86-64, x86-64 scalar; threads 1 and 4) ALL SAME, 180; `model/test.sh` 13 of 13 PASS.

## Lane R4G, 2026-12-18: lane P's P7 disabled (32-64 MiB inputs coded as in round 3), documents

CLAUDE 2026-12-18 (lane R4G). Branch `claude/p4j-r4g` (local), from `claude/p4j-r4f` (0f933497). Input:
`lanes/R4F-verify.md`. Report: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/R4G.md`.
Scripts and logs: `probes-r4g/` (and `probes-r4f/diffgen.py`, `difftest.py`, extended). Encoder only; no format
change; decoder unchanged. Binary `bench/bin/p4j-r4g`.

| id | where | what | bytes |
|---|---|---|---|
| G1 | `frame.c` `j_enc_split()` | lane P's P7 disabled and its code removed (summarised in the comment; round 3's line restored): a 32-64 MiB input is two blocks only by lane L's rule (order-0 noise), as in round 3. P7 split by the byte histograms of the halves, which does not measure shared content: a fastq followed by the same reads as FASTA lost 12.0-14.5% in bytes and up to 8.1% in decode cycles, lines followed by the same lines with a hash 8.7-9.7% (R4F-verify section 3.3) | 32-64 MiB inputs: round 3's frames again; panel unchanged |
| G2 | `copy.h`, `frame.c` | lane P's comments on the removed `strict` field (above `ReduceAt`, in `encode_column_j()`) rewritten as history | none |
| G3 | this file, README, FORMAT, lanes/N.md, lanes/R4F.md | R4F's "the frame is round 3's again" / "on every input" limited to what held (the copy decision everywhere; the frame up to 32 MiB) and restated for R4G; the Fischer-Kurpicz citation written out in full (it was a "[lane R4F: ...]" bracket); errata appended to lanes/R4F.md | none |

**Idea for a later lane (not done; needs its own proof):** split a 32-64 MiB input only when its halves differ in
byte mix AND share few long repeats. The copy prefilter's tags could measure the second: `tag64()` (copy.h) of the
64-byte windows of the second half's sampled chunks, looked up in a table of the first half's tags; many hits mean
shared content, keep one block. Proof needed: the inputs of R4F-verify section 3.3 and the 48 differential inputs of
32-64 MiB below must not lose against round 3, and the four-file input should still split.

**Proofs** (final binary `bench/bin/p4j-r4g`):
(a) the R4F verifier's P7 and P3 inputs (fastq+FASTA 34 and 40 MiB, lines+hash 33 and 48 MiB, CSV+JSON 34 and 48
MiB, 16-bit signal 24 MiB x 3, x-ray/webster 20 MiB) and the two 64 MiB inputs (four-file, webster+akiyo), policies
7-11 (`probes-r4g/p7check.sh`): 60 of 60 frames byte-identical to p4j-r3's, written at 1 and at 4 threads, all
decoded exactly at 1 and 4 threads (p4j-r4f's frame differed on 35 of the 60).
(b) the differential test extended with inputs 330-377 (48 inputs from 32 MiB + 1 to 64 MiB: 16 with related halves,
16 unrelated, 16 mixed; `probes-r4f/diffgen.py` `size_big()`), policies 8-10: 144 of 144 frames identical to
p4j-r3's, decoded exactly. p4j-r4 differed on 63 cases: 60 (20 inputs) where P7 split the input, 49 of them larger
(median +14.0%, up to +32.1%), 11 smaller (at most -0.6%); 3 (one input) from P1, which R4F removed.
(c) panel, 30 files x policies 7-12 x 1 and 4 threads (`panel_cmp.sh`): 360 of 360 frames identical to p4j-r4f's,
both decoders exact.
(d) `build.sh equiv` (6 builds + test-scale twins): pass, part 5 26,335,271 bytes, part 6 15,549,277 / 7,005,801;
`build.sh damage` (ASan+UBSan, policies 7-12, two scales): 37,878 damaged frames refused, no sanitizer report;
`model/test.sh` 13 of 13 PASS.

**What it costs** (four-file 64 MiB input, p4j-r4f -> p4j-r4g; `probes-r4/mem4.sh`, rows `bench/rows-mem-r4g.tsv`):
bytes +1.8% (mix 16,143,281 -> 16,437,750; runs +1.88%, lite +1.77%, fast +1.76%, strong +1.78%); encoder peak at
one thread 263-265 -> 382-383 MiB (codec 18 376: now 6-7 MiB above), at four threads 419-432 -> 388-403 MiB (codec 18
397: runs 9 MiB below, lite, mix and fast 5-6 MiB above); decoder peak 210 -> 275 MiB at one thread (codec 18 275)
and 211-216 -> 276-281 MiB at four (codec 18 286). The CSV+JSON inputs lose the 1.4-1.7% P7 had gained there. Panel,
one thread, bench.py BENCH_REPS=3, mix, p4j-r4f and p4j-r4g back to back (rows `bench/rows-p4j-r4g.tsv`): same
bytes; encode +0.06%, decode +0.35% on the 30 files (A/A +0.05% / +0.18%): noise.

## Lane S, 2026-12-19 (round 5): fast decode at one thread (same bytes)

CLAUDE 2026-12-19 (lane S). Goal: the fast preset (policy 10) decodes faster than codec 18 at one thread, frames
byte-identical to p4j-r4g (df85f237); lite, mix and strong not slower. Report: `native-perf-20261217/lanes/S.md`.
No frame, stream or encoder change: every step changes only how the decoder computes the same bytes.

**S1, inverse.c: the multi-start walk on one thread (`mask_walk()`).** On one thread the inverse walked the frame's
R = 8 or 16 chains in lockstep (at most 8 or 16 cache misses in flight); 32 or more independent walks are up to 30%
faster on large columns. The frame stores no more rows, so the extra walks start at rows of unknown position: list
ranking as in lane M's `rule_walk()` (which runs only on two or more threads), with rulers that need no table (the
rows congruent to the primary row modulo 2^s; stop test `((r ^ primary) & (2^s - 1)) == 0`), 32 lanes, chunks of
16 KiB + 128 bytes (lane M's 16 KiB chunks put every lane's writes in the same L1 sets), every sampled row checked by
a short check walk, and the chains as the fallback for anything that does not check out (same bytes, same verdict;
argument in the code). Used for one thread, columns of at least 2 MiB with 2..64 sampled rows. `b4_inverse_heap(n,
1)` now returns the walk's pool and tables (was 0), so `j_decode_bound()` counts them. Proofs and numbers: lanes/S.md
(step 1).

**S2, inverse.c: a leaner step in `mask_walk()`'s full-width rounds.** The walk is bound by how many lane steps fit in
the core's window, so instructions per step count. `mw_visit()` is visit() with the table addresses in locals (in
visit() every byte store through `out` may alias the Jobs record, so j->pk/chk/map were reloaded at every step); lane
i writes at ptr[i] - 1 - t and ptr[] moves once after the rounds (was --ptr[i]: a load and a store per step); the
stop flag is a select; the 32 lanes are unrolled for the 32-bit links and not for compact links (unrolled measured
about 4% slower there). inv_bench, one thread, S1 against S2 (c/B of b4_inverse): 4 MB 8.2 -> 7.8, 12 MB (R = 8)
19.4 -> 16.1, 21 MB 21.2 -> 20.5, 33 MB 23.0 -> 22.2, webster 41 MB (compact) 23.1 -> 21.4. Same bytes.

**S3, model/pjm.c: fast loads the grandchildren ids one level ahead (`PJM_LEAN_GRAND`, was lite and mix).** Lane Q's
lean walk did this for lite and mix only; for fast it shortens the wait from a decision to the next level's child
ids too. bench.py (BENCH_REPS=3, 30 files, one thread, S2 against S2 + this, back to back): fast decode 125.4 ->
124.0 c/B (-1.1%); lite and mix unchanged (they already did it), strong does not use the lean walk. Same bytes.

Lane S result (bench.py BENCH_REPS=3, 30 files, one thread, p4j-r4g against p4j-s back to back, rows
`bench/rows-p4j-s.tsv`): decode cycles per byte fast 131.2 -> 123.9 (codec 18: 124.5), runs 73.0 -> 67.1, lite 79.9 ->
73.9, mix 101.0 -> 95.1, strong 183.2 -> 177.4, auto 131.7 -> 124.6; the same bytes, encode unchanged, decode memory
+1 MiB [CLAUDE 2026-12-23 (lane SF), correction: measured in these rows, the one-thread decode peak footprint
per file moved by -0.02 to +0.83 MiB (median +0.31, largest on webster), in every preset; the bound
b4_inverse_heap(n, 1) was 1.69 to 2.97 MiB; see lane SF].
Fast's lead over codec 18 (0.5%) is under the 0.6% noise limit. build.sh damage (ASan+UBSan): 37,878
damaged frames refused, as in round 4.

## Lane SF, 2026-12-23 (round 5): lane S's review findings fixed (same bytes)

CLAUDE 2026-12-23 (lane SF). Input: the three reviews of lane S (`lanes/S-verify-review.md`, `S-verify-equiv.md`,
`S-verify-cycles.md`). Start p4j-s (b95df2f3); result branch `claude/p4j-sf` (local). Report:
`native-perf-20261217/lanes/SF.md`. Decoder, tests and documents only: frames byte-identical to p4j-s.

**SF1, frame.c `j_decode_bound()`: a true bound for frames of 2+ blocks on 2-3 threads (major).** A block's inverse
runs with the block's share `j_inner(threads, count)` while another block is still in phase 1, and with all threads
when none is; with two or more blocks and 2 or 3 threads the share is one thread, where `b4_inverse()` takes lane S's
multi-start walk, whose pool the bound did not count (it took `b4_inverse_heap(len, threads)` only). Now the larger of
the two counts' figures. The new two-block check in `trial_heap.c` (build.sh heap: a 70 MiB word text, two blocks,
policies 7-12, threads 1-4; and a test-scale twin with four blocks) fails on p4j-s (peak 371,372 bytes over the bound
at 2 threads, 108,844 at 3) and passes here (smallest slack 576 bytes); the review's heapb on its mix70m input,
policies 7-12, threads 1-4, and on 1 MB inputs at test scale: 72 of 72 within the bound.

**SF2, inverse.c `mask_walk()`: valid frames no longer fall back to the chains (major).** The check walks (one per
sampled row, to verify the rows' positions) wrote their discarded bytes into pool chunks, and the pool held one
chunk per sampled row for them; on valid inputs with long check walks (long equal runs under sampled rows, periodic
text) the pool ran out near the end and the chains walked the whole block again (+8.7 to +10.1% decode
cycles against p4j-r4g in the review, +44% instructions on a period-128 string, +26% cycles on one of lane SF's
inputs). Now the check walks write into one shared sink chunk and take no chunk;
`mw_run()` stops when every ruler piece is walked, and a check walk still running then is finished after the
ranking (`mw_finish()`), with a guard of k * step steps for the walk from rows[k]. The pool is MW_LANES + 2 chunks
whatever the row count, and the comment shows that the ruler pieces of a valid frame never need more than MW_LANES
of it, so a valid frame never falls back (malloc failure aside). The acceptance argument now also states why the
path's rows are distinct and why the check walk follows the path (lanes/S-verify-review.md finding 5).
Measured (verify-sf/fallback_inputs.sh: 51 inputs built to make lane S fall back, policies 7 and 10, one thread,
minimum of 7 decodes, against p4j-r4g): no inverse falls back; the placed-run, all-rows and ruler-cluster inputs
decode 2.0 to 24% faster than p4j-r4g (lane S: up to +26%), the (7 i mod 256) period strings of 17-67 MB 6 to 45%
faster (lane S +17 to +51%). [Correction, lane U, 2026-12-24 (lanes/SF-verify.md finding 1, SF.md errata): "17-67
MB 6 to 45% faster" holds at 17-18, 22, 26 and 33 MiB but not at 24 MiB (period 128: +13.1 to +15.3% SLOWER than
p4j-r4g at one thread; period 64: +8.6 / +8.7%) nor at 28 MiB with period 128 (+3.9 to +9.8% slower in three of four
runs, -4.1% in one); none of them is a fallback, the 32-lane walk itself is slower on these columns.] Not done: that
column kind at 8.9 MB (+9.1 to +22.4%) and period 128 at 3 MB (+2.7 to +2.9%). Those are not fallbacks but the 32-lane walk on a column that rotates through P regions of the links; fewer
lanes help there and hurt on larger columns (lanes/SF.md section 2).

**SF3, inverse.c: less decode memory at one thread.** `MFrag` holds a 32-bit offset instead of a pointer (24 -> 16
bytes); once the output buffer's chunks are all taken, a ruler lane whose chunk is full takes the room a retired lane
left, or half of another lane's free room (`mw_steal()`), before a pool chunk (each lane still holds one room, so the
pool bound is unchanged). `b4_inverse_heap(n, 1)` is now 0.71 MiB at 2 MiB, 0.85 just below 16 MiB, 0.87 at 32 MiB,
1.15 at 64 MiB, 1.71 at 128 MiB (lane S: 1.69 to 2.97 MiB). Sizing it for the frame's row count instead of 64 rows
would save 576 bytes, so it stays at 64 rows. tar__canterbury, fast, one thread: decode peak footprint 17.31 -> 16.95
MiB (codec 18 17.00; max RSS 18.03 -> 17.67-17.69 against 17.72): lane S's one new crossing of codec 18 is gone.

**SF4, documents and tests.** inverse.h's contract for `b4_inverse_heap()` and frame.c's comment on
`j_decode_bound()` describe the code again; lane S's "+1 MiB" decode memory (here, in lane S's section, and in
lanes/S.md) is corrected with the measured figures; lane S's helpers carry tags. build.sh damage adds a generated
2.6 MB input (`damage_inputs.py`, column above the walk's 2 MiB, so the normal build's one-thread decodes take the
walk) and the damaged-sampled-rows test of lane S's equivalence check (`damage_rows.c`, now permanent).

Tests (all on this tree): build.sh equiv with the pinned totals (part 6 15,549,277 / 7,005,801; part 5 26,335,271),
suite, ttest, heap (every frame within its bound; two_blocks 24 of 24 at both scales); build.sh damage under
ASan+UBSan: the round-4 files 37,878 damaged frames refused as before, the new 2.6 MB input 22,401 refused,
damage_rows 7,608 damaged-row decodes all refused, no sanitizer report; model/test.sh 13 of 13; panel_cmp against
p4j-s, policies 7-12, threads 1 and 4: ALL SAME, 360 cases; the checkers' inputs and lane SF's (121 inputs, 411
input-policy cases): frames identical to p4j-s, decoded exactly at 1, 2, 3 and 4 threads; the review's inv_diff
(test scale, normal scale, ends) and fz (test scale, normal scale, PJM round trips) against p4j-r4g under ASan+UBSan:
498 of 498 PASS, 40 of 40 and 640 of 640 SAME, no report, and no valid column at or above 2 MiB fell back.

Result (bench.py BENCH_REPS=3, 30 files, one thread, p4j-s against p4j-sf back to back, A/A arm p4j-s fast again;
rows `bench/rows-p4j-sf.tsv`): decode cycles per byte runs 67.64 -> 67.23, lite 74.28 -> 74.30, mix 94.76 -> 95.19,
fast 124.00 -> 123.79 (codec 18 124.44), strong 177.54 -> 177.07, auto 124.64 -> 124.77: all within the 0.6% noise
limit (A/A -0.08%); same bytes; decode peak footprint per file -0.45 to +0.02 MiB (median -0.13).

## Lane V, 2026-12-24 (round 5): sort speed and threaded integer levels (same bytes)

CLAUDE 2026-12-24 (lane V). Start p4j-sf (c7f28c23); result branch `claude/p4j-v` (local). Report:
`native-perf-20261217/lanes/V.md`. sort.c and the new `probes-v/` only: frames byte-identical to p4j-sf (panel
900 cases at 1, 2, 4, 8, 16 threads; R4F's and R4G-verify's differential inputs). Status partial: one small step kept,
three routes dropped; the lane's speed targets are not met.

**V1, sort.c: the integer levels classify without a histogram and take their symbol counts from the parent's naming.**
Codex's loop for a reduced string carried the type from symbol to symbol and incremented `count[R[i]]` (a table of up
to tens of MiB, one random read-modify-write per symbol); lane C's C8 recount built the histogram again after the
recursion. Now `classify_ids()` computes the types word-parallel (lane N's N3 carry chain with 32-bit compares) and
`counts_from_heads()` reads the counts from the parent's naming: the reduced string's symbol c occurs exactly at the
parent's sorted boundaries h_c .. h_{c+1}-1 (h_c the c-th "new class"), so count[c] = h_{c+1} - h_c. The naming
loop and `pname()` keep those bits in the parent's type bitmap (dead once the boundaries are known), passed down as
`Level.heads`; the recount reads them too. Integer levels' classification + recount: -0.1 to -0.3 ns/B on each of the
six 32 MiB prefixes (1-2% of the sort, below the machine's run-to-run spread). `pname()` no longer needs `Par.diff`:
the threaded sort allocates n/16 bytes less and `b4_sort_par_heap()` drops that term (frame.c's `encode_task()` adds
the figure at 2+ inner threads; frame.c is unchanged).

**Dropped (code kept as records in probes-v/, numbers in lanes/V.md):**
- V2, signature naming at the byte level (SAIS-OPT, Timoshevskaya and Feng 2014): LMS substrings of 3-8 bytes
  stored exactly in their name slots by a text-order pass, the sorted-order naming then compares integers. Faster on
  webster and devstral, slower on akiyo, fastq, owid_co2.db and AppleGothic (the extra pass writes 2n bytes); the
  six-file sum is slower. `probes-v/dropped_v2.patch`.
- V4, the integer levels' induction sweeps on the team (parallel reads, ordered writes on one thread): +16 to +39%
  slower at 4 threads. V5, the same split sweep on one thread: the integer sweeps doubled.
  `probes-v/dropped_v4v5.c` (not compiled).

**probes-v/** (new, tests only): `vab.c` (suffix array, column and rows against the base sorter, extracted with `git
show $V_BASE:.../sort.c` and renamed, on files, slices and 12 generated hard kinds; `time` and `one` modes),
`stage_v.c` (lane H's stage table with a thread count), `build.sh` (vab, vab_tiny, vab_tsan, vab_asan, stage_v,
stage_v0), `cyc_ab.sh` (cycle A/B per process), `diff_sf.py` (R4F's and R4G-verify's inputs against p4j-sf, policies
7-12, threads 1 and 4), `bench_alt.sh` (bench.py with the arms alternated file by file), `t4_v.py` (four-thread
encode wall table), `logs/`.

Found on the way (not this lane's code): `ttest big` (Codex's transform_test.c, `large(2^24-1, 2, 2 threads)`) aborts
at `assert(a[rows[0]]==a[0])` after `b4_inverse()`, with this sort.c and identically with p4j-sf's sort.c; the
decoder (inverse.c, lanes S/SF) is the place to look. [CLAUDE 2026-12-24 (lane R5): not a decoder defect: the assertion is a white-box check of P4B1's work-array layout, failing since lane M after the exact-output check; see "Lane R5" and transform_big.c.] Proofs and numbers: lanes/V.md; logs in probes-v/logs/.

## Lane W, 2026-12-24 (round 5): copy loop, expand and the lite encoder (same bytes)

CLAUDE 2026-12-24 (lane W). Start p4j-sf (c7f28c23); result branch `claude/p4j-w` (local). Report:
`native-perf-20261217/lanes/W.md`. Every frame is byte-identical to p4j-sf's.

**W0, prof.h and copy.h: a PS_EXPAND profiler stage.** `expand()` is a wrapper that charges the decoder's copy stage to
PS_EXPAND (no code without -DP4J_PROF); `expand_body()` is the decoder. New probe `probes-w/pfcount.c`: the prefilter's
counters (positions, candidates, tag hits, 8-byte checks passed, copies, literals, escapes) and the decoder's copies by
distance class, each checked against copy.h.

**W1, copy.h `expand_body()`: 16-byte copies and a literal loop.** A copy was one byte at a time (`x[i++] = x[back++]`);
`copy_back()` now writes it in 16-byte chunks: at a distance d >= 16 straight, below 16 after s = D - d single bytes,
where D is the smallest multiple of d that is at least 16 (the copy is periodic, so x[j] = x[j-D]; the chunks never
overlap their source; the last chunk ends exactly at the copy's end). The scalar build keeps the byte loop. A run of
plain literals goes through its own loop (slot store, output byte, rolling hash); the slot's old value is loaded only
for an ESCAPE token, and the per-token tests become one count min(m - at, n - i), checked against the same bounds in
Codex's order afterwards. Same verdicts in the same order on every input (equiv_test part 3; probes-w/expcheck.c,
6,552 inputs with copies at every distance 1-100 and 30,642 damaged streams, native, scalar and ASan+UBSan).

**W2, copy.h `reduce_step()`: lane P's fast literal loop with one bound.** Between two ESCAPE bytes `used = i + delta`
with delta fixed, so the loop writes `z[i + delta]` and tests one bound end = min(stop, i + (lim - used) + 1) instead of
`i < stop && used <= lim` and two stores per literal; delta and the bound are recomputed only after an ESCAPE byte.
Same slots, tags, candidates, copies and output bytes, same exits (`used` is set again on every exit). Bytes at and
above z[used] are no longer zeroed; every caller reads z[0..used) only.

**W3a, model/pjm.c `choose_depths()`: the counting pass without a branch per run.** Every byte adds (x[i] != x[i-1]) to
its value's count, in four tables used in turn (so that a run does not chain read-modify-writes of one cell); w[] and
runs are lane D's, so the tree and the bytes are the same in every preset.

Proofs (all against bench/bin/p4j-sf): panel_cmp policies 7-12, threads 1 and 4, ALL SAME 360 cases; lane R4F/R4G's
differential inputs 0-377 (probes-r4f/diffgen.py), policies 7-11: 1,890 of 1,890 identical (probes-w/wdiff.py);
R4G-verify's 28 inputs of 32-64 MiB, policies 8-10: 84 of 84; build.sh equiv pinned totals in all six builds (part 6
15,549,277 / 7,005,801, part 5 26,335,271), suite, ttest, heap and trial_heap (threads 1, 2, 4); damage under
ASan+UBSan 37,878 refused, no report; model/test.sh 13 of 13; panel_builds (scalar, x86-64, x86-64 scalar) ALL SAME.

Result (bench.py BENCH_REPS=3, one thread, 30 files, two sessions at load 3.5-6.5 in opposite orders, rows
`bench/rows-p4j-w-2.tsv` and `-3.tsv`; A/A spread 1-3%): lite encode 99.09 -> 94.73 c/B (-4.4%, -1,174 Mc), above the
A/A spread in both sessions [CLAUDE 2026-12-24 (lane R5): re-measured on a quiet machine (load 1.4-1.6, A/A +0.03%): lane W's own binary -2.24% (-558 Mc), the merged build -2.36%; see "Lane R5"]; every other preset's encode and every decode within the noise (decode instructions -0.3
to -1.9%, encode -0.3 to -0.6%). pjcyc lite encode (model alone, 33 strings) 43.21 -> 41.90 c/B. Memory unchanged
(ru_maxrss within 16 KiB, peak footprint within 0.08 MiB). Not reached: users_noindex_16k.db at x1.00-1.01 of p4j-r4
(x1.035 lite: its prefilter runs to the 7/8 cap and gives up, the rule lane R4F restored), xml-1m and loghub-1m lite
encode -5% (-0.1% and -0.6%: their cost is the block and B2 trial sorts).

## Lane U, 2026-12-24 (round 5): decoder input release; the pair inverse tried and dropped (same frames)

CLAUDE 2026-12-24 (lane U). Start p4j-sf (c7f28c23); result branch `claude/p4j-u` (local). Report:
`native-perf-20261217/lanes/U.md`. Decoder, shell, tests and documents only: frames byte-identical to p4j-sf.

**U1, frame.c `b4_unpack_ex()` and kwrap_p4j.h: the compressed input is released before the inverse.** New entry
point `b4_unpack_ex(src, z, out, n, threads, budget, release, ctx)` (frame.h): `b4_unpack_limited()` with a callback
that is called once, after every block's phase 1 (the column decode) and before phase 2's scratch (the inverse's
links) is allocated; from then on the decoder never reads the frame (a COPIED_COLUMN block's length is kept in the
new Block field `colm`; the version, stored CRC and header CRC are read before the call). With a callback the P4J
decode runs as two passes (phase 1 of every block in parallel as before, then the inverses one block at a time on
all threads) instead of `decode_chain()`'s overlap; without one, `b4_unpack_limited()` and `b4_unpack()` are exactly
as before. The heap bound `b4_decode_heap()` (`j_decode_bound()`) is unchanged and holds for both (the two passes
never hold phase 1's heaps and the scratch together). The command line (cli.c) now includes `kwrap_p4j.h`, a copy of
`bench/wrappers/kwrap.h` whose decoder reads the file into an anonymous mapping and unmaps the whole pages up to the
end of a segment's payload when the codec releases it (a cursor: a released range is never unmapped twice, since the
system may reuse it for a later allocation); container bytes identical, compression unchanged. Codec 18's control
binary (bench/wrappers/c18.c) still uses kwrap.h and holds its compressed input to the end. Decoder peak footprint
(one thread, fast, max of 3): webster 167.69 -> 161.50 MiB, akiyo 155.31 -> 147.14, devstral gguf 142.41 -> 119.78; a
170 MB two-segment input 385 -> 364 MiB (1T) and 391 -> 369 (4T), decoded exactly. webster stays above 160 MiB:
output 39.5 + compact links 119.2 (3.016 n) + walk pool 1.15 + the shell's own 1.7 MiB.

**U1b, small files (second commit).** The first version raised small-file decoder peaks by one to three 16 KiB pages
(bench rows: +0.016 to +0.047 MiB on the files below 16 KB compressed), from three causes, all removed: `colm` at the
end of Block made it 168 bytes instead of 160 (b4_unpack()'s 128-entry array on the stack, one more page), now in the
4-byte hole before `chain`; decode_col() and decode_inv() were no longer inlined into decode_chain() once the two-pass
path also called them, now always_inline, with the two-pass path out of line (`j_two_pass()`) so that b4_unpack_ex()'s
frame is p4j-sf's b4_unpack_limited()'s (20,768 bytes); and kwrap_p4j.h's mapping took fresh pages where malloc reuses
its small regions, so a compressed file below 1 MiB is read with kwrap.h's malloc again (no release). A 1000-byte, a
16 KB and a 114-byte input now decode in exactly p4j-sf's peak footprint (max of 3).

**U1c, the shell passes a release only when it frees something (third commit).** At four threads the two-pass
schedule still cost 1 to 4 pages (0.02 to 0.06 MiB peak footprint, max of 3) on files whose compressed payload is
below 1 MiB, where kwrap_p4j.h has nothing to release. kwrap_p4j.h now passes `release = NULL` unless the file is
mapped and the segment's payload is 1 MiB or more, so those files decode exactly as with p4j-sf (`b4_unpack_ex()`
with NULL is `b4_unpack_limited()`). frame.c unchanged.

**U2, the pair walk (step 2 of the brief): NO-GO, not in the codec.** The super-alphabet inverse of Karkkainen, Kempa
and Puglisi (DCC 2012; 6-byte entries, two output bytes per step) built on lane S's multi-start walk costs, as a whole
`b4_inverse()` at one thread on webster prefixes, 1.06 to 1.32 times p4j-sf's inverse at 12-33 MB (the bar was 0.80):
its three build passes (histogram, links, pair entries; 2.8 ns per byte) eat what the shorter walk saves. The
prototype is kept as `probes-u/inverse_pair.c` (built only by probes-u/build.sh); inverse.c and inverse.h are
unchanged. lanes/U.md section "Step 2" has the table.

**U3, CHANGES.md:** lane SF's "17-67 MB 6 to 45% faster" corrected in place (SF-verify finding 1).

Tests (at the final tree; lanes/U.md lists each): panel_cmp against p4j-sf, policies 7-12, threads 1 and 4: ALL
SAME, 360 cases; the 30 files x policies 7-12 decoded at 1, 2, 3, 4, 8 and 16 threads: 1080 exact; R4F's differential
set 1980 of 1980 and R4G-verify's 32-64 MiB inputs 168 of 168 same frames and exact; build.sh damage under
ASan+UBSan (damage_test sends every other damaged frame through b4_unpack_ex() with a release that frees the frame):
37,878 + 22,401 refused, damage_rows 0 of 7,608 accepted, no report; probes-u/heap_u.c (b4_unpack and
b4_unpack_ex against b4_decode_heap(), threads 1-4): 480 / 384 / 384 (ASan) within the bound; build.sh equiv with the
pinned totals, suite, ttest, heap, trial_heap; model/test.sh 13 of 13.

Result (bench.py BENCH_REPS=3, 30 files, one thread, p4j-sf and p4j-u back to back, A/A arm, rows
`bench/rows-p4j-u.tsv`): decode cycles per byte runs 67.19 -> 67.13, lite 74.35 -> 74.05, mix 95.09 -> 95.18, fast
124.11 -> 124.27 (A/A +0.21%; codec 18 124.88, and without corpus-grp3.bzip2.zip 128.48 against codec 18's 122.04),
strong 177.35 -> 177.51, auto 124.54 -> 124.85: all within noise, same bytes. Decoder peak footprint, maximum over
the 30 files (webster each time), max of 3: one thread 167.2-168.6 -> 160.5-162.4 MiB (codec 18 220.1, its shell
holding the input), four threads 167.7-174.9 -> 160.9-168.7 (codec 18 230.6); small files no higher at one thread.
[CLAUDE 2026-12-24 (lane RF): these decoder peaks against codec 18's are not like for like: phase4j's shell
(kwrap_p4j.h) releases the compressed input after phase 1, codec 18's shell (kwrap.h) holds it to the end. Whether to
compare so is owner decision 3, still open.]
The round-5 targets fast <= 122.5, lite <= 72.0, mix <= 93.2 and peak <= 160 MiB are not met (they rested on the pair
walk).

## Lane T, 2026-12-24 (round 5): lite blocks and the encoder memory ledger

CLAUDE 2026-12-24 (lane T). Brief: ROUND5.md section 3, lane T. Start p4j-sf (c7f28c23); result branch `claude/p4j-t`
(local). Report: `native-perf-20261217/lanes/T.md` (the ledger table first). Probes: `probes-t/`.

**T0, the ledger (no codec change; probes-t/ledger.h, ledger.c, ledger.sh).** A measurement build that records every
allocation with its call site and, whenever the task's lifetime peak footprint rises, which allocations were live and
how much of each was resident. Main findings (lite, one thread; MiB): webster split in two 146.3, akiyo split 134.0,
devstral (already two blocks) 197.1 = input 38.8 + output buffer touched 32.6 + sort order 77.6 + the sorter's
level-1 bucket array 19.8 (sort.c sort_level(), `s.count`) + about 23 of memory the allocator kept resident after
block 0 freed it (block 0's bucket array and bitmaps, which block 1 could not reuse: a different size) + 9.3 touched
by the final payload move (pack_j()) + about 5 other. See lanes/T.md.

**T1, frame.c `j_enc_split()`: lite (policy 8) codes every 32-64 MiB input as two equal blocks.** `policy` added
(plan_encode() passes it). Every other policy, and lite outside 32-64 MiB, is unchanged. No format change (k = 2 is
valid there since lane C). Panel: 356 of 360 frames identical to p4j-sf (policies 7-12, threads 1 and 4); the four
that change are lite webster and akiyo at 1 and 4 threads: 6,678,158 -> 6,913,769 bytes (+3.53%) and 8,698,864 ->
8,943,811 (+2.82%), lite's total 78,043,555 -> 78,524,113 (+0.62%, bsc default 78,935,358). Encoder peak at one
thread (footprint): webster 234.0 -> 147.2 MiB, akiyo 194.3 -> 133.9; decoder peak webster 167.4 -> 127.5, akiyo
154.7 -> 105.0. The new frames decode with the unmodified p4j-sf and p4j-r4g binaries.

**T2, frame.c `pack_j()` (and `j_seq()`): blocks coded one after another are placed back to back.** With one thread
block i's work area now starts right after the payloads of blocks 0..i-1, so the final payload move shifts every
payload by tmax - table bytes and touches no new page of the output buffer (was: block i at base + i*block, moved down
over untouched pages: +9.3 MiB on devstral, +3.3 on webster as two blocks, +9.7 on four16 as two). Frames identical to
T1 (panel, policies 7-12, threads 1 and 4: 360 of 360). Encoder peak at one thread (ledger): devstral 197.1 -> 187.8
MiB in every preset, lite webster 146.3 -> 144.8, lite four16 265.4 -> 256.0.
Tried and dropped: returning the sorter's freed buffers to the system after each sort (malloc_zone_pressure_relief());
on this macOS the allocator keeps freed large blocks resident and counted in the footprint, and the call released
0 bytes (probe in lanes/T.md; with MallocLargeCache=0 in the environment a free returns them, so it is the allocator's
large-block cache). That stale memory (devstral: block 0's 23.5 MiB of sorter buffers at block 1's sort) can only be
removed where it is allocated, in sort.c (lane V's step 6).

**T3, frame.c `j_seq()`, `plan_encode()`, `pack_limited()`, `pack_j()`: lite codes its blocks one after another at
every thread count.** Policy 8 with two or more blocks: each block gets every thread (inner = threads) and the blocks
run in order on the caller (T2's back-to-back placement), instead of at once with a share each. plan_encode()
reserves one worker of inner = threads for these frames (the encoder bound is the largest single job); pack_j() gives
no CRC thread then (every thread is busy). Other policies unchanged (mix and fast 4T encode untouched). Frames do not
depend on the schedule: lite on the panel, four16 and wa at 1, 2, 3, 4, 8 and 16 threads, 192 of 192 identical to
T2 and to each other. Encoder peak, lite, 4 threads (ledger, MiB): webster 252 -> 153.9, akiyo 202 -> 132.8,
devstral 292 -> 195.9, four16 414 -> 273.1 (2 threads 154.0 / 130.4 / 197.1 / 274.0). Cost: lite's 4-thread encode
wall on those inputs is 1.22-1.63x T2's (probes-t/logs/s3-walls-4t.txt; machine loaded, 12-20): the blocks no longer
overlap, and a single block does not use four threads as well as two blocks use two each.
trial_heap.c: two_blocks() also checks the encoder (every policy at 1, 2 and 4 threads: peak <= b4_encode_heap(), one
byte less refused, same frame) and runs at a second size, 48 MiB (lite's new split; test scale 400,000). The
two_blocks ok count in `build.sh heap` is 84 (was 24): 2 sizes x 6 policies x (3 encoder + 4 decoder lines).

**Lane T proofs at 2e83de75 (logs in probes-t/logs/final-*).** Differential against p4j-sf (probes-t/tdiff.py),
policies 7-12, threads 1 and 4, 443 inputs (panel, four16, wa, vgen, r4fv, diffgen 0-377): 5,316 cases, 5,192 frames
identical; the 124 that change are all policy 8 (lite) on 32-64 MiB inputs, all decode with NEW, p4j-sf and p4j-r4g,
and are identical between 1 and 4 threads. Lite on panel/four16/wa identical at 1, 2, 3, 4, 8, 16 threads. Shared
content costs lite much (two blocks cannot see each other): diffgen's 33 changed frames +23.6%, worst +110% (an input
of two equal halves); vgen +5.9%, r4fv +8.8%; four16 -1.7%. equiv in six builds: part 6 15,549,277 / 7,005,801,
part 5 26,335,271 (unchanged); suite both, ttest pass; heap and trial_heap ok (two_blocks 84 lines); damage ASan+UBSan
37,878 refused on the three files (+22,401 on the walk input), damage_rows 0 accepted, no sanitizer report;
model/test.sh 13/13; TSan (probes-t/tsan.sh) 32 MiB+1, 48 MiB, 64 MiB at policies 8-10, 4 and 8 threads: 18 ok,
0 warnings; mem4 (probes-r4/mem4.sh): lite four16 382.2/402.1 -> 254.4/272.0 MiB at 1T/4T, wa 385.0/399.5 ->
230.0/243.0, devstral 195.5/290.5 -> 186.7/194.3; other policies unchanged except the one-thread devstral (T2, -9).

## Lane R5, 2026-12-24: integration of round 5 (lanes V, W, U, T merged, in that order)

CLAUDE 2026-12-24 (lane R5). Branch `claude/p4j-r5` (local, not pushed). Start `claude/p4j-sf` (c7f28c23; ROUND5.md
section 8: the base of round 5). Merges, one commit each: V `61608acb` (claude/p4j-v 68b2dfaa: sort.c, probes-v/),
W `7841a02c` (claude/p4j-w 572ba5ad: copy.h, prof.h, model/pjm.c, README, model/DESIGN.md, probes-w/), U `98cdcf74`
(claude/p4j-u 6040d5c7: frame.c decoder, frame.h, cli.c, kwrap_p4j.h, damage_test.c, build.sh comment, FORMAT.md,
probes-u/), T `95e607c3` (claude/p4j-t 212b6b5b: frame.c encoder, trial_heap.c, FORMAT.md, probes-t/). The only
textual conflicts were the appended "Lane V/W/U/T" sections of this file (kept, in merge order); frame.c merged
without conflict, and the frame.c/FORMAT.md change of the T merge is exactly lane T's own diff (hunk bodies compared).
Every other lane-owned file is byte-identical to its lane's branch (sort.c = V's; copy.h, prof.h, model/ = W's; cli.c,
kwrap_p4j.h, frame.h, damage_test.c = U's; trial_heap.c = T's; inverse.c, inverse.h = p4j-sf's). Report with all
tables: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/R5.md`.

New in this lane: `transform_big.c` and `build.sh ttest` running it (below), `probes-r5/` (the integration's
differential proof `r5diff.py` + `r5diff_sum.py`, `tsan_r5.sh`, the stacking table `stack.py`, peak and bench helpers,
logs). No codec code changed by this lane.

**Proofs after each merge** (logs in probes-r5/logs/): V: panel_cmp against p4j-sf (policies 7-12, threads 1 and 4)
ALL SAME 360; equiv pinned totals in six builds; V's headline re-measured (integer levels' classify + recount, ns/B,
p4j-sf -> merged, 3 alternated rounds: webster 0.47 -> 0.30, akiyo 0.31 -> 0.21, devstral 0.99 -> 0.74, fastq 0.47 ->
0.37, owid_co2.db 0.51 -> 0.43, AppleGothic 0.59 -> 0.39; lane V: 0.50 -> 0.31 ...). W: panel_cmp ALL SAME 360; equiv
(parts 1-3 equal, prefilter 5,989 inputs, pinned totals); model/test.sh 13 of 13; W's headline: lite encode, p4j-sf ->
lane W's own binary -2.24% and -> the merged +V+W build -2.36% (A/A +0.03%, rows-p4j-r5-wcheck.tsv, load 1.4-1.6): the
merge kept the saving (lane W's -4.4% came from sessions with a 1-3% A/A spread). U: panel_cmp ALL SAME 360; the 30
files x policies 7-12 decoded exactly at 1, 2, 3, 4, 8, 16 threads through the release shell (1,080); heap (143
probes, two_blocks 24); damage ASan+UBSan 37,878 + 22,401 refused, damage_rows 0 of 7,608 accepted, no report;
b4_unpack_ex's frame 20,768 bytes (-fstack-usage, as lane U required); U's headline, fast one-thread decoder peak
(max of 3, footprint MiB, p4j-sf -> merged): webster 167.69 -> 161.48, akiyo 155.31 -> 147.16, devstral gguf 142.39 ->
119.53 (lane U: 161.45, 147.13, 119.52).

**Proofs after T, at the final tree** (T is the frames-changing lane): lane T's whole differential set (panel, four16,
wa, r4fv, vgen, diffgen 0-377: 444 inputs, policies 7-12, threads 1 and 4, 5,328 cases) on the integrated build
(probes-r5/r5diff.py): 5,202 frames identical to p4j-sf; the 126 that change are all policy 8 (lite) on 32-64 MiB
inputs; EVERY frame (5,328 of 5,328) is byte-identical to lane T's own binary's (bench/bin/p4j-t); every decode exact;
every changed frame read exactly by p4j-sf and p4j-r4g. Frames identical at 1, 2, 3, 4, 8 and 16 threads and decoded
exactly at each: 30 panel files + four16 + wa-64M + wa-32M+1, policies 7-12 (198 cases). TSan (probes-r5/tsan_r5.sh)
at 4 and 8 threads, policies 7-12, 32 MiB+1, 48 MiB, 64 MiB and webster (the release path): 48 of 48 ok, 0 warnings.
Base proofs: equiv six builds part 6 15,549,277 / 7,005,801, part 5 26,335,271 (unchanged: at test scale lite's split
has no range); suite and suite_scalar identical to phase4b's evidence; ttest exhaustive pass; transform_big 15 of 15;
heap (143 probes) and trial_heap (threads 1, 2, 4; two_blocks 84 ok lines); damage 37,878 + 22,401 refused,
damage_rows 0 of 7,608 accepted, no sanitizer report; model/test.sh 13 of 13.

**`ttest big`** (Codex's transform_test.c with an argument) aborts at `assert(a[rows[0]]==a[0])`, as lane V reported.
Bisected (probes-r5/logs/ttest-big-bisect.log): it passes at p4j-a, p4j-r2 and p4j-r3 and aborts since lane M (round 4),
always AFTER the exact-output assertion: it is a white-box check of P4B1's inverse work array (one 32-bit link per row,
the primary slot a copy), a layout phase4j's inverse no longer has (compact links, ruling-set and multi-start walks). Not
a decoder defect: `transform_big.c` (new) runs Codex's five ramps with every behavioural check, including the second
inverse in place on the used work array that the assertion protected, at Codex's thread counts and at 1 and 4: 15 of 15
pass. `build.sh ttest` now runs it after Codex's exhaustive part; phase4b is not edited.

**Stacking, one thread** (bench.py BENCH_REPS=3, KW_THREADS=1, 30 files, all 18 arms alternated file by file in one
session by probes-v/bench_alt.sh, load 1.2-1.9; rows `bench/rows-p4j-r5-stack.tsv`; A/A lite -0.12% / +0.11%, fast
-0.05% / -0.13% enc / dec; development rows, not timing), encode / decode cycles per byte and largest peak footprint:

| preset | p4j-sf | +V | +W | +U | +T = p4j-r5 | r5 vs sf |
|---|---|---|---|---|---|---|
| lite | 92.67 / 74.55 | 92.69 / 74.27 | 90.36 / 74.02 | 90.12 / 74.15 | **88.26 / 73.90** | enc -4.75%, dec -0.87%; bytes +0.62%; peaks 234.0 / 167.4 -> 186.2 / 120.7 MiB |
| mix | 108.31 / 95.23 | 108.24 / 95.35 | 106.06 / 95.03 | 106.06 / 95.16 | **106.22 / 95.49** | enc -1.93%, dec +0.27%; same bytes; peaks 233.9 / 167.3 -> 233.9 / 161.0 |
| fast | 122.12 / 124.11 | 122.09 / 125.04 | 119.79 / 124.86 | 119.82 / 124.94 | **119.92 / 124.28** | enc -1.81%, dec +0.14%; same bytes; peaks 233.8 / 167.7 -> 233.8 / 161.5 |

codec 18 in the same session: 124.16 / 125.08, 77,450,761 bytes. Fast against codec 18 (F1): all 30 files decode
-0.64% (a tie inside the 0.6% rule, carried by corpus-grp3.bzip2.zip); without that file fast decodes 5.15% SLOWER and
encodes 3.81% slower than codec 18 (p4j-sf: 5.01% / 5.72%). F1 is not won. No file's one-thread peak (encode or
decode, lite, mix, fast) rose by more than 0.1 MiB. Four threads, max over the panel (max of 3, footprint MiB, p4j-sf
-> p4j-r5): lite encoder 290.5 -> 195.0 (devstral; ROUND5's target 150 not met), lite decoder 169.5 -> 123.4, mix
decoder 169.3 -> 163.1, fast decoder 171.0 -> 164.7 (webster). mem4: lite four16 384.3/404.7 -> 255.8/271.9 MiB
encoder at 1T/4T (codec 18 376.3/395.5), decoder 275.6/278.3 -> 194.4/197.8; wa-64M encoder 383.8/399.5 ->
228.3/241.4, decoder 271.0/273.5 -> 194.5/196.7.
[CLAUDE 2026-12-24 (lane RF): wherever these decoder peaks are set beside codec 18's (161 against 220 MiB at one
thread, lane U above), phase4j's shell releases the compressed input after phase 1 and codec 18's kwrap.h holds it;
whether to compare so is owner decision 3, still open.]

## Lane RF, 2026-12-24 (round 5 fix lane): lite's split guard, exheap in `build.sh heap`, documents

CLAUDE 2026-12-24 (lane RF). Report `.../native-perf-20261217/lanes/RF.md`; probes and logs in `probes-rf/`.
No format or stream change; no decoder change. Policies 7 and 9-12 write the same bytes as p4j-r5 and p4j-sf.

**1. Lite's split guard (R5-verify-frames, major).** Lane T cut every 32-64 MiB lite input into two equal blocks.
Where the halves share content, or where the copy prefilter of one whole block removes much that each half cannot
remove alone, two blocks lose it: over the 142 lite inputs of 32-64 MiB below, p4j-r5 is +7.17% bytes against
p4j-sf, up to +110% bytes and +371% encode instructions on one input (diffgen 353, 361). `frame.c` `lite_keep_one()`
(new) decides, for lite in that range only, whether to keep lane L's rule (p4j-sf's block count, so p4j-sf's frame)
instead of the cut. The signal is a sampled index of long repeats (Bentley and McIlroy's fingerprints of the windows
at every S-th position, looked up at S consecutive positions: every repeat of at least L+S-1 bytes whose source
window is indexed is found), at 4096 evenly spaced points, for (L, S) = (64, 128) and, only when needed, (32, 64).
Five integer rules (the comment above `lite_keep_one()` gives each with its reason): content the second block loses
X >= 3% (L 64) or X >= 6% (L 32) of the second half's points outside its first eighth; X at least a ninth of what
the second half cannot cover itself; repeats at >= 61/64 of all points (little is left after the prefilter, so one
block's sort is small); the whole input's head copy-reducible while the second half's head is not (copy.h's prefix
test would give up on the second block). The thresholds come from `probes-rf/feat.c` over all 142 inputs
(`probes-rf/logs/feat.tsv`); webster and akiyo keep lane T's split, as the panel requires. One table is live at a
time, 2 MiB (L 64) or 4 MiB (L 32), in an anonymous mapping released at once, so no process peak rises (a first
version with all four tables in malloc memory kept 12 MiB resident and raised run_zeros_marks_40M's encoder peak from
46.4 to 56.3 MB). Cost on the panel (webster, akiyo and devstral only; the other 27 files are at most 32 MiB):
31-45 million instructions and about 31 million cycles per file, +0.5% to +1.0% of each file's lite encode cycles.
bench.py (BENCH_REPS=3, one thread, 30 files, p4j-r5 and p4j-rf back to back per preset, arms alternated file by file
by probes-v/bench_alt.sh, A/A arms on lite and fast; load 2.2 at the start, 1.5 at the end; rows
`bench/rows-p4j-rf.tsv`, totals by probes-rf/benchsum.py): lite encode 23,777 -> 23,901 million cycles (+0.52%, A/A
-0.03%), inside the 0.6% rule but not free: about 0.4% of it is the guard on the three files, the rest is noise on the
27 files whose code path is unchanged (+0.27% there, A/A +0.04%). Lite decode -0.15%. Every preset's bytes and both
peaks (largest over the panel) equal to p4j-r5's; the other presets' encode and decode within 0.5% (same code).

Differential (`probes-rf/rfdiff.py`, `probes-rf/logs/rfdiff.tsv`, summary and per-input table `rfdiff-sum.txt`):
panel, four16, wa, R4F-verify's 6, R4G-verify's vgen (28), the frames verifier's own inputs (48), lane RF's share
inputs (12: halves sharing 1, 10, 50, 100% at 33, 48, 64 MiB; `probes-rf/newgen.py`) and diffgen 0-377: 504 inputs,
policies 7-12, threads 1 and 4, 6,048 cases.
- Every case other than lite on 32-64 MiB (5,764) is byte-identical to p4j-r5 and to p4j-sf.
- Every frame of p4j-rf decodes exactly at 1, 2, 4, 8 and 16 threads; frames are equal at 1 and 4 threads; the 94
  frames that differ from p4j-sf's (all lite, 32-64 MiB) decode exactly with the unmodified p4j-sf and p4j-r4g.
- Lite, 32-64 MiB, 142 inputs (same decisions at 1 and 4 threads): the guard keeps one block on 69, cuts 47, and 26
  are cut by lane L's rule anyway. Bytes over the 142 at one thread: p4j-sf 1,217,035,483, p4j-r5 1,304,287,485
  (+7.17%), p4j-rf 1,214,859,520 (-0.18% against p4j-sf, -6.86% against p4j-r5). No input on which p4j-r5 met the
  targets and beat p4j-sf is reverted to p4j-sf's frame.
- Targets against p4j-sf (bytes <= +1%, encode and decode instructions <= +5%, both peaks no higher): met on 134 of
  the 142 inputs at both thread counts. Peaks are single runs on a loaded machine; those within 1 MB above p4j-sf's
  are counted as met, and the six measured 1.1-2.0 MB above it were re-measured three times each on a quieter
  machine: p4j-rf's peak equal to or below p4j-sf's in every run. Not met on 8 inputs:
  - webster and akiyo (+3.53%, +2.82% bytes): the panel requires lane T's split there; the frames are p4j-r5's.
  - wa (+1.16%), parts3_web_aki_npy_48M (+1.41%), edge_32M+1 (+3.62%): text whose halves share contexts but almost
    no long repeats, like webster; the guard cannot tell them from webster (edge_32M+1: X 0.6% / 4.1% at L 64 / 32,
    webster 0.9% / 3.7%).
  - unrel_wav_xml_36M (+160% encode instructions), diffgen 334 (+50%), diffgen 341 (+45%, bytes +1.00%): one half's
    trial picks DIFFERENCE where the whole input's trial picks COPIED_COLUMN, so that half is sorted at full size.
    Their sampled repeats look like those of inputs where the cut wins (rel_npy_f64hi, rel_json_plus1, diffgen 364,
    372); the cause is trial()'s choice on a half, not the cut, and is left open (lanes/RF.md).

**2. `build.sh heap` runs exheap.c** (R5-verify-review finding 3; copied from claude/p4j-r5-review, unchanged but for
a header note): `b4_unpack_ex()` with the input release stays within `b4_decode_heap()` at 1-4 threads, policies
7-12, at normal scale (`exheap big`, 432 checks, with the 48 MiB word text, which the guard still cuts in two for
lite: decoder heap peak 101.5 MB, one block 152.8 MB) and at test scale (384 checks).

**3. Documents.** kwrap_p4j.h's header: only payloads of 1 MiB or more are released. Which decoders read lite's split
frames is stated once, in FORMAT.md "Encoder block count" (every decoder that reads lite's one-block frames); frame.c
and README.md point there. Beside every comparison of decoder peaks with codec 18 (161 against 220 MiB): phase4j's
shell releases the compressed input, codec 18's kwrap.h holds it; owner decision 3 is open.

**4. Provenance comments** on lane W's `copy_back()` (copy.h) and `choose_depths()`'s four count tables
(model/pjm.c): lane W's own constructions, with why each is correct; no source is named. Comments only.

**5. sort.c `Level.types`**: comment at the field and at the naming site: before the naming it holds position types,
from the naming on lane V's class-head bitmap (read by the child level as `Level.heads`). No separate field: it would
cost n/64 words per level and gain nothing. Comment only.

Proofs (logs in `probes-rf/logs/`): `build.sh equiv` with the pinned totals (part 6 15,549,277 / 7,005,801 bytes,
part 5 26,335,271), suite, ttest with transform_big, heap with trial_heap and exheap, damage under ASan+UBSan
(policies 7-12, both scales), model/test.sh 13 of 13 PASS, TSan at 4 and 8 threads on both of the guard's answers
(webster and wa-48M cut, share10_33M and share100_48M one block): no report.

## Lane P0, 2026-12-24 (round 6 prep commit): allocation helpers and dec_put_run() (same bytes, same code paths)

CLAUDE 2026-12-24 (lane P0). Report `.../native-perf-20261217/lanes/P0.md`; plan `plan/ROUND6.md` section 3 "P0" and
section 4 (function ownership). Base `claude/p4j-rf` ac4721c0. No behaviour change: every call is the one the code
made before, at the same place, with the same sizes. Its purpose is that round 6's lanes M1, E1, D1 and D2 can each
edit only their own functions.

1. **sort.c**: static always-inlined helpers `sx_alloc(bytes, zero)` / `sx_free(p, bytes)` (calloc(1, bytes) or
   malloc, and free; the byte count is unused today), `lvl_alloc()` (a level's types, lms and count), `lvl_count_drop()`
   and `lvl_count_again()` (lane C's C8: the integer levels' bucket array freed during the child level, counted again
   after it), `lvl_free()` (the end of sort_level()) and `lvl_child_spare()` (lane N's N1: the free region the child
   inherits). sort_level(), ls_sort()'s `st` and par_new()/par_free()'s `cw` call them where they made the calls before.
   Lane M1 owns the bodies this round; the call sites stay.
2. **frame.c**: `fz_alloc()`, `fz_calloc()`, `fz_free(p, size)` (malloc, calloc, free) at every encoder-side
   allocation of variable or >= 1 MiB size: trial_body(), exact_trial_body(), copy_pays(), copy_pays_j_body(),
   encode_column_j() (`big`, the prefilter's dictionary, `order`, whose size is now kept in `ordersize`), encode()'s P5
   dictionary, encode_after_trial() (KRANS scratch; P4B1's order, u, dictionary and alt), pack_j()'s and
   pack_limited()'s staging buffer, the P4J_SELFCHECK copy. Every free names its allocation's byte count. Decoder
   allocations, small fixed ones and lane RF's rg_alloc() are untouched. `pre_ring_heap(const Block *)` (returns 0,
   lane E1's later prefilter ring) is added once to encode_task()'s P5 term: the bound is unchanged.
3. **model/pjm.c**: seg_run()'s decoder run write (lane Q's 8-byte stores for lite, memset otherwise) moved byte for
   byte (indentation only) into `PJM_INLINE dec_put_run(g, cur, L, preset)`, called from the same place (lane D1's
   function this round; the rest of seg_run() is lane D2's).

Object code (otool, addresses normalised): 112 of 117 functions of the bench binary identical to p4j-rf's; dec_lite,
encode_after_trial, sort_bytes, sort_ids and try_ls differ in register allocation and argument set-up only (calloc(1,
8w) instead of calloc(w, 8); in dec_lite the compiler forms the 8-byte store loop's bound differently once the write is
its own function, which retires 0.29% fewer lite decode instructions). bench.py BENCH_REPS=3, one thread, 30 files, two
sessions in opposite orders, A/A arm on every preset (rows `bench/rows-p4j-r6p0-s1.tsv`, `-s2.tsv`): same bytes and
peaks for every preset; instructions -0.03% to -0.06% encode, -0.06% to +0.01% decode, except lite decode -0.29%;
cycles within -0.41% .. +0.41% (strong encode -0.31%, auto decode +0.41% with identical decoder code: layout), all
under the 0.6% rule. Proofs: panel_cmp against p4j-rf, policies 7-12, threads 1 and 4: ALL SAME (360); diffgen 0-399
and R4G-verify's vgen (28): 5,136 cases, frames identical to p4j-rf, decoded exactly; `build.sh equiv` (six builds,
incl. ASan+UBSan): part 6 15,549,277 / 7,005,801, part 5 26,335,271, unchanged; model/test.sh 13 of 13 PASS.

## Lane M1, 2026-12-24 (round 6): encoder memory inside buffers already held (same frames)

CLAUDE 2026-12-24 (lane M1). Report `.../native-perf-20261217/lanes/M1.md`; plan `plan/ROUND6.md` section 3 "Lane M1"
and section 4 (column M1). Base `claude/p4j-r6p0` 8cd0cc35 (P0 on `claude/p4j-rf`). Branch `claude/p4j-m1`. Probes,
scripts and logs in `probes-m1/`. Frames byte-identical to p4j-rf: only where buffers live and when their pages
leave the process changes.

**M1-1, sort.c (lvl_alloc(), lvl_count_drop(), lvl_count_again(), lvl_free(), Level.placed): the integer levels'
arrays inside the order array.** An integer level's bucket array (count and cursor, 8 bytes per class) goes to the
start of the free region it inherits (Level.spare: an ancestor's [m, n-m), unused while its descendants run), and its
two bitmaps to the region's end when both fit; the bitmaps are then carved out of the region (nspare shortened), so the
child level and try_ls() never receive their slots. The bucket array is not carved: it is dead while the child sorts
(C8), and the recount puts it back at the same place. calloc remains the fallback. Placed arrays are zeroed with
memset. Why: level 1's bucket array was the largest sorter buffer (devstral 18.7 / 19.8 MiB per block; 5-8 MiB on
owid_co2.db, fastq, akiyo, AppleGothic, webster), live on top of the order array and, once freed, kept resident by the
macOS allocator's cache. Same try_ls() decisions on the 7 large panel files (logged). Encoder ru_maxrss, max of 3, lite
1T / 4T: devstral 186.8 -> 147.6 / 194.0 -> 153.8 MiB; webster 142.0 -> 132.6 / 151.5 -> 141.1; akiyo 124.7 -> 116.4;
AppleGothic 104.2 -> 91.0; owid_co2.db 109.0 -> 102.3; fastq 117.2 -> 111.3; feather 95.2 -> 90.2; mix devstral 4T
289.3 -> 248.0, webster 1T 234.5 -> 216.3. Instructions +0.06% over those files (the memsets). Proof: panel_cmp against
p4j-rf, policies 7-12, threads 1 and 4: ALL SAME (360 cases).

**M1-2, sort.c sx_alloc()/sx_free() and frame.c fz_alloc()/fz_calloc()/fz_free(): no stale pages.** Buffers of 1 MiB
and more are anonymous mappings, released by munmap with the byte count P0 added (Windows: malloc as before). A freed
large block stayed resident in the macOS allocator's cache until a request of a size it fits came; the byte level's
bitmaps, fallback level arrays, the threaded sort's large arrays, trial and staging buffers now leave at their free.
One exception, measured: the column path's sort-order buffer (`big` / `order` in encode_column_j(), new
fz_alloc_keep()/fz_free_keep(), malloc and free) has the same size in every block of a frame, so the allocator reuses
it like a per-frame arena; mapped, each block faulted fresh zero pages (+0.11% .. +0.21% encoder instructions at one
thread) for a gain only where blocks run at once (devstral mix 4T 230 -> 215 MiB). heap_check.c counts mapped bytes as
allocated ones (P4J_SX_MAP/P4J_FZ_MAP overridable).

**M1-3, model/pjm.c pjm_enc_tx() and enc_task(), frame.c col_enc()'s argument and encode_column_j(): the parallel PJM
segments inside the order buffer.** pjm_enc_t() is now pjm_enc_tx() with the size of the caller's work area; frame.c
passes the rest of the block's sort-order buffer (from ws on; resident already). When it has room for W = min(threads,
K) models and `cap` bytes, the workers use model w (model 0 is the one-thread path's state) and code their segments
into the same slices at the same offsets of that scratch, copied back to back into out; else exactly the old path.
Was: a malloc'ed model per task and slices spread over out[hdr, cap), touching output pages beyond the coded length
(devstral lite 4T: y 26.6 MiB resident against 23.3 at 1T). col_enc() gained the `wsbytes` argument (its only edit;
col_enc() belongs to no lane this round).

Steps 2-3 together, encoder ru_maxrss MiB, max of 3, p4j-r6p0 -> M1 (8 large panel files, `probes-m1/logs/s4q.tsv`):
lite 1T / 4T devstral 186.8 -> 142.2 / 194.0 -> 142.2; webster 144.5 -> 131.7 / 149.9 -> 133.4; akiyo 124.7 -> 116.4 /
127.6 -> 117.0; mix 4T devstral 289.3 -> 229.6, webster 241.8 -> 217.5; frames identical. Ledger (`ledger-s4.log`):
devstral lite 143.1 MiB at 1T and 4T (x 38.8 + y 23.3 + order 77.7 + 3.4 other). Proof: panel_cmp against p4j-rf,
policies 7-12, threads 1 and 4: ALL SAME (360 cases, `probes-m1/logs/s23-panel_cmp.log`).

**Step 4, bounds: unchanged.** sorter_heap() and encode_task() stay upper bounds; neither is lowered: the level arrays
still fall back to calloc when the inherited region is too small, and the PJM parallel term (a Model per running
segment), although slack in the normal build (K > 1 needs m >= 8 MiB; W models <= 0.63m; the area >= 2m - 64), stays
reachable in test-scale builds and if Model grows. `build.sh heap` (mapped bytes counted) passes.

**30 panel files, all presets, 1T and 4T** (`probes-m1/logs/p30-r6p0-m1-cmp.txt`, max of 3): lite max 188.4 -> 142.2
(1T), 197.1 -> 142.3 (4T); mix/fast/strong/auto/runs 4T max 284-297 -> 229.5-230.2, 1T 235-236 -> 214.8-214.9; no
file above its p4j-r6p0 peak by more than 0.5 MiB; frames identical in all 360 cells. mem4: four16 lite 255.7 -> 211.8
(1T), 270.8 -> 214.9 (4T); wa-64M lite 228.6 -> 211.6 / 243.7 -> 213.7; decoder peaks unchanged.

**Proofs at the final code** (`probes-m1/logs/`): panel_cmp 360 ALL SAME (twice); diffgen 0-399 + vgen (28), policies
7-12, threads 1 and 4: 5,136 cases identical to p4j-rf and decoded (`m1diff.tsv`); `build.sh equiv` part 6 15,549,277 /
7,005,801, part 5 26,335,271 in all six builds; suite and suite_scalar identical to Codex's evidence; ttest exhaustive
and transform_big pass; `ttest big` aborts at `assert(a[rows[0]]==a[0])` as R5.md section 6 documents; damage under
ASan+UBSan 60,279 damaged frames refused (37,878 + 22,401), damage_rows 0 accepted, no report; model/test.sh 13 of 13;
heap, trial_heap (1, 2, 4 threads), two_blocks, exheap pass; vab check against p4j-rf's sorter at 1, 2, 4 and 8
threads PASS (1,319 checks each); ThreadSanitizer: encoder (`probes-m1/tsan.sh`, 32 MiB + 1, 48 and 64 MiB, policies
8-10, threads 2, 4, 8: 27 ok) and its test-scale twin (-DP4J_TEST_SCALE -DPJM_SEG_BYTES=4096: 18 ok), and vab_tsan
(tiny windows) at 2, 4, 8 threads (972 checks each): no report.

**Speed** (`probes-m1/bench_m1.sh`, bench.py BENCH_REPS=3, 1T, 30 files, two sessions in opposite orders, A/A arm;
rows `bench/rows-p4j-m1.tsv`, `-rev.tsv`): same bytes; encode instructions +0.07% to +0.17% per preset (lite +0.17%),
decode unchanged; pooled encode cycles -0.67% .. +1.02%, every session's difference inside that session's A/A spread
except auto in one session, which the other contradicts. Load1 was 17-32 in both sessions: by the rules the cycle
comparison is UNPROVEN; re-run in a quiet window.

## Lane E1, 2026-12-24 (round 6): the four-thread encode critical path (same frames)

CLAUDE 2026-12-24 (lane E1). Report `.../native-perf-20261217/lanes/E1.md`; plan `plan/ROUND6.md` section 3 "Lane E1"
and section 4 (ownership). Base `claude/p4j-r6p0` 8cd0cc35. Frames byte-identical to the base at every policy and
thread count. The measured keep/drop decision of each step is in E1.md.

0. **Step 0, probes only** (`probes-e1/`): a per-thread timeline of the four-thread encoder and decoder (tl.h, tl.c,
   tl.sh, tl.py, step0.py: forced-include probe on scratch copies; no codec file edited), the integer levels' K1 window
   lengths (winprobe.sh), the prefilter with precomputed slots and tags (ring.c). Decisions in E1.md: steps 1 and 2
   go, step 3 (integer levels on the team) and step 4 no-go.
1. **E1a, sort.c**: the reduced text on the team (`pred()`, `pred_job()`): per-thread popcounts of the boundary bitmap,
   prefix sum, each thread writes its boundaries' names to order[k] (free at that point), barrier, parallel copy to
   order[n-m..n). Was: thread 0's descending in-place bit walk. Same reduced text.
2. **E1b, sort.c**: the compaction after the first induction on the team (`pcomp()`, `pcomp_job()`, Par fields gsum,
   gstart, w0, gb, wave, waves): buckets cut into 64 groups, thread ranges of whole groups by slot count, each thread
   compacts its own buckets into the start of its range (lc[] per bucket at the byte level), then the runs move down
   to their final place in waves ordered so that no run is overwritten before it is read. Same boundaries, same
   order, same lc[]. Was: thread 0's in-place loop.
3. **E1c, copy.h and frame.c**: the prefilter ring (`PreRing`, `pre_ring_init()`, `pre_ring_help()`,
   `reduce_step_ring()`; reduce_step() is now reduce_step_ring(.., NULL), the same code). During P5 up to two helper
   threads (within the block's share), and thread 0 after its trial, compute slot | tag of 4096-position chunks ahead
   of the prefilter into a 32-chunk ring (512 KiB, `pre_ring_heap()`, blocks of 2-64 MiB with a share above 1); the
   prefilter reads a chunk's values when a helper has filled it, else computes them as before. C11 atomics; the
   prefilter never waits. Same slots, tags, candidates and output bytes (copy.h comment before reduce_step()).
   Published sources: C. Bloom, "LZP: a new data compression algorithm", DCC 1996 (the context-hash prefilter);
   Knuth, TAOCP vol. 3, section 6.4 (multiplicative hashing).

Proofs (code of d9449de8, logs in `probes-e1/logs/`): panel_cmp against p4j-rf, policies 7-12, threads 1, 2, 4, 8,
16: ALL SAME (900); diffgen 0-399 + vgen (28), policies 7-12, threads 1 and 4: 5,136 cases, 0 failing; `build.sh
equiv`: pinned totals in all six builds; damage: 37,878 refused, walk 22,401, damage_rows 0 accepted; model/test.sh 13
of 13; suite, ttest, transform_big pass; Codex's `ttest big` aborts as R5.md section 6 documents; heap (trial_heap at
1, 2, 4 threads, exheap) within bounds; vab_e1 check 1,319 checks at 1-16 threads, tiny/TSan/ASan pass; sa_par and
sa_par_tiny pass; TSan on the encoder at 2, 4, 8 threads 36/36, no report; ringtest (also under TSan) and expcheck
pass. One-thread code: reduce_step() and encode_column_j() compile to the base's code.
Measurement (load 12-49 all evening, so unproven by the brief's rule): 4T walls inside the A/A spread (2.2-4.8%) in
three sessions; thread 0's one-thread byte-level sort time on 8 large files 296 -> 196 ms (min of 5, A/A 313), P5 join
146 -> 128 ms (A/A 135); one thread: same bytes and peaks, cycles inside the A/A spread, instructions +0.04% to
+0.06%. Late sessions at load 3.9-5.6: all three steps together 2.3-3.2% faster on fast and 2.7-4.2% on mix (4T, 30 files, three sessions in both orders, A/A 0.9-1.9%); E1a+E1b alone or E1c alone inside noise, so they are kept together. Indicative (load just above 4); about 4.28 s projected for quiet fast 4T (F2: 4.18 s, not reached). E1c can be switched off entirely by `pre_ring_on()` returning 0.

## Lane D2, 2026-12-24 (round 6): decoder prefetch measured and dropped (no codec change); R6-LMS probe

CLAUDE 2026-12-24 (lane D2). Plan: plan/ROUND6.md, lane D2 (model decoder latency by prefetch, same frames, 3-hour
gate). Report: lanes/D2.md.

**Codec: unchanged.** model/pjm.c, frame.c, sort.c and inverse.c are p4j-r6p0's byte for byte, so every frame and
every build is p4j-r6p0's.

**Step 0 (go/no-go): no-go.** Three kinds of software prefetch were tried in the decoder (no values computed ahead,
same bytes):
- (a) the grandchildren's final-map rows, one tree level ahead (fast);
- (b) the decoded symbol's rows at lean_walk()'s return;
- (c) the next exponent step's and the mantissa's cells.

Measured with pjcyc on the 33 block-sorted strings, three alternated rounds with an A/A arm (A/A within 0.17%,
1.39% for mix at load 6-10):

| variant | fast decode cycles |
|---|---:|
| (a) | +20.8% |
| (a), 4 prefetches per level | +9.9% |
| the children's rows | +10.3% |
| the grandchildren's s1c cells | +5.2% |
| (b) | +0.85% |
| (c) | +0.42% |

In lite and mix, (b) and (c) moved by -0.1% to +1.5%. The go bar was -3%.

The cause: the fast decoder runs at about 5 instructions per cycle and its tables hit the cache, so every prefetch
costs about its own instructions in cycles. Section 7.4 of model/DESIGN.md has the numbers. The patch and the runs
are kept in `probes-d2/` (d2_prefetch.patch, run_gate2.sh, mkcyc.sh, cycab.py, fncmp.sh, logs/).

**R6-LMS probe (the plan's fallback for D2's slot): no-go.** `probes-r6l/r6l.c` includes sort.c and replaces the
seeding, first induction and compaction of the byte level with a direct sort of the LMS substrings:
- two-byte buckets, then multikey quicksort on 60-bit keys (Bentley and Sedgewick, SODA 1997);
- then today's naming, reduced string and final induction.

It has three arms:
- the substring sort;
- the same with a per-group key buffer (R6L_CACHE=1);
- the plan's own route, sorting the LMS suffixes (Itoh and Tanaka, SPIRE 1999), as a lower bound: depth 96, no
  deep-group sort, no final induction (R6L_SUFFIX=96).

The suffix array equals b4_sa()'s on every check:
- 393 checks native: the 30 panel files at 32 MiB plus three slices each, and the 13 generated kinds;
- 349 checks under ASan+UBSan;
- both substring arms.

Six largest panel files at 32 MiB, cycles against today's whole sort:

| arm | session 1 (load 36-48) | session 2 (quiet, load 2.3-2.6) | gate |
|---|---:|---:|---:|
| substring | 1.87x | 1.81x | 0.80x |
| key buffer | 1.33x | 1.35x | 0.80x |
| suffix bound, sort stage alone | 1.44x | 1.42x | 0.80x |

Further results:
- In the two substring arms no file is at or under 1.0x. The suffix bound's 0.93x on devstral leaves out the final
  induction.
- The key buffer needs up to 256 MiB on ab^n (outside today's sorter heap).
- The suffix route takes 5-12x on Fibonacci, Thue-Morse, period 7 and ab^n.
- Even with the sort free, the replaced stages are 34% of webster's sort (V.md), so 0.80x needs the buckets and sort
  together at 0.14x. The sort stage alone is 0.50x (key buffer, quiet) to 0.82x.

F4's encode gap is not reachable by this route. Report: lanes/D2.md, "R6-LMS probe".

**Proofs at the lane's commits (lanes/D2.md, "Proofs").** Codec machine code: `otool -tv` of bench/bin/p4j-d2 is
identical to p4j-r6p0's. All of the following hold:
- panel_cmp against p4j-rf, policies 7-12, threads 1 and 4: ALL SAME, 360 cases;
- diffgen 0-399 plus vgen (28): 5,136 cases, frames identical, decoded exactly;
- equiv in six builds: part 6 15,549,277 / 7,005,801, part 5 26,335,271;
- suite and ttest pass, and `ttest big` aborts as R5.md section 6 says;
- heap at 1, 2 and 4 threads, with exheap;
- damage under ASan+UBSan: 37,878 + 22,401 damaged frames refused, 0 accepted;
- model/test.sh: 13 of 13;
- panel_builds: ALL SAME, 180 cases;
- bench in both orders with an A/A arm: bytes and peaks equal, instructions within 0.04%.

## Lane D1, 2026-12-24 (round 6): the model decoder writes the inverse's links at one thread (same frames)

CLAUDE 2026-12-24 (lane D1). Report `.../native-perf-20261217/lanes/D1.md`; plan `plan/ROUND6.md` section 3 "Lane D1"
and section 4 (function ownership). Base `claude/p4j-r6p0` 8cd0cc35. Frames byte-identical to the base; only the
one-thread decoder changes. Background: the inverse BWT follows the LF mapping of Burrows and Wheeler ("A
block-sorting lossless data compression algorithm", 1994): the next row of a row holding byte c is C[c] + Occ(c,
row), with C[c] the number of bytes smaller than c (the "starts") and Occ the rank of this c among the earlier rows,
the quantity that rank directories store in Jacobson ("Space-efficient static trees and graphs", FOCS 1989) and that
the FM-index's backward search uses (Ferragina and Manzini, "Opportunistic data structures with applications", FOCS
2000). The base built these links after the column was decoded, with two passes over it (histogram, then links); the
model decoder emits the column as runs in row order, so it can write the ranks itself.

1. **model/pjm.c, pjm.h**: `pjm_dec_links(in, z, n, PjmLinks *)`: pjm_dec_t()'s stream checks (shared `dec_head()`),
   the segments in order on one thread, and every decoded run written by `dec_put_run()` straight into the inverse's
   scratch as entries `occ << 8 | c` (plain, n <= 32 MiB), or the compact links' 24-bit local ranks plus the per-2^16-row
   count table (n > 32 MiB), rows shifted past the primary row. Fast writers for runs that stay before the next event
   (primary row, compact block boundary, end of the writers' room), one out-of-line slow path, a decoder specialised per
   (preset, layout) (`dec_{lite,mix,fast,strong}_{lp,lc}`). The sink lives in `SegL`, a wrapper of Seg (Seg's layout is
   unchanged: fields in Seg cost +1.5% decode instructions on every preset through register allocation). pjm_dec_t()'s
   decoders and the encoders compile to the base's instructions (probes-d1/asmcmp.sh).
2. **inverse.c, inverse.h**: `b4_inverse_links()` (same checks as b4_inverse(), in its order; then plain: map[p] =
   map[0] and, up to 2^24 rows, starts[c] << 8 added; compact: chk += 1 + starts[c], the primary row's entry, row n + 1
   and the slack zeroed; a byte of more than 2^24 rows: the column written out and b4_inverse() in place) and
   `b4_inverse_chk_bytes()`. Above 2^24 rows the walk adds the starts itself: `Jobs.lf`, visit()/mw_visit() mode 4
   (`starts[c] + occ + 1`, mode 1's load with less arithmetic; no pass). `INV_WALK` (default run_walk) is the link
   differential's hook.
3. **frame.c**: `j_fusable()`, `decode_col_links()`, `decode_inv()`/`invert_k()`, `j_links_pass()` (in j_two_pass(),
   the release path) and decode_chain()'s one-thread branch; `j_phase1_heap()` + sizeof(PjmLinks). A PJM COLUMN /
   DIFFERENCE / COPIED_COLUMN block at one thread is fused iff pjm_state_bytes() + sizeof(PjmLinks) + held <= m +
   b4_inverse_heap(m, 1) (FORMAT.md lane D1 note): never a higher peak. Two or more threads: unchanged.
4. **FORMAT.md**: the decoder-memory note (no format change; the bound gains 2,096 bytes per PJM column block).
5. **probes-d1/**: stage-0 profile (mkprof.py, pjm_prof.c), the link differential (linkdiff.c: panel through the CLI
   and boundary columns), pjlinks.c (model/test.sh's pjtest steps through pjm_dec_links()), walkab.c, ab.sh, asmcmp.sh,
   threads.sh, d1diff.py, tests.sh, peaks_d1.py, mkjson.py; logs in probes-d1/logs.

Proofs (logs in probes-d1/logs): panel_cmp vs p4j-rf, policies 7-12, threads 1 and 4: ALL SAME (360); diffgen 0-399 +
vgen (28): 5,136 cases, frames identical to the base, decoded exactly; equiv part 6 15,549,277 / 7,005,801, part 5
26,335,271; suite, ttest pass (Codex's `ttest big` aborts as documented in R5.md section 6); heap, trial_heap, exheap
within the bounds; damage under ASan+UBSan 37,878 refused, walk input 22,401, damage_rows 0 of 7,608 accepted;
model/test.sh 13/13; model streams through pjm_dec_links() 12/12 with pjm_dec_t()'s verdicts; link differential (scratch
equal byte for byte to histogram() + links() or the compact build) 62/62 panel blocks and 2,096 boundary columns; exact
decodes at 1, 2, 3, 4, 8, 16 threads of p4j-r6p0, p4j-r4g and p4j-sf frames (3,240). One-thread decoder footprint not
above p4j-rf's on any file or preset beyond run-to-run variation (one 16 KiB page).
Bench (bench.py BENCH_REPS=3, both orders, A/A; most sessions above load 4): 1T decode lite -1.24% (six sessions; -1.45%
in the quiet one, 73.50 -> 72.44 c/B), fast +0.04% (124.38 -> 124.14 quiet), mix +0.59% (at the 0.6% line);
instructions fast -0.82%, mix -0.93%, lite +0.11%; 4T within +0.5%. The fast target (<= 122 c/B) and the lite target
(<= 72.0) are not met; details and the options left in lanes/D1.md.

## Lane G2, 2026-12-24 (round 6): lite's split guard, version 2 (lite frames of 32-64 MiB inputs change)

CLAUDE 2026-12-24 (lane G2). Report `.../native-perf-20261217/lanes/G2.md`; plan `plan/ROUND6.md` section 8 (there
"lane G"; the round-2 names claude/p4j-g, bench/bin/p4j-g and lanes/G.md are not this lane's). Base `claude/p4j-r6p0`
(8cd0cc35). Findings addressed: RF-verify M1 (the guard missed its targets out of sample), M2 (rel_i64_delta_36M kept
where the split is better), M3 (lite encode +0.67%), N1-N3.

1. **Held-out set first** (commit 84ca7ed2, before any tuning): `probes-g2/heldgen.py` (74 inputs of 32-64 MiB, fixed
   seed "lane-G2-heldout-2026-12-24"; kinds: shared chunks, bin-8 and tail placement, short pieces, self-repeats for the
   copy prefilter, transforms, inputs built against lane RF's fixed points, near copies, controls, ABA patterns) and
   `heldout.sha256` (`digests.py check` verifies). Not used for any choice below.
2. **Oracle** (`probes-g2/oracle.py`, `logs/oracle-tune.tsv`): 186 tuning inputs (lane RF's sets and RF-verify's 38
   inputs, as measured by RF and RF-verify) labelled keep / split / both by this lane's bar against p4j-sf (lite bytes
   <= 1.04x, encode and decode instructions <= 1.10x, peaks not above p4j-sf's + 1 MiB, at 1 and 4 threads): 102 keep,
   55 split, 29 both.
3. **frame.c** (`lite_keep_one()` and new helpers, the call in `j_enc_split()`): see the comment "LITE'S SPLIT GUARD,
   VERSION 2". Lane L's rule first (the guard only where lane L gives one block); the probe-table scan (2048 windows of
   32 positions at content-seeded places; the whole input read at every 32nd position; Bentley-McIlroy with the roles
   swapped); rule 1 an LZ77-parse cost estimate (keep when the cut costs >= 5.6%), rule 2 (repeats nearly everywhere),
   rule 3 (the copy prefilter's prefix test). Integer arithmetic (Mitchell's log2 and 2^x). N2: the answer never
   depends on the allocation (a static spare under a mutex when mmap fails). Lane RF's rg_* helpers removed.
4. **Tuning-set result** (`probes-g2/evalc.py`, frozen guard): 186 inputs, 6 false splits (diffgen 334, 341 and
   unrel_wav_xml miss the instruction or peak bar through a trial-mode change, not bytes; npyrev and xray1: halves
   related by a transform; rel_fastq_seqonly: estimate 4.6%, under 5.6%), 2 false keeps (logtmpl, rel_hubble_bgr:
   p4j-sf's frame where the split was as good).

5. **Differential** (`probes-g2/g2diff.py`, p4j-sf / p4j-r5 / p4j-rf / p4j-g2, lite, threads 1 and 4): tuning set
   right on 178 of 186 (p4j-rf 160), lite bytes against p4j-sf +0.15% (p4j-rf +1.37%, p4j-r5 +8.44%); HELD-OUT set
   (74, first used here) right on 68 (p4j-rf 54), bytes +1.43% (p4j-rf +3.36%, p4j-r5 +9.67%). Held-out false splits:
   two halves related by a transform (+ constant) and one with deletions every 20 bytes. Every frame decoded; changed
   frames also at 1-16 threads and by p4j-sf and p4j-r4g.
6. **Proofs**: panel_cmp vs p4j-rf ALL SAME (360); base differential (diffgen 0-399 + vgen, policies 7-12, threads 1
   and 4) 5,134 of 5,136 cases identical to p4j-rf, the 2 others lite on vgen:rel_fastq_seqonly_44M (the exception);
   equiv pinned totals; suite; ttest; ttest big aborts as documented; heap; damage 37,878 / 22,401 / 0; model 13/13;
   TSan 0 warnings (`probes-g2/tests_g2.sh`, `tsan_g2.sh`).
7. **Bench** (two sessions, opposite orders, load 23-35: cycles unproven): panel bytes and peaks identical to the base
   for every preset; lite encode instructions +0.12-0.14% against p4j-r6p0, +0.20-0.22% against p4j-r5; per file the
   guard costs more than lane RF's on webster and akiyo (about 62 and 51 M instructions per run, two runs per encode),
   nothing on devstral (lane L cuts first).

## Lane R6, 2026-12-24: integration of round 6 (lanes M1, E1, D2, D1, G2 merged, in that order)

CLAUDE 2026-12-24 (lane R6). Branch `claude/p4j-r6` (local, not pushed). Start `claude/p4j-r6p0` (8cd0cc35, lane P0;
plan/ROUND6.md section 5). Report with all tables: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/
lanes/R6.md`. Merges, one commit each: M1 `b50f6af2` (claude/p4j-m1 f73911a2; no conflict, the tree equals lane M1's),
E1 `07023e1a` (claude/p4j-e1 1779aec5), D2 `ccc5d652` (claude/p4j-d2 fa462362: records and probes only; merged because
probes-r6l/ is self-contained: it builds against the merged ../sort.c, src/algo/par.c and the panel lists), D1
`4d40de0b` (claude/p4j-d1 9fd780cf), G2 `87d75d5c` (claude/p4j-g2 0e4b83a8). The only textual conflicts were the
appended sections of this file and README.md (kept, in merge order). frame.c, sort.c, copy.h, inverse.c/.h,
model/pjm.c/.h and FORMAT.md after each merge carry exactly the lane's own hunks (probes-r6/hunkcmp.sh); the machine
code of every function a lane changed equals the lane's own binary (probes-r6/fncmp.py, logs/fnsteps.log). No lane was
left out and no merge needed a code change. This lane's own code edits: three comment lines (frame.c twice,
heap_check.c: lane P0's notes on rg_alloc() and on lite_keep_one()'s place, now lane G2's g2_alloc()); the text of the
command line built from this commit equals the measured one.

Frames: policies 7 and 9-12 byte-identical to p4j-rf on every input tested; lite (policy 8) equals p4j-rf except on
inputs of more than 32 MiB and at most 64 MiB, where it equals lane G2's binary byte for byte (lane G2's guard).

**Proofs** (logs in probes-r6/logs/; R6.md section 4): after E1 (tree 07023e1a): heap, equiv (pinned totals), panel_cmp
against p4j-rf at 1, 2, 4, 8, 16 threads ALL SAME 900. After D1 (tree 4d40de0b): heap, damage (37,878 + 22,401 refused,
damage_rows 0 of 7,608 accepted, no sanitizer report), equiv, panel_cmp ALL SAME 360. Final: equiv (part 5 26,335,271,
part 6 15,549,277, test scale 7,005,801, in every build), suite (frame rows = phase4b's evidence), ttest (+ transform_big;
`ttest big` aborts at transform_test.c:48 as R5.md section 6 records), heap (143 probes, exheap 432 + 384), damage (same
totals), model/test.sh 13 of 13, vab (E1's vabproofs.sh), probes-r6l check; panel_cmp p4j-rf vs p4j-r6 at 1, 2, 4, 8,
16 threads ALL SAME 900; panel_threads.sh per policy 7-12 at 1, 2, 3, 4, 8, 16 threads ALL SAME (30 files each);
probes-d1/threads.sh (frames of p4j-r6p0, p4j-r4g, p4j-sf decoded by p4j-r6 at 1-16 threads) 3,240 of 3,240 exact;
TSan 0 warnings (tsan_r5.sh at 4 and 8 threads, tsan_e1.sh, M1's test-scale twin, tsan_g2.sh); differential
(probes-r6/r6diff.py, policies 7-12, threads 1 and 4): diffgen 0-399 + vgen 428 inputs, 5,136 cases, 0 failing; lane
G2's held-out (74) and tuning (186) inputs, 3,120 cases, 0 failing: 2,600 equal p4j-rf, 520 lite cases equal lane G2's
binary (80 of them differ from p4j-rf and decode exactly at 1-16 threads and with p4j-sf and p4j-r4g).

**Stacking** (development rows, not timing; two bench.py sessions at one thread and two pw_e1.py sessions at four, both
orders, A/A within 0.25% / 0.53%): one thread, p4j-rf -> p4j-r6: lite decode -1.34% (D1), encode +0.12%; mix and fast
encode -0.07% / 0.00%, decode +0.64% / +0.63% (P0 +0.12 / +0.43, E1 +0.49 / +0.20, G2 +0.28 / +0.01: each within its
sessions' spread, the sum is the open item). Footprint peaks: encoder 186.2 -> 141.5 (lite), 233.9 -> 214.3 MiB (mix,
fast) (M1). Four threads: encode lite -4.80%, mix -3.50%, fast -3.15% (E1); decode within +0.4%; encoder ru_maxrss
194.0 -> 142.7, 289.3 -> 230.5, 292.6 -> 230.5 MiB.

| file | status |
|---|---|
| `frame.c`, `heap_check.c` | three comment lines (above); no code change by this lane |
| `probes-r6/` (new) | mkcli.sh, textcmp.sh, hunkcmp.sh, fncmp.py + fnsteps.sh, mktree.sh, mkjson.py (bench/codecs.d/p4j-r6.json), stack_chain.sh + stack_r6.py (stacking), r6diff.py (differential), proofs.sh, dmgsum.sh; logs |

## Lane R6FIX, 2026-12-25 (round 6): lite's split guard version 3, the prefilter ring without wasted work, records

Report: `lanes/R6FIX.md`. Every change carries a comment `CLAUDE 2026-12-25 (lane R6FIX)`.

**Lite's split guard, version 3.2** (frame.c, lite_keep_one_pre(), g2_keep(), g2_scan8(); lite frames of 32-64 MiB
inputs change, each one is p4j-sf's or p4j-r5's frame). The guard keeps one block unless every rule says the cut loses
little. Rules 1-3 are version 2's. The new rules:

- rule 4: the estimate with uniform literal weights, at >= 6%;
- rule 5: Horvitz-Thompson-weighted short repeats from 13 bytes, cost min(1, (12/l)^2), at >= 12%;
- rule 6: rule 1 from 2.5% when the sharing is in high-entropy bytes;
- rule 7: an 8-byte first-half-only hit fraction >= 85%;
- rule 8: the sampled trials. Keep when the whole takes DIFFERENCE and neither half does.

The guard's trial results are handed to the blocks (Block.trial = 2), so they are not computed twice. The guard's
memory is counted in plan_encode()'s bound.

Process: the held-out generator `probes-r6fix/hogen.py` and its digests were committed at 8000bb08, before tuning.
Version 3 was frozen at cebb9c84 and then failed on the held-out set (+0.550% against p4j-sf). Rule 8 was revised
twice after that (3.1, 3.2), so the held-out set is no longer clean for rule 8.

Lite bytes against p4j-sf:

| set | r6fix | limit | r6 |
|---|---|---|---|
| G2 held-out | -0.243% | +1.481% | +1.430% |
| R6 OOS | -0.243% | +0.509% | +0.799% |
| G2 tuning | -0.146% | +0.196% | +0.146% |
| new held-out | -0.512% (missed, by 0.054 points) | -0.566% | -0.616% |

Unsolved: bs32_onnx32 (+99.7%, split by every version).

**The prefilter ring** (copy.h; same values, same frames):

- helpers sleep while the prefilter is in copy-heavy data (lazy, set below 1/8 literals, cleared above 1/2);
- helpers fill only chunks not yet entered, in 512-position pieces given up when the prefilter enters, at most 16
  ahead;
- a bounded spin and then a condition-variable wait replace the sched_yield() loop.

4T mix encode instructions against rf: period1M +0.4%, tr_delta64 +3.0%, pf_h_rand +4.5%, pf_e_rand +5.9%,
rec_json_ws +6.1%. Under r6 these were +42%, +9.3%, +9.8%, +11.6% and +10.3%.

**Records**: frame.h b4_unpack_ex() release contract (since D1), encode_task()'s per-task model comment (since M1), and
P5's "0 today" ring heap comment.

**Tests**: in the test-scale build j_fusable() fuses every column block, and equiv_test part 6 decodes every frame
through b4_unpack_ex() with a release at one thread and requires fused blocks (175 per _ts build). A deliberate break
of the fused path is caught.

**Not done**: the 1T decoder machine code (model/pjm.c dec_put_run()) and the bench.py timing sessions.

| file | status |
|---|---|
| `frame.c`, `frame.h`, `copy.h`, `equiv_test.c` | changed (above) |
| `probes-r6fix/` (new) | hogen.py, hodigests.py, hogen.sha256 (held-out); inputs3.py, featrun.py, feat3.c, feat4.c, guard3.c, modes.c, build_probe.sh (probes); oracle3.py, fit3.py, ana4.py, eval4.py, eval5.py, score.py (analysis); r6fdiff.py (differential); ringcount.c (ring counters, -DP4J_RING_COUNT); logs/ |

## Lane GT, 2026-12-25 (round 7): the guard's trials on the thread team, the ring's slot hand-off, records

Report: `lanes/GT.md`; brief `plan/ROUND7.md` section 8.1. Every change carries a comment `CLAUDE 2026-12-25 (lane GT)`.
No frame changes: every policy writes p4j-r6fix's bytes at every thread count tested (1, 2, 3, 4, 8, 16).

**Lite's split guard, same answers, less work and on the team** (frame.c: lite_keep_one_pre_t(), gt_rules(),
gt_may_diff(), the GtWt pieces of trial_body(), g2_pos() / g2_scan_from() / g2_rules16() / g2_decide() (g2_scan()
and g2_keep() split, same arithmetic), g2_scan8_t(); j_enc_split_t(); plan_encode()'s call and its guard heap term).
Version 3.2's rule 8 keeps one block only when the whole's trial takes DIFFERENCE, and trial_body() can take
DIFFERENCE only when its try_diff test holds. So:

- when the whole's try_diff fails (gt_may_diff(): the trial's own sample and stats(), nothing sorted), rule 8 cannot
  keep: split, and no trial runs in the guard; the blocks run their own trials in encode() (beside the prefilter at
  4 threads, as in p4j-r6);
- when the whole's trial is not DIFFERENCE: split, without the halves' trials;
- only when it is DIFFERENCE do the halves' trials run (two at once when threads > 1), and rule 8 decides as before.

At threads > 1, rules 1-6 (g2_rules16()) and rule 7 (g2_scan8_t(), on a table of its own) run as two tasks of
kolmo_par_for(), and when try_diff holds the whole's trial runs beside them with its two sorts as two more tasks
(gt_wt_prep() / gt_wt_col() / gt_wt_dif() / gt_wt_end(): trial_body() statement for statement). The answer and the
trial results handed to the blocks are functions of the bytes; probes-gt/gtcheck.c compares the block count and every
handed result with version 3.2 as lane R6FIX wrote it, at 1, 2, 3, 4, 8 and 16 threads.

**The ring's slot hand-off** (copy.h pre_ring_help()): the helper's mark of ready[s] is now a sequentially consistent
store (was release), so that it and the following load of slotwait form a Dekker pair with pre_ring_wait()'s
increment of slotwait and load of ready[s]. The "No lost wake-up" comment is corrected (it held for the cur and lazy
hand-offs only).

**Records**: lite_keep_one_pre()'s case list (version 3's rule 8 wording, now 3.2's); copy.h's "lazy" measure is
output bytes, not literals.

**Proofs** (logs in probes-gt/logs/): guard sets (446 inputs) lite frames identical to p4j-r6fix at 1, 4, 16 threads
and block counts at 1-16 threads; panel_cmp against p4j-r6fix, policies 7-12, threads 1, 2, 4, 8, 16: ALL SAME, 900
cases; diffgen 0-399 and vgen (28), policies 7-12, threads 1 and 4: 5,136 cases, 0 different; build.sh equiv (pinned
totals unchanged), suite, ttest, heap, damage (37,878 refused, walk 22,401, damage_rows 0 accepted), model/test.sh
13/13; panel_builds (scalar, x86-64, x86-64 scalar) ALL SAME 180; the R6 review tests; ringstress, TSan. Decoder
functions (dec_*, *_lp, *_lc, pjm_dec_*) compile to the same machine code as p4j-r6fix's; on arm64 the ring's
seq_cst store compiles to the same instruction as the release store (STLR), so the ring's code is unchanged there.

| file | status |
|---|---|
| `frame.c`, `copy.h` | changed (above) |
| `probes-gt/` (new) | gtime.c (guard stage times), gtcheck.c (guard against version 3.2 at 1-16 threads), gtdiff.py (guard sets differential), ringstress.c (verify:R6FIX's, with the timed waits classified), ringvar.sh and x4.sh (ring knobs, 4T instructions), pw4gt.py (4T walls), base_proofs.sh; logs/ |

## Lane DW, 2026-12-25 (round 7): the one-thread walk prefetches the next row's entry (same frames)

CLAUDE 2026-12-25 (lane DW). Report `.../native-perf-20261217/lanes/DW.md`; plan `plan/ROUND7.md` section 3 "Lane DW"
and section 4 (column DW). Base `claude/p4j-r6fix` b56dd3a4; branch `claude/p4j-dw`. Frames byte-identical to the
base; only the one-thread inverse walk (lane S's mask_walk(), lane SF's no-fallback pool) changes. Background: the
walk steps 32 independent LF chains (Burrows and Wheeler 1994) round-robin, each step one dependent load of a row's
link entry, a pointer chase over the whole column; lane S's walk saturates at 32 lanes because the out-of-order
window, not the lane count, bounds the misses in flight. A software prefetch of each chain's next element one round
ahead is the group / software-pipelined prefetching of Chen, Ailamaki, Gibbons and Mowry ("Improving hash join
performance through prefetching", ACM TODS 2007) and the interleaved chains of Kocberber, Falsafi and Grot
("Asynchronous memory access chaining", VLDB 2015), applied to the ruling-set walk of Karkkainen, Kempa and Puglisi
(DCC 2012) and Reid-Miller (SPAA 1994).

1. **inverse.c** (only): `mw_pf()` (new) and mw_run()'s full-width round (MW_ROUND): after a lane computes its next
   row r, a prefetch of r's link entry (32-bit links: map + r; compact links: byte 3r of the packed entries; the wide
   mode is not prefetched); the lane loads it one round (MW_LANES steps) later. `MW_LANES` 32 -> 64, `MW_C` 16 KiB +
   128 -> 8 KiB + 256 (the pool, MW_LANES + 2 chunks, keeps its bytes), `MW_OFF` 12 -> 11 and `MW_SMAX` 12 -> 13
   (rulers twice as far apart: half the piece records), `MW_ST` = 16 (new; mw_steal()'s smallest room and its share of
   mw_size()'s fragment table, was the literal 32). Rows visited, output and verdicts are lane S / SF's (a prefetch
   never faults and changes no value; the walk's argument in the code comment is unchanged). b4_inverse_heap(n, 1)
   is at or below the base's for every n (61,920 bytes less at the least; 2 MiB 670,772 vs 746,276 bytes); two or
   more threads: unchanged (b4_inverse_heap(n, T > 1) and the ruling-set walk of lane R4 are not touched).
2. **probes-dw/** (new): step 0 (dw_walk.h: the walk with knobs; dwbench.c: base and variant on the same links;
   step0.sh), heapcmp.c, walkdiff.c (the walk differential on lane D1's boundary columns), build.sh, tests.sh,
   threads.sh, dwdiff.py, lite_sets.sh, lcpanel.sh, review_tests.sh, peaks.sh / peaks_dw.py, bench_dw.sh,
   benchsum_dw.py, mkjson.py; logs in probes-dw/logs.
3. Cross-block overlap (ROUND7 (b)) not built: block k's walk heap beside block k+1's model state would raise the
   one-thread decoder peak of lite webster (the panel's lite maximum) above the base + 16 KiB (lanes/DW.md).

Proofs (logs in probes-dw/logs; details in lanes/DW.md): panel_cmp vs p4j-r6fix, policies 7-12, threads 1 and 4: ALL
SAME (360); diffgen 0-399 + vgen (28): 5,136 cases, frames identical, decoded exactly; lite's oos (51) and held-out (65)
sets: frames equal to R6FIX's rows (232/232), same at 1 and 4 threads, exact; equiv part 6 15,549,277 / 7,005,801, part
5 26,335,271; suite, ttest (transform_big), heap (trial_heap 1/2/4, exheap) pass; damage under ASan+UBSan line for
line lane D1's (37,878 + 22,401 walk input refused, damage_rows 0 accepted); model/test.sh 13/13; pjtest_links 12/12;
round-6 review tests (links, sa, ring, guard, fuzz default/compact/ts) pass; walk differential on lane D1's boundary
columns (walkdiff.c, 1,813 cases at full size, 1,175 + 1,175 under ASan+UBSan) and S review's inv_diff (497 runs): 0
differences in verdict or output; panel link differential: 62 fused blocks in both trees, logs identical; exact
decodes at 1, 2, 3, 4, 8, 16 threads of p4j-r6fix / r4g / sf frames (3,240); every function but mask_walk and
b4_inverse_heap compiles to the base's instructions (4T decoder unchanged); decoder peaks within the A/A spread, walk
heap below the base's for every n and row count.
Bench (bench.py BENCH_REPS=3, two sessions, both orders, A/A arm; load1 7-35, NOT quiet): one-thread decode lite
85.26 -> 79.20 c/B (-7.1%, A/A +1.4%), fast 153.14 -> 145.70 (-4.9%, A/A +0.6%), mix -6.7%, strong -3.9%, auto -5.9%,
runs -9.2%; -1,631 Mc lite and -2,004 Mc fast over the 30 files (targets -390 / -335); same bytes; encode unchanged
within A/A. The figure at quiet load is left to the official timing.

## Lane DR (round 7): per-run work in the lite and fast decoders (CLAUDE 2026-12-25)

Report: `native-perf-20261217/lanes/DR.md` (measurements, logs, what was tried and dropped).

**Step 0 (R6FIX part 3, ROUND7.md 8.1): the decoders' placement is fixed** (model/pjm.c, `PJM_DEC_ALIGN`). The twelve
specialised decoders (dec_lite .. dec_strong and the links decoders dec_*_lp / dec_*_lc) start on a 64-byte boundary
(`__attribute__((aligned(64)))`; `-DPJM_DEC_ALIGN_BYTES=0` restores the old placement). Why: the command line is
linked from cli.c, frame.c, sort.c, inverse.c and pjm.c, and Clang places functions at 4-byte granularity, so every
change in frame.c, sort.c or inverse.c moved the decoders' loops within their cache lines (p4j-rf: dec_fast at 0 and
dec_mix at 16 mod 64; p4j-r6fix: 4 and 20). Their machine code is the same instruction for instruction in p4j-rf,
p4j-d1 and p4j-r6fix, yet the one-thread decode of mix measured +0.97% and fast +0.41% against p4j-rf
(R6FIX-verify), most of it on devstral, a file whose decode path did not change (mix +1.8% at +0.01% instructions).
Object code: every function, encoders included, equals p4j-r6fix's apart from alignment padding. Frames: the same
by construction. **Cycles: no measurable effect.** Two quiet bench.py sessions (both orders, A/A arm, load1 1.4-2.4,
bench/rows-p4j-dr.tsv): p4j-dr vs p4j-r6fix lite +0.09%, mix +0.22%, fast +0.12%, strong -0.03%, auto +0.51%, runs
+0.04% (A/A +0.08 / +0.14 / +0.06 / -0.11 / +0.30 / -0.09%). The step's target (mix and fast within +0.2% of
p4j-rf) is not met: +0.54% and +0.60% (r6fix +0.31%, +0.48% in the same sessions). What remains is on the files
decoded through the fused links path (decode instructions -1% to -3%, cycles +1% to +2%), not placement. Kept for
the fixed placement; dropping it changes nothing measurable.

**DR's own route (per-run work): NO-GO at its gate, no codec change.** The fit (lane Q's method, 33 block-sorted
strings) puts lite's runs and length steps at 15.5% of its model decode cycles (instructions 15.7%), below the
gate's 20%; fast 17.6%, mix 31%. The candidates, measured in an in-process paired harness (probes-dr/pjpair.c) under
load: lite's first-length-step counter copy -1.5% / -0.8% of the model, fast's select-based recency update -1.1% /
-1.7%, the second mantissa bit's preload worse, fast's 8-byte run stores inconclusive. They stay in
probes-dr/pjm_candidates.c with their switches off; pjm.c holds only step 0.

**Proofs** (probes-dr/proofs_dr.sh, logs in probes-dr/logs): panel_cmp vs p4j-r6fix ALL SAME 360; every function
equal apart from padding; diffgen 0-399 + vgen 5,136 cases and the lite sets 862 cases identical and exact; equiv
(pinned totals), damage (ASan+UBSan), model 13/13, pjtest_links 12/12, suite, ttest, heap, panel_builds, the round-6
review tests: all pass.

| file | status |
|---|---|
| `model/pjm.c` | changed: PJM_DEC_ALIGN (step 0) |
| `model/DESIGN.md` | section 7.6 |
| `probes-dr/` (new) | README.md; measurement tools (dab.py, ana.py, pjpair.c, mkpair.sh, mkvar.sh, fit.py, stats.sh, perfile.py, bsum.py, fncmp2.sh, fshow.py, loops.py, session.sh, mkjson.py); proofs_dr.sh, drdiff.py; pjm_candidates.c (not built); logs/ |

## Lane EN, 2026-12-25 (round 7): LMS-substring naming fused into the first induction, one thread (same frames)

Report: `lanes/EN.md`. Every change carries a comment `CLAUDE 2026-12-25 (lane EN)`. Base `claude/p4j-r6fix` (b56dd3a4).

**EN1** (sort.c: new `induce_name()`, the one-thread byte-level naming loop of `sort_level()`; same suffix arrays,
same names, same frames). At the byte level on one thread (`s->par == NULL`: one-thread sorts, levels below K_MIN of
threaded sorts, the P->bad retry), the first induction records, per slot, whether its LMS-substring key differs from
its bucket neighbour's (difference-bit naming during induced sorting, after eSAIS: Bingmann, Fischer and Osipov,
"Inducing suffix and LCP arrays in external memory", ALENEX 2013 / ACM JEA 21, 2016; SA-IS: Nong, Zhang and Chan,
2009/2011). Bits 29 (difference) and 28 (S entry) of the slots carry it; positions stay below 2^27. The naming loop
reads one bit per boundary instead of the boundary bitmap and two random text reads (`sublen()`, `newclass()`,
`equal()` are no longer called there). The threaded path (`pind()`, `pcomp()`, `pname()`), the integer levels, the
compaction and every other function are unchanged; `EN_CHECK` builds compare every bit with the old test and abort.

Object code (D2's `fncmp.sh`, all 139 functions of p4j-r6fix): only `sort_bytes` differs; every `dec_*`, `pjm_dec_*`
and `enc_*` function identical.

Numbers (lanes/EN.md):

- step 0 ceiling (naming without the text read, six files, 32 MiB prefixes): 0.48 / 0.58 / 0.56 / 0.55 ns/B in four
  sessions at load1 3.7-5.1: GO (gate 0.5);
- stage tables (same six files, minimum over 4-5 alternated rounds, A/A arm 0.4-0.6%): the byte level's naming 1.27
  -> 0.51 ns/B, first induction +0.17 (L) +0.34 (S) ns/B; whole one-thread sort -1.8% (session 5, load 3.7-4.4: every
  file faster, -0.5% to -3.3%) and -2.5% (session 6, load 4.3-6.3; -2.2% against the mean of both base arms): the -2.5%
  target is reached in one session of two, so it is not claimed;
- instructions retired: the sort +12.8 i/B (+6%), the 1T lite encode +2.5%;
- bench.py, 30 files, BENCH_REPS=3, alternated, two sessions in opposite orders at load1 2.8-3.8, A/A arm: 1T encode
  cycles lite -1.75% / -1.09% (A/A +0.81% / +0.51%), runs -1.1% / -1.1%, fast -1.2% / -1.3%, mix -0.2% / -0.9%, strong
  -0.4% / -0.8%, auto -0.4% / -0.8%; decode within 1%; bytes identical; maximum peaks unchanged;
- 4T walls (pw.py, median of 3, two sessions in opposite orders, load1 1.9-3.9): encode lite -0.27%, mix -0.24%,
  fast 0.00% (A/A -0.93%); decode within the A/A spread (its object code is identical).

Proofs at the final commit: vab check (suffix arrays against the base sorter, 30 panel files, 1, 2, 3, 4, 8, 16
threads, and the 4 MiB SB_CAP build at 2-16 threads; ASan+UBSan at 1 and 4 threads; TSan at 4 on six files), names (EN_CHECK) on the 30
files; panel_cmp against p4j-r6fix (30 files x policies 7-12 x threads 1 and 4: ALL SAME, 360); differential against
p4j-r6fix: probes-r4f diffgen 0-399 (4800 cases), R4G-verify vgen (336), R6FIX held-out hogen (390, plus 65 at 4T
lite), R6-frames oosgen (306, plus 51): 0 different; build.sh equiv (pinned totals unchanged), suite, ttest with
transform_big, heap, damage (ASan+UBSan), model/test.sh 13/13, panel_builds (-scalar, -x86, -x86-scalar: ALL SAME
180); the R6 review tests (sa_diff, links_diff, ring_check, guard_check, fuzz default/compact/ts): failures 0.

Tried and dropped (patches in probes-en/): v3 ("differs from the right" bits, names finished in the compaction:
sort -0.6% to -1.2%), v4 (v1's sweeps with v3's compaction: -1.2%), a branch-free LMS store (within noise).

| file | status |
|---|---|
| `sort.c` | changed (above) |
| `probes-en/` (new) | build.sh, stage_ab.sh, tests.sh, session.sh, session4t.sh, pw_en.py, rowsum.py, memsum.py, pwsum.py, dropped_en_v1.patch, dropped_en_v3.patch, dropped_en_v4.patch, logs/ |

## Lane DA, 2026-12-25 (round 7): the late final map in fast's lean head walk, measured and dropped (no codec change)

CLAUDE 2026-12-25 (lane R7): this section is folded in from `claude/p4j-da dc904117` by the round-7 integration. Lane DA's
step 0 was NO-GO and it changed no codec file, so the branch is **recorded, not merged**: the files named below
(probes-da/, model/DESIGN.md section 7.5) are on that branch only, not in `claude/p4j-r7`.

CLAUDE 2026-12-25 (lane DA). Plan: plan/ROUND7.md, lane DA (same frames, 3-hour gate). Report: lanes/DA.md.

**Codec: unchanged.** model/pjm.c, frame.c, sort.c and inverse.c are p4j-r6fix's byte for byte; the CLI binary
`bench/bin/p4j-da` has p4j-r6fix's machine code (`otool -tv` text identical; the files differ in LC_UUID and the
signature only).

**Step 0 (go/no-go): no-go.** In lean_walk(), for fast, the final map (knot load, interpolation, mean with pm) was
applied to the chosen child only, after the decision, in three forms: (i) children to the mixer, knots late; (ii)
knots loaded early, interpolation and mean late; (iii) either form below depth 1 only. Measured with pjcyc on the 33
block-sorted strings, arms alternated with an A/A arm (probes-da/). Decode instructions per byte against the base's
592.9: (i) +2.6%, (ii) +4.1%, (iii) with (i) -0.2%, (iii) with (ii) +2.6%. Decode cycles: every form slower in all
six rounds of two sessions; in the two lowest-load rounds (load1 3.6-6.1; A/A -1.1%, -1.8%) by +5.1% to +8.9%
(lanes/DA.md; the machine never stayed below load1 4, so the exact figures are unproven, the sign is not). The go
bar was -2.0% beyond the A/A spread. Lite, mix and strong decoders and every
encoder had the base's machine code in every arm. Why it loses: model/DESIGN.md section 7.5.

| file | status |
|---|---|
| `model/DESIGN.md` | section 7.5 (new) |
| `probes-da/` (new) | da_late.patch (the switch PJM_DA_LATE / PJM_DA_DEPTH1 in lean_walk()), run_gate.sh, rerun_gate.sh (pjcyc arms with probes-d2's mkcyc.sh, cycab.py, fncmp.sh), bench_da.sh (bench.py session under the shared lock), dadiff.py (differential against p4j-r6fix), proofs_da.sh; logs/ |

## Lane EP, 2026-12-25 (round 7): one PJM segment encoded by several threads; step 0 probe, NO-GO (no codec change)

CLAUDE 2026-12-25 (lane R7): this section is folded in from `claude/p4j-ep abfaf76e` by the round-7 integration. Lane EP's
step 0 was NO-GO and it changed no codec file, so the branch is **recorded, not merged**: the files named below
(probes-ep/) are on that branch only, not in `claude/p4j-r7`.

CLAUDE 2026-12-25 (lane EP): plan/ROUND7.md section 3 "Lane EP". A column below 8 MiB is one PJM segment, so its
model stage runs on one thread at 4T. Step 0 built the parallel encoder outside the codec and measured it; the gate
(summed model-wall speed-up of at least 1.4x at 4 threads over the single-segment panel columns, no column of 1 MiB
or more slower) was not met, so nothing in the codec changed (model/pjm.c, frame.c, build.sh untouched; frames
identical by construction). Full numbers: lanes/EP.md in the review folder.

The probe (`probes-ep/`, new):
- `ep_core.inc`: `ep_encode_segment()`, encode_segment() with the decisions computed by up to three producer threads
  and coded by the caller. The decisions are numbered in encode_segment()'s order; the model state is split by owner
  (producer 0: the length state and head nodes [0, lo1); producer k: head nodes [lo_k, lo_k+1); node ids grow along
  every path, so one symbol's path splits into ranges). Producers compute their decisions with recording copies of
  direct_bit()/len_bit() (`ep_direct()`, `ep_len()`) and the encoder's own head_pred()/head_update(), and write
  32-bit entries (p << 16 | bit) into their own rings at the decision's index; producer 0 also writes the owner map
  and one 16-bit record per run (length class bits, next symbol) that the head producers follow instead of walking
  the column. The consumer runs seg_begin() unchanged, then codes ring[map[i]][i] in order with `ep_code()`
  (enc_code()'s arithmetic for a 32-bit entry). Release/acquire progress counters, spin then yield; the argument that
  no slot is read before it is written or overwritten before it is read, and that nobody waits forever, is in the
  comment at the top of the file. Not built into any binary.
- `ep_probe.c`: `check` (bytes against encode_segment() at 2, 3, 4, 8 threads) and `time` (model walls at 1-4
  threads, alternated, medians).
- `eptest.c`: the entry-stream test: 10 generated inputs (all-equal, alternating, 256 symbols, a run of 2^24 + 5,
  skewed runs, a deep tree, n = 2, 3, 100, 5000) plus named files, lite/mix/fast, 2-16 threads, five forced
  ownership splits, bytes against encode_segment() and a pjm_dec() round trip. 930 cases ALL SAME with the 16K ring
  and with a 512-entry ring; the 512-entry probe under ThreadSanitizer at 2-8 threads: 36/36 SAME, no report.
- `build.sh`: builds ep_probe, ep_probe_tiny (512-entry ring), ep_probe_tsan, eptest, eptest_tiny, eptest_tsan into
  build/p4j-ep/.

Why NO-GO, in short: the consumer alone (the arithmetic coder over the recorded entries) costs about 40-50 % of a
whole fast encode and about all of a lite one, so the ideal 4T model speed-up is about 1.9x (fast), 1.6x (mix), 1.0x
(lite). Measured with the threads running together, each thread ran about twice as slowly as alone, and the 4T model
walls were 0.85-0.98x of one thread (2T 1.09x) at the loads available (other lanes' work, load1 4-7). No quiet slot
came within the step-0 window. The slot goes to lane EN.

| file | status |
|---|---|
| `probes-ep/` (new) | ep_core.inc, ep_probe.c, eptest.c, build.sh |
| everything else | unchanged |

## Lane R7, 2026-12-25: integration of round 7 (lanes GT, DW, DR, EN merged, in that order; EP and DA recorded)

CLAUDE 2026-12-25 (lane R7). Branch `claude/p4j-r7` (local, not pushed). Start `claude/p4j-r6fix` (b56dd3a4; plan/
ROUND7.md sections 5 and 8.1, order EP, GT, DW, DA, DR, EN). Report with all tables: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/
native-perf-20261217/lanes/R7.md`. Merges, one commit each: GT `1b63e081` (claude/p4j-gt 20b358d6; no conflict, the
tree equals lane GT's), DW `f6418f45` (claude/p4j-dw 9dd38606), DR `ebcd4411` (claude/p4j-dr ab8f6067; partial lane,
merged for its proven step 0: same frames, same instructions, the twelve specialised decoders 64-byte aligned), EN
`162a474c` (claude/p4j-en 831395ed). EP (abfaf76e) and DA (dc904117): every step failed its gate and neither changed a
codec file, so they are recorded, not merged; their CHANGES sections are folded in above. The only textual conflicts
were the appended sections of this file and README.md (kept, in merge order). Each merge applied exactly the lane's
hunk bodies (probes-r7/hunkall.sh, logs/hunkcmp.log); the machine code of every function a lane changed equals the
lane's own binary and nothing else moved apart from alignment padding (probes-r7/fnsteps.sh, logs/fnsteps.log: GT 9
encoder functions, DW mask_walk and b4_inverse_heap, DR none, EN sort_bytes). No lane was left out for breaking another
and no merge needed a code change; this lane adds only `probes-r7/` and these records. The command line built from
this commit has the same text as bench/bin/p4j-r7 (sha256 72e6f8cf...).

**Stacking** (development rows, not timing; probes-r7/stack_chain.sh under the final-session lock, 12:45-13:45Z): one
thread, bench.py BENCH_REPS=3, 30 files, arms alternated, two sessions in opposite orders, load1 1.1-2.3, A/A within
0.33% encode / 0.14% decode pooled. p4j-r6fix -> +GT -> +DW -> +DR -> +EN, pooled: lite decode -4.92% (DW -5.05%),
encode -1.25% (EN -1.22%); mix decode -4.29%, encode -1.15%; fast decode -3.02%, encode -0.97%. Same bytes everywhere;
peaks unchanged (lite 141.5 / 120.6 MiB, mix and fast 214.3 / 160.9-161.3 MiB). Decoder lanes (section 5 step 5): DA
alone = base, DR alone +0.03 / -0.04 / +0.18%, DW alone -4.83 / -3.69 / -2.68%, DW + DR -4.64 / -4.08 / -3.01% (lite /
mix / fast): the stack is within 0.3% of the best single lane on lite (+0.20%) and better on mix and fast, so all are
kept. Four threads (probes-r7/pw_r7.py, median of 5 per file, two sessions, load1 2.4-5.0): encode lite 3.46 -> 3.40 s
(-2.0%, GT -1.9%; A/A -0.29%), mix and fast and every decode within the A/A spread (0.7%). Codec 18 at one thread, 30
files: fast decode 120.53 vs 124.71 c/B (-3.35%; -3.10 / -3.61%), encode -4.58%; on 29 files (without the zip) fast is
still slower (+2.26% decode, +2.51% encode).

**Proofs** (logs in probes-r7/logs/; R7.md section 4): equiv (pinned totals 26,335,271 / 15,549,277 / 7,005,801 in
every build), suite, ttest, heap, damage (37,878 + 22,401 refused, damage_rows 0 accepted, no sanitizer report),
model/test.sh 13 of 13; panel_cmp p4j-r6fix vs p4j-r7, policies 7-12 at 1, 2, 3, 4, 8, 16 threads ALL SAME 1,080, and
each stage binary at 1 and 4 threads ALL SAME 360; old frames (p4j-r6p0, p4j-r4g, p4j-sf) decoded at 1-16 threads
3,240 of 3,240 exact; differential (probes-r7/r7diff.py, policies 7-12, threads 1 and 4): diffgen 0-400 + vgen 5,136
cases and the r6fix guard sets + xgen 862 cases, 0 failing; lane GT's gtdiff on 449 guard inputs 0 FAIL; lane DW's
walkdiff 1,813 cases 0 fails, heapcmp no rise (55,376 cases 0 differ), lcpanel 62 fused blocks SAME; review suite
(links, sa, ring, guard, fuzz default/compact/ts) 0 failures; TSan at 4, 8, 16 threads 48 runs 0 warnings; lane EN's
vab names check PASS at 1-16 threads. Per-file peaks (30 files, policies 7-12, 1T and 4T; R7.md section 4.1):
encoder outputs identical, no file above +1 MiB (largest +128 KiB), but the preset maxima rise by 16-48 KiB (text
pages: __text +17.2 KiB, GT +4.2, DW +13.3; open for the owner); 1T decoder maxima fall 0.09-0.14 MiB (DW), small files
rise by exactly one 16 KiB page (byte-exact reruns, probes-r7/peak1_stages.sh), at DW's limit; 4T decoder within the
A/A spread.

| file | status |
|---|---|
| `probes-r7/` (new) | hunkcmp.sh + hunkall.sh, mkstage.sh, fncmp_np.py + fnsteps.sh, mkjson.py (bench/codecs.d/p4j-r7.json), stack_chain.sh + pw_r7.py + stack_r7.py (stacking), r7diff.py (differential), tsan_r7.sh, vab_r7.sh, threads_r7.sh, lcpanel_r7.sh, peaks_r7.sh + peaks_d1_r7.py, headlines.sh, peaksum.py, peak1_r7.sh + peak1_stages.sh, proofs_r7.sh; logs |
| `CHANGES.md`, `README.md` | lanes DA and EP folded in (recorded, not merged), this section, README "Round 7 merged" |

## Lane R7C, 2026-12-25: round-7 cleanup (alignment kept at 64, nits, heap accounting, peaks, walk mode 1)

CLAUDE 2026-12-25 (lane R7C). Branch `claude/p4j-r7c` (local, not pushed), start `claude/p4j-r7` (29e8d929). Report
with all tables: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/R7C.md`. Same frames as
p4j-r7 for every policy and thread count (proofs below). Bench binary `bench/bin/p4j-r7c` (`CLI_NAMES=r7c sh build.sh
cli`), arms `bench/codecs.d/p4j-r7c.json` (p4j-r7c-runs .. -auto, the A/A copy p4j-r7c-aa-*, and the two rejected
alignment candidates p4j-r7c-a128-* and p4j-r7c-a128o-*).

**1. Alignment (R7-verify-review F1): kept at 64.** This host's cache line is 128 bytes (hw.cachelinesize). Candidates
built from the same sources: `-DPJM_DEC_ALIGN_BYTES=128`, and 128 plus an ld64 order file (`probes-r7c/dec.order`)
that puts the twelve decoders first in __text (the toolchain allows it; static symbols included). Speed: two 1T bench.py
sessions (BENCH_REPS=3, 30 files, opposite orders, A/A arm last, load1 1.1-1.6): 128 against 64 on decode, runs -0.13 /
-0.04%, lite +0.06 / -0.09%, mix +0.11 / -0.03%, fast +0.05 / -0.43%, strong +0.00 / +0.27%, auto -0.30 / -0.13%
(A/A -0.11 / -0.01, +0.10 / +0.13, -0.34 / +0.21, +0.03 / -0.17, -0.06 / +0.02, -0.21 / +0.01): no measurable
difference (strong's +0.27% in session 2 is outside that session's A/A, under 0.6%, and not confirmed by session 1).
Pages: 128 adds one or two 16 KiB pages to the 1T decoder's ru_maxrss on 178 of 180 cells (30 files x policies 7-12,
max of two alternated decodes) and raises every preset maximum by 16-32 KiB; with the order file +64-96 KiB. The rule
("no 16 KiB text page added to any preset's decoder footprint") fails, so 64 stays. The wording is now exact (pjm.c
above PJM_DEC_ALIGN_BYTES, README "Lane DR"): what is fixed is each decoder's start address modulo 64; the address
modulo 128, the page and the relative order are not, and the toolchain does not guarantee the order (R7C's own 64-byte
smaller frame.c moved dec_mix from 0 to 64 mod 128 and dec_fast from 64 to 0). [CLAUDE 2026-12-26 (lane R8): more
exactly, all twelve decoders changed their address modulo 128: p4j-r7 had 3 at 0 and 9 at 64, p4j-r7c has 9 at 0 and 3
at 64 (lanes/R7C-verify.md N3).]

**2. Record nits.** inverse.c: lane S's mw_size piece counts restated for OFF 11 / SMAX 13 (2,048-4,095 rulers below
32 MiB, 4,096-16,384 rulers of 8,192 rows from 32 MiB to B4_MAX); the DW prefetch figure "-35 to -50%" is now the
measured "-31 to -48%" (owid_co2.db -31 / -39%; R7-verify-review F3). frame.c: GtWt.split removed (set, never read;
F5). README "Round 7 merged": "same peaks" replaced by the encoder's +16-48 KiB ru_maxrss rises (image pages), left to
the owner. probes-r7/vab_r7.sh: check, tiny and asan record vab's own exit status (was tail's; F7), re-run once.

**3. Heap accounting.** frame.c's direct mappings (g2_alloc()'s G2Mem and gt_table_alloc()'s rule-7 table, 1.15 MiB
together) go through new hooks P4J_G2_MAP / P4J_G2_UNMAP (defaults: the same mmap / munmap calls, so the CLI's machine
code does not change), and heap_check.c counts them like every other mapping (trial_heap prints "guard mappings
counted: N", the heap target requires N > 0). Negative control: `trial_heap_trip` (heap_check with 1 GiB added to every
guard mapping) must FAIL on the lite two-block input; build.sh heap requires that failure. No cost: the hooks are
macros, and only the test build defines them.

**4. Peaks.** Lite's 4T encoder on the 32-64 MiB rule-8 inputs (gt_r8_u32_u16_64M, quiet machine, six alternated runs,
ru_maxrss median): p4j-r6fix 256,672 KiB, +GT and p4j-r7 256,832 (+160 KiB; verify-frames measured +0.7 MiB at load 6),
p4j-r7c 256,768 (+96). Attribution: +64 KiB the whole's trial's second buffer (buf2, 2s = 512 KiB, malloc'd and kept
resident after its free), recovered here: gt_wt_prep() takes buf and buf2 as one mapped buffer of 6s, unmapped at once
(same bytes, same heap term); +64 KiB the team's concurrency (rules 1-7, rule 7's table and the whole's two sorts at
once; a scratch build running the team on one thread is +32 KiB, but that gives up GT's -1.9% lite 4T encode, so it is
not made); +32 KiB image pages. Speed of the change: 4T lite, two sessions in opposite orders, r7 against r7c -0.15 /
+0.38% (A/A -0.05%) [CLAUDE 2026-12-26 (lane R8): was "A/A +0.05 / -0.08%"; R7C's rows give -0.05% (lanes/R7C-verify.md
N2)], the three guard files r7c +0.14 / +0.13 / +0.47% and +0.32 / -0.42 / -0.09%: no
measured cost. Encoder ru_maxrss along the chain (1T, 30 files x 6 policies, min of two alternated runs): +GT up 16-48
KiB on 151 cells, +DW up on 145, +DR up on 91, +EN down on 97, R7C down on 160; p4j-r6fix -> p4j-r7 +16-64 KiB on 179
cells, -> p4j-r7c +16-48 KiB on 152; 1T preset maxima r6fix +32 KiB in p4j-r7, +16 KiB in p4j-r7c. These are pages of
the program's image: __TEXT grows by one 16 KiB page at +DW (mask_walk +13.6 KB), __const (PJM_TB, 23.6 KB) moves
across a page boundary at +GT, and the executed functions' spans account for 72 of 180 cell steps at +GT and 97 at +DW;
the later steps (DR's padding, EN -640 B, R7C -64 B) change no executed function's page span yet move most cells by a
page, so they are sub-function boundary effects (no page-touch tracer works on this host). Not recoverable by a
same-frames change at no speed cost except by layout luck, so written up for the owner (R7C.md, peaks).

**5. Coverage: walk mode 1 under policies 8-12.** New test `walk1_test.c` (build.sh target `walk1`, not in the default,
about 2.5 minutes): a 20 MiB input of random bytes with sparse 8-byte tokens (1 position in 96) packs to one block of
16 rows at 94-95.5% for every policy 7-12; decoded through b4_unpack_ex() with the input release (the CLI's path) the
frame length is held, so j_fusable() refuses the fused links and the one-thread walk takes mode 1; the test requires
mode 1 accepted for every policy (and mode 4 on the unreleased 1T decode for 8-12), exact decodes at 1T released, 1T and
4T, and 23 damaged frames per policy refused, mode 1 among the refusals. No test-scale frame can reach mode 1 (it needs
more than 2^24 rows, and J_BIG and the 2^24 modulus are not scaled), so the test runs at normal scale.

**Proofs** (probes-r7c/proofs_r7c.sh on bc355147; logs in probes-r7c/logs/; every step rc=0): panel_cmp p4j-r7 ->
p4j-r7c, policies 7-12 at 1, 2, 4, 8, 16 threads, ALL SAME 900; equiv pinned totals 15,549,277 / 7,005,801 / 26,335,271
in every build; suite; ttest with transform_big; heap with exheap, guard mappings counted (15) and trial_heap_trip
failing as required; damage under ASan+UBSan 37,878 + 22,401 refused (R7's numbers), damage_rows 0 accepted; walk1;
model/test.sh 13 of 13; pjtest_links 12 of 12; the R7 review's tests (claude/p4j-r7-review: guard, sa, ring, encheap,
fuzz ts / lanes / compact / default / big) and DW's walkdiff (1,813 cases, 0 fails) on this tree; vab_r7.sh re-run,
all PASS. The rebuilt command line equals bench/bin/p4j-r7c byte for byte (sha256 3958cae3...). Machine code differs
from p4j-r7 in gt_wt_free and plan_encode only. Speed against p4j-r7 (two 1T sessions, one 4T): within the A/A spread.

| file | status |
|---|---|
| `frame.c` | GtWt.split removed; gt_wt_prep()/gt_wt_free(): buf and buf2 one mapping of 6s; P4J_G2_MAP / P4J_G2_UNMAP hooks for G2Mem and the rule-7 table (defaults unchanged) |
| `inverse.c` | comments only: piece counts, the DW prefetch range |
| `model/pjm.c` | comment only: what PJM_DEC_ALIGN fixes (value stays 64) |
| `heap_check.c`, `trial_heap.c`, `build.sh` | guard mappings counted; negative control trial_heap_trip; TRIAL_HEAP_TWO=lite; target walk1 |
| `walk1_test.c` (new) | walk mode 1 under policies 7-12 |
| `probes-r7/vab_r7.sh` | exit statuses of check, tiny, asan |
| `probes-r7c/` (new) | session.sh + chain.sh + benchsum.py (bench sessions), mkcand.sh + dec.order (alignment candidates), decplace.py, peaks.py + pksum.py (per-run peaks), memab.sh, stagesum.py, fnsize.py + fnstages.sh, straddle.py, encfuncs.sh + textpages.py (executed functions' pages), proofs_r7c.sh; logs |
| `CHANGES.md`, `README.md` | this section; README "Lane DR" wording, "Round 7 merged" peaks, "Lane R7C" |

## Lane RX, 2026-12-26 (round 8): self-induced bucket chains at four threads; step 0 probe, NO-GO (no codec change)

CLAUDE 2026-12-26 (lane RX): plan/ROUND8.md section 3 "Lane RX". The one-thread windows of the threaded byte-level
induction (seqwin, about 204 ms of a 4,768 ms 4T fast wall sum over 12 large files) were to be replaced by expanding
self-induced bucket chains. Step 0 gate: at least 70 % of seqwin slots are chain entries AND the byte-level 4T sort
at least 5 % faster over the 12 files. Measured: 34 % of the slots are chain entries (54.9 M of 159.7 M; 15 % without
the feather file); the expansion removes 68 % of the slots; the 4T sort timing (+1.7 % / +1.8 %, A/A -1.1 % / +3.6 %)
was taken at load1 10-13 and proves nothing. The first criterion fails, so nothing in the codec changed (sort.c,
frame.c, model/ untouched; frames identical by construction). Full numbers: lanes/RX.md in the review folder.

The expansion (own derivation, prototype only): when thread 0 meets a short window whose scan position lies in bucket
c with c's cursor less than K_MINW ahead and c's latest insertion induced from c itself, every remaining member of c
is a chain q-1 .. q-r of c's from a queue root q (left-to-right: roots are the queue [lo, cur[c]); right-to-left:
[cur[c], hi) read downwards). Writing the chains depth-major (all depth-1 entries in queue order, then depth 2, ...)
gives the order the sweep would give: an entry at depth d+1 is induced when the sweep scans its depth-d parent, and
parents are scanned in queue order then depth order. No other bucket inserts into c during c's scan: left-to-right,
the suffixes inserted are large (T[i] > T[i+1], or equal and i+1 large), so the inducer i+1 of a member i of c starts
with a byte at most c: it lies below c (scanned before the scan reached c: its insertion is already in the queue) or
in c (a chain step). Right-to-left is the mirror: small suffixes (T[i] < T[i+1], or equal and i+1 small), inducers at
or above c, those above already scanned. Chain interiors carry FLAG clear (L) / set (S); a chain end is flagged iff q-r = 0 or T[q-r-1] < c (predflag's
rule). Literature: Nong, Zhang, Chan, IEEE TC 2011 (induced sorting); Seward, DCC 2000 (runs in BWT sorting);
Labeit, Shun, Blelloch, JDA 2017 and Lao, Nong, Chan, Xie, PPAM 2017 (parallel induction).

The probe (`probes-rx/`, new):
- `rx-prototype.patch`: the prototype against ef762266 sort.c (expansion, chain windows, self-feeding test, RX_STATS
  counters, RX_OFF switch); `git apply` from the repository root. Not in any binary.
- `rxstat.c`: per-file counters (one-thread pieces, chain entries, expansions, thread-0 time) at T threads; needs the
  patch.
- `rxruns.c`: generated run inputs (all equal, runs 2 .. 2^24 + 5 at bucket edges and inside, at position 0, larger
  and smaller successor, alternating runs, distinct run lengths, geometric runs, periodic, runs at both ends) against
  the base sorter; RXRUNS PASS 1328 checks (4T) and 1176 (tiny windows, 4T) with the patch.
- `tl_rx.sh`: probes-e1/tl.sh with the trial-line and ring patterns as they are at r7c and rx_seq_* marks.
- `build.sh`: vab, vab_aa, vab_stats, vab_tiny, vab_tsan, vab_asan, rxstat, rxruns, rxruns_tiny, rxruns_tsan,
  rxruns_asan into build/p4j/rx/.
- `logs/`: rxstat off/on, vab time, timeline stage comparison.

| file | status |
|---|---|
| `probes-rx/` (new) | rx-prototype.patch, rxstat.c, rxruns.c, tl_rx.sh, build.sh; logs |
| `CHANGES.md` | this section |
| everything else | unchanged |

[CLAUDE 2026-12-26 (lane R8): folded in from `claude/p4j-rx` 4528ab14 at integration; recorded, not merged (step-0 NO-GO,
no codec file changed). The files this section names (probes-rx/, including rx-prototype.patch) are on that branch only.]

## Lane IL, 2026-12-26 (round 8): the integer levels of the suffix sort, one thread and the team (same frames)

Report: `lanes/IL.md`. Every change carries a comment `CLAUDE 2026-12-26 (lane IL)`. Base `claude/p4j-r7c` (ef762266).

**IL-a** (sort.c: new `induce_name_ids()`, `il_compact()`, `IL_HEADS_WALK`, `IL_AMAX`; the integer branches of
`sort_level()`'s first induction, compaction and naming; same suffix arrays, same names, same frames). Lane EN's
difference-bit naming during the first induction (after eSAIS: Bingmann, Fischer and Osipov, ALENEX 2013 / ACM JEA 21,
2016; SA-IS: Nong, Zhang and Chan, 2009/2011) on the integer levels that run on one thread and have at most
IL_AMAX = 2^18 classes. last[] is interleaved with the cursor in the count+cursor allocation (8 bytes per class, as
before); bucket bounds come from the parent's class bitmap (lane V's V1). count[] is written again from the bitmap
where the final seeding reads it. `IL_CHECK` builds recompute the old test for every boundary and abort. Above 2^18
classes the levels keep `induce()` and the old naming loop (the interleaved array misses the caches there; measured).

**IL-b** (sort.c: new `classify_ids_range()`, `pcls_ids()`, `pcls_ids_job()`; `classify_ids()` now calls the range
function; the integer classification and the recount after the child in `sort_level()` take `pcls_ids()` when the level
has a team). Types by word ranges with the carry-in resolved as lane K's `pcls_job()` does; counts by word ranges with
popcount prefix sums. Par's existing fields only (run, kind, part, base, classes); no memory added.

Tried and dropped: IL-c (the final seeding's symbol reads on the team in windows: fseed 0.21 -> 0.24 ns/B at 4T);
IL-a on every integer level (no gain beyond A/A at 0.6-3.9 million classes, +1.1 to 2.4% instructions); IL-a with
separate cursor and last[] arrays (IL_ILV=0; within noise of the interleaved version).

Object code (probes-d2/fncmp.sh, 146 functions of p4j-r7c): every enc_*, dec_*, pjm_dec_* function same; sort_ids
differs (the integer path); sort_bytes differs only in two equivalent compares (`cmp #1; b.le` -> `cmp #2; b.lt`, the
test m > 1); classify_range, kolmo_krans_compress_lim and rule_place differ by layout only; pcls_ids and pcls_ids_job
are new.

Numbers (lanes/IL.md): IL-a on the eight panel files with integer levels of at most 2^18 classes, sort cycles -3.25%
(A/A +0.37%, load 8.6-9.1); on the six large step-0 files only webster's level 1 qualifies (L1+ 6.17 -> 5.44 ns/B,
A/A 5.98). IL-b at 4T (timeline, fast, 30 files, load 3.3-5.3): integer classification on thread 0 73 -> 49 ms, recount
10 -> 0.6 ms, integer stages 916 -> 890 ms. bench.py 1T, two sessions both orders, A/A: within noise (session 2, load
3.3-5: lite -0.04%, fast -0.36%; A/A -0.06%, -0.04%); the lite -1.0% and fast -0.7% gates are not met. pw.py 4T fast:
-100 ms (A/A -90) and 0 ms (A/A +150): not beyond A/A. Encoder ru_maxrss +16-48 KiB on most cells: image layout of
+5.6 KB of code (a build with IL-a disabled at run time shows the same; the A/A arm 0), no data buffer grows.
Proofs at the code commit fe91d6ae (probes-il/proofs_il.sh, logs in probes-il/logs/, every step rc=0): vab panel
T = 1-16, IL_CHECK on the panel (cap and every level), tiny IL_CHECK T = 2-16, TSan 4T, ASan+UBSan 1T/4T; sa_par,
sa_par_tiny, ls_check (3 builds) at 1T/4T; panel_cmp p4j-r7c -> p4j-il policies 7-12 threads 1 2 3 4 8 16 ALL SAME 1080;
differential diffgen 0-399 + vgen (5136 cases) and R6FIX sets + xgen (862) same; GT guard sets 446 inputs ok; equiv
pinned totals 15,549,277 / 7,005,801 / 26,335,271; suite; ttest; heap; damage 37,878 + 22,401 refused, damage_rows 0
accepted; model 13/13; panel_builds ALL SAME 180; the R7 review's tests (guard sa sabig ring, fuzz ts lanes compact
default big).

| file | status |
|---|---|
| `sort.c` | changed (above) |
| `probes-il/` (new) | build.sh, stage_lv.sh, cyc_ab.sh, tl_il.sh, tlsum.py, proofs_il.sh, chain_il.sh, session4t_il.sh, pw_il.py, six.txt, small.txt, logs/ |
| `CHANGES.md`, `README.md` | this section; README "Lane IL" |

## Lane BF, 2026-12-26 (round 8): run-head counts from the sort's last sweep (same frames)

CLAUDE 2026-12-26 (lane BF). Branch `claude/p4j-bf` (local, not pushed), start `claude/p4j-r7c` (ef762266). Report with
all tables: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/BF.md`; plan: ROUND8.md section 3
"Lane BF". Same frames as p4j-r7c for every policy and thread count (proofs below). Probes and logs in `probes-bf/`.

**What changes (ROUND8 BF (a)).** The PJM encoder shapes every segment's head tree from w[c], the number of runs of byte
c in the segment (model/pjm.c choose_depths()), and counted them in a pass of its own over the column. The byte level's
last induction sweep already writes every column byte (lane H's H1), so on one thread it now counts them there:
- sort.c: `bf_emit_counted()` (new), the last sweep with the counts: induce()'s emit loop statement for statement, plus
  one add of (byte != previous byte) to a 256-entry table per slot (two tables used in turn, as lane W's W3a), the
  copies of the running totals at the PJM segment starts made between pieces of the loop (no test per slot), and the
  corrections for the primary slot, the segment starts and the first slot after the loop. induce() calls it for the
  emit sweep when the Col carries counts (`if(emit && !wide && col->cnt)`); otherwise induce() is unchanged. Col gets
  three fields at its end (cnt, K, counted). New entry `b4_forward_col_counted()` (transform.h): b4_forward_col()'s
  body with the counts; b4_forward_col() itself is not changed. The threaded sweep (pind()) does not count: the caller
  is told (counted = 0) and counts as before.
- model/pjm.c: `depths_from_counts()` (new): choose_depths()'s code after its counting block, statement for statement
  (same w, so the same tree, depths, run count, heads and `shaped`); `pjm_enc_tx_counted()` (new, pjm.h): pjm_enc_tx()'s
  one-thread path with the counts; with no counts, PJM_AUTO, or threads > 1 with more than one segment (the parallel
  path) it is pjm_enc_tx(). encode_segment() gets an argument `wc` (NULL: choose_depths() as before); its two callers
  pass NULL (enc_task()'s call line and pjm_enc_tx()'s one-thread call line: the only edits there).
- frame.c: encode_column_j() sorts with b4_forward_col_counted() when the block has a PJM coder (b4_forward_col() for
  the run coder) and passes the counts to col_enc() (its two call lines); col_enc() hands them to pjm_enc_tx_counted()
  and resolves C_AUTO from them (`auto_coder_counted()`, new: the sum of the counts minus the segment starts that
  continue a run, then auto_coder()'s thresholds, copied) instead of auto_coder()'s pass over the column.
- BF_CHECK builds (`probes-bf/build.sh cli-chk`, `bfcyc-chk`): every counted segment recomputes lane D's counts,
  choose_depths()'s depths, heads, runs and shaped from the column and aborts on any difference; every auto decision
  from the counts is compared with auto_coder()'s.

**Step 0 (go/no-go, ROUND8 BF).** (1) The counting pass at r7c, model stage alone (`probes-bf/bfcyc.c`, the 33
block-sorted strings, 1T, base pjm_enc_tx() against pjm_enc_tx_counted() with counts computed outside the window, A/A
arm, min of 5, load1 2.5-4.1): lite 40.945 -> 39.511 c/B (-1.434 c/B, -3.50%; A/A -0.002), fast 74.189 -> 72.695
(-1.493 c/B, -2.01%; A/A +0.120); -6.75 instructions per byte. GO threshold 1.0 c/B: met. (3) The counting statements
in the last sweep (`probes-bf/sortcyc.c`, base sort.c against this sort.c uncounted (nc) and counted (bf) in one
process, alternated, min of 9-15 and the median of per-repetition ratios): +7.0 instructions per byte (two tables;
+5.0 with one, +7.0 with four); cycles on the six stage files (32 MiB prefixes, load1 5.2-7.4): bf - base -0.14 to
-0.71 c/B by the minimum, -0.20 to -0.33 by the median ratio, with nc - base (same code as base) between -0.34 and
+0.56: no measurable cost; on five smaller repetitive files (loghub_all, kennedy-xls, xml-1m, canterbury, ooffice; A/A
within 0.1 c/B) bf - base -0.57 c/B (four tables), -0.14 (one), -0.68 (two). GO threshold 0.4 c/B: met. Two tables kept.
(2) Same-bucket share of consecutive byte-level insertions (`probes-bf/runprobe.c`, an instrumented copy of the base
sort.c), all four one-thread sweeps: owid_co2.db 77.1%, AppleGothic 60.6%, fastq 58.9%, akiyo 61.9%, webster 64.6%,
devstral 20.4% (last S sweep 86.2 / 76.5 / 60.7 / 72.5 / 80.4 / 26.3%): at least 60% on 4 of 6 files, the (b) gate met
by one file's 0.6 point.

**Proof so far.** BF_CHECK over the 30 panel files, policies 8-12, threads 1 and 4 (`probes-bf/bfcheck.sh`): 300 cases,
frames identical to p4j-r7c, decodes exact, 355 counted segments and 45 auto decisions checked, no difference (the only
1T cases without counts are the zip's, which has no column). The final proofs and the bench numbers follow below.

**(b) register cursor: dropped.** Probe kept as `probes-bf/rcur.patch` (cursor of the last bucket held in a register
in the counted last S sweep). sortcyc, six files, two rounds, load1 9.9-13.3: bf - base +2.465 / -1.098 c/B with the
cursor against +0.027 / +0.026 without; +0.4 to +1.3 instructions per byte; the A/A of the cursor build -0.25 / -0.93.
No gain above noise; the keep rule (5% of the L0 sweeps, 1% of lite) is out of reach. sort.c carries none of it.

**Final proofs** (HEAD 8ed636f7, code as 58373397; `probes-bf/proofs_bf.sh`, logs `probes-bf/logs/final-*`, every
step rc=0). panel_cmp p4j-r7c -> p4j-bf, policies 7-12, threads 1 and 4: ALL SAME, 360 cases. Differential (fdiff7:
diffgen 0-399, vgen, oos, own6, own7, host; policies 7-12; ENC 1 4, DEC 1 4): 604 inputs, 3,624 cases, 0 bad; the same
with the BF_CHECK binary: 0 bad; BF_CHECK over R6FIX's sets and xgen: 431 inputs, 0 bad. gtdiff: 446 ok. vab_bf (new,
counts and column against the base sorter, T 1-16): 149,840 checks PASS; ASan+UBSan 9,012, TSan 6,008 PASS. EN's
vab_r7.sh: PASS. BF_CHECK CLI under ASan+UBSan (90 cases) and TSan at 4T (18 cases): same, no report. equiv: 15,549,277
/ 7,005,801 / 26,335,271. damage: 37,878 refused, walk 22,401, damage_rows 0 accepted. model/test.sh 13/13. suite,
ttest (transform_big), build.sh heap (trial_heap 1, 2, 4 threads, exheap): pass. trial_heap peaks against the base's:
encoder peaks differing 0 (no heap term). pjtest_links 24 PASS. Rebuilt CLI: TEXT IDENTICAL to bench/bin/p4j-bf.
panel_builds -scalar/-x86/-x86-scalar: ALL SAME, 180. fncmp: 26 decoder functions same; changed code only in
b4_forward_col, sort_bytes, encode_segment, pjm_enc_tx, enc_task, encode_after_trial (others: page distances or
padding). R7 review tests (guard, sa, sabig, ring, fuzz): PASS.

**Numbers.** bench.py 1T, BENCH_REPS=3, A/A arm, four sessions (two per order; `bench/rows-p4j-bf.tsv`): lite encode
cycles bf/r7c -0.77% (A/A +1.05%), +0.63% (-0.32%), -5.50% (+0.19%), -1.28% (+0.19%); fast +0.11% (-0.76%), -0.88%
(-0.91%), +3.93% (-2.90%), -0.10% (-1.16%); encode instructions +0.03 to +0.09%; sizes equal. Load1 3.2-30. Expected
from the model stage: lite about -1.5%, fast about -1.1%. Verdict: unproven (noise as large as the effect). pw.py 4T,
two sessions: lite +0.20 / +0.61%, mix +3.80 / +2.05%, fast -1.51 / -1.86%, all inside the A/A (-4.6..+0.7%).
Memory (peaks.py, max of 3): 1T encoder cells -496..+560 KiB, preset maxima +16..+48 KiB (text pages: __text +13,440 B);
4T bimodal 1.1 MiB swings in both binaries; 1T decoder +16 KiB on 174 cells. Stack: encode_after_trial +7,216 B,
sort_bytes +1,968 B. Full report: `$O/lanes/BF.md` (O = the native-perf-20261217 review folder).
[CLAUDE 2026-12-27 (lane R10) note, the section otherwise unchanged: "sort_bytes +1,968 B" holds for the build in which
sort_bytes is inlined into its caller only (R8-verify-frames; lanes/R8.md finding 2); R9-verify-review N3.]

## Lane EL, 2026-12-26 (round 8): the encoder's own run loop for lite and mix (same frames)

CLAUDE 2026-12-26 (lane EL). Branch `claude/p4j-el` (local, not pushed), start `claude/p4j-r7c` (ef762266). Report with
all tables: `native-perf-20261217/lanes/EL.md`; plan/ROUND8.md lane EL; DESIGN.md 7.8. Bench binary `bench/bin/p4j-el`
(`CLI_NAMES=el sh build.sh cli`; sha256 89da6e96...), arms `bench/codecs.d/p4j-el.json` (p4j-el-runs .. -auto and the
A/A copy p4j-el-aa-*). Same frames as p4j-r7c for every policy and thread count.

**What changed** (model/pjm.c, block "THE ENCODER'S OWN RUN LOOP"; 384 lines added, none removed): `seg_run_enc()` with
`enc_head_lean()`, `enc_len_bit()`, `enc_direct_bit()` and the coder helpers `enc_code_l()`, `enc_bit_l()`,
`enc_room_l()` on a new local struct EncL; `seg_encode()` calls it after seg_begin() for lite and mix. The coder state
lives in locals, the final-map knots are read as one 32-bit word, the head bit comes from the shifted code word, the
first exponent step is coded before the step loop, lite runs only its own statements, mix keeps its recency list in one
word. Fast's path (lane Q's recency state carried down the walk from a 2 KiB spread table on the stack) is built only
with `-DPJM_EL_FAST=1`: the step-1 gate failed for fast (below), so by default fast, strong, every decoder and every
other function compile to p4j-r7c's instructions. The PJ_STATS build, PJM_ENC_LAG 0 and `-DPJM_EL_OFF` keep seg_run()
for every preset. Switches (A/B arms; defaults are the measured choices): PJM_EL_FAST, PJM_EL_LITE, PJM_EL_STEP0,
PJM_EL_T0T, PJM_EL_PACK, PJM_EL_HEAD_CALL, PJM_EL_MAXD (test builds; at most LEAN_MAXD, a static assertion). No struct
field added; nothing on section 4's "must not touch" list edited.

**Numbers.** Model encode alone (elcyc, the 33 block-sorted strings, 5 alternated rounds x 3 repetitions, A/A arm, load1
3.2-4.4, `probes-el/logs/gate-q2/`): lite -3.88% cycles (A/A +0.01%; instructions 193.6 -> 185.1 per byte), mix -2.78%
(A/A +0.15%; 310.3 -> 298.2), fast with PJM_EL_FAST=1 -1.23% (A/A +0.11%; 420.4 -> 395.7): **step-1 gate (fast -3%
beyond A/A) failed**, fast stays on seg_run(). Whole encode, two 1T bench.py sessions (30 files, BENCH_REPS=3, opposite
arm orders, A/A arm last, load1 2.8-5.0 per file), encode cycles against p4j-r7c (A/A in brackets):

| preset | session 1 | session 2 | bar |
|---|---|---|---|
| lite | -1.89% (-0.42%) | -1.37% (+0.40%) | -1.5%: met in session 1 only (mean -1.63%) |
| mix | -1.12% (+0.09%) | -1.25% (+0.12%) | -1.0%: met |
| fast | -0.41% (-1.52%) | +0.66% (+0.26%) | -1.5%: not met (fast's code is the base's) |
| runs / strong / auto | -0.08 / -0.59 / -0.65% | -0.21 / -0.10 / +0.12% | no slower (same code but auto's lite/mix share) |

Decode: every decoder is p4j-r7c's machine code; the sessions' decode changes (-0.84% .. +0.42%) are inside their A/A
(-0.90% .. +0.29%). F2 (fast 4T) not run: fast is unchanged. Memory: work area unchanged (no allocation changed;
enc_mix's stack frame +16 bytes, enc_lite's -16). Peaks (lane M1's mem.py; `logs/final-encpeaks*.tsv`,
`final-decpeaks-aa.tsv`): peak footprint per file unchanged (its page-step distribution against p4j-r7c is the A/A
arm's), but **ru_maxrss is one 16 KiB page higher on many cells**: encoder 1T lite/mix 28 of 60 cells +1 page (A/A 6 of
60), decoder 1T policies 7-12 95 of 180 (A/A 18); preset maxima: encoder 1T unchanged, 4T lite +80 KiB, mix and auto +16
KiB (4T without A/A); decoder 1T lite and mix +16 KiB (mix's A/A also +16). A clean, shared image page, not work area:
the 448 bytes of new text move __TEXT,__const so that SQ_KNOT (90 bytes, copied by every model's set-up, encoder and
decoder) now straddles a 16 KiB page boundary (0x100053fd4-0x10005402e; in p4j-r7c it ended at 0x100053e6e, inside the
page of PJM_TB's tail). Layout depends on every lane's text, so the integrator should re-measure after the merge; a
layout-proof fix (place SQ_KNOT where it shares PJM_TB's page) is outside this lane's section-4 list.

**Proofs** (on p4j-el-s1, whose enc_lite and enc_mix are the final binary's instructions, `logs/final-fncmp-vs-s1.txt`,
and which also ran fast's lean path; logs `probes-el/logs/s1-*`): fncmp of every function against p4j-r7c (final: only
enc_lite and enc_mix differ, 142 same); panel_cmp policies 7-12 at threads 1, 2, 4, 8, 16: ALL SAME, 900 cases;
panel_builds -scalar / -x86 / -x86-scalar: ALL SAME, 180 cases; differentials diffgen 0-399 + vgen 28, policies 7-12,
threads 1 and 4: 428 inputs, 0 failing; R6FIX sets / xgen / hostgen at policies 8 9 10 12 (7 and 11: encoder code
identical to the base), threads 1 and 4: 449 inputs (tune 186, held 74, oos 51, ho 65, xgen 55, hostgen 18), 3,592 rows,
0 failing; lane EL's own stream compare (elcyc, lite/mix/fast/strong, 33 strings plus 40 generated skewed inputs, normal
and PJM_EL_MAXD=9 builds so deep trees take seg_run()): 0 differing of 73; `build.sh equiv` pinned totals 15,549,277 /
7,005,801 / 26,335,271; `build.sh damage` 37,878 refused, walk 22,401, damage_rows 0 accepted; model/test.sh 13/13 PASS;
suite, ttest, heap/trial_heap rc 0; review tests (guard, sa, sabig, ring, fuzz default/compact/ts/lanes/big) PASS; TSan
on the encoder at 2, 4, 8 threads: 21 cases, 0 warnings; walk1 rc 0.

| file | status |
|---|---|
| `model/pjm.c` | changed: seg_run_enc() and its helpers (new), seg_encode() dispatch |
| `model/DESIGN.md` | section 7.8 |
| `probes-el/` (new) | elcyc.c, mkel.sh, elab.py, quietab.sh (encoder cycles, A/A); elcount.c, fit.py, takeout.py, prof12.py (step 0); deepgen.py, elmaxd.c (tree depths); proofs_el.sh, eldiff.py, tsan_el.sh, fncmp_el.sh, peaks_el.sh (proofs); chain_el.sh (bench sessions); logs/ |
| `CHANGES.md`, `README.md` | this section; README "Lane EL" |

## Lane TF, 2026-12-26 (round 8): frame work outside the sort and the model, one thread; step 0 NO-GO (no codec change)

CLAUDE 2026-12-26 (lane TF): plan/ROUND8.md section 3 "Lane TF". Deliverable 1, the 30-file lite and fast one-thread
stage table at p4j-r7c (the -DP4J_PROF build of prof.h, two sessions, load1 1.7-3.4), is done; full report lanes/TF.md
in the review folder, rows and summaries in `probes-tf/logs/stages-r7c*.tsv|.sum`. Lite, 30 files, 87.89 c/B: sort
43.81, model 37.94, shell 1.04, prefilter 2.87, lite's guard (frame stage) 0.60, trialrun 0.64, trialsort 0.59, CRC
0.24, trial 0.13, exact trial 0.013, copy trial 0.007 c/B. Fast, 118.53 c/B: sort 46.02, model 67.35, prefilter 2.90,
trials 0.86 c/B.

The gate (trials + exact trial + copy trial + prefilter + alloc/faults at least 6% of lite's encode) was not met: these
stages are 4.84% (4.58% in session 2) of lite, 5.2-5.6% even with every page fault of the process added at 550 ns.
Upper bounds of the four candidates on lite's 30-file encode: (a) fused-column trial sorts 0.07%, (b) shared sorts
about 0 (no two candidates sort the same input), (c) the prefilter's literal loop 0.3-0.65% at -10..-20% of a loop
that runs near 5 IPC, (d) fresh trial pages 0.01%. So nothing in the codec changed: frame.c, copy.h, sort.c, model/
untouched; frames and machine code identical to p4j-r7c by construction.

Proofs: bench/bin/p4j-tf, built at this commit with build.sh cli's flags, has __text, __const and __cstring identical
to p4j-r7c (the same build named p4j-r7c is byte-identical to it); panel_cmp p4j-r7c -> p4j-tf, policies 7-12, threads
1 and 4: ALL SAME, 360 cases (`probes-tf/logs/panel_cmp.log`); bench rows bench/rows-p4j-tf.tsv (one 1T session at load
1.6-5.4, bytes identical for all six presets; its cycles are load, A/A 4-9%). The other base proofs compile sources
identical to ef762266 and are R7C's.

| file | status |
|---|---|
| `probes-tf/` (new) | mk.sh (the bench command line as build.sh cli, extra flags allowed), stages.py (stage table runner), stsum.py (summary); logs |
| `CHANGES.md` | this section |
| everything else | unchanged |

[CLAUDE 2026-12-26 (lane R8): folded in from `claude/p4j-tf` d9874747 at integration; recorded, not merged (step-0 NO-GO,
no codec file changed). The files this section names (probes-tf/ and its logs) are on that branch only.]

## Lane DC, 2026-12-26 (round 8): the fast decoder's coder in registers on the fused-links path (same frames)

CLAUDE 2026-12-26 (lane DC). Branch `claude/p4j-dc` (local, not pushed), start `claude/p4j-r7c` (ef762266). Report
with all tables: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/DC.md`. Same frames: every
encoder function compiles to the same machine code as bench/bin/p4j-r7c (143 of 146 functions identical; the three
that differ are dec_fast, dec_fast_lp and dec_fast_lc).

**Step 0 (read).** In p4j-r7c the fast links decoders (dec_fast_lp, dec_fast_lc) kept the arithmetic coder's lo, hi and
code in the stack SegL: 2 loads and 1 store on the coder's chain at every head level and every length step. Cause:
links_slow_g() calls links_seek(&one) for fast and strong (not inlined), so the SegL's address escapes. The column
decoder (dec_fast) and lite/mix's links decoders keep the coder in registers. Model decoder alone (probes-dc/pjlcyc.c,
fast, the 12 fused panel strings): links path +2.3% cycles over the column path for +0.9% instructions.

**Step 1 (pjm.c, decoder only).**
- PJM_LK_HOT(preset) now includes fast (was lite and mix): the slow path's state comes back by value (links_slow() ->
  links_set()) and nothing takes the SegL's address, so the coder stays in registers (brief items a and b: the coder in
  locals is what w4 gives; the explicit copies, candidates PJM_DEC_CLOC 1 and 2, measured slower and were dropped).
  Strong keeps w1. PJM_LK_HOT is now overridable (-D).
- PJM_DEC_RSEL(preset) (new, fast): the decoder's recency-list update in the encoder's branch-free form (lane J's),
  lane DR's candidate.
- Model decoder alone, paired in-process A/B in both orders (probes-dc/pjlpair.c, 12 fused strings, load1 6-18):
  links path hot -2.7 / -2.5%, RSEL -0.9 / -1.2%, both -3.2 / -3.1% (A/A -0.2 / -0.2%); column path RSEL -1.9 / -1.1%.
  Proofs at the step commit: fncmp of every function against p4j-r7c; panel_cmp policies 10 and 12, threads 1 and 4,
  ALL SAME 120 cases (probes-dc/logs/s1-panel_cmp-fast-auto.log). The full proof set runs at the lane's final commit.

| file | change |
|---|---|
| `model/pjm.c` | PJM_LK_HOT includes fast, overridable; PJM_DEC_RSEL (new) and its branch-free update in seg_run() |
| `probes-dc/` (new) | pjlcyc.c + mk.sh + dccyc.py (model decoder, column vs links, alternated), pjlpair.c + mkpair.sh (paired in-process A/B), pjm_candidates.c (the candidates' source: PJM_DEC_CLOC, PJM_LK_VAL, PJM_DEC_RNB, PJM_DEC_LIKELY), logs |
| `CHANGES.md`, `README.md` | this section; README "Lane DC" |

**Step 2 and FILL8 (no codec change).** The likely-child walk (brief step 2; only the child the decision's own p
favours is predicted during the decision, the other after a miss; Roth and Sohi, HPCA 2001; p from Mahoney 2005's
adaptive probability map): +33% cycles for -10.9% instructions, +6.4% gated to confident decisions: dropped, source in
probes-dc/pjm_likely.c. PJM_DEC_FILL8 for fast: the two orders did not agree on the repeat: not kept.

**Result.** Whole codec, fast 1T decode, development min of 7 (load1 3-4, A/A +0.26%): -1.44% on the 29 files
(123.21 -> 121.43 c/B), -2.69% on the 12 fused files, webster -2.87%. The bar of F1-29 (-3.0%, 120.84 c/B in both
sessions) is **not met**: the two bench.py sessions (load1 3-4.5) read 127.18 and 126.87 c/B (-0.11 / -0.50%, A/A
+0.84 / -0.07%); pw 1T fast decode on 29 files -0.49% (A/A -0.24%), still +1.49% over c18. Lite, mix and strong
decoders and every encoder function: the same machine code.

## Lane R8, 2026-12-26: round-8 integration (IL, BF, EL, DC merged; RX and TF recorded; same frames)

CLAUDE 2026-12-26 (lane R8): plan/ROUND8.md section 5. Report lanes/R8.md, probes and logs in probes-r8/.

**Base and merges.** Base `claude/p4j-r7c` ef762266. Merged in plan order with one merge commit each: IL 21e458ec,
BF 6be051b5, EL 448baf5b, DC 2a4dd824. Only CHANGES.md, README.md and model/DESIGN.md conflicted, and both sides were
kept. RX (claude/p4j-rx 4528ab14) and TF (claude/p4j-tf d9874747) stopped at step 0 with no codec change. Their
sections above are folded in; their probes stay on their branches.

1. **Merges checked.**
   - Every lane file's hunk bodies in the merges equal the lane's own diff (probes-r8/hunkcmp.sh).
   - Each merge changed exactly its lane's functions (probes-r8/fnsteps.sh with probes-r7/fncmp_np.py):
     - +IL: 4 functions;
     - +BF: 9;
     - +EL: enc_lite and enc_mix (every dec_* the same);
     - +DC: dec_fast, dec_fast_lc and dec_fast_lp (every enc_* and encode_segment the same).
   - Base to merge: the union, 17 functions.
   - [CLAUDE 2026-12-27 (lane R9): R8-verify-review nit N1. fncmp_np.py drops alignment padding; a plain comparison
     finds 5 more functions with layout-only changes: links_seek, links_slow, rule_place (padding),
     kolmo_krans_compress_lim (literal-load order), classify_range (same instructions, other order).]
2. **sort.c: bf_emit_counted() out of line** (was INLINE; a94e7a65). This is lane BF's open option, taken for decision
   8.
   - The merge build raised ru_maxrss on all 180 encoder cells by +16..96 KiB against the base rebuilt the same day,
     with 1T preset maxima +48..64 KiB. These are image pages: __text was +19.0 KiB.
   - Out of line: __text +12.3 KiB, 1T encoder preset maxima +16 KiB, decoder -16..+16 KiB (min of 3 runs).
   - Speed against the merge build was within 0.3% and the A/A in both 1T sessions (encode lite +0.04%, mix -0.29%,
     fast +0.14%) and at 4T.
   - Two other layout attempts did not help more: PJM_TB aligned to 8 KiB, and that with noinline.
3. **Stacking.** No stack is worse than its best single lane by 0.3% or more, so all are kept. One thread, base ->
   p4j-r8 (final text), two sessions, A/A arm, encode / decode c/B:
   - lite 88.17 / 68.94 -> 85.47 / 68.95;
   - mix 104.73 / 91.76 -> 101.62 / 91.57;
   - fast 118.64 / 120.44 -> 117.32 / 118.29.

   Same bytes. Four threads: encode lite -2.06%, mix -1.67%, fast 0.00%; decode fast -0.27%.
   [CLAUDE 2026-12-27 (lane R9): R8-measure's quiet sessions (lanes/R8-measure.md findings 1-3) read fast 1T decode
   -1.49% (not -1.79%; also -1.49% on 29 files), 4T lite encode -1.50% (not -2.06%), and F2-30 encode as a tie with
   codec 18 (-0.47% / -0.23%), not a win.]
4. **Section 1 bars: none reached.**
   - F1-29: encode 121.12 against 118.33 c/B; decode 122.29 against 120.84, a tie with c18 at +0.39%.
   - F2-30 encode: 4T fast 0.00% against the base, -1.63% needed.
   - F4 lite: 85.47 against 77.03 c/B.
   - F1-30, F4's decode and mix vs c18 stay won.
5. **Proofs** on a799dd38 and bench/bin/p4j-r8 (sha256 ddec95cb...), all passing:
   - panel_cmp ALL SAME 1,080 at threads 1-16, and 360 for each stage;
   - verify-r7f differential: 604 + 431 inputs, 0 failing;
   - gtdiff 0 FAIL;
   - TSan at 4/8/16 threads, 0 warnings;
   - IL vab / IL_CHECK, kn, BF_CHECK (panel and differential sets) and vab_bf;
   - EL streams: 0 of 73 differing;
   - DC links, lcpanel, linkdiff, walkdiff and deep tree;
   - equiv pinned totals 15,549,277 / 7,005,801 / 26,335,271;
   - damage: 37,878 + 22,401 refused, 0 accepted;
   - heap, suite, ttest, walk1, model 13/13;
   - cli byte-identical to the bench binary;
   - panel_builds 180 SAME;
   - the R7 review tests.

   No lane adds heap (O1 unchanged).
6. **Headlines on the integrated tree** (the lanes' own harnesses): IL sort -2.49%; BF lite -1.415 c/B; EL lite -4.13%
   and mix -2.94%; DC fast 1T decode on 29 files -1.87%. Every A/A is at or under 0.24%.
7. **Peaks (decision 8, open).** 1T preset maxima are still +16 KiB (one image page) on the encoder and up to +16 KiB on
   the decoder. Cells: encoder -32..+48 KiB, decoder -16..+64 KiB. Every per-file rise is listed in lanes/R8.md
   section 6. At 4T the base's own run-to-run spread (decoder p90 128 KiB) is larger than the changes.
8. **R7C-verify nits** (a799dd38): N1 in README "Round 7 merged", N2 in "Lane R7C" item 4, and N3 in the
   PJM_DEC_ALIGN comment, "Lane R7C" and lanes/R7C.md.

Development rows, not timing. The quiet session R8-measure follows this lane.

## Lane BW, 2026-12-26 (round 9): work-conserving thread shares and the CRC on a spare thread; step 0 NO-GO (no codec change)

CLAUDE 2026-12-26 (lane BW): plan/ROUND9.md section 3 "Lane BW". The idea: at four threads, a two-block fast or mix
frame gives each block threads / 2 workers (j_inner()); when one block finishes, its threads idle until the other ends
(devstral: thread 0 "other" 106.3 ms in R8-measure 6.2). Step 1 was to let the later block claim the released threads
just before its model (col_enc()'s thread count), step 1b to start the CRC thread on a thread the model leaves idle.
Step 0 gate: at least 60 ms of the tail is block 1's model that extra workers could take, or model tail plus CRC
overlap at least 40 ms. Nothing in the codec changed (frame.c, sort.c, model/ identical to claude/p4j-r8 8e55f739;
frames identical by construction). Full numbers: lanes/BW.md in the review folder.

Measured (probes-bw/tlbw.sh = probes-r8m/tl8.sh; 4T, base sources, load1 1.2-1.8, final-session lock held
18:19:58-18:23:54Z; analysis probes-bw/blk.py, sim.py, crc30.py; logs in probes-bw/logs/):
- devstral (the only multi-block frame of the 30 files at fast and mix: lane L's rule cuts only inputs above 32 MiB
  of at least 5.5 bits per byte; webster and akiyo stay one block) is cut into two blocks of four PJM segments each.
  Fast, 3 runs: block 1's sort ends 67-71 ms after block 0's (mix 60-69), so block 1 enters its model (col_enc()) at 431-464 ms,
  while block 0 is still in its own model until 725-754 ms. When block 0 ends, block 1 has started all four of its
  segment tasks; its tail (102-105 ms fast, 89-100 ms mix) is two running segment tasks of about 200 ms each.
- So a claim at col_enc() finds an empty pool: the step-1 design gains 0.0 ms in all six devstral runs (sim.py
  replays the measured segment tasks; its "share" schedule reproduces the measured end within 0.1 ms). The tail is
  not a sort (the brief's stop case) but it is just as unreachable from frame.c: a segment task cannot be split, and
  the model's task queue (pjm_enc_tx(), kolmo_par_for()) is not this lane's code.
- The CRC: 17.8 ms on thread 0 over all 30 files at 4T (fast, one run); 5.5 ms of it in the 22 files where rule 1b
  applies (one block whose model uses min(K, inner) < inner workers), 3.4 ms on devstral (where a finished block's
  worker could take it). At most about 9 ms in total (0.2% of the 4.3 s sum), under the 0.6% noise bar and far
  below the 40 ms gate, so step 1b is not built either.
- Facts for a later round (they need pjm.c, which only lane HW may edit this round): one segment queue shared by both
  blocks would gain 11-18 ms on devstral; longest-first segment order (Graham, "Bounds on multiprocessing timing
  anomalies", SIAM J. Appl. Math. 17(2), 1969: LPT, with oracle durations) 35-47 ms on devstral, 18-23 ms on webster,
  0-6 ms on akiyo. Webster's eight 4T segment tasks take 34-75 ms: their costs differ by 2x, so a cost estimate known
  before the model could order them.

[CLAUDE 2026-12-27 (lane R9): folded in from `claude/p4j-bw` 849ca37d at integration; recorded, not merged (step-0 NO-GO,
no codec file changed; bench/bin/p4j-bw has text identical to p4j-r8). The files this section names (probes-bw/) are on
that branch only.]

## Lane IK, 2026-12-26 (round 9): integer levels with more than 2^18 classes, counters inside the suffix array; step 1 lost, exact ceiling below the gate: STOPPED (no codec change)

CLAUDE 2026-12-26 (lane IK): plan/ROUND9.md "Lane IK". Base claude/p4j-r8 8e55f739. Step 0 (fold and pos ceilings,
probes-ik/ceil.py) said GO (-0.98 / -0.71 ns/B six-file mean against a 0.4 ns/B gate). Step 1 was implemented in full
(names relabelled to bucket start/end, the bucket counter in bits 26-29 of the bucket's head/tail slot, big buckets
first in 7 four-bit digits beside the counter, then in a side array; one-thread compaction from the tail counters;
team compaction through rewritten cursors and pcomp(); counter-free final seeding; IK_CHECK shadow of the old path) and
was correct where checked, but the level-1 gate set (seed, ind_L, ind_S, fseed, find_L, find_S) of the five
large-alphabet files went from 2.77-2.80 to 4.62 (+65%, digits) and 3.51-3.63 (+26..+30%, side array) ns/B. An EXACT
free-cursor ceiling (probes-ik/ceil_exact.py: every insertion's slot recorded untimed, then induce()'s sweeps with the
slots read sequentially; same writes, same suffix array, no cursor array) gives only -10.5% (2.77 -> 2.48; about
-0.24 ns/B six-file mean): no cursor representation can reach the lane's -20%, and the step-0 ceilings were optimistic
because they folded the insertions (and with them the order array's write misses), not only the counters. A staged
prefetch of the old cursors loses too (+11%). The lane stops; sort.c, frame.c and model/ are unchanged (frames
identical by construction). Per ROUND9.md the successor lane IP takes the slot in the same worktree. Literature: Nong,
Zhang and Chan, "Two efficient algorithms for linear time suffix array construction", IEEE Trans. Computers 60(10),
2011 (induced sorting); Nong, "Practical linear-time O(1)-workspace suffix sorting for constant alphabets", ACM TOIS
31(3), 2013 (SACA-K: the relabelling to bucket positions and counters kept in the array; its counter representation was
not used). Full numbers: lanes/IK.md in the review folder.

| file | status |
|---|---|
| `probes-ik/` (new) | ceil.py, ceil_exact.py (ceilings), build.sh (stage_ik0/aa/f/p/x, stage_ik, vab*), ikcov.c/.sh (coverage), five.txt, ik_step1.patch (the step-1 sort.c, not in any binary), logs/ |
| `CHANGES.md` | this section |
| everything else | unchanged |

## Lane IP, 2026-12-26 (round 9, IK's successor): integer inductions on the block's team at 4T; step 0 GO, step 1 lost: STOPPED (no codec change)

CLAUDE 2026-12-26 (lane IP): plan/ROUND9.md "Successor IP", started in lane IK's worktree after IK stopped. Base
claude/p4j-r8 8e55f739. Step 0 (probes-ip/ip0.*: every insertion of the integer levels that have a team, 12 large
files block by block as fast splits them at 4T): 93.3% of the insertions land beyond the window of 16 Ki slots they are
made in and come from slots filled before it (90.1% at 32 Ki, 85.9% at 64 Ki; webster 97-99%, akiyo 52-80%): GO.
Step 1 (probes-ip/ip_step1.patch, not in any binary): pind_ids()/pind_ids_job(), fixed windows; phase 1 on all threads
(words and buckets of the window's entries, far entries listed by the owner of their bucket's class range), phase 1b on
thread 0 (near entries and slots filled inside the window, in scan order; insertions whose cursor has left the window
deferred), phase 2 on all threads (each owner's insertions merged by rank); the window arrays in lane K's buffer
(Par.cw), b4_sort_par_heap() unchanged; a second version with its own spin barrier and a near test on the class heads
(no cursor read in phase 1). Same suffix arrays where checked (vab 4T, tiny build 3T). But the team version does about
3.4 times the sequential sweep's CPU work (webster, 32 MiB, team of 4: 375 ms of thread time against about 109 ms on
thread 0 alone; probes-ip/iptm.*): every insertion's word and bucket move between cores. Development timings of the
whole sort (vab time, 32 MiB, nice -n 10): webster 4T +9.7%, 2T +14.8%; first version +16.7..+21.4%. With teams of 2
(webster, akiyo, devstral at fast 4T) it cannot win; with teams of 4 at most about 15% of those levels with free
barriers. The lane stops; sort.c, frame.c and model/ are unchanged (frames identical by construction). Literature:
Nong, Zhang and Chan, IEEE Trans. Computers 60(10), 2011 (induced sorting); Labeit, Shun and Blelloch, "Parallel
lightweight wavelet tree, suffix array and FM-index construction", J. Discrete Algorithms 43, 2017 (block-wise
parallel induction with deferred writes); Rogers and Pingali, "Process decomposition through locality of reference",
PLDI 1989 (writes partitioned by owner). Full numbers: lanes/IK.md in the review folder (IK and IP share it).

| file | status |
|---|---|
| `probes-ip/` (new) | ip0.py/.c/.sh (step 0), ip_step1.patch (step 1 sort.c), iptm.py/.c/.sh (phase timer, on the patched tree), build.sh, ok.sh (lock check), ipgen.c (adversarial integer levels; never built or run), two.txt, logs/ |
| `CHANGES.md` | this section |
| everything else | unchanged |

[CLAUDE 2026-12-27 (lane R9): lanes IK and IP folded in from `claude/p4j-ik` 48f56206 at integration; recorded, not merged
(both stopped at their step-1 speed gates; sort.c, frame.c and model/ are identical to p4j-r8, so no codec file changed).
The files these sections name (probes-ik/ with ik_step1.patch, probes-ip/ with ip_step1.patch) are on that branch only.]

## Lane HW, 2026-12-26 (round 9): the fast column decoder's own head walk (same frames)

CLAUDE 2026-12-26 (lane HW). Branch `claude/p4j-hw` (local, not pushed), start `claude/p4j-r8` (8e55f739). Report with
all tables: `Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/HW.md`. Same frames: every
function except dec_fast compiles to the same machine code as bench/bin/p4j-r8 (probes-r7/fncmp_np.py: 150 of 151
same; lite, mix, dec_fast_lp/lc, strong and every encoder unchanged).
[CLAUDE 2026-12-27 (lane R10) note: superseded by "Part A, step 2" below: the links decoders take hw_walk_fast() too, so
3 of 151 functions differ (dec_fast, dec_fast_lp, dec_fast_lc), as R9.md's fncmp shows; R9-verify-review N2.]

**Part A (model/pjm.c, kept).** `hw_walk_fast()`: lean_walk() for fast's column decoder (dec == 1) with three changes
to how the loop holds its values (switches PJM_HW_G, PJM_HW_CLAMP, PJM_HW_P1; PJM_HW_WALK 0 restores p4j-r8's code):
the grandchildren as one 32-bit load per child and one select after the decision, the stretch clamp as two selects,
the interpolation's sum formed during the multiply. Static: the hot loop 221 -> 213 instructions, 34 -> 26 stack
accesses, 22 -> 20 mov. lean_walk() takes a new `dec` argument (its one call in seg_run() passes it). Gate (pjlpair,
fast model decoder alone, 33 block-sorted strings, 5 rounds, both orders, A/A arm, load1 3.1-3.6, probes-hw/logs/gateA-GCP1*):

| mode | fwd (B = HW) | rev (A = HW) | effect (fwd - rev) / 2 | A/A | instructions/B |
|---|---:|---:|---:|---:|---|
| t (column) | -1.95% | +1.45% | **-1.70%** (medians -1.81%) | +0.20% | 598.2 -> 580.7 |
| p (plain links) | +1.07% | -0.50% | +0.79% | +0.01% | 609.2 -> 591.8 |
| c (compact links) | +0.78% | +0.03% | +0.38% | +0.13% | 612.0 -> 594.6 |

So the walk is taken by the column decoder only; dec_fast_lp/lc keep p4j-r8's machine code. Dropped switches (four
strings, column mode, both orders): PJM_HW_TB one base for the four tables +0.8%, PJM_HW_KP final-map address from
Model +1.4%, PJM_HW_U recency state recomputed -0.2% alone but +5.5% with G (U spilled), PJM_HW_DOT +0.2% (code kept
under the switches, default 0).

**Part B (not kept).** Fast's run writer without memset (PJM_HW_RUN 1: one 8-byte store then a loop; 2: lite's FILL8
loop) and len_bit_dec() (decoder-only len_bit(), knots as one 32-bit word): on top of part A, pjlpair t on devstral
b0/b1, bf16, hubble, parquet, 5 rounds, both orders (A/A +0.15%): FILL8 -0.07%, len_bit_dec +3.0%, both +3.3%
(before part A, load 4-5: RUN 1 +1.0%). Gate -1.0%: NO-GO; the code is in probes-hw/partb-pjm.patch.

**Part C (not kept).** b4_inverse() building column links without the starts above 2^24 rows (bins minus starts[c])
and walking them in lane D1's mode 4: probes-hw/walkab_hw.c on devstral's two halves, 21 pairs, load1 2.1-2.5: walk
1T -0.01% / -0.35% (min), +0.5% / +6.1% (median); 4T -2.5% / -5.5% (min). Gate walk -5% at one thread: NO-GO; the
code is in probes-hw/partc-inverse.patch.

| file | change |
|---|---|
| `model/pjm.c` | hw_walk_fast() and its helpers (hw_pred_fast, hw_update_fast, hw_sq, hw_rc, hw_t90, hw_kids, hw_st, hw_tb16), switches PJM_HW_*, lean_walk(... dec ...) |
| `model/DESIGN.md` | section 7.10 |
| `probes-hw/` (new) | mkvar.sh (candidate + pair builds), mkpair_hw.sh, gate.sh, gateb.sh, hotloop.py / loopstat.py (static loop counts), stage0_hw.sh, mkprof_hw.sh, walkab_hw.c, partc.sh, the part B/C patches, logs |
| `CHANGES.md` | this section |

**Part A, step 2 (model/pjm.c, kept): the links decoders' own switch set.** hw_walk_fast() takes `lk` (0 column, 1
links) and each switch is chosen per decoder (HW_ON(); PJM_HW_LK 1 = dec_fast_lp/lc take it). For the links decoders:
U (the recency state recomputed after the decision), DOT and CLAMP; their hot loop 225 -> 169 instructions, 30 -> 19
stack accesses, 26 -> 19 mov. pjlpair against step 1 (part A as committed), 33 strings, 5 rounds, both orders, load1
1.2-1.7 (probes-hw/logs/gateLK-UDC*, gateRT*):

| mode | fwd | rev | effect | A/A |
|---|---:|---:|---:|---:|
| p (plain links) | -1.33% | +2.12% | **-1.73%** | -0.21% |
| c (compact links) | -1.48% | +1.34% | **-1.41%** | +0.21% |
| t (column; the refactor alone) | +0.30% | +0.17% | +0.07% (noise) | -0.49% |

Screens (4 fused strings, p mode, 3 rounds): U -0.8 / -1.1%, U+CLAMP -1.1%, U+DOT+CLAMP -1.3 / -1.4%, U+DOT+CLAMP+P1
+2.2%, G +0.7%, TB 0.0%, KP +0.2%. Machine code: dec_fast, dec_fast_lp and dec_fast_lc differ from p4j-r8, the other
148 functions are the same (lite, mix, strong decoders and every encoder).

**Bench (lane HW's two FINAL 1T bench.py sessions, opposite orders, A/A arm p4j-hw-aa, c18 in-session, load1 1.4-1.6;
rows `bench/rows-p4j-hw.tsv`).** Fast 1T decode, 29 files: p4j-r8 122.25 / 122.30 -> p4j-hw **120.53 / 120.57 c/B**
(-1.41% / -1.41%; A/A arm 120.57 / 120.65), c18 121.85 / 121.82: **-1.08% / -1.03% against c18** (bar 121.11 met in
both, stretch 120.84 met in both). 30 files -1.40 / -1.41%; webster -0.97 / -1.19%; fused 12 -0.91 / -1.18%; column
17 -2.11 / -1.74%; encode -0.07 / 0.00%. pw.py walls: 1T 29-file decode 7.21 -> 7.11 / 7.10 s (c18 7.20); 4T F2-30
decode 3.67 / 3.69 -> 3.63 / 3.62 s against c18 3.82 / 3.79 (stays won). Decoder peaks: one 16 KiB page above
p4j-r8 on 24 of 30 files at 1T (panel maximum +16 KiB); partly the binary's name (ld64's ad-hoc signature), partly
not explained (lanes/HW.md, "Memory"). Binary `bench/bin/p4j-hw` sha256 d0139c4b...1b87.

**Proofs (ROUND9.md 3.0 at f572b1e2, probes-hw/proofs_hw.sh under proof-suite.lock, 2026-12-26T20:07:52Z to
2026-12-27T00:16:47Z; logs probes-hw/logs/proofs/).** All pass: panel_cmp ALL SAME 360; equiv pinned totals
15,549,277 / 7,005,801 / 26,335,271; suite, ttest, heap; damage 37,878 + 22,401 refused, 0 accepted; model 13/13 and
tables; cli TEXT IDENTICAL to bench/bin/p4j-hw; panel_builds ALL SAME 180; fncmp 151 functions, 3 differ (dec_fast,
dec_fast_lp, dec_fast_lc); gtdiff 446 ok; fd-sets 3,624 same (604 inputs); fd-r6fix 2,586 same (431 inputs); pjtest_links
12/12; lcpanel 62 blocks same; linkdiff 2,304 blocks, 0 differ; walkdiff 1,813 cases, 0 fails; BF_CHECK 300 cases; R7
review guard, ring, encheap, fuzz (5 variants). Three steps failed in the harness at the 8e55f739 base tree, not in HW's
code: dc-deep (probes-dc/deeppatch.py's block occurs twice since lane BF's depths_from_counts()) and review sa / sabig
(verify-r7-review/verify.sh does not rename BF's b4_forward_col_counted, so the link fails). Round 8 ran them with
ef762266 as base; probes-hw/proofs_ef_hw.sh does the same: deep 12/12 runs on the deep path, columns exact; sa_en quick
17,158 sorts and big 3 sorts, 0 failures. Both scripts need a fix for R8+ base trees (integrator).

## Lane DQ, 2026-12-26 (round 9): measured facts for owner decisions 1, 9, 10 and 2/3 (no codec change)

CLAUDE 2026-12-26 (lane DQ). Facts only: no codec file changed (pjm.c, frame.c, sort.c, inverse.c, headers untouched).
Everything is in `probes-dq/`: `mkprobe.py` applies the probe switches (DQ_HT, DQ_HT_FLOOR, DQ_FS, DQ_NF; all under
`#ifdef`) to a SCRATCH copy of p4j-r8's tree, `mkdq.sh` builds the bench command line and pjcyc from it. With no switch
the patched tree's `__text` is byte-identical to bench/bin/p4j-r8 (otool -t). Report: lanes/DQ.md.

1. **Decision 9 (head tree), item 1.** `htfacts.c` (offline): head decisions = sum of run-head count x leaf depth per
   encoder segment of the 33 mkbwt strings; reproduces DR's 113,073,641 runs and 716.5 M decisions. The optimal
   alphabetic tree (Garsia and Wachs 1977 = Hu and Tucker 1971) on today's floored weights: -1.391% decisions on the 29
   files' strings (-1.375% weighted by fast's model decode cycles); without floor / floor 16: -1.50% (-1.498% /
   -1.496% weighted). **Plan threshold -1.5% weighted: not met.** Depth cap 21 is free (deepest optimal leaf 13).
   Probe DQ_HT (pjcyc, 33 strings): bytes -0.027% to -0.040% on every preset; fast model instructions -0.89% encode,
   -1.06% decode (floor 16: -1.22% decode).
   Paired cycles (htpair.c, 33 strings, both orders, true A/A): fast model decode -1.00% / -0.78% (A/A -0.52%), encode
   -0.85% / -0.56% (A/A -0.02%); 30 files whole codec (bytes30.py): lite -0.040%, mix -0.045%, fast -0.031%.
2. **Decision 1 for fast (FS), item 2.** Probe DQ_FS: fast splits where lane L keeps one block, lite's guard splits
   and lane L's mean is in [LO, HI). 158 candidate inputs (tune/held/oos/ho, GT's, host): every forced frame decodes
   with p4j-r8. No band separates webster (mean 4.95: +3.41% bytes, encode -7.6%) from tune's worst violator
   (pf_b_text_40M, 4.95: +3.48%, -3.0%); band [4.90, 5.00): 0 violations on the checks, 2 on tune. On the 30 files
   only webster changes: fast +221,896 B (+0.29%), 0.20% above bzip3 -b 128; fast's 1T encoder maximum becomes akiyo
   (177.9 MiB). Host rand_zero_40M: one block costs 6.44 Gc to encode vs 0.19 Gc split.
3. **Decisions 2/3 (NF), item 3.** Model term of fusing is positive (links loop slower than the column loop: fast
   +2.3% / +3.6%, mix +7.3% / +7.6%, A/A under 0.1%). Devstral forced fused at 1T: decoder max RSS 125.93 -> 129.29 MB
   (fast), 125.11 -> 128.60 MB (mix): +3.4 MB, not +5.5; decode cycles +0.5% (fast), +2.3% (mix).
4. **Decision 10 (SG), item 4.** PJM_SEG_BYTES 512 KiB / 1 MiB / 2 MiB (one -D on the untouched tree): bytes on the
   30 files lite +0.048 / +0.038 / +0.008%, mix -0.017 / -0.014 / -0.025%, fast +0.043 / +0.034 / +0.012%; every
   preset stays ahead of its rival. 4T (two sessions, both orders): walls -7% to -14% encode and -15% to -29% decode
   (fast and mix); preset maxima unchanged; per-file 4T peaks of files below 32 MiB rise up to +6.6 MiB (512 KiB),
   +6.5 (1 MiB), +3.0 (2 MiB). 1T (bench.py, both orders): 1 MiB fast decode -2.0% / -1.9%, encode -1.3% / -0.7%.
5. **Final.** bench/bin/p4j-dq (5a865277...) has p4j-r8's `__text`; panel_cmp p4j-r8 vs p4j-dq, policies 7-12,
   threads 1 and 4: ALL SAME, 360 cases. Rows bench/rows-p4j-dq.tsv (+ -rev), pw-p4j-dq-T4.tsv (+ -rev). Item 5 (BK)
   not done.

[CLAUDE 2026-12-27 (lane R9): folded in from `claude/p4j-dq` e09a9711 at integration; facts only, nothing merged (no codec
file changed; bench/bin/p4j-dq has text identical to p4j-r8). The files this section names (probes-dq/) are on that
branch only.]

## Lane R9, 2026-12-27: round-9 integration (HW merged; BW, IK, IP recorded; DQ facts folded; same frames)

CLAUDE 2026-12-27 (lane R9): plan/ROUND9.md section 5 and the round's task. Report lanes/R9.md, probes and logs in
probes-r9/.

**Base and merges.** Base `claude/p4j-r8` 8e55f739. Plan order BW, IK (IP), HW. BW (claude/p4j-bw 849ca37d) stopped
at step 0, IK and its successor IP (claude/p4j-ik 48f56206) at step 1: no codec change, so recorded, not merged; their
CHANGES sections are folded in above (6db95847, 4e59bd26). HW (claude/p4j-hw 948d8e4e) merged in c3a99194; only
CHANGES.md conflicted (both sides kept, HW's section verbatim). DQ (claude/p4j-dq e09a9711) changes no codec: its
section is folded in, nothing merged.

1. **Merge checked.**
   - model/pjm.c (311 lines) and model/DESIGN.md (20 lines) equal HW's own diff (probes-r8/hunkcmp.sh); after the
     merge `git diff claude/p4j-hw HEAD` shows CHANGES.md only.
   - Machine code (probes-r9/fnsteps.sh): p4j-r8 -> p4j-r9 differ in dec_fast, dec_fast_lc and dec_fast_lp only (148
     of 151 functions identical); p4j-hw -> p4j-r9 text identical; p4j-bw, p4j-dq and the base rebuilt today
     (p4j-r9-b0) are text identical to p4j-r8.
2. **HW's headline on the integrated tree** (probes-r9/headline_hw.sh, lane DC's pjlpair, 33 strings, both orders and
   A/A): fast model decode, column -2.14% (A/A +0.09%), plain links -2.52% (A/A +0.58%), compact links -1.35% (A/A
   -0.19%). HW's own gate read -1.70 / -1.73 / -1.41%.
3. **Stacking** (development rows, not timing; two sessions in opposite orders with an A/A arm each):
   - 1T decode (base, HW alone, integrated): fast -1.33% (HW alone) and -1.46% (integrated; -1.73 / -1.19 by session),
     A/A -0.17%; mix -0.19%; lite +0.01%. Kept.
   - 1T encode (IK's table): lite +0.01%, mix -0.03%, fast -0.11%; A/A +0.02 / +0.05 / +0.04%: no lane changed an
     encoder.
   - 4T encode (base, BW, IK, BW+IK): the four arms carry the base's machine code; all within the A/A arm (+0.35%).
     Kept. 4T fast decode -1.22% (A/A +0.68%).
   - No stack is worse than its best single lane by 0.3% or more.
4. **Against the rivals (development).** F1-29 decode (fast vs codec 18, 1T, 29 files) moves from tie to won:
   -0.92% (-0.85 / -1.00), under both the in-session and section 1's fixed bar. F1-29 encode stays lost (+1.51%), F2-30
   encode stays a tie (-0.58%), F4 encode stays lost (+10.20%). The official numbers come from the quiet session.
5. **Proofs.** panel_cmp p4j-r8 -> p4j-r9 at policies 7-12 and threads 1, 2, 3, 4, 8, 16: ALL SAME, 1,080 cases;
   TSan at 4, 8, 16 threads: 48 cases, 0 failures, 0 warnings; equiv's pinned totals; frames verifiers (R7F sets 3,624
   rows, R6FIX sets, GT's 446 guard inputs) all same; links, walk, deep-tree and BF checks; R7 review tests. Bytes
   changed: 0.
6. **Peaks** (decision 8, every rise reported in lanes/R9.md section 6). Against the base rebuilt the same day, no 1T
   preset maximum of ru_maxrss rises (decoder or encoder, min of 3 runs); single cells rise by one or two 16 KiB pages,
   mostly in code HW did not touch. Against the long-used p4j-r8 every 1T preset maximum reads +16 KiB, but so does the
   rebuilt base with p4j-r8's text: freshly linked image pages, not code. 4T cells move by -64..+96 KiB both ways, as
   the base's own two builds do.
7. **Record fixes (R8).** README and CHANGES "Lane R8" and lanes/R8.md: N1 (5 more functions differ in layout only),
   R8-measure's corrections (fast 1T decode -1.49%, 4T lite encode -1.50%, F2-30 encode a tie).
8. **Harness fixes for base trees from claude/p4j-r8 on** (HW's items): probes-dc/deeppatch.py matches inside
   choose_depths() only; probes-dc/mkpair.sh renames pjm_enc_tx_counted too; verify-r7-review/verify.sh needs
   b4_forward_col_counted renamed in the base's sort.o (a patch file, probes-r9/verify-r7-review-r8base.patch, applied
   to a scratch copy; the review branch is not this lane's).

| file | change |
|---|---|
| CHANGES.md | BW, IK, IP and DQ sections folded in; HW's section by the merge; R8 record notes; this section |
| README.md | R8 record notes; "Round 9 merged" |
| model/pjm.c, model/DESIGN.md | lane HW's, by the merge |
| probes-dc/deeppatch.py, probes-dc/mkpair.sh | harness fixes for R8+ base trees (CLAUDE 2026-12-27 (lane R9) comments) |
| `probes-r9/` (new) | mkstage.sh, fnsteps.sh, mkjson.py, headline_hw.sh, stack_chain.sh, stack_r9.py, pw_r9.py, peaks_r9.sh, olddec.sh, tsan_r9.sh, proofs_r9.sh, deep_r9.sh, verify-r7-review-r8base.patch, logs/ |
## Lane SC, 2026-12-27 (round 10): one CRC pass shared by the frame and the shell (same frames, same KWB1 files)

CLAUDE 2026-12-27 (lane SC): plan/ROUND10.md section 3 "Lane SC". Report lanes/SC.md; probes and logs in probes-sc/.

**What and why.** phase4j's program read the same bytes twice for CRC-32C in each direction: the frame's check word
(`crc32c(check(header, entries, payloads), input)`, crc.h's three-stream pass, 0.127 c/B) and then the shell's
container CRC (kwrap_p4j.h `kw_crc32c()`, one dependent chain of the CRC instruction, 0.375 c/B; probes-sc/sc0.c on
cold buffers). Both values follow from one raw register r(0, input) by CRC-32C's linearity (crc.h `p4j_crc_raw()`,
`p4j_crc32c_cat()`; Gopal et al., Intel white paper 2011; the combination step of zlib's crc32_combine, Mark Adler,
already credited in crc.h), so one pass now gives both.

- **Step 0 (gate): GO.** kw_crc32c() 0.375 c/B on the cold 41 MB webster (gate >= 0.3); p4j_crc32c_cat() 0.5-0.85 us
  per call (gate <= 1 ms).
- **frame.c** (new functions sc_word(), sc_verify(), b4_pack_crc(), b4_unpack_crc(); per-thread pointers sc_enc /
  sc_dec): the check-word statements of pack_j() and pack_limited() call sc_word(), b4_unpack_ex()'s last check calls
  sc_verify(). With the pointer NULL (b4_pack(), b4_unpack*(), every test) they compute exactly what the old statements
  computed. b4_pack_crc() / b4_unpack_crc() set the pointer for one call: from 64 KiB on, the frame's pass (or, at
  three or more threads, the CRC thread's raw register, lane P's crc_par, whose start rule is untouched) also yields
  the CRC-32C of the input continued from the caller's running value. Below 64 KiB the old statement runs and the
  wrapper makes a second short pass. The frame word is the same value either way.
- **frame.h**: the two prototypes. **cli.c**: adapters kw_enc_crc() / kw_dec_rel_crc() (kw_enc()'s policy lines moved
  to kw_policy(), unchanged; kw_enc() and kw_dec_rel() kept, unused). **kwrap_p4j.h**: kw_compress() / kw_decompress()
  keep a running CRC across kwrap segments, taken from the codec for coded segments and from the shell's own chain
  (new kw_crc32c_more(), the same chain continued) for stored, declined or failed ones; kw_crc32c() unchanged (the
  value's definition and the tests' oracle). The decoder still checks both CRCs. [CLAUDE 2026-12-28 (lane M1), nit N1
  of lanes/R10-verify-review.md: exactly, the shell's chain covers the segments the codec declined or failed when
  compressing, and the stored segments when decompressing; a segment the codec coded but the shell stores takes its
  CRC from the codec's pass when compressing.]
- **FORMAT.md**: a note (no format change).

| file | change |
|---|---|
| frame.c, frame.h | sc_word(), sc_verify(), b4_pack_crc(), b4_unpack_crc(); the three check statements call them |
| kwrap_p4j.h, cli.c | the shell's running CRC from the codec; kw_crc32c_more(); adapters kw_enc_crc(), kw_dec_rel_crc() |
| FORMAT.md | lane SC note |
| `probes-sc/` (new) | sc0.c/sh (step 0), sc_crc_test.c + sc_test.sh (CRC identity), sc_damage.py, sc_big.sh, tsan_sc.sh, mkstage.sh, mkjson.py, bench_sc.sh, pw_sc.py, sc_ana.py, proofs_sc.sh, logs/ |

Numbers and proofs: appended below as they are measured.

Numbers (FINAL sessions under final-session.lock; lanes/SC.md has the tables; logs in probes-sc/logs/):

- Bytes: identical to p4j-r9 in every preset (bench.py rows, 30 files).
- 1T, bench.py, two sessions in opposite orders (rows-p4j-sc.tsv, rows-p4j-sc-2.tsv), fast 29 files: encode 121.61 ->
  121.04 c/B (-0.47%; -0.36 / -0.58), decode 120.84 -> 120.45 c/B (-0.32%; -0.36 / -0.28); A/A enc -0.16%, dec +0.08%.
  Instructions -0.6 i/B per direction in every preset. Lite enc -0.82% / dec -0.52%, mix -0.54% / -0.51%.
  Decision 11: F1 (fast vs c18, 29 files) encode +1.28% as measured, +1.76% with SC's saving added back; decode -1.47% /
  -1.16%.
- 4T, pw, two sessions (pw-p4j-sc-T4*.tsv): fast encode 4.305 -> 4.290 s (-0.35%, inside A/A +0.23%), decode 3.665 ->
  3.630 s (-0.95%); not slower.
- Peaks: +16..64 KiB per file (new text pages and the TLS block; nothing allocated), decision 8. [CLAUDE 2026-12-28
  (lane M1), nit N2 of lanes/R10-verify-review.md: "nothing allocated" held for the codec's buffers, not for the
  process: on Darwin the first access to the `_Thread_local` pointers made dyld allocate a 16-byte thread-local block
  in every thread that called b4_pack() or b4_unpack*(). Since lane M1 the pointers are parameters: no thread-local
  storage, and SC's path allocates nothing.]
- Proofs (probes-sc/proofs_sc.sh, logs/proofs/summary.txt, all 35 steps rc 0): panel_cmp 1,080 ALL SAME (policies 7-12,
  threads 1 2 3 4 8 16); fdiff7.py 3,624 + 2,586 rows same (diffgen 0-399, vgen, oos, own6, own7, host, R6FIX sets,
  xgen); equiv part 6 15,549,277 / 7,005,801, part 5 26,335,271; suite, ttest, heap, damage (ASan+UBSan), model 13/13,
  cli text identical, panel_builds 180 ALL SAME, fncmp (6 functions differ or new, none enc_/dec_/pjm_/sort), TSan
  (CRC thread at 3-8 threads) 0 warnings, GT 446 ok, BF_CHECK 300 PASS, R7 review tests; lane SC: CRC identity
  (native, scalar, ASan+UBSan, TSan) 0 fails, container damage SCDMG PASS (swap and CRC-word cases all refused,
  verdicts equal to p4j-r9), big and edge files (128 MiB -1/0/+1, 130 MiB, stored, empty, 1 byte) 96 ALL SAME, old
  frames 120 cases 0 failures.

## Lane LC, 2026-12-27 (round 10): the encoders' coder on (lo, r) and a branch-free first renormalisation step; step-0 gate NO-GO (no codec change)

CLAUDE 2026-12-27 (lane LC): plan/ROUND10.md section 3 "Lane LC". The idea: (i) carry the encoders' coder as (lo, r)
with the queue entry E = bit ? p << 48 | 1 : ~(p << 48), so that the new range is r' = umulh(r, E) for both bits (one
multiply-high on the loop-carried chain; lo moves by r - r' for a coded 0); (ii) take the first renormalisation step
without a branch. Step-0 gate: the best real form at least -2.0% of lite's model encode and -1.0% of fast's (elcyc).
Lite missed it by a wide margin, so the lane stopped there. model/pjm.c at the branch tip is p4j-r9's (895f715b),
byte for byte; the measured forms are kept as `probes-lc/lc-forms.patch` (on the base pjm.c; switches PJM_LC bit 1
(lo, r) in EncL, bit 2 branch-free step in EncL, bit 4 the same in enc_code(); PJM_LC=0 compiles to p4j-r9's text).
Full numbers: lanes/LC.md in the review folder.

Proofs of the forms (all hold; they matter only if a later round takes a form up):
- Identity (written proof in the patch, "THE ENCODERS' CODER ON (lo, r)"): `probes-lc/lcid.c`, every p in 1..65535
  against boundary r (1, 2, 3, 255, 256, 2^16 +- 1, 2^24 +- 1, 2^31, 2^32 - 2, 2^32 - 1), every p against 1,000 random
  r, 10^6 random (r, p), and the no-int128 fallback: 0 failures (logs/lcid.log).
- Coder equivalence (`probes-lc/lcreplay.c -t`): 419,700 random and adversarial streams (p = 1, 2, 65534, 65535 with
  the unlikely bit; cascades; buffer-full at lim = length -5..+5, 0, 1): base, (lo, r) and the branch-free forms give
  the same bytes, length, final lo and "does not fit"; nothing is written at or past lim.
- Streams: every elcyc arm (lite, mix, fast, strong; also with -DPJM_EL_FAST=1) equals the base on the 33 strings,
  0 round-trip failures. fncmp (elcyc build, (lo, r) form): only enc_lite and enc_mix change; 57 of 59 functions the same.

Measured (cycles per decision or per input byte; 5 alternated rounds x 3, A/A arm):
- Coder alone (`lcreplay`, lane J's replay of the recorded queues, 525.8 M decisions of the 33 strings): base 8.21
  c/decision, (lo, r) 6.62 (-19%), base + branch-free first step 10.79 (+31%), both 12.67 (+54%); ceilings: no
  carried chain 3.0, no chain and no branch 1.4. Alone, the coder is chain-bound, and the branch-free step puts the
  renormalisation test on the chain and adds 10-11 instructions per decision.
- Inside the encoder (elcyc, model encode, 33 strings, session 1, load1 2.0-3.5): lite base 39.23 c/B, A/A -0.07%,
  (lo, r) **+3.30%** (+5.0% instructions), branch-free first step (selects) **-0.22%** (+20.1% instructions), both
  +11.4%; mix: (lo, r) +2.32%, branch-free step -2.69% (+16.9% instructions), both +1.59%. Ceilings (wrong bytes):
  no coder -30.4% (lite) / -24.3% (mix); renormalisation on a fixed schedule -17.7% / -11.8%.
- The branch-free step written as shifts by 0 or 8 (the compiler had turned the selects of a second version back into
  a branch): +13.5% in lite (+24% instructions; session 2, load1 up to 10, direction only).
- Gate: lite's best real form -0.22% against -2.0% required: NO-GO (the gate is lite AND fast, so fast does not
  change the verdict). Why: inside the encoder the loop is not limited by the coder's range chain (the model's work
  runs beside it), so the 3-cycle shorter chain buys nothing while (lo, r) costs +9.3 i/B (lo + r for the test, r - r'
  for a coded 0); the branch-free step removes mispredicts worth up to 7 c/B in lite but adds +37 i/B and puts the test
  on the chain. The fallback EQ (lock step) does not apply: the chain is not the limit, and EQ edits
  pjm_enc_tx_counted(), which this lane may not touch.
- Not run: step 1, step 2 (no bench rows, no 4T session), the base proofs (the branch's machine code is p4j-r9's:
  bench/bin/p4j-lc textcmp TEXT IDENTICAL, fncmp 151 functions 0 differ, logs/textcmp-p4j-lc.log).
- Record: elcyc session 1 and the byte checks ran beside lane SC's FINAL 1T sessions 1 and 2 (12:48Z-13:11Z, quiet
  request present); probes-lc/gate.sh now waits while bench/locks/quiet-request exists.
- Files: probes-lc/ (lcrec.py, lcreplay.c, mkrep.sh, lcid.c, lcceil.py, lcceil2.py, gate.sh, proofs_lc.sh (unused:
  written for step 1), mkstage.sh, mkjson.py, lc-forms.patch, logs/), model/DESIGN.md 7.12.
- Not measured: a third elcyc session (fast inside the encoder; a register lag-2 ceiling for EQ) waited 13:41Z-14:44Z
  for load1 below 3.5 (other lanes' proof suites kept it at 5-10) and was stopped (logs/gate3.log).

## Lane LS, 2026-12-27 (round 10): the sort ledger and webster's large block; step-1 gate failed: NO-GO (no codec change)

CLAUDE 2026-12-27 (lane LS): plan/ROUND10.md section 3 "Lane LS". Base claude/p4j-r9 895f715b.

**Step 0 (facts).**
- Method check: TF's stage table at p4j-r7c reproduces lite 87.86 c/B (TF 87.89).
- p4j-r9 1T stage table, two sessions, with each block's prefilter output length (probe switch LS_BLK on a copy of
  frame.c): lite 84.73 / 84.83 c/B (sort 51%), fast 116.82 / 116.82 (sort 39%). Files >= 1 MiB: 21.3% removed before
  the sort.
- The sorter alone (stage_ls.c, the counted sweep included) on a block-size ladder of seven files, against codec 18 as a
  black box (membench "bwt" stage, per byte of its LZP output), all in quiet conditions:
  - phase4j costs 1.34-1.52x codec 18 per byte sorted at every size from 4 to 41.5 MiB (webster 48.9 against 36.2 c/B
    at 4 MiB, 64.6 against 46.0 whole).
  - Both codecs grow with block size (webster +32% and +27%; bsc 3.4.0 -b4 -> -b48 +14%), so the gap is a constant
    per byte, not a large-block effect.
- Webster's large-block penalty (39.5 MiB against a 20 MiB prefix): +11.4 c/B of sort; L0 +7.7, L1 +3.1, L2+ +0.6.

**Gate.** The candidates were timing switches on a probe copy of sort.c, each checked to give the same suffix array
(vab_ls, 4320 checks per arm):
- (a) byte-level look-ahead H_DIST 96-256 / H_PW 32-64
- (b) H1b
- (c) integer-level look-ahead LS_DW / LS_PWW, and IK's exact free-cursor ceiling

The best combination (H1b + H_DIST 256 / H_PW 64) gains -0.71 c/B (-29 Mc) on webster's whole-block sort at load1
1.3-1.6, with an A/A spread of 0.03 ns/B. The exact ceiling of (c) is about -0.7 c/B. The gate needs -2.8 c/B
(-116 Mc): **NO-GO**. The readings at load 5-8 had shown the combination at -3.4 c/B; that was load.

Round-11 recommendation:
- No large-block programme: at most about 200-250 Mc on fast, 0 on lite.
- A sorter programme only on the constant per-byte gap to codec 18: about 12-13 c/B, 3.35 Gc lite / 3.5 Gc fast at
  parity.

Step 1 (lb_* functions, size dispatch) not started; sort.c, frame.c and model/ are unchanged. bench/bin/p4j-ls built
from this tree is byte-identical to p4j-r9 when given the same file name.

Literature:
- Nong, Zhang and Chan, "Two efficient algorithms for linear time suffix array construction", IEEE Trans. Computers
  60(10), 2011 (induced sorting, the sorter measured).
- Burrows and Wheeler, "A block-sorting lossless data compression algorithm", DEC SRC Research Report 124, 1994.

Full numbers: lanes/LS.md in the review folder.

| file | status |
|---|---|
| `probes-ls/` (new) | ok.sh, mk.sh (TF's), build.sh, lspatch.py and lsframe.py (probe copies with switches), stage_ls.c, vab_ls.c, cands.sh, chain.sh, inputs.sh, stages_ls.py / stsum_ls.py (stage table), ladsum.py, ledger.py, c18.sh, bsccurve.sh / bscsum.py, lockslot.sh / lockslot2.sh, logs/ |
| `CHANGES.md` | this section |
| everything else | unchanged |


## Lane SQ, 2026-12-27 (round 10): quiet facts for decision 10 (no codec change)

CLAUDE 2026-12-27 (lane SQ). Facts only; report: native-perf-20261217/lanes/SQ.md. No codec file changed. p4j-sq is
895f715b rebuilt, and its `__text` is identical to p4j-r9's (295d8c1600f4da24).

Base proof: panel_cmp p4j-r9 vs p4j-sq, policies 7-12 x threads 1 2 3 4 8 16, ALL SAME on 1,080 cases (under the
proof-suite lock).

Oracle builds, applied in scratch only (the probe switches are under `#ifdef`):
- p4j-sq-o1m: `-DPJM_SEG_BYTES=(1u<<20)`.
- p4j-sq-o1mK4: SQ_K4, K in {1,2,3,4,8}.
- p4j-sq-o2m: 2 MiB.
- p4j-sq-ht: DQ_HT. Garsia and Wachs 1977; Hu and Tucker 1971; Knuth TAOCP 3, 6.2.2.

4T, pw.py, fast, 29 files: one clean pass (reversed order); the other three passes were disturbed by other lanes' jobs.

| build | enc / dec (s) | x c18 |
|---|---|---|
| p4j-r9 | 4.29 / 3.65 | |
| 1 MiB | 3.67 / 2.69 | 0.904 / 0.784 |
| 2 MiB | 3.90 / 3.04 | |
| c18 | 4.06 / 3.43 | |

- Gain of 1 MiB vs p4j-r9 in all four passes: encode -0.60 / -0.60 / -0.70 / -0.62 s, decode -0.99 / -0.99 / -0.98 /
  -0.96 s.
- Scaled onto the official r9 sums, F2-29:
  - 1 MiB: encode 3,700 ms, decode 2,685 ms (bars 4,007.2 / 3,399.8).
  - 2 MiB: encode 3,932 ms, decode 3,035 ms.
- K4 rule: K4 encode is -0.24..-0.80% vs plain 1 MiB, against a 0.6% bar, so plain 1 MiB.
- 4T per-file decoder peaks above c18 with 1 MiB: ooffice, users_noindex, canterbury, bf16. With 2 MiB: none new.

Bytes vs p4j-r9 (1T, every round trip checked with cmp):

| build | runs | lite | mix | fast | strong | auto |
|---|---|---|---|---|---|---|
| 1 MiB, 30 files | 0 | +29,756 | -11,052 | +25,702 | +25,938 | +25,427 |
| 2 MiB, 30 files | | | | +9,222 | | |
| HT, 30 files | | -31,267 | -34,626 | -23,997 | -25,275 | -23,951 |

On GT's 449 inputs, 1 MiB moves fast by +0.012% and mix by +0.003%.

1T bench.py, both orders (rows bench/rows-p4j-sq*.tsv), cycles per byte, 1 MiB vs p4j-r9:

| preset | encode | decode |
|---|---|---|
| lite | -0.75% | -2.01% |
| mix | -0.71% | -1.72% |
| fast | -0.91% | -1.72% |
| strong | -1.32% | -2.52% |

- HT fast: encode -0.14%, decode -0.74%.
- Noise checks: A/A +0.06% / +0.04%; same-day rebuild +0.19% / +0.00%.

| file | what |
|---|---|
| `probes-sq/` (new) | mkprobe_sq.py, mksq.sh, textcmp.sh, pwsq.py, slot1.sh, session.sh, pwana_sq.py, scale_sq.py, slot2.sh, rowsana_sq.py, bytes_sq.py, b30ana_sq.py, setsana_sq.py, mkcodecs_sq.py, proofs_sq.sh, others_sq.sh, logs/ |
| CHANGES.md | this section |

## Lane R10, 2026-12-27: round-10 integration (SC merged; LC and LS recorded; SQ facts folded; same frames)

CLAUDE 2026-12-27 (lane R10): plan/ROUND10.md section 5 and the round's task. Report lanes/R10.md, probes and logs in
probes-r10/.

**Base and merges.** Base `claude/p4j-r9` 895f715b. Plan order SC, LC, LS. SC (claude/p4j-sc 74e1e3a5, code
ef94dd1d) merged in 05f0304e with no conflict; after the merge `git diff claude/p4j-sc HEAD` is empty. LC (claude/p4j-lc
b4c50156, step-0 gate NO-GO) and LS (claude/p4j-ls 8cbbd6fc, step-1 gate NO-GO) changed no codec file: recorded, not
merged; their probes, CHANGES sections and LC's DESIGN.md 7.12 are folded in (5b056e57, 95e24b11). SQ (claude/p4j-sq
e61a4503) is facts for decision 10: probes-sq/ and its section folded in (63407b5e).

1. **Machine code** (probes-r10/codecheck.sh): bench/bin/p4j-r10 is text identical to p4j-sc (fncmp 154 of 154 the
   same); against p4j-r9 exactly SC's functions differ (b4_pack_limited, b4_unpack_ex, main; new b4_pack_crc,
   b4_unpack_crc, sc_word). The base rebuilt today (p4j-r10-b0), p4j-lc and p4j-ls are text identical to p4j-r9.
2. **SC's headline on the integrated tree** (two bench.py sessions in opposite orders, A/A arm, load1 1.05-1.95):
   fast 1T encode -0.37% (-0.37 / -0.37), decode -0.28% (-0.22 / -0.34), -0.65 / -0.59 instructions per byte; lite
   -0.68% / -0.74%; mix -0.59% / -0.50%; A/A fast +0.08% / +0.22%. SC's own sessions: -0.47% / -0.32%. Under the 0.6%
   noise line; the instruction drop is the certain part.
3. **Stacking.** 1T encode and decode stacks (base, SC, LC, SC+LC = SC, integrated; lite, mix, fast): no stack worse
   than its best single lane by 0.3% or more (largest +0.09%). 4T (pw, two sessions): fast encode +0.12% (A/A +0.12%),
   decode -0.68%; lite -0.60% / -0.71%; mix -0.26% / -1.23%. Lite 4T encode reads +0.30% against SC alone (10 ms, one
   timer tick; SC alone has the integrated build's machine code), so nothing can be dropped: kept.
4. **Against the rivals (development; decision 11 with / without SC's saving).** F1-30 won (enc -5.92%, dec -6.81%,
   size -1.13%). F1-29 encode lost +1.12% / +1.49%; F1-29 decode won -1.42% / -1.14%. F2-30 encode -0.81% / -0.92%
   (won on the mean, a tie in one session; dev aim 0.985 x c18 not met), decode won -5.10% / -4.45%. F2-29 lost
   (+6.07% / +5.99% with SC). F4 encode lost +9.41% / +10.17%. Nothing changes side.
5. **Proofs** (probes-r10/proofs_r10.sh, under proof-suite.lock, three chains): 37 steps, all rc 0. panel_cmp p4j-r9 -> p4j-r10 at
   policies 7-12 and threads 1, 2, 3, 4, 8, 16: ALL SAME, 1,080 cases (whole KWB1 files); TSan at 4, 8, 16 threads 48
   cases and SC's CRC-thread cases 12, 0 failures, 0 warnings; equiv's pinned totals; frames verifiers (R7F sets 3,624
   rows, R6FIX sets 2,586 rows, GT 446) all same; damage, heap, model 13/13, panel_builds 180, BF_CHECK 300, R7 review
   tests, verify-r9-review obj + hwx, deep.sh; SC's CRC identity, container damage and 128 MiB edge files; old frames
   120. Bytes changed: 0.
6. **Peaks** (decision 8, every rise in lanes/R10.md section 6). Against the base rebuilt the same session, 1T preset
   maxima of ru_maxrss rise +32 KiB on every decoder policy and +16 KiB on the encoders (+32 lite): SC's new text
   (+1,344 B) and its thread-local storage (new __thread_vars / __thread_bss sections), no allocation. One 16 KiB page
   above the plan's +16 KiB allowance on the decoder side: the owner's decision 8. 4T maxima: encoder +16 KiB, decoder
   inside the base's own spread.
7. **R9 record findings fixed.** (1) DESIGN.md 7.10 and the README's Round 9 heading: hw_walk_fast() serves all three
   fast decoders; (2) note on CHANGES "Lane HW"'s first paragraph (3 of 151 functions differ); (3) note on CHANGES "Lane
   BF"'s sort_bytes +1,968 B (inlined build only); (4) HW's dropped switch values kept, covered by verify-r9-review's
   obj and hwx targets in proofs_r10.sh; (5) deeppatch.py already fixed by R9 (deep.sh re-run), and
   probes-r10/r7review_tree.sh makes the verify-r7-review rename for R8+ base trees repeatable.

| file | change |
|---|---|
| frame.c, frame.h, cli.c, kwrap_p4j.h, FORMAT.md | lane SC's, by the merge |
| CHANGES.md | SC's section by the merge; LC, LS and SQ sections folded in; notes on Lane HW and Lane BF; this section |
| model/DESIGN.md | LC's 7.12 (record); 7.10 wording (R9 finding 1, 2) |
| README.md | Round 9 note (finding 1); "Round 10 merged" section |
| `probes-sc/`, `probes-lc/`, `probes-ls/`, `probes-sq/` | the lanes' probes (records) |
| `probes-r10/` (new) | mkstage.sh, mkjson.py, codecheck.sh, stack_chain.sh, pw_r10.py, stack_r10.py, peaks_r10.sh, pkabs.py, rises.py, proofs_r10.sh, r7review_tree.sh, logs/ |

## Lane M1, 2026-12-28 (round 10 follow-up): SC's CRC state as a parameter, no thread-local storage (same frames, same KWB1 files)

CLAUDE 2026-12-28 (lane M1). The round-10 lane named M1 after lanes/R10-verify-review.md's finding M1. It is not the
round-6 lane M1 above, whose section and probes-m1/ folder are unchanged. Report: lanes/M1.md (the round-10 report
comes first; the round-6 report follows it unchanged). Probes and logs: probes-r10m1/. Base `claude/p4j-r10` 3bd81304
(bench/bin/p4j-r10, sha256 4e611c35...0cab); branch `claude/p4j-r10m1`.

**What and why.** Lane SC carried the shell's running CRC (an `ScCrc` on the wrapper's stack) to the frame's check
statements through two `_Thread_local` pointers, sc_enc and sc_dec, because its brief did not own the signatures in
between. On Darwin, the first access to thread-local storage makes dyld allocate the thread's TLS block (a 16-byte
malloc per thread). The image also gained `__thread_vars` and `__thread_bss`. R10-verify-review measured the cost as
one 16 KiB page of ru_maxrss in each direction at one thread. On the decoder that page is the one above decision 8's
+16 KiB allowance. Now the pointer is a parameter:
- **frame.c**: `sc` (an `ScCrc *`, NULL except for the CRC wrappers) is the last parameter of sc_word(), sc_verify(),
  pack_j() and pack_limited(), and of two new internal entry points. pack_checked() is b4_pack_limited()'s body: the
  profiler marks and the P4J_SELFCHECK decode, unchanged. unpack_ex() is b4_unpack_ex()'s body, unchanged.
  b4_pack_limited() and b4_unpack_ex() call them with NULL. b4_pack_crc() calls pack_checked() with budget SIZE_MAX,
  which is b4_pack()'s path, and b4_unpack_crc() calls unpack_ex(). Each passes its own ScCrc. The statics sc_enc and
  sc_dec are gone. Each old statement stays in a comment. The values, the calls and their order, the frames and the
  KWB1 files are all the same.
- **Nits** of R10-verify-review. N1: the kwrap_p4j.h head comment, FORMAT.md "Lane SC", CHANGES "Lane SC" and
  lanes/SC.md said that stored segments take the shell's chain. When compressing, only declined or failed segments
  do. When decompressing, the stored segments do. All four now say this. N2: "no new allocation" (lanes/SC.md, lanes/
  R10.md section 6, README "Round 10 merged", CHANGES "Lane SC") held for the codec's buffers but not for the process,
  because of dyld's TLS block. Each place now has a marked note. Since this lane, SC's path has no thread-local
  storage and allocates nothing.
- **FORMAT.md**: a lane M1 note (no format change).

| file | change |
|---|---|
| frame.c | `sc` parameter through sc_word(), sc_verify(), pack_j(), pack_limited(); new static pack_checked() and unpack_ex() (the old bodies); b4_pack_limited(), b4_unpack_ex() pass NULL; b4_pack_crc(), b4_unpack_crc() pass their ScCrc; sc_enc / sc_dec removed |
| kwrap_p4j.h | comments only (N1) |
| FORMAT.md, README.md, CHANGES.md | N1 / N2 notes; lane M1 note; this section |
| `probes-r10m1/` (new) | mkstage.sh (held link name), mkjson.py, quickpk.sh, scripts and logs of the proofs, peaks and bench sessions |

Numbers and proofs (lanes/M1.md has the tables; probes-r10m1/logs/ has the rows):
- **Frames and KWB1 files** byte-identical to p4j-r10: panel_cmp policies 7-12 at 1, 2, 3, 4, 8 and 16 threads (ALL
  SAME, 1080 cases); SC's generated sets: sc_big at 1, 2, 4, 8 and 16 threads (240 cases, whole .kwb) and genkwb (SC's
  size classes as files, whole .kwb: policies 7-12 at 1, 2, 4, 8 and 16 threads, 0-6 at 1 and 4; 2288 cases);
  fdiff7 sets diffgen:0-399, vgen, oos, own6, own7, host (3624 rows) and r6fix tune, held, oos, ho, xgen (2586 rows),
  all same/ok, as many rows as R10; panel_builds (180 cases, 3 other builds); olddec (120 cases).
- **Machine code**: fncmp p4j-r10 -> p4j-r10m1, 10 of 156 functions differ or are new, all frame.c entry points around
  SC's check statements: b4_pack, b4_pack_limited, b4_pack_crc, b4_unpack, b4_unpack_limited, b4_unpack_ex,
  b4_unpack_crc, sc_word; new pack_checked, unpack_ex. Every enc_*, dec_*, pjm_* and sort function, and main, is
  p4j-r10's. No `__thread_vars` / `__thread_bss` section, no `__tlv_bootstrap` import; __text 330,004 B as p4j-r10.
- **Proofs**, all rc 0 and every output that R10 also ran identical to R10's run apart from times and paths: equiv
  (the pins 26335271, 15549277, 10814304, 7005801), suite, ttest, heap, damage (ASan+UBSan: every damaged decode
  refused), sc-damage (frames and KWB1 files: the same verdict from p4j-r10 and p4j-r10m1 in every case), TSan
  (tsan_sc at 3-16 threads, tsan_r9 at 4, 8 and 16), sc_test.sh (SCCRC PASS, native, scalar, ASan+UBSan, TSan), model/
  test.sh (13 of 13, after a rerun on an intact block set: incident in lanes/M1.md), and verify-r10-review's and
  verify-r10f's harnesses copied into probes-r10m1/vr and vf (thr, ffz/ffzts with the same verdicts as p4j-r10, kwfz,
  crcbr, sctest10: 109 runs).
- **Peaks** (quiet session, 30 files x policies 7-12, min of 3 alternated runs per cell; p4j-r10m1-b0 is 3bd81304
  rebuilt under the same link name): against p4j-r10m1-b0 the per-cell median is -16 KiB at 1T and 4T, decoder and
  encoder; the 1T preset maxima are -16 KiB at every preset in both directions, and no 1T cell rises. Against p4j-r10:
  the same (one 1T encoder cell +16). Control p4j-r10 vs p4j-r10m1-b0 (same code, other link name): median 0.
  Against the base, with p4j-r9's code linked under the same name (bench/bin/p4j-r10m1-r9): median cell +16 KiB in
  both directions (R10's code: +32); 1T preset maxima decoder +16 to +48, encoder +16 to +32. That is decision 8's
  subject, for the owner. Against p4j-r9 under its own name: decoder preset maxima +16, encoder +0 (lite +16).
- **Speed** (1T, two bench.py sessions in opposite orders, A/A arm; mean of the two): lite encode +0.02%, decode
  +0.02% (A/A +0.01% / +0.05%); fast encode -0.08%, decode -0.06% (A/A +0.02% / -0.05%); the same on 29 files. No
  session cell beyond +0.07%: within the 0.3% bar. Instructions per byte change by -0.12 to +0.05 per session and
  direction (the A/A arm, the same bytes: -0.07 to +0.09).

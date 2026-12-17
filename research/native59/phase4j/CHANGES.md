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

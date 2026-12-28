# PJM: a second-stage model for one block-sorted block (phase 4J, lane D)

Claude, 2026-12-17. Standalone probe: no frame, no primary row, no checksum. Integration is another lane's job.
Results tables and exact commands are in the lane notes,
`~/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/D.md`.

## 0. Read this first: who did what, and what is verified

Lane D ran twice on 2026-12-17.

- **First run.** It wrote `pjm.c`, `pjm.h`, `pjbwt.c` and `pjdrive.c` and stopped before tests, notes or a commit. It
  left the four files untracked in this folder, and experiment sources and result files in a scratch folder. It left
  no written account of its reasoning.
  Two of its estimators are kept in `experiments/` because sections 6.1 and 6.8 quote them.
- **Second run (this hand-over).** It found those files, read every line, and continued from them. It did **not**
  design the model: the alphabetic tree, the context sets, the four levels and every constant are the first run's.

What the second run established itself:

| Claim | Status |
|---|---|
| Sizes of the four presets on all 33 panel blocks | re-measured with a fresh build; identical to the first run's result files, block by block |
| Round trip, capacity handling, damaged streams, sanitizers | new tests, all pass (section 8) |
| The block-sorted test strings are true block-sorted strings | `pjbwt … check` inverts each with Codex's `b4_inverse`; all 33 match their input |
| The 45 logistic constants in `pjm.c` are plain mathematics | recomputed from `round(65536/(1+exp(-x/256)))`: all 45 equal |
| Candidate tests before the tree lose (6.1); gating on one confident counter gains nothing (6.8) | re-ran the first run's two estimators, kept unchanged in `experiments/` |
| The six rejected changes of section 6.2 to 6.7 | measured in this run |
| Why each constant has its value | **not** re-derived; section 5 lists them as inherited |
| Codex's `runs.h` on the same block-sorted strings | measured in this run (`experiments/runs_baseline.c`, `ref-runs-h.tsv`) |
| "One specialised copy per preset is 2 to 4% cheaper than one function" (comment in `pjm.c`) | **not** re-measured |

## 1. Interface and stream

```c
size_t pjm_enc(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap);   /* 0 = does not fit */
int    pjm_dec(const unsigned char *in, size_t z, unsigned char *bwt, size_t n);      /* 0 = success */
size_t pjm_enc_preset(..., int preset);   /* PJM_LITE, PJM_MIX, PJM_FAST, PJM_STRONG, PJM_AUTO */
```

`pjm_enc` uses `PJM_MIX`, the preset nearest the lane's budget of 250 instructions per byte. The stream records
the preset, so `pjm_dec` needs no argument for it.

Stream, version 1: byte 0 is `0x40 | shaped<<2 | preset`. One arithmetic-coded stream follows, ended by the
coder's 4-byte flush. It holds, in order: the 256 leaf depths of the symbol tree (only when `shaped`), the first
symbol, then alternately the run length of the current symbol and the next run head until `n` bytes are covered.

Integer arithmetic only. The bytes depend on the input and the preset, never on the CPU or on threads. There is no
SIMD path.

**CLAUDE 2026-12-17 (lane G): stream version 2 replaces version 1.** The block is cut into K = min(8, max(1,
n / 4 MiB)) segments of equal length (the last takes the remainder), each coded by its own model and coder, so that
the decoder can run them on separate threads (`pjm_dec_t`, `pjm_enc_t`; same bytes at every thread count). Byte 0 is
`0x80 | (K-1)<<4 | shaped0<<2 | preset` (bit 3 zero). When K > 1, byte 1 holds the `shaped` flags of segments 1..K-1
and K-1 little-endian u32 lengths of segments 0..K-2 follow (each at least 4; the last segment, the rest, at least 4).
A block under 8 MiB has K = 1 and a 1-byte header, so its stream is lane F's byte for byte apart from byte 0. The
empty block is the one byte `0x80 | preset`. Version 1 streams are refused. The pjm.c header comment is the
reference; `CHANGES-G.md` has the measurements (CLAUDE 2026-12-17, lane R2: now `../CHANGES.md`, section "Lane G").

## 2. The model

### 2.1 Events: run length, then the next run head

The block-sorted string is cut into maximal runs. Each run is coded as its length and then the symbol of the next
run. Coding heads and lengths as separate events is Fenwick's and Abel's arrangement (Fenwick 1996; Abel 2010,
lengths as exponent and mantissa in their own contexts). Codex's `phase4b/runs.h` uses the same two events.

### 2.2 Run heads: the symbol itself, on a tree shaped per block

`runs.h` codes a recency rank of each head (its position in an order of the block's distinct heads). PJM codes the
**symbol**, as a walk down a binary tree with one modelled decision per level.

**Symbols against ranks.** The first run left no account of why it chose symbols. What can be said:

- A rank hides which symbol it stands for, so "what follows this symbol" cannot be a context of a rank.
- Fenwick (2007) found that pure context coding of the column *without* recency is worse than the simplest rank
  coder. PJM keeps the symbol alphabet and supplies recency as a **context** instead (the by-node counter and the
  recency states below).
- The stopped P4B engineer's estimator pointed the same way: direct coding of heads priced 747,695 bytes on
  webster's first 4 MiB against 756,931 for the best rank model (`p4b.md` section 3.9).
- Codex's rank coder (`phase4b/runs.h`, unmodified) on the same 29 block-sorted strings gives 73,501,672 bytes at
  191/157 encode/decode instructions per byte. PJM lite gives 69,514,531 at 181/182: 5.4% smaller for about the
  same encode work and 16% more decode work. This compares two whole second stages (alphabet, contexts, counters
  and coder precision all differ), so it does not isolate symbols against ranks.
- The second run did not build a rank coder with contexts comparable to PJM's. "Symbols beat ranks" therefore
  rests on the estimator above, the whole-stage comparison above, and section 6.1.

**The tree.** An alphabetic (order-preserving) prefix code over the symbols that occur as run heads:

- Built by weight bisection: split the symbols, in symbol order, where the two halves weigh most alike, and
  recurse (Gilbert and Moore 1959; Mehlhorn 1977 for the bisection rule). The weight of a symbol is the number of
  runs it heads, plus a floor of `runs/4096 + 1` so that no leaf sits absurdly deep.
- The stream carries only the 256 leaf depths (5 bits each, 0 = absent). An alphabetic code is fully determined
  by its depths, so `tree_from_depths` is the single builder for both directions and also the validator.
- Blocks under 131,072 bytes use the plain 8-level byte tree and pay no header.
- Two properties follow from an order-preserving tree: the stream needs only the depths, and neighbouring symbol
  values share inner nodes. A Huffman tree was not measured against it.

Measured (mix preset, 32 MiB blocks, table in 2.3): 4.7 to 5.2 decisions per head on text, logs and genomics; 5.4
on hubble; 6.5 on the tar; 7.1 to 7.8 on the database, the executable, the feather table, video and weights. A
decision carries 0.46 to 0.78 bits.

**Predictions at tree node `v`**, where `s` is the symbol of the run that just ended (it cannot be the next head)
and `c1`, `c2`, `c3` are the three most recent other symbols:

| Name | Context | Counter | Why | Presets |
|---|---|---|---|---|
| `nd[v].t0` | the node alone | fixed rate 1/8 | which symbols were heads a moment ago: recency, held per node | all |
| `t1[s][v]` | `s` and the node | adaptive, floor 1/61.5 | what follows `s`: order 1 in the head sequence | all |
| `t2[hash(s,c1)+v]` | `s`, `c1` and the node, 2^18 slots (since lane E: 2^16 for blocks up to 512 KiB, 2^17 up to 1 MiB; section 2.6) | adaptive, floor 1/61.5 | order 2 | strong |
| `tr[state][depth][rcls]` | recency state of `s`, `c1`, `c2`, `c3` at this node (81 values), depth class, which recency slot `s` itself came from | fixed rate 1/64 | whether the walk is heading towards or away from the recent symbols | strong |

The *recency state* of a symbol at a node is one of three values: not below this node, below on the 0 side, below
on the 1 side (`Tree.ins`).

The "why" columns here and in 2.3 are the second run's reading of each context. No context was removed one at a
time. What was measured is the step between presets (section 4): learned weights and `lb` together (lite to mix,
1.2% of the bytes), the two final maps (mix to fast, 1.0%), `t2` and `tr` together (fast to strong, 0.5%).

**Final map** (`apt`): one row of 45 knots per (node, recency state of `s`, `c1`, `c2`). Presets fast and strong.

### 2.3 Run lengths

`e = floor(log2 L)` in unary (step `k` asks "is L >= 2^(k+1)?"), then `e` mantissa bits.

| Name | Context | Why | Presets |
|---|---|---|---|
| `la[k][cur][lastlen[cur]]` | step, the symbol, class of that symbol's previous run length | symbols have habitual run lengths | all |
| `lb[k][rcls][prevlen]` | step, recency slot of this head, class of the previous run's length | a head that returns after one interruption tends to run on; long runs cluster | mix, fast, strong |
| `apl[k][cur]` | final map for the first 8 steps, by symbol | | fast, strong |
| `lm[e][bit][top bits]` | mantissa bits, one adaptive counter each | they are close to incompressible (0.90 bits per bit on webster) | all |

Length classes: 1, 2, 3-4, 5-8, 9-16, 17-32, 33-128, longer.

Where the bytes go (mix preset, measured with `pjdrive-stats`):

| Block | runs/n | head decisions per run | heads | first length step | later steps | mantissa |
|---|---:|---:|---:|---:|---:|---:|
| webster (32 MiB) | 0.29 | 5.22 | 65.0% | 16.7% | 8.6% | 9.6% |
| loghub_all.log | 0.12 | 4.81 | 66.0% | 14.2% | 9.7% | 10.1% |
| owid_co2.db | 0.22 | 7.81 | 87.6% | 5.3% | 3.2% | 3.9% |
| ooffice-x86 | 0.55 | 7.23 | 82.0% | 9.7% | 4.0% | 4.3% |
| SRR835775.fastq | 0.44 | 4.69 | 69.5% | 15.2% | 6.8% | 8.5% |
| owid_co2 feather | 0.10 | 7.77 | 83.6% | 7.7% | 4.0% | 4.8% |
| hubble | 0.81 | 5.40 | 86.6% | 9.5% | 1.6% | 2.2% |
| gguf (32 MiB) | 0.82 | 7.07 | 95.5% | 3.8% | 0.3% | 0.4% |
| akiyo (32 MiB) | 0.33 | 7.24 | 78.0% | 13.5% | 3.8% | 4.7% |
| canterbury tar | 0.31 | 6.46 | 70.4% | 14.1% | 7.4% | 8.2% |

### 2.4 Counters, mixing, final map, coder

- **Adaptive counter**: one 32-bit word, a 22-bit probability and a 10-bit count. The step is `1/(count+1.5)` of
  the distance, from a 1,024-entry reciprocal table, until the count reaches its limit. A fresh context learns at
  once and an old one settles (Mahoney 2005; "Data Compression Explained" 2010, section 4.3).
- **Fixed-rate counter**: a 16-bit probability moved by `distance >> shift` (the shift counter of Giesen 2015).
- **Mixing**: stretch each probability (`ln(p/(1-p))` in 1/256 units), weight, sum, squash. Weights are 16.16 fixed
  point, one set per tree node (heads) or per (step, recency slot) (lengths), learned by
  `w += stretch * error >> 15` (Mahoney 2005; Mattern 2012).
- **Final map** (SSE/APM): 45 knots over the stretched prediction, linear interpolation; the coded probability is the
  mean of the mixed and the mapped one; the two knots used move 1/64 of the way to the coded bit.
- **Skip rule**: a decision predicted right to within 1300/65536 updates only the final map.
- **Coder**: carry-less binary arithmetic coder over a 32-bit interval with 16-bit probabilities (Mahoney 2010,
  section 3.2). `runs.h` uses the same family with 12-bit probabilities.
  CLAUDE 2026-12-18 (lane J): the encoder now codes each decision 8 decisions after the model produced it, from a
  queue (section 7.1); same arithmetic, same order, same bytes.

### 2.5 The presets

| Preset | Head decision | Length decision |
|---|---|---|
| lite | `t0` and `t1`, averaged in the stretched domain with fixed weights | `la` alone |
| mix | `t0` and `t1`, learned weights | `la` and `lb`, learned weights |
| fast | mix plus the final map `apt` | mix plus the final map `apl` |
| strong | `t0`, `t1`, `t2`, `tr`, learned weights, final map | as fast |
| auto (encoder only) | strong, or mix when the block has more than 0.7 runs per byte | |

The 0.7 in auto was chosen on the 29 development blocks themselves. Treat it as fitted to that panel.

### 2.6 Passes and memory

The encoder makes one counting pass (run heads per symbol) and one coding pass. The decoder makes one pass. Each
call makes one allocation of 2,504,772 bytes that holds the whole model and its tables; nothing grows with `n`.

> CLAUDE 2026-12-18 (lane J): the figure above is lane D's. Measured on arm64: 2,505,292 bytes after lane G
> (round 2), 2,511,436 after lane J, which adds the encoder's per-symbol path table (256 x 24 = 6,144 bytes;
> section 7.1). The encoder also keeps a 4 KB decision queue on the stack of each segment task.

> CLAUDE 2026-12-18 (lane Q): the constant tables (stretch, squash, counter steps, `t90`) left the state: they are
> static read-only data computed at build time (`pjm_tables.h`, printed by `gentables.c` from `pjm.c`'s own
> `tables_init()`; `test.sh` step `tables` checks the committed file). The decoder gained a stretch cache
> (`Model.s1c`, 256 x 256 int16) and a code-bit table (`Model.spread`, 2 KB); section 7.2. One state
> (`pjm_state_bytes()`, now one `Model`) is 2,621,008 bytes on arm64 (+109,572). The encoder never touches `s1c` or
> `spread`.

> CLAUDE 2026-12-17 (lane F): what changed with lane E (lanes/E-verify.md, finding 3; `pjm.h` has the same note).
> - **Allocation.** `pjm_enc_ws()` takes an optional work area; with one (the P4J2 frame passes the tail of its
>   sort-order buffer) the encoder allocates nothing. `pjm_dec()`, `pjm_enc()` and `pjm_enc_preset()` still
>   allocate the state per call.
> - **Initialisation.** The state is not zeroed. `model_init()` writes every field the preset reads and nothing
>   else: the shared tables for all presets, `t2` and `tr` for strong, the final maps for fast and strong. The
>   rest keeps whatever bytes the area held and is never read (the lane E verifier filled the area with 00, FF, A5
>   and random bytes before encoding: same streams). Lite and mix touch about 0.65 MB, fast 1.4 MB, strong 1.7 to
>   2.4 MB.
> - **`t2` sized by the block.** For strong, `t2_bits(n)` is 16 for n up to 512 KiB, 17 up to 1 MiB and 18 above;
>   only those slots are initialised and used (both directions derive it from n). For blocks of at most 1 MiB the
>   strong streams of lane E's code therefore differ from those of lane D's stand-alone probe (`claude/p4j-d`),
>   and neither decoder decodes the other's correctly (by construction; not run): on the 13 panel blocks of at most 1 MiB strong grew 389,688 -> 390,056 B
>   (+0.09%). Lite, mix and fast are byte-identical. The stream's first byte has no mark for this; only the P4J2
>   frame (FORMAT.md, "Version 2") records which code wrote it.

## 3. What the decoder refuses

A leaf-depth table that is not a complete alphabetic code of at most 256 leaves; a first symbol with no leaf; a head
equal to the symbol before it; a length exponent above 31; a run longer than the room left; a stream that is not
consumed exactly or does not land on the coder's flush bytes; a first byte outside `0x40..0x47` (lane G, version
2: a first byte with bit 7 clear or bit 3 set; a K other than `pjm_segments(n)`; shaped bits above K-1 in byte 1;
a segment length under 4 or past the stream; a segment that does not end exactly on its own flush). Reads past the
stream return zero bits and the final length check then fails. It is **not** a checksum: of 9,900 damaged streams,
one decoded to wrong bytes without being refused (section 8). The frame must keep its own integrity check.

## 4. Results in one table (26 target files, 260,344,871 bytes, blocks of 32 MiB)

| Preset | Bytes | vs codec 18 | vs bsc -b32e2p | Encode i/B | Decode i/B |
|---|---:|---:|---:|---:|---:|
| Codex's `runs.h` on the same strings (`ref-runs-h.tsv`) | 73,501,672 | +7.45% | +6.71% | 191 | 157 |
| lite | 69,514,531 | +1.62% | +0.92% | 181 | 182 |
| mix (default) | 68,671,220 | +0.38% | -0.30% | 251 | 254 |
| fast | 68,015,529 | -0.57% | -1.25% | 360 | 357 |
| strong | 67,694,826 | -1.04% | -1.72% | 476 | 476 |
| auto | 67,936,553 | -0.69% | -1.37% | 379 | 380 |

Codec 18: 68,408,418 (one 128 MiB block, with its long-repeat prefilter). bsc 3.4.0 without preprocessing:
68,481,690 at `-b128e2p`, 68,879,622 at `-b32e2p`. bzip3 from the bench rows: 68,211,029 at its default block,
67,578,922 at `-b128`; strong is 0.17% larger than the latter.

Against `runs.h` on the same strings the presets are 5.4% (lite), 6.6% (mix), 7.5% (fast) and 7.9% (strong)
smaller. `runs.h` states "Blocks <= 4 MiB"; it was run here on blocks of up to 32 MiB and every block round-tripped
(`experiments/runs_baseline.c`).

**The lane's target (at or below codec 18's bytes with at most 250 instructions per byte) is not met.** At 250 the
model is 0.38% larger; it reaches codec 18's bytes at about 280. See lanes/D.md for families and files.

## 5. Constants (all inherited from the first run, none re-derived)

`SHAPE_MIN` 2^17; `FLOOR_SHIFT` 12; `T2_BITS` 18; counter limits 60 (`t1`, `t2`, `la`) and 30 (`lb`, mantissa,
header); fixed rates 1/8 (`t0`) and 1/64 (`tr`); mixer rate shift 15; initial weight 22000/65536; final-map rate
1/64 with 45 knots; skip threshold 1300/65536; auto threshold 0.7 runs per byte. The comment in `pjm.c` says they
were chosen on the development panel. No held-out data was used, so they may be over-fitted to it.

## 6. Tried and rejected

Development subset for 6.2 to 6.7: 14 block-sorted strings, 59.7 MB (webster's second block, ooffice-x86,
users_noindex_16k.db, genomics, hubble, loghub_all, canterbury tar, kennedy.xls, silesia xml 1m, bf16 weights,
akiyo's second block, AppleGothic, loghub-1m, the parquet file). Baseline there: lite 19,086,011 bytes at 183/184
encode/decode instructions per byte; mix 18,867,100 at 256/258; strong 18,608,486 at 480/481.

### 6.1 Testing the most recent symbols before walking the tree (first run's estimator `exp1`, re-run)

"Is the head `c1`? is it `c2`? …", each with contexts of its own, then the tree for the rest. Quick panel plus
webster's first 4 MiB, estimated bytes against codec 18 (for the 4 MiB block the reference is the whole `kolmo -8`,
see `experiments/README.md`): no candidate test +1.05%, one +1.36%, two +2.74%, three +3.37%. It would also save
little work: only 33% of heads on webster are the most recent other symbol, 14% on owid_co2.db. **Rejected.**

### 6.2 Recency state as the context of the by-node counter

`t0` indexed by where `c1` (3 values), or `c1` and `c2` (9), or those and the recency slot (36) sit at the node.

| Variant | lite bytes | lite enc/dec | mix bytes | mix enc/dec |
|---|---:|---:|---:|---:|
| baseline | 19,086,011 | 183/184 | 18,867,100 | 256/258 |
| by `c1` | 19,063,048 | 196/203 | 18,865,218 | 268/272 |
| by `c1`, `c2` | 19,094,826 | 212/206 | 18,896,102 | 283/284 |
| by `c1`, `c2`, slot | 19,197,267 | 219/211 | 18,979,742 | 291/290 |

At best 0.12% smaller for 7 to 11% more work. A counter at rate 1/8 per node already tracks which symbols were
recent. **Rejected.**

### 6.3 Mixing weights chosen by the recency state of `c1`

On top of 6.2 (by `c1`, `c2`): mix 18,897,432 at 294/294. No gain. **Rejected.**

### 6.4 A symbol-pair context for the first length step

`lc[c1][cur]`, 65,536 adaptive counters, as a third prediction: mix 18,862,334 at 274/284 (-0.03% for 7 to 10% more
work); strong 18,604,360 at 499/497. In place of `la`: mix 18,899,752. **Rejected.** The first length step costs
0.73 bits per run on webster against 0.87 for its plain frequencies; contexts of this kind buy little.

### 6.5 One counter per head decision, for noise-like blocks

`t1` alone, no averaging. On five blocks (gguf's second block, bf16 weights, hubble, parquet, ooffice-x86):
13,110,965 bytes at 300/309 against lite's 12,854,912 at 357/373. Per block it is smaller than lite on gguf's
second block (4,820,472 against 4,841,444) and on the bf16 weights (2,841,532 against 2,852,071), and larger on
the other four tried: hubble +3.5%, parquet +4.9%, ooffice-x86 +7.9%, gguf's first block +1.0% (19,831,232 against
19,641,385). Move-to-front rank statistics do not tell the two groups apart. **Rejected** as a preset; it is one
more point on the same size-against-work curve.

### 6.6 A constant-size store for short runs in the decoder

`memset(x, c, 16)` when the run is at most 16 bytes and 16 bytes of room remain. Same bytes; decode instructions per
byte went **up**: lite 183.8 to 185.3, mix 258.2 to 259.7, strong 480.9 to 482.8. **Rejected.**

### 6.7 Per-block choice of preset by runs per byte (`frontier.py`)

Best rule found under each cap on instructions per byte, against codec 18: 250, +0.46%; 280, +0.01%; 300, -0.16%;
330, -0.48%. Under 250 no rule beats plain mix by enough to matter. The thresholds are fitted to 29 blocks, so
none was adopted.

### 6.8 Gating a decision on one confident counter (first run's estimator `exp6`, re-run)

Coding from one mature counter alone when it is confident, and skipping the rest. Estimated total against codec 18
on the quick panel plus webster's first 4 MiB: +1.22% without the gate; +1.21% when the counter is within 1/256 or
1/128 of certainty; +1.23% at 1/64; +1.34% at 1/32. At 1/64 it applied to 576,194 of 17.6 million decisions on
webster's second block (3.3%). Head decisions carry 0.5 to 0.8 bits each; few are near certain. Not adopted. (That
estimator's default configuration sits between lite and mix; it is not one of the shipped presets.)

## 7. Where the instructions go

Read from the compiled decoder of the one-counter experiment of 6.5 (arm64, `-O3`): a tree decision coded from a
single adaptive counter is 38 instructions on the path with no renormalisation. That is the floor of this design.

Decode instructions divided by all coded decisions on webster's second block (17,637,777: head, length steps and
mantissa bits; per-run overhead included): 57 for lite, 80 for mix, 111 for fast, 143 for strong.

The five noise-like blocks (more than 0.7 runs per byte: both gguf blocks, bf16 weights, hubble, parquet) are 19% of
the input, 44% of the output and about 40% of the instructions in every preset: 369/385 instructions per byte in
lite, 522/541 in mix. The other 24 blocks cost 136/134 in lite and 186/185 in mix. Noise-like blocks take five to
seven binary decisions per byte; even the one-counter variant of 6.5 measured 300/309 on them. Bringing them well
under 250 needs fewer steps per byte (section 9).

### 7.1 Encoder speed (lane J, CLAUDE 2026-12-18)

All numbers are cycles per input byte of the model stage alone (`pjcyc`, user+system cycles from the kernel, the
median of three runs), on lane G's four block-sorted test strings (webster, owid_co2.db, bf16 weights, akiyo; 71 MB),
arm64, `-O3 -mcpu=native`, on a shared machine (load 5 to 7; two runs of the same binary differ by up to 2%).
Lane G's code (round 2) against lane J's, run back to back:

| Preset | encode before | encode after | change | decode before | decode after | change |
|---|---:|---:|---:|---:|---:|---:|
| lite | 41.95 | 32.80 | -21.8% | 58.55 | 55.05 | -6.0% |
| mix | 57.90 | 46.00 | -20.6% | 71.15 | 69.70 | -2.0% |
| fast | 71.00 | 57.00 | -19.7% | 98.60 | 96.40 | -2.2% |
| strong | 93.00 | 81.95 | -11.9% | 139.00 | 134.05 | -3.6% |

Sizes are unchanged to the byte (every preset, all 33 panel strings, 1 and 4 threads).

**Where the encoder's cycles went (lite, before).** Taking parts out one at a time: counting and initialisation 3.5
c/B; the skeleton of the walk without predictions or coder 24.2; with the predictions and updates but no coder 29.1;
the whole 41.9. The coder alone, replaying the recorded decisions in a tight loop, cost 22.5 c/B, about 9 cycles per
decision: each decision's interval depends on the previous one (subtract, multiply, shift, add, select: about 7
cycles of latency) plus the occasional mispredicted renormalisation. The encoder ran at about 5 instructions per
cycle, so it was bound both by that chain and by instruction count; mispredicted loop exits (the run-length scan,
the exponent loop, the length class and recency comparisons) added about 13%.

**What changed (each step measured on its own, same bytes):**
1. *Path table.* The encoder walked the symbol tree from the root comparing the symbol with each node's range. It
   now reads the nodes of the path from a table built with the tree (`Model.path`, 256 x MAX_DEPTH bytes). Lite -6%,
   mix -4%, fast -3%.
2. *Decision queue.* The model appends (probability, bit) to a queue and the coder codes the decision appended 8
   calls earlier, so the coder's chain no longer waits for the current prediction and the core overlaps the two.
   Entries are `p << 48 | bit`; `(hi - lo) * p >> 16` is then the high half of a 64 x 64 multiply (proof in
   `pjm.c`), one instruction fewer on the chain. Lags of 8, 16, 32 and 128 performed within the noise of each
   other (4 was run once only); 8 is used. Lite -8%, mix -7%, fast -8%; the high-half multiply itself was within
   the noise.
3. *Branch-free small steps.* The run length by an 8-byte XOR and count-trailing-zeros scan (a byte loop is the
   scalar twin, used with `P4J_SCALAR`, big-endian and non-GCC builds), its exponent by count-leading-zeros, the
   length class from a 33-entry table, the recency update with selects (lite skips it: lite never reads it). -4 to
   -5%.
4. *Skip rule by mask in the encoder* (`PJM_ENC_MASK`): mix -8%, fast -4%; strong within the noise, so strong keeps
   the branch.
5. *Header and first symbol* of a segment are queued and coded in bulk (no change measured; needed by step 2).

**Tried and dropped.**
- *SIMD.* Every prediction is a chain of table gathers (stretch of two or four counters, squash, the counters'
  reciprocal step, the final map); NEON has no gather, and the decisions of one walk depend on each other through
  the tree. No vector form was found that does not cost more than it saves. Nothing vectorised, so no scalar twin is
  needed beyond the run-length scan.
- *Lock-step of the K segments in one encoder thread.* Not built: the encoder is now bound by instruction count
  more than by latency (about 5 IPC), and a mispredicted branch in either stream stalls both.
- *A (low, range) coder* instead of (low, high), and plain multiply-and-shift instead of the high-half multiply:
  no shorter chain, no measurable difference.
- *Branch-free renormalisation:* estimated break-even (renormalisation is rare and well predicted).
- *Two passes per run* (predict all, then code all): the sum of the passes cost more than the fused loop.

**Targets of the lane.** Lite <= 32 c/B: missed (32.8). Mix <= 43: missed (46.0). Fast -15%: met (-19.7%). Decode no
slower: met (every preset is slightly faster).

**Decode of fast (target -15%, missed: -2%).** Three attempts, all same bytes:
- *Final map on the chosen child only* (`PJM_DEC_LATE_APM`): 14% fewer decode instructions, 10% MORE cycles. The
  fast decoder is bound by the latency from a decision to the next prediction, not by instruction count.
- *A shorter final-map expression* (one rounding step instead of two; proven equal): no change in cycles,
  instructions slightly up. Removed.
- *Grandchild ids loaded one level ahead* (`PJM_DEC_GRAND`): lite -4%, mix -2.7%, fast 0%, strong +2%. Kept for lite
  and mix only.
A -15% fast decode needs a shorter decision-to-prediction chain: for example predicting two levels ahead (four
grandchildren) or a cheaper final map, which changes the bytes. Not done.

### 7.2 Decoder speed and fixed costs (lane Q, CLAUDE 2026-12-18)

Cycles per input byte of the model stage alone (`pjcyc`, user+system cycles, median of three alternations of three
repetitions, base and new run back to back), on four block-sorted strings (webster's second block, owid_co2.db,
bf16 weights, akiyo; 45.6 MB), arm64, `-O3 -mcpu=native`, machine shared but quiet (load about 3). Base = lane J /
round 3 (`7514f1ad`):

| Preset | decode before | decode after | change | decode instr/B before -> after | encode before -> after |
|---|---:|---:|---:|---:|---:|
| lite | 60.4 | 51.0 | -15.6% | 235.3 -> 217.1 | 35.0 -> 35.1 |
| mix | 75.8 | 70.3 | -7.3% | 386.9 -> 353.5 | 49.4 -> 49.4 |
| fast | 107.6 | 97.7 | -9.2% | 495.9 -> 488.8 | 62.5 -> 62.3 |
| strong | 148.3 | 148.3 | 0% | 786.1 -> 786.3 | 88.4 -> 88.6 |

Same bytes in every preset (175 streams: 33 strings and two tiny inputs x 5 presets, encoder at 1 and 4 threads,
work area pre-filled with 00, FF and A5; decoded at 1 and 4 threads).

**Where the decode cycles go (before).** A regression of decode cycles on decision counts over the 33 strings
(fast): about 37.5 cycles per tree level of a run head (79% of the decode), 43 per run, 48 per later length step;
lite 20.9 and mix 26.1 per tree level. The final map of fast's head costs about 22 of its 107 c/B. Removing every
head update made lite only 20% faster, decoding two or four segments in lock step made fast 5 to 6% slower, and a
two-level look-ahead (four grandchildren predicted per level) cost +60% instructions and +22% cycles. So the decoder
is bound by the latency of one tree level (decision -> chosen child -> its prediction), not by its instruction count
or by memory.

**What changed (same bytes; `pjm.c`, "THE LEAN DECODER WALK").** Stretch caches next to the counters (`Node.s0c`,
`Model.s1c`), so a prediction no longer waits for a counter load and then a table load; a prediction carried in two
registers; for fast the recency state carried down the walk (`t90`, `spread`) instead of read from `ins` (64 KiB no
longer built); the skip rule by mask for fast too; the two final-map knots as one 32-bit word; lite's decoder skips
the recency list (lite never reads it) and writes runs with 8-byte stores.

**Fixed cost per call** (2-byte block, thousands of instructions, encode / decode): lite 241 / 231 -> 60 / 56; mix
241 / 231 -> 60 / 57; fast 303 / 321 -> 124 / 134; strong 325 / 343 -> 146 / 167. The constant tables are now built
at build time (`pjm_tables.h`, section 2.6). What remains is listed in section 9 ("Small blocks").

**Targets of the lane.** Lite decode -15%: met (-15.6%). Mix decode -8%: missed narrowly (-7.3% here, -8.0% in an
earlier run of the same code; the whole codec gains less, lanes/Q.md). Fast decode -15%: missed (-9.2%). Mix encode
46 -> 43: not reached (no change). No stream change was made: the byte-changing route (allowed for fast, strong and
auto within +0.05% for at least 20% fewer cycles) cannot pay; removing fast's head final map altogether, which
costs +1% in bytes, saves only 21% of the decode cycles.

**Tried and not kept** (each measured back to back): lock step of 2 and 4 segments (+5 to 6%); two-level
look-ahead (+22%); the coder on an offset interval (r = hi - lo, d = code - lo; +2.5%); the walk as an out-of-line
function; branch-free leaf handling (+2.5%); the clamp as an unlikely branch (+2%); a cached product w0 * s0 (+1%);
8-byte run stores for mix and fast (within noise); stretch caches in the mix ENCODER (+10% instructions, no gain).
One trap, found by bisection: setting `Node.aptoff` in `nodes_init()` for every preset (one store, inlined into
every decoder) changed the strong decoder's register allocation and cost it 5.6% more instructions; it is now set
for the lean fast decoder only.

### 7.3 Encoder counting pass and tried routes (lane W, CLAUDE 2026-12-24)

`pjcyc` on the 33 block-sorted strings of `mkbwt.sh` (32 MiB blocks, 269,390,103 bytes), model alone, `-O3` as
`build.sh`, minimum of three per string, whole-input totals, base (p4j-sf's model) and new back to back on a shared
machine (load 3 to 7):

| change | lite encode before | after | instructions/B |
|---|---:|---:|---:|
| `choose_depths()` counting pass without a branch per run (kept) | 43.21 c/B (11,639 Mc) | 41.90 (11,288 Mc) | 194.3 -> 193.5 |
| `enc_code()` interval update by selects instead of the branch on the queued bit (dropped) | 42.43 | 47.39 | 193.6 -> 218.1 |

The counting pass: lane D's loop branched once per run (`if (c != prev) ...`), which the predictor cannot know on
block-sorted data (0.06 to 1 runs per byte). Every byte now adds (x[i] != x[i-1]) to its own value's cell, in four
tables used in turn so that the adds inside a run do not wait on each other's stores; w[] and the run count are lane
D's, so the trees and the bytes are unchanged (test.sh 13 of 13). Decode is untouched (62.5 c/B lite either way).

The select form of the coder's interval update costs a dependent select on the coder's chain in every decision and
more instructions; the branch it replaces is on a bit read from the queue 8 decisions after it was computed, and is
cheaper even with its mispredictions. Coding two queued decisions per renormalisation check changes the bytes (the
next step's range differs when a shift is postponed), so it was not tried.

### 7.4 Decoder prefetch: measured and dropped (lane D2, CLAUDE 2026-12-24)

Round 6 (plan/ROUND6.md, lane D2) tried software prefetch in the decoder: no values computed ahead, same bytes
(Mowry, Lam and Gupta, ASPLOS 1992; Chen, Ailamaki, Gibbons and Mowry, ACM TODS 2007). Three places were tried:
- (a) the four grandchildren's final-map (`apt`) rows, one tree level ahead (fast);
- (b) the decoded symbol's rows at `lean_walk()`'s return;
- (c) the next exponent step's and the mantissa's cells in the length loop.

Method: `pjcyc` on the 33 strings, flags of the bench binaries, three alternated rounds with an A/A arm
(`probes-d2/`). Fast decode against 117.2-117.8 c/B and 592.8 instructions per byte:

| variant | decode cycles |
|---|---:|
| (a), 8 prefetches per level | +20.8% |
| (a), 4 per level | +9.9% |
| the children's rows at the level's start | +10.3% |
| the grandchildren's `s1c` cells | +5.2% |
| (b) | +0.85% |
| (c) | +0.4% |

In lite and mix, (b) and (c) moved by -0.1% to +1.5%, inside or near the A/A spread.

Reason: the fast decoder already runs at about 5 instructions per cycle, and its tables hit the cache. Each prefetch
and its address arithmetic costs about as many cycles as the instructions it adds; there is no miss latency for it
to hide. Nothing was kept, and `pjm.c` is unchanged. The patch and the runs are in `probes-d2/` (`d2_prefetch.patch`,
`run_gate2.sh`, `logs/`) and `lanes/D2.md`.

Not tried: 128-byte-aligned `apt` rows (ROUND6 step 4, +0.26 MiB per fast state, owner decision 2). These results do
not suggest that row alignment would help either.

### 7.6 Decoder placement and per-run work (lane DR, CLAUDE 2026-12-25)

The specialised decoders start on a 64-byte boundary (`PJM_DEC_ALIGN`, pjm.c above PJM_SPECIALISE). Before that,
their placement depended on the size of everything linked before pjm.c, and identical machine code measured up to
1-2% apart per file between builds (lanes/P0.md, D1.md, R6FIX-verify.md, DR.md). Measured on a quiet machine
(two bench.py sessions, both orders, A/A arm) the alignment itself changes nothing: within +-0.2% of the unaligned
build in every preset except auto (+0.5%, A/A +0.3%), all under the noise threshold. It is kept for the fixed
placement, not for speed. The one-thread decode gap of mix and fast to p4j-rf (+0.5%, +0.6%) is on the files that
take the fused links path (fewer instructions, more cycles).

Per-run work of the decoder (lane DR's fit on the 33 block-sorted strings, lane Q's method; DR.md): lite spends 85%
of its model decode cycles in head decisions (about 20.7 cycles each) and 15.5% in runs and length steps (12.6 per
run, 51 per unit of the exponent e); fast 82% / 17.6%; mix 70% / 31%.

### 7.7 The fast links decoder's coder in registers (lane DC, CLAUDE 2026-12-26)

Where the coder lived (otool of p4j-r7c): the column decoder dec_fast and lite/mix's links decoders keep the arithmetic
coder's lo, hi and code in registers; fast's links decoders (dec_fast_lp, dec_fast_lc) kept them in the stack SegL,
with 2 loads and 1 store on the coder's chain at every head level and every length decision. The cause was not the
coder's code but the links writer's slow path: for fast and strong, links_slow_g() called links_seek(&one), which the
compiler did not inline, so the SegL's address escaped and everything in it stayed in memory. Lite and mix used the
by-value form (links_slow() returns the row and the next event; links_set() inlined), chosen in round 6 for its
instruction count (lanes/D1.md, "Writers").

Fast now takes that form too (PJM_LK_HOT includes fast; strong keeps links_seek()). Nothing else changes in the
writers: the same entries, the same bytes. Model decoder alone, paired A/B in one process in both orders
(probes-dc/pjlpair.c; fast, the 12 strings that take the fused path): -2.6% cycles for +1.7% instructions. The
decoder's recency update in the encoder's branch-free form (PJM_DEC_RSEL, fast; lane J's form, lane DR's candidate)
adds -1.0%; the two together -3.1%. Copying the coder into a local Coder per head walk or per run (the brief's first
idea) is not needed once the SegL does not escape, and measured slower while it did.

Tried and dropped (lanes/DC.md): the first renormalisation byte by selects (+1.1%); 8-byte run stores for fast's
column path (PJM_DEC_FILL8; the two orders agreed once at -2.1% and disagreed on the repeat, within the A/A spread);
and a likely-child head walk that predicts only the child the decision's own p favours and the other one after a
miss (speculative precomputation of the likelier outcome, Roth and Sohi, HPCA 2001; p from Mahoney 2005's adaptive
probability map): -10.9% instructions but +33% cycles, because the miss branch depends on the decoded bit and puts a
branch miss and a whole prediction on the coder's chain, which lane G's two-child look-ahead hides; gated to confident
decisions it was still +6.4%.

### 7.8 The encoder's own run loop (lane EL, CLAUDE 2026-12-26)

Round 8 (plan/ROUND8.md, lane EL) gave the encoder of lite and mix (and of fast, built with `-DPJM_EL_FAST=1`) a run
loop of its own, `seg_run_enc()` (pjm.c, block "THE ENCODER'S OWN RUN LOOP"), called from `seg_encode()`. seg_run()
stays the one definition of the model: the decoders, strong and (by default) fast still use it, and so would fast
trees deeper than LEAN_MAXD (21; choose_depths()'s floored weights gave at most 13 levels on the 33 strings and on 40
generated skewed inputs). Same decisions, same order, same arithmetic, same queue lag (PJM_ENC_LAG 8): the bytes are
identical, and every function except enc_lite and enc_mix compiles to the same instructions as in p4j-r7c.

Where the instructions went before (lane EL step 0, least squares over the 33 block-sorted strings; the decisions per
input byte are 0.4197 runs, 2.6598 head levels and 0.0919 later exponent steps):

| preset | instr/B | per head level | per run | per unit of e | head levels' share of cycles |
|---|---:|---:|---:|---:|---:|
| lite | 193.6 | 51.6 | 96.7 | 92.7 | 70.8% |
| mix | 310.3 | 81.1 | 176.1 | 148.9 | 70.9% |
| fast | 420.4 | 116.3 | 208.5 | 179.1 | 78.8% |

The compiled seg_run() kept more values live than the core has registers: in fast's head loop four stack reloads (the
stretch table, `ins`, c2, `apt`), four register moves and seven re-materialised constants per level, plus `apt_row()`'s
three `ins` loads and two multiply-adds. Lane J's take-out split (coder / predictions and updates / skeleton, cycles per
byte): lite 14.0 / 11.5 / 15.6, mix 14.5 / 29.3 / 16.1, fast 15.0 / 43.2 / 15.9.

What the loop does instead: the coder's interval, queue pointer and output position in locals (struct EncL); fast's
recency state carried down the walk (lane Q's U and Z, from a 2 KiB spread table on the stack built per segment); the
final-map knots as one 32-bit word; the head bit as the top bit of the shifted code word, the walk driven by the path
pointer; the first exponent step before the step loop; lite with its own statements only (no weights, no skip rule,
no recency list); mix with the recency list packed into one word (fast measured worse with it, so it is per preset).
Tried and dropped: the head walk out of line (+3% instructions), the update targets from a sign mask (no change), the
first output byte of the renormalisation without a branch (+15-24% instructions, slower in every preset).

After (instructions per byte; per head level / per run by the same fit): lite 185.3 (50.7 / 83.9), mix 298.3 (79.7 /
154.4), fast 395.8 (108.9 / 205.9). Streams identical on the 33 strings and 40 generated skewed strings in every
preset.

Cycles (elcyc, encoder only, 33 strings, five alternated rounds of three repetitions with an A/A arm, quiet machine,
load1 3.2-4.4, probes-el/logs/gate-q2/):

| preset | base c/B | new c/B | change | A/A | instructions |
|---|---:|---:|---:|---:|---:|
| lite | 40.88 | 39.29 | -3.88% | +0.01% | -4.35% |
| mix | 58.35 | 56.73 | -2.78% | +0.15% | -3.91% |
| fast | 73.92 | 73.01 | -1.23% | +0.11% | -5.88% |

Fast gained least though it lost the most instructions: what was removed (stack reloads, register moves, constants,
the `ins` loads) is nearly free on this core, which already ran fast's walk at 5.7 instructions per cycle; its
cycles are in the dependent work per level and the unpredictable branches (loop exit per run, renormalisation). The
step-1 gate asked -3% for fast, so fast keeps seg_run() by default (`-DPJM_EL_FAST=1` builds its path; same bytes);
lite and mix take the new loop. Whole 1T encode on the 30-file panel (two bench.py sessions, A/A arm): lite -1.89% / -1.37%, mix
-1.12% / -1.25%. The 448 bytes of new text shift __TEXT,__const so that SQ_KNOT straddles a 16 KiB page: one clean
image page more in ru_maxrss on many cells, encoder and decoder alike (footprint unchanged; lanes/EL.md, "Memory").

### 7.9 Run-head counts from the sort (lane BF, CLAUDE 2026-12-26)

The encoder's counting pass (`choose_depths()`, lane W's W3a form) cost 1.43 c/B of lite's model encode and 1.49 of
fast's (`probes-bf/bfcyc.c` on the 33 strings, counts handed in against counted, A/A arm; 6.75 instructions per byte).
phase4j's sort writes every column byte in its last right-to-left sweep (sort.c, lane H's H1), so on one thread that
sweep now also counts, per PJM segment, the runs of every byte (`bf_emit_counted()`): +7 instructions per slot, no
measurable cycles. `pjm_enc_tx_counted()` takes the counts and `depths_from_counts()` turns them into the tree with
choose_depths()'s code after its counting block, so the trees, and the bytes, are the same. Without counts (the
threaded sort, the parallel segment path, other callers) nothing changes. The counts' definition is exactly
choose_depths()'s w[c] (the first byte of a segment heads a run); a BF_CHECK build verifies counts, depths, heads, run
count and `shaped` on every counted segment. Numbers and proofs: CHANGES.md "Lane BF", lanes/BF.md.

### 7.10 The fast column decoder's own head walk (lane HW, CLAUDE 2026-12-26)

Fast's column decoder (dec_fast) spent most of its model time in lean_walk()'s head loop, which on p4j-r8 held more
values than the core's registers: 221 instructions and 34 stack accesses per loop iteration (otool), the grandchildren
ids, the table bases and the recency states going through the stack. `hw_walk_fast()` is lean_walk() for fast's
decoders (column: PJM_HW_* switches; links: PJM_HW_LK_* switches; lean_walk() calls it for `dec == 1` and, under
PJM_HW_LK, for the links decoders `dec == 2, 3`); same model, same arithmetic, same decisions, so the same bytes.
(CLAUDE 2026-12-27 (lane R10): this sentence said "column decoder only"; the links decoders take it too, as the rest of
this section says: R9-verify-review finding N1.)
Kept (PJM_HW_G, _CLAMP, _P1): the grandchildren as one 32-bit load per child (child[0] | child[1] << 16) and one select
after the decision; the stretch clamp as two selects with the lower bound first; and the interpolation's pm + a0 + 1
formed while the multiply runs. The loop is 213 instructions with 26 stack accesses; on the 33 block-sorted strings
fast's model decode is 1.7% fewer cycles in the column mode (pjlpair, both orders, A/A +0.2%), 598.2 -> 580.7
instructions per byte. Dropped, measured: one base for the four tables (+0.8%), the final-map address from the node
array (+1.4%), the recency state recomputed after the decision (with the grandchildren word it was spilled: +5.5%),
separate mixer products (+0.2%). The links decoders (dec_fast_lp/lc) were slower with that set (plain +0.8%,
compact +0.4%), so they take hw_walk_fast() with their own set (PJM_HW_LK_*): the recency state recomputed after the
decision (U & ~(Bk ^ m), not kept across it), the mixer's two products formed separately, the clamp as two selects;
their loop goes from 225 instructions / 30 stack accesses to 169 / 19, and fast's model decode -1.7% (plain
links) and -1.4% (compact) cycles on the 33 strings (CLAUDE 2026-12-27 (lane R10): two figures, one per links mode,
not a change from one to the other; R9-verify-review N2). A memset-free run writer and a decoder-only len_bit() (part B) and mode 4 for column
links above 2^24 rows (part C) were measured and not kept (patches in probes-hw/). Numbers: CHANGES.md "Lane HW",
lanes/HW.md.

### 7.12 The encoders' coder: forms measured and not kept (lane LC, CLAUDE 2026-12-27)

The encoders' coder is p4j-r9's (section 7.1, lane J's queue): r = hi - lo, t = umulh(r, p << 48 | bit), a select,
and a branched renormalisation. Two other forms code the same bytes and were measured (patch and proofs in
`probes-lc/`; numbers CHANGES.md "Lane LC", lanes/LC.md):
- (lo, r) with the entry E = bit ? p << 48 | 1 : ~(p << 48): umulh(r, ~(p << 48)) = r - 1 - t for 1 <= r < 2^32
  (proved in the patch; checked exhaustively over p), so r' = umulh(r, E) for both bits and the range's
  loop-carried chain is one multiply-high. Alone, on lane J's recorded queues, the coder is 19% fewer cycles per
  decision. Inside the encoder it is slower (elcyc: lite +3.3%, mix +2.3%): the loop is not limited by that chain
  (the model's own work runs beside it), and the form costs three to four instructions per decision more (lo + r for
  the renormalisation test, r - r' for a coded 0).
- The first renormalisation step without a branch (store the byte at pos always, advance pos by the condition, shift
  lo and hi by selects or by 0 or 8 bits, a rarely taken loop for further steps): 10-11 more instructions per
  decision and the test on the range's chain. Lite -0.2% (selects) and +13.5% (shifts, disturbed session), mix
  -2.7%. The mispredicts are real (renormalisation on a fixed schedule: lite -17.7%, mix -11.8%, wrong bytes), but
  no branch-free form recovers more than a small part of them in lite.
The step-0 gate (lite -2.0% and fast -1.0%) failed, so neither form is in the codec.

## 8. Tests (`test.sh`, logs summarised in lanes/D.md)

| Step | What | Normal build | AddressSanitizer + UBSan |
|---|---|---|---|
| seeds | 4,000 inputs of 0 to 4,096 bytes and 64 of 131,072 to 400,000, 5 presets, capacity checks | pass | pass |
| roundtrip | the 33 block-sorted strings of the 30 panel files, 5 presets, capacity checks up to 8 MiB | pass | pass |
| corrupt | 300 damaged streams per string, 9,900 in all | 9,884 refused, 15 mutations left the stream unchanged, 1 decoded to other bytes, 0 guard damage | the same, 0 sanitizer reports |

The damaged-stream step uses the first 256 KiB of blocks larger than that, so it does not exercise damage deep inside
a 32 MiB block.

CLAUDE 2026-12-18 (lane Q): `test.sh` has a thirteenth step, `tables`: the committed `pjm_tables.h` must equal what
`gentables` prints from `pjm.c`'s `tables_init()`. All thirteen steps pass with lane Q's code (lanes/Q.md).

## 9. Not done

- **The 250-instruction target at codec 18's size.** Missed by 0.38% in bytes or by about 12% in work.
- **A preset near 120.** The cheapest preset is 181/182. It is 136/134 on the 24 blocks that are not noise-like.
- **Noise-like blocks.** They need fewer, cheaper steps per byte, for example adaptive 16-symbol models coded two
  steps per byte (Giesen 2015; the programme's literature survey, section 6.2). Not started.
- **Small blocks.** Two separate costs, both measured:
  - Every call initialises the whole state before the first byte: about 0.31 million instructions in lite and mix,
    0.39 in fast, 0.49 in strong (the 360-byte panel block costs 850 to 1,370 per byte). On a 16 KB block that is 19
    to 30 instructions per byte. Size the tables to the block, or initialise lazily.
    (CLAUDE 2026-12-17, lane F: "the whole state" means every table the preset reads, section 2.6. Lane E sized
    strong's `t2` by the block, which removes up to 0.75 MB of its initialisation on blocks up to 512 KiB; the
    rest is still initialised eagerly, nothing lazily.)
    (CLAUDE 2026-12-18, lane Q: measured on a 2-byte block, the fixed cost per call is now 57 to 60 thousand
    instructions in lite and mix (was 231 to 241 thousand), 124 to 134 thousand in fast (was 303 to 321) and 146 to
    167 thousand in strong (was 325 to 343): the constant tables are built at build time (section 2.6). What
    remains: the plain tree of a block under 131,072 bytes (255 nodes, about 20 thousand instructions), the
    length tables, and for fast and strong the final maps of every node (255 x 27 rows of 90 bytes, 620 KB,
    about 47 thousand cycles). Initialising those lazily needs a test per tree level in the decoder's hot loop;
    not done. Section 7.2.)
  - Blocks under 131,072 bytes use the 8-level byte tree, eight decisions per head. loghub-16k decodes at 130
    (lite) to 314 (strong) instructions per byte; loghub-1m, with a similar run density, at 64 to 162. A shaped
    tree for small blocks would need a cheaper header than 256 five-bit depths.
- **Text at one preset.** On webster as a single block strong is +0.32% against codec 18 and mix +2.35%; the order-2
  prediction and the final map carry the difference and are the expensive parts.
- **Held-out data.** Every constant and every number here comes from the development panel.
- **Frame integration, primary row, threads, timings.** Other lanes; instruction counts are proxies, not timings.
- No SIMD path and no interleaved or segmented coding (survey, section 6.3) was tried.
  (CLAUDE 2026-12-18, lane J: segmented coding came with lane G; SIMD was examined in lane J and rejected,
  section 7.1.)

## 10. Provenance

- Read in the second run: the BRIEF, the plan, `understand/p4b.md` (which reports the stopped engineer's
  `model_probe.c`), `understand/LITERATURE-PERF.md` sections 5 and 6, `bench/bench.py`, the panels and rows, Codex's
  `phase4b/runs.h` and `transform.h`, and the declaration of `b4_inverse`. Compiled without being read:
  `phase4b/sort.c`, `phase4b/inverse.c`, `src/algo/par.c`.
- None of the derived files of BRIEF rule 3, no Codex archive branch, and no source of bsc, libbsc, libsais, bzip3,
  bzip2, divsufsort or zstd was opened in the second run. bsc 3.4.0 was run as an installed binary for reference
  sizes. The first run left no record of what it opened; its file header states literature only.
- The papers are cited from the programme's survey (`understand/LITERATURE-PERF.md`); the second run did not
  re-open them.
- **For the provenance reviewer.** The adaptive counter (22-bit probability and 10-bit count in one word, step
  `1/(n+1.5)` from a reciprocal table), the stretch table built by inverting squash, the weight update and the
  interpolated final map follow Mahoney's published descriptions and resemble his `lpaq`/ZPAQ programs in layout.
  They are not from any library on the BRIEF's list, but the resemblance is to specific programs as well as to the
  text, so it is flagged here.
- **Binarisation.** By the descriptions in the programme's survey, bsc is a rank and run coder with adaptive mixing
  and bzip3 mixes bitwise straight over the column, eight decisions per byte. PJM's per-block alphabetic tree of
  run heads by weight bisection is neither. This rests on those descriptions only: the sources were not read, so a
  resemblance cannot be ruled out by this lane.

## 11. Sources

- Abel, "Post BWT stages of the Burrows-Wheeler compression algorithm", Software: Practice and Experience 40(9), 2010.
- Fenwick, "Block sorting text compression", ACSC 1996; "Burrows-Wheeler compression: principles and reflections",
  Theoretical Computer Science 387(3), 2007.
- Giesen, "Models for adaptive arithmetic coding", 2015.
- Gilbert and Moore, "Variable-length binary encodings", Bell System Technical Journal 38, 1959.
- Mahoney, "Adaptive weighing of context models for lossless data compression", Florida Tech CS-2005-16, 2005;
  "Data Compression Explained", 2010, sections 3.2, 4.3 and 5.5.
- Mattern, "Mixing strategies in data compression", DCC 2012.
- Mehlhorn, "A best possible bound for the weighted path length of binary search trees", SIAM J. Comput. 6(2), 1977.
- Steele, Lea and Flood, "Fast splittable pseudorandom number generators", OOPSLA 2014 (test generator only).

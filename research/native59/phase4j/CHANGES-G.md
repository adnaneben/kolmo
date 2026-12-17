# phase4j lane G: the PJM model, cheaper in cycles (Claude, 2026-12-17/18)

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

## 1. Where the decode cycles went (lane F's model, measured before any change)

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

## 2. Changes kept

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

## 3. Results

### Model alone: lane F vs lane G, same 4 strings (71.3 MB), back to back (`build/g/abfinal.txt`)

| preset | enc c/B F → G | dec c/B F → G | dec change | dec i/B F → G | bytes F → G |
|---|---|---|---:|---|---|
| lite | 40.6 → 41.9 | 83.7 → 58.3 | **-30.3%** | 143 → 187 | 14540816 → 14535261 |
| mix | 58.9 → 57.7 | 107.0 → 71.2 | **-33.5%** | 198 → 313 | 14331613 → 14324911 |
| fast | 71.8 → 70.3 | 135.6 → 97.8 | **-27.9%** | 278 → 440 | 14159632 → 14165472 |
| strong | 89.9 → 91.9 | 175.3 → 137.0 | **-21.8%** | 377 → 688 | 14064270 → 14062800 |
| auto | 84.6 → 86.2 | 162.7 → 124.6 | **-23.4%** | 345 → 615 | 14076088 → 14074618 |

Decode now retires more instructions (the look-ahead does the work for both children) in fewer cycles. Decode IPC
is 4-5.7.

### Whole codec, `bench.py`, one thread (`rows-p4j-g.tsv`)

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

### Against the targets

| target | result |
|---|---|
| mix decode at or below codec 18 (123.1 c/B on the larger 12) | **met**: 121.7 (c18 measured 136.1 in the same run) |
| fast decode within 20% of codec 18 | **met against the same-run c18** (156.3 / 136.1 = +14.8%). **Missed against the quoted 123.1** (+27%). |
| encode no slower for any preset | **missed, model alone:** lite +3.2%, strong +2.2%, auto +1.9%; mix -2.0%, fast -2.1%. In the whole codec this is under the noise (section 4). |
| total bytes within 0.1% | **met**: at most +0.047% (all 30 files); +0.054% for lite on the larger 12 |
| decoder peak at most 4 MiB above p4j-f | **met**: at most +560 KiB (auto, akiyo); most files are lower (down to -576 KiB) |

## 4. Encode, whole codec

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

## 5. Segments and threads (stream version 2)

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

## 6. Small blocks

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

## 7. Tried and dropped (all measured back to back, model alone)

| idea | result |
|---|---|
| Lockstep interleaving of 2 or 4 segments in one thread | +3% to +7% decode (section 5) |
| Root prediction computed before the run length | lite -1.6%, mix +0.5%, fast +4% |
| Branch-free recency update (XA) | lite -3%, mix +0.7%, fast -1%: noise, mixed |
| 8-byte stores for short runs (XB) | lite -2%, mix +2%, fast +1.5%: noise, mixed |
| Mask update for fast/strong | fast +2% |
| `la`/`apl` stored per symbol (`[s][e]`) instead of per step (`[e][s]`) | no change; lane D's order kept |
| Hoisting the head-walk context before the run length | no change (lite encode 42.5 both ways) |

## 8. Proofs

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

## For the integrator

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

## Provenance

- Ideas come from published papers: speculative precomputation (Roth and Sohi 2001) and interleaved entropy coders
  (Giesen 2014), together with lane D's and lane F's code and my own measurements.
- No file on the excluded list was opened. No library-specific technique is used.

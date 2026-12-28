# phase4j: Claude's performance work on Codex's P4B1 (started 2026-12-17)

phase4j is where Claude improves the speed (and later the size) of Codex's Phase 4B research codec **P4B1**
(`research/native59/phase4b`, commit `e998066d`), in the native codec performance programme of 2026-12-17. Goal set by
the owner: beat the stock codec 18, bsc and bzip3. Codex's phase folders (`phase4b` .. `phase4i4bc`) are sealed and
are not edited; everything needed is copied forward here. Every copied file starts with a comment naming its source
file and commit, and every change inside carries a `CLAUDE 2026-12-17:` comment saying what changed and why.
`CHANGES.md` lists each change with its reason and before/after numbers.

## Lane A (this commit): same bytes, faster

The frames are **byte-identical** to P4B1's (same `P4B1` header, same blocks, same modes, same bits); only the
work needed to produce and read them is smaller.

| file | from | status |
|---|---|---|
| `transform.h`, `frame.h`, `inverse.c` | phase4b, unchanged | copies |
| `frame.c` | phase4b | calls the faster run coder; heap bound counts the sorter's second bitmap; passes the acceptance cap to the prefilter |
| `sort.c` | phase4b `sort.c` via the probe `sort_fast.c` | C1-C5: same suffix order, about half the instructions |
| `runs.h` | phase4b `runs.h` via the probe `runs_fast.h` | R1-R5 (+ SSE2 and scalar paths): same bytes, 30-50% fewer instructions |
| `copy.h` | phase4b | C6 rolling hash, C7 early stop: same bytes and verdicts |
| `equiv_test.c` | new | randomized equivalence test against phase4b's sorter, run coder and prefilter |
| `heap_check.c` | new | heap-bound check for macOS (Codex's `heap_probe.c` needs GNU ld `--wrap`) |
| `panel_cmp.sh` | new | whole-frame `cmp` against the P4B1 binary on panel files, then decode with both |
| `build.sh` | new | builds and runs all checks into `build/p4j/` |

Build switch: `-DP4J_SCALAR` forces the portable scalar path of `runs.h` (no NEON, no SSE2). The bytes are the same
on every path.

Checks (`sh research/native59/phase4j/build.sh`, from the repository root):

- `equiv`: `equiv_test` natively (NEON), with `-DP4J_SCALAR`, under `-fsanitize=address,undefined` (both paths), and as
  x86-64 binaries (SSE2 and scalar; run under Rosetta on an arm64 Mac);
- `suite`: Codex's `phase4b/frame_test.c` linked against phase4j; its frame rows must equal Codex's committed evidence
  `phase4b/evidence/final-threads.csv` (native and scalar);
- `ttest`: Codex's `phase4b/transform_test.c` (exhaustive binary strings) against phase4j's sorter;
- `heap`: `frame_test.c -DCHECK_HEAP` with `heap_check.c`: every frame's codec heap stays within `b4_*_heap()`;
- `cli`: the bench command-line binaries (`bench/wrappers/p4b1.c` + `kwrap.h` compiled against phase4j).

The lane report, with exact commands and results, is
`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/A.md` (outside the repository).

## Lane B: choose the block mode by trial (policy `B4_TRIAL` = 6)

A new encoder policy; the frame format and the decoder are unchanged, and Codex's original P4B1 decoder decodes its
frames. Policies 0-5 still give P4B1's bytes exactly. Over the 30 panel files: output -13.6% against policy 4
(97,554,842 -> 84,244,234 B), encode instructions -1.5%, decode instructions +9.2% (blocks moved from KRANS to the
column). Details and numbers: `CHANGES.md` (lane B); report `.../native-perf-20261217/lanes/B.md`.

| file | status |
|---|---|
| `frame.c` | `trial()` (sampled), `exact_trial()` (B4, blocks <= 128 KiB), `copy_pays()` (B2), the `flat` store (B1), the `B4_TRIAL` heap bound |
| `copy.h` | `reduce_until()`: the prefix stop (B3); `reduce()` unchanged in behaviour |
| `frame.h` | `B4_TRIAL` = 6 |
| `cli.c` | new: command-line adapter for the bench shell `kwrap.h`, default policy `B4_TRIAL` (binary `p4j-b`) |
| `equiv_test.c` | part 4: `B4_TRIAL` frames decoded by Codex's phase4b decoder, thread independence, heap budget |
| `trial_heap.c` | new: measured heap of `B4_TRIAL` within `b4_encode_heap()` |
| `panel_cross.sh` | new: every frame of a binary decoded by a reference binary (Codex's p4b1) on the panel |
| `probes-b/` | research probes that informed the design (`mode_oracle`, `sample_probe`, `split_probe`, `prefix_probe`, `trial_probe`); not part of the codec |

Nothing here links a libsais- or libbsc-derived file. Research code: not wired into Kolmo, no codec id.
CLAUDE 2026-12-18 (round-3 verification): `crc.h` (lane L) carries zlib-derived code (`p4j_multmodp()` and
`p4j_x8nmodp()` follow `multmodp()` and `x2nmodp()` of zlib 1.2.12's crc32.c) under zlib's licence, marked in its
header with zlib's notice; the repository's `NOTICE` must list it if the file is ever moved into `src/`.

## Lane C: large blocks and a multi-lane inverse (policy `B4_P4J` = 7, frame P4J1)

A new frame, `FORMAT.md`: one block up to 32 MiB (else equal blocks of at most 32 MiB), 32-bit entry fields, 1/8/16
sampled rows per column block and an inverse that walks all of them interleaved (also with one thread). Mode choice is
lane B's trial. Policies 0-6 are unchanged (P4B1 bytes). Over the 30 panel files against lane B: output -2.05%
(84,244,234 -> 82,513,660 B), encode +1.7% and decode -0.2% instructions; encode peak at or below codec 18 on every
file. Details: `CHANGES.md` (lane C); report `.../native-perf-20261217/lanes/C.md`.

| file | status |
|---|---|
| `FORMAT.md` | new: the P4J1 layout, checks, overhead, memory, threads |
| `frame.c` | P4J1 encoder (`encode_column_j`, `pack_j`), decoder (`prepare_j`, `invert`), bounds; P4B1 paths unchanged |
| `sort.c` | `b4_forward_col()`, rows for any step, C8 (bucket array freed during recursion) |
| `inverse.c` | `chains()`: up to 16 interleaved chains per task |
| `runs.h` | run lengths capped at 2^23-1 (longer runs split; decoder unchanged) |
| `cli.c` | default `B4_P4J` (binary `p4j-c`); `-DP4J_CLI_POLICY=6` gives `p4j-b` |
| `equiv_test.c` | part 5: P4J1 frames, sampled rows, damaged frames, real-size inputs; test-scale twin builds |
| `damage_test.c` | new: flipped and cut P4J1 frames of real files refused (ASan+UBSan) |
| `trial_heap.c` | also `B4_P4J` encode and decode bounds |
| `panel_threads.sh` | new: frames identical at several thread counts, decoded at each |

## Lane E: lane D's model PJM as the column coder (policies 8-12, frame P4J2)

`model/` is lane D's second-stage model PJM (brought in from `claude/p4j-d` unchanged in its own commit, then
adjusted as listed in `CHANGES.md`). Policies `B4_PJM_LITE` (8), `B4_PJM_MIX` (9), `B4_PJM_FAST` (10),
`B4_PJM_STRONG` (11) and `B4_PJM_AUTO` (12, strong or mix per block) write **P4J2** (`FORMAT.md`, "Version 2"): the
P4J1 frame with the BWT column of COLUMN, DIFFERENCE and COPIED_COLUMN blocks coded by PJM instead of the run coder,
and the coder named in entry byte 7. Policies 0-7 are unchanged (policy 7 still writes P4J1 with lane C's bytes).
Mode choice is lane B's trial (the exact trial of blocks up to 128 KiB codes each candidate with the block's coder).
Numbers: `CHANGES.md` (lane E); report `.../native-perf-20261217/lanes/E.md`.

| file | status |
|---|---|
| `model/` | lane D's PJM; `pjm_enc_ws()` (error flag, caller's work area), `t2_bits()`, state fields reordered |
| `FORMAT.md` | version 2 section |
| `frame.h` | policies 8-12 |
| `frame.c` | `col_enc()`/`col_dec()` dispatch on the coder; `encode_column_j()` holds the model state in the sort-order buffer; `copy_pays_j()` scratch in that buffer; P4J2 writing (`pack_j`) and checking (`prepare_j`); heap bounds |
| `cli.c` | KW_POLICY 0..12; binary `p4j-e` (default policy 9, mix) |
| `equiv_test.c` | part 6: P4J2 frames of every PJM policy, damaged frames, every other coder byte |
| `damage_test.c` | `-p POLICY`; every other coder byte of real files' frames |
| `trial_heap.c`, `heap_check.c` | the five PJM policies; the model's allocation counted |
| `panel_builds.sh` | new: frames at 1 and 4 threads and from the scalar and x86-64 builds compared on the panel |
| `build.sh` | links `model/pjm.c`; builds `p4j-e` in four variants; `damage` per policy |

## Lane F: long runs fixed (frame versions 3 and 4), encoder self-check, long-run tests

CLAUDE 2026-12-17 (lane F). The lane E verifier (`.../native-perf-20261217/lanes/E-verify.md`, finding 1) showed
that lane C's run coder could not code a run of 2^23 bytes or more: its "continuation with rank 0" is written with
the bits of rank 1, so the encoder wrote frames (DIRECT_RUN under every policy 7-12, column blocks under policy 7)
that no decoder accepts. Lane F adds a long-run escape to the run coder, used only in P4J frames of the new
versions 3 (P4J1 layout) and 4 (P4J2 layout), written only when a stream holds such a run (`FORMAT.md`, "Long
runs"); every other frame, P4B1 included, keeps its bytes. Report `.../native-perf-20261217/lanes/F.md`; numbers in
`CHANGES.md` (lane F).

| file | status |
|---|---|
| `runs.h` | the escape (`rf_put_wide`/`rf_get_wide`, `runs_j_encode`/`runs_j_decode`); plain mode refuses a run above 2^23-1 instead of writing an undecodable stream |
| `frame.c`, `frame.h` | P4J blocks run-coded in escape mode; versions 3 and 4 written (`pack_j`) and read (`prepare_j`, `j_magic`); a version 3/4 frame without an escape is refused; `-DP4J_SELFCHECK` (pack decodes its own frame, abort on a mismatch); `-DP4J_TEST_HOOKS` (forced block modes, tests only) |
| `FORMAT.md` | "Long runs" section; the false lane C paragraph corrected |
| `model/pjm.h`, `model/DESIGN.md` | notes brought in line with the code (state allocation and initialisation, `t2` sized by the block, lane D vs lane E streams) |
| `longrun_test.c`, `longrun_inputs.py` | new: unit tests of the run coder around 2^23, frames with long runs through every mode and policy 7-12 at 1 and 4 threads, the verifier's two inputs |
| `equiv_test.c` | comment on part 5 (why it missed the bug); equiv and damage builds now have `-DP4J_SELFCHECK` (build.sh) |
| `build.sh` | target `longrun` (native and ASan+UBSan); `cli` builds `p4j-f` (four variants) and `p4j-f-check` (self-check) |

## Lane I: frame decisions (blocks up to 64 MiB, cheaper small-input trial, auto preset rule, one encoding per frame)

CLAUDE 2026-12-17 (lane I, round 2 of the programme, steered by cycles). Report
`.../native-perf-20261217/lanes/I.md`; numbers in `CHANGES-I.md` (CLAUDE 2026-12-17, lane R2: now folded into `CHANGES.md`, section "Lane I") (a file of its own, so that the three round-2 lanes
do not collide in `CHANGES.md`). The frame keeps versions 1 to 4; `FORMAT.md` lists the three changes at the top.

| file | status |
|---|---|
| `frame.c` | encoder blocks up to 64 MiB (`J_ONE`; one block for webster, akiyo, devstral), decoder accepts any equal split into at most ceil(n/32 MiB) blocks (`j_valid_block()`); exact trial tries DIRECT_RUN only when half the bytes repeat their predecessor; B2 (copy trial) runs before the rest of the prefilter on 256 KiB-1 MiB blocks (same bytes); `B4_PJM_AUTO` picks strong/fast/mix by runs per byte (`auto_coder()`); P4J versions 1/2 decode run-coded streams in a plain mode that refuses a run of exactly 2^23-1 |
| `copy.h` | `reduce_step()`: the prefilter can pause and resume with the same output (`reduce_until()` is the uninterrupted run) |
| `runs.h` | `runs_j_plain_decode()` (lanes/F-verify.md finding 1 closed) |
| `FORMAT.md` | block-size rule, the closed edge, auto's rule |
| `equiv_test.c`, `longrun_test.c` | block-size expectations, auto's choice checked against the decoded column, relabelled 3/4 -> 1/2 frames must now be refused |
| `build.sh` | `cli` also builds `p4j-i` (four variants) |

## Round 2 merged: lanes H (sort), I (frame), G (model) and the integration (lane R2)

CLAUDE 2026-12-17 (lane R2). Reports `.../native-perf-20261217/lanes/G.md`, `H.md`, `I.md`, `R2.md`; numbers in
`CHANGES.md` (sections "Lane H", "Lane I", "Lane G", "Lane R2").

| file | status |
|---|---|
| `sort.c`, `sort_probe.h`, `probes-h/` | lane H: same suffix order and bytes, the BWT column written in the last induction sweep, type flags in the order slots, prefetch, faster naming |
| `model/` | lane G: PJM stream version 2 (up to 8 segments per block), look-ahead decode, lazily initialised state, `pjm_enc_t`/`pjm_dec_t` |
| `frame.c` | lane I's frame decisions; lane R2: frame versions 5 and 6 for PJM stream version 2 (2 and 4 refused), PJM segments on the block's threads, heap bounds per thread |
| `FORMAT.md` | section "Versions 5 and 6" |
| `equiv_test.c`, `damage_test.c`, `longrun_test.c` | versions 5 and 6, the version 2 stream byte, relabelled 2/4 frames refused |
| `build.sh` | `cli` also builds `p4j-r2` (four variants) |
| `r2_tables.py` | new: the tables of lanes/R2.md from the bench rows |

One thread, 30 panel files, cycles per input byte (development rows, not timing): mix 77,296,211 bytes, encode 137.4,
decode 115.0; codec 18 77,450,761, 123.7, 124.5 in the same session. Mix is now smaller than codec 18 and decodes
faster, but still encodes 11% slower.

## Lane L: verifier findings, encoder overhead, auto refit, block count by content

CLAUDE 2026-12-18 (lane L, round 3). Report `.../native-perf-20261217/lanes/L.md`; numbers in `CHANGES-L.md` (CLAUDE 2026-12-18, lane R3: now `CHANGES.md`, section "Lane L").
No new frame version: every frame lane L writes decodes with the round-2 decoder. `FORMAT.md`, section "Lane L".
CLAUDE 2026-12-18 (round-3 verification): but not the reverse: lane L's decoder refuses the column-free version 5
frames that round-2 encoders wrote under policies 8-12, with no version bump (`FORMAT.md`, compatibility note under
"Versions 5 and 6"). P4J frames are research frames and are not stable between rounds.

| file | status |
|---|---|
| `frame.c` | decoder: two phases (columns in parallel, inverses one at a time in one scratch buffer per frame), so its peak no longer depends on the thread schedule; blocks above 64 MiB refused; a P4J2 frame must hold a column and name a coder in every column entry (column-free frames are written as version 1/3); encoder: block count by content (`j_enc_split()`: devstral split in two), auto thresholds 0.45/0.80, CRC by `crc.h`, profiler hooks |
| `copy.h` | `reduce_step()`: 6-bit tag in each dictionary slot and an 8-byte check before the byte-wise match (same output, prefilter about 2x faster) |
| `crc.h` | new: CRC-32C in three interleaved streams (same value as `kolmo_crc32c()`) |
| `prof.h` | new: stage profiler, `-DP4J_PROF` only (`p4j-l-prof`) |
| `equiv_test.c`, `longrun_test.c` | column-free frames written as version 1, relabelled layouts refused, auto's new thresholds |
| `build.sh` | `cli` also builds `p4j-l` (four variants) and `p4j-l-prof` |
| `probes-l/` | new: lane L's measurement scripts (stage profile, auto fit, entropy sample, memory) |

## Round 3 merged: lanes K (sort, inverse), L (frame), J (model) and the integration (lane R3)

CLAUDE 2026-12-18 (lane R3). Report `.../native-perf-20261217/lanes/R3.md`; change record `CHANGES.md`, sections
"Lane K", "Lane L", "Lane J", "Lane R3". No new frame or stream version number (CLAUDE 2026-12-18, round-3
verification: but column-free version 5 frames of round-2 encoders are now refused; see "Lane L" above).

| file | status |
|---|---|
| `sort.c`, `transform.h` | lane K: one block sorted by a team of threads (same suffix array at any thread count) |
| `inverse.c` | lane K: no n-byte copy of a wide column inverted in place |
| `frame.c` | lane L (above) plus lane K's patch; R3: in-place COPIED_COLUMN inverse in lane L's phase 2 |
| `model/pjm.c`, `model/pjm.h` | lane J: faster encoder (path table, decision queue, branch-free steps), same bytes |
| `build.sh` | `cli` builds `p4j-r3` (old names with `CLI_NAMES`) |
| `r3_tables.py` | new: the tables of lanes/R3.md from the bench rows |

One thread, 30 panel files, cycles per input byte (development rows, not timing): mix 77,191,058 bytes, encode 117.3,
decode 111.3; codec 18 77,450,761, 123.8, 124.3 in the same session. Mix is now smaller than codec 18 and faster in
both directions over the 30 files (not on the 18 small files alone, where it encodes 2.8% slower).

CLAUDE 2026-12-18 (round-3 verification; lanes/R3-verify.md, `CHANGES.md` section "Round 3 verification"). Corrections:
- **Memory**: mix's encoder peak is at most codec 18's on every panel file, but a 64 MiB input coded as ONE column
  block decodes in 333 to 338 MiB against codec 18's 275 to 303 MiB, and on mixed content encodes in up to 404 MiB
  against 376. Single-block inputs of 32 to 64 MiB use more memory than codec 18. Open (round 4).
- **bsc -e2**: over the 30 files mix ties bsc -e2 rather than beating it (smaller, decodes faster, encodes 0.3%
  slower in the verifier's run); it beats it on the 12 larger files.
- **Per file**: mix beats codec 18 on size, encode and decode on 4 of the 30 files (not 5; csv-16k is within noise).
- **Noise**: the A/A spread of 30-file totals was up to 0.55%; treat differences below about 0.6% as noise.

## Lane P: the frame (small files, four threads, encoder memory)

CLAUDE 2026-12-18 (lane P, round 4). Report `.../native-perf-20261217/lanes/P.md`; numbers in `CHANGES.md`, section "Lane P".
Encoder only: no new frame version, the decoder is unchanged, and on the 30 panel files every frame (policies 7-12,
1 to 8 threads) is byte-identical to round 3's. One new encoder choice changes frames elsewhere: a 32-64 MiB input
with unrelated halves is coded as two blocks (`FORMAT.md`, section "Lane P"). [CLAUDE 2026-12-18 (lane R4G): that
choice (P7) is disabled: it also split halves that share content in another byte mix (+9-14.5% bytes); see "Lane R4G"
below.]

| file | status |
|---|---|
| `copy.h` | `reduce_step()`: fast literal loop, tag of the 64-byte window, one-multiply rolling hash (same output); strict prefix test at n/8 and n/4 (above 7/8 stops the prefilter; REMOVED by lane R4F, see below) |
| `frame.c` | trial sample capped at 256 KiB; first prefilter step on a second thread during the trial; input CRC on its own thread (3+ threads); unrelated halves of a 32-64 MiB input are two blocks (`j_enc_split()`; DISABLED by lane R4G, see below) |
| `crc.h` | `p4j_crc_raw()`, `p4j_crc32c_cat()` (CRC of a concatenation from its parts); the combine helpers now in every build |
| `build.sh` | `cli` builds `p4j-p` as well as `p4j-r3` (four variants each) |
| `probes-p/` | new: lane P's measurement scripts (interleaved cycle A/B, prefilter bench and trajectory, trial cap, B2 probe, sorter cost per call, half relatedness, 64 MiB inputs, proof run) |

One thread (interleaved cycles, min of 3; A/A 0.3%): mix encode -1.1% on the 30 files, -1.5% on the 18 small files
(still 2.4% slower than codec 18 there), lite -1.7%; same bytes. Four threads, mix wall: -4.5% and -5.9% on the 30
files in two sessions. Encoder peak on the four-file 64 MiB input of lanes/R3-verify.md: 269 MiB at one thread (was
404; codec 18 376), but 428 at four threads (codec 18 397). Details and the targets not met: `CHANGES.md`, section "Lane P".
[CLAUDE 2026-12-18 (lane R4G): the 269 MiB came from P7's split, which lane R4G disabled; that input is one block
again, with round 3's peak (section "Lane R4G").]

## Round 4 merged: lanes N (sort), P (frame), M (inverse), Q (model) and the integration (lane R4)

CLAUDE 2026-12-18 (lane R4). Report `.../native-perf-20261217/lanes/R4.md`; change record `CHANGES.md`, sections
"Lane N", "Lane P", "Lane M", "Lane Q", "Lane R4". No new frame or stream version; on the 30 panel files every frame
is byte-identical to round 3's (policies 7-12, 1 to 8 threads).

| file | status |
|---|---|
| `sort.c` | lane N: prefix doubling for mostly-unique reduced strings (Larsson-Sadakane), word-parallel S/L classification, masked-word naming test, branch-free compaction, block-move seeding; same suffix array |
| `inverse.c`, `inverse.h` (new) | lane M: compact links above 32 MiB (about 3n bytes instead of 4n), ruling-set walk on 2+ threads, four counting tiles; same output |
| `frame.c`, `copy.h`, `crc.h` | lane P (section above); R4: lane M's patch (decode scratch from `b4_inverse_scratch()`, the walk's heap in `j_decode_bound()`) |
| `model/` | lane Q: lean decoder walk for lite, mix and fast (stretch caches, carried recency state), tables generated at build time (`gentables.c` -> `pjm_tables.h`, checked by `test.sh` step `tables`) |
| `build.sh` | `cli` builds `p4j-r4` (old names with `CLI_NAMES`) |
| `r4_tables.py`, `probes-r4/` | new: the tables of lanes/R4.md; the integrator's test runner, memory, thread-identity, thread-count and bench-session scripts, and their logs |

One thread, 30 panel files, cycles per input byte (development rows, not timing): mix 77,191,058 bytes, encode 108.0,
decode 101.4 (round 3 117.3 / 111.6); codec 18 77,450,761, 123.4, 124.5 in the same session. Mix now beats codec 18
on size, encode and decode on the 18 small files too (128.9 / 115.5 against 136.9 / 147.3) and at four threads
(66.4 / 95.9 MB/s against 63.4 / 70.9, desktop wall). Every decoder peak measured on the large inputs is below codec
18's, including one 64 MiB block (270 against 303 MiB) [CLAUDE 2026-12-18 (lane R4F): corrected; was "Every decoder
peak measured is below codec 18's". On the panel two files exceed it: AppleGothic.ttf (runs +0.2, lite +0.7, mix +0.6,
fast and auto +1.4, strong +2.3 MiB over codec 18's 78.1) and the 478-byte PDF (mix +0.8, fast and auto +1.5, strong
+1.7 over 1.1), and with strong also canterbury (+0.6) and ooffice (+0.1)]; the encoder of a 64 MiB input with unrelated halves at four threads is not (422
against 394 MiB) [CLAUDE 2026-12-18 (lane R4G): with P7 disabled that input is one block again and its encoder is
above codec 18's at one thread too; figures in section "Lane R4G"]. bsc default stays faster than every preset (lite: +19% / +14% cycles).

## Lane R4F: repairs after the independent verification of round 4

CLAUDE 2026-12-18 (lane R4F). Report `.../native-perf-20261217/lanes/R4F.md`; verification `lanes/R4-verify.md`;
change record `CHANGES.md`, section "Lane R4F". Encoder only; no format change.

| file | status |
|---|---|
| `copy.h`, `frame.c` | lane P's P1 (strict prefix tests at n/8 and n/4) removed: the copy prefilter is kept or dropped exactly as round 3 decided, on every input. [CLAUDE 2026-12-18 (lane R4G): that holds for the copy decision; the FRAME of p4j-r4f was round 3's only up to 32 MiB, because lane P's P7 still split some 32-64 MiB inputs (lanes/R4F-verify.md section 3.3). Since lane R4G (P7 disabled) the frame is round 3's on every input tested.] P1 dropped copies round 3 took when the first quarter of a block repeats little and later quarters repeat it (frames up to 6% larger, 2-3x the cycles; on generated inputs up to 5.5x larger, where the block was then stored) |
| `frame.c` | lane P's input-CRC thread (P6) now counts inside the thread budget: it is started only when the blocks leave a thread free (`busy = min(threads, count) * j_inner(threads, count) < threads`); otherwise the CRC is computed after the blocks, as before lane P |
| `crc.h`, `copy.h`, `sort.c` | attributions (comments only): `p4j_crc32c_cat()` follows zlib's `crc32_combine()`; `tag64()`'s constants are MurmurHash3's fmix64 multiplier and the golden-ratio constant; lane N's four histograms named as the folklore technique (zstd) |
| `probes-r4f/` | new: the P1 inputs check, the differential test against p4j-r3 (330 inputs x policies 7-11), the CRC-thread wall measurement, the bench session, the test runner, tables and logs |

**Threads.** A frame uses at most the thread count asked for (`KW_THREADS`): the blocks' shares hold the sort's
team, the PJM segments and lane P's prefilter thread (P5), and the CRC thread runs only on a thread the blocks leave
free (for example 3 threads and 2 blocks). The decoder's waiting main thread exists but does not run.

**Cost of the repair** (one thread, bench.py BENCH_REPS=3, p4j-r4 and p4j-r4f back to back; development rows, not
timing): same bytes on the panel; encode cycles on the 30 files +0.64% lite, +0.30% mix, +0.42% fast (A/A 0.01-0.03%),
all from users_noindex_16k.db (+4-5%) and AppleGothic.ttf (+3-4%), which run the prefilter to the 7/8 cap again as in
round 3; decode unchanged. Mix still encodes 12.5% faster than codec 18 on the 30 files and 5.5% on the 18 small files.

**Corrected claims of lane R4**: "mix beats codec 18 on all three on 10 of 30 files" is a point count; five of the ten
rest on margins under 3% (kv_small_1k.db, akiyo, csv energy-130col, population-i64, genomics srr835775), inside the
per-file noise (up to 6%), so the clear wins are 4 to 5 files. The decoder-peak sentence is corrected above.

## Lane R4G: lane P's P7 disabled

CLAUDE 2026-12-18 (lane R4G). Report `.../native-perf-20261217/lanes/R4G.md`; verification it answers
`lanes/R4F-verify.md`; change record `CHANGES.md`, section "Lane R4G". Encoder only; no format change.

| file | status |
|---|---|
| `frame.c` | `j_enc_split()`: lane P's P7 (two blocks when the halves of a 32-64 MiB input have different byte histograms) disabled and removed; lane L's rule alone, as in round 3. P7 split halves that share content in another byte mix (fastq + the same reads as FASTA, lines + the same lines with a hash): +9-14.5% bytes, up to +8% decode cycles |
| `copy.h`, `frame.c` | lane P's comments on the removed `strict` field rewritten as history |
| `probes-r4g/` | new: P7 input check, test runner, bench session, tables, logs; `probes-r4f/diffgen.py` and `difftest.py` extended to 32-64 MiB |

**Frames.** With P1 removed (lane R4F) and P7 disabled, every frame tested is round 3's: the verifier's P7 and P3
inputs and the two 64 MiB inputs (60 of 60, at 1 and 4 threads), 48 new differential inputs of 32-64 MiB (144 of
144), and, from lane R4F, 330 inputs below 32 MiB (1,650 of 1,650) and the panel.

**Cost.** The four-file 64 MiB input (16 MiB each of webster, akiyo, devstral, feather) is one block again: 1.8% larger
than with P7 (mix 16,437,750 bytes); encoder peak 382-383 MiB at one thread (codec 18 376) and 388-403 MiB at four
(codec 18 397); decoder 275-281 MiB (codec 18 275 / 286). So the round-3 open item (encoder memory of one 64 MiB block
of mixed content) is open again at one thread. Panel: same bytes, cycles within noise.

## Lane W (round 5): copy loop, expand and the lite encoder

CLAUDE 2026-12-24 (lane W). Report `.../native-perf-20261217/lanes/W.md`; change record `CHANGES.md`, section "Lane
W". No format change: every frame is byte-identical to p4j-sf's (panel 360 of 360, lane R4F/R4G's differential set
1,890 of 1,890, R4G-verify's 32-64 MiB inputs 84 of 84).

| file | status |
|---|---|
| `prof.h` | stage PS_EXPAND (the decoder's copy stage) |
| `copy.h` | `expand()`: profiler wrapper; `expand_body()` copies 16 bytes at a time (`copy_back()`, byte loop under `P4J_SCALAR`) and runs plain literals through a loop that reads the slot only for ESCAPE tokens; `reduce_step()`: lane P's fast literal loop with one bound and one store per literal |
| `model/pjm.c` | `choose_depths()`: the counting pass without a branch per run (four tables) |
| `probes-w/` | new: pfcount (prefilter counters), expcheck (expand/reduce against phase4b, every distance 1-100), pftime, ab, wdiff (differential proof against a reference binary) |

## Round 5 merged: lanes V (sort), W (copy loop, lite encoder), U (decoder input release), T (lite blocks) and the integration (lane R5)

CLAUDE 2026-12-24 (lane R5). Report `.../native-perf-20261217/lanes/R5.md`; change record `CHANGES.md`, sections
"Lane S", "Lane SF" (the round's base, `claude/p4j-sf`), "Lane V", "Lane W", "Lane U", "Lane T", "Lane R5". No new
frame or stream version. Frames: policies 7 and 9-12 byte-identical to p4j-sf on every input tested; lite (policy 8)
now writes two equal blocks for every input of more than 32 MiB and at most 64 MiB (lane T), frames every decoder since
lane L reads. [CLAUDE 2026-12-24 (lane RF): stated precisely once in FORMAT.md, "Encoder block count" (lane RF note):
every decoder that reads lite's one-block frames reads them. Since lane RF lite cuts such an input only when the halves
share no long repeats and the cut keeps the copy prefilter; see "Lane RF" below.]

| file | status |
|---|---|
| `sort.c` | lane V: integer levels classify word-parallel without a histogram (`classify_ids()`) and take their symbol counts from the parent's naming bits (`counts_from_heads()`); same suffix array |
| `copy.h`, `prof.h`, `model/pjm.c` | lane W (section above) |
| `frame.c` (decoder), `frame.h`, `cli.c`, `kwrap_p4j.h` (new) | lane U: `b4_unpack_ex()` with an input release after phase 1; the command line (kwrap_p4j.h) unmaps the compressed file there when it is 1 MiB or more |
| `frame.c` (encoder), `trial_heap.c`, `FORMAT.md` | lane T: lite's split (`j_enc_split()` takes the policy), payloads placed back to back when blocks run in order (`pack_j()`'s `seq`), lite's blocks one after another with every thread (`j_seq()`); trial_heap's two_blocks checks the encoder bound too |
| `transform_big.c` (new), `build.sh` | lane R5: `ttest` also runs Codex's large ramps without the work-array assertion that phase4j's inverse no longer satisfies (CHANGES.md "Lane R5") |
| `probes-v/`, `probes-w/`, `probes-u/`, `probes-t/`, `probes-r5/` | the lanes' probes and logs; probes-r5: the integration's differential proof against p4j-sf and lane T's binary, TSan, the stacking table |

One thread, 30 panel files, encode / decode cycles per input byte (development rows, not timing; one session with
A/A, CHANGES.md "Lane R5"): lite 92.67 / 74.55 -> 88.26 / 73.90 (bytes +0.62%, peaks 234 / 167 -> 186 / 121 MiB);
mix 108.31 / 95.23 -> 106.22 / 95.49 (same bytes; decoder peak 167 -> 161); fast 122.12 / 124.11 -> 119.92 / 124.28
(same bytes; decoder peak 168 -> 162); codec 18 124.16 / 125.08. Fast's decode against codec 18 is still a tie that
rests on one file (5.2% slower without corpus-grp3.bzip2.zip). [CLAUDE 2026-12-24 (lane RF): decoder peaks against
codec 18 (161 against 220 MiB at one thread) are not like for like: phase4j's shell (kwrap_p4j.h, lane U) releases the
compressed input after phase 1, codec 18's shell (kwrap.h) holds it to the end. Whether to compare so is owner decision
3, still open.]

## Round 5 fix lane RF: lite's split guard

CLAUDE 2026-12-24 (lane RF). Report `.../native-perf-20261217/lanes/RF.md`; change record `CHANGES.md`, section
"Lane RF". No new frame or stream version, no decoder change. Policies 7 and 9-12: same bytes as p4j-r5 and p4j-sf.
Lite (policy 8) on 32-64 MiB inputs keeps lane L's rule (p4j-sf's frame) when the halves share long repeats or the cut
would lose the copy prefilter, and is cut in two as in lane T otherwise; webster and akiyo are still cut.
[CLAUDE 2026-12-24 (lane G2): round 6 replaces the guard (section "Round 6 lane G2" below; lite frames of 32-64 MiB
inputs change).]

| file | status |
|---|---|
| `frame.c` | `lite_keep_one()` (new, called by `j_enc_split()` for lite on 32-64 MiB inputs): a sampled index of long repeats (Bentley-McIlroy fingerprints) at 4096 points, five integer rules; one table of 2 or 4 MiB at a time in an anonymous mapping. Comments: which decoders read lite's split frames (pointer to FORMAT.md) |
| `FORMAT.md` | "Encoder block count": which decoders read lite's split frames, stated once; the guard (an encoder choice) |
| `exheap.c` (new, R5-verify-review's test), `build.sh` | `build.sh heap` also runs exheap: `b4_unpack_ex()` with the input release within `b4_decode_heap()`, normal and test scale |
| `kwrap_p4j.h`, `copy.h`, `model/pjm.c`, `sort.c` | comments only: release of payloads of 1 MiB or more; provenance of lane W's `copy_back()` and count tables; the two meanings of `Level.types` |
| `probes-rf/` | feat.c (the guard's signals and the exact copy prefilter per input), newgen.py (share inputs), featrun.py, rfdiff.py (the differential against p4j-sf and p4j-r5), rfsum.py, tests.sh, tsan_rf.sh, bench_rf.sh; logs |

Lite on the 142 inputs of 32-64 MiB of the differential sets, one thread: p4j-sf 1,217,035,483 bytes, p4j-r5 +7.17%,
p4j-rf -0.18% against p4j-sf. Targets against p4j-sf (bytes +1%, instructions +5%, no higher peaks) met on 134 of 142;
the 8 others are webster and akiyo (cut as the panel requires), three webster-like texts, and three inputs on which
a half's trial picks DIFFERENCE (CHANGES.md "Lane RF").

## Lane D2 (round 6): decoder prefetch measured and dropped; R6-LMS probe

CLAUDE 2026-12-24 (lane D2). Report `.../native-perf-20261217/lanes/D2.md`; change record `CHANGES.md`, section
"Lane D2". **No codec change**: model/pjm.c, frame.c, sort.c and inverse.c are p4j-r6p0's, so every frame is.

| file | status |
|---|---|
| `model/DESIGN.md` | section 7.4: software prefetch in the PJM decoder, measured (+0.4% to +20.8% on fast) and dropped |
| `probes-d2/` | d2_prefetch.patch (the measured switches), mkcyc.sh, cycab.py (alternated pjcyc arms with an A/A arm), fncmp.sh (function-level otool comparison), run_gate2.sh; logs |
| `probes-r6l/` | the R6-LMS probe (plan/ROUND6.md): r6l.c (LMS substrings sorted by multikey quicksort, then today's naming and final induction; a key-buffer arm; the plan's suffix route as a lower bound), build.sh, run.sh; logs. Verdict: no-go (lanes/D2.md) |

## Round 6 lane G2: lite's split guard, version 2

CLAUDE 2026-12-24 (lane G2). Report `.../native-perf-20261217/lanes/G2.md`; change record `CHANGES.md`, section
"Lane G2"; brief `plan/ROUND6.md` section 8 (there "lane G"). No new frame or stream version, no decoder change.
Policies 7 and 9-12: same bytes as p4j-rf. Lite (policy 8) on 32-64 MiB inputs: lane L's rule first; when it gives
one block, the new guard keeps it (p4j-sf's frame) if the cut would lose at least 5.6% by an estimate of the bytes
at stake, if the input repeats itself nearly everywhere, or if the cut would lose the copy prefilter; else lane T's two
blocks (p4j-r5's frame). Webster and akiyo are still cut.

| file | status |
|---|---|
| `frame.c` | `lite_keep_one()` replaced (probe-table scan `g2_scan()`, `g2_keep()`, G2Mem in an anonymous mapping or a static spare under a mutex); `j_enc_split()` asks it after lane L's rule. lane RF's `rg_*` helpers removed |
| `FORMAT.md` | "Encoder block count": the guard, version 2 (an encoder choice) |
| `probes-g2/` | heldgen.py and heldout.sha256 (the held-out set, committed before tuning), oracle.py, mktune.py, feat2.c and the Python analyses, guard2.c (frame.c's guard on files), evalc.py, gridc.py, cost2.sh, g2diff.py; logs |


## Round 6 merged: lanes M1 (encoder memory), E1 (four-thread encode), D2 (records), D1 (decoder links), G2 (lite guard) and the integration (lane R6)

CLAUDE 2026-12-24 (lane R6). Report `.../native-perf-20261217/lanes/R6.md`; change record `CHANGES.md`, sections "Lane
P0" (the round's base, `claude/p4j-r6p0`), "Lane M1", "Lane E1", "Lane D2", "Lane D1", "Lane G2", "Lane R6". No new
frame or stream version, no decoder format change. Frames: policies 7 and 9-12 byte-identical to p4j-rf on every input
tested; lite (policy 8) too, except on inputs of more than 32 MiB and at most 64 MiB, where lane G2's guard decides
(frames identical to lane G2's binary; every decoder since lane L reads them). The sections above for each lane list
its files; lane R6 adds only `probes-r6/` and three comment lines.

Development rows, not timing (two sessions each, both orders; CHANGES.md "Lane R6"): one thread, p4j-rf -> p4j-r6,
encode / decode cycles per input byte: lite 88.81 / 73.50 -> 88.91 / 72.52, mix 105.93 / 94.89 -> 105.85 / 95.50, fast
119.77 / 123.71 -> 119.77 / 124.48; same bytes; encoder footprint peaks lite 186 -> 142 MiB, mix and fast 234 -> 214 MiB.
Four threads (sum of per-file medians): encode lite 3.54 -> 3.38 s, mix 4.00 -> 3.86 s, fast 4.45 -> 4.30 s (codec 18
4.33 s); decode unchanged within 0.4%. The official numbers come from the quiet session that follows this lane.

## Round 7 lane GT: the guard's trials on the thread team, the ring's slot hand-off

CLAUDE 2026-12-25 (lane GT). Report `.../native-perf-20261217/lanes/GT.md`; change record `CHANGES.md`, section "Lane
GT"; brief `plan/ROUND7.md` section 8.1. No frame change: every policy writes p4j-r6fix's bytes at every thread count.
Lite's split guard (version 3.2, 32-64 MiB inputs) gives the same answers with less work: no trial when the whole
cannot take DIFFERENCE, no halves' trials unless the whole takes it, and at threads > 1 rules 1-7 and the whole's
trial run on the thread team. The prefilter ring's slot hand-off now uses a sequentially consistent store (a correct
Dekker pair on every ISA).

| file | status |
|---|---|
| `frame.c` | lite_keep_one_pre_t(), gt_rules(), gt_may_diff(), the GtWt pieces of trial_body(); g2_scan()/g2_keep() split into parts; j_enc_split_t(); plan_encode()'s call and guard heap term |
| `copy.h` | pre_ring_help()'s store of ready[s]; comments corrected |
| `probes-gt/` | gtime.c, gtcheck.c, gtdiff.py, ringstress.c, ringvar.sh, x4.sh, pw4gt.py, base_proofs.sh; logs |

## Lane DW (round 7): the one-thread inverse walk prefetches

CLAUDE 2026-12-25 (lane DW). Report `.../native-perf-20261217/lanes/DW.md`; change record `CHANGES.md`, section "Lane
DW"; branch `claude/p4j-dw`. No format change, same frames. inverse.c only: the one-thread multi-start walk (lane S's
mask_walk(), lane SF's pool) steps 64 chains instead of 32 and prefetches each chain's next link entry one round
ahead (group / software-pipelined prefetching, Chen et al. 2007; Kocberber et al. 2015), with chunks of 8 KiB + 256
and rulers twice as far apart so that the walk's heap stays below the base's for every size. Two or more threads:
the base's machine code. Development rows (two sessions, both orders, loaded machine): one-thread decode lite -7.1%,
fast -4.9% (A/A +1.4% / +0.6%). Probes and logs in `probes-dw/`.

## Lane DR (round 7): decoder placement fixed; per-run work measured (CLAUDE 2026-12-25)

The twelve specialised decoders in `model/pjm.c` now start on a 64-byte boundary (`PJM_DEC_ALIGN`;
`-DPJM_DEC_ALIGN_BYTES=0` restores the old placement), so edits in frame.c, sort.c or inverse.c no longer move them.
[CLAUDE 2026-12-25 (lane R7C): exactly: edits elsewhere no longer change each decoder's start address modulo 64.
They still move the decoders by multiples of 64 bytes, so the address modulo 128 (this host's cache line) and the 16
KiB page can change, and the decoders' relative order is not guaranteed by the toolchain. See lanes/R7C.md.]
Same frames, same instructions; on a quiet machine no measurable change in cycles (within +-0.2% of p4j-r6fix,
auto +0.5% with A/A +0.3%). The lane's own route (cheaper per-run work in the lite and fast decoders) stopped at its
gate: runs and length steps are 15.5% of lite's model decode cycles. Tools, proofs and logs: `probes-dr/`; report
`native-perf-20261217/lanes/DR.md`; CHANGES.md "Lane DR".

## Round 7 lane EN: LMS-substring naming fused into the first induction (one thread, same frames)

CLAUDE 2026-12-25 (lane EN). Report `.../native-perf-20261217/lanes/EN.md`; change record `CHANGES.md`, section "Lane
EN". sort.c only: on one thread the byte level's first induction marks where neighbouring LMS substrings differ
(difference bits, after eSAIS: Bingmann, Fischer and Osipov 2013/2016), and the naming loop reads those bits instead
of the text. Same suffix arrays, same names, same frames (policies 7-12 at 1 and 4 threads); only `sort_bytes`'s
object code changes. One-thread sort about -2% on six large files; 1T lite encode cycles -1.75% / -1.09% in two
bench.py sessions (A/A +0.81% / +0.51%). Development rows, not timing.

## Round 7 merged: lanes GT (guard on the team), DW (walk prefetch), DR (decoder placement) and EN (LMS naming); EP and DA recorded (lane R7)

CLAUDE 2026-12-25 (lane R7). Report `.../native-perf-20261217/lanes/R7.md`; change record `CHANGES.md`, sections "Lane
GT", "Lane DW", "Lane DR", "Lane EN", "Lane DA", "Lane EP", "Lane R7". Start `claude/p4j-r6fix` (b56dd3a4). Merged in
plan order: GT, DW, DR, EN (one merge commit each; only CHANGES.md and README.md conflicted). EP and DA failed their
step 0 and changed no codec file: recorded, not merged (their probes stay on their branches). No new frame or stream
version, no decoder format change: frames byte-identical to p4j-r6fix for policies 7-12 at 1, 2, 3, 4, 8 and 16
threads on the panel. The four lanes' code files are disjoint; the machine code of p4j-r7 differs from p4j-r6fix in
exactly the 12 functions the lanes changed.

Development rows, not timing (two bench.py sessions at one thread and two 4T sessions, opposite orders, A/A arm;
CHANGES.md "Lane R7"): one thread, p4j-r6fix -> p4j-r7, encode / decode cycles per input byte: lite 89.36 / 72.50 ->
88.24 / 68.94 (-1.25% / -4.92%), mix 105.92 / 95.41 -> 104.69 / 91.31 (-1.15% / -4.29%), fast 119.76 / 124.28 ->
118.61 / 120.53 (-0.97% / -3.02%); same bytes; same data peaks [CLAUDE 2026-12-25 (lane R7C): was "same peaks". The
encoder's ru_maxrss rose on all 30 files, mostly by 16-48 KiB (exe__ooffice-x86 +128 KiB) [CLAUDE 2026-12-26 (lane R8):
was "by 16-48 KiB on 23 of the 30 files", which matched no measurement; R7-verify's probes-r7/logs/final-encpeaks.tsv
and lanes/R7C-verify.md N1], and the encoder preset maxima by one to three 16 KiB
pages: these are pages of the program's image, not data (p4j-r7's __text is 17.2 KiB larger than p4j-r6fix's: GT
+4.2 KiB, DW +13.3 KiB, and every size change moves page boundaries under the code and tables the encoder reads).
Attribution by lane, and as far as it goes by function, in lanes/R7C.md; p4j-r7c takes back one of them (1T preset
maxima +16 KiB over p4j-r6fix, was +32). ROUND7.md's "no preset's maximum peak higher" is broken in its letter by
them; the owner rules on them]. Fast against codec 18 at one thread, 30 files: decode
-3.35%, encode -4.58%. Four threads (sums of per-file medians): encode lite 3.46 -> 3.40 s (GT), mix and fast within
the A/A spread. The official numbers come from the quiet session that follows this lane.

## Lane R7C (round 7 cleanup): alignment kept at 64, guard heap counted, lite 4T peak -64 KiB, walk mode 1 covered

CLAUDE 2026-12-25 (lane R7C). Report `.../native-perf-20261217/lanes/R7C.md`; change record `CHANGES.md`, section
"Lane R7C". Same frames as p4j-r7 (policies 7-12, threads 1-16). PJM_DEC_ALIGN_BYTES stays 64: 128 (with or without an
order file that puts the decoders first) was no faster at one thread and added 16-32 KiB of image pages to every
decoder preset maximum. heap_check now counts frame.c's direct mappings too, with a negative control that must fail.
gt_wt_prep() maps its two sample buffers as one (lite 4T peak on the 32-64 MiB rule-8 inputs +96 KiB over p4j-r6fix,
was +160 KiB; no measured speed cost). walk1_test.c reaches the one-thread walk's mode 1 under every policy. The
encoder's remaining image-page rises are attributed in R7C.md for the owner. Development rows, not timing.

## Lane IL (round 8): the integer levels of the suffix sort (same frames)

CLAUDE 2026-12-26 (lane IL). Report `.../native-perf-20261217/lanes/IL.md`; change record `CHANGES.md`, section "Lane
IL". sort.c only. One thread: the integer levels with at most 2^18 classes name their LMS substrings during the first
induction (lane EN's difference bits, after eSAIS: Bingmann, Fischer and Osipov 2013/2016), with last[] interleaved
with the cursors in the existing count+cursor array; larger alphabets keep the old path (measured: no gain there). Team:
an integer level's classification, counts and recount run on all threads (pcls_ids()). Same suffix arrays, same frames.
Development rows, not timing.

## Lane EL (round 8): the encoder's own run loop for lite and mix (same frames)

CLAUDE 2026-12-26 (lane EL). Report `.../native-perf-20261217/lanes/EL.md`; change record `CHANGES.md`, section
"Lane EL"; DESIGN.md 7.8. Same frames as p4j-r7c (policies 7-12, threads 1-16). seg_encode() now sends lite and mix
to seg_run_enc(), an encoder-only copy of the run loop that keeps the coder in locals and does only what each preset's
model needs; seg_run() stays the model's one definition for the decoders, strong and fast. Model encode -3.9% (lite)
and -2.8% (mix) cycles on a quiet machine; whole 1T encode on the 30 files -1.4..-1.9% (lite) and -1.1..-1.3% (mix).
Fast's version (`-DPJM_EL_FAST=1`) saved 5.9% of instructions but only 1.2% of cycles, short of the step-1 gate, so it
is off and fast's code is unchanged. Probes and logs in `probes-el/`.

## Lane DC (round 8): the fast links decoder's coder in registers (same frames)

CLAUDE 2026-12-26 (lane DC). Report `.../native-perf-20261217/lanes/DC.md`; change record `CHANGES.md`, section
"Lane DC". Same frames as p4j-r7c (encoders' machine code identical). Fast's fused links decoders kept the arithmetic
coder in memory (the SegL's address escaped through links_seek()); fast now takes lite/mix's by-value slow path
(PJM_LK_HOT), which keeps it in registers, and the decoder's recency update is branch-free (PJM_DEC_RSEL, fast).
Development rows, not timing.

## Round 8 merged: lanes IL (integer levels), BF (run-head counts), EL (encoder run loop) and DC (fast links decoder); RX and TF recorded (lane R8)

CLAUDE 2026-12-26 (lane R8). Report `.../native-perf-20261217/lanes/R8.md`. Change record `CHANGES.md`, sections
"Lane RX", "Lane IL", "Lane BF", "Lane EL", "Lane TF", "Lane DC" and "Lane R8".

**What was merged.** Start `claude/p4j-r7c` (ef762266). Merged in plan order: IL, BF, EL, DC, one merge commit each.
RX and TF failed their step 0 and changed no codec file, so they are recorded, not merged. One integration change:
sort.c's bf_emit_counted() is out of line, which takes one 16 KiB image page off the ru_maxrss preset maxima at the
same speed.

**Frames and code.** No new frame or stream version: frames are byte-identical to p4j-r7c for policies 7-12 at 1, 2,
3, 4, 8 and 16 threads, and on every differential set. The machine code differs from p4j-r7c in exactly the 17
functions the lanes changed, plus the out-of-line bf_emit_counted. [CLAUDE 2026-12-27 (lane R9): R8-verify-review
nit N1. That count is probes-r7/fncmp_np.py's, which drops alignment padding. A plain comparison finds 5 more
functions that differ in layout only: links_seek, links_slow and rule_place (alignment padding),
kolmo_krans_compress_lim (literal-load order) and classify_range (the same instructions in another order).]

**Speed.** Development rows, not timing: two bench.py sessions at one thread and two 4T sessions, in opposite orders,
with an A/A arm; CHANGES.md "Lane R8". One thread, p4j-r7c -> p4j-r8, encode / decode cycles per input byte:

| preset | p4j-r7c | p4j-r8 | change |
|---|---|---|---|
| lite | 88.17 / 68.94 | 85.47 / 68.95 | -3.06% / +0.01% |
| mix | 104.73 / 91.76 | 101.62 / 91.57 | -2.97% / -0.21% |
| fast | 118.64 / 120.44 | 117.32 / 118.29 | -1.11% / -1.79% |

Bytes are the same. Four threads, encode: lite -2.06%, mix -1.67%, fast 0.00%.

[CLAUDE 2026-12-27 (lane R9): corrected by R8-measure's quiet sessions (lanes/R8-measure.md, findings 1-3). Fast 1T
decode gained -1.49%, not -1.79% (-1.79% is the L2-text arm of R8's stacking session; the 29-file reading is also
-1.49%, 124.25 -> 122.40 c/B). Four-thread lite encode gained -1.50%, not -2.06% (both orders). Four-thread fast
encode against codec 18 (F2-30) is a tie, -0.47% and -0.23% in the two orders, not a win.]

**Against the rivals.** Fast against codec 18 at one thread:
- 30 files: encode -5.40%, decode -5.15%, size -1.13%.
- 29 files: encode +1.66%, decode +0.39%. Section 1's F1-29 bars are not reached.

**Peaks.** These are image pages, not data. 1T preset maxima of ru_maxrss are +16 KiB over the base rebuilt the same
day on every encoder policy (-16..+16 KiB on the decoder), and cells range from -32 to +64 KiB. This is decision 8,
left to the owner. The official numbers come from the quiet session that follows this lane.

## Round 9 merged: lane HW (the fast column decoder's own head walk); BW, IK and IP recorded; DQ's facts (lane R9)

(CLAUDE 2026-12-27 (lane R10): the head walk serves all three fast decoders, the column decoder dec_fast and the links
decoders dec_fast_lp / dec_fast_lc (PJM_HW_LK), not the column decoder only, as the heading says; R9-verify-review N1.)

CLAUDE 2026-12-27 (lane R9). Report `.../native-perf-20261217/lanes/R9.md`. Change record `CHANGES.md`, sections
"Lane BW", "Lane IK", "Lane IP", "Lane HW", "Lane DQ" and "Lane R9".

**What was merged.** Start `claude/p4j-r8` (8e55f739). HW is merged (one merge commit). BW stopped at step 0, IK and
its successor IP at step 1, and none of them changed a codec file, so they are recorded, not merged. DQ measured
facts for the owner's decisions 1, 9, 10 and 2/3 and changed no codec file.

**Frames and code.** No new frame or stream version: frames are byte-identical to p4j-r8 for policies 7-12 at 1, 2,
3, 4, 8 and 16 threads, and on every differential set. The machine code differs from p4j-r8 in exactly HW's three
functions: dec_fast, dec_fast_lc and dec_fast_lp. Every encoder is p4j-r8's.

**Speed.** Development rows, not timing (two sessions in opposite orders, with an A/A arm). Fast's model decode on the
33 strings: column -2.14%, plain links -2.52%, compact links -1.35%. Whole codec, fast decode: -1.46% at one thread,
-1.22% at four. Lite and mix decode and every encoder are unchanged.

**Against the rivals.** Fast against codec 18 at one thread, 29 files: decode -0.92% (a narrow win, from a tie),
encode +1.51% (lost). 30 files: encode -5.54%, decode -6.37%, size -1.13%. The official numbers come from the quiet
session that follows this lane.

**Peaks.** No 1T preset maximum of ru_maxrss rises against the base rebuilt the same day. Single files rise by one or
two 16 KiB image pages; every rise is listed in lanes/R9.md (decision 8).

## Round 10 merged: lane SC (one CRC pass shared by the frame and the shell); LC and LS recorded; SQ's facts (lane R10)

CLAUDE 2026-12-27 (lane R10). Report `.../native-perf-20261217/lanes/R10.md`. Change record `CHANGES.md`, sections
"Lane SC", "Lane LC", "Lane LS", "Lane SQ" and "Lane R10".

**What was merged.** Start `claude/p4j-r9` (895f715b). SC is merged (one merge commit). LC stopped at its step-0 gate
and LS at its step-1 gate; neither changed a codec file, so they are recorded, not merged. SQ measured quiet facts
for the owner's decision 10 (1 MiB model segments) and changed no codec file.

**Frames and code.** No new frame or stream version: frames and whole KWB1 files are byte-identical to p4j-r9 for
policies 7-12 at 1, 2, 3, 4, 8 and 16 threads, and on every differential set. The machine code differs from p4j-r9
only in SC's functions (b4_pack_limited, b4_unpack_ex, main, and the new b4_pack_crc, b4_unpack_crc, sc_word); every
encoder, decoder, model and sort function is p4j-r9's.

**Speed.** Development rows, not timing (two sessions in opposite orders, with an A/A arm). One thread: fast encode
-0.37%, decode -0.28% (-0.6 instructions per byte each way: the shell's own CRC pass is gone); lite -0.68% / -0.74%;
mix -0.59% / -0.50%. Four threads: fast decode -0.68%, encode unchanged; lite -0.60% / -0.71%.

**Against the rivals.** Nothing changes side. Fast against codec 18 at one thread, 29 files: encode +1.12% (lost; +1.49%
without SC's saving, decision 11), decode -1.42% (won). 30 files: encode -5.92%, decode -6.81%, size -1.13%. Four
threads, 30 files: encode -0.81% (at the won/tie line), decode -5.10%; 29 files lost (+6.1% / +6.0%: decision 10).
Lite against bsc at one thread: encode +9.41% (lost). The official numbers come from the quiet session that follows.

**Peaks.** 1T preset maxima of ru_maxrss rise by one or two 16 KiB pages against the base rebuilt the same day
(decoders +32 KiB, encoders +16 KiB): SC's new code and its thread-local storage, no new allocation (decision 8).
Every rise is listed in lanes/R10.md. [CLAUDE 2026-12-28 (lane M1), nit N2 of lanes/R10-verify-review.md: "no new
allocation" held for the codec's buffers only. On Darwin the first access to SC's `_Thread_local` pointers made dyld
allocate a 16-byte thread-local block in each thread that called b4_pack() or b4_unpack*(). Lane M1 (section "Lane M1
follow-up" below) passes the CRC state as a parameter. Since then there is no thread-local storage, SC allocates
nothing, and the thread-local page is gone from both peaks.]

## Lane M1 follow-up: SC's CRC state as a parameter, no thread-local storage (same frames, same KWB1 files)

CLAUDE 2026-12-28 (lane M1). Report `.../native-perf-20261217/lanes/M1.md` (the round-10 report comes first; the
round-6 lane M1 report follows it unchanged). Change record: CHANGES.md "Lane M1, 2026-12-28 (round 10 follow-up)".
Branch `claude/p4j-r10m1` from `claude/p4j-r10` 3bd81304; binary bench/bin/p4j-r10m1.

**What.** Finding M1 of lanes/R10-verify-review.md: SC's two `_Thread_local` pointers (sc_enc, sc_dec) cost one
16 KiB page of peak in each direction. frame.c now passes the shell's `ScCrc` as a parameter through sc_word(),
sc_verify(), pack_j(), pack_limited() and two new internal entry points, pack_checked() and unpack_ex() (the old
bodies of b4_pack_limited() and b4_unpack_ex()). The image has no thread-local section and no `__tlv_bootstrap`
import, and SC's path allocates nothing. Nits N1 (which segments take the shell's CRC chain) and N2 ("no new
allocation") are corrected where they were written, each with a marked note.

**Frames and code.** No new frame or stream version: frames and whole KWB1 files are byte-identical to p4j-r10
for policies 7-12 at 1, 2, 3, 4, 8 and 16 threads, on SC's
generated sets at 1, 2, 4, 8 and 16 threads and on every differential set. fncmp against p4j-r10: 10 of 156 functions differ or are new, all frame.c entry points around SC's
check statements (b4_pack, b4_pack_limited, b4_pack_crc, b4_unpack, b4_unpack_limited, b4_unpack_ex, b4_unpack_crc,
sc_word; new pack_checked, unpack_ex). Every enc_*, dec_*, pjm_* and sort function, and main, is p4j-r10's.

**Peaks.** One 16 KiB page less in each direction. Against p4j-r10 rebuilt the same day under the same link name, the
median cell is -16 KiB at 1T and 4T, decoder and encoder, and every 1T preset maximum is -16 KiB. Against the base,
p4j-r9 rebuilt under the same name, p4j-r10m1 sits +16 KiB at the median cell (decision 8's allowance), with 1T preset
maxima up to +48 KiB (decoder) and +32 KiB (encoder); R10's code sits at +32 KiB median. Every rise is listed in
lanes/M1.md.

**Speed.** Development rows, not timing (two bench.py sessions in opposite orders, with an A/A arm, one thread):
lite encode +0.02%, decode +0.02%; fast encode -0.08%, decode -0.06% (A/A arm within +-0.05%); no session cell
beyond +0.07%.

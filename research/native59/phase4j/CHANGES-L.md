# Lane L, 2026-12-18: the verifier's findings, encoder overhead, small files, auto, block count by content

CLAUDE 2026-12-18 (lane L): new file, not Codex code. Report: `.../native-perf-20261217/lanes/L.md`. Start:
`claude/p4j-r2` (92cdd7e9). A file of its own (as CHANGES-I.md was) so that the round-3 lanes do not collide in
`CHANGES.md`. Files changed: `frame.c`, `copy.h`, `FORMAT.md`, `README.md`, `equiv_test.c`, `longrun_test.c`,
`build.sh`; new: `crc.h`, `prof.h`, `probes-l/`. Not touched: `sort.c`, `transform.h`, `inverse.c`, `model/`.

## What changed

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

## Measurements

Bench rows: `bench/rows-p4j-l.tsv` (BENCH_REPS=3, one thread, 30 panel files, cycles = median of three; the machine
was shared with other agents, load 3-6). Binaries: `bench/bin/p4j-l` = commit 56e15fc2 (lane L work in progress:
every change above except the final auto thresholds, which were 0.45 / 0.80, and the per-chunk form of the split
rule, which then took the 16 chunks together; on all 30 panel files its frames for policies 7-11 are byte-identical
to the final commit's); `bench/bin/p4j-lf` = the final commit (auto measured with it). Old: `bench/bin/p4j-r2`.

### Session 1 (all presets, old and new back to back; codec after codec)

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

### Encoder overhead outside the sort and the model (item 2; p4j-l-prof, mix, one thread, cycles per input byte)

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

### Small files (item 3; panel-quick.tsv, 18 files, session 1, Mcycles)

| | round 2 | lane L |
|---|---:|---:|
| lite encode / codec 18 encode | 5,068 / 4,734 (+7.1%) | 4,744 / 4,734 (+0.2%) |
| fast decode / bzip3 decode | 5,914 / 5,966 (-0.9%) | 5,910 / 5,966 (-0.9%) |
| auto decode / bzip3 decode | 6,054 / 5,966 (+1.5%) | final rule, session 3: 6,179 against fast 6,047 |

The fixed (per-process) costs are the same for every codec here (about 15 Mcycles of start-up). The encode gap to
codec 18 was the per-byte overhead (prefilter, trials) on the 1-5 MB files of this panel, cut by item 2. The decode
gap to bzip3 is the model's decode cost on weights, parquet, ooffice-x86, hubble and genomics (model/, lane J's).

### Auto (item 4; session 3: final binary, back to back with fast)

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

### Block count by content (item 5)

devstral, mix: 24,225,259 -> 24,120,106 bytes (-0.43%); every preset gains 0.1-0.2% of the panel total from it.
webster and akiyo stay one block. Per-chunk means: devstral 5.83 bits, webster 4.95, akiyo 3.57; prefixes of
40-64 MiB of webster + akiyo + devstral + feather 4.40-4.95 (not split). The first form of the rule (entropy of the
16 chunks together, in `p4j-l`) split a 56 MiB prefix of webster + akiyo and lost 1.78% there; the per-chunk form
does not (`probes-l/splitmix.sh`: 36, 48, 56, 60, 64 MiB all identical to one block).

### Decoder memory (item 1a; peak footprint of the whole command, MiB, `/usr/bin/time -l`; machine shared)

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

### Four threads (KW_THREADS=4, wall seconds, three runs each, old and new alternated; machine shared)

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

## Proofs (final commit)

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

## For the integrator

- `bench/wrappers/kwrap.h` computes its own single-chain CRC-32C over every input and output (about 0.4 c/B per
  direction); `crc.h`'s three-stream form gives the same value at about a third of the cost and would help every
  codec measured through the shell. Not changed here (not lane L's file).
- `inverse.c` scales poorly with threads (a 64 MiB policy 7 block: 1.14 s at one thread, 0.97 s at four); with the
  inverses now one at a time this is what is left of the 4-thread decode time.
- Decoder peak above codec 18 on some single-block files (akiyo 180 against 172 MiB, the feather file 90 against
  83, a 64 MiB input 333 against 303): 4(n+1) bytes of links plus the n-byte output for one block of up to 64 MiB.
  Lowering it needs the inverse (`inverse.c`) to work in less than 4 bytes per symbol.
- The small-file decode gap to bzip3 is the model's (lane J).

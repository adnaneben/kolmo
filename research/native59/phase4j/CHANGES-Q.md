# phase4j CHANGES, lane Q (Claude, 2026-12-18): the model's decoder, same bytes

CLAUDE 2026-12-18 (lane Q). New file. Lane Q changed only `model/`: `pjm.c`, `pjm.h`, `DESIGN.md`, `build.sh`,
`test.sh`, and two new files, `gentables.c` and the generated `pjm_tables.h`. The frame, `frame.c`, `build.sh` of
phase4j and every other file are unchanged; no patch for them is needed (`build.sh cli` compiles `model/pjm.c`, which
includes `pjm_tables.h` from its own folder). Every change in the code carries a `CLAUDE 2026-12-18 (lane Q):`
comment. Notes with all measurements: `lanes/Q.md`.

**Bytes: unchanged.** All 30 panel files, policies 8 to 12, 1 and 4 threads: frames byte-identical to
`bench/bin/p4j-r3` (300 cases). Scalar, x86-64 and x86-64 scalar builds (Rosetta): byte-identical (150 cases).
The PJM stream version stays 2. The allowed byte change (fast, strong, auto) was not used.

## Numbers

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

## Targets

| Target | Result |
|---|---|
| Fast decode -15% (model alone), same bytes | **missed**: -9.2% (whole codec -6.5%) |
| Lite decode 55.1 -> 47 or less (-15%) | **met** in the model (-15.6%); whole codec -11% |
| Mix decode -8% | **missed narrowly**: -7.3% in the model (-8.0% in an earlier run of the same code); whole codec -5.4% |
| Mix encode 46 -> 43 | **not reached**: unchanged |
| Small blocks: remove fixed costs | constant tables moved to build time: -170 to -180 thousand instructions per call; what remains is listed below |

## What changed (pjm.c)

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

## Not done

- Fast decode -15% and mix encode 43: see lanes/Q.md, "Not done", for every attempt and why the stream-changing
  route cannot pay (removing fast's head final map altogether costs +1% bytes and saves only 21% of the decode).
- Remaining fixed costs: the 620 KB of final maps that fast and strong initialise per segment (about 47 thousand
  cycles), the plain tree of blocks under 131,072 bytes.

## Provenance

No file listed in the programme's provenance rule was opened; no source of bsc, libbsc, libsais, bzip3, bzip2,
divsufsort or zstd was read. The stretch and squash functions and logistic mixing are lane D's (Mahoney's
construction, cited in `pjm.c` and DESIGN.md). Keeping a stretched copy next to a counter is lane Q's engineering
step, written from the arithmetic in `pjm.c`; lane Q cites no source for it and did not check whether any of the
libraries named above does the same.

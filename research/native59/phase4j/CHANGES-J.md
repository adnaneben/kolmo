# Lane J (round 3): the model's encoder

CLAUDE 2026-12-18 (lane J). New file. Lane J changed only `model/` (`pjm.c`, `pjm.h`, `DESIGN.md`). The frame,
the stream and every byte are unchanged: no stream version, no `frame.c` change. Report: lanes/J.md in the
native-perf-20261217 folder. Every code change carries a "CLAUDE 2026-12-18 (lane J)" comment.

Nothing measured here is official timing. The machine was shared throughout (load 5 to 7, other lanes running
sanitizer and equivalence tests).

## What changed (all same bytes)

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

## Numbers

### Model alone (pjcyc, four strings of lane G, 71 MB; median of 3; two runs of each binary back to back)

Cycles per byte. "Spread" is the larger difference between the two runs of the same binary.

| Preset | encode r2 | encode J | change | decode r2 | decode J | change | spread |
|---|---:|---:|---:|---:|---:|---:|---:|
| lite | 41.95 | 32.80 | -21.8% | 58.55 | 55.05 | -6.0% | enc 0.1, dec 0.1 |
| mix | 57.90 | 46.00 | -20.6% | 71.15 | 69.70 | -2.0% | enc 0.4, dec 1.0 |
| fast | 71.00 | 57.00 | -19.7% | 98.60 | 96.40 | -2.2% | enc 0.6, dec 0.2 |
| strong | 93.00 | 81.95 | -11.9% | 139.00 | 134.05 | -3.6% | enc 1.1, dec 3.5 |

Instructions per byte rose for the encoder (mix 194.9 -> 234.0: the masked skip rule does the update's arithmetic
every time) while cycles fell.

### Whole codec (bench.py, BENCH_REPS=3, CYCLES, 30 panel files, one thread; rows-p4j-j.tsv)

| Codec | out bytes | enc c/B | dec c/B |
|---|---:|---:|---:|
| p4j-r2-mix | 77,296,211 | 143.8 | 116.5 |
| p4j-j-mix | 77,296,211 | 129.3 (-10.1%) | 113.3 (-2.7%) |
| p4j-r2-fast | 76,691,048 | 155.5 | 148.5 |
| p4j-j-fast | 76,691,048 | 147.0 (-5.5%) | 149.5 (+0.7%, within the noise) |
| p4j-j-lite | 78,142,212 | 114.8 | 96.9 |
| p4j-j-strong | 76,387,095 | 168.5 | 189.1 |
| p4j-j-auto | 76,680,393 | 149.0 | 149.5 |

### Four threads (wall seconds, /usr/bin/time, KW_THREADS=4, medians of 3, alternated; shared machine)

webster, akiyo_cif.y4m and real_devstral_vblk0.gguf at policies 8-11: encode -2% to -17% in 11 of 12 cases;
webster at lite read +5% in the first set and equal (1.16 s against 1.16 s, five more runs each) in a re-run.
Decode -6% to +4%, within the noise of 0.01 s timers at load 5. Details in lanes/J.md.

## Targets

| Target | Result |
|---|---|
| lite model-alone encode <= 32 c/B | missed: 32.8 |
| mix <= 43 | missed: 46.0 |
| fast -15% | met: -19.7% |
| decode no slower | met in the model alone (every preset faster); whole codec fast +0.7% within the noise |
| fast decode -15% more | missed: -2.2% (three attempts, see DESIGN.md 7.1) |
| bytes identical | yes |

## Proofs

- `model/test.sh` (12 steps, native and ASan+UBSan, segment build): all PASS.
- All 33 block-sorted panel strings, 5 presets, 1 and 4 threads: stream hashes identical to lane G's code, round
  trip exact; one 67,108,864-byte string (two joined): identical, exact.
- `panel_builds.sh` p4j-j with -scalar, -x86, -x86-scalar, policies 8-12, 30 files: 150 cases ALL SAME.
- `panel_cmp.sh` bench/bin/p4j-r2 against bench/bin/p4j-j, policies 8-12, threads 1 and 4: 300 cases ALL SAME.

## Provenance

Ideas: software pipelining (Lam, PLDI 1988) for the queue; the high-half multiply is plain arithmetic; the rest
are standard branch-free forms. No file of BRIEF rule 3 and no source of bsc, libbsc, libsais, bzip3, bzip2,
divsufsort or zstd was opened. Lane J did not check whether any of those libraries uses a delayed coder or the
same multiply; it is not claimed as new.

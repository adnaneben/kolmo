# Small inputs, phase 1: results

Review 40, SYNTHESIS top-10 item 8 (claims #90, #92, #12 and #173), on Apple M5. The method and data are in [README.md](README.md). The format-changing half (compact frame, small-block
entropy stage) is [docs/proposals/small-inputs.md](../../docs/proposals/small-inputs.md).

## Revision 2 (2026-12-05, 0.0.3 candidate): byte-identical to main

The acceptance standard (fleet4/reports/A02.md) keeps a change by default only where its per-cell effect pays. This
revision rebases on main `44164f46` and changes two things, so that levels 1-9 write **main's bytes**: all 648
settings of the harness (six kinds, 64 B-64 KiB, levels 1-9, one and ten threads) have the same output hash as main.
The size ledger is unchanged apart from the empty file.

1. **Clean per-thread tables instead of tables sized to the block.** Revision 1 sized the head tables to the block,
   which changed 38 of 648 settings by -0.009% to +0.004% (some larger). Now a small block uses the level's full
   table from a per-thread copy that is kept at its empty value, and after the parse resets only the entries its
   positions can have written. It is the same table, so the matches and the bytes are the same. The level-4 chain
   stays sized to the block, which was already exact.
2. **The level 8-9 small-block trial is off** (`KOLMO_MAX_SMALL_BLOCK` 0; build with 65536 to measure it). Revision
   1's quiet-window timings (below) put it under the standard's encode rule in 26 of 30 changed cells. Encode speed
   was 0.08-0.77x of main, and 1.07x in one cell. The rule needs >= 0.67x, and >= 0.90x where the gain is under 2%.
   No gate on size, level and plain/transformed passes every cell. The cells that passed (KV and binary at 4 KiB,
   binary at 16 KiB, code at level 9 and 4 KiB) are kinds, not size classes.

   | level, size, kind | bytes | encode speed vs main | decode speed vs main |
   |---|---|---|---|
   | 8, 256 B, log | -27.5% | 0.57x | 10.2x |
   | 8, 1 KiB, csv | -33.0% | 0.57x | 12.8x |
   | 8, 4 KiB, kv | -13.5% | 0.77x (pass) | 4.5x |
   | 8, 4 KiB, json | -13.0% | 0.50x | 4.5x |
   | 8, 16 KiB, binary | -1.0% | 0.95x (pass) | 1.1x |
   | 9, 4 KiB, csv | -29.8% | 0.08x | 9.7x |
   | 9, 16 KiB, json | -9.3% | 0.27x | 3.6x |

   The encode cost is KLZMA's fixed set-up on a small block (two 2^16 hash tables, its encoder state and price
   tables) next to QLFC's model set-up for BWT. The follow-up is to make that set-up cost scale with the block, then
   time the trial again.

Timing of this revision: the effect map queued in the review workspace's QUIET_WINDOW_QUEUE.txt (`small-inputs-effectmap`:
arms A and A2 = main 44164f46, B = this branch; L1-9 at 64 B-64 KiB plus a 1 MiB control per kind; T1, T4 and T10;
5 rounds; encode and decode time and max RSS per cell; `benchmark/small/effectmap.py`). Revision 1's timings, below,
already show the size of the effect: they come from the same per-call savings (no 0.4-4 MiB fill per call), whose
implementation differs in this revision.

## Revision 1 (43dbd17d): results

**Timings:** the review workspace's quiet window, 2026-11-26 05:40-06:02 UTC, through `tools/timed.sh`, with
`compare.sh` running main and this branch interleaved per kind and size. The 1-minute load was 2.3-3.7 for every
step (`rows/load.log`), and all 72 steps passed on their first attempt. Every row is present, every round trip
passed, and every output hash matches a separate sizes run. Rows: `rows/main-a1d39559.tsv` and `rows/pr.tsv`.
Earlier runs during this work were made at a load of 120-190 and are discarded. Profile shares quoted below are
sampled shares, not timings.

**In short** (one thread; geometric mean over the six kinds of the per-call time ratio, PR/main):
- Levels 4-7 compress 3-7x faster at 64 B (0.14-0.33), 1.2-1.6x faster at 1 KiB (0.50-0.69) and 1.2-1.4x faster at
  4 KiB (0.72-0.86), with the same bytes.
- Level 3 compresses 1.3x faster at 4 KiB (0.77) and 1.1x at 16-64 KiB (0.91-0.93). Levels 1-2 are 1.2x faster at
  4 KiB (0.85).
- Levels 8-9, on the small plain blocks that now run both coders:
  - 1.3-2.1x slower to compress (1.31-2.14);
  - 1.3-6.7x faster to decode (0.15-0.77);
  - 0.8-16% smaller.
- -T10 and -T1 take the same time and write the same bytes at every level (ratio 0.99-1.01).

### What changed (encoder only; the format is unchanged)

Every frame is version 12, and 0.0.1 and 0.0.2 decode all of it. Checked here: 1,440 decodes of this branch's frames
of 0 B to 64 KiB, six kinds, levels 3, 4, 5, 8 and 9, with the 0.0.1 build and the 0.0.2 release, all byte-exact.

1. **Empty input: the 32-byte frame** (the header with nblocks 0, as FORMAT.md §4 says), not 52 bytes with a stored
   empty block.
2. **Hash tables sized to the block** (#92, #12). Each table keeps at least four slots per position and at least 2^12
   entries; blocks above 2^(hlog-3) bytes are unchanged.
   - `ko_parse` at levels 5-7 used to fill 1-4 MiB per call whatever the input. Filling it was 17% of a level 7 call
     on a 4 KiB log in a profile, and 89% on a 110-byte line (R21).
   - The lazy parse at level 4 used 1 MiB of head table and a 16 MiB chain. Its chain is now sized to the block
     exactly, which gives the same matches.
   - The fast parse used by KLZH2 levels 1-2 and the planner's size probe took 384-768 KiB per call.
   - Bytes changed in 38 of the 648 Kolmo settings below, by at most 0.009% (all at levels 4-5).
3. **Text planning: field counts.** `tp_fieldcounts` runs for five delimiters on every text input of 4 KiB or more.
   It now counts a line that has no quotes or brackets in one vectorisable pass. The counts are identical (checked on
   2,000,090 cases), so the bytes are identical. It was 42% of a level 3 call on a 16 KiB log chunk in a profile.
4. **Levels 8 and 9, plain blocks under 64 KiB.** These blocks went to BWT unconditionally: at level 8 every one, at
   level 9 text from 4 KiB up. They are now coded with KLZMA and with BWT, and the smaller is kept, KLZMA on a tie. No
   setting is larger than before.
   - Level 8 is 0.8-16% smaller in total at 64 B-16 KiB, and up to 33% smaller on one kind (CSV 1 KiB).
   - Level 9 is 5.0% smaller at 4 KiB and 1.4% at 16 KiB.
   - Where KLZMA is kept, decoding needs no QLFC model set-up. In a profile that set-up was about 400 µs per BWT block
     whatever its size.
   - Compressing runs both coders: levels 8-9 compress these blocks 1.3-2.1x more slowly, and decode them 1.3-6.7x
     faster.

The segment arrays of `compress_impl` (80 KiB per call) were also sized to the input in this branch. That change was
dropped, because the Codex lane makes the same change (`plan_segment_capacity`, PRs #103-#110).

### Not changed, and why

- **A per-thread workspace** (#12 item 5). After the tables are sized to the block, the remaining allocations of a
  small call grow with n (the sequences and stream buffers of KLZH2). The per-call heap at levels 4-7 at 4 KiB and
  below went from 1.3-17.5 MiB to 0.2-0.6 MiB. A workspace would also keep that memory alive between calls, , and the timings
  give no reason for one: levels 4-7 are at 0.89-0.99 of main from 16 KiB up, where table sizing no
  longer applies.
- **KLZMA's fixed tables** (two 2^16 hash tables and the encoder state, about 2.5 MiB per call at levels 8-9) and its
  decoder's 2.4 MiB. Their hash widths are part of the bytes it writes. This is a follow-up.
- **QLFC model set-up**: decoder side, and #111 (static QLFC at level 8) covers it.
- **KLZH2 table and stream choices within today's format.** Short code streams already fall back to stored chunks
  when a table costs more than it saves. The remaining loss needs a mode without a transmitted table, which is a
  format change (proposal P2).

### Tables (one thread unless stated)

#### Before and after, per level and input size (one thread, six kinds together)

Size: total output bytes, PR against main. Times: geometric mean over the six kinds of the per-call time ratio (below 1.00 is faster). Heap: the largest per-call heap working set over the six kinds, main -> PR.

| level | size | bytes main | bytes PR | change | compress time PR/main | decompress time PR/main | compress heap KiB | decompress heap KiB |
|---|---|---|---|---|---|---|---|---|
| 1 | 64 B | 175617 | 175617 | +0.00% | 0.99 | 0.99 | 88 -> 88 | 0 -> 0 |
| 1 | 256 B | 387617 | 387617 | +0.00% | 0.99 | 1.00 | 88 -> 88 | 0 -> 0 |
| 1 | 1 KiB | 1025190 | 1025190 | +0.00% | 0.99 | 1.00 | 88 -> 88 | 0 -> 0 |
| 1 | 4 KiB | 3120054 | 3120054 | +0.00% | 0.85 | 0.98 | 480 -> 246 | 0 -> 0 |
| 1 | 16 KiB | 9956038 | 9956038 | +0.00% | 1.00 | 1.00 | 530 -> 402 | 0 -> 0 |
| 1 | 64 KiB | 8369172 | 8369172 | +0.00% | 1.00 | 1.02 | 688 -> 688 | 0 -> 0 |
| 2 | 64 B | 177086 | 177086 | +0.00% | 1.01 | 1.00 | 225 -> 225 | 0 -> 0 |
| 2 | 256 B | 409119 | 409119 | +0.00% | 1.00 | 1.00 | 226 -> 226 | 0 -> 0 |
| 2 | 1 KiB | 975536 | 975536 | +0.00% | 0.99 | 0.98 | 231 -> 231 | 1 -> 1 |
| 2 | 4 KiB | 2629431 | 2629431 | +0.00% | 0.85 | 0.99 | 480 -> 252 | 4 -> 4 |
| 2 | 16 KiB | 7864172 | 7864172 | +0.00% | 0.99 | 1.00 | 530 -> 402 | 16 -> 16 |
| 2 | 64 KiB | 6541308 | 6541308 | +0.00% | 0.99 | 1.00 | 688 -> 688 | 65 -> 65 |
| 3 | 64 B | 177070 | 177070 | +0.00% | 1.00 | 1.00 | 225 -> 225 | 0 -> 0 |
| 3 | 256 B | 407036 | 407036 | +0.00% | 1.00 | 0.99 | 227 -> 227 | 0 -> 0 |
| 3 | 1 KiB | 972885 | 972885 | +0.00% | 0.99 | 0.98 | 233 -> 233 | 1 -> 1 |
| 3 | 4 KiB | 2530834 | 2530834 | +0.00% | 0.77 | 0.99 | 510 -> 382 | 24 -> 24 |
| 3 | 16 KiB | 7416194 | 7416194 | +0.00% | 0.91 | 1.09 | 1152 -> 1152 | 49 -> 49 |
| 3 | 64 KiB | 6083250 | 6083250 | +0.00% | 0.93 | 1.00 | 2437 -> 2437 | 869 -> 869 |
| 4 | 64 B | 177059 | 177059 | +0.00% | 0.22 | 1.01 | 17489 -> 225 | 0 -> 0 |
| 4 | 256 B | 405618 | 405618 | +0.00% | 0.35 | 1.00 | 17490 -> 227 | 0 -> 0 |
| 4 | 1 KiB | 963916 | 963923 | +0.00% | 0.50 | 0.98 | 17493 -> 233 | 1 -> 1 |
| 4 | 4 KiB | 2486034 | 2486030 | -0.00% | 0.72 | 0.99 | 17513 -> 382 | 24 -> 24 |
| 4 | 16 KiB | 7180713 | 7180780 | +0.00% | 0.89 | 1.02 | 17797 -> 2150 | 49 -> 49 |
| 4 | 64 KiB | 5810353 | 5810353 | +0.00% | 0.96 | 1.00 | 42288 -> 26336 | 869 -> 869 |
| 5 | 64 B | 177057 | 177057 | +0.00% | 0.33 | 1.00 | 1266 -> 258 | 0 -> 0 |
| 5 | 256 B | 404451 | 404451 | +0.00% | 0.45 | 0.99 | 1268 -> 260 | 0 -> 0 |
| 5 | 1 KiB | 968424 | 968424 | +0.00% | 0.69 | 0.98 | 1278 -> 270 | 1 -> 1 |
| 5 | 4 KiB | 2440216 | 2440218 | +0.00% | 0.84 | 0.99 | 1354 -> 458 | 24 -> 24 |
| 5 | 16 KiB | 6979038 | 6979044 | +0.00% | 0.98 | 1.08 | 2150 -> 2150 | 49 -> 49 |
| 5 | 64 KiB | 5602870 | 5602870 | +0.00% | 0.98 | 0.99 | 26589 -> 26589 | 869 -> 869 |
| 6 | 64 B | 177060 | 177060 | +0.00% | 0.26 | 1.01 | 2354 -> 322 | 0 -> 0 |
| 6 | 256 B | 406293 | 406293 | +0.00% | 0.38 | 0.99 | 2356 -> 324 | 0 -> 0 |
| 6 | 1 KiB | 967886 | 967886 | +0.00% | 0.68 | 0.99 | 2366 -> 334 | 1 -> 1 |
| 6 | 4 KiB | 2414387 | 2414387 | +0.00% | 0.85 | 0.99 | 2442 -> 522 | 24 -> 24 |
| 6 | 16 KiB | 6886000 | 6886000 | +0.00% | 0.98 | 0.99 | 2930 -> 2150 | 49 -> 49 |
| 6 | 64 KiB | 5536765 | 5536765 | +0.00% | 0.99 | 1.00 | 27677 -> 26653 | 869 -> 869 |
| 7 | 64 B | 177060 | 177060 | +0.00% | 0.14 | 1.00 | 4431 -> 351 | 0 -> 0 |
| 7 | 256 B | 406294 | 406294 | +0.00% | 0.26 | 0.99 | 4434 -> 354 | 0 -> 0 |
| 7 | 1 KiB | 967602 | 967602 | +0.00% | 0.61 | 0.99 | 4443 -> 363 | 1 -> 1 |
| 7 | 4 KiB | 2411943 | 2411943 | +0.00% | 0.86 | 0.99 | 4519 -> 551 | 24 -> 24 |
| 7 | 16 KiB | 6877190 | 6877190 | +0.00% | 0.98 | 1.00 | 5007 -> 2150 | 49 -> 49 |
| 7 | 64 KiB | 5522746 | 5522746 | +0.00% | 0.99 | 0.99 | 29754 -> 26682 | 869 -> 869 |
| 8 | 64 B | 177622 | 176220 | -0.79% | 2.02 | 0.83 | 4177 -> 2561 | 4096 -> 12 |
| 8 | 256 B | 425692 | 355922 | -16.39% | 1.83 | 0.15 | 4178 -> 2562 | 4096 -> 2480 |
| 8 | 1 KiB | 993584 | 858241 | -13.62% | 1.89 | 0.20 | 4182 -> 2566 | 4096 -> 2480 |
| 8 | 4 KiB | 2494667 | 2264159 | -9.24% | 1.52 | 0.27 | 4206 -> 2590 | 4096 -> 2480 |
| 8 | 16 KiB | 6947786 | 6620303 | -4.71% | 1.40 | 0.63 | 4485 -> 2869 | 4096 -> 2480 |
| 8 | 64 KiB | 5166824 | 5166824 | +0.00% | 0.98 | 0.99 | 26336 -> 26336 | 4096 -> 2480 |
| 9 | 64 B | 173263 | 173263 | +0.00% | 0.96 | 1.00 | 4177 -> 2561 | 12 -> 12 |
| 9 | 256 B | 344652 | 344652 | +0.00% | 1.01 | 1.00 | 4178 -> 2562 | 4096 -> 2480 |
| 9 | 1 KiB | 807723 | 807723 | +0.00% | 1.00 | 1.00 | 4182 -> 2566 | 4096 -> 2480 |
| 9 | 4 KiB | 2303373 | 2188249 | -5.00% | 2.14 | 0.36 | 4200 -> 2584 | 4096 -> 2480 |
| 9 | 16 KiB | 6519765 | 6428912 | -1.39% | 1.31 | 0.77 | 4272 -> 2656 | 4096 -> 2480 |
| 9 | 64 KiB | 5123127 | 5123127 | +0.00% | 0.99 | 1.00 | 26336 -> 26336 | 4096 -> 2480 |

#### Size change per kind (PR against main, one thread)

Only settings whose bytes changed; every other (kind, size, level) wrote identical bytes (same FNV-1a hash).

| kind | size | level | main | PR | change |
|---|---|---|---|---|---|
| json | 256 B | 8 | 74540 | 57886 | -22.342% |
| json | 1 KiB | 8 | 151676 | 129091 | -14.890% |
| json | 4 KiB | 4 | 338756 | 338758 | +0.001% |
| json | 4 KiB | 8 | 349186 | 303926 | -12.962% |
| json | 4 KiB | 9 | 349001 | 300646 | -13.855% |
| json | 16 KiB | 4 | 880991 | 880990 | -0.000% |
| json | 16 KiB | 5 | 868885 | 868887 | +0.000% |
| json | 16 KiB | 8 | 887096 | 827063 | -6.767% |
| json | 16 KiB | 9 | 887096 | 804367 | -9.326% |
| log | 256 B | 8 | 73446 | 53243 | -27.507% |
| log | 1 KiB | 8 | 125686 | 97907 | -22.102% |
| log | 4 KiB | 4 | 246114 | 246115 | +0.000% |
| log | 4 KiB | 5 | 245190 | 245192 | +0.001% |
| log | 4 KiB | 8 | 248870 | 219065 | -11.976% |
| log | 4 KiB | 9 | 248870 | 211633 | -14.962% |
| log | 16 KiB | 4 | 458232 | 458231 | -0.000% |
| csv | 256 B | 8 | 55506 | 41622 | -25.014% |
| csv | 1 KiB | 8 | 76394 | 51212 | -32.963% |
| csv | 4 KiB | 4 | 63533 | 63527 | -0.009% |
| csv | 4 KiB | 8 | 61836 | 44901 | -27.387% |
| csv | 4 KiB | 9 | 61836 | 43433 | -29.761% |
| kv | 1 KiB | 8 | 275446 | 270615 | -1.754% |
| kv | 4 KiB | 4 | 806918 | 806920 | +0.000% |
| kv | 4 KiB | 8 | 845950 | 732109 | -13.457% |
| kv | 16 KiB | 4 | 2394025 | 2394040 | +0.001% |
| kv | 16 KiB | 5 | 2356137 | 2356136 | -0.000% |
| kv | 16 KiB | 8 | 2447402 | 2209871 | -9.705% |
| code | 64 B | 8 | 29512 | 28879 | -2.145% |
| code | 256 B | 8 | 68130 | 54394 | -20.161% |
| code | 1 KiB | 4 | 148513 | 148512 | -0.001% |
| code | 1 KiB | 8 | 144884 | 129818 | -10.399% |
| code | 4 KiB | 4 | 402329 | 402326 | -0.001% |
| code | 4 KiB | 5 | 394854 | 394854 | +0.000% |
| code | 4 KiB | 8 | 387904 | 372892 | -3.870% |
| code | 4 KiB | 9 | 372890 | 361761 | -2.985% |
| code | 16 KiB | 4 | 1260591 | 1260617 | +0.002% |
| code | 16 KiB | 5 | 1228185 | 1228187 | +0.000% |
| code | 16 KiB | 8 | 1182970 | 1171725 | -0.951% |
| code | 16 KiB | 9 | 1152078 | 1143954 | -0.705% |
| binary | 64 B | 8 | 29674 | 28905 | -2.591% |
| binary | 256 B | 8 | 75222 | 69929 | -7.037% |
| binary | 1 KiB | 4 | 220351 | 220359 | +0.004% |
| binary | 1 KiB | 8 | 219498 | 179598 | -18.178% |
| binary | 4 KiB | 4 | 628384 | 628384 | +0.000% |
| binary | 4 KiB | 8 | 600921 | 591266 | -1.607% |
| binary | 16 KiB | 4 | 2151637 | 2151665 | +0.001% |
| binary | 16 KiB | 5 | 2043550 | 2043553 | +0.000% |
| binary | 16 KiB | 8 | 1951812 | 1933138 | -0.957% |

276 settings identical, 48 changed.

#### One and ten threads (PR)

| level | settings | same bytes at -T1 and -T10 | compress time T10/T1 (geo. mean) | decompress time T10/T1 |
|---|---|---|---|---|
| 1 | 36 | 36 | 1.00 | 1.00 |
| 2 | 36 | 36 | 1.00 | 1.00 |
| 3 | 36 | 36 | 1.00 | 1.00 |
| 4 | 36 | 36 | 1.00 | 0.99 |
| 5 | 36 | 36 | 1.00 | 1.00 |
| 6 | 36 | 36 | 1.00 | 1.00 |
| 7 | 36 | 36 | 1.00 | 1.00 |
| 8 | 36 | 36 | 1.00 | 1.00 |
| 9 | 36 | 36 | 1.00 | 1.01 |

#### Ratio against zstd, Brotli and LZ4 (PR, one thread)

Input bytes / output bytes over all items of the kind and size (higher is better). Kolmo frames carry 52 bytes of container per item (32 header, 16 index, 4 plan), zstd 9-13 (content size, no checksum), the LZ4 frame 7-15 + 4, Brotli none.

| kind | size | K1 | K2 | K3 | K5 | K7 | K9 | lz4 1 | zstd 1 | zstd 3 | zstd 9 | zstd 19 | brotli 5 | brotli 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| json | 64 B | 0.552 | 0.552 | 0.552 | 0.552 | 0.552 | 0.557 | 0.819 | 0.877 | 0.877 | 0.877 | 0.884 | 1.004 | 0.956 |
| json | 256 B | 0.953 | 0.887 | 0.897 | 0.900 | 0.889 | 1.128 | 1.145 | 1.414 | 1.415 | 1.418 | 1.450 | 1.621 | 1.588 |
| json | 1 KiB | 1.526 | 1.733 | 1.730 | 1.700 | 1.651 | 2.028 | 1.678 | 2.223 | 2.245 | 2.268 | 2.266 | 2.476 | 2.616 |
| json | 4 KiB | 2.353 | 2.990 | 3.021 | 3.100 | 3.115 | 3.474 | 2.478 | 3.441 | 3.485 | 3.599 | 3.625 | 3.834 | 4.176 |
| json | 16 KiB | 3.261 | 4.484 | 4.577 | 4.808 | 4.865 | 5.194 | 3.336 | 4.766 | 4.856 | 5.101 | 5.189 | 5.331 | 5.924 |
| json | 64 KiB | 4.124 | 5.797 | 5.970 | 6.379 | 6.475 | 6.687 | 4.096 | 5.925 | 6.117 | 6.482 | 6.697 | 6.693 | 7.619 |
| log | 64 B | 0.552 | 0.552 | 0.552 | 0.552 | 0.552 | 0.552 | 0.810 | 0.877 | 0.877 | 0.877 | 0.893 | 0.989 | 0.957 |
| log | 256 B | 1.123 | 1.038 | 1.040 | 1.042 | 1.039 | 1.226 | 1.329 | 1.600 | 1.603 | 1.604 | 1.642 | 1.794 | 1.759 |
| log | 1 KiB | 2.107 | 2.171 | 2.171 | 2.210 | 2.186 | 2.680 | 2.307 | 2.973 | 3.001 | 3.074 | 3.092 | 3.369 | 3.443 |
| log | 4 KiB | 3.225 | 3.982 | 4.038 | 4.260 | 4.271 | 4.935 | 3.384 | 4.734 | 4.782 | 5.169 | 5.178 | 5.453 | 5.795 |
| log | 16 KiB | 4.317 | 6.078 | 6.396 | 7.065 | 7.258 | 8.128 | 4.412 | 6.632 | 6.777 | 7.683 | 7.830 | 7.761 | 8.587 |
| log | 64 KiB | 5.163 | 7.573 | 8.173 | 9.591 | 10.159 | 11.702 | 5.186 | 7.976 | 8.258 | 9.705 | 10.390 | 9.592 | 11.139 |
| csv | 64 B | 0.552 | 0.552 | 0.552 | 0.552 | 0.552 | 0.573 | 0.812 | 0.961 | 0.877 | 0.877 | 0.986 | 1.117 | 1.048 |
| csv | 256 B | 1.333 | 1.213 | 1.219 | 1.251 | 1.240 | 1.568 | 1.638 | 2.093 | 2.043 | 2.067 | 2.108 | 2.288 | 2.325 |
| csv | 1 KiB | 3.907 | 3.655 | 3.692 | 3.851 | 3.864 | 5.120 | 4.146 | 6.200 | 6.065 | 6.304 | 6.449 | 6.661 | 6.980 |
| csv | 4 KiB | 7.941 | 8.610 | 8.893 | 9.437 | 9.532 | 13.580 | 7.424 | 13.857 | 13.274 | 14.973 | 15.675 | 15.433 | 17.152 |
| csv | 16 KiB | 11.466 | 16.404 | 16.141 | 17.004 | 17.283 | 21.706 | 10.694 | 22.078 | 19.930 | 24.423 | 27.003 | 24.176 | 29.154 |
| csv | 64 KiB | 13.291 | 21.441 | 28.879 | 32.183 | 32.885 | 38.950 | 12.675 | 26.111 | 22.810 | 29.831 | 35.021 | 28.940 | 36.470 |
| kv | 64 B | 0.553 | 0.552 | 0.552 | 0.552 | 0.552 | 0.552 | 0.815 | 0.877 | 0.877 | 0.877 | 0.877 | 0.948 | 0.945 |
| kv | 256 B | 0.845 | 0.832 | 0.832 | 0.832 | 0.832 | 0.888 | 0.967 | 0.978 | 0.984 | 0.986 | 1.003 | 1.055 | 1.012 |
| kv | 1 KiB | 1.002 | 1.010 | 1.009 | 1.004 | 1.007 | 1.176 | 1.054 | 1.163 | 1.171 | 1.179 | 1.197 | 1.210 | 1.256 |
| kv | 4 KiB | 1.134 | 1.266 | 1.290 | 1.321 | 1.333 | 1.435 | 1.174 | 1.366 | 1.379 | 1.393 | 1.425 | 1.407 | 1.486 |
| kv | 16 KiB | 1.440 | 1.694 | 1.701 | 1.780 | 1.791 | 1.907 | 1.479 | 1.765 | 1.772 | 1.811 | 1.842 | 1.829 | 1.948 |
| kv | 64 KiB | 1.940 | 2.333 | 2.280 | 2.448 | 2.437 | 2.649 | 1.924 | 2.309 | 2.408 | 2.474 | 2.489 | 2.506 | 2.679 |
| code | 64 B | 0.577 | 0.560 | 0.560 | 0.560 | 0.560 | 0.585 | 0.864 | 0.950 | 0.952 | 0.955 | 0.987 | 1.105 | 1.079 |
| code | 256 B | 1.050 | 0.998 | 1.001 | 1.006 | 1.002 | 1.206 | 1.258 | 1.530 | 1.538 | 1.551 | 1.587 | 1.734 | 1.777 |
| code | 1 KiB | 1.538 | 1.732 | 1.737 | 1.745 | 1.735 | 2.034 | 1.689 | 2.201 | 2.221 | 2.274 | 2.302 | 2.468 | 2.667 |
| code | 4 KiB | 1.934 | 2.479 | 2.536 | 2.645 | 2.658 | 2.887 | 2.058 | 2.805 | 2.854 | 2.944 | 3.004 | 3.112 | 3.433 |
| code | 16 KiB | 2.285 | 3.069 | 3.195 | 3.402 | 3.422 | 3.652 | 2.365 | 3.246 | 3.299 | 3.483 | 3.584 | 3.586 | 3.988 |
| code | 64 KiB | 2.642 | 3.514 | 3.717 | 4.023 | 4.064 | 4.399 | 2.635 | 3.583 | 3.678 | 3.985 | 4.139 | 4.037 | 4.503 |
| binary | 64 B | 0.565 | 0.556 | 0.556 | 0.556 | 0.556 | 0.579 | 0.844 | 0.919 | 0.923 | 0.924 | 0.928 | 0.993 | 0.984 |
| binary | 256 B | 0.907 | 0.878 | 0.886 | 0.894 | 0.893 | 1.024 | 1.066 | 1.149 | 1.156 | 1.168 | 1.212 | 1.213 | 1.170 |
| binary | 1 KiB | 1.130 | 1.177 | 1.186 | 1.202 | 1.239 | 1.463 | 1.224 | 1.425 | 1.446 | 1.467 | 1.538 | 1.508 | 1.563 |
| binary | 4 KiB | 1.289 | 1.499 | 1.650 | 1.728 | 1.776 | 1.942 | 1.325 | 1.612 | 1.661 | 1.689 | 1.791 | 1.724 | 1.823 |
| binary | 16 KiB | 1.332 | 1.652 | 1.907 | 2.053 | 2.112 | 2.248 | 1.410 | 1.737 | 1.799 | 1.847 | 1.973 | 1.886 | 2.032 |
| binary | 64 KiB | 1.403 | 1.738 | 2.060 | 2.244 | 2.304 | 2.467 | 1.467 | 1.727 | 1.834 | 1.956 | 2.090 | 2.005 | 2.182 |

#### Time per call, microseconds (PR, one thread): compress / decompress

| kind | size | K1 | K2 | K3 | K5 | K7 | K9 | lz4 1 | zstd 1 | zstd 3 | zstd 9 | zstd 19 | brotli 5 | brotli 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| json | 64 B | 1.2 / 0.6 | 2.4 / 0.6 | 2.7 / 0.6 | 4.5 / 0.6 | 7.4 / 0.6 | 56.7 / 1.9 | 0.1 / 0.0 | 0.8 / 0.0 | 0.6 / 0.0 | 0.8 / 0.0 | 6.3 / 0.2 | 6.9 / 0.8 | 281 / 0.6 |
| json | 256 B | 1.4 / 0.6 | 4.5 / 0.7 | 5.1 / 0.7 | 8.4 / 0.7 | 10.5 / 0.7 | 81.9 / 4.8 | 0.2 / 0.1 | 2.2 / 1.2 | 2.4 / 1.2 | 3.6 / 1.2 | 13.8 / 1.2 | 10.2 / 1.4 | 439 / 2.1 |
| json | 1 KiB | 1.8 / 0.7 | 6.2 / 2.0 | 7.9 / 2.1 | 20.6 / 2.2 | 41.7 / 2.5 | 166 / 13.2 | 0.7 / 0.1 | 3.1 / 1.2 | 3.3 / 1.3 | 8.4 / 1.3 | 78.6 / 1.3 | 20.6 / 2.6 | 972 / 4.0 |
| json | 4 KiB | 5.2 / 1.0 | 11.9 / 5.4 | 23.7 / 5.4 | 89.1 / 5.5 | 284 / 5.6 | 522 / 35.5 | 2.0 / 0.5 | 6.2 / 2.7 | 6.9 / 2.8 | 35.5 / 2.5 | 437 / 2.9 | 44.2 / 6.8 | 2764 / 9.3 |
| json | 16 KiB | 17.9 / 2.9 | 30.0 / 11.0 | 86.0 / 11.1 | 986 / 11.1 | 4926 / 11.5 | 1953 / 101 | 9.3 / 2.1 | 16.2 / 6.8 | 19.1 / 7.0 | 190 / 6.6 | 2131 / 7.3 | 119 / 19.8 | 9978 / 25.5 |
| json | 64 KiB | 65.6 / 9.7 | 91.4 / 27.6 | 460 / 28.0 | 6263 / 31.0 | 23878 / 32.4 | 2857 / 1029 | 37.2 / 8.1 | 47.0 / 19.9 | 54.4 / 20.4 | 330 / 20.0 | 9958 / 22.1 | 382 / 59.5 | 38569 / 75.7 |
| log | 64 B | 1.2 / 0.6 | 2.5 / 0.6 | 2.7 / 0.6 | 4.4 / 0.6 | 6.1 / 0.6 | 16.2 / 0.6 | 0.1 / 0.0 | 1.6 / 0.0 | 1.6 / 0.0 | 1.9 / 0.0 | 5.6 / 0.3 | 6.9 / 0.7 | 441 / 0.4 |
| log | 256 B | 1.4 / 0.6 | 4.5 / 0.7 | 5.0 / 0.7 | 8.0 / 0.7 | 12.1 / 0.7 | 87.4 / 4.5 | 0.1 / 0.1 | 2.1 / 1.1 | 2.2 / 1.1 | 3.4 / 1.1 | 16.4 / 1.1 | 10.0 / 1.3 | 547 / 1.8 |
| log | 1 KiB | 1.6 / 0.7 | 6.0 / 1.7 | 7.2 / 1.7 | 20.1 / 1.6 | 48.8 / 1.7 | 165 / 9.9 | 0.5 / 0.1 | 2.7 / 1.1 | 2.8 / 1.1 | 8.0 / 1.1 | 94.5 / 1.2 | 18.6 / 2.2 | 951 / 3.3 |
| log | 4 KiB | 5.2 / 1.1 | 11.2 / 4.7 | 30.8 / 4.7 | 109 / 4.6 | 268 / 4.6 | 515 / 24.7 | 1.9 / 0.5 | 5.6 / 2.4 | 5.8 / 2.4 | 35.4 / 2.0 | 506 / 2.0 | 37.3 / 5.1 | 2789 / 6.9 |
| log | 16 KiB | 18.5 / 3.4 | 28.8 / 10.1 | 211 / 22.5 | 1166 / 22.5 | 4925 / 23.2 | 2097 / 79.3 | 9.5 / 2.4 | 15.3 / 6.2 | 16.7 / 6.5 | 180 / 5.0 | 2605 / 5.3 | 96.3 / 14.6 | 9857 / 17.0 |
| log | 64 KiB | 69.6 / 11.9 | 90.8 / 28.8 | 1048 / 79.2 | 5850 / 79.3 | 20419 / 77.3 | 17526 / 248 | 35.9 / 9.6 | 47.1 / 21.2 | 50.5 / 20.9 | 343 / 16.0 | 12209 / 15.3 | 304 / 43.4 | 40557 / 45.9 |
| csv | 64 B | 1.2 / 0.6 | 2.3 / 0.6 | 2.6 / 0.6 | 5.0 / 0.6 | 7.0 / 0.6 | 55.8 / 2.0 | 0.1 / 0.0 | 1.2 / 0.6 | 0.5 / 0.0 | 0.8 / 0.0 | 5.6 / 0.7 | 6.6 / 0.8 | 298 / 1.2 |
| csv | 256 B | 1.3 / 0.6 | 4.2 / 0.7 | 4.6 / 0.7 | 7.5 / 0.7 | 21.9 / 0.7 | 87.5 / 3.3 | 0.1 / 0.1 | 2.1 / 1.0 | 2.1 / 1.0 | 3.0 / 1.0 | 10.2 / 1.0 | 8.5 / 1.2 | 383 / 1.8 |
| csv | 1 KiB | 1.4 / 0.7 | 4.4 / 0.8 | 5.3 / 0.8 | 15.3 / 0.8 | 157 / 0.8 | 256 / 4.2 | 0.5 / 0.1 | 2.3 / 1.1 | 2.4 / 1.1 | 4.8 / 1.2 | 194 / 1.2 | 11.7 / 1.6 | 1054 / 2.1 |
| csv | 4 KiB | 3.8 / 0.9 | 7.8 / 2.6 | 22.1 / 2.4 | 78.0 / 2.4 | 952 / 2.4 | 1208 / 7.1 | 1.1 / 0.3 | 3.2 / 1.7 | 3.4 / 2.0 | 20.3 / 1.7 | 1366 / 1.8 | 22.4 / 2.1 | 4022 / 2.8 |
| csv | 16 KiB | 12.1 / 1.7 | 17.9 / 6.0 | 272 / 39.8 | 715 / 39.9 | 6199 / 24.0 | 1960 / 37.9 | 3.2 / 1.1 | 6.6 / 2.9 | 6.7 / 3.0 | 117 / 2.5 | 7561 / 2.5 | 55.1 / 4.1 | 16975 / 5.2 |
| csv | 64 KiB | 42.3 / 5.0 | 51.8 / 15.3 | 856 / 81.7 | 2960 / 81.0 | 35532 / 81.6 | 31065 / 125 | 10.7 / 4.0 | 19.3 / 7.9 | 19.9 / 8.8 | 230 / 6.2 | 22396 / 6.2 | 176 / 11.6 | 70330 / 15.2 |
| kv | 64 B | 1.2 / 0.6 | 2.9 / 0.6 | 3.1 / 0.6 | 4.8 / 0.6 | 6.3 / 0.6 | 16.7 / 0.6 | 0.1 / 0.0 | 1.1 / 0.0 | 1.0 / 0.0 | 1.3 / 0.0 | 6.4 / 0.0 | 7.4 / 0.3 | 403 / 0.2 |
| kv | 256 B | 1.4 / 0.6 | 5.2 / 0.6 | 6.1 / 0.6 | 9.4 / 0.6 | 11.2 / 0.6 | 102 / 6.4 | 0.2 / 0.0 | 3.5 / 0.0 | 3.6 / 0.1 | 5.1 / 0.1 | 15.3 / 0.8 | 12.2 / 1.4 | 630 / 1.8 |
| kv | 1 KiB | 2.0 / 0.7 | 9.2 / 3.4 | 11.9 / 3.4 | 23.5 / 2.8 | 28.7 / 2.1 | 210 / 22.9 | 0.8 / 0.1 | 4.9 / 1.7 | 5.4 / 1.8 | 11.9 / 1.9 | 46.0 / 2.0 | 26.2 / 4.5 | 1184 / 7.1 |
| kv | 4 KiB | 289 / 1.1 | 305 / 7.1 | 506 / 7.8 | 568 / 8.0 | 600 / 8.3 | 1093 / 82.5 | 3.1 / 0.6 | 9.6 / 4.2 | 11.4 / 4.4 | 40.0 / 4.2 | 192 / 4.9 | 64.8 / 13.1 | 3188 / 21.4 |
| kv | 16 KiB | 50.1 / 4.5 | 73.2 / 15.3 | 772 / 16.0 | 2171 / 16.3 | 2739 / 17.2 | 3252 / 256 | 14.8 / 2.8 | 27.1 / 11.5 | 35.7 / 12.0 | 192 / 11.6 | 1070 / 14.5 | 184 / 40.4 | 11812 / 60.3 |
| kv | 64 KiB | 154 / 13.8 | 197 / 39.3 | 1297 / 41.5 | 8593 / 41.6 | 12362 / 42.6 | 10829 / 725 | 60.1 / 11.1 | 85.8 / 35.6 | 109 / 35.2 | 455 / 35.6 | 6355 / 41.0 | 586 / 114 | 52744 / 159 |
| code | 64 B | 1.2 / 0.6 | 2.9 / 0.6 | 3.2 / 0.6 | 5.2 / 0.6 | 7.1 / 0.6 | 40.9 / 1.2 | 0.1 / 0.0 | 0.9 / 0.1 | 0.8 / 0.1 | 1.1 / 0.1 | 5.0 / 0.5 | 7.2 / 0.8 | 327 / 0.8 |
| code | 256 B | 1.3 / 0.6 | 4.6 / 0.8 | 5.3 / 0.8 | 9.3 / 0.7 | 14.1 / 0.7 | 81.3 / 4.0 | 0.2 / 0.1 | 2.0 / 1.0 | 2.1 / 0.9 | 3.5 / 1.0 | 17.2 / 1.0 | 11.3 / 1.2 | 533 / 1.7 |
| code | 1 KiB | 1.8 / 0.7 | 7.2 / 2.1 | 8.9 / 2.2 | 27.2 / 2.4 | 59.0 / 2.6 | 166 / 11.7 | 0.7 / 0.1 | 3.1 / 1.2 | 3.5 / 1.4 | 10.6 / 1.3 | 83.0 / 1.4 | 22.2 / 2.7 | 1036 / 3.6 |
| code | 4 KiB | 95.8 / 1.2 | 103 / 5.4 | 174 / 6.0 | 264 / 6.1 | 469 / 6.2 | 678 / 50.8 | 3.0 / 0.6 | 7.5 / 2.9 | 8.6 / 3.0 | 44.4 / 2.8 | 387 / 3.1 | 52.9 / 8.3 | 2954 / 10.1 |
| code | 16 KiB | 34.1 / 3.9 | 48.3 / 12.0 | 282 / 14.0 | 1728 / 14.2 | 5008 / 14.8 | 2470 / 233 | 15.2 / 2.7 | 24.5 / 8.9 | 28.2 / 9.4 | 227 / 8.6 | 1870 / 9.4 | 159 / 27.4 | 11019 / 32.8 |
| code | 64 KiB | 125 / 13.6 | 157 / 34.3 | 995 / 40.1 | 7961 / 41.8 | 22928 / 42.7 | 7170 / 974 | 60.8 / 11.0 | 75.7 / 28.2 | 90.3 / 29.9 | 532 / 28.6 | 7954 / 31.5 | 544 / 86.8 | 48906 / 107 |
| binary | 64 B | 1.2 / 0.6 | 3.0 / 0.6 | 3.4 / 0.6 | 5.5 / 0.6 | 7.4 / 0.6 | 32.0 / 1.0 | 0.1 / 0.0 | 2.0 / 0.1 | 1.6 / 0.0 | 1.8 / 0.0 | 8.7 / 0.2 | 8.0 / 0.3 | 509 / 0.4 |
| binary | 256 B | 1.4 / 0.6 | 5.3 / 0.6 | 6.3 / 0.7 | 10.5 / 0.7 | 13.7 / 0.7 | 93.8 / 5.3 | 0.2 / 0.1 | 3.4 / 1.2 | 3.5 / 0.9 | 5.2 / 0.8 | 18.8 / 1.2 | 14.0 / 1.5 | 791 / 1.9 |
| binary | 1 KiB | 1.8 / 0.7 | 9.7 / 3.4 | 12.4 / 3.3 | 30.0 / 2.8 | 50.7 / 2.6 | 200 / 18.9 | 0.8 / 0.2 | 4.8 / 1.7 | 5.3 / 1.8 | 13.8 / 1.8 | 62.3 / 2.1 | 29.5 / 4.9 | 1405 / 6.6 |
| binary | 4 KiB | 330 / 1.2 | 343 / 7.4 | 548 / 9.2 | 644 / 9.5 | 804 / 10.0 | 914 / 60.5 | 3.9 / 0.7 | 9.7 / 4.2 | 12.1 / 4.5 | 51.9 / 4.5 | 272 / 5.7 | 73.9 / 14.7 | 3438 / 20.6 |
| binary | 16 KiB | 87.0 / 4.6 | 132 / 16.3 | 795 / 23.4 | 2738 / 24.8 | 4513 / 27.2 | 2943 / 220 | 19.3 / 3.2 | 30.5 / 13.5 | 41.5 / 15.3 | 265 / 14.9 | 1288 / 19.9 | 233 / 51.7 | 11945 / 66.2 |
| binary | 64 KiB | 289 / 18.1 | 394 / 46.3 | 1835 / 73.2 | 10305 / 76.9 | 18054 / 81.6 | 17442 / 792 | 82.1 / 13.3 | 93.3 / 47.0 | 135 / 49.5 | 707 / 53.9 | 6082 / 69.4 | 882 / 190 | 66330 / 226 |

#### Heap working set of one call, KiB (PR): compress / decompress, largest over the six kinds

| size | K1 | K2 | K3 | K5 | K7 | K9 | lz4 1 | zstd 1 | zstd 3 | zstd 9 | zstd 19 | brotli 5 | brotli 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 64 B | 88 / 0 | 225 / 0 | 225 / 0 | 258 / 0 | 351 / 0 | 2561 / 12 | 21 / 145 | 126 / 102 | 126 / 102 | 126 / 102 | 278 / 102 | 1350 / 35 | 760 / 52 |
| 256 B | 88 / 0 | 226 / 0 | 227 / 0 | 260 / 0 | 354 / 0 | 2562 / 2480 | 21 / 145 | 126 / 102 | 126 / 102 | 130 / 102 | 278 / 102 | 1353 / 35 | 765 / 64 |
| 1 KiB | 88 / 0 | 231 / 1 | 233 / 1 | 270 / 1 | 363 / 1 | 2566 / 2480 | 21 / 145 | 134 / 102 | 150 / 102 | 150 / 102 | 294 / 102 | 1372 / 40 | 913 / 58 |
| 4 KiB | 246 / 0 | 252 / 4 | 382 / 24 | 458 / 24 | 551 / 24 | 2584 / 2480 | 21 / 145 | 182 / 102 | 198 / 102 | 214 / 102 | 374 / 102 | 1439 / 44 | 1255 / 82 |
| 16 KiB | 402 / 0 | 402 / 16 | 1152 / 49 | 2150 / 49 | 2150 / 49 | 2656 / 2480 | 21 / 145 | 310 / 102 | 374 / 102 | 374 / 102 | 678 / 102 | 1669 / 63 | 1813 / 100 |
| 64 KiB | 688 / 0 | 688 / 65 | 2437 / 869 | 26589 / 869 | 26682 / 869 | 26336 / 2480 | 21 / 145 | 406 / 102 | 758 / 102 | 1014 / 102 | 1862 / 102 | 10682 / 137 | 5521 / 196 |

#### Container share of Kolmo's output (PR, level 3, one thread)

frame_bytes / out_bytes; a one-block compact frame (docs/proposals/small-inputs.md) would replace 52 bytes per item by about 13.

| kind | 64 B | 256 B | 1 KiB | 4 KiB | 16 KiB | 64 KiB |
|---|---|---|---|---|---|---|
| json | 44.8% | 18.2% | 8.8% | 3.8% | 1.5% | 0.5% |
| log | 44.8% | 21.1% | 11.0% | 5.1% | 2.0% | 0.6% |
| csv | 44.8% | 24.8% | 18.7% | 11.3% | 5.1% | 2.3% |
| kv | 44.8% | 16.9% | 5.1% | 1.6% | 0.5% | 0.2% |
| code | 45.5% | 20.3% | 8.8% | 3.2% | 1.0% | 0.3% |
| binary | 45.2% | 18.0% | 6.0% | 2.1% | 0.6% | 0.2% |


### Caveats

- **Heap at 64 KiB, levels 4-9:** the largest per-call heap is JSON's, 26-35 MiB, from the planner's JSON token trial
  (`log_encode_m`). It varies between runs of the same code (26.5 and 34.7 MiB at level 5), so the main -> PR
  figures at 64 KiB are not a change made here; the bytes there are identical.
- Decoder heap figures of 0 are stored or KLZ blocks decoded straight into the caller's buffer.
- Level 9's 2,480 KiB decoder heap at 256 B and up is the KLZMA decoder's tables. Main writes KLZMA at those sizes
  too.

### Findings for later work

- CSV at 16 KiB: level 9 is 1.24x zstd -19, and level 3 is 1.2-1.7x zstd -3 at 256 B-16 KiB (the table-transform
  route on short inputs).
- Level 9 at 64 B-1 KiB already uses KLZMA (main): it is the best Kolmo level for small items, and with a compact
  frame it would be at parity with zstd -19 (proposal, section 2).

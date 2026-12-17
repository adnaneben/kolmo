# phase4j CHANGES, lane H (2026-12-17/18): the suffix sort, cheaper in cycles, same output

Branch `claude/p4j-h`, on top of `claude/p4j-f` 64a28fa7. Files changed: `sort.c` only (plus the new
`sort_probe.h` and `probes-h/`). `transform.h`, `inverse.c`, `frame.c` and the frame format are unchanged.
Every frame is byte-identical to p4j-f (proof below). Full report: `native-perf-20261217/lanes/H.md`.

## What changed in sort.c (each change is marked H1-H6 in the file, with a CLAUDE 2026-12-17 (lane H) comment)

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

## Numbers (development hints on a loaded M5, not timing)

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

## Tried and dropped (all measured; details in lanes/H.md and the H7 list in sort.c)

Branch-free insertion; the bucket-region type test (first version of H2) and the same at the integer levels;
two-stage prefetch at the integer levels; type in the sign bit of the names; batching reads of 64 slots per
bucket region; prefetching the boundary bitmap in naming; look-ahead 16/24 (slower) and 96/128 (no better);
writing column bytes early into the slots (H1b: faster on webster only); in `inverse.c`, walking 32/64 chains in
lockstep with 32-128 sampled rows per block: 5-10%, within the noise, so `inverse.c` is unchanged.

## Verification

- `panel_cmp.sh` p4j-f vs p4j-h, all 30 panel files, policies 0 1 4 6 7 8 9 10 11 12, threads 1 and 4: ALL SAME,
  600 cases (frames identical, both decoders exact).
- `build.sh equiv`: native, scalar, ASan+UBSan, ASan+UBSan scalar, x86-64 SSE2 and x86-64 scalar (Rosetta), each
  with its test-scale twin: all pass (6600 cases each; parts 4, 5, 6).
- `build.sh ttest` (Codex's exhaustive binary strings 0-15): pass. `build.sh suite` (native and scalar): frame rows
  identical to phase4b/evidence. `build.sh heap`: every frame within its bound.
- `probes-h/sa_cmp`: suffix array, column and rows equal to the p4j-f sorter: SA_CMP PASS, 326,503 checks (exhaustive small and generated inputs, slices of the four files).

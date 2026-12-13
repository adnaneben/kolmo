# Levels 8-9: guarded segment merge (review 40, top-10 item 5), an Ultra+ ingredient, off by default

**Placement (owner, 2026-12-05):** the merge does not ship at -8 or -9. At -9 it fails the high tier at `-T 10`
(encode +149%, decode +344% on mozilla), and at -8 its gain (mozilla -0.40%) is under the 0.5% minimum. It stays in
`src/core/compress.c` behind the shared rebuild / Ultra+ bit `KOLMO_T_REBUILD` (512 in `kolmo_params.transforms`,
`kolmo.h`). No level sets it; the CLI sets it when `KOLMO_REBUILD=1` is in the environment, until the owner places
Ultra+.

- **Bit off (the default, `KOLMO_REBUILD` unset):** levels 1-9 and ultra write main's exact bytes. See *Effect map*.
- **Bit on:** the rule below runs at mode max (levels 8 and 9) and nowhere else. `xseg_merge.c` sets the bit on top of
  `kolmo_params_for_level` (`build/xseg-merge LEVEL THREADS on|off IN OUT`; `off` writes the same frame as
  `kolmo -LEVEL`); the CLI sets it with `KOLMO_REBUILD=1`.

## The `e` tier rules (docs/ACCEPTANCE.md 3c, on #138's switch)

The merge now runs with `-8e` / `-9e` (`KOLMO_T_REBUILD`, from #138). `compress_impl` reads the bit before
`compress_core` clears it.

| rule | status |
|---|---|
| off: byte-identical | met: 1,400 of 1,400 frames (below); `tests/test_rebuild_switch.py`: 250 `-Ne`/`-N` pairs identical (the route takes none of its inputs) |
| on, file not taken: same bytes, same speed | same bytes (one pass; the frame is the plain level's). Speed: the repeat probe runs where neighbours have equal plans (silesia.tar: within noise in the earlier run); queued as `item5e-nobit` / `item5e-biton` |
| on: never larger | met by construction: when the merge changed the layout, the plain layout is sized with a count-only pass (KOLMO_FD_COUNT) and coded again in place if smaller (checked by forcing that branch: `-9e` = `-9` byte for byte, file and stdout) |
| on: memory within the level's cap and `-M` | **improved, not at target; owner question.** The stacked passes came from macOS malloc's large-allocation cache: pass 1's freed buffers (KLZMA's match-finder tree, 8 bytes per input byte; the scratch buffers) stayed resident ("Malloc Large (empty)" 511 MiB after pass 1 in `vmmap`), and the sizing pass, asking for other sizes, allocated anew. Those buffers are now mapped (`src/algo/bigmem.h`, as on Linux already), so they leave memory when freed. Peak RSS, `-9` / `-9e` (MiB): mozilla 285 / 583 (T1), 513 / 625 (T4), 659 / 678 (T10, 1.03x); samba 158 / 223, 314 / 336 (1.07x), 322 / 366. What remains is mostly the merged block itself: plain `-9` coding mozilla's bytes as one 51 MB block peaks at 536 / 553 MiB (T1 / T10). Plain `-9` also drops (mozilla T1 519 → 285 MiB) with identical frames. |
| on: no thread-dependent bytes | met: every choice depends on the input bytes alone (T1/T10 frames identical in every pair compared) |
| on: decode may be slower | yes, on merged files (mozilla `-T 10` +344%) |

## Effect map (bit off and bit on)

**Bit off: identical to main by SHA-256.** `identity.py` hashed every frame of main f58d3b69 (`src/` unchanged up
to f3e3000b) and of this branch: 70 inputs (every file of `corpus/`, `corpus-holdout/`, `corpus-domain/` and
`mkt/data/`, plus paxpipe.tar, big.tar, bigmember.tar and mix2g.tar), levels 1-9 and `-U`, `-T 1` and `-T 10`.
**1,400 of 1,400 frames are identical** (`identity.tsv`).

**Bit on** (sizes in bytes; every frame decoded by the 0.0.2 binary and checked by SHA-256):

| input | -8 off | -8 on | -9 off | -9 on |
|---|---:|---:|---:|---:|
| mozilla | 14,447,505 | 14,390,162 (-0.40%) | 13,915,668 | 13,380,195 (-3.85%) |
| samba | 3,986,902 | = | 3,945,893 | 3,887,666 (-1.48%) |
| silesia.tar | 42,006,681 | 42,006,588 (-93 B) | 40,507,982 | 40,507,907 (-75 B) |
| mix2g.tar | 656,021,582 | 655,304,799 (-0.11%) | 645,750,443 | 634,674,010 (-1.71%) |

| level | bit off | bit on |
|---|---|---|
| 1-7 | = main (1,400 hashes above) | = bit off: the merge reads the bit only at mode max (checked through the CLI with `KOLMO_REBUILD=1` on mozilla and samba at -1, -3, -7) |
| 8 | = main | merges up to 2 MiB: mozilla -0.40%, mix2g.tar -0.11%, silesia.tar -93 B, samba = |
| 9 | = main | merges guarded, uncapped: mozilla -3.85%, samba -1.48%, mix2g.tar -1.71%, silesia.tar -75 B |
| ultra (-U) | = main | = bit off (checked on mozilla and samba) |

Across all corpus files the bit changes only multi-segment binary tars and archives (the per-kind tables below, taken
on a1d39559 when the merge was on by default): every other file is identical at -8 and -9, and no file grows. The
cost where it merges is under *Encode time and memory* and *Mitigating the encode-time cost*: mozilla -9 encodes
+31% slower at `-T 1` and +149% at `-T 10`, and decodes +344% at `-T 10`. That is why the bit is off by default.

The rule with the bit on. The equal-plan merge pass that levels 3-7 already run (neighbouring tar members and content
runs with the same plain or word plan are coded as one unit) also runs at levels 8 and 9, with a guard:

- two neighbours merge when both are at most 8 MiB (R03's interim rule), or when a repeat probe finds at least 0.4%
  of the later segment's content-defined 32-byte anchors in the last 16 MiB of the earlier one (`seg_repeat_permille`;
  periodic anchors such as zero fill are ignored);
- at level 8 a merged unit stays at most 2 MiB: level 8 chooses block sorting or KLZMA for a larger block from a
  512 KiB slice of its middle, and that slice misjudged samba's two merged runs (KLZMA 2,719,103 B against
  2,537,128 B for the runs apart with block sorting, -8 +4.56% before the limit).

No format change: every frame is container version 12. The measurements below this section were taken on base
a1d39559 with the merge on by default (before the bit existed), so "new" there means "bit on". Every such output was
decoded by the 0.0.2 binary and checked by SHA-256 against its input.

## Choosing the guard (-9, `-T 10`, sizes in bytes)

| rule | samba | mozilla | silesia.tar |
|---|---:|---:|---:|
| main (no merge at 8-9) | 3,945,893 | 13,915,668 | 40,507,982 |
| every equal plan merges (as at 3-7) | 3,887,666 (-1.48%) | 13,380,195 (-3.85%) | 41,014,330 (**+1.25%**) |
| both neighbours <= 8 MiB | 3,887,666 | 13,517,715 (-2.86%) | 40,507,907 |
| probe >= 0.4% | 3,887,666 | 13,609,618 (-2.20%) | 40,507,982 |
| probe >= 0.4%, or either neighbour <= 1 MiB | 3,887,666 | 13,392,722 (-3.76%) | 40,651,523 (**+0.35%**) |
| **probe >= 0.4%, or both <= 8 MiB (chosen)** | **3,887,666 (-1.48%)** | **13,380,195 (-3.85%)** | **40,507,907 (-75 B)** |

Probe values: every Silesia member pair 0 per mille, mozilla's large members 5-20, samba's two runs 23.
canterbury.tar, ooffice, osdb, xml and magika.onnx were identical under every rule.

## Coverage

- Corpus files: every file of `corpus/`, `corpus-holdout/`, `corpus-domain/` and `mkt/data/` (59 files, 1.1 GB).
  Levels 8-9: main and this branch at `-T 1`, this branch also at `-T 10`. Levels 1-7 cannot change (the merge
  only differs at mode max); they were checked frame for frame at `-T 10`.
- Real tars, one-shot: silesia.tar and canterbury.tar (above), big.tar (two Silesia copies, 424 MB), paxpipe.tar
  (bsdtar pax format, 364 MB), bigmember.tar (1.16 GB with a 988 MB member) and mix2g.tar (2.25 GB, 27,794 members:
  corpora, source trees and build output). All levels at `-T 10`, main and this branch; level 3 and level 9 also at
  `-T 1` for mix2g.tar.
- `-T 1` and `-T 10` frames of this branch were identical in every pair compared (137 of 137).
- `run.py` (the harness, phase `files`, plus `oneshot` of the tars phase) and `summarize.py` wrote these tables;
  `results.tsv` holds the one-shot rows. The harness's stream and archive phases measured work that moved to
  `claude/stream-tar-cuts-handoff` (issue #57) and are not part of this change.

## Results

rows: 1402; new outputs decoded by 0.0.2: 767; failures: 0
new -T 1 vs -T 10 frames compared: 137, different: 0

### Corpus files by kind, one-shot (levels 8-9 `-T 1`, levels 1-7 `-T 10`; sum of sizes, change, files changed / files)

| kind | -1 | -2 | -3 | -4 | -5 | -6 | -7 | -8 | -9 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| audio | = (16) | = (16) | = (16) | = (16) | = (16) | = (16) | = (16) | = (16) | = (16) |
| binary/archive | = (3) | = (3) | = (3) | = (3) | = (3) | = (3) | = (3) | -0.28% (1/3) | -2.97% (2/3) |
| fastq | = (4) | = (4) | = (4) | = (4) | = (4) | = (4) | = (4) | = (4) | = (4) |
| image | = (14) | = (14) | = (14) | = (14) | = (14) | = (14) | = (14) | = (14) | = (14) |
| log | = (1) | = (1) | = (1) | = (1) | = (1) | = (1) | = (1) | = (1) | = (1) |
| markup | = (2) | = (2) | = (2) | = (2) | = (2) | = (2) | = (2) | = (2) | = (2) |
| numeric/weights | = (7) | = (7) | = (7) | = (7) | = (7) | = (7) | = (7) | = (7) | = (7) |
| table/db | = (6) | = (6) | = (6) | = (6) | = (6) | = (6) | = (6) | = (6) | = (6) |
| tar | = (2) | = (2) | = (2) | = (2) | = (2) | = (2) | = (2) | -0.00% (1/2) | -0.00% (1/2) |
| text | = (5) | = (5) | = (5) | = (5) | = (5) | = (5) | = (5) | = (5) | = (5) |
| video | = (6) | = (6) | = (6) | = (6) | = (6) | = (6) | = (6) | = (6) | = (6) |

### Corpus files, one-shot: per file (only files where some level changed)

-T 1 (change of new against base; `=` identical frame):

| input | mode | -1 | -2 | -3 | -4 | -5 | -6 | -7 | -8 | -9 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| mozilla | oneshot |  |  |  |  |  |  |  | -0.40% | -3.85% |
| samba | oneshot |  |  |  |  |  |  |  | = | -1.48% |
| silesia.tar | oneshot |  |  |  |  |  |  |  | -0.00% | -0.00% |

-T 10 (change of new against base; `=` identical frame):

| input | mode | -1 | -2 | -3 | -4 | -5 | -6 | -7 | -8 | -9 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| mozilla | oneshot | = | = | = | = | = | = | = | -0.40% | -3.85% |
| samba | oneshot | = | = | = | = | = | = | = | = | -1.48% |
| silesia.tar | oneshot | = | = | = | = | = | = | = | -0.00% | -0.00% |


### Real tars, one-shot (sizes change only at levels 8-9)

-T 1 (change of new against base; `=` identical frame):

| input | mode | -1 | -2 | -3 | -4 | -5 | -6 | -7 | -8 | -9 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| mix2g.tar | oneshot |  |  | = |  |  |  |  |  | -1.71% |

-T 10 (change of new against base; `=` identical frame):

| input | mode | -1 | -2 | -3 | -4 | -5 | -6 | -7 | -8 | -9 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| big.tar | oneshot | = | = | = | = | = | = | = | -0.00% | -0.00% |
| mix2g.tar | oneshot | = | = | = | = | = | = | = | -0.11% | -1.71% |
| paxpipe.tar | oneshot | = | = | = | = | = | = | = | = | -0.00% |


### Absolute sizes (bytes, -T 1 unless noted)

| input | mode | level | base | new | change |
|---|---|---:|---:|---:|---:|
| mozilla | oneshot | -8 | 14,447,505 | 14,390,162 | -0.40% |
| mozilla | oneshot | -9 | 13,915,668 | 13,380,195 | -3.85% |
| samba | oneshot | -9 | 3,945,893 | 3,887,666 | -1.48% |
| silesia.tar | oneshot | -8 | 42,006,681 | 42,006,588 | -0.00% |
| silesia.tar | oneshot | -9 | 40,507,982 | 40,507,907 | -0.00% |
| big.tar | oneshot T10 | -8 | 84,013,558 | 84,013,439 | -0.00% |
| big.tar | oneshot T10 | -9 | 81,016,793 | 81,016,613 | -0.00% |
| mix2g.tar | oneshot T10 | -8 | 656,745,621 | 656,028,838 | -0.11% |
| mix2g.tar | oneshot | -9 | 646,767,942 | 635,691,509 | -1.71% |
| mix2g.tar | oneshot T10 | -9 | 646,767,942 | 635,691,509 | -1.71% |
| paxpipe.tar | oneshot T10 | -9 | 117,740,108 | 117,740,037 | -0.00% |

## Encode time and memory

`timing.sh` through `tools/timed.sh` in the quiet window (`evidence/QUIET_WINDOW.md`). Compression only, two runs per cell
(the faster wall time and the larger peak RSS are shown), 1-minute load 3.64-9.01 for every row (the limit is 12).
main is a1d39559 (`kolmo-base`); #117 is this branch's merge alone (`kolmo-merge`). Raw rows: `timing.tsv`.

| input | threads | main wall s | #117 wall s | change | main peak RSS MiB | #117 peak RSS MiB |
|---|---:|---:|---:|---:|---:|---:|
| mozilla -9 | 1 | 10.86 | 12.89 | +19% | 517 | 591 |
| mozilla -9 | 10 | 2.05 | 5.10 | +149% | 898 | 663 |
| samba -9 | 1 | 3.43 | 4.22 | +23% | 207 | 331 |
| samba -9 | 10 | 0.84 | 1.47 | +75% | 381 | 483 |
| silesia.tar -9 | 1 | 25.78 | 24.10 | -7% | 1,472 | 1,471 |
| silesia.tar -9 | 10 | 6.58 | 6.78 | +3% | 2,217 | 2,225 |
| mozilla -8 | 1 | 4.82 | 4.68 | -3% | 354 | 345 |
| mozilla -8 | 10 | 1.17 | 1.23 | +5% | 695 | 717 |

- **Where nothing merges, nothing changes.** silesia.tar -9 runs the probe on every equal-plan pair and merges nothing.
  Its times are within run-to-run noise (-7% at `-T 1`, +3% at `-T 10`), so the probe itself is cheap. mozilla -8
  merges only up to 2 MiB and is within noise too.
- **Where the merge fires, encoding is slower, most of all with many threads.** mozilla -9 goes from 33 blocks to one
  51 MB block. That block is coded by one thread, so `-T 10` loses its parallelism: 2.05 to 5.10 s (+149%), and
  +19% at `-T 1`. samba -9 goes from two runs to one block: +23% at `-T 1`, +75% at `-T 10`, and peak RSS +124 MiB
  at `-T 1`.
- Decode time was not measured. Fewer, larger blocks also decode with less parallelism, so expect a similar
  direction on the merged files.
- This is the trade for -3.85% (mozilla) and -1.48% (samba) at level 9. Whether `-T 10` encode time on such files
  matters more than the ratio is the owner's call.

## Mitigating the encode-time cost (sizes now; timing queued)

Variants of the level 9 rule, all thread-independent: a merge is joined only while the merged unit stays within a
cap. The research build (`variants.patch`: `XCAP=<MiB>`, `XCAPMAX=<MiB>`) wrote these frames at `-T 2`; they do not
depend on `-T`. Gain = bytes saved against main at -9.

| rule | mozilla | samba | mix2g.tar | mozilla + samba kept | largest block mozilla / samba |
|---|---:|---:|---:|---:|---:|
| main | 13,915,668 | 3,945,893 | 646,767,942 | 0% | 10.3 / 5.4 MB |
| no cap (#117 as measured above) | 13,380,195 (-3.85%) | 3,887,666 (-1.48%) | 635,691,509 (-1.71%) | 100% | 51.2 / 10.1 MB |
| cap 32 MiB | 13,511,651 (-2.90%) | 3,887,666 | 635,746,644 (-1.71%) | 78% | 29.3 / 10.1 MB |
| cap 16 MiB | 13,629,452 (-2.06%) | 3,887,666 | 639,305,505 (-1.15%) | 58% | 15.1 / 10.1 MB |
| cap 12 MiB | 13,690,333 (-1.62%) | 3,887,666 | 638,107,686 (-1.34%) | 48% | 11.9 / 10.1 MB |
| cap = largest unmerged segment of the input | 13,763,100 (-1.10%) | 3,945,893 (0) | 635,691,509 (-1.71%) | 26% | 10.3 / 5.4 MB |
| repeat share >= 1.0% or 1.5% instead of 0.4% | = no cap | = no cap | | 100% | 51.2 / 10.1 MB |

- A higher probe threshold changes nothing: mozilla's large members join through both rules, and the chain still
  ends in one block.
- `-T 10` time follows the largest block, because one block is coded by one thread. Only "cap = largest unmerged
  segment" keeps that block unchanged. It keeps all of mix2g's gain but 26% of mozilla's and none of samba's.
  samba's gain needs its two runs in one 10.1 MB block (main's largest is 5.4 MB), so every cap that keeps it pays
  for that block at `-T 10` (+75% measured).
- `timing2.sh` measures encode and decode at `-T 1` and `-T 10` for main and every variant (below).

### Variant timing (quiet window, `timing2.tsv`)

The run of 06:01-06:05 UTC wrote all 96 planned rows, but the load passed 12 for 57 of them (2.61-20.82); those are
ignored. Valid cells are below (best of the valid repeats); `pending` cells are queued again, and the script now waits
for the load and retries. "Gain kept" is the share of that file's own -9 gain.

| file | variant | gain kept | encode -T 1 | encode -T 10 | decode -T 1 | decode -T 10 |
|---|---|---:|---:|---:|---:|---:|
| mozilla | main | - | 9.43 s | 1.95 s | 0.42 s | 0.09 s |
| mozilla | full | 100% | 12.39 s (+31%) | 4.86 s (+149%) | 0.40 s (-5%) | 0.40 s (+344%) |
| mozilla | cap32 | 75% | 10.76 s (+14%) | 3.08 s (+58%) | 0.41 s (-2%) | 0.28 s (+211%) |
| mozilla | cap16 | 53% | 11.26 s (+19%) | 2.99 s (+53%) | 0.45 s (+7%) | 0.19 s (+111%) |
| mozilla | cap12 | 42% | pending | pending | pending | pending |
| mozilla | capmax | 29% | pending | pending | pending | pending |
| samba | main | - | pending | pending | pending | pending |
| samba | full | 100% | pending | pending | pending | pending |
| samba | cap32 | 100% | pending | pending | pending | pending |
| samba | cap16 | 100% | pending | pending | pending | pending |
| samba | cap12 | 100% | pending | pending | pending | pending |
| samba | capmax | 0% | 2.86 s | 0.84 s | 0.27 s | 0.10 s |

**Verdict: no variant keeps more than about half the gain at under +15% time.** The only rules that keep more than
half of the mozilla + samba gain are no cap (100%), 32 MiB (78%) and 16 MiB (58%). All three have valid mozilla
timings, and all cost at least +53% encode time at `-T 10` and +111% decode time at `-T 10` (decode is 0.09 s on
main). The 12 MiB cap (48%) and the "largest unmerged segment" cap (26%) keep less than half, whatever their pending
timings show. The trade is therefore the owner's decision:
- keep the full gain (mozilla -3.85%, samba -1.48%, mix2g.tar -1.71% at -9) with its encode cost on the files that
  merge (+31% at `-T 1`, +149% at `-T 10` on mozilla);
- or take "cap = largest unmerged segment": mix2g.tar keeps all of its gain, mozilla keeps 29%, samba none, and the
  largest block stays main's;
- or drop the merge at level 9.


# Font route (R19, codec 54): sizes

The sizes were measured on macOS arm64 with one thread per tool, using `run.sh`, `rerun_u.sh`, `misfire.sh` and
`summarize.py`. Kolmo main is 44164f46. Every -U output of this build was decoded and compared with its input. At -3,
-5 and -9 the build's frame was checked to be byte for byte main's frame.

**Corpus** (`make_corpus.py`): the system fonts of /System/Library/Fonts and /Library/Fonts (16 MiB or less), plus the
FlateDecode font programs of the PDF dev corpus. The split is fixed: a file goes to holdout when sha256[0] < 0x33.
WOFF2 (`woff2_compress`) is not installed, so it was not run.

## Placement: the `e` switch (KOLMO_T_REBUILD, bit 512; owner, 2026-12-10)

The route codes a font twice and keeps the smaller, which ACCEPTANCE 3b/3c leave to the `e` tier. No cheap probe can
replace the normal coding (see R19c below). So the route runs only at ultra with KOLMO_T_REBUILD: `-Ue`, `-U --rebuild`
or KOLMO_REBUILD=1, which the scripts here export. Without the bit every level, -U included, writes main's frames;
-9e and below write the plain level's frames on fonts too. With it, the -U frames are the R19c frames below.

## R19e (2026-12-10): behind the e switch, on main d9d9ebc3

One thread per tool for sizes; every frame compared byte for byte.

- **Bit off is main.** Main 1efd7097 against this branch at levels 1-9 and U (T4), on the 517 dev and holdout fonts and
  the 59 tests/v12 inputs: 5,760 cells, all identical. `-Ne` gives `-N`'s bytes at levels 1-9 everywhere. Again
  against main d9d9ebc3 (#139) on the test set and the 14 timing fonts: 730 cells, identical.
- **Bit on, files the route does not take:** `-Ue` gives `-U`'s bytes on the 59 test inputs and on every OpenType/CFF
  font. Instructions retired at -U -T1 over the 59 inputs (3.63e11): head -U / main 1.0003, head -Ue / head -U 1.0002
  (per file -1.0e8 to +9.5e4 instructions; the sniff reads one header).
- **Bit on, fonts** (-Ue against -U; never larger; every frame round-trips, T1 = T4):

| corpus | kind | files | routed | -U | -Ue | |
|---|---|---:|---:|---:|---:|---:|
| dev | system TTF | 156 | 156 | 18,355,343 | 16,857,857 | -8.16% |
| dev | system TTC | 106 | 87 | 55,278,894 | 52,772,358 | -4.53% |
| dev | PDF TrueType | 111 | 92 | 3,509,641 | 3,056,474 | -12.91% |
| dev | OTF and PDF CFF | 46 | 0 | 1,236,441 | 1,236,441 | 0 |
| dev | all | 419 | 335 | 78,380,319 | 73,923,130 | -5.69% |
| holdout | system TTF | 45 | 44 | 3,858,518 | 3,610,665 | -6.42% |
| holdout | system TTC | 13 | 12 | 2,943,433 | 2,545,732 | -13.51% |
| holdout | PDF TrueType | 34 | 28 | 813,427 | 714,886 | -12.11% |
| holdout | OTF and PDF CFF | 6 | 0 | 108,053 | 108,053 | 0 |
| holdout | all | 98 | 84 | 7,723,431 | 6,979,336 | -9.63% |

- **-M.** The route runs only when the limit holds one context-mixing coding of the layout bound plus its buffers, and
  its parts are sized so the frame declares at most the cap (#139). At ultra's floor (256 MiB) a font takes the plain
  path; at 300 MiB, 1 GiB and 1100 MiB the frames decode under the same limit (test_font, test_rebuild_switch).
- **Timing** of bit off against main (A/A) and bit on against bit off: queue line `fonts-e`.

## R19c (2026-12-06): memory after the fonts-r19b verdict

The route is the same as in R19b (ultra, TrueType only). Two things changed, both for memory:

- **Order of the two codings, set by size.** Under 512 KiB the layout parts are coded first, with their
  context-mixing tables mapped, and the file is then coded the normal way. From 512 KiB the normal coding runs first,
  with its tables mapped, as in R19b.
- **The parts' trials.** The parts no longer run the block-sorting trial or the parallel trials beside context mixing.
  LZMA2 runs only on parts that context mixing leaves above 30% of their size, the only parts where a trial won.

The cause, on macOS: memory a coding frees stays resident and adds to the next coding's peak. Malloc pressure relief
did not lower resident memory at all. Coding the normal path first left its trial buffers (qlfc 2.5 MB, lzp, KLZMA,
about 4.3 MB) under the parts' tables.

**Sizes, -U** (rerun_u.sh; -3/-5/-9 byte-identical to main, every -U output decoded and compared):

| | main | R19b | R19c |
|---|---:|---:|---:|
| dev (419) | 78,380,005 | 73,915,976 (-5.70%) | 73,920,640 (-5.69%) |
| holdout (98) | 7,707,325 | 6,977,973 (-9.46%) | 6,979,336 (-9.45%) |

PDF TrueType and the paq8px subsets are unchanged. No file is larger than main.

**Encode RSS against main** (-U, median of 3, interleaved; main's own figure moves by up to 20%):

| | T1 | T4 | T10 |
|---|---:|---:|---:|
| the fonts-r19b fails: reigate_english, forward_reverse, algorithmic_patterns.12/.14, exemplar.22 | 0.98-1.04 | 1.00-1.04 | 1.00-1.04 |
| the other 9 timing fonts | 0.97-1.05 | 0.99-1.04 | 0.99-1.05 |

At T1, reigate_english was 1.125 (+4.5 MiB) in the verdict and is now 1.04 (+1.6 MiB). The largest increase measured
is +4.3 MiB on Iowan at T4, which is 1.02x.

**Encode time** is still about 0.5-0.6 of main's on fonts of 80 KB and more. The cause is structural: the font is
coded twice, by context mixing both times. Fewer trials gain 0.01-0.07.

A probe like the sqlite lane's (route only, without the normal coding) does not work here. Main's -U is 0.35-0.80 of
its -3 on these fonts. A probe threshold that keeps every file no larger than main would skip the normal coding for
only 6 of the 335 routed dev files.

## R19b (2026-12-05): ultra only, TrueType only

The route changed after the fonts-r19 verdict (formats/verdicts, section 7):

- It runs at -U only.
- It runs only for TrueType files: TTF, TTC whose first font is TrueType, and TrueType programs taken from PDFs.
- OpenType/CFF and bare CFF take the normal path, as does every level below -U.

### Dev (419 files, 231,901,179 B)

| | bytes |
|---|---:|
| brotli -q 11 | 90,247,381 |
| xz -9e | 88,294,348 |
| Kolmo main -9 / -U | 88,291,018 / 78,380,005 |
| this build -3 / -5 / -9 | identical to main |
| this build -U | 73,915,976 (-5.7%) |

-U by kind:

| kind | main | this build | change |
|---|---:|---:|---:|
| PDF TrueType | 3,509,641 | 3,056,474 | -12.9% |
| system TTF | 18,355,029 | 16,857,792 | -8.2% |
| TTC | 55,278,894 | 52,765,269 | -4.5% |
| OTF and CFF | | | unchanged |

paq8px -8 subset (60 files, 9,102,709 B): paq8px 2,416,446; build -U 2,765,949; main -U 3,129,725.

### Holdout (98 files, 33,398,241 B)

| | bytes |
|---|---:|
| brotli -q 11 | 8,653,004 |
| xz -9e | 8,439,704 |
| Kolmo main -9 / -U | 8,464,402 / 7,707,325 |
| this build -3 / -5 / -9 | identical to main |
| this build -U | 6,977,973 (-9.5%) |

paq8px -8 subset (15 files, 1,947,086 B): paq8px 653,627; build -U 732,748; main -U 779,195.

At -U no file is larger than on main. These files keep main's frame at -U:

- dev: 84 of 419, of which 46 are OTF/CFF;
- holdout: 14 of 98.

They are the OTF/CFF files, plus TrueType files where the font frame was not smaller (mostly small PDF subsets).

### Planner misfire (draft PR #126)

On the 123 dev font programs extracted from PDFs, main's analysis planner misfires at -U. The layout parts are coded
without it.

| -U | bytes |
|---|---:|
| main | 3,532,417 |
| main with --analysis none | 3,221,065 |
| this build | 3,079,250 |

### Memory

The route codes a font twice, once the normal way and once as layout parts, and keeps the smaller result.

- **Peak memory.** The normal coding runs first. For inputs under 32 KiB, or of 512 KiB and more, its context-mixing
  tables are mapped pages, which go back to the system when they are freed. Without this, freed tables stayed resident
  beside the parts' tables: Iowan used 1.38x main's encode peak and LucidaGrande 1.45x.
- **Measurements** (44 fonts: the 14 timing cells plus a 30-file dev sample; median of 3 runs at -U, one thread,
  against main). Main's own encode RSS moves by up to 20% between runs: it has two modes.
  - Encode, fonts of 512 KiB or more: 0.90-1.05.
  - Encode, fonts of 32-512 KiB: 1.01-1.04, except reigate_english (411 KB) at 1.12 and PTMono at 1.10.
  - Encode, fonts under 32 KiB: 1.08-1.11, about +2.2 MB over main's 25 MB. Before R19b this was +5 MB.
  - Decode: 0.52-1.00. The nested frames' models are also mapped pages.
- **Unrouted files.** Files the route does not take (OTF/CFF, every level below -U) are not read, mapped or
  allocated by the route. Their RSS matches main's: reigate_english at -3 is 8.5 MB in both, STIX OTF at -U 24.6 MB
  in both.

## R19 (first version, superseded)

The route ran at levels 2-9 and at ultra, and also for OTF/CFF.

| | dev | holdout |
|---|---:|---:|
| -3 | 101,380,525 | 9,580,026 |
| -5 | 93,915,341 | 9,083,775 |
| -9 | 81,646,037 | 7,760,739 |
| -U | 73,671,259 | 6,972,913 |

The timing verdict (fonts-r19) failed every tier below ultra on encode time and RSS.

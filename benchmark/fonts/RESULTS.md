# Font route (R19, codec 54): sizes

The sizes were measured on macOS arm64 with one thread per tool, using `run.sh`, `rerun_u.sh`, `misfire.sh` and
`summarize.py`. Kolmo main is 44164f46. Every -U output of this build was decoded and compared with its input. At -3,
-5 and -9 the build's frame was checked to be byte for byte main's frame.

**Corpus** (`make_corpus.py`): the system fonts of /System/Library/Fonts and /Library/Fonts (16 MiB or less), plus the
FlateDecode font programs of the PDF dev corpus. The split is fixed: a file goes to holdout when sha256[0] < 0x33.
WOFF2 (`woff2_compress`) is not installed, so it was not run.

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

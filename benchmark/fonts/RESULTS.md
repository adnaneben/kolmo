# Font route (R19, codec 54): sizes

Measured 2026-12-05 on macOS arm64, one thread per tool (`run.sh`, `misfire.sh`, `summarize.py`). Kolmo main is
44164f46, and this build is the branch claude/font-transform at 43724b91. Every output of this build was decoded and
compared with its input. Corpus (`make_corpus.py`): the system fonts of /System/Library/Fonts and /Library/Fonts
(16 MiB or less), plus the FlateDecode font programs of the PDF dev corpus. The split is fixed: holdout when
sha256[0] < 0x33. WOFF2 (`woff2_compress`) is not installed, so it was not run.

## Dev (419 files, 231,901,179 B)

| | bytes |
|---|---:|
| brotli -q 11 | 90,247,381 |
| xz -9e | 88,294,348 |
| Kolmo main -3 / -5 / -9 / -U | 111,295,005 / 101,116,922 / 88,291,018 / 78,380,005 |
| this build -3 / -5 / -9 / -U | 101,380,525 / 93,915,341 / 81,646,037 / 73,671,259 |
| change | -8.9% / -7.1% / -7.5% / -6.0% |

paq8px -8 subset (60 files, 9,102,709 B): paq8px 2,416,446; build -U 2,765,056; main -U 3,129,725; xz 3,367,296.

## Holdout (98 files, 33,398,241 B)

| | bytes |
|---|---:|
| brotli -q 11 | 8,653,004 |
| xz -9e | 8,439,704 |
| Kolmo main -3 / -5 / -9 / -U | 10,643,577 / 9,789,010 / 8,464,402 / 7,707,325 |
| this build -3 / -5 / -9 / -U | 9,580,026 / 9,083,775 / 7,760,739 / 6,972,913 |
| change | -10.0% / -7.2% / -8.3% / -9.5% |

paq8px -8 subset (15 files, 1,947,086 B): paq8px 653,627; build -U 731,881; main -U 779,195.

Per kind (dev, -U): PDF TrueType -12.9%, PDF CFF -1.4%, system OTF -5.2%, TTC -4.9%, system TTF -8.2%.

No file is larger than on main at any level. These files keep the normal frame, because the font frame was not
smaller: dev 48/51/37/38 and holdout 11/17/10/9 at -3/-5/-9/-U. They are mostly small PDF subsets and a few
CFF-only OTFs.

## Planner misfire (draft PR #126)

On the 123 dev font programs extracted from PDFs, main's analysis planner misfires at -U on concatenated fonts. The
font route codes its layout parts without the planner at max and ultra.

| | -9 | -U |
|---|---:|---:|
| main | 3,704,099 | 3,532,417 |
| main --analysis none | 3,701,527 | 3,221,065 |
| this build | 3,577,160 | 3,078,928 |

Worst case: reigate_english.2.ttf at -U is 180,269 on main, 114,460 with analysis none and 109,740 on this build.

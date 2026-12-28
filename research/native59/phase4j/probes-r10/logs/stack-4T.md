Sessions: 2 (4T, pw_r10.py, median of 5 walls per file; sums over 30 files; mean of the sessions).
LC and LS changed no codec file: LC alone = the base; SC+LC = SC alone (p4j-sc, text identical to p4j-r10).

| preset | arm | enc s (per session) | dec s (per session) | enc vs base (per session) | dec vs base (per session) | out bytes | max RSS enc / dec MiB |
|---|---|---|---|---|---|---:|---|
| fast | base p4j-r9 | 4.285 (4.29 / 4.28) | 3.650 (3.65 / 3.65) | +0.00% (+0.00% / +0.00%) | +0.00% (+0.00% / +0.00%) | 76,579,400 | 230.53 / 165.36 |
| fast | SC alone p4j-sc (= SC+LC) | 4.285 (4.28 / 4.29) | 3.630 (3.62 / 3.64) | +0.00% (-0.23% / +0.23%) | -0.55% (-0.82% / -0.27%) | 76,579,400 | 230.55 / 165.45 |
| fast | integrated p4j-r10 | 4.290 (4.29 / 4.29) | 3.625 (3.62 / 3.63) | +0.12% (+0.00% / +0.23%) | -0.68% (-0.82% / -0.55%) | 76,579,400 | 230.55 / 165.42 |
| fast | A/A p4j-r9-aa | 4.290 (4.29 / 4.29) | 3.655 (3.66 / 3.65) | +0.12% (+0.00% / +0.23%) | +0.14% (+0.27% / +0.00%) | 76,579,400 | 230.53 / 165.38 |
| lite | base p4j-r9 | 3.315 (3.32 / 3.31) | 2.120 (2.11 / 2.13) | +0.00% (+0.00% / +0.00%) | +0.00% (+0.00% / +0.00%) | 78,524,113 | 142.77 / 123.42 |
| lite | SC alone p4j-sc (= SC+LC) | 3.285 (3.29 / 3.28) | 2.105 (2.11 / 2.10) | -0.90% (-0.90% / -0.91%) | -0.71% (+0.00% / -1.41%) | 78,524,113 | 142.78 / 123.42 |
| lite | integrated p4j-r10 | 3.295 (3.29 / 3.30) | 2.105 (2.11 / 2.10) | -0.60% (-0.90% / -0.30%) | -0.71% (+0.00% / -1.41%) | 78,524,113 | 142.78 / 123.42 |
| lite | A/A p4j-r9-aa | 3.315 (3.32 / 3.31) | 2.105 (2.10 / 2.11) | +0.00% (+0.00% / +0.00%) | -0.71% (-0.47% / -0.94%) | 78,524,113 | 142.77 / 123.42 |
| mix | base p4j-r9 | 3.810 (3.81 / 3.81) | 2.850 (2.86 / 2.84) | +0.00% (+0.00% / +0.00%) | +0.00% (+0.00% / +0.00%) | 77,191,058 | 230.58 / 163.72 |
| mix | SC alone p4j-sc (= SC+LC) | 3.790 (3.79 / 3.79) | 2.815 (2.80 / 2.83) | -0.52% (-0.52% / -0.52%) | -1.23% (-2.10% / -0.35%) | 77,191,058 | 230.59 / 163.77 |
| mix | integrated p4j-r10 | 3.800 (3.80 / 3.80) | 2.815 (2.82 / 2.81) | -0.26% (-0.26% / -0.26%) | -1.23% (-1.40% / -1.06%) | 77,191,058 | 230.59 / 163.72 |
| mix | A/A p4j-r9-aa | 3.805 (3.80 / 3.81) | 2.840 (2.82 / 2.86) | -0.13% (-0.26% / +0.00%) | -0.35% (-1.40% / +0.70%) | 77,191,058 | 230.58 / 163.73 |

4T stack rule (integrated worse than its best single lane by >= 0.3%: keep the best subset):
- fast enc: best single base p4j-r9 4.285 s, integrated 4.290 s: +0.12% -> stack kept
- fast dec: best single SC alone p4j-sc (= SC+LC) 3.630 s, integrated 3.625 s: -0.14% -> stack kept
- lite enc: best single SC alone p4j-sc (= SC+LC) 3.285 s, integrated 3.295 s: +0.30% -> STACK WORSE
- lite dec: best single SC alone p4j-sc (= SC+LC) 2.105 s, integrated 2.105 s: +0.00% -> stack kept
- mix enc: best single SC alone p4j-sc (= SC+LC) 3.790 s, integrated 3.800 s: +0.26% -> stack kept
- mix dec: best single SC alone p4j-sc (= SC+LC) 2.815 s, integrated 2.815 s: +0.00% -> stack kept

| build (decision 11 reading) | F2 fast vs c18, 4T | set | build enc / dec s | c18 enc / dec s | 0.994 x c18 enc / dec | 0.985 x c18 enc (dev aim) | build vs c18 enc / dec (per session) | verdict |
|---|---|---|---|---|---|---|---|---|
| p4j-r10, as measured | fast | 30 files | 4.290 / 3.625 | 4.325 / 3.820 | 4.299 / 3.797 | 4.260 | -0.81% / -5.10% (-0.46% / -1.15%; -5.24% / -4.97%) | enc won, dec won |
| p4j-r10, as measured | fast | 29 files (no zip) | 4.280 / 3.625 | 4.035 / 3.420 | 4.011 / 3.399 | 3.974 | +6.07% / +5.99% (+6.47% / +5.68%; +5.85% / +6.14%) | enc lost, dec lost |
| p4j-r9, SC's saving added back | fast | 30 files | 4.285 / 3.650 | 4.325 / 3.820 | 4.299 / 3.797 | 4.260 | -0.92% / -4.45% (-0.46% / -1.38%; -4.45% / -4.45%) | enc won, dec won |
| p4j-r9, SC's saving added back | fast | 29 files (no zip) | 4.275 / 3.650 | 4.035 / 3.420 | 4.011 / 3.399 | 3.974 | +5.95% / +6.73% (+6.47% / +5.43%; +6.73% / +6.73%) | enc lost, dec lost |

| build | mix vs c18, 4T | set | build enc / dec s | c18 enc / dec s | build vs c18 enc / dec | verdict |
|---|---|---|---|---|---|---|
| p4j-r10 | mix | 30 files | 3.800 / 2.815 | 4.325 / 3.820 | -12.14% / -26.31% | enc won, dec won |
| p4j-r10 | mix | 29 files (no zip) | 3.790 / 2.815 | 4.035 / 3.420 | -6.07% / -17.69% | enc won, dec won |

c18 max RSS enc / dec MiB: 323.92 / 231.19

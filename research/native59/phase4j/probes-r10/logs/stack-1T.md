Sessions: 2. c/B = cycles per input byte (each session's sum; mean of the sessions); per-session changes in brackets.
LC and LS changed no codec file: LC alone = p4j-lc (text = p4j-r9), SC+LC = SC alone = p4j-sc (text = p4j-r10).

### 1T encode stack, encode c/B, 30 files

| preset | base p4j-r9 | SC alone p4j-sc (= SC+LC) | LC alone p4j-lc | integrated p4j-r10 | A/A p4j-r9-aa | best single lane vs stack | rule | enc i/B base / r10 | enc peak fp MiB base / r10 |
|---|---|---|---|---|---|---|---|---|---|
| lite | 85.50 | 84.84 -0.78% (-0.84% / -0.71%) | 85.43 -0.08% (-0.10% / -0.07%) | 84.92 -0.68% (-0.71% / -0.66%) | 85.52 +0.02% (+0.03% / +0.01%) | SC 84.84, stack 84.92: +0.09% | stack kept | 358.93 / 358.28 | 141.56 / 141.58 |
| mix | 101.73 | 101.18 -0.54% (-0.58% / -0.49%) | 101.78 +0.05% (-0.10% / +0.20%) | 101.13 -0.59% (-0.74% / -0.45%) | 101.68 -0.04% (-0.09% / +0.01%) | SC 101.18, stack 101.13: -0.06% | stack kept | 456.96 / 456.33 | 214.33 / 214.34 |
| fast | 117.19 | 116.78 -0.35% (-0.33% / -0.36%) | 117.15 -0.03% (-0.06% / -0.00%) | 116.75 -0.37% (-0.37% / -0.37%) | 117.27 +0.08% (+0.02% / +0.13%) | SC 116.78, stack 116.75: -0.03% | stack kept | 567.27 / 566.63 | 214.33 / 214.36 |

### 1T decode stack, decode c/B, 30 files

| preset | base p4j-r9 | SC alone p4j-sc (= SC+LC) | LC alone p4j-lc | integrated p4j-r10 | A/A p4j-r9-aa | best single lane vs stack | rule | dec i/B base / r10 | dec peak fp MiB base / r10 |
|---|---|---|---|---|---|---|---|---|---|
| lite | 69.08 | 68.56 -0.77% (-0.58% / -0.95%) | 68.96 -0.18% (+0.04% / -0.40%) | 68.57 -0.74% (-0.53% / -0.95%) | 68.99 -0.14% (+0.00% / -0.28%) | SC 68.56, stack 68.57: +0.03% | stack kept | 276.30 / 275.67 | 120.61 / 120.61 |
| mix | 91.67 | 91.36 -0.34% (-0.19% / -0.48%) | 91.61 -0.07% (+0.01% / -0.16%) | 91.22 -0.50% (-0.35% / -0.65%) | 91.51 -0.18% (+0.14% / -0.49%) | SC 91.36, stack 91.22: -0.16% | stack kept | 418.63 / 418.04 | 160.88 / 160.89 |
| fast | 116.77 | 116.34 -0.37% (-0.27% / -0.47%) | 116.83 +0.05% (+0.01% / +0.10%) | 116.44 -0.28% (-0.22% / -0.34%) | 117.02 +0.22% (+0.22% / +0.22%) | SC 116.34, stack 116.44: +0.09% | stack kept | 569.77 / 569.20 | 161.31 / 161.31 |

Bytes (30 files, every arm equal per preset): lite 78,524,113; mix 77,191,058; fast 76,579,400

### Lane SC's headline re-measured on the integrated tree (fast, p4j-r10 vs p4j-r9; same-session rebuilt base p4j-r10-b0)

| set | enc r9 -> r10 c/B | enc change (per session) | dec r9 -> r10 c/B | dec change (per session) | instr enc / dec i/B change | A/A enc / dec | r10 vs b0 enc / dec | b0 vs r9 enc / dec |
|---|---|---|---|---|---|---|---|---|
| 30 files | 117.19 -> 116.75 | -0.37% (-0.37% / -0.37%) | 116.77 -> 116.44 | -0.28% (-0.22% / -0.34%) | -0.64 / -0.57 | +0.08% / +0.22% | -0.44% / -0.45% | +0.07% / +0.17% |
| 29 files (no zip) | 120.98 -> 120.54 | -0.36% (-0.36% / -0.36%) | 120.72 -> 120.38 | -0.28% (-0.22% / -0.34%) | -0.65 / -0.59 | +0.07% / +0.22% | -0.43% / -0.45% | +0.07% / +0.17% |
| lite 30 files | 85.50 -> 84.92 | -0.68% (-0.71% / -0.66%) | 69.08 -> 68.57 | -0.74% (-0.53% / -0.95%) | -0.65 / -0.62 | - | - | - |
| mix 30 files | 101.73 -> 101.13 | -0.59% (-0.74% / -0.45%) | 91.67 -> 91.22 | -0.50% (-0.35% / -0.65%) | -0.63 / -0.59 | - | - | - |

### Rivals, one thread (same sessions): F1, F4, mix vs c18, against ROUND10.md section 1

| build (decision 11 reading) | comparison | set | build enc / dec c/B | rival enc / dec c/B | 0.994 x rival enc / dec | build vs rival enc / dec (per session) | bytes build / rival | verdict (in-session) | section 1 fixed dev bar |
|---|---|---|---|---|---|---|---|---|---|
| p4j-r10, as measured (SC counts) | F1 fast vs c18 | 30 files | 116.75 / 116.44 | 124.09 / 124.95 | 123.35 / 124.20 | -5.92% / -6.81% (-5.95% / -5.88%; -6.75% / -6.86%) | 76,579,400 / 77,450,761 | enc won, dec won, size won | - |
| p4j-r10, as measured (SC counts) | F1 fast vs c18 | 29 files (no zip) | 120.54 / 120.38 | 119.21 / 122.11 | 118.49 / 121.38 | +1.12% / -1.42% (+1.08% / +1.16%; -1.35% / -1.48%) | 67,535,096 / 68,409,200 | enc lost, dec won, size won | enc tie <= 119.74, won <= 118.32; dec keep: enc 120.54 -> lost |
| p4j-r10, as measured (SC counts) | F4 lite vs bsc | 30 files | 84.92 / 68.57 | 77.61 / 70.74 | 77.15 / 70.32 | +9.41% / -3.07% (+9.41% / +9.42%; -3.02% / -3.11%) | 78,524,113 / 78,935,358 | enc lost, dec won, size won | enc <= 77.05; dec keep: enc 84.92 -> not met (+7.87) |
| p4j-r10, as measured (SC counts) | F4 lite vs bsc | 29 files (no zip) | 87.61 / 70.85 | 75.76 / 73.11 | 75.31 / 72.68 | +15.64% / -3.10% (+15.64% / +15.64%; -3.05% / -3.15%) | 69,479,809 / 69,891,032 | enc lost, dec won, size won | - |
| p4j-r10, as measured (SC counts) | mix vs c18 | 30 files | 101.13 / 91.22 | 124.09 / 124.95 | 123.35 / 124.20 | -18.51% / -27.00% (-18.61% / -18.40%; -26.99% / -27.00%) | 77,191,058 / 77,450,761 | enc won, dec won, size won | - |
| p4j-r10, as measured (SC counts) | mix vs c18 | 29 files (no zip) | 104.37 / 94.28 | 119.21 / 122.11 | 118.49 / 121.38 | -12.44% / -22.79% (-12.56% / -12.33%; -22.79% / -22.80%) | 68,146,754 / 68,409,200 | enc won, dec won, size won | - |
| p4j-r9, SC's saving added back | F1 fast vs c18 | 30 files | 117.19 / 116.77 | 124.09 / 124.95 | 123.35 / 124.20 | -5.57% / -6.55% (-5.60% / -5.53%; -6.55% / -6.55%) | 76,579,400 / 77,450,761 | enc won, dec won, size won | - |
| p4j-r9, SC's saving added back | F1 fast vs c18 | 29 files (no zip) | 120.98 / 120.72 | 119.21 / 122.11 | 118.49 / 121.38 | +1.49% / -1.14% (+1.45% / +1.53%; -1.13% / -1.15%) | 67,535,096 / 68,409,200 | enc lost, dec won, size won | enc tie <= 119.74, won <= 118.32; dec keep: enc 120.98 -> lost |
| p4j-r9, SC's saving added back | F4 lite vs bsc | 30 files | 85.50 / 69.08 | 77.61 / 70.74 | 77.15 / 70.32 | +10.17% / -2.34% (+10.19% / +10.14%; -2.50% / -2.19%) | 78,524,113 / 78,935,358 | enc lost, dec won, size won | enc <= 77.05; dec keep: enc 85.50 -> not met (+8.45) |
| p4j-r9, SC's saving added back | F4 lite vs bsc | 29 files (no zip) | 88.20 / 71.38 | 75.76 / 73.11 | 75.31 / 72.68 | +16.41% / -2.38% (+16.44% / +16.39%; -2.54% / -2.22%) | 69,479,809 / 69,891,032 | enc lost, dec won, size won | - |
| p4j-r9, SC's saving added back | mix vs c18 | 30 files | 101.73 / 91.67 | 124.09 / 124.95 | 123.35 / 124.20 | -18.02% / -26.63% (-18.01% / -18.03%; -26.74% / -26.53%) | 77,191,058 / 77,450,761 | enc won, dec won, size won | - |
| p4j-r9, SC's saving added back | mix vs c18 | 29 files (no zip) | 104.98 / 94.75 | 119.21 / 122.11 | 118.49 / 121.38 | -11.93% / -22.41% (-11.92% / -11.94%; -22.52% / -22.30%) | 68,146,754 / 68,409,200 | enc won, dec won, size won | - |

Peak footprint in these rows (bench.py, MiB, max over files and sessions), enc / dec: p4j-r9-lite 141.56 / 120.61; p4j-r10-lite 141.58 / 120.61; bsc 156.39 / 165.66; p4j-r9-mix 214.33 / 160.88; p4j-r10-mix 214.34 / 160.89; p4j-r9-fast 214.33 / 161.31; p4j-r10-fast 214.36 / 161.31; p4j-r10-b0-fast 214.33 / 161.30; c18 302.59 / 220.09

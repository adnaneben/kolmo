Sessions: 2. c/B = cycles per input byte (each session's sum; mean of the sessions); per-session changes in brackets.
BW, IK and IP changed no codec file: +BW = +IK = the base p4j-r8. HW alone = p4j-hw; integrated = p4j-r9.

### 1T decode stack (base, HW alone, integrated), decode c/B, 30 files

| preset | base p4j-r8 | HW alone p4j-hw | integrated p4j-r9 | A/A p4j-r8-aa | best single lane vs stack | rule (stack worse by >= 0.3%: keep the best subset) | out bytes base / r9 | dec i/B base / r9 | dec peak fp MiB base / r9 |
|---|---|---|---|---|---|---|---|---|---|
| lite | 68.90 | 68.92 +0.03% (-0.03% / +0.10%) | 68.91 +0.01% (-0.11% / +0.13%) | 68.94 +0.05% (-0.09% / +0.19%) | HW alone 68.92, stack 68.91: -0.02% | stack kept | 78,524,113 / 78,524,113 | 276.3 / 276.3 | 120.6 / 120.6 |
| mix | 91.78 | 91.66 -0.14% (-0.15% / -0.12%) | 91.61 -0.19% (-0.07% / -0.31%) | 91.84 +0.07% (+0.12% / +0.01%) | HW alone 91.66, stack 91.61: -0.06% | stack kept | 77,191,058 / 77,191,058 | 418.6 / 418.6 | 160.9 / 160.9 |
| fast | 118.46 | 116.88 -1.33% (-1.47% / -1.19%) | 116.73 -1.46% (-1.73% / -1.19%) | 118.26 -0.17% (-0.42% / +0.08%) | HW alone 116.88, stack 116.73: -0.13% | stack kept | 76,579,400 / 76,579,400 | 577.6 / 569.7 | 161.3 / 161.3 |

### 1T encode table for IK (IK = base: no codec change), encode c/B, 30 files

| preset | base p4j-r8 (= +IK = +BW) | integrated p4j-r9 | HW alone p4j-hw | A/A p4j-r8-aa | enc i/B base / r9 | enc peak fp MiB base / r9 |
|---|---|---|---|---|---|---|
| lite | 85.44 | 85.45 +0.01% (-0.06% / +0.07%) | 85.39 -0.06% (-0.05% / -0.07%) | 85.46 +0.02% (+0.04% / +0.00%) | 358.8 / 358.8 | 141.5 / 141.6 |
| mix | 101.73 | 101.70 -0.03% (+0.07% / -0.13%) | 101.64 -0.09% (-0.06% / -0.11%) | 101.78 +0.05% (+0.23% / -0.13%) | 456.9 / 456.9 | 214.3 / 214.3 |
| fast | 117.32 | 117.20 -0.11% (-0.20% / -0.01%) | 117.16 -0.14% (-0.08% / -0.20%) | 117.37 +0.04% (-0.01% / +0.09%) | 567.2 / 567.2 | 214.3 / 214.3 |

### Fast 1T decode by lane HW's file groups (c/B; change vs base and vs c18, per session)

| set | base p4j-r8 | HW alone | integrated p4j-r9 | A/A | c18 | r9 vs base | r9 vs c18 | HW vs c18 |
|---|---:|---:|---:|---:|---:|---|---|---|
| 30 files | 118.46 | 116.88 | 116.73 | 118.26 | 124.67 | -1.46% (-1.73% / -1.19%) | -6.37% (-6.30% / -6.43%) | -6.25% (-6.06% / -6.44%) |
| 29 files (no zip) | 122.47 | 120.84 | 120.68 | 122.26 | 121.81 | -1.46% (-1.73% / -1.19%) | -0.92% (-0.85% / -1.00%) | -0.80% (-0.59% / -1.00%) |
| webster | 87.77 | 87.28 | 87.37 | 87.60 | 75.27 | -0.45% (-0.45% / -0.44%) | +16.08% (+16.29% / +15.86%) | +15.95% (+16.26% / +15.65%) |
| 12 fused-path files | 90.53 | 89.50 | 89.51 | 90.46 | 86.28 | -1.12% (-1.19% / -1.06%) | +3.74% (+3.76% / +3.73%) | +3.73% (+3.77% / +3.69%) |
| 17 column-path files | 243.13 | 239.21 | 238.43 | 242.37 | 256.00 | -1.94% (-2.48% / -1.38%) | -6.86% (-6.73% / -7.00%) | -6.56% (-6.16% / -6.95%) |

### Rivals, one thread (same sessions): F1, F4, mix vs c18, against ROUND9.md section 1

| build | comparison | set | base enc / dec c/B | build enc / dec c/B | rival enc / dec c/B | in-session bar (0.994 x rival) enc / dec | build vs rival enc / dec (per session) | bytes build / rival | verdict | section 1 fixed dev bar enc / dec c/B |
|---|---|---|---|---|---|---|---|---|---|---|
| integrated p4j-r9 | F1 fast vs c18 | 30 files | 117.32 / 118.46 | 117.20 / 116.73 | 124.07 / 124.67 | 123.33 / 123.92 | -5.54% / -6.37% (-5.64% / -5.45%; -6.30% / -6.43%) | 76,579,400 / 77,450,761 | enc won, dec won, size won | - |
| integrated p4j-r9 | F1 fast vs c18 | 29 files (no zip) | 121.12 / 122.47 | 120.99 / 120.68 | 119.19 / 121.81 | 118.48 / 121.08 | +1.51% / -0.92% (+1.43% / +1.59%; -0.85% / -1.00%) | 67,535,096 / 68,409,200 | enc lost, dec won, size won | 118.33: not met (+2.66) / 120.84: met |
| integrated p4j-r9 | F4 lite vs bsc | 30 files | 85.44 / 68.90 | 85.45 / 68.91 | 77.54 / 70.71 | 77.07 / 70.29 | +10.20% / -2.55% (+10.16% / +10.25%; -2.52% / -2.59%) | 78,524,113 / 78,935,358 | enc lost, dec won, size won | 77.04: not met (+8.41) |
| integrated p4j-r9 | F4 lite vs bsc | 29 files (no zip) | 88.13 / 71.18 | 88.14 / 71.19 | 75.68 / 73.08 | 75.23 / 72.64 | +16.46% / -2.58% (+16.43% / +16.49%; -2.54% / -2.62%) | 69,479,809 / 69,891,032 | enc lost, dec won, size won | - |
| integrated p4j-r9 | mix vs c18 | 30 files | 101.73 / 91.78 | 101.70 / 91.61 | 124.07 / 124.67 | 123.33 / 123.92 | -18.03% / -26.52% (-18.00% / -18.07%; -26.37% / -26.67%) | 77,191,058 / 77,450,761 | enc won, dec won, size won | - |
| integrated p4j-r9 | mix vs c18 | 29 files (no zip) | 104.99 / 94.86 | 104.95 / 94.68 | 119.19 / 121.81 | 118.48 / 121.08 | -11.95% / -22.27% (-11.89% / -12.00%; -22.11% / -22.43%) | 68,146,754 / 68,409,200 | enc won, dec won, size won | - |
| HW alone p4j-hw | F1 fast vs c18 | 30 files | 117.32 / 118.46 | 117.16 / 116.88 | 124.07 / 124.67 | 123.33 / 123.92 | -5.57% / -6.25% (-5.51% / -5.63%; -6.06% / -6.44%) | 76,579,400 / 77,450,761 | enc won, dec won, size won | - |
| HW alone p4j-hw | F1 fast vs c18 | 29 files (no zip) | 121.12 / 122.47 | 120.96 / 120.84 | 119.19 / 121.81 | 118.48 / 121.08 | +1.48% / -0.80% (+1.56% / +1.40%; -0.59% / -1.00%) | 67,535,096 / 68,409,200 | enc lost, dec won, size won | 118.33: not met (+2.63) / 120.84: met |
| HW alone p4j-hw | F4 lite vs bsc | 30 files | 85.44 / 68.90 | 85.39 / 68.92 | 77.54 / 70.71 | 77.07 / 70.29 | +10.14% / -2.53% (+10.17% / +10.10%; -2.44% / -2.62%) | 78,524,113 / 78,935,358 | enc lost, dec won, size won | 77.04: not met (+8.35) |
| HW alone p4j-hw | F4 lite vs bsc | 29 files (no zip) | 88.13 / 71.18 | 88.08 / 71.21 | 75.68 / 73.08 | 75.23 / 72.64 | +16.39% / -2.56% (+16.44% / +16.34%; -2.47% / -2.64%) | 69,479,809 / 69,891,032 | enc lost, dec won, size won | - |
| HW alone p4j-hw | mix vs c18 | 30 files | 101.73 / 91.78 | 101.64 / 91.66 | 124.07 / 124.67 | 123.33 / 123.92 | -18.08% / -26.48% (-18.11% / -18.05%; -26.42% / -26.53%) | 77,191,058 / 77,450,761 | enc won, dec won, size won | - |
| HW alone p4j-hw | mix vs c18 | 29 files (no zip) | 104.99 / 94.86 | 104.90 / 94.74 | 119.19 / 121.81 | 118.48 / 121.08 | -12.00% / -22.22% (-12.01% / -11.98%; -22.16% / -22.28%) | 68,146,754 / 68,409,200 | enc won, dec won, size won | - |
| base p4j-r8 | F1 fast vs c18 | 30 files | 117.32 / 118.46 | 117.32 / 118.46 | 124.07 / 124.67 | 123.33 / 123.92 | -5.44% / -4.98% (-5.44% / -5.44%; -4.65% / -5.31%) | 76,579,400 / 77,450,761 | enc won, dec won, size won | - |
| base p4j-r8 | F1 fast vs c18 | 29 files (no zip) | 121.12 / 122.47 | 121.12 / 122.47 | 119.19 / 121.81 | 118.48 / 121.08 | +1.62% / +0.55% (+1.64% / +1.60%; +0.89% / +0.20%) | 67,535,096 / 68,409,200 | enc lost, dec tie, size won | 118.33: not met (+2.79) / 120.84: not met (+1.63) |
| base p4j-r8 | F4 lite vs bsc | 30 files | 85.44 / 68.90 | 85.44 / 68.90 | 77.54 / 70.71 | 77.07 / 70.29 | +10.20% / -2.56% (+10.22% / +10.17%; -2.41% / -2.71%) | 78,524,113 / 78,935,358 | enc lost, dec won, size won | 77.04: not met (+8.40) |
| base p4j-r8 | F4 lite vs bsc | 29 files (no zip) | 88.13 / 71.18 | 88.13 / 71.18 | 75.68 / 73.08 | 75.23 / 72.64 | +16.45% / -2.59% (+16.49% / +16.42%; -2.44% / -2.74%) | 69,479,809 / 69,891,032 | enc lost, dec won, size won | - |
| base p4j-r8 | mix vs c18 | 30 files | 101.73 / 91.78 | 101.73 / 91.78 | 124.07 / 124.67 | 123.33 / 123.92 | -18.01% / -26.38% (-18.06% / -17.96%; -26.32% / -26.44%) | 77,191,058 / 77,450,761 | enc won, dec won, size won | - |
| base p4j-r8 | mix vs c18 | 29 files (no zip) | 104.99 / 94.86 | 104.99 / 94.86 | 119.19 / 121.81 | 118.48 / 121.08 | -11.92% / -22.12% (-11.95% / -11.89%; -22.05% / -22.19%) | 68,146,754 / 68,409,200 | enc won, dec won, size won | - |

Peak footprint in these rows (bench.py, MiB, max over files and sessions), enc / dec: p4j-r8-lite 141.5 / 120.6; p4j-r9-lite 141.6 / 120.6; bsc 156.4 / 165.7; p4j-r8-mix 214.3 / 160.9; p4j-r9-mix 214.3 / 160.9; p4j-r8-fast 214.3 / 161.3; p4j-r9-fast 214.3 / 161.3; c18 302.6 / 220.1

Per-file webster (fast), r9 vs base enc / dec cycles per session: -0.00% / -0.45%; +0.17% / -0.44%

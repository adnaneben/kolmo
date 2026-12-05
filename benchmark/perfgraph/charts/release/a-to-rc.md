# v0.0.2 (A) → 0.0.3 RC ab747ee3: dev set, one thread

Timed rows: A `e7f58f11` 2026-11-26 03:04-03:12Z; B (main a1d39559, `b67bbddb`) 03:32-03:39Z; RC `55b61082` 2026-12-04 17:36-17:43Z (coordinator job perfRC2 under timed.sh). 170 cells each, 3 encodes + 3 decodes, every round trip SHA-256 OK, max 1-minute load in the RC cells 3.6. No new timing was run for this report.

Times are summed over the 17 inputs (median of 3 per input). Negative = less time = faster.

| Level | ratio A | ratio RC | encode RC vs A | decode RC vs A | encode RC vs B | decode RC vs B | frames RC = B |
|---|---:|---:|---:|---:|---:|---:|---|
| 1 | 2.1063 | 2.1474 | -16.8% | -23.3% | -12.6% | -15.9% | yes |
| 2 | 2.7493 | 2.7767 | -16.5% | -25.1% | -12.4% | -15.2% | yes |
| 3 | 3.5520 | 3.5620 | -10.0% | -19.6% | -12.4% | -11.1% | yes |
| 4 | 3.8104 | 3.8104 | -10.5% | -13.5% | -11.4% | -9.6% | yes |
| 5 | 3.9056 | 3.9056 | -12.9% | -13.7% | -24.4% | -9.5% | yes |
| 6 | 3.9619 | 3.9619 | -17.4% | -19.5% | -24.6% | -10.5% | yes |
| 7 | 3.9725 | 3.9725 | -14.9% | -16.9% | -27.2% | -11.1% | yes |
| 8 | 4.2271 | 4.2371 | -1.5% | -25.2% | -12.5% | -10.6% | yes |
| 9 | 4.2947 | 4.2947 | -14.3% | -10.3% | -14.7% | -10.2% | yes |
| ultra | 4.6083 | 4.6083 | -16.6% | -16.7% | -13.5% | -12.9% | yes |

## Reading it

**The RC window ran about 12% faster than the A/B window.** RC's frames are byte-identical to B's at every level and
input, yet RC is 9.5-15.9% faster than B at *decoding* every level, and 11.4-14.7% faster at encoding the levels #121 does not
touch (1-4, 8, 9, ultra). A and B were timed 28 minutes apart on the same night, RC eight days later. So about 12 points of every
"RC vs A" speed gain on the chart come from the machine, not the code. The ratio changes are real (levels 1-3 and 8 compress
better than 0.0.2; the rest are byte-identical), and so is the L1-L2 speed gain that A→B already showed within one window
(encode -4.8%/-4.7%, decode -8.8%/-11.7%).

**#121 and the L5-L7 encode slowdown: removed, as far as this run can show.** Within one window, B (main, still containing
0893f1cc) encoded L5/L6/L7 15.3/9.4/16.9% slower than A; the interleaved A/A check measured +19.1/+15.6/+23.4%. RC encodes those
levels 24.4/24.6/27.2% faster than B. That is about 12 points more than the window drift at its other levels, so it is the size of the
slowdown. Dividing RC-vs-A by the drift (RC/B at the untouched levels, ×0.875) leaves L5 -0.5%, L6 -5.6%, L7 -2.7%: back at
0.0.2 speed, with the same bytes. This is an inference across two timing windows, not an interleaved measurement. The
prepared job `$V/perfgraph/jobs/aa-rc-l5-7.sh` (A, RC, B and A again, 5 rotating rounds, about 7 minutes) would measure it in
one window. It has not been registered or run.

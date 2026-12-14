# Performance evidence and boundaries

[Claude’s exclusive Mac queue, 14 December 2026](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7694635539) covers the older Phase 4 builds. Raw rows remain in the Mac review directory listed there. This checkout contains independent [Linux size and correctness evidence](RESULTS.md). There are no P4B1 timings. The two sets of builds use different frames.

| Window | Evidence from the queue | Decision |
| --- | --- | --- |
| §52 guarded | 28/28 sizes equal Phase 3. Real-data encode time fell 6–20%. Still 1.0–57% larger, 1.5–3.4× encode time and 2.4–5.1× decode time vs codec 18. One group flagged. | Retain as a control. |
| §53 sparse and striped | Sparse saved 11.2% on 32 MiB tar vs Phase 3 but remained 1.33% above codec 18. Stripes scaled 4.9× from one to ten threads yet took 2.3–3.5× codec 18 decode time. | Test larger binary inputs, more thread counts and memory costs before recommending. |
| §54–55 routes | SQLite had small gains and regressions. GIF saved 20,215 bytes on 29 files but the stock reader refused 63/876 changed frames. | See [eight exclusions](EXPERIMENTS.md). |
| §56 dual encode | Best of the two sizes, still 1.3–1.9% larger than codec 18 at 3.5–6.6× its encode time. | Reject two-pass selection. |
| §57 baseline repeat | 115/156 previously flagged cells recovered. Overall 643 usable, 41 flagged, 30 unavailable. | Keep the flags. No additional window2b rerun requested. |

The [hosted workflow](../../../.github/workflows/phase4b.yml) checks frame identity and recovery. Reserve all comparative timing for Claude's exclusive queue. Independent review and physical AMD, Intel and Mac qualification are outstanding.

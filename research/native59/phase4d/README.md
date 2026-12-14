# Phase 4D P4B1 memory experiment

14 December 2026 · research only · baseline integration `78866c3d` · candidate frame `fe6f39bc`

**The 128 MiB zero input still produced the same 592-byte frame.** Its explicit encode heap fell from 134,217,728 bytes to zero. Across 70 observations covering all nine methods, each emitted byte matched Phase 4B at exact and oversized capacities. The reduction varies sharply across inputs. A single smooth residual block can still need the original scratch allowance at exact capacity.

These results address the standalone [#150](https://github.com/adnaneben/kolmo/issues/150) memory questions. They do not repair the legacy codec 18 declarations or its capacity-dependent fallback. P4B1 has no production ID. No change to routing, registered formats, notices or either [freeze gate](../../../docs/ACCEPTANCE.md) follows. The existing [size losses](../phase4b/RESULTS.md) carry over with these bytes.


## Review order

- [Design and memory bounds](DESIGN.md) covers capacity, aliasing and outer admission.
- [Experiments](EXPERIMENTS.md) records the comparisons and independent checks.
- [Performance](PERFORMANCE.md) reports measured allocation peaks, with [regressions and limitations](REGRESSIONS.md).
- [Provenance](PROVENANCE.md) traces the [candidate manifest](candidate-manifest.csv).
- [Handoff](HANDOFF.md) contains the rerun commands and the unexecuted [benchmark manifest](benchmark-manifest.csv).

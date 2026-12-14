# Kolmo 0.0.3 · Phase 4 native research

14 December 2026 · codex/p4-lead · [Coordination](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689405988)

**Decision — retain the candidates in research.** The opt-in two-attempt encoder improved 13 of 60 observed cases and tied the other 47 against the fixed Phase 3 automatic policy. It still lost to codec 18 on 6 of 12 transferred repository inputs and 8 of 9 model development blocks. It can perform two complete sorts and requires more memory. No Phase 4 speed or production qualification follows from these results.

The starting point was the isolated validation tree at `aca0c1a3`. The stock route experiments, CI correction and stream retry test have their own main or PR bases. Existing Phase 3 and production files remain unchanged on this research branch.

| Record | Purpose |
|---|---|
| [Performance](PERFORMANCE.md) | Raw comparisons, denominators, cost and speed limitations |
| [Design](DESIGN.md) | Transform, model, parallelism, scratch and framing choices |
| [Experiments](EXPERIMENTS.md) | Checks, commands and outcomes |
| [Regressions](REGRESSIONS.md) | Retained losses and unsuccessful controls |
| [Provenance](PROVENANCE.md) | Origins, bound and remaining independence work |
| [Handoff](HANDOFF.md) | Branches, reviews, exclusive timing and release gates |
| [Queue](queue/README.md) | Frozen binaries, argument contract and preflight |

From this directory run `python3 verify.py` to check the saved tables without building or timing. Run `python3 ../phase3/validation/verify.py` to check the previous tables. The [four panels](protocol.md) are exposed research data. Some panels have related or overlapping inputs. Never present a pooled ratio as a workload estimate.

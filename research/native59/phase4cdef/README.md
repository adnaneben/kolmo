# Kolmo 0.0.3 · 4C–4F research checkpoint

**14 December 2026 · Phase 5 no-go. Keep 0.0.3 unfrozen.** [Current decision and evidence](paired/README.md) · [Paired §58 results](s58/README.md) · [New control package](controls/README.md). H fails bounded-mode speed and memory limits against A. Across eight exposed inputs H is 41,304 B larger than real main. Timings against main and codec 18 have been requested. Keep the two-encoder portfolio in a separate size-only lane. Neither is a production choice. [Coordination](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7709742286) · [Prerecorded protocol](PROTOCOL.md) · [Handoff](HANDOFF.md)

## Decision dashboard

| Stream | Implemented and locally verified | Decision and next check |
|---|---|---|
| [4C algorithms](../phase4c/README.md) | Periodic expansion, paired inverse and causal integer model. The inverse rejected 81,924 noncanonical small binary test cases. | Keep the forward sort separate. Measure cache costs, the serial mixer and strict inverse on new data. |
| [4D storage](../phase4d/README.md) | 70 identical inner frames, 68 lower and two equal encoder heap bounds. | [#150](https://github.com/adnaneben/kolmo/issues/150) remains open. Test admission under concurrent physical memory pressure. |
| [4E hardware](../phase4e/README.md) | Scalar, native NEON and translated SSE2 local parity. Three sanitizers on native checks. | Integrated SIMD covers delta. Prefix is a separate test. Check hosted native paths and obtain independent measurements. Metal unavailable locally. |
| [4F routing](../phase4f/README.md) | Bounded deterministic selector and conservative fallback. | Reject unconditional diffuse bypass after the 1,045,500-byte loss. H recovers this case by attempting policy 4. Price the extra work. |
| [P4X1 integration](DESIGN.md) | 41 inputs × eight configurations. Every frame restored. A=C=D and F=G byte-for-byte. | Claude completed the first 960 timing cells. Review, holdout and production timing remain open. [Raw frames](evidence/frames.csv) tabulates lengths, hashes and workspaces. |
| [Compatibility and independence](qualification/README.md) | Main restores 46 codec 18 fixtures. Installed 0.0.2 restores 44. Both readers pass 36 reciprocal reads on the new reference panel. | Block retirement until nested rebuild recovery, provenance, packaging, memory and target coverage are resolved. |

## Complete research bytes, including 20 bytes per P4X1 frame

| Exposed group | A fixed | G adaptive | H conservative | [Two encoders](portfolio/README.md) | Codec 18 priced | Main −9 T1 |
|---|---:|---:|---:|---:|---:|---:|
| Synthetic, 8 | 1,932,449 | 1,927,690 | 1,927,690 | 1,927,690 | 2,109,646 | 1,911,956 |
| Repository, 9 | 1,396,250 | 1,310,470 | 1,310,470 | 1,247,024 | 1,315,596 | 1,171,303 |
| Source archive, 1 | 771,343 | 701,828 | 701,828 | 701,828 | 722,830 | 722,882 |
| Transfer, 20 | 2,589,944 | 2,574,370 | 2,574,370 | — | — | — |
| Repetition stress, 3 | 3,183,063 | 4,228,563 | 3,183,063 | — | — | — |

The nine-file improvement over codec 18 is only 5,126 bytes. H remains **139,167 bytes above main** on that panel. The portfolio cuts 63,446 bytes from H by paying for both encoders. Main still leads it by 75,721 bytes. Main uses the full shipping container and planner, while codec 18 is a block price with raw on decline. These are different services. The independent timing screen is reported separately above. [Totals](evidence/totals.csv) · [Independent reference settings](qualification/ANCHORS.md) · [Regressions](REGRESSIONS.md)

## Status and evidence

- Gate 1 is satisfied by [Claude's eight SQLite/GIF dispositions](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7702840349). All eight stay excluded. Gate 2 remains open.
- [P4B1 retry](https://github.com/adnaneben/kolmo/actions/runs/49310237822) succeeded on all six jobs. [N4](n4/README.md) and [P4X1](peers.py) require their own cross-read. The [updated workflow](architecture/README.md) enables Linux peer reads even when an Apple runner is unavailable.
- [Experiments](EXPERIMENTS.md) · [Performance boundaries](PERFORMANCE.md) · [Prior work](LITERATURE.md) · [Provenance](PROVENANCE.md) · [Archive mapping](evidence/archive-map.tsv) · [Programme snapshots](evidence/components.tsv) · [Mac controls](history/README.md) · [Measurement adapter](measurement/HANDOFF.md)

**Phase 5 is blocked.** Start only a qualification design review. Require the [acceptance standard](../../../docs/ACCEPTANCE.md), a fresh Claude-controlled panel and reproducible independent results before selecting implementations.

# Source and evidence provenance

[Phase 4F overview](README.md) · [Candidate manifest](manifests/candidates.tsv) · [Benchmark manifest](manifests/benchmarks.tsv)

The new selector, opt-in wrapper and evaluation code were authored for this research under Apache-2.0. The design uses elementary histograms, modular residuals and exact local word comparisons. [Phase 4B](../phase4b/DESIGN.md) supplied the policy contract and prior measurements. Exposed context-model feedback influenced the optional text gate. Neither selector links a historical codec or a training runtime. This is a lineage record pending independent review.

The candidate manifest identifies selector files for each revision, offline drivers and principal in-tree oracle dependencies. Paths are repository-relative. Source commits identify the complete trees including transitive headers. SHA-256 values apply to the named file bytes at each listed commit. The P4B1 oracle uses the pinned frame, transform, KRANS, worker and CRC implementations. Its evidence table supplies case names. The input generators, public fixtures and archive origin are specified in [replay.py](replay.py). Generated noise uses SHAKE256. Digests establish test identity and never enter the runtime rule.

The benchmark manifest separates the selector freeze from the revision containing the completed driver's output. The driver column gives Python arguments relative to this folder. Zero workers denotes table reduction only. A verified frame counts a completed encode and exact restore. The two selector builds produce no frames. Earlier fits overlap, so counts across all entries are not independent observations. These are untimed source and output records. No timed binary provenance or release qualification is implied.

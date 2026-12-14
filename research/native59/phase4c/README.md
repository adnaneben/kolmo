# Phase 4C · transforms and entropy

**Carry the two-step inverse and the causal mixer into separate research comparisons.**
The inverse rejected all 81,924 noncanonical binary tuples in the exhaustive
test while restoring every canonical tuple. The mixer saved 68,752 bytes
across nine repository files against default codec 18, with one loss.
These results address different questions. The inverse preserves the P4B1
column. The mixer emits a private M4C1 frame and bypasses the transform.

| Decision | Reason | Evidence |
|---|---|---|
| Retain both inverse walks | The single step isolates the stricter endpoint check from the cost of building pair links. | [Transform checks](transform/README.md) |
| Keep forward refinement separate | Exact periods permit a much smaller suffix sort. Ordinary data can still incur a full refinement pass. | [Forward cases](transform/forward.csv) |
| Keep the mixer and backoff control in research | Both win some cells. The mixer has wider repository coverage and substantial serial work. | [Model results](model/README.md) |

[Design](DESIGN.md) · [Experiments](EXPERIMENTS.md) · [Performance](PERFORMANCE.md)
· [Regressions](REGRESSIONS.md) · [Provenance](PROVENANCE.md) · [Handoff](HANDOFF.md)

The [candidate manifest](candidates.csv) pins implementations and the
[benchmark manifest](benchmarks.csv) pins the recorded checks. All results
are untimed and exposed for development. No codec registration, release
decision or change to [acceptance](../../../docs/ACCEPTANCE.md) follows.

# Experiment sequence

[Phase 4F overview](README.md) · [Protocol](PROTOCOL.md) · [Benchmark manifest](manifests/benchmarks.tsv)

| Decision point | Evidence available | Interpretation |
|---|---|---|
| Initial fit | 18 exposed Phase 4B cases and seven controls | Retain the repeated-ramp loss. The early fit cannot support a transfer claim. |
| Expanded fit | Same inputs plus six controls | Test more dispersed windows and allow repeated smooth ramps. The panel changed, so use only matching inputs for a direct comparison. |
| Frozen v1 | 31 fit cases, then 20 separate development inputs | The final change affected only the optional model proposal for mixed.bin. No six-policy label changed. |
| Long-copy diagnostic | Three additional generated cases after the freeze | Compare equal halves, rotation and trailing bytes as different ways of placing repeated data. Preserve the failed raw choice. |
| V2 intervention | The same three cases after seeing the miss | Check the corrective mechanism by one selected encode per input. This is a regression replay with known labels. |

The offline evaluator obtains the choice before comparing encoded lengths. All six outputs are checked on both fit and transfer. [Strict and instrumented tests](evidence/check.log) separately check the selector's limits and repeatability. The [reproduction steps](README.md#reproduction) refer to the current tree. Historical attempts need the corresponding driver and selector from the evidence revision because the case generator expanded.

# Size and work assessment

[Phase 4F overview](README.md) · [Per-panel totals](README.md#results) · [Confidence and choice counts](evidence/summary.csv)

**The fitted savings did not transfer.** Compared with policy 4, all 20 transfer prices tied and therefore none paid back the selector's work through a reduction in bytes. Of 12 inputs with different available capped sizes, seven choices reached the minimum. Six-policy regret was 67,543 bytes on the 11 fixtures and 63,666 on the nine generated cases. Keep those denominators separate.

Confidence measures evidence for a heuristic. On transfer, low-confidence choices hit the minimum on nine of 11 cases, yet their two misses cost 115,127 bytes. Medium-confidence choices hit five of eight and missed by 16,082 bytes. The only high-confidence case was empty. These groups do not support calibrated probabilities.

The observed maximum number of sampled positions plus extra byte probes was 4,928 on fit, 4,800 on transfer and 4,992 on the later stress panel. The bound is 5,120. Costs after dispatch depend on the selected coder. V2 retains all sampling work and also pays the full policy-4 cost on diffuse inputs. A valid comparison must charge this work on incompressible inputs and verify the selected output. No latency, throughput, instruction, RSS or cross-platform estimate follows from these counts.

Here the common outer container is excluded and raw costs exactly the input length. Any benchmark that frames raw data or adds the optional model changes the price basis and oracle menu. Compare those arms within that benchmark.

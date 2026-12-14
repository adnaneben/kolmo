# Failure ledger

[Phase 4F overview](README.md) · [Fit rows](evidence/fit.csv) · [Transfer rows](evidence/transfer.csv)

**Loss against the fixed baseline.** The frozen selector stored the long-copy trailer raw. That decision added 1,045,500 bytes versus policy 4. All encodes still restored correctly. The [v1 diagnostic](evidence/stress.csv) and [v2 replay](evidence/safe.csv) retain the failure and correction separately. Keep this case when studying any future bypass. V2 can spend substantially more work even if the final outcome is raw.

**Opportunity missed at equal baseline size.** The five transfer misses below all tied policy 4. The gap measures extra bytes relative to the offline minimum. Ties for the best alternative are retained.

| Input | Selected policy | Best eligible policies | Gap, bytes |
|---|---:|---|---:|
| hybrid | 3 | 0 | 63,286 |
| values.f64 | 3 | 0, 1 | 51,841 |
| photo.pgm | 4 | 0, 1, 2, 3 | 11,410 |
| clip.y4m | 4 | 0, 1, 2 | 4,292 |
| plateaus | 4 | 0, 1 | 380 |

The earlier ramp regression was 212 bytes versus policy 4. It disappeared on the expanded fit. Three frozen fit misses remain against the oracle, led by the executable at 4,289 bytes. See [the complete comparison](README.md#results). None of the transfer cases is available for later unseen evaluation.

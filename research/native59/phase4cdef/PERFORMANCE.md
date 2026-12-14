# Measurement boundaries

| Dimension | Current evidence | Still required |
|---|---|---|
| Ratio | [All sizes](evidence/totals.csv) and [ten external and production controls](qualification/ANCHORS.md), exact restoration | New corpus controlled by Claude, matched services, all workload tiers and economic thresholds |
| Encode, decode and latency | No new timed measurements | Concurrent and isolated throughput, per-call latency and CPU, small streams, archives, random access and decision overhead |
| Memory | [Declared heap](evidence/capacity.csv) and [D traces](../phase4d/README.md). At the 128 MiB zero ceiling the 612 B frame requires 0 explicit encoder heap on the optimized preferred path. Caller input plus preferred output still occupy more than 256 MiB. | Resident peaks, runtime overhead, slabs, concurrent admissions, table-flag expansion, tight cap and nested cases |
| Thread scaling | Local equality T1/2/4/8/10/16. M4 remains serial. | Paired speed at each T, saturation, deployment constraints and thermal behaviour |
| Architecture | Native Apple arm64, translated SSE2, separate hosted workflow | Check actual execution of AVX families, native target cross-reads, production-grade hosts, energy and optional GPU |
| Determinism | All A=C=D and F=G frames identical. Local sanitizer peer matrix passed. | Reconfirm all hosted artifacts and an independent matrix for the exact proposed build |
| Independence | No production format registration. Inventory shows historical code and notices in packages. | Independent provenance and licensing review, final distributable audits, migration and removal proof |

Historical Phase 3 sizes were 496,895 versus 517,254 B over 30 development cases and 2,412,663 versus 2,723,202 B over nine frozen cases. These are separate size results. The [earlier N4 review](qualification/README.md) reports encode time 1.5–3.4× and decode time 2.4–5.1× codec 18 on tested real inputs. Prior striped decoding gained about 4.9× from T1 to T10 while still taking roughly 2.3–3.5× codec 18 time on that workload. Never transfer these figures to the new streams. The earlier unwrapped P4B1 was roughly 8.41% smaller on synthetic, 6.12% larger on repository and 6.71% larger on the archive. P4X1 A adds a header.

No comparative speed queue was created. The [measurement package](measurement/HANDOFF.md) covers fresh A/A, G and H experiments. Use separate and matched codec 18 and main controls. Require verified hashes, exact restores, shuffled interleaved pairs with rotation, five or more valid rounds, recorded seed, timestamps, load and median paired ratios. Apply all [Kolmo acceptance](../../../docs/ACCEPTANCE.md) conditions, including regressions, noisy cells and mode-specific budgets. Keep contaminated or missing results visible. Leave unresolved cells to Claude's scheduling decision.

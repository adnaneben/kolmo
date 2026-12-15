# Level 9 outcomes

**T is smaller on fit only. No design qualifies.** Fresh generated buffers at T1, equal 1 GiB system setting, 2n+4,096 output cap, default ordinary level 9. Each entry below is the sum of complete archives over one panel for one source. Lower is better. R0 totals equal R here. [Every cell](evidence/cases.csv) · [ratios, tails and reader coverage](evidence/summary.json) · [all adverse evidence](REGRESSIONS.md).

| Full system or diagnostic | Fit M | Fit R | Transfer M | Transfer R |
|---|---:|---:|---:|---:|
| Incumbent | 563,554 | 563,574 | 128,209 | 128,209 |
| P · independent B at the block slot, planner retained | 564,522 | 564,542 | 128,572 | 128,572 |
| Q · first gate with incumbent primitive | 678,315 | 678,335 | — | — |
| S · first gate with new primitives | 561,931 | 561,951 | — | — |
| Q2 · locked gate with incumbent primitive | 719,307 | 719,327 | 128,407 | 128,407 |
| **T · locked combined candidate** | **556,304** | **556,324** | **133,395** | **133,395** |
| Hindsight minimum over available private systems per file | 556,304 | 556,324 | 128,572 | 128,572 |

- Fit, 24 families and 2,346,739 raw bytes. T vs M is 0.987135, vs R and R0 0.987136. Eight wins, 13 ties, three losses. Equal-weight mean file ratio 0.971793. Largest improvement crossing −2,849. Worst gray +598. No 2% total gain. The older rule S lost on RGB16 and floats. The new rule selected the smallest available private system in every fit cell.
- Transfer, eight families and 667,221 raw bytes. T vs each is 1.040450. Four wins, two ties, two losses. Macro 1.073999. DNA −265 was best. Video +773 and pages +4,823 outweighed all gains. The fixed P control wins relative to T here but still loses 363 bytes to each incumbent. No pooled headline. [Post-test correction](after/PLAN.md) remains exploratory.
- A 2,000-resample family bootstrap with seed 43317 gives illustrative 2.5–97.5% ranges for T/M of 0.9691–0.9992 on fit and 0.9943–1.2017 on transfer. Families are small designed examples, not representative random samples. Selection bias affects fit. The intervals cannot establish a deployment guarantee.
- T/M invokes private compression 16 times on fit, charging 1,989,417 input bytes across all attempts. Ten top-level outputs use B/J/E (6/3/1). Transfer has seven calls, 598,313 attempted bytes, five top-level outputs (4/1/0). No primitive refusal among those T invocations. Other blocks use remaining stock routes, which can change under the new graph restrictions. Total calls minus top-level outputs is not a count of failures. Some inner calls can survive nesting.
- The old primitive behind Q2 declined on offset and triggered a full raw fallback. Q2 loses 155,753 on fit. This isolates an interaction. A routing rule for one candidate can be damaging for a different primitive.

## Direct controls on identical original input

All three standalone 18 controls agree on lengths on each matched group. External n, bare bodies only. These rows cannot be compared as complete archives. [Direct costs and hashes](evidence/primitive.jsonl) · [fit incumbents](evidence/controls-fit.jsonl) · [transfer incumbents](evidence/controls-transfer.jsonl).

| Primitive | Fit, 19 joint accepts | Transfer, eight accepts |
|---|---:|---:|
| 18 · M, R and R0 individually | 555,466 | 149,494 |
| B · rank/run | 580,274 | 152,494 |
| C · successor/rANS | 804,800 | 201,350 |
| D · causal nibble | 580,230 | 167,918 |
| E · bounded LZ | 559,279 | 173,633 |
| J · column innovations | 617,825 | 195,876 |

The first two raw lengths are unsupported by the direct 18 service. Offset, incompressible and deflate decline. No zero-byte wins. The direct LZ comparisons LM, HM and XM use KLZ 3, KLZH2 9 and KLZMA 8. The historical A, H and no-MIX readers on these same inputs total 746,390 / 719,088 / 746,390 on fit and 144,335 each on transfer. These include a private 20-byte header. No stock-equivalent claim for those amounts. The original H is a diagnostic, not T.

## Other evidence

722 incumbent and old-research rows, 184 direct new-prototype rows and 864 integrated rows give 1,770 comparisons. All 1,725 positive outputs restored exactly. The 45 unavailable or declined cells are retained. This count excludes separate lane experiments and additional negative tests. Portable and native comparisons only describe tested translation units on this one host. [Stock path and stream tests](path/README.md) add 153 independent readbacks. [Additional controls](a/BASELINES.md) include PDF and nested codec 58. [Qualification](QUALIFICATION.md) lists what remains open.

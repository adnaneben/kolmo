# Measured sizes and remaining performance questions

All Phase 4 results below are **untimed**. They measure complete research frames with a raw option. The common outer Kolmo wrapper is excluded on both sides. There is no production codec dispatch or new default.

## Compressed bytes

| Panel | Codec 18 | P3 adaptive | N4 sparse | Original matcher | Guarded | Two attempts | Two attempts vs codec 18 | W / L / T vs codec 18 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Synthetic development, 30 | 517,254 | 496,895 | 499,942 | 497,386 | 496,895 | **496,872** | −3.94% | 15 / 0 / 15 |
| Synthetic scale, 9 | 2,723,202 | 2,412,663 | 2,457,528 | 2,413,160 | 2,412,663 | **2,409,007** | −11.54% | 6 / 2 / 1 |
| Repository transfer, 12 | 292,779 | 298,061 | 320,594 | 298,061 | 298,061 | **296,198** | +1.17% | 5 / 6 / 1 |
| Model development, 9 | 4,273,136 | 4,994,265 | 4,286,501 | 4,529,111 | 4,529,111 | **4,286,501** | +0.31% | 1 / 8 / 0 |

The corresponding two-attempt totals before the external raw choice were 497,210, 2,409,031, 296,222 and 4,286,501 B. Its observed W/L/T counts against P3 were 1/0/29, 2/0/7, 4/0/8 and 6/0/3. The largest losses against codec 18 by panel were zero, 2,154 B on skew, 1,784 B on archivers.jsonl and 26,826 B on text8. The [regression record](REGRESSIONS.md) retains all losing inputs. The synthetic codec 18 baseline takes the best of five settings or raw. The other panels use the default reference or raw. Inputs overlap between panels and across nested size cuts.

[Integrated sparse](evidence/integrated.tsv) · [Original matcher](evidence/control.tsv) · [Guarded](evidence/guarded.tsv) · [Two attempts](evidence/compete.tsv)

### Interpreting the gains

- The two-attempt transfer improvement over Phase 3 was 1,863 B. The JSONL alone accounted for 488 B. The 8 MiB tar cut improved by 184,098 B to 332,675 B, still 4,225 B above codec 18. The gray image accounted for 465,154 B of the 707,764 B gain on the model panel.
- The guarded policy preserved Phase 3 sizes across the first 51 cases and gave the same image gain without a second sort. The sparse version did better on tar but much worse on CSV. The conservative control is the lower-risk baseline for timing. Size alone cannot establish a winner on the speed/memory frontier.
- With the sparse policy, independent 1 MiB entropy batches plus row samples cost 5,351 extra bytes across the nine model blocks (4,291,852 B total). T10 speed and end-to-end break-even remain unknown.
- Context on those same 27,872,862 raw bytes, compressing each input independently with Python's single-threaded standard-library wrappers and verifying every decode, was gzip 9 at 7,368,503 B, bzip2 9 at 5,510,043 B and XZ preset 6 at 5,021,896 B. Wrapper and method differences apply. These observations establish no external speed ranking.

## Timing evidence

The last completed native measurements belong to [Phase 3 §51](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7682720284). [Reduced rows](evidence/window1.tsv) contain 188 native medians paired with reference cells, including CPU, wall, RSS, A/A spread and load. Source SHA-256 is `fbaf1b78881d9275b09b6b32d5697a6374279b169792c28b800ca46d496bf80c`. All 1,566 applicable rows restored, with 18 NA. Tar 32 MiB inverse T1 was flagged for A/A spread. Sub-5-ms cells and random declines stay visible. §48 had 156 flagged baseline cells, §49 had 40/46 flagged and §50 still had 15/19 flagged. The §51 comparison used three rounds, below the five-round acceptance minimum.

Relative to codec 18, Phase 3 forward took 3.3–4.6× and inverse 6–13× the time. Common T1 pipelines needed 1.8–3.6× encode and 2.2–5.1× decode time. Sampled decode reached 7–13× at T4/T10 on large blocks. Encode RSS was 0.4–0.9×, with large decode RSS roughly equal. These ratios must not be carried over to N4.

For Phase 4, wall and CPU time, throughput, latency, instructions, paired RSS and per-level memory admission remain pending. The two-attempt design is expected to be expensive. Only a paired run can decide whether it belongs in any tier.

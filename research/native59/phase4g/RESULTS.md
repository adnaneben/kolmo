# Phase 4G results · 15 December 2026 Riyadh

**Keep Phase 5 at NO-GO.** The concrete advances are less requested model memory, fewer repeated coding attempts, an exact-write encoder, real admission checks and a verified recovery path. No 4G measurement of encode or decode speed, physical memory, latency, CPU, retired instructions or scaling was made. All cases here are exposed development controls. See [losses](REGRESSIONS.md), [reproduction](EXPERIMENTS.md) and [independent gates](QUALIFICATION.md).

## Before and after

| Lane | Reference → candidate | Interpretation |
|---|---|---|
| [H compact and sparse](h/README.md) | Largest MIX request 44,047,362 → 27,705,890 B (−37.1%). All eight frames total 299,681 → 299,681 B at T1. A and A2 each 298,902. Real main -9 298,102. | Retain for independent qualification as exact model alternatives. Both inherit H's 1,579 B loss to main. On the six codec 18 accepts, H 266,863 vs 268,122 bare. Exclude tiny and noise from that comparison. |
| H model work | For five T1 MIX decodes, scatter calls 10,214,627 → 6,345,091. Sparse dot products 42,804,256 → 31,389,312. | Promising but incomplete. 3,891,296 interval splits remain serial. New initialization, lookups and branches can cost more on some distributions. No SIMD or scaling credit. |
| [PDF](pdf/README.md) | Six repository files at the same cap, 472,949 B at -U, 286,438 at stock -Ue, 286,438 at fit. Every stock -Ue archive matched. | Promising on constructed contention only. The ordinary-to-rebuild saving belongs to Claude's integrated route. No incremental public improvement. |
| [KRANS](k/README.md) | Dirty unused suffixes 249/273 → 0/273. P4B1 skew 406,370 B unchanged with tracked encode heap 9,375,832 → 3,375,800 (earlier packed) → 0 B in the exact prototype. | Promising but incomplete. Preserves 8,173 normal outcomes but removes an allocation opportunity and replays the recurrence. Caller output and stack still cost memory. |
| KLZH2 | 31/38 destination requests elided at bound capacity. No peak or retained reduction. | Defer adoption until transient failure and buffer lifetime equivalence are settled. No speed verdict. |
| Integer KRC1 | 2,802,348 → 1,834,266 residual evaluations. 366,168 → 51,458 width prices. Full frames 216,513 → 216,513 B across nine generated panels. | Retain exact pruning for review. Byte-only widths cost 272,914 B. Local widths already existed. This is an experimental format control, separate from the production graph. |
| [KCOL](specialists/README.md) | 180 → 108 nested calls across 50 comparisons, omitting 64 duplicate successes and eight cap refusals. All 46 emitted frames matched and restored, four expected errors matched. | Retain for independent review. No size change. Six calls became three on the 65,535-byte pair but remained six at 65,536. The extra parse has an unknown net cost. |
| [Concurrent admission](memory/README.md) | Calculated schedules → synchronized live allocations. Ten pack/read/mixed jobs held 540,705,900 / 532,855,820 / 536,780,860 B of tracked requests. | Retain harness only. All ten granted at each exact bound, nine at one byte below. 34 injected refusals recovered. Stacks and allocator margins are model inputs. #150 remains open. |
| [Recovery](distribution/README.md) | Previously missing offline Rust consumer → 6/6 exact full and partial reads at T1/4/10. Mac wheel also 6/6. | Retain compatibility tests. Distribution blocked by derived code, omissions, unnecessary objects and missing final-artifact qualification. |

## PDF details

Each row is one complete archive at T1, 512 MiB, verified by the unchanged main reader. These generated inputs overlap. A scanner wrapper is not a full user document.

| Case | Stock -Ue | Earlier reserve | In-scan fit | With bounded diff proof | Declared decode need, stock → best |
|---|---:|---:|---:|---:|---:|
| Page and two attachments | 17,845 | 708 | 708 | 708 | 33,554,432 → 61,539,104 |
| AB wrapper | 17,483 | 401 | 401 | — | 33,554,432 → 61,539,104 |
| BA reversed | 402 | 402 | 402 | 402 | 61,539,104 unchanged |
| AC contention | 30,727 | 30,727 | 482 | 482 | 36,591,392 → 94,906,304 |
| Actual page with AC attachments | 31,110 | — | 792 | — | 36,591,392 → 94,906,304 |
| Sync flush | 16,384 | 437 | 16,384 | 437 | 33,554,432 → 73,182,784 |

The [other generated settings](pdf/evidence/settings.csv) include level-1 and level-9 Flate streams, fixed blocks and a reversed page. [At 256 MiB](pdf/evidence/caps.csv) both page and AC performed the swap but still fell back to ordinary archives. At 260 MiB the page kept the 708-byte result. A dash means that the corresponding full-frame comparison is absent here. Even a successful layout swap can add work for no final gain.

[Fit](pdf/evidence/anchors.csv) uses a verified replacement during the existing forward scan. AC now covers 162,040 stored bytes instead of first fit's 1,305 or reserve's zero. On the page it inflates 2,011,295 B instead of reserve's 4,022,590. [Proof](pdf/evidence/proof.csv) permits a bounded KReflate record where a setting alone cannot reproduce the stream. Sync flush now needs one forward scan instead of two and a 34-byte diff. The candidate can still need an extra census, temporary allocations, more inverse scratch and more work in the reader. Do not infer natural hit rate. The 315 [layout checks](pdf/evidence/layouts.csv) are a separate denominator. Reuse cut KReflate calls from 13 to one on a constructed repeated stream. It still failed to help the six public files.

## Unchanged historical decision

[§58](../phase4cdef/s58/README.md) remains 960 restorations on the original research comparison. [§59](../phase4cdef/matched/README.md) remains 1,140 checks on the matched comparison. The latter gave H 4,010,673 B vs main 3,969,369 B, and −17,305 B vs **bare** codec 18 on seven accepts only. H's JSONL and tar T1 decode times were 20.47× and 13.98× main with 3.48× and 1.70× peak RSS. No convincing scaling. These are the previous binaries and inputs. New development trials neither replace them nor qualify a different binary.

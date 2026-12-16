# Level-8 STORE eligibility audit

**The existing gate is reachable. The unchanged fallback did not pass the paid-win rule.** The new stock-only trace admitted two independent mechanism families and two controls. After the committed admission checkpoint, only those four rows exercised the exact previously locked S binaries. One counted family won. Phase 4I.5 stays on hold. [Preregistration](PLAN.md) · [Issue #57 claim](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7743185580) · [Admission checkpoint](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7743390235)

## Which STORE cases were reachable

Six of the 16 preregistered inputs ended at STORE in main at level 8. The remaining ten emitted coded stock frames. The observer retained 37 named wrapper, job and block predicate values per ordinary outer one-block condition, plus exact route, plan, body and modeled resource facts. Main and the observer emitted identical frames on all 16 cases. At the deliberately short memory cap, the encoder stopped before job assembly and the observer left both job and block stages unavailable. Resource tests recorded behind a blocked stage are hypothetical bounds only, without a candidate invocation. [Full predicate receipts](evidence/stock.jsonl) · [Admission calculation](evidence/stock-score.json)

| Stock STORE input | Disposition | Reason |
| --- | --- | --- |
| Paginated remap | Eligible | Full plain BWT declined. All fixed predicates passed. Counts toward the quorum. |
| Packed 12-bit samples | Eligible | Full plain BWT declined. All fixed predicates passed. Counts toward the quorum. |
| Digest control | Eligible | Full plain BWT declined. A control only. |
| 4,096-byte boundary | Eligible | Full plain BWT declined at the inclusive lower bound. A control only. |
| 4,095-byte boundary | Bypass | Below the size floor. |
| Gzip control | Bypass | Non-plain segment went to STORE without a full BWT call. |

The 65,535-byte witness was within the size window and BWT produced a coded frame. The 65,536-byte witness missed the upper bound and emitted a coded KLZMA frame. Both controls are retained. The new study can identify gates on the new inputs. It does not reconstruct the unrecorded predicate on the earlier couplets input.

## Paid outcome on the four admitted rows

Complete level-8 T1 archive bytes. Exact pinned main `8e2d1502` and actual RC `ab747ee3` tie at these four conditions. The current S is the earlier locked binary, with identical SHA-256 hashes for both clean and trace versions. [Build identities](evidence/builds.json) · [Candidate receipts](evidence/candidate.jsonl) · [Matched effects](evidence/candidate-score.json)

| Input | Each stock pin | S | Saving |
| --- | ---: | ---: | ---: |
| Paginated remap | 57,396 B | 50,327 B | 7,069 B (12.32%) |
| Packed 12-bit samples | 41,332 B | 41,332 B | 0 B |
| Digest control | 32,052 B | 32,052 B | 0 B |
| 4,096-byte boundary control | 4,148 B | 4,049 B | 99 B (2.39%) |
| **Total** | **134,928 B** | **127,760 B** | **7,168 B (5.31%)** |

The packed-sample and digest attempts declined within the fixed paid cap and preserved the exact STORE frames. The remap family supplied 98.62% of the savings. Removing it leaves only the boundary control's 99 B. That control was excluded from the quorum before exposure. The remap and boundary results reduced existing 7→8 inversions from 7,674 B to 605 B and from 132 B to 33 B respectively. Zero tested growth and zero new or worsened inversions. A full activation quorum was necessary to test the fallback. The outcome still misses the separate two-family paid-win requirement.

## Validation and scope

All 112 stock/observer cells restored through both stock readers. All 24 candidate cells restored through both stock readers and the candidate, with equal level-8 frames at T1/T4/T10 and across clean and traced builds. Three below-floor calls returned `KOLMO_ERR_MEMORY`. Every admitted candidate invocation agreed with the stock observer on source length, prior coding size, output cap and work estimate. On both candidate wins, the stock readers and S refused truncated, checksum-altered, short-output and short-memory controls. The conditional study consumed 24 candidate calls of its registered budget. The original source compiled with the two previously recorded Apple clang audio and graph warnings. Existing phase manifests and production code remain untouched. All evidence here is untimed, generated and limited to this buffer service.

Offline replay checks the prior binary lock, current admission digest, complete predicate ledger and both stages' decisions. It does not generate inputs or invoke an encoder. Run from the repository root.

```sh
python3 -B research/native59/phase4cdef/guard.py python3 -B research/native59/phase4i8eligibility/verify.py
```

Preserve the reachability result and the single-family size win as development evidence. The fixed fallback remains rejected for adoption. Claude retains exclusive timing and independent holdout custody. Phase 4I.5 has zero authorized invocations.

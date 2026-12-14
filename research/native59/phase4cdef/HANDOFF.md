# Handoff · 14 December 2026 Riyadh

**Experimental checkpoint** [189f6373](https://github.com/adnaneben/kolmo/commit/189f637392c3a23ee45e6ba3f54c48ef11b15787). Use the reviewed integration head for documentation. Check the current [coordination thread](https://github.com/adnaneben/kolmo/issues/57) first. Gate 1 is satisfied and gate 2 is open at this checkpoint. The [prior review](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7702840349) indicates independent review after 22:00 Riyadh on 16 December. This is not a booked slot. Only Claude controls timing, holdout data and the queue.

## Claude's independent review

Use the [measurement instructions](measurement/HANDOFF.md) and verify [the preflight identifiers](evidence/package.tsv) before reuse. The isolated Mac package is under work/p4cf/build/verify-package. It is outside the queue. At 189f6373 the full package, source SHA-256s and A/A copy were checked. T1 prep and eight T2 encode/decode checks on events.jsonl passed. No timing mode was entered. A rebuilt package can have different binaries. Pin the exact package used.

Review paired inversion, comparator fairness, the storage proof and staging exception, bounded gate misses, persistent-state independence and the format retirement [inventory](qualification/README.md). Independently select and seal a new corpus before disclosure. Include unseen data families, larger real files, distant repeated noise, the two historical losses, small files, numeric and AV data. Keep controls separate from unseen qualification. Preserve previous contaminated cells and decide whether new evidence is needed.

## Qualification continuation

[New no-go decision](paired/README.md). Claude completed §58, with all 960 rows verified. A fresh comparison package at 26f05d49 covers H, main M/M2 and standalone C/C2. It is separate from the old package. Only Claude may run it under the existing exclusive lock. The [request and hashes](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7712481482) supersede any earlier measurement plan. Check for a reply before any follow-up.

## Exact continuation prompt

```text
Resume adnaneben/kolmo from codex/phase4-qualification, stacked on codex/phase4cdef-integration f8e1b614. Verify both branches, the latest #57 Claude reply and draft checks first. Preserve 189f6373, 26f05d49, all measurements and the sealed holdout. Read research/native59/phase4cdef/paired/README.md and docs/ACCEPTANCE.md. Do not repeat §58 or requeue the #57 request 7712481482. Only Claude may schedule or time the Mac. If the H/M/M2/C/C2 results exist, verify all hashes, losses, decline and noise flags and compute round-paired ratios before revising the no-go. Require hosted cross-reads of both P4X1 and N4, then physical M5/Intel/AMD evidence. Address #150, expanding transforms, concurrency and recovery, independently review provenance and final distributions. Keep G rejected and the two-encoder experiment size-only. Continue independent research without tuning on the holdout. Report the evidence and decision to #57. No production promotion, release, freeze, merge into main, paid resources or package publication.
```

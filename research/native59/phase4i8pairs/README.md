# K4I8-PAIR-v1 · decision: `size_pass_only`

Bounded level-8 diagnostic authorised by the owner's brief (SHA-256 `3bf18b56d0b2d1bbd0baf29f6ddfbab4fcc79508affb4ba14a958ac8b2211e3a`). Untimed: the journals carry no timestamps. No product, routing, default, wire, registry, CI or release file is changed. This is a diagnostic, not a promotion, and nothing is merged or frozen.

- Registration `REGISTRATION.json` `3ffb9d5e09c9da8c4ed857ecdaa4004ef37b9d5fb69bb9d19a2d418be34849f3` (commit 34af055f).
- Admission `ADMISSION.json` `c7319d37e75ae4681afe564e0de7a2f02c6cf8651ac00d44409e75c87c3671b7` (commit 71db1430).
- Inputs: `evidence/input-manifest.json` `e30d33fb8f493425d9080c02ebea962ca6a092ed5adc33dc3df5c6995afe9331`. The realization is valid on the single generation pass, with 45 of 45 pair checks passing.
- Library identities: all seven equal the brief, so no rebuild was needed (`LIBRARY-IDENTITIES.txt`).

## Calls (all through `phase4i8store/guarded.py`, no retry)

| Stage | Encodes | Decoder entries | Token reads | Cells without a result |
|---|---:|---:|---:|---:|
| A (stock) | 45 | 84 | 0 | 0 |
| B (candidate) | 18 | 126 | 2 | 0 |
| Total (ceiling) | 63 (81) | 210 (408) | 2 (6) | 0 |

## Results

**Admission.** P_T, P_C and H_T are eligible, and both primary families (P and H) qualify. H_C, J_T and J_C are compressed by stock at level 8, so they were not admitted. H_C's predicted STORE was falsified.

**Payment.** The figures below hold against both pins, M and R:

| Row | Stock L8 | Candidate L8 | Change | Within the interval |
|---|---:|---:|---:|---|
| P_T | 49,204 | 43,784 | -5,420 (-11.0%) | yes |
| H_T | 49,204 | 43,844 | -5,360 (-10.9%) | yes |
| P_C | 49,204 | 49,204 | +0 (-0.0%) | declined (interval empty) |

**Totals.**
- Primaries: 98,408 → 87,628 B (−10.95%).
- All admitted rows: 147,612 → 136,832 B (−7.30%), so the 10% ambition on all admitted rows is not met.
- Wins, ties and losses: 2, 1, 0. No row grew against either pin.

**Level order (L7, L8, L9).** The candidate removes most of the stock 7→8 inversion and creates no new 7→8 or 8→9 inversion:

| Row | Stock | Candidate | 7→8 inversion |
|---|---|---|---|
| P_T | [43288, 49204, 43784] | [43288, 43784, 43784] | 5,916 → 496 B |
| H_T | [43333, 49204, 43844] | [43333, 43844, 43844] | 5,871 → 511 B |

**Safety and parity.**
- Every S frame restores exactly through all readers.
- All 72 negative probes (checksum, truncation, short output, short memory) are refused.
- S-clean and S-trace agree at T1, T4 and T10, as do the team sizes.
- There are no defects, halts or harness problems.

**Causal readout.**
- **P pair: observed and positive against both pins.**
  - The treatment was paid 5,420 B and the control declined (paired effect 5,420 B).
  - The control's exposure is 1 B, under 10% of the treatment's 6,144 B.
  - The treatment's token witness is material: coverage 100%, credit 6,006 B (threshold 985 B).
- **H pair: censored**, because the partner H_C was not admitted.
  - H_T was paid 5,360 B.
  - Its witness is material: coverage 100%, credit 5,941 B, with 110 distance-3 copy tokens over 6,112 B.
  - The H paired effect is unknown.
- The plan requires both primary pairs observed for `positive_diagnostic_for_owner_review`. The registered decision is therefore `size_pass_only`.
- Matched synthetic order gives no mediation and no historical parser proof.

## Omissions and disclosures

- **Evidence-file move.** `LIBRARY-IDENTITIES.txt` was first committed as `evidence/library-identities.txt` (82925051). The verifier allows only listed evidence names, so the file was moved here in the closeout commit. Its content is unchanged and the admission's evidence map does not include it.
- **Unguarded text edit.** During the harness preparation, one unguarded Python text-edit helper was used to edit `audit.py`'s text. It made no experimental invocation.
- **Unchecked limits.** crc32c is an observation only. The per-permit 6e cap is checked in `verify.py` and the score only.
- **Scratch bytes are not committed.** Raw inputs, frames and token details stay in private scratch. Their digests are in the receipts.

Verify: `guarded.py python3 -B research/native59/phase4i8pairs/verify.py` prints VERIFIED from the committed files alone.

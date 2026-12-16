# B • two-byte offers on E4h1

Development only, exposed. Baseline E0 is the original Phase 4H E at
65e0ca3e4dc2e60940df617b201f1fa4629c13d2. E1 adds the nearest previous
equal pair at distance 1..65,535. E2 prices up to eight most recent
equal pairs within the same limit, including those consumed by existing
offers in its depth budget. Keep E's original probes and ties first,
then prefer the nearest equally priced additional offer. Apply both
passes, including at the last possible pair start. No wire, decoder,
mode, book, far-probe or long-jump changes. No portfolio.

**Stop rule.** Evaluate once at depths 0, 1 and 8, with the fixed
generators below. Report every direction of change and declines at
raw size. No retuning depths, selecting data, accepting by oracle or
adding arms after seeing results. Fail closed on any oracle inequality,
accounting, sanitizer, determinism or reconstruction error. Document
and fix any implementation or test defect before repeating the same
design. No private, frozen, timing, holdout or route evidence.

- Small oracle words are all ternary words of lengths 3..7 containing
  all three symbols plus 160 seeded words of length 12..19 over 2..5
  symbols and 24 of length 32..40 over 5..7. Include the historical
  15-byte witness separately. Use the exact generators in cases.py.
- Frozen objectives are fixed, common E0 pilot and a legal sparse
  distance book favoring larger classes. Independently check each C
  path. Solve all edges, then allow nonrepeat length-two edges lacking
  a matching third byte only at equal-pair ranks up to 0, 1 or 8.
  For each objective verify exact <= restricted <= associated C cost.
  Compare the reduction in missing-edge lower bound with actual regret.
  This is a prefix-code objective before final refit and padding.
- The six payload cells in cases.py exercise disrupted pairs, a small
  alphabet, records, incompressible bytes, cross-epoch matches, and
  boundary starts with a two-byte tail. Require E0 C and scalar readers,
  exact additive ledgers, SHA-256, deterministic re-encode, exact and
  one-short capacities, and unchanged output on decline. Separately
  test index entries and chains against exact predecessors around epoch,
  ring, max-distance, overlap and final-pair boundaries.
- Run the original Phase 4H E sanitizer harness with the new source for
  both depths. Include the index boundary check under sanitizers.

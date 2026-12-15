# E4h1 development screen

Research goal from Phase 4H is 2% fewer **complete** bytes at -9 against M
and R, with encode, decode, peak footprint and latency gains. This screen
can reject mechanisms on primitive bytes only. It can neither certify a
codec nor spend the same measurement twice.

Fixed after C/Python smoke, before the following development wave. All
examples are generated and exposed. Never use them as transfer data.

* Default E4h1 at a04d912bf5dd028284a40f79c0354339ee4baae6.
* Three isolated removals, each on identical bytes. H4E_LOCAL removes
  sparse probes, H4E_PLAIN suppresses residual choices, H4E_ONCE stops at
  the first parse. Include H4E_ONCE + H4E_PLAIN as the one interaction.
  No choosing per input. Keep positive and negative cells. Against a
  decline use stored size n, without a private envelope, and explicitly
  report decline. No production fallback. A feature with no helped
  case is a deletion candidate. If both wins and losses exist, report
  them before any new decision.
* Seed 0xe40a. S0 empty, tiny and boundary runs. S1 synthetic records,
  drift, structured arithmetic, a stride of four, mixed, skew, matching
  prefixes, periodic and uniform bytes. Two S1 copies of random bytes
  across the ring with awkward offsets and trailers, one sparse lookup
  stressor with only altered spans. Cap at 24 inputs, 512 KiB each.
  One release build and one portable reader check. No speed collection.
* Verify all binary words of lengths 1 through 10 and 128 seeded binary
  words of lengths 11 through 16 against an unpruned shortest path using
  the same fixed and pilot prices. Keep all regrets and worst witness.
  These are bit objectives before codebook refit and byte rounding.
* Exercise capacities, truncation, same-cap retry, deterministic calls,
  malformed input, allocation faults, independent reader agreement and
  ASan/UBSan. Input + C output + reference hashes and billed bits for
  each accepted development cell. No timing, no external data.
* Keep the default fixed for the lead's comparisons. If a removal helps,
  record the next bounded test. No automatic switch.

This local screen is separate from common native controls, route or product
evaluation. None of the historical panels or packages are inputs.

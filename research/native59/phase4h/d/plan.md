# D development plan before observing trial sizes

Use 0d80020e as the research parent. All input families are new, generated,
exposed development data. Target at least 2% fewer complete level-9 bytes than
each product comparator, better encode, decode and end-to-end performance beyond
paired noise and no more peak or scaling loss. The D-only wave measures
primitive feasibility and failure cases. It cannot establish those targets.

* Fixed wave with seed 0x4d0e and eight inputs up to 32 KiB each. Include
  record text, tar, duplicated noise with trailer, padding, drift, nonstationary
  record widths, abrupt text-to-binary and stationary noise. No size-based tuning.
  Smoke, boundary, mutation and sanitizer checks use separate data. Additional
  transfer families belong to the common integration study.
* Force MIX independent of routing. Compare H, compact, sparse, ten single-bank
  omissions, consecutive-order pair omissions (0/1, 1/2, 2/3, 3/4, 4/5),
  semantic pairs (6/7 and 8/9), one prespecified fixed subset (0,1,2,4)
  and backoff. Keep the match feature except in backoff. Compare stored bytes
  including raw fallback and record work. Never select a winner on ties caused
  by raw fallback.
* D replaces bitwise mixing with suffix prediction and hierarchical nibble
  counts. Reference choice updates histograms only on literal events. Compare
  against always updating, delaying histogram updates by eight bytes, reduced
  counters and no prediction. Count entropy decisions, observed probabilities,
  costs and all losses. Compare state transitions at encode/decode and plain
  bytes against the study build. Reject size-only findings as evidence of speed.
* Do not search a product of these variants or fit a router. Stop after this
  wave if heterogeneous input defeats any blanket replacement. Report
  counterexamples and keep D for integration falsification. Disjoint common
  controls, stronger alternatives and the full decision are owned by the lead.

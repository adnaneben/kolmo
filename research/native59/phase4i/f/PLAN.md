# F · admission, lifetime and buffer contracts

Exposed development only. Use [vectors.h](vectors.h) in order, repeated
across workers 0 through T−1. The first two lengths straddle the level 1
short hash eligibility limit. Grow both fast slots at level 2. Add lazy
state at level 5. Include a short rANS scratch fallback, revisit fast
state and feed unstructured bytes between two identical lazy calls.

Freeze these tests before measuring. Compare stock KLZH2 outputs including
declines against the 4G exact path. Check complete byte identity and stock
restoration on every success. Check KRANS ranges separately with adjacent
buffers and one-byte overlaps in both orders, immutable sources, exact and
one-short capacities. Hold real worker allocations at a barrier. Compare
retained TLS against explicit trim between jobs at 1, 2, 4 and 10 outside
workers. Exercise a one-byte-short aggregate reservation and same-cap
retry after peers finish where at least one job fits. Include caller and
stack reservations and report model exclusions.

Repeat at two workers with one allocation failure in worker zero per
run, enumerating each request of the ordinary retained sequence once.
Keep the peer active. Record changed outcomes, fallback and recovery.
Stop after this fixed matrix and repeat for sanitizer verification as
available. Keep all declines and failed checks. No seed, threshold,
capacity or level search. Reject on any unexplained byte difference,
budget violation, write outside contract, missed cleanup or race. This
exercise cannot close #150 or change shipping declarations.

# Sampled native KBWT inverse

This experiment parallelises the stable-sort inverse permutation in the Phase 2 compact inverse. It uses the existing Kolmo crew. No timing evidence or production format decision is implied.

## Sampling convention

For a block of length n ≤ 2²⁷ and a positive power-of-two step s, keep the one-based rank of suffix j·s in rows[j] for j·s < n. The primary is rows[0]. Rank 0 denotes the omitted terminal suffix at offset n. For n = 0 there are no samples. The default step starts at 4,096 and doubles until ceil(n/s) ≤ 64. A caller can supply another power of two up to 2²⁷ if the count is ≤ 256. The step and samples depend only on the input and policy, independently of the number of workers. A production representation would need to specify the step policy, lengths, byte order and integrity.

The standalone encoder samples an already sorted, trusted SA with one sequential pass and only O(ceil(n/s)) writes. This costs 4n additional bytes read. A sorter with a final induction pass could gather these samples at final rank assignment instead. Never record provisional placements.

## Parallel construction and traversal

1. Divide the compact BWT column by contiguous index ranges. Each worker counts the bytes in its own slice. A barrier publishes those histograms.
2. A single worker converts counts to exclusive offsets in (symbol, worker) order and saves each symbol's cumulative end. A second barrier publishes the offsets.
3. Workers scan their ranges forward, incrementing their private cursor for each symbol. The cursors describe disjoint ranges whose union covers the n ranks. Thus the scatter is stable and independent of partitioning. Each entry stores the original compact column position i and the symbol or its prefix. A final barrier makes all links visible and ends every column read before in-place output begins.
4. Worker t follows chains j = t modulo the actual crew size. Groups of four full chains advance together to expose independent loads. Remainders use one chain each. Output slices are disjoint. Each worker writes its own status and can stop after the final barrier. The caller checks all statuses after the crew joins.

At n ≤ 2²⁴ each entry packs i and the symbol in 24 + 8 bits. Above that limit use 27 + 5 bits. A rank r belongs to the first symbol whose inclusive end is at least r. Its saved high five bits restrict the search to eight symbols. Three comparisons recover its low three bits, including when empty buckets produce equal cumulative ends.

## Why checking endpoints suffices

For every column and every in-range primary p, stable sorting yields a bijection from ranks 1..n to compact positions i = 0..n−1. Unskipping the omitted row maps i to i + [i ≥ p]. Their composition is an injection onto {0,..,n} excluding p. This is the successor function, with rank 0 terminal. Starting from p, a first repeated positive rank is impossible. If it were p it would have an incoming edge. Otherwise injectivity would make its two immediate predecessors equal, contradicting the first repetition.

On a valid transform, stable ordering of equal leading symbols puts their suffix tails in the same order, so each successor advances the source offset by one. In the other direction, all chain starts are validated in 1..n. The decoder rejects a zero rank before any needed access. Every chain must reach the supplied next start after its exact slice length, except the last which must end at zero. Concatenation therefore gives a walk from p through n positive ranks, necessarily distinct by the injection argument. No disjoint cycle, duplicate sample, short chain or incorrect interior rank can pass. No visited bitmap is required. A different primary and matching samples may describe a different valid input. The outer integrity check is still necessary.

## Bounds and qualification

- For positive n, caller-owned scratch is exactly 4n + 1,024·(1 + min(requested workers,16)) bytes reserved, independent of content. The actual crew can be smaller. At n = 128 MiB and T16 this reserves 512 MiB + 17 KiB. Add 256 bytes of default samples (252 incremental over storing primary only), at most 1 KiB under alternate policies. Empty blocks reserve zero. No internal allocations.
- Add the column and destination (n bytes if in place, 2n if disjoint), fixed stack state and the existing crew's memory separately. The API requires disjoint sample and work storage even when the column and output coincide.
- Each decode executes two sequential column passes, one O(256·T) prefix computation and at most n successor loads. No data-dependent retries. The cache cost of scatter, worker barriers and four interleaved chains remains to be measured.

Run from this directory outside reserved timing windows.

```sh
./check.sh
TSAN=1 ./check.sh --parallel
./check.sh --parallel --large
```

The default T1 check tests 109,824 tuples by exhaustively comparing every binary column of length 1..5 at steps 1, 2, 4, 8 and every legal in-range tuple against a pairwise suffix-order oracle. It also checks disjoint and in-place output, invalid arguments, mismatched samples, 256 chains, partial slices and grouped traversals. The second build forces wide packing at all lengths under ASan and UBSan. The parallel option requests T1 through T16 with an actual 16-member crew. The large option exercises a known single-symbol inverse at 16 MiB + 1 and exactly 128 MiB in the optimized build only.

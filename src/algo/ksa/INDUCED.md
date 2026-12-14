# KSA induced ordering

This scalar prototype implements the SA-IS idea of Nong, Zhang and Chan. The implementation uses the suffix array (SA) for both the reduced text and its order. All indices below are zero-based.

## Ordering invariant

An implicit terminator sorts before every byte, even zero. We leave its row out of the SA and directly induce its predecessor (the last real suffix) at the head of its bucket. With equal initial symbols, L suffixes precede S suffixes because their first different symbol after the initial run is smaller, versus larger for S. A turn is the first S after an L.

1. Seed turns at their symbol bucket tails. Scan forwards placing L predecessors at heads and backwards placing S predecessors at tails. Each placed suffix is on the unscanned side of its source in its pass. For unequal leading symbols this follows from bucket order, and for equal symbols from L growing rightwards and S growing leftwards. L predecessors of S suffixes occur only before turns. Thus the L seeds suffice even before the other S suffixes have been placed. The S sweep fills all S slots, replacing the temporary seeds. Empty and zero entries have no predecessor.
2. The first sweep sorts turn substrings through the next turn. Induction propagates the order of the following symbols within each run of types. At the next turn, seeding orders by initial symbol only, so equal turn substrings can still be tied. Compare adjacent substrings by symbol and type through their next turn inclusively. A terminal substring reaching the omitted terminator is unique. Equal names mean that comparing suffixes must continue at the next turn.
3. Sort the sequence of names recursively only if there are ties. Replace sorted name offsets with their corresponding original turn offsets. A second induction from these fully ordered turn suffixes therefore yields the entire suffix order. With no turns the first sweep suffices.

## Address and storage invariants

- For a text of length N, turns lie in [1,N−2] and are separated by at least two. Their count m obeys 2m < N. The first m SA slots hold the ordered turns. The sparse name slot for turn x is m + floor(x/2), unique and within the following floor(N/2) slots.
- Pack occupied sparse slots right to left into the last m words. If the current source is at s and r occupied slots remain **after** it, its target N−1−r is at least s. This cannot overwrite an unread slot. The recursive SA occupies the first m words, disjoint from its text. The parent rebuilds its types on return.
- A class starting at sorted rank i gets name 2i if unique or 2i+1 if repeated. These names preserve ordering. A singleton can be written directly to slot i. Repeated classes require head or tail cursors, indexed by floor(i/2). Their starts differ by at least two and i ≤ m−2, so floor(m/2) counters suffice. Every reduced level therefore fits floor(n/4) counters for original length n. The raw root alphabet uses 256.
- Redistribute sorted turns from right to left. For a symbol bucket with exclusive end e and t turns, the destinations start at e−t, which is at least the number of turns with smaller symbols. Each destination is therefore at or above its compact source index. Earlier turns remain intact.
- For n ≥ 2, the work area uses 4 max(256, floor(n/4)) + ceil(n/8) bytes, shared by all levels. Add exactly 4n bytes for the output. Input, allocator overhead, caller alignment and scalar call stack are separate. Each level halves length or better. At most 31 levels are possible given the signed 32-bit length cap. Lengths zero and one bypass the arena. The size query also rejects an unaddressable SA on smaller platforms.
- Every sweep is linear. Adjacent naming comparisons visit each interval at most twice, including its endpoint. Geometric shrinkage bounds the sum of work by O(n).

## Optional large-case check

Run from this directory outside reserved timing windows. The optional argument is the input length in bytes. The checker frees the sort workspace before constructing inverse ranks. It verifies the permutation and strictly increasing adjacent pairs of initial symbol and successor rank, assigning the terminal successor rank zero. These conditions determine the suffix order by induction on the remaining length.

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror ksa.c verify_order.c -o /tmp/ksa-order
/tmp/ksa-order 1048577
```

# In-place suffix-group refinement

This alternate scalar sorter implements prefix doubling with suffix groups, as in the general approach of Larsson and Sadakane. It keeps only the current inverse ranks and the suffix offsets. The initial byte buckets have rank byte + 1, leaving zero for an absent second half.

Given an order by h-byte prefixes, each tie group is sorted by the rank at offset h. Iterative heap sort bounds the worst case independently of the input distribution. Ordered groups bypass the heap. A high bit in each offset marks a new pair of ranks. Marking runs backwards inside each finished group, so no marked offset is used as an index. Only after all groups finish do we overwrite the old ranks and clear every high bit. The resulting order is by 2h-byte prefixes. Once the prefix spans the text all suffixes differ.

The number of rounds is at most ceil(log2 n), bounded by 31. For group lengths g the sum of g log g is at most n log n each round. Worst case work is O(n log² n). There is no recursion or internal allocation. For n ≥ 2, the scratch is 4n bytes, plus 4n for output and a fixed 1 KiB histogram on the stack. This is 1 GiB of arrays at 128 MiB input. The induced sorter uses less space. Retain this alternative as a bounded comparison until benchmarking establishes any useful routing conditions.

Standalone verification from this directory, outside reserved timing windows

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror test.c refine.c ../ksa.c -o /tmp/ksa-refine
/tmp/ksa-refine
```

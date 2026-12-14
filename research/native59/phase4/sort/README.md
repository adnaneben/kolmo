# Forward KBWT experiment

Use [sort.c](sort.c) in place of `phase3/sort/sort.c` in a research build. Both translation units implement the same [API](../../phase3/sort/sort.h). The [Phase 3 reference](../../phase3/sort/sort.c) remains frozen. There are no changes to production code, frame layout, sample spacing or planner estimates.

## Why this path

All five paired forward cells in [the Phase 3 report](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7682720284) were usable. Native/reference elapsed ratios at 32 MiB were 4.62 on text, 3.25 on tar and 3.68 on binary. At 128 MiB they were 4.33 on text and 3.90 on tar. Native peak RSS was 1.01–1.02 times the reference. I prioritised fewer dependent memory accesses and repeated scans within the existing capacity.

A separate suffix-doubling sort gives a useful independent oracle. Materialising a second n-word rank vector would add 512 MiB at the cap, and a full radix pass per doubling has an O(n log n) worst case. This experiment instead keeps linear induced sorting and direct BWT emission. It is scalar, with no worker launch. Adjacent buckets can depend on one another within a single sweep. Parallel placement needs a separate ordering argument and new paired data.

## Implementation and proof

1. **Predecessor direction** (`92268e64`). Each suffix-array word carries an offset and flags. A seed is an S suffix preceded by L, so a seed induces its left neighbour. When placing an L suffix at i, the predecessor is S if its symbol is strictly smaller. When placing an S suffix, equality propagates S and a strictly larger predecessor marks a turn at i. Index zero has no predecessor. Zero can also stand for an empty slot in the forward scan. The reverse scan fills all S slots, replacing initial seeds before visiting them, by the [existing ordering invariant](../../../../src/algo/ksa/INDUCED.md). The flags remove random accesses to the type bitset during both induction passes. Reading the neighbouring symbol at placement costs an additional adjacent access. With two high flag bits available, every offset below 2^27 is representable.
2. **Compaction and naming**. The first reverse induction writes turns at the end of the array. At row j the number of turns seen cannot exceed n−j, so this never destroys an unread row. Let m be the turn count. Since 2m < n, the final m words are disjoint from the first floor(n/2) words. Distinct turns differ by at least two. Their sparse slots at floor(i/2) are unique. Each slot records the length through the next turn, inclusive. The terminal interval has a special length and is unique. Other intervals are equal exactly when their lengths and symbols match. Their final type is S, fixing all preceding types by backwards induction. Each comparison consumes at most the compared interval's length. The total length including shared endpoints is O(n).
3. **Reduced cursors** (`7a958e81`). The reduced symbol of a class with first rank r and cardinality c is `(r << 6) | min(c−1,63)`. Ranks preserve lexical order. Since m ≤ 2^26−1, r ≤ 2^26−2 and no valid symbol equals UINT32_MAX. Singletons map directly to r. Each repeated class uses column word floor(r/2). If c ≥ 64 its next word stores the true count. These words are disjoint because the next class starts at or after r+c. Together they require at most floor(m/2) words. The low two bits of each cursor distinguish empty, seed, forward and backward phases. Each phase starts the cursor at the head or exclusive tail on first touch. Cursors are cleared before induction and again after recursive work can overwrite them. Loads and stores use memcpy for arbitrary column alignment.
4. **Turn recovery** (`25bf3508`). Bit i denotes a turn at i+1. A child of length m may borrow ceil(m/8) bytes after byte offset 2m of the parent's column prefix if the entire region fits. Its own cursor space ends at or before offset 2m. Descendants borrow only within their immediate parent's prefix, or overwrite its bitset. If there is insufficient room, the child overwrites this level's bitset and a single right-to-left input scan reconstructs the parent turn positions. Both paths yield the same ordinal map.
5. **Final sweep**. Identical SA order gives the original one-based primary, compact column and sampled ranks. The reverse sweep emits at j before seeing suffix zero and at j+1 afterwards. The final input byte belongs at column offset zero. Sampling is independent of the compressed representation.

Work stays O(n) across geometrically shrinking levels. The exact arena is unchanged at 4n + ceil(n/8) bytes for 2 ≤ n ≤ 2^27, zero for smaller inputs. At 128 MiB this is 528 MiB plus 128 MiB for the compact column. Input, two 256-word tables and O(log n) scalar stack are separate. No second SA or per-thread allocation is introduced.

## Evidence and limitations

Run `./check.sh` from this directory outside the exclusive Mac queue. It exits 75 if an active window is observed. Compare its stdout to [counts.tsv](counts.tsv). The short `./check.sh --tiny` runs only the small oracle suite.

On the local Mac, both the optimised and ASan+UBSan builds passed all 29,721 inherited radix-doubling plus KBWT oracle, sample and recovery cases. Both also passed all 3,609 [direct comparisons](differential.c) against the original Phase 3 sampled implementation. These cover empty inputs, arbitrary legal strides, every length through 204, generated cases through 8,192 bytes and nine 1,048,577-byte inputs. Workspace queries, guards, unaligned columns and every sample agreed. There were no observed test failures.

The counters use the observed reduction hierarchy and the loop bounds of each implementation. They count only reduced symbol visits during cursor reset. For a level of length k, Phase 3 scans 5k symbols for zero turns and 10k otherwise. Phase 4 scans no symbols at reset unless a class has at least 64 entries. In that case it scans k symbols once if the level has at most one turn and twice otherwise. Each preparation clears 4 floor(k/2) bytes. These are algorithmic counts, excluding lazy slot accesses and all other work. The instrumented and sanitised tables agree.

| Nine large generated inputs together | Count |
|---|---:|
| Phase 3 reduced symbol visits for reset | 28,607,265 |
| Phase 4 reduced symbol visits for reset | 4,599,245 |
| Phase 4 cursor bytes cleared | 11,442,880 |

The 83.92% reduction applies only to reset visits. Hidden costs include cursor phase tests, length indexing, extra adjacent symbol reads, branch prediction and cache pressure. A speedup has yet to be demonstrated. Families 0–8 in the TSV are pseudorandom bytes, a four-symbol alphabet, dense turns with random peaks, runs of length 53, an 11-byte period, sparse random bytes, a six-byte period, a 255-byte ramp and alternating zero/one. The generated cases are development diagnostics. No holdout tuning, timed run or release qualification occurred.

The next paired test should compare the same prepared forward inputs at T1 against frozen Phase 3 and codec 18, recording the complete column and sample hashes, wall, CPU, peak RSS, load and A/A spread. Retain every failure. The intermediate commits above allow ablation if the final candidate regresses.

## Provenance

The design builds on Kolmo's own Phase 3 forward implementation at `aca0c1a3` and the SA-IS principle of Nong, Zhang and Chan. This branch uses the original Kolmo ABI, validation suite and direct emission convention. The direction flags, sparse length comparison, phase-tagged cursors, column-prefix reuse and differential harness were developed here. No third-party sorter source, constants or tables were used to develop these changes. The earlier project's exposure disclosures still apply. This is a research record, with independent licensing review outstanding.

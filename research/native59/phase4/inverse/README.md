# Phase 4 sampled inverse candidates

Both inverse experiments consume the original compact Phase 3 column and row list. They change neither bytes nor sample placement. There is no new input-dependent model or corpus selection rule. Both are research candidates pending independent timing.

## Motivation and baseline

The overnight Phase 3 window measured 128 MiB text inverse wall times of 4.153/2.228/1.328 s at T1/4/10, versus 0.4258/0.1745/0.1255 s for the reference. The 32 MiB tar T1 inverse comparison exceeded the A/A limit. See [verdict §51](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7682720284). No result for either new inverse is implied.

Phase 3 scatters the position of each byte to a stable ordered slot and reconstructs forward from that permutation. The primary-index correction is on every dependent transition. Large inputs also need three cumulative-boundary comparisons to extract a byte, and workers with one to three remaining chains finish those serially. At 64 samples and T10, for example, each Phase 3 worker gets four interleaved chains and a tail of two or three individual chains. Both candidates below instead reconstruct each sampled slice backwards. The aim is to shorten the dependent load path without speculative reads outside the block.

## One-symbol cyclic LF map

Include `inverse.h`, compile `inverse.c`, and link the existing Phase 3 chains and Kolmo crew objects. Use `p4_chain_inverse` and `p4_chain_bytes` in the caller. These are drop-in replacements for the Phase 3 functions of the same suffix. For a build-only ablation, apply `-Dp3_chain_inverse=p4_chain_inverse -Dp3_chain_bytes=p4_chain_bytes` to the calling translation unit alone.

Let p be the one-based primary and root = p−1. Use zero-based nonterminal ranks. Position 0 of the compact column is the character preceding the terminal. Put that transition in the otherwise empty primary slot, closing the path to a cycle. For each compact position i in ascending order:

- x = root if i = 0, i−1 if 0 < i < p, otherwise i.
- c = column[i]. Let y be the total count of bytes below c, plus the number of earlier occurrences of c.
- Store F(x) = y and enough bits of c at link[x].

Both the x sequence and the y sequence are permutations of 0..n−1. The scatter becomes two contiguous destination intervals plus one special slot. Each decode step masks off the rank for its next load. Up to 2²⁴ bytes a full symbol occupies the upper byte. Above that, each group of ranks has a hint giving the symbol at the group's start. Store c modulo 32, reconstruct the smallest integer at least the hint having this residue, and advance by 32 while y is beyond that symbol's end. The true symbol is always in the candidates, so the loop is bounded by eight candidates even with empty buckets. Each worker uses its expired count array for up to 1,024 hints.

Divide the output by contiguous groups of sampled intervals. Each worker walks a balanced group of one to eight independent positions simultaneously, with no serial remainder except a single-chain group or the short tail alignment. For unequal lengths, process the extra bytes on the full slices before including the last slice. Pointer state stays local during each wave. Each worker counts visits to the root among destinations and verifies all interval endpoints.

The workspace is identical to Phase 3. At n>0 and t = min(requested workers, 16), it takes 4n + 1,024(t+1) bytes. The crew, stacks, caller buffers and allocator overhead must be accounted for separately. Runtime is O(n + 256t + 1024t) with at most n dependent lookups overall. Worst-case partial strides can reduce interleaving.

## Two-symbol LF map

Include `pair.h`, add `pair.c` to the preceding build and call `p4_pair_bytes` before `p4_pair_inverse`. The larger bound makes this a separate comparison. It is never substituted under the Phase 3 allocation. Blocks shorter than two bytes and step 1 use the single-symbol algorithm.

For x as above, set y=F(x) and z=F(y). We want one direct edge x to z, carrying the symbol pair (b,c) to write in forward output order. The first encountered symbol c is at the end of that pair. For y other than root the second symbol b is column[y + (y < root)]. Every y with the same c is visited in ascending y order as i increases. Within any fixed (b,c) this is also the order of z, because F orders b occurrences by their compact positions. Across c the y ranges appear in increasing c order. Thus z destinations are contiguous in lexicographic (b,c) order, with one exception. When y=root, that b is column[0], at the very first occurrence for its value. Reserve its own singleton at the start of that b range. This gives z0=F(root). It must never be reached by a two-symbol transition on a valid inverse, as the preceding half-step would have finished the cycle too early.

The builder records (b,c) keys and per-worker histograms using the one-step ranks. It then performs a prefix scan by pair and worker. Each nonempty pair interval, plus the singleton, gets a dense index. The final pass replaces each key with a 27-bit rank and its interval index modulo 32. Each tile of ranks carries the interval index at its start. The residue lookup is the same as before. Tiles hold at most 2,048 ranks, so the interval lookup takes at most 64 comparisons even if every rank is a singleton. On odd lengths the final byte is emitted separately from column[0], starting that slice at z0.

The bound for positive n is 4n + 4(65,536+256)t + 786,440 bytes. The constant covers two arrays of 65,537 words and one array of 65,536 words. At n=2²⁷ and t=16 the total is 541,868,040 bytes, excluding the same costs as above. The bound intentionally permits the full requested worker limit even when the crew or sample list is smaller. Runtime is O(n + 65,536t) for this fixed alphabet, with exactly floor(n/2) dependent lookups overall when the pair path applies. The additional pass, pair histograms, singleton handling, directory accesses and two extra barriers can offset the traversal gain. Their net effect needs measurements.

## Validation argument

Start the last interval at root and all earlier intervals at their next supplied sample minus one. After exactly each slice's length the state must equal that slice's supplied start minus one. This concatenates the reverse walks into a single closed path of n edges from root back to root. Endpoints alone are insufficient in the cyclic representation. Require exactly one return to root on the worker owning output offset zero, and none on any other worker. In the pair path a skipped root is detected by a destination equal to z0, since F is injective. A self-loop at root with n>1 is rejected. Consequently the closed path visits every rank once. Reopening the cycle at root gives the ordinary validated Phase 3 walk. The final writes are to disjoint intervals after all column reads, allowing an in-place column. No failure output is valid.

## Reproduction and provenance

Run `./check.sh` outside reserved timing windows. Use `TSAN=1 ./check.sh` for the thread checks. Add `--large` for the one-symbol 16 MiB+1 and 128 MiB checks, wide differential test, and exact T16 128 MiB pair check. The script uses the [Phase 3 exhaustive oracle](../../phase3/chains/test.c), including malformed columns and ranks, and builds both independent variants. The additional differential driver compares against Phase 3 on generated data with exact-size allocations, in-place and separate outputs, wrong primary and sample rows, short cycles, changed bytes, partial slices, a complete byte-pair alphabet, and different requested/actual crew sizes. No holdout file is used.

This code was independently derived from stable occurrence ranks and the Kolmo Phase 3 endpoint convention. The Kolmo Phase 3 chains implementation, sorter API, tests and design notes were read. No vendor inverse source, tables or constants were consulted for these candidates. This is a development provenance statement. It makes no clean-room claim.

## 14 December 2026 correctness checkpoint

The [untimed test record](checks.tsv) gives aggregate counts from the local runs with Apple Clang 21.0.0. Both candidates passed the 109,824-tuple binary oracle. Release, forced-wide ASan/UBSan, TSan, and x86-64 via Rosetta each produced 740 differential comparisons, including 560 expected rejections. No mismatches occurred. The large release run added 10 comparisons and 8 expected rejections, and both candidates completed their single-symbol 128 MiB tests. TSan and sanitizer runs use smaller inputs. The pair exhaustive oracle ran in release mode. The sanitizer and TSan pair coverage comes from the differential driver. Set `ROSETTA=1` on the Mac to include the x86-64 diagnostic. There was no physical x86-64 test or timed run.

The first local draft of the tail dispatch would have written beyond the last partial slice. It was corrected before running the test suites by advancing the full chains first. Compiler-output inspection on ARM64 also showed pointer spills between steps in an initial wave implementation. The revised version copies the rank array into local wave state and specialises wide and narrow calls. No tested variant produced a failed assertion or sanitizer report. Cost, practical scaling and tail effects remain open. Benchmark both candidates on the same prepared blocks with T1, T2, T4, T8, T10 and T16, a reference and two A/A controls in the exclusive queue. Keep per-cell working memory, CPU and wall time, RSS, identities and flags. Do not infer performance from the number of dependent steps.

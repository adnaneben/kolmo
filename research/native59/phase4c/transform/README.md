# Phase 4C scalar transform experiments

The target is the P4B1 block at base `78866c3d`. The stream carries one primary row and no extra samples for up to 4 MiB. All three controls use the compact column, the existing sample convention and the caller's original buffers. No encoder side information was added. These are untimed research candidates.

## Which code runs

Include [transform.h](transform.h) and compile [inverse.c](inverse.c) alongside Phase 4B's inverse and `src/algo/par.c`. Add [forward.c](forward.c) and Phase 4B's sorter for the forward ablation. Change calls only in the trial translation unit. Renaming the B4 definitions would break the fallback.

| Function | Trial | Fallback |
| --- | --- | --- |
| `c4_single` | Single-step LF with a failure state | B4 for multiple samples or more than 4 MiB |
| `c4_inverse` | Two-step LF with compact labels or a rank directory | Single step for a tiny block or insufficient table space, same B4 limits |
| `c4_sa`, `c4_forward` | Prefix refinement with exact periodic expansion | B4 above 4 MiB |

Every new path is scalar. Separate frame blocks can run on separate workers. An inverse requires n+1 scratch words and a forward requires n. Scratch and sample storage must be disjoint from the data. An output can equal the input. All other data ranges must be disjoint. Discard output on error. The stricter inverse check below applies to the one-primary trial domain only.

## Inverse construction

The single-step control builds a stable occurrence rank for each byte in compact source order. In the expanded matrix the dollar suffix has row 0 and the primary P has no predecessor. The source index i therefore belongs at row i+[i≥P]. Each link packs a byte and its one-based destination. Retain the first word and set both slots 0 and P to zero. Any visit to P before the final step now leads to a permanent failure rank. This removes a dependent rank increment from the single walk.

For the second iteration, let x be a source row, c its predecessor byte and y = LF(x). When y differs from P, take b from compact position y−[y>P]. We want a link to z = LF(y) that emits b,c together. Store the pair key at x. Mark both P and the one x with y=P as broken links.

The counting order is the key to constructing this map without a second rank array.

1. For fixed c, y increases with x. Across c the y ranges are disjoint and ordered.
2. For fixed b, sorting occurrences by c and then x gives increasing y. Thus stable counting by (b,c) assigns z in the correct order, with one missing occurrence. There is no y=0 in the destination set. Reserve that occurrence at the beginning of the range for the terminal's byte, column[0].
3. After all pairs are saved in scratch, the input column is dead. Count and prefix the pair keys in the output, even when the input and output coincide. Expand each key in place to its start rank plus occurrence number. Broken links become zero. The last assigned rank is at most 2²² and the cursor can reach 2²²+1, so the low 23 bits suffice.
4. The high nine bits address a byte pair when at most 512 keys occur. Otherwise store c there. Recover b from the destination rank's first-column interval, using a 512-row tile lookup with a bounded binary search if a symbol boundary intervenes. A rank of zero can be read safely on either path.
5. For odd lengths emit column[0] separately and start at its saved first destination. For even lengths start at row zero. Retain this first link before disabling slot zero. A visit to P inside a pair follows a broken link. A visit between pairs before completion does the same on the next step. The final rank must be P. The one-step map is injective on its n source rows, so a successful n-step path cannot have repeated a row.

With d distinct bytes, the 4d²-byte counter table fits a 1,024-byte local buffer for d ≤ 16. For larger d it must fit n output bytes or the single-step control runs. Both inverses use 4(n+1) caller scratch bytes with zero extra heap in the trial domain. The pair path's named local arrays occupy 1,024 + 256 + 256 + 1,024 + 8,193 = 10,753 bytes before padding, scalars and compiler overhead. The lookup union holds either 512 pairs or 8,193 tile entries. No alignment assumption is made about output. The pair method costs O(n + d² + 256) work with a fixed byte alphabet. It replaces n serial single transitions with floor(n/2) pair transitions and an odd tail, at the cost of building keys and counters, extra scans and label lookups. These are algorithmic counts. They do not predict wall time or RSS.

### Negative control

With column [0,0] and P=1, the B4 inverse of 14 December revisited its duplicated first edge and accepted. The canonical encoding of [0,0] has P=2. In [checks.csv](checks.csv) the direct forward oracle generated 8,191 canonical binary tuples through n=12. Testing every binary column and in-range P gave another 81,924 noncanonical tuples. That B4 accepted 27,788 of the latter. Since 16 December the B4 inverse rejects all of them too, including the 15 generated early-primary cases ([Phase 4B design](../../phase4b/DESIGN.md)). [checks-20261216.csv](checks-20261216.csv) supersedes checks.csv and records 0 in the `b4_noncanonical_accepted` column. Every other column is unchanged. Both new controls accepted every canonical tuple with the correct output and rejected every noncanonical tuple, with both separate and aliased buffers. This is a component-level distinction. The surrounding P4B1 length and CRC checks remain necessary.

The generated cases cover the 4d² boundary at d=17 and 256, 511/512/513 live pairs, all 65,536 pairs, skew, odd and even lengths, 4 MiB−1 and 4 MiB. Each has a valid B4 round trip and a deliberately early primary. The expected arm is inferred from the test data, without instrumenting the decoder. Families 0–3 use a seeded xorshift sequence, ramp, interleaved counter and sparse perturbations respectively. Families 4–6 alternate zero and a counter, then perturb the last pair to cross the label threshold. The d suffix is the generation alphabet bound.

## Forward ablation

The [forward trial](forward.c) first computes proper prefix/suffix lengths in the order buffer. For a shortest period p with 2p ≤ n, only the last 2p−1 suffixes need sorting. This includes all p−1 suffixes shorter than p and exactly one full rotation per residue. The period word is primitive, since a repeated subword would give a smaller period for the whole text. Different rotations differ within p bytes, and every shorter suffix compares identically against all members of one rotation. Same-residue suffixes are prefix ties, with the shortest first. Expand the sorted representatives from right to left, writing at least one slot per representative. Nonperiodic inputs use the entire text.

For the retained m positions, initially group equal first bytes. A rank is a group's exclusive end, and the absent continuation has rank zero. Within each group sort by the rank one prefix length ahead. In-place six-bit radix partitions need at most four digits. Groups of up to 16 use insertion sort. Mark cuts in spare bits of the offset before changing any ranks. Now assign each new group its end and collapse consecutive finished positions to one negative skip length. Their final offsets are recoverable by inverting the rank array. Double the prefix length until all ranks are final. Column extraction uses the original one-based samples and preserves the last input byte when aliasing.

Total work is O(n + m log m) at this fixed rank width. The extra heap is one 4m-byte array when m>1, otherwise zero. In Phase 4B's encoder bound the root reserves at least 2,048 bytes and the first child, when n≥4, adds at least 8(floor(n/2)−1). That already covers 4n. The forward candidate can still allocate more than B4 actually uses on some blocks. For the period-253, 4 MiB test, the retained suffix count is 505. The random block keeps the full order. Prefix detection and refinement have costs on ordinary data, so this remains a separate ablation.

[forward.csv](forward.csv) records 32,767 exhaustive binary inputs through n=14, 640 exact or near-periodic controls, and 15 generated trials. The generated family numbers denote uniform bytes, four symbols, alternating random valleys and fixed peaks, period 253, a single nonzero byte, and sparse changes. Check complete suffix order, compact column and every sample against the independent oracle through 8,192 bytes and B4 order above that. B4 inverts every trial, and the new inverse also reads single-sample cases.

## Replay and open work

From this directory, outside exclusive windows, run the following.

```sh
sh check.sh > /tmp/p4c-inverse.csv && cmp checks-20261216.csv /tmp/p4c-inverse.csv
TEST=forward_test sh check.sh > /tmp/p4c-forward.csv && cmp forward.csv /tmp/p4c-forward.csv
```

Each script requests low priority, builds and runs serially, and compares optimized and AddressSanitizer plus UndefinedBehaviorSanitizer records. In the local Mac sandbox the priority adjustment was denied. The serial correctness checks completed with an idle timing queue and identical records. No timing was collected. The data are synthetic development controls. Holdout, independent hardware, physical memory, full frame effects, concurrency and acceptance under [the project standard](../../../../docs/ACCEPTANCE.md) remain open. Compare single-step, pair, and B4 on identical prepared columns in a separately authorized window. Isolate the forward trial with the other stages fixed.

Codex developed these Apache-2.0 experiments from the stable occurrence definition, prefix doubling, prefix-function period detection, and Kolmo's native research notes. The forward sort in [forward.c](forward.c) is prefix doubling with negative runs that skip sorted groups, which is the Larsson–Sadakane method (N. J. Larsson and K. Sadakane, "Faster suffix sorting", Theoretical Computer Science 387(3), 2007; the qsufsort algorithm). Its period detection is the Knuth–Morris–Pratt prefix function. The review found no 20-token overlap with Kolmo's vendored sais.c. It did not compare against the qsufsort source. The Phase 4 cyclic pair concept and Phase 4B source were reviewed. This implementation uses one-based absorbing states, output-backed counters and direct labels at the P4B1 limit. No third-party implementation or coding table was imported. The independent test oracle is the project's existing `tests/independence/oracle.c`. Independent provenance review remains open.

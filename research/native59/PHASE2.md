# Native algorithm independence · Phase 2 checkpoint

13 December 2026. Local integration branch `codex/native-independence-integration`, scalar predecessor `e34e898f`, production base `c89c88f2`. Implementation through `61159498`. All changes are confined to the five new component directories and this research tree. No clean-room claim. Prior exposure and the original component history remain recorded on [#57](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7675923896).

**Decision.** Keep every candidate experimental. Across 30 synthetic cases with reference sizes, the smallest native results total 557,664 bytes versus 517,254 for codec 18. Seven regressions remain. Neither the exhaustive encoder nor this research envelope is a production recommendation. No throughput verdict, memory acceptance, route change, codec registration or format change follows from this work.

## Review of scalar assumptions and replacements

| Stage | Review finding and action | Evidence and limits |
|---|---|---|
| KSA | Stable doubling compares shorter equal prefixes first. Its output and three scratch arrays make a poor large-block default. Retained as an oracle. The new induced sorter shares type bits and cursors across recursive levels. | [Ordering and storage argument](../../src/algo/ksa/INDUCED.md). 31,577 naive comparisons plus 273 further checks. The [iterative group alternative](../../src/algo/ksa/alternative/README.md) uses two arrays, 3,530 naive and 3,532 induced comparisons. No timing winner selected. |
| KBWT | The implicit terminal row comes first. Primary ranges from 1 to n, except 0 for empty. Sorted offsets are trusted internally. The gather checks bounds and the unique missing predecessor, without trying to certify sort order. Inverse requires one complete cycle. | Split forward gather, packed LF through 2^24, then full links. The trial also inverts in place using the inverse permutation. Eight-symbol and shorter ternary columns at every primary agree with the LF implementation in both packing modes. The large-index form still needs real 128 MiB coverage. |
| KLZP | Overlapping copies are part of prediction. Byte expansion can defeat a scratch estimate based only on input length. The trial accepts preprocessing only at m ≤ floor(7n/8), an experimental memory trade-off. | 2,755 checks. Small sparse tables, 16/32-bit direct entries, NEON and SSE2 match variants. 42,250 separate AArch64 assembly checks. Assembly is disconnected from production. x86 execution remains open. |
| KQLFC | Encoder and decoder must update the same permutation after each maximal run. Replacing a rank scan with band boundaries reduced model state from 772 to 532 bytes. Pair coding changes packet bytes. | Original four pipelines still round-trip. Ramp with both transforms grew from 3,327 to 3,330 payload bytes. Preserve this regression and the old commit. |
| KRange | The original prefix model treats rank and length packets as one alphabet. Buffering changes writes without intentionally changing its bitstream. Static 12-bit rANS tests the entropy backend separately. | 701 coder cases. 512 differential KRange cases. Adding rANS saved only 18 bytes across this screen. No reason yet to ship both. |

An additional independent coder in `rank.c` jointly models positive move-to-front ranks and maximal runs. The first rank is offset by one. Later ranks cannot be zero because adjacent maximal runs differ. Length history by symbol and recent rank activity choose bounded integer contexts. The binary interval keeps at least two points before a split and drains common high bytes. Decoding checks the remaining output length, exact endpoint and consumed size. This removes the rank packet buffer in that mode. A stronger context model and independent holdouts are still needed. See [individual comparisons](compare/extended.tsv) and [method](compare/README.md).

## Explicit scalar resource contract

Input n is independently capped at 128 MiB. Work must be disjoint, 8-byte aligned malloc storage. Invalid capacities fail, outputs on error are discarded. The 24-byte trial header carries the mode, lengths, primary and a basic uncompressed FNV check. It has no production integrity or compatibility standing. Always provide the original length independently. Stored mode costs n+24. The comparison allows external raw fallback for both arms. Common outer frame costs are absent. A caller must compare complete frame prices before promotion.

Let L = floor(7n/8), K(n) = klzp_bytes(n), I(m) = ksa_induced_bytes(m).
The encoder reserves S(n,m) = max(align8(4m) + max(I(m),m), 2m + floor(m/2) + n).
At most two suffix sorts and ten entropy trials are attempted. No worker creation or heap allocation occurs inside the bounded trial APIs.

- Encode arena = max(S(n,n), L + max(S(n,L),K(n))). The predicted stream lives at the end. SA scratch becomes the BWT column. The dead SA normally holds packets and the trial output. If it is too short, move the column to the front first.
- Decode arena = max(4n,5L,K(n)+L). The output first holds the BWT column. Without prediction the inverse overwrites it using 4n bytes of links. With prediction the 4m links and m transformed bytes are disjoint. KLZP reuses the links. Entropy packets use the link area before inversion.
- The in-place inverse uses 24-bit offsets and a full symbol up to 16 MiB. Larger blocks use 27-bit offsets plus five high symbol bits. Three cumulative-count comparisons recover the low bits. A premature return to row zero or a nonzero final row fails.
- Per-block 128 MiB arithmetic in MiB follows. These are reservations excluding process, allocator, stack and caller buffers. External encode/decode input and maximum output together add 256 MiB + 24 bytes when both fully allocated.

| Allocation | MiB |
|---|---:|
| Scalar doubling, including SA | 2,048 plus histogram |
| Iterative refinement, including SA | 1,024 plus histogram |
| Induced sort, including SA | 656 |
| Full trial encode arena | 686 |
| Full trial decode arena before output reuse | 672 |
| Full trial decode arena after output reuse | 560 |

Clang arm64 -O3 -fstack-usage reported 112 bytes per recursive induced frame (at most 31 levels), 5,280 for krans_decode, 2,288 for each fused coder entry and 672 for its transform. These are individual frame figures. They do not include called system routines. Recheck every target and include concurrent workers, crew stacks, queues, mappings and caller-owned regions in planner and RSS qualification. The isolated parallel and GPU experiments are outside these arena bounds.

## Reproduce outside reserved benchmark windows

Run from the isolated clone. The two PR #149 scripts read frozen vectors at a17e8978 in the parent repository, default path ../.., or take its absolute path as argument. No reference codec is linked into the comparison.

```sh
research/native59/check.sh
research/native59/trial_check.sh
sh research/native59/adapter/check.sh
research/native59/compare/check.sh > /tmp/n59-comparison.tsv
cmp /tmp/n59-comparison.tsv research/native59/compare/extended.tsv
TSAN=1 research/native59/parallel/check.sh
research/native59/parallel/metal/check.sh
```

- Component and 480 pipeline suites passed under ASan+UBSan and optimized Clang, fingerprint a72041358f0bd61e.
- The bounded suite passed 1,260 trials per build, fingerprint 156377cc, sanitized, optimized and portable KLZP with forced wide inverse. It covers all ten combinations and store, exact capacity byte identity, short buffers, lengths, altered headers, truncation and trailing bytes. Sustained fuzzing is outstanding.
- PR #149 quick bridge passed 786 checks, 166 vector records, four stages skipped. The adapter ignores requested thread counts. The hostile-stream count was zero. Extended size screen verified 33 input hashes and 180 round trips over 30 comparable cases through 262,144 bytes. Larger vectors, representative archives and sealed holdouts are outstanding.
- CPU forward projection alone matched the scalar transform on 11 inputs at requested T1 through T16, including scalar fallbacks. Optimized NEON, portable, ASan+UBSan and TSan builds passed. The sorter and full pipeline are still single-threaded.
- The isolated Metal gather takes an already ordered SA and known primary. Its host indexing body passed 28 cases. No Metal device or offline Metal compiler was available. A device-capable Mac can run the same script with DEVICE=1, where exit 77 means unavailable. No GPU compilation, correctness or speed claim. Include SA production, primary discovery, buffers and transfers in any future end-to-end comparison.

## Next checkpoint and release constraints

1. Claude owns [window 2](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7676158829). The [single-cell package](window2/README.md) times T1 induced sort plus gather and separate-buffer LF inverse only. Native omits the sampled auxiliary indexes of the reference. Keep that difference visible. No local timing was launched. Resolve above-target load cells under the existing A/A method.
2. Before choosing a wire format, independently review the induced storage proof and rank/run model. Investigate the seven losses with separate rank and length entropy, model context cost, preprocessing and block granularity. Compare against per-tier reference and external leaders. Preserve development and holdout separation. No averaging away regressions or using exhaustive trials as a speed proxy.
3. Review both scalar and optimized code with Claude. Complete actual large-block, cross-architecture, memory, T1–T16, decode, robustness and per-tier qualification. Use deterministic output or explicit failure for capacity limits. If samples are introduced, verify chain endpoints. Prefer external fallback when a full frame cannot shrink.
4. Wait for route integration and coordinate claims on #57 before shared edits. Codec 59 remains reserved for v12 block and graph leaf. Keep codecs 5 and 18 until qualified retirement, then require explicit refusal naming v0.0.2 at every nesting level. Preserve recovery fixtures, unaffected historical decoding and notices through removal verification including bindings and packages.
5. Both 0.0.3 gates remain open. Native replacement, qualification and verified removal must finish. The four SQLite and four GIF dispositions still require individual evidence on #57. No freeze, candidate pin, tag or publication.

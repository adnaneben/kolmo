# Phase 4F adaptive selection

**Keep in research. Reject the unconditional high-entropy bypass.** The initial selector tied policy 4 on each transfer input. It saved 51,770 bytes only on fitted synthetic controls. A separate long-copy check exposed a 1,045,500-byte loss from storing apparently flat data raw. The opt-in second variant removes that shortcut and recovers the entire loss in a replay of those three cases. The extra coding work remains unmeasured.

Research checkpoint, 14 December 2026. The P4B1 baseline is at 78866c3d. [Protocol](PROTOCOL.md) · [Training design](LEARNING.md) · [First attempt](evidence/attempt1.csv) · [Second attempt](evidence/attempt2.csv) · [Frozen fit](evidence/fit.csv) · [Transfer](evidence/transfer.csv) · [Stress](evidence/stress.csv) · [V2](evidence/safe.csv) · [Summary](evidence/summary.csv)

[Design](DESIGN.md) · [Experiments](EXPERIMENTS.md) · [Performance](PERFORMANCE.md) · [Regressions](REGRESSIONS.md) · [Provenance](PROVENANCE.md) · [Handoff](HANDOFF.md) · [Candidates](manifests/candidates.tsv) · [Benchmarks](manifests/benchmarks.tsv)

## Interface and bounded work

[route.h](route.h) and [route.c](route.c) are standalone C11. Call `f4_select(x,n,allow_model)` once or call `f4_plan` instead to obtain the same arm, reason, confidence and counters. There are no codec calls, trial sizes, filenames, file fingerprints, allocations, external state, clock, thread count or floating-point operations in this decision. The calling encoder validates the input and capacity and codes the selected arm once. It still needs a way to signal raw versus a complete frame. The selector has no on-disk representation or decoder role.

| Return | Action |
|---|---|
| −1 | Raw proposal. NULL or length above 128 MiB also declines without reading. Invalid arguments must be rejected by the caller. |
| 0, 1 | Force 1 MiB or 4 MiB BWT blocks. |
| 2, 3 | [P4B1](../phase4b/DESIGN.md) automatic or automatic with causal copy filtering. Arm 2 remains an oracle control. |
| 4, 5 | Same family with first differences or a possible three-sample mean residual. The P4B1 internal planner still makes the final per-block choice. |
| 6 | Optional independent context coder, only when explicitly permitted. No trial against P4B1. |

Inputs below 32 bytes decline. At 32–63 use arm 1 because automatic P4B1 stores that length raw. From 64 through 4,095 use arm 3. Larger inputs get 256 disjoint 16-byte windows, staggered within equal strata. The maximum window start is the stratum start plus the floor of its length minus 16. Every four-byte context is internal to a window. There are 3,328 contexts. Integer position calculations widen to 64 bits. The largest histogram energy is 4,096 squared, and either residual sum is at most 3,328 × 128 squared. Both fit in 32 bits.

- Each window contributes byte and printable counts, the sum of squared frequencies, coarse histogram change between halves, modular distance and squared residuals. A 1,024-entry direct table stores the last four-byte word in each ten-bit suffix class. Equal nonzero words count as recurrence. Overwriting a slot can hide repeats.
- A summed frequency square at most 71,680 with no observed recurrence and mean modular distance at least 48 suggests noise. Before bypassing, test up to eight four-byte pairs at each of 12 dyadic and four fractional lags. One exact match vetoes bypass. The guard adds at most 1,024 byte probes. The total bound is 4,096 sampled positions plus 1,024 lookups, including duplicates. This counts positions rather than CPU loads or cache lines. The three main automatic arrays total 4,672 bytes with 32-bit int. Neither the encoder's subsequent internal sampling nor its workspace is included.
- The opt-in model requires 4 KiB through 8 MiB, at least 24 symbols, at least 5/8 printable ASCII or common whitespace and 3/4 printable or zero-padded bytes, at least 1/16 letters, whitespace or common separators, and limited recurrence. Zero padding allows source archives. This intentionally misses some binary structure and non-ASCII text. Confidence is high on nearly pure ASCII and medium otherwise.
- A broad alphabet with mean neighbour distance at most 12 gets the predictive family. Prefer the three-sample option if its sampled squared error is smaller. This proxy can miss entropy effects. A strong shift between histogram halves on 1–4 MiB inputs (strictly above 1 MiB), with few observed recurrences and a broad alphabet, suggests restarting every MiB. Otherwise retain the copy-capable policy 3. Confidence is medium for smooth or diffuse observations, low for shifts and fallback, high for immediate size declines. These are qualitative reason labels. They do not predict a probability of winning.

The separate [safe.c](safe.c) and [safe.h](safe.h) export `f4_safe_plan` with the same arguments and struct. This opt-in **v2** keeps all feature work and diagnostics, then replaces only a diffuse raw proposal with arm 4 at low confidence. It pays for a full policy-4 attempt even on truly random data. Call the wrapper once instead of running both selectors. The original `F4_DIFFUSE` reason identifies the rejected shortcut. The name is not a general safety or size guarantee.

## Results

The [replay](replay.py) asks C for a decision before any coding, then independently runs all six P4B1 policies once at T1 and verifies the SHA-256 and exact restored bytes for each frame. This is an offline label generator. The [score](score.py) compares the chosen full frame or raw proposal, capped by the external raw option, with the corresponding policy-4 price and the minimum over all six complete frames and raw. The common outer wrapper is excluded. All 306 final fit and transfer frames restored. All 108 prior P4B1 frame lengths matched. Lower is better. Gaps are extra bytes over the offline minimum.

| Split and panel | Policy 4 | Selected | Oracle | Gap | Hits | Worst gap |
|---|---:|---:|---:|---:|---:|---|
| Fit, synthetic | 1,932,289 | 1,932,289 | 1,932,222 | 67 | 7/8 | runs +67 |
| Fit, repository | 1,396,070 | 1,396,070 | 1,391,781 | 4,289 | 8/9 | bigprog-arm64 +4,289 |
| Fit, source tar | 771,323 | 771,323 | 771,323 | 0 | 1/1 | None |
| Fit, new controls | 3,769,861 | 3,718,091 | 3,717,968 | 123 | 12/13 | mean +123 |
| Transfer, fixtures | 483,217 | 483,217 | 415,674 | 67,543 | 8/11 | values.f64 +51,841 |
| Transfer, generated | 2,106,327 | 2,106,327 | 2,042,661 | 63,666 | 7/9 | hybrid +63,286 |
| Post-freeze stress | 3,183,003 | 4,228,503 | 3,183,003 | 1,045,500 | 2/3 | trailer +1,045,500 |

1. **First attempt.** Commit 7a0bce24 used 16 long windows. On the first seven generated controls, two gains were offset by a 212-byte loss on a repeated ramp. Additional copied-noise checks showed why narrow sampling was risky. The original selector proposed raw on offset, partial and smallcopy. The 25 original rows remain intact at 51a5f801.
2. **Second attempt.** Commit c99cbfd9 spread the same byte budget over more windows, removed the recurrence veto for smooth inputs, and widened the text gate using exposed developer feedback. In 13 controls, resetting history saved 4,114 bytes on drift and 46,908 on step. The mean proposal saved 748 relative to policy 4 yet still lost 123 to an untransformed alternative. The other ten tied the baseline. The same size decisions held at the final freeze fa9aa23c. Only the optional proposal for mixed.bin changed between the two fit tables.
3. **Generalisation.** No transfer price improved on policy 4. Although 15/20 selections reached the minimum, all six capped prices agreed in eight cases. Only 7/12 choices with distinct alternatives hit the minimum. Remaining misses beyond the two worst were photo.pgm +11,410, clip.y4m +4,292 and plateaus +380. The smoothness proxy overestimated the value of residual coding. The floating-point sample benefited from a forced column and the hybrid from smaller blocks. No adjustment followed on this split. No claim about the sealed holdout, codec 18 or production speed follows. The integrated evaluation separately prices arm 6. The local tables show eight opt-in proposals on fit and three on transfer without giving them an unmeasured price.
4. **Stress and v2.** [Three later probes](stress.py) compare duplicates, rotation by 17 bytes and two identical 1,050,119-byte noise chunks followed by 19,017 fresh bytes. Only the last fooled the sampler. None of its repeated spans matched a probed lag or survived the recurrence table. Raw used 2,119,255 bytes against 1,073,755 under policy 4. V1 results at 40327ce2 are preserved. The post-failure variant b325260c was tested locally **only on these three known cases** by [safe_test.py](safe_test.py). One selected encode per case matched the frozen oracle length and corresponding frame SHA-256, totalling 3,183,003 bytes. There is no independent v2 generalisation result here.

In the row files `b0..b5` are actual frame lengths and `h0..h5` their SHA-256 digests. `frame` is the selected full length or raw length on a bypass. `price` applies the external raw cap. `best` breaks equal minima in favour of raw, then lower arm number. Any equal minimum counts as a hit. `delta` compares against policy 4, `regret` against the oracle, and `if_model` records only the proposal. Summaries by confidence and by panel are alternate views, so do not add them. A false bypass is a raw proposal larger than an available P4B1 price.

## Reproduction

From this directory with a clean build area, the pinned base available for git archive, and the exclusive machine queue idle. Run serially. The requested priority adjustment failed on the first fit. Subsequent drivers verified background scheduling on the working thread. Compiler child priority was unverified. No timers, CI or queue jobs.

```sh
set -eu
mkdir -p build
nice -n 19 python3 check.py > build/check.log
cmp build/check.log evidence/check.log
for part in fit transfer; do
    nice -n 19 python3 replay.py "$part" > "build/$part.csv"
    cmp "build/$part.csv" "evidence/$part.csv"
done
nice -n 19 python3 stress.py > build/stress.csv
cmp build/stress.csv evidence/stress.csv
nice -n 19 python3 safe_test.py > build/safe.csv
cmp build/safe.csv evidence/safe.csv
nice -n 19 python3 score.py > build/summary.csv
cmp build/summary.csv evidence/summary.csv
```

A separate driver can iterate `replay.corpus(None, 'transfer')` for exactly 20 tuples (panel, name, bytes), including the zero-length input. The generator uses deterministic SHAKE256 bytes as source data, plus ten public fixtures and one compressed fixture. It does not require compiling or calling a codec to materialise this split. Verify the input SHA-256 column before comparing. A different git archiver may change the fit archive.

[Checks](evidence/check.log) cover 4,101 selector cases in each of strict C11 and ASan/UBSan builds, including unaligned storage, the 128 MiB limit, model cap and maximal probes. The instrumented run applies to the v1 selector only. No timing, RSS, full pipeline sanitizer, physical x86, thread scaling, production level comparison, independent holdout or acceptance gate is claimed. These original research files use the project Apache-2.0 licence. The oracle links existing P4B1, KRANS, parallel helpers and independent fixture generators. No external codec implementation was imported. No production code, codec identity, release or notices change.

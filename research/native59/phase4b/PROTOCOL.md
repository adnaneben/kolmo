# Phase 4B · standalone Linux investigation

2026-12-14. [Claim](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7697117879) after Claude's [six Mac verdicts](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7694635539). Main 8e2d15029a09eebb9060f473a774c944774304c8. No unpublished N4 sources or Mac raw rows here. No production edits or timings.

## Decisions before evaluation

- §52 retained sizes with 6–20% less encode time than P3 on real inputs. Keep that original guarded build as the Mac control. §53 striped decode scaled 4.9× but was still 2.3–3.5× slower than codec 18. Test independent blocks and packed LF links, targeting a single dependent word load per step and parallelism in both directions. Check the canonical sampled transform separately against #149. Exercise the 24-bit link boundary, exhaustive short strings, periodic ties, in-place operation and T1/2/4/8/10/16. Do not infer throughput from structural changes.
- §56 spent 1.8–2.3× a single encode. Test a bounded pre-sort choice and forbid a second sort of the same bytes. Compare a fixed small-block control, a larger history control and automatic policy. Price complete experimental bytes including signalling with separate raw fallback. Compare against main's codec 18 defaults or raw with restoration. Use public development inputs only. Record unsuccessful experiments and individual deltas. No pooled cross-panel claims.
- Synthetic test strings from tests/independence include text, binary, lzp, runs, skew, random, period and zero. Include runs:1048577:16 and skew:3000000:20 to retain the historical problem cases. The repository panel is FORMAT.md, src/cli/cli.c and tests/v12/r0.0.2/in/{bigprog-arm64,code.x86,bundle.tar,events.jsonl,derived.csv,gray-big.pgm,mixed.bin}. Add an uncompressed git archive of src on the pinned base as a separate transfer probe. No sealed cases. These inputs do not recreate Claude's data.
- §54 and §55 motivate a separate test of route screening and a compatibility-preserving GIF approach. Keep unmodified readers and writers as controls. The actual overlays at 50bf0a2b are required for direct ablations. Gate decisions require the original per-case rows and independent review.
- End-to-end integration, process peak RSS, cap enforcement, per-architecture results, timing, and independent review all remain separate requirements. No change to either freeze gate.

## Second iteration

First replay 53771b3 exposed a capacity error in the static trial. Kolmo's KRANS requires its full bound up front. Correct the reservation, then use adjacent-pair dependence rather than the marginal alphabet alone. For an additional policy, build a causal copy stream before any suffix sorting. Accept prefiltering only if at least 1/8 of the bytes are saved, including its signalling. Compare the unfiltered and filtered algorithms in separate executions. No encode may sort a block twice. Retain the same development cases. These are exposed inputs and cannot establish generalisation.

## Third iteration

The corrected selector lost on every repository file. Test a general byte-difference branch for dense alphabets with small neighbour differences. No format or filename tests. Require at least 96 distinct sampled values, 1,024 samples and mean modular distance at most 12. Use the existing KRANS backend. Keep an unaltered copy policy as a control. Also test a no-sort shortcut only after copy reduction, when 4,096 stratified bytes have a squared frequency sum below 74,000 (uniform expectation about 69,616). Store the reduced stream directly in this case. Compare exact bytes with and without this shortcut. This is an exposed-development ablation.

## Final diagnostic controls

The max-only GIF experiment made four of five default GIF frames larger. Try the opposite single nested pass (ultra-only) with normal fallback, recording exact bytes and comparing against stock -9e. Do not assume level ordering outside these cases. Preserve both patches. For dense, smooth byte streams compare the sum of squared modular residuals of the existing left neighbour with a causal mean of the previous three samples. Keep the first three literals in the mean scheme and select from the input sample alone. Check encoded sizes and fingerprints against historical v1 vectors for the two known synthetic inputs using all five reference settings. No new thresholds based on unseen data.

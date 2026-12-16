# D · Preserve the rebuild service, reject the nested preset switch

**E against M -9e.** On twelve new exposed controls the conditional switch saved 356 B in one case but lost 3,073 B on two others. Nine tied in length. M -9e took 296,369 B and the new switch took 299,086 B (+2,717 B, +0.917%). Switching every admitted layout took 299,616 B (+3,247). **F for independence.** The exact bzip2 proof and reader retain the historical sorter. The routed archives can still contain codec 18. **D against R and R0 for rebuilds.** Both branches lack this service. M, R and R0 ordinary -9 each total 319,566 B. The savings from enabling the existing rebuild service belong to the original implementations.

[Precommit at 2a6c2b23](PLAN.md) · [12 recipes](panel.py) · [source, build and manifest receipts](receipts.json) · [384 observations](rows.jsonl) · [all T1 comparisons](effects.csv) · [totals](summary.json) · [standalone gate checks](boundaries.json)

## What the counterexamples show

Each number is one complete archive per case at T1. Every selected SRB (58) archive pays 52 B plus a full nested frame. The -9e gate saw seven successful layouts. It selected the lower inner preset five times. The two other eligible layouts and five ordinary fallbacks remained unchanged. Attempt 1 means SRB declined. This experiment observes the actual final route, not every earlier attempt by other specialists.

| Case | M -8e | M -9e | Gated -9e | All eligible switched | M -Ue | Interpretation |
|---|---:|---:|---:|---:|---:|---|
| signed | 15,696 | 13,159 | 15,696 | 15,696 | 9,175 | **+2,537 B (+19.28%)**. Table transform 4 in both. Inner 24 became 18. |
| parcel | 14,839 | 15,195 | 14,839 | 14,839 | 9,370 | −356 B (2.34%), removing the ordering defect. Both use 24 with transform 4. |
| mix | 36,364 | 35,828 | 36,364 | 36,364 | 27,425 | +536 B. Inner 18 in both, but transform 0 became 4. The two streams mix signed and syllables. |
| weave | 2,112 | 1,582 | 1,582 | 2,112 | 1,582 | The gate avoids the GIF ablation's 530 B loss. |
| absence | 3,942 | 4,105 | 4,105 | 4,105 | 2,341 | Existing +163 B inversion persists with and without rebuild. |

On syllables and punct the gate changes frame hashes with no length gain. Do not count these as byte identity. The prior mixed stream inversion remains in the [earlier report](../../phase4i/checks/e/README.md). New synthetic cases are insufficient to characterize a natural workload. The bzip2 cases include two explicit children of mix. Totals count files once for engineering accounting only. Never resample the cases as independent evidence.

### Why the gate failed

[Gate code](gate.h) · [scratch overlay](bridge.py) · [SRB integration](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/compress.c#L469) · [inner dispatch](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c#L645)

Let H3 count exact three-byte matches with the previous occupant of a multiplicative hash slot. H7 counts those matches with the same next four bytes. The observed extension fraction H7/H3 estimates local repeat continuation only. The valid bit and exact key comparison remove false hash hits. Eviction can lose true matches. The gate checks sufficient short matches, printable bytes and a low extension fraction. It reads eight local windows of 518 bytes, 4,096 positions, with a 16 KiB table. For n ≥ 8,192 the final sampled index is bounded by 7 floor(n/8)+517 < n. The decision ignores the input name, requested team and earlier trials.

Signed had only 79 extended matches among 2,896 short hits, and parcel had 702 among 2,513. Both met the switch rule. Their outcomes went opposite ways. The sample is taken before the nested planner. Coding may then change the byte stream, the primitive or its parsing settings. Neither the number of BWT runs nor the number of LZ phrases directly prices that outcome. [Kempa and Kociumaka](https://arxiv.org/abs/1910.10631) bound BWT runs in terms of LZ77 parse size. That theoretical relation gives no guarantee for either sampled matches or serialized sizes here. The predictor and its thresholds are engineering hypotheses.

Given the same ordinary fallback cost b, an admitted SRB trial with nested length z costs min(b, 52+z) once it passes all checks. A gain requires the proposed complete SRB frame to beat both b and the incumbent final frame. Even a hindsight choice between the two measured arms could recover at most 356 B in aggregate here. The conditional gate left 3,073 B relative to that diagnostic oracle. A better next test would predict transform eligibility first, then test a single cheaper predictor on those transformed bytes under a new preregistered split. No threshold refit or primary transfer in D.

### Work and protection limits

The private overlay edits one disposable M translation unit and retains stock decoders, fallback, v12 interpretation and checksums. Its guard includes a 32 KiB planning allowance above the lower preset’s existing estimate. Switching presets is one nested decision. Both the ordinary outer comparison and any incumbent internal coder trials still cost work. In particular, the -8 policy can probe full BWT and KLZMA-1 streams for eligible nontext blocks. The helper does not measure that internal work or establish actual memory safety of the entire service. Keep [#150](https://github.com/adnaneben/kolmo/issues/150) open. Every selected SRB decode declaration satisfied the checked nested estimate plus 2n, layout, four times recipe length and 32 MiB. No gated -9e declaration changed against M -9e. Memory caps apply to this tested service only.

All 36 gated e-off comparisons matched M's hashes. Gated and M rebuilds each agreed across T1/T4/T10 at 8, 9 and U. Twelve clean -9e controls matched the observed gate at T1. No tested gated rebuild grew relative to its own ordinary version. Main -Ue SQLite 53→7 yielded 921 B against 10,325 B plain. The PDF used ordinary 7 at U with or without rebuild. An opaque compressed stream and the false signature reached STORE at -9e. The repeated level-8 to level-9 cost on absence predates this gate. No additional inversion arose among these adjacent settings. Existing ties at U remain visible.

[Collector](collect.py) checked outer frames, original bytes and 146 nested frames. The 1,320 outer reader calls included 292 explicit −1 refusals by R/R0 for M-only 53 and 58 frames. All other reads restored exact data. Unsupported outputs are excluded from any interoperability claim. The [standalone test](boundaries.py) exercised the exact C gate on all 12 inputs and five prefixes (0, 1, 8,191, 8,192 and 8,193 B) under ASan and UBSan with a separate Python tuple oracle. No sanitizer report. This covers the helper alone. The three full builds emitted existing Apple clang diagnostics at audio.c line 545 (ignored optimize attribute) and graph.c line 558 (constant operand in logical conjunction). No change to those sources. No physical throughput, scaling, architecture reciprocity, latency, footprint or qualification result.

## Inventory, authorship and evidence

The inventory in receipts.json joins the [69 baseline/ID pairs](../../phase4i/c/inventory/codecs.csv) and [callbacks](../../phase4i/checks/a/registry.csv) to the exact enum and registration on each pin. Rows give numeric ID, enum, callback table name, position, availability and family. M has 27, both RCs 21 each. All retain read-only 5 and 29. M adds 52, 53, 54, 56, 57, 58 and extends 20 with flag 15. No registration changes. [Historical source anchors](../../phase4i/checks/a/sources.json), [prior coverage](../../phase4i/checks/e/README.md) and [Claude's landed work](../../phase4g/CLAUDE-RECONCILIATION.md) remain the evidence for untouched areas, including JPEG, MP3, fonts, KCOL, tensors, audio and video. The current check compares all 96 tracked main history blobs and original, landed and main focal blobs from #125, #128, #129, #131, #132, #133, #134 and #138 to the [lineage record](../../phase4g/lineage.json). These sites are unchanged on the checked pins. SQLite #127 remains an upstream prerequisite. No new PDF claim or change to [#146](https://github.com/adnaneben/kolmo/issues/146).

## Replay

Run only the offline verifier under the shared guard from the checked-out repository root.

```sh
python3 -B research/native59/phase4cdef/guard.py /opt/homebrew/bin/python3 -B research/native59/phase4i4bc/d/verify.py
```

[Verifier](verify.py) checks receipt consistency against the prior manifests, membership, eligibility, parity, nested costs, all totals and individual counterexamples. Recorded hashes are not regenerated from binaries. For reproducibility the following is the original generation sequence, not an instruction to repeat successful panels. With a clean disposable worktree, the [pin-verified stock exports](../../phase4i/checks/a/README.md) as S and a separate empty absolute directory D, from this directory use bridge.py inventory D/inventory.json then bridge.py S D ARM for Gate, All and Clean. Run collect.py generate D, then collect.py S D NAME for each case in panel.py, boundaries.py D and verify.py D. Every step uses guarded Python 3.15 with assertions enabled. The old binaries and driver digests are enforced, so another toolchain requires its own preregistered control identities. Retain scratch independently. Record manifests before generating any new campaign.

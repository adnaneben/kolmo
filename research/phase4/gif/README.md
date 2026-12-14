# GIF rebuild experiments for Phase 4

**Research only.** These are size and correctness experiments against main `8e2d1502`, measured on arm64 with Apple clang 21.0.0 and ARCH empty. [Plan](PLAN.md) and [frozen files](inputs.csv) were recorded before measuring the [separate validation sample](validation-inputs.csv). The complete overlay is [gif.patch](gif.patch). No source in the default build, mirrors, format registry or release pins changed.

## Initial decisions

No candidate goes into the current RC. Keep each experiment available for independent timing and review. The sizes below include the outer codec-58 frame, nested frame, predictor signalling and any local motion side data. The input panel is the same 875,935 bytes of GIFs used on December 10. A separate synthetic animation does not contribute.

| Trial | Reference | Trial bytes | Saved bytes | Smaller / equal / larger | Decision for now |
|---|---|---:|---:|---|---|
| Codec sequence | stock -Ue, 478,711 B | 468,845 | 9,866 | 7 / 14 / 0 | Hold. The image sequence helps. Levels 5 and 7 did not win on animations. Most winning image predictors need new decoding logic. |
| Display order | sequence, 468,845 B | 462,710 | 6,135 | 2 / 19 / 0 | Hold. Both interlaced examples improve. The new layout and the small sample require independent qualification. |
| Palette rank | display, 462,710 B | 461,976 | 734 | 2 / 19 / 0 | Hold. One previously tuned file provides 643 B of the 734 B. |
| Temporal and motion | stock -Ue, 478,711 B | 476,666 | 2,045 | 2 / 19 / 0 | Hold. Bongo provides 1,668 B from XOR, loading-slow 377 B from the local predictor. The shifted predictor still needs evidence on real examples. |
| Combined | stock -Ue, 478,711 B | 459,931 | 18,780 | 9 / 12 / 0 | Hold. Eight changed files failed stock cross-decode. No paired timing or RSS qualification. |

The December 10 build reported 459,929 B. Under the new overlay logo.interlaced.gif grew 1 B, labels.interlaced.gif grew 2 B and loading-slow.gif shrank 1 B relative to that historical run. The experimental layout identifier and the base changed. The difference is recorded without attributing it to a single cause. The historical PAQ8PX comparison and its timings cannot establish the current build's speed or memory profile.

## Method and bounds

Ported the user's December 10 research from `3de7bc03` using the three original patches in order. Their SHA-256 digests are below.

- gif-exhaustive-experiment.patch — `8e3f5ebc9228b507dc732378d202cf2ba422e722385ac8c2a196e67f0ec33423`
- task-1/experimental-display-order.patch — `8e72cf3a19d6e379070c48925a8ac1585e497182fac73517fa409feb82182f0a`
- task-4/gif-palette-rank.patch — `a6bf34c13a9cc07f5a9bd3a2a50a9e4b6488221d527923b9d177670df353b1f9`

The earlier all-in-one patch did not apply directly to the merged code. The replacement keeps current main's normal-frame comparison, layout bounds, decode-memory formula and final emission check. It ranks nested candidates by size only after checking the rounded declaration including that candidate's actual recipe length. The candidate's CMI models 1, 4 and 5 use previously unsupported flags. The experimental SRB2 layout covers reversible row, rank and temporal encodings. Its decoder continues accepting SRB1. These are local encodings with no production format assignment. A coordinated format decision and independent decoder review must precede promotion.

The still-image trial costs up to four context-model passes on the ordinary raster, four more on the display-order raster and one rank pass. The four interlace strides partition the rows. Palette order breaks ties by original index. Sorting costs O(k log k) with at most 256 colours, followed by a linear permutation and reversible modular channel deltas. Animations use at most 64 rebuilt image spans. XOR traversal runs backwards so the encoder always uses the original predecessor. The inverse runs forwards. Shift scoring samples a bounded stride, and the tile variant transmits a palette map and one motion choice per 16×16 tile when needed. With fixed model counts these transforms are linear in layout size up to bounded GIF header rescans. Hold two scratch rasters of at most 1 MiB each on temporal decode. The encoder screens for 6× layout plus 20 MiB of buffer room before probing. This is a candidate guard, not a proof of whole-process peak memory.

The trial trace records nested payloads. A -3 means the trial did not fit the current winning capacity. A zero means an image candidate declined or did not fit. No such trial is counted as a measured size. The final frame totals come only from outputs restored byte-for-byte. The declaration column is the coded memory byte, not measured RSS.

## Qualification evidence

The [six separate stills](validation.csv) produced 19,361 B vs 20,164 B, a 3.98% reduction. Three improved and three tied. The sequence accounts for all 803 B. There was no additional benefit from display, rank or motion in this sample. It offers little evidence for interlaced or animated traffic. Two changed files need experimental decoding. The synthetic shift control improved by 632 B, from 14,434 to 13,802 B. [Aggregate comparisons](summary.csv) separate all three panels.

- [Baseline](base.csv), [replay](screen.csv) and [separate sample](validation.csv) cover 28 inputs and nine arms each. All 252 T1 frames restored exactly. Every -U result with all probes enabled matched stock -U bytes. The experimental build with probes off matched stock -Ue bytes throughout. No combined output exceeded stock -Ue or plain -U.
- [Initial T4/T10 probes](threads.csv) passed against T1 for a stationary control, an interlaced file and the motion control. [Full replay](threads-panel.csv) and [separate validation](threads-validation.csv) extend this to every combined output. [Isolated motion](threads-motion.csv) and [isolated still-image arms](threads-still.csv) each passed six T4/T10 comparisons against T1.
- [Lower caps](caps.csv) of 256/320 MiB triggered ordinary fallback on labels and motion. [512/1024 MiB caps](caps-routed.csv) admitted both codec-58 outputs. All 24 same-cap round trips passed. At the [declared limit](boundaries.csv) all 13 changed combined frames decoded exactly. All failed one byte below the declaration with status 1 and empty stdout. Stock accepted two of these 13 and returned status 1 with empty stdout on the other 11.
- [Controls](controls.csv) compiled the layout harness, SRB and LZW sources under ASan+UBSan. Forty layouts covered duplicate colours, local/global palettes, odd heights, 127/255-byte sub-blocks and ordinary/interlaced order. The four-frame control forced 50 motion variants plus the local predictor. Exact restoration and output caps one byte below the true size behaved correctly. This is targeted layout coverage only.
- [Process RSS diagnostics](rss.csv) at 512 MiB on labels recorded 239,452,160 B encode and 213,811,200 B decode for the combined candidate vs 41,811,968 and 38,125,568 B for stock. On the motion control the corresponding figures were 32,980,992 and 19,038,208 vs 28,114,944 and 2,785,280 B. The increase on labels is material. The checks were untimed. A general memory bound and a performance verdict remain open.

Failures retained in this handoff include the historical patch conflict, the changed-frame compatibility failures and the increased memory use. The first layout control harness mistakenly passed CLI flags to the C program and exited 1 before processing a file. The runner was corrected and all controls reran. The first draft of the isolated build omitted experimental.mk, caught during dry-run and corrected. The source build also emitted main's existing audio.c attribute and graph.c constant-condition warnings.

## Reproduction

Use `python3 research/phase4/gif/verify.py` to validate all stored CSVs without recompiling or reading the GIF corpus. For a fresh build, run from a checkout containing these files and main `8e2d1502`. The isolated [build script](build.sh) reconstructs the stock tree under build and applies the overlay there. The actual measured compilation used the same two source states sequentially in the isolated worktree. The overlay was then reversed. A fresh extraction and patch application matched the candidate source tree byte-for-byte. The stock branch remains unchanged. Use Python 3.9+ without -O, Apple clang or a compatible C compiler, and giflib for the synthetic motion fixture. Supply local corpus paths. File content is not distributed.

```sh
D=research/phase4/gif
"$D"/build.sh
"$D"/guard.sh cc -I"$(brew --prefix)"/include "$D/motion-control.c" -L"$(brew --prefix)"/lib -lgif -o build/motion
"$D"/guard.sh build/motion build/motion-control.gif
python3 "$D"/stage.py ../codex-sqlite-gif/task-4/manifest.csv ~/Kolmo-Reviews/review-*/formats/lzw/corpus/holdout
"$D"/replay.sh
cmp "$D"/summary.csv build/replay/summary.csv
```

Alternatively populate build/inputs with hash-identical files using [these names](inputs.csv) and the [validation manifest](validation-inputs.csv). The [measured hashes](measured.sha256) pin this session. A rebuilt executable may have a different digest. [Claude's timing handoff](QUEUE.md) describes the original package. All eight arm launchers passed untimed encode, decode and stored-frame comparison on loading-slow.gif.

Open checks include complete per-experiment timing and peak memory across the required release corpus, switched-off and adjacent-level performance, versioned decoder and binding support, independent review, the v12 corpus and hosted architectures. No performance or release gate was changed.

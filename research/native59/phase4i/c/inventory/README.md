# Phase 4I · production codec inventory

[Source matrix](codecs.csv) · [pinned control history](../../../phase4h/a/BASELINES.md) · [earlier inventory](../../../phase4g/CODEC-INVENTORY.md) · [Claude integration audit](../../../phase4g/CLAUDE-RECONCILIATION.md)

The CSV has **69 baseline and wire ID pairs**. Each row links its exact
FORMAT §8.1 entry, registry entry, implementation and a dispatch site or
reader registration. The history column points back to 4G. Availability
means source support under the documented options. A registered function
can be test-only. A name-only registry entry can have a separate block or
frame handler. This is source review with historical evidence, without new
executions or size measurements.

| Baseline and §8.1 | IDs | Dispatch and readback |
|---|---:|---|
| [R ab747ee3](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/FORMAT.md#81-block-and-leaf-codecs) | 21 | [Roles](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/plan/planner.c#L23) · [blocks](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/core/blocks.c) · [leaves](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/transforms/graph.c#L642) · [reader](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/core/decode.c) |
| [R0 a2e430fe](https://github.com/adnaneben/kolmo/blob/a2e430fed2fbc6dc357a78651cadf0e1fed611f2/FORMAT.md#81-block-and-leaf-codecs) | 21 | [Roles](https://github.com/adnaneben/kolmo/blob/a2e430fed2fbc6dc357a78651cadf0e1fed611f2/src/plan/planner.c#L23) · [blocks](https://github.com/adnaneben/kolmo/blob/a2e430fed2fbc6dc357a78651cadf0e1fed611f2/src/core/blocks.c) · [leaves](https://github.com/adnaneben/kolmo/blob/a2e430fed2fbc6dc357a78651cadf0e1fed611f2/src/transforms/graph.c#L640) · [reader](https://github.com/adnaneben/kolmo/blob/a2e430fed2fbc6dc357a78651cadf0e1fed611f2/src/core/decode.c) |
| [M 8e2d1502](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/FORMAT.md#81-block-and-leaf-codecs) | 27 | [Roles](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/plan/planner.c#L32) · [blocks](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c) · [leaves](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/transforms/graph.c#L642) · [reader](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/decode.c) |

R and R0 share 21 IDs. M adds 52, 53, 54, 56, 57 and 58 and extends
20 with [PDX1 under flag 15](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/decode.c#L672-L676).
R and R0 have no rebuild bit. There is no release inference from these
pins. V points to R in the [baseline audit](../../../phase4h/BASELINES.md).
No stock registry assigns 59. Graph-only IDs 14, 15, 21, 23 and 27 cannot
be ordinary blocks. The planner maps [roles to native wire IDs](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/codecs/native.c#L19-L26).
The writers select neither 5 nor 29. Retain their readers.

**Decision scope.** Categories follow the current owner's scale. A means
independently superior, B qualified specialist, C promising development
scope, D inconclusive or missing evidence, E rejected and F blocked by
independence, compatibility or safety. The [4G inventory](../../../phase4g/CODEC-INVENTORY.md)
used different letters. No A or B is awarded here. Grades apply to a
prospective claim on the named role. A blocker leaves historical decode
obligations intact. The CSV priority names the next question.

## Where intervention can change the result

| Source path | Decision and outstanding evidence |
|---|---|
| 5, 18, 58 · F | Legacy block sorting reaches graph leaves and nested frames. Bzip2 reconstruction in [KBZ2](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/algo/kbz2.c) also depends on sorting. Track both encode and decode paths and keep old readers. Direct 18 alone missed 87,200 B of system advantage on the 4H crossing case. |
| 0, 28, 29, 32, 24 | Preserve the raw escape and tight output checks. Separate KLZ probes from KLZH2 and KLZMA trials. The 4G KRANS experiment had 1,149 allocation-fault differences. KRANS inside 32 is separate from leaf 14. |
| 12, 14, 15, 21, 23, 27 | Compare graph streams including node descriptors and every nested leaf. Charge failed plane and zero-run trials. Opt-in 15 uses the nominated stream. Removing the legacy leaf changed gray results. |
| 7, 17, 25, 26, 16 | Isolate Ultra context, image, partitioned, line and FASTQ trials. Old GR6+ work on energy took 126% more encode time without gain. FASTQ wins also carried encode and decode penalties. |
| 19, 20, 31, 52, 56 | Preserve PCM sample alignment, distinguish the 8-bit pixel gate from 16-bit graph work, and retain the JPEG and MP3 probe gates. The 4H video loss of 773 B came from the replacement inside a nested frame. |
| 53, 54, 57, 58 and 20 flag 15 | Review complete rebuild and ordinary alternatives, exact nested ends, declaration rounding and simultaneous memory. Four historical WALs grew without a guard. The KCOL file-size shortcut failed, tiny GIF/TIFF declined and PDF repeated-setting lookup had zero public hits. |

## Transforms and change attribution

- [Block transforms](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c#L390-L452) include shuffle, transpose, tables, log and JSON streams,
  words, lines, scientific data and instruction filters. [Graph planning](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/plan/planner.c#L100-L340)
  adds integer and float predictions, planes, tables and image choices.
  Record the selected transform, any expansion and the final body together.
  R changes KLZH2, graph and planning relative to R0. The tracked level 5
  `records.bin` row grew 18,220 → 18,287 B. This is a system delta.
- [M dispatch](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/compress.c#L880-L926) gives requested column splitting precedence. With
  [#138](https://github.com/adnaneben/kolmo/pull/138) bit 512, Ultra can try SQLite, font, columnar and PDF before
  generic stream rebuild. SRB also runs at 8e/9e. [#117](https://github.com/adnaneben/kolmo/pull/117) segment merging
  belongs to that 8e/9e comparison. Inner and ordinary alternatives clear
  the rebuild bit. [#139](https://github.com/adnaneben/kolmo/pull/139) changed declaration steps and [#140](https://github.com/adnaneben/kolmo/pull/140) changed
  KLZMA allocation policy. Recheck live memory before claiming savings.
- The [4G provenance audit](../../../phase4g/CLAUDE-RECONCILIATION.md)
  attributes the specialist development to Claude Code under the owner's
  Git identity. [#129](https://github.com/adnaneben/kolmo/pull/129) JPEG and [#127](https://github.com/adnaneben/kolmo/pull/127) SQLite are direct predecessors.
  [#151](https://github.com/adnaneben/kolmo/pull/151) integrated [#134](https://github.com/adnaneben/kolmo/pull/134) font, [#128](https://github.com/adnaneben/kolmo/pull/128) stream rebuild,
  [#131](https://github.com/adnaneben/kolmo/pull/131) columnar, [#133](https://github.com/adnaneben/kolmo/pull/133) weights and [#125](https://github.com/adnaneben/kolmo/pull/125) PDF including
  [#132](https://github.com/adnaneben/kolmo/pull/132) KReflate. [Weight gates](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/plan/meta.c#L34-L44) reuse existing graph IDs at
  level 2. The bf16 ledger changed 7,366,179 → 6,281,545 B. Keep the
  earlier RSS excess and ONNX inversion excluded. [#130](https://github.com/adnaneben/kolmo/pull/130) and
  [#137](https://github.com/adnaneben/kolmo/pull/137) cover MP3. Use [path credits](../../../phase4g/lineage.json)
  for core history. The directory import alone cannot establish authorship.
  Preserve Ilya Grebnov's legacy credits and the [rights review](../../../phase4h/PROVENANCE.md).

**E remains in force** for previously rejected approaches, including G,
the eight SQLite/GIF exclusions and unconditional PDF retry. H lost
41,304 B in the matched comparison and 1,579 B in 4G's separate panel.
T lost 5,186 B on 4H transfer with three new level inversions. Keep the
[4G losses](../../../phase4g/REGRESSIONS.md) and [4H losses](../../../phase4h/REGRESSIONS.md),
including earlier linked negatives, output slack, partial stream delivery,
distribution omissions and unresolved provenance. The size-only portfolio
and any private replacement require their own evidence.

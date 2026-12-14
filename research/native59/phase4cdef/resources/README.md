# P4X1 schedule and table expansion probe

**Keep [#150](https://github.com/adnaneben/kolmo/issues/150) open.** These are untimed research checks against `f8e1b614`. They call the production table transform and planner functions in a separate executable, then test the integrated P4X1 implementation against the resulting transformed bytes. No shipping codec, registration, fixture, wrapper or queue package changed.

## A real expanding transform

[production.c](production.c) directly invokes the existing [table writer and reader](../../../../src/transforms/table.c) on 32,768 generated rows of four integers each. Input is 360,448 B. Output is 393,324 B, an expansion of 32,876 B. Decoding recovered the input byte-for-byte. This exceeds the margin of 16,384 B for older transforms. The experiment explicitly selects table v2. It makes no assertion about the production planner's choice for the raw file.

There are two distinct limits. The [format](../../../../FORMAT.md) allows flag 4 to produce up to `raw + floor(raw/8) + 16,384` bytes. The current writer subtracts a further 64 bytes. With a 128 MiB codec input ceiling, the last raw sizes guaranteed to fit are 119,290,084 B and 119,290,141 B respectively. Larger raw inputs may still have a supported actual transformed length. At the format ceiling a 128 MiB raw block can require 151,011,328 B. Those large limits are length checks only.

[admission.h](admission.h) separates malformed length fields from unsupported candidates. A valid 134,217,729 B stream at raw length 119,290,085 B must skip this experimental codec before reading data. The same field one raw byte earlier exceeds the format limit. An encoder can choose an eligible alternative deterministically. A decoder cannot change a stored codec or reject a historical frame solely because this candidate cannot process it. Full container validation remains mandatory.

## What the planner charges

[Planner rows](evidence/production.csv) use [kmem_enc_codec, kmem_enc_block and blk_dec_need](../../../../src/core/memneed.c) for codec 18. The first row uses the actual transform length. The other six evaluate formula limits without allocating those large blocks. The hypothetical block has a full raw slot, codec 18, its padded transform bound and the slot overhead from [blocks.c](../../../../src/core/blocks.c). The code does not force that choice in main. The decoder column uses its existing slack formula and the production header steps.

For the generated input, evaluating the legacy codec-only estimate on the transformed length raises it by 197,256 B. At the 32 MiB format maximum the difference is 25,264,128 B. Both are differences of estimates. An encoder block reserves against the outer length and its original codec role. Some parallel trials pass the actual stream length separately. The block's other charges, selected role and lifetimes must be considered before inferring any physical shortfall. The older 216.5 MiB measurement against a 200 MiB estimate remains a separate observation.

## Why a larger output can use less memory

[Admission rows](evidence/admission.csv) use the optimized D frame, E delta and C paired inverse with forced policy 4 or model 6. Both restored the transformed stream. These inner tests bypass automatic routing. Each arm emits one byte-identical complete frame at six successful capacities and rejects one byte below the exact frame size. The table below reports explicit heap requests above caller storage.

| Policy 4 output capacity | Observed peak | Bound | Reason |
|---|---:|---:|---|
| 393,343 | 917,612 | 4,820,079 | Raw cannot fit |
| 393,344 | 1,310,960 | 5,213,427 | Output bound allows a raw fallback. Stage 393,348 B. |
| 393,368 | 917,612 | 4,820,079 | Preferred capacity allows direct output |

Policy 4 emits 171 B and uses 533,805 B of decoder heap. Model 6 emits 1,676 B and uses 44,047,362 B. These are private P4X1 lengths without the surrounding production container. A model call on this transformed sample would cost both size and memory.

The [probe](check.c) checks the exact and one-byte-short heap and caller budgets, injected staging failures, invalid lengths, sum overflow and header saturation. When table mode is active, buffer charges include raw, the full transform buffer plus its 64-byte pad and frame storage rounded separately to eight bytes. These model a caller retaining all three. Test-specific verification copies and canaries are outside the plan. For separate encode and minimum T1 decode, publication requires a cap covering the encoder and the rounded decoder declaration. For model 6 at exact encoded capacity, the larger of those is 47,453,152 B. P4X1 itself carries no memory declaration.

Four two-thread tests force concurrent M4 scratch lifetimes for pack/pack, read/pack, pack/read and read/read. Each invocation is T1. The [D allocation tracer](../../phase4d/probe.c) and a second barrier at the model's single scratch request hold all relevant allocations simultaneously. The resulting codec peaks reach the full sum of both per-call bounds. The caller-side tests include an arbitrary 12,345 B extra charge and the rounded unused capacity of retained reader frames. In these rows the capacity column is the common backing capacity. A zero declaration means only the mixed live schedule was checked.

## Conservative batch admission

[batch.c](batch.c) extends the same admission calculation to 1, 2, 4 and 10 simultaneous T1 model 6 jobs over the real expanding table sample. Every job is charged its own raw block, padded transform bound, frame storage and codec heap. The 12,345 B outside charge appears once per schedule. Exact-cap and one-byte-short assertions pass. Selected results from [batch.csv](evidence/batch.csv) are:

| Schedule | Jobs | Buffers | Codec heap | Exact need | Rounded declaration |
|---|---:|---:|---:|---:|---:|
| pack | 1 | 1,175,744 | 44,440,702 | 45,628,791 | 47,453,152 |
| mixed | 2 | 1,959,824 | 88,488,064 | 90,460,233 | 94,906,304 |
| mixed | 4 | 3,919,648 | 176,976,128 | 180,908,121 | 189,812,608 |
| pack | 10 | 11,757,440 | 444,407,020 | 456,176,805 | 492,312,832 |
| read | 10 | 7,840,800 | 440,473,620 | 448,326,765 | 451,452,928 |
| mixed | 10 | 9,799,120 | 442,440,320 | 452,251,785 | 492,312,832 |

This is admission arithmetic, not a physical allocation run. It deliberately preserves separate caller buffers even when jobs refer to the same immutable sample, so it does not infer sharing that a production scheduler has not proved. It also has no atomic global reservation, timing, RSS, allocator overhead or worker-stack measurement. The batch evidence therefore supports conservative cap declarations only. It cannot establish a safe concurrency level on a real machine.

This is a checked plan for a specified schedule. It has no global arbitration. Before production, include all actual transform workspaces, retained worker caches, overallocated slots, index, nested wrappers, buffered I/O, stacks, allocator and runtime charges. Admit extra workers separately, record physical peaks, check capped restoration through production files and streams and resolve the legacy static QLFC capacity issue. No speed or RSS measurement was taken.

## Reproduce

On Apple arm64 all three earlier builds produced identical production and admission evidence, including four concurrent pairs. The new batch evidence was generated on Linux x86-64. Optimized, ASan/UBSan with leak detection disabled and TSan builds reproduced all three CSV files there. LeakSanitizer was not run. Independent hosted peer review is still required. Run from this directory while Claude's Mac queue is clear. The default compares all three CSVs. The optional `save` argument regenerates them. The guard stops the process group on a logged timing start. On the test Mac the sandbox denied nice, so compiler priority was unverified. Both probes and the second worker verify Darwin background QoS. Apple Clang emitted two existing warnings in the production translation unit about an ignored attribute and a constant logical operand. These tests apply sanitizer flags to the isolated P4X1 and trace code. The production comparator stays at O2 with unused sections discarded.

```sh
sh check.sh
CHECK_FLAGS="-O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all" sh check.sh
CHECK_FLAGS="-O1 -fno-omit-frame-pointer -fsanitize=thread" sh check.sh
```

The initial exploratory two-column sample shrank from 327,680 B to 262,210 B. It did not exercise expansion. The saved four-column case was selected to cover that missing condition. An initial build script used an incorrect relative source path and was fixed before the recorded checks. No data from independent validation was used.

## Legacy capacity disposition

The [codec 18 source](../../../../src/codecs/bwt_stream.c) decides whether to retain adaptive bytes before attempting the optional static QLFC trial. It will accept a slightly larger static result only if it fits the remaining caller room. Thus an adaptive length that fits both buffers can still produce different successful bytes when the static alternative fits just one. A missing optional allocation also keeps adaptive. [The default](../../../../src/codecs/bwt_stream.h) leaves the option at zero. This matches the existing [baseline Q2 observation](../../../../docs/independence/BASELINE.md). Keep that trial disabled. If retained experimentally, reserve both attempts up front, choose the canonical stream independently of caller capacity, then copy only if the winner fits. Refuse the entire attempt on required scratch failure.

Before interim production decisions, audit the actual role used in each block and the cap applied to all concurrent trials. Retain conservative decode admission until the new schedule and supported historical paths are verified. The new data provide no basis for reducing a production declaration or for treating the proposed replacement as a resolution of #150.

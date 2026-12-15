# Phase 4I controls and effective capabilities

At all three stock pins the public v12 services still depend on legacy code.
No production implementation changed. These are control identities and narrow
behaviour checks. No qualifying score follows from an available encoder.

## Reproducing the controls

- [Build receipt](build.json) records toolchain, macros, objects, exact source
  trees, all link commands, the static retry setting and both stock and private
  diagnostic binary digests. The [source table](../../../phase4h/a/paths.tsv)
  matched the current Git objects byte for byte. Its digest is in the receipt.
- [Registry and format links](registry.csv) join each production registration
  with the corresponding FORMAT §8.1 row, bound, compress, decompress and
  memory callbacks. [Source locations](sources.json) map registry symbols,
  native roles, plan types, graph nodes and options to reference lines at
  each pin. Append the path and `#L` plus line to each arm's `root`. These are
  textual cross-references, including diagnostic paths. They do not imply an
  executed call, nor do they capture all indirect calls through generic roles.
- [Existing ownership and landed blob review](../../../phase4g/CLAUDE-RECONCILIATION.md),
  [source history](../../../phase4g/lineage.json) and [historical route evidence](../../../phase4g/CODEC-INVENTORY.md)
  supply prior attribution and scope for M. Their old letter classifications
  are different from the current decision rubric. The release branches predate
  the new specialist integrations. Preserve the ordinary fallbacks there.
- [Planned probe](PLAN.md), [attempts](aliases.json), [failure record](FAILURES.md),
  [external design and proposed natural sources](EXTERNAL.md).

Use the following read-only offline check from the repository root, only
on an idle permitted machine. This validates the ledger structure, source
fingerprint, mirror assertions, option bits, hash consistency, exact comparisons
and negative controls. Archive bytes are intentionally excluded. Recomputing
their SHA-256 requires a separate fresh scratch replay.

```sh
python3 -B research/native59/phase4cdef/guard.py python3 -B research/native59/phase4i/checks/a/verify.py
```

The reproduction recipe below is for an authorized future cold replay, with
all three Git objects locally available. No package installation is required.
Keep the recorded and replayed hashes separate across platforms and compilers.
Do not start another run of a successful panel for activity.

```sh
set -eu
a=research/native59/phase4i/checks/a
guard=research/native59/phase4cdef/guard.py
d=$(python3 -B "$guard" mktemp -d)
python3 -B "$guard" python3 -B "$a/controls.py" "$d"
python3 -B "$guard" python3 -B "$a/catalog.py" "$d"
for l in 1 2 3 4 5 6 7 8 9 10
do
    python3 -B "$guard" python3 -B "$a/probe.py" "$d" "$l"
done
python3 -B "$guard" python3 -B "$a/verify.py" "$d"
for x in aliases.json registry.csv sources.json
do
    python3 -B "$guard" cmp "$a/$x" "$d/$x"
done
```

## Identity and authority

| Comparator | Source | Registered | Public write IDs | Frame or block writers | Leaf writers |
|---|---|---:|---:|---:|---:|
| M | [8e2d1502](https://github.com/adnaneben/kolmo/tree/8e2d15029a09eebb9060f473a774c944774304c8) | 27 | 25 | 20 | 11 |
| R and V | [ab747ee3](https://github.com/adnaneben/kolmo/tree/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a) | 21 | 19 | 14 | 11 |
| R0 | [a2e430fe](https://github.com/adnaneben/kolmo/tree/a2e430fed2fbc6dc357a78651cadf0e1fed611f2) | 21 | 19 | 14 | 11 |

These counts are writer **roles in FORMAT**. Six IDs can be written in both
positions. Documented opt-in routes count, even without an observed selection.
A null compressor callback can still have a public writer through direct dispatch.
A non-null callback need not have a public writer. No new wire ID is registered.

M and R differ at 57 source paths. The twelve reviewed sorting-codec files
are identical, but M's direct include closure changes `bigmem.h`. R and R0
agree on those direct inputs. The [paired source ledger](../../../phase4h/a/lineage.json)
has 13 differences on 580 shared M/R keys and one on 571 shared R/R0 keys.
The latter is a 67-byte increase on records.bin at level 5. Keep R0 as a
sensitivity control for #121 and V as an alias of R. The pinned research stack
also differs from M in API, limited decode, stream and header code. Use the
exact stock export for every baseline.

The 4H **stock control** code links an unmodified library and one separate
dispatcher trace. The restricted private replacement adapter is never called.
The CLI diagnostic links the stock library, removes both CLI reporting clocks,
refuses calibration, logs the requested tuple and requests Apple background
QoS. The untouched CLI is linked for provenance only. No results use it.
The two existing compiler warnings are the ignored optimize attribute in
audio.c and constant logical operand in graph.c. C dispatch reported by
the build does not exclude statically compiled ARM instructions. Worker
activity, platform transfer and measured memory remain unknown.

## Capability map and retention priorities

All listed shared IDs exist on M, R and R0. [Block routing](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c)
and [native role conversion](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/codecs/native.c)
are distinct from [decoder dispatch](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/decode.c).
The priorities below concern follow-up investment, not fitness to ship.
Unquantified workload frequency, historical gains on a different binary,
resource peaks and worker limits are unresolved for each row unless separately measured.

| IDs | Effective role, cost and next check |
|---|---|
| 5, 18 | P0. Public 5 is read-only. However, the [DEC64 dictionary trial](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/transforms/graph.c#L1371) can request 5 while encoding. 18 is reachable in blocks, graph leaves, trial paths and nested frames. Replace trial scoring as well as the winning codec. Require bounded sorter scratch, independent inverse, cap and cross-reader closure. Keep #150 open. |
| 0, 28, 29 | Preserve STORE for nonwins, KLZ for fast encoding, and read-only KLZH. Neither a non-null KLZH callback nor a retained probe means the planner writes 29. Tiny inputs must include framing. Test failure to beat STORE at equal capacity. |
| 24, 32, 27 | P1. KLZMA high-level parse and probes, KLZH2 sequences with KRANS or Huffman, KHUF graph leaves. Check mapped scratch, retained workers and missing warm-ups inside graph leaves. Count failed probes, charge parse cost and test disjoint buffer pressure. |
| 7, 17, 25, 26 | P1. CM models, image CM, CM over parts and line-structured GR6+ at U. Verify graph CM restriction, table costs and serial context dependence before broader routing. |
| 12, 14, 15, 21, 23, 27 | P1. GRAPH carries five leaf-only IDs, respectively order-zero RANS, optional native residual planes, plane grouping, zero runs and Huffman. RANS 14 differs from KLZH2's KRANS. Test metadata and STORE fallback for short or flat leaves. |
| 31 | P1. 8-bit KIMG predictor trial requires eligible geometry, size, pixel overlap and default sublevel. Ordinary -8 predicts bypass despite FORMAT. Test -9/U independently and compare against GRAPH, CMI and ordinary coding. |
| 16, 19, 20 | P2. FASTQ base, quality and identifier modelling, PCM residuals, and Y4M strip predictors with nested coding. Preserve header and metadata bytes. FASTA, AIFF and opaque files require separate route evidence. Playback and concurrent decode are pending. |
| M-only 52, 56 | P2. Ordinary U, gated restart JPEG and Layer III MP3. Check refusal and fallback, low rate and reservoir, metadata, progressive layout, and a losing direct probe. |
| M-only 53, 54, 57, 20/15 | P2 except PDF P1. Ultra with e, ordered SQLite database or WAL, TrueType, columnar and PDF. Verify full shared cap across nested bodies including failed layout probes. Keep #146 open. Video remains 20/0. |
| M-only 58 | P0 dependency, P2 route. 8e/9e/Ue. bzip2, GIF and TIFF LZW writes. Keep PackBits/PSD/PSB dormant writer cases separate from reader support. KBZ2's historical sort remains an independence blocker. |

### Plan types, predictors and fallback

[Planner](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/plan/planner.c)
uses sampled alternatives, including the 32 KiB graph screen and an allowance
of 1.25× plain. The text probe uses the first 64 KiB. Sampling errors, dictionary
reversals and final fallback remain different events. SQL text and XML use
shared plans. A registered transform or proposed word transform does not prove
an emitted tflag. The native role conversions are speed and speed-HC to KLZ,
LZH and eco to KLZH2, LZMA to KLZMA and HUF to KHUF.

| Plan | Meaning and output |
|---|---|
| 0 | No transform. STORE and specialist direct coders can clear a prior plan. |
| 1, 2 | Transpose with quoted and simple paths (flags 1 or 2), byte shuffle (1). A marked shuffle can lose to raw at block level. |
| 3 | Table v2 (4), requested column split (13), historical table v1 (3) reader. Charge `n+floor(n/8)+16384` for table expansion before enclosing allocations. |
| 4, 10 | Log templates or JSON token streams (5 or 10), fixed-length line classes (12). |
| 5, 6 | 16-bit image predictor (6) and structured record residual transform (7). Keep word order and row phase. |
| 7, 11 | x86 E8/E9 (8) and AArch64 (14), respecting instruction alignment. |
| 8 | Word dictionary (9), which can be discarded when the final coder changes. |
| 9 | Graph with explicit nodes and leaves, flag 0. |
| 12 on M | PDF flag 15 wraps PDX1 and child, separate from video. |

[Graph](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/transforms/graph.c)
nodes 1–7 split fields, represent decimals, concatenate streams, predict
integers (orders 0/1/2, width and normalization), split floating-point planes,
predict 8-bit image samples and represent decimal floats with exceptions.
At fast settings, large leaves can use three samples for STORE and entropy
choices. Highly concentrated leaves override the Huffman-only shortcut.
HC requires a 3% RANS gain over a different current leaf, while slower tiers
can take any strict gain. Explicit native leaves and typed Huffman are
mutually exclusive CLI options. The graph can select CM only under the
appropriate Ultra sublevel. KIMG uses spatial predictors and carried colour
channel errors. Audio may use constant, verbatim or LPC with LR/LS/RS/MS
stereo decorrelation. These controls require separate byte and decode
accounting. Neither a graph hit nor a colour header alone identifies KIMG.

[Main routing order](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/compress.c#L890)
honours explicit column splitting, removes the rebuild bit before inner coding,
checks SQLite, fonts, KCOL, PDF and SRB, then falls through to eligible MAX
segment merge or the ordinary core. New whole-frame descendants are disallowed.
The core still handles video, specialization and ordinary transform competition.
The level-2 weights path is a planning change for declared f16/bf16 parts,
plus PyTorch f32. ONNX remains an inversion control, not evidence of an
additional writer. Ultra+ has no corresponding public preset in these probes.

### Release evidence

The source check reconciles **192** filtered M paths and **172** on each RC
against both native mirrors with zero path/blob differences. All retain the
credited dependencies. M still carries version 0.0.2. R and R0 carry 0.0.3
but their formula SHA-256 is the 0.0.2 placeholder. The [published-process
instructions](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/RELEASING.md)
and [prior distribution audit](../../../phase4g/distribution/README.md)
identify the earlier local wheel's 23 extra object files on Apple and 29 on
Linux, missing project LICENSE/NOTICE in local previews, retained sorter and
raw sdist differences. CLI, tap and registry payloads on the actual RC remain
unverified. No package was built or published here. Retain all notices.

## New option evidence

The [preregistered](PLAN.md) single 4,783-byte bzip2 member yielded a
4,835-byte STORE frame in **every** case. The 180 CLI spelling checks span
10 levels and 40 distinct buffer services. All 120 stock cross-reader
calls restored exactly. All 40 clean and trace pairs matched. The CLI
settings alone distinguish the alias behaviour here. On M the six positive
spellings per level set 512. Plain and all three negative environment
values keep it clear. On R and R0 the e suffix, long extreme and environment
1 all leave 512 clear. Their 60 alias spellings are **unsupported as rebuild
services**, even though they exited successfully. M e-on and plain produce
identical archive digests at each matched level. This is a nonselection
control, with **zero** SRB hits. No inference about an internal probe
attempt follows. The [earlier eligible case](../../../phase4h/a/BASELINES.md)
is separate historical evidence.

The 560 planned codec calls plus two unscored CLI calls are diagnostic work.
The [normalized ledger](aliases.json) keeps each spelling's arguments, effective
tuple (mode, sublevel, requested threads, block request, transform flags,
memory bytes), source and wire lengths and hashes, restore hashes, matching
API and trace assertion, all three reader outcomes and decoder declaration.
In `verify.py`, `restore` expands each row using the named dictionary fields.
API details repeat under each equivalent spelling. Count those once per
(system, level, effective rebuild), never as independent observations.

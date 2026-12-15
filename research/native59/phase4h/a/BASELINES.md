# Phase 4H control audit

**Keep M, R and R0 as separate full systems.** The twelve named codec sources match, yet the main build changes one transitive header and emits a different block-stream object. The two RC sources have identical standalone codec 18 inputs and objects on this build. Keep both standalone results visible without treating them as independent votes. V points to R at reconciliation and gets no duplicate score.

[Pin, toolchain, dispatch, transitive includes, commands and SHA-256](lineage.json) · [Every source path and build recipe](paths.tsv) · [Historical comparison code](inventory.py)

| Arm | Pinned Git object | Ordinary | Rebuild | Direct APIs tested |
| --- | --- | --- | --- | --- |
| M | [8e2d1502](https://github.com/adnaneben/kolmo/tree/8e2d15029a09eebb9060f473a774c944774304c8) | 1–9, U | bit 512 | CM, LM, HM, XM |
| R, V | [ab747ee3](https://github.com/adnaneben/kolmo/tree/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a) | 1–9, U | unavailable | CR |
| R0 | [a2e430fe](https://github.com/adnaneben/kolmo/tree/a2e430fed2fbc6dc357a78651cadf0e1fed611f2) | 1–9, U | unavailable | C0 |

Ordinary lists available public levels. The capability probes use the one-shot C buffer path. The unbounded Ultra+ tier has no corresponding preset here. Keep it separate from U and Ue. The release readers are also exercised on the main direct LZ payloads by [control.py](control.py). LM uses KLZ 3, HM uses KLZH2 9 with warm-ups allowed, XM uses KLZMA 8 without the x86-only strong parse. Those are fixed native API settings, independent of the caller’s product-level label. The C controls use the unmodified direct codec 18 API with external length, only for inputs of at least two bytes. No stock direct codec offers the product memory limit. An unavailable service cannot lose on size.

## Identity and historical deltas

The inventory checked the archived bytes against Git blobs and recorded SHA-256 for all selected paths. The stream blob is `352915fd88c01387840ca04006003a02390fd181`. The direct library dependency closure has 15 project paths across five translation units. Add the production wrapper in the amalgamation to review all twelve named files, plus the byte, allocator, LZP and QLFC headers. The wrapper is outside the direct API.

* R → M changes 57 paths under `src`. Among the direct inputs only `src/algo/bigmem.h` changes. M uses a once-initialized environment check and explicit mapping policy. On Apple, the BWT arrays still go through malloc. Only large KLZMA trees opt into the new mapping policy. The main stream object's digest begins `7700f626e9` and both RCs begin `4ecbea2338`. LZP, QLFC, sorter and parallel helper objects match across the three builds.
* R0 → R changes eight paths under `src`, including KLZH2 search, graph, planner and index code. R adds the 102% close shuffle/float test for strong settings and changes small-input treatment when an integer graph already saves at least a fifth. All five direct codec 18 objects agree between RCs.
* The committed size ledgers have 580 common R/M keys, 567 identical size **and digest** pairs and 150 M additions. Ten empty cases go from 52 to 32 bytes. At level 9 code.x86 moves from 334,679 to 334,439 and exe.bin from 7,796 to 7,760. The bf16 weight entry at level 2 moves from 7,366,179 to 6,281,545. R0/R have 571 common keys, 570 identical, nine R additions and one regression at level 5 on records.bin from 18,220 to 18,287. These are comparisons of committed ledgers only.

The host reported Darwin arm64, Apple Clang 21.0.0 and GNU Make 3.81. The stock make targets used `-O3 -mcpu=native -ffp-contract=off`, assembly enabled, GPU unavailable. The runtime dispatch table reported C, while the separate Apple architecture macros enabled NEON and CRC32. This identifies build capability only. We do not establish which vector instructions ran, team sizes, physical machine qualification or speed. The Mac refused process niceness and taskpolicy changes. The C drivers required and checked background thread QoS. The stock compiler emitted the existing ignored optimization attribute and constant logical operand warnings.

## Routing and memory

[Main dispatch](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c) · [RC dispatch](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/core/blocks.c) · [Main memory declarations](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/memneed.c)

The macro expansion in all three builds is `{17,96,2,0,4<<20,0}`. This selects adaptive QLFC with static retry disabled. The driver checks the latter at compile time. All three public level tables and mode floors match. The actual block size and memory code come from each written frame. At the common 1 GiB limit, ordinary level 9 single-block witnesses carry a nominal 64 MiB block. M rounds cap decisions to a representable declaration step. Its full system also includes new frame paths and declarations.

* At level 8 the ordinary max path favors BWT for text and JSON. Other eligible inputs of at least 64 KiB compare BWT and KLZMA 1, on the whole stream through 2 MiB and a central aligned 512 KiB slice above it. When both succeed, BWT must reach 98% of KLZMA or better.
* At level 9 selected text and JSON streams enter BWT directly. The usual binary comparison requires 3% gain over KLZMA, a 100% KLZMA reach limit, and excludes transform flags 4, 5, 8 and 14 from that particular competition. Above 8 MiB an eligible 512 KiB sample can skip KLZMA at 98% or skip BWT above 103%. Raw alternatives, special paths, graph trials, Ultra and declined encodes require the actual trace. M adds the strong KLZMA pass on final x86 coding. The small-block research switch and eco text BWT switch are off.
* The public destination capacity is `2*n+4096` and the decoded destination is exactly `n`. Internal transform, sample, graph and block slots have other capacities. Let `s = floor(n/8)+16384`. Flag 4 can expand to `n+s`. The codec 18 estimate is `6*m+8 MiB` for codec input length `m`. The envelope uses a role-dependent maximum evaluated against outer length and adds `2*(n+s)+2*slot+4 MiB`. The codec 18 block decoder declares from `2*n+s+1 MiB+5*(n+s)+4 MiB` before rounding. Preserve the [expansion evidence](../../phase4cdef/resources/README.md) and [#150 counterexamples](../../phase4cdef/codec18-cap/README.md). Neither the declaration nor successful admission bounds physical peak. Reserve overlapping transforms, work copies, output, indexes, allocator and stack costs, models, workers, retained buffers and concurrent trials before claiming a bound.

## Exposed compatibility checks

These are separate generated fixtures. They contribute no comparison-panel wins. All 24 full archive encodes matched their diagnostic builds byte for byte. Of 81 stock reader calls over the 27 full and bare results, 69 restored exactly and 12 refused the two M-only rebuild formats. The adapter compares bytes and SHA-256 per successful reader. Negative codes record explicit refusal. The raw rows include every requested team, cap and result.

| Witness | Ordinary result | Additional check |
| --- | --- | --- |
| [Empty, words and curve](bounds.jsonl) | Empty at level 9 gives M 32 B and both RCs 52 B. All readers restore all three. | At level 5 the numeric curve selects an integer graph with 31 B program and directory, 409 B KLZH2 stream and 52 B outer framing. |
| [7,060 B words](bounds.jsonl) | All three write 1,100 B. The 48 B transpose metadata and 52 B outer framing enclose 1,000 B BWT. | On the same transformed input the losing KLZMA trial wrote 1,426 B. Direct raw codec 18 wrote 1,066 B. The raw and transformed codec inputs differ. |
| [16,387 B memory witness](limits.jsonl) | At level 9 all three write 2,058 B. Repeated calls, including after releasing retained buffers, match the fresh encode. | 512 MiB and one byte below 1 GiB both fail with −12. Decode accepts exactly 5,931,644 B and refuses one byte below with −12, leaving the sentinel output unchanged. |
| [7,077 B bzip2 member](rebuild.jsonl) | All ordinary level 9 arms store 7,129 B. | M 9e writes 6,086 B via 58 → 18 with flag 2. The inner stream is 5,934 B and the two envelopes plus metadata are 152 B. |
| [72,823 B generated PDF](rebuild.jsonl) | All ordinary U arms write 72,829 B. | M Ue writes 38,877 B via 20/15 → 7. Its nested 402,693 B layout yields CM 38,773 B vs trial BWT 43,312 B and GR6 38,942 B. |

Both rebuilds produced identical bytes at T1/4/10. M restored every rebuilt output. R and R0 returned −1 with no adapter output on each rebuilt frame. Keep the [two historical recovery fixtures](../../phase4cdef/compatibility/README.md) separate. A replacement used as a block codec would still leave the BZip2 reconstruction sorter dependency.

For the word case all six writers matched at exact capacity and refused one byte short. The full readers rejected truncated and extended input and a short destination. The three bare codec 18 readers rejected a one-byte truncation but **accepted an appended byte** with exact restoration. A wrapper must enforce the advertised extent. Standalone decoding has no checksum or separate destination capacity parameter. The adapter stages output until success. A guard byte does not establish that the underlying writer never modified destination storage on failure.

The trace records every observed central registry call as `[wire codec, mapped level, context thread budget, input bytes, internal capacity, returned size, input khash64, output khash64]`. A zero return is unsuccessful. Trial hashes are diagnostic fingerprints. The selected archive and all restored data use SHA-256. The trace is a list of attempts, including discarded probes. An attempt does not imply that a block was written by that codec. Paths bypassing the registry are visible only in the frame parser. The outer byte account is disjoint and the nested fields refine their parent's cost. Range-coded symbols and integrated model initialization remain jointly priced where the format has no byte boundary. No timing uses instrumentation.

## Reproduce

From a checkout containing the three Git objects, verify the stored results offline or replay into fresh scratch. The Python generator uses only the standard library, including bz2 and zlib to create new inputs. Different compression library versions can change those fixtures. The verifier checks the generated input digests, all measured fields, dispatch events modulo ordering and output identity. It checks the local replay's binary digests against its own new manifest. Archive metadata and toolchain differences can change binary hashes across builds. Preserve the recorded and regenerated manifests separately.

```sh
set -eu
a=research/native59/phase4h/a
g=research/native59/phase4cdef/guard.py
python3 -B "$g" python3 -B "$a/verify.py"
out=$(python3 -B "$g" mktemp -d)
python3 -B "$g" sh "$a/build.sh" "$out"
python3 -B "$g" python3 -B "$a/inventory.py" "$out"
python3 -B "$g" python3 -B "$a/probes.py" "$out" bounds
python3 -B "$g" python3 -B "$a/probes.py" "$out" rebuild
python3 -B "$g" python3 -B "$a/limits.py" "$out"
python3 -B "$g" python3 -B "$a/verify.py" "$out"
```

[Build script](build.py) · [C adapter](driver.c) · [Probe generator](probes.py) · [Repeated-call test](limits.c) · [Checks](verify.py)

This lane inspected production APIs, allocator, routing, memory and wrapper code and the public wire specifications. The historical codec implementation runs as a linked control. No independence or clean-room claim follows. All overlays are in scratch. The controls do not change production, claim a codec ID, test the independent holdout or establish Gate 2.

# Skipping identical nested cuts in codec 57

Research only. [Route review](ROUTES.md) covers the specialist families at [pinned main](https://github.com/adnaneben/kolmo/commit/8e2d15029a09eebb9060f473a774c944774304c8). The eight [SQLite and GIF exclusions](../../phase4b/EXPERIMENTS.md) stand. The writer, reader, defaults, wire format and existing tests in the repository remain unchanged.

## Decision rule

For an eligible Parquet or Arrow IPC file at ultra with rebuild enabled, main verifies a KCL1 layout and considers six nested frames. At each of ultra, 5 and 9 it tries stream boundaries first and ordinary segmentation second. Its strict size comparison retains the first frame on a tie. The winning layout still has to beat ordinary coding of the **original file**.

[The screen](same_cut.h) runs once per verified layout in a private [encoder overlay](overlay.py). It calls the stock stream parser with room for four segments. The parser only appends segments or extends the last one. Four slots always admit a second segment, so a result of one segment is unchanged at the actual 4,096 slots. Eligibility requires exactly one segment covering the complete layout with kind MK_DATA. The screen declines the offset-based tar marker and all packed signatures. The KCL1 prefix excludes the other ordinary header cuts, including safetensors whose little-endian header length would exceed 100 MiB. None of the three nested modes uses the level-2 tensor cut.

In this version the only read of the per-call stream-cut switch outside the wrapper is in the metadata parser. After either parser supplies one full data segment, ordinary content segmentation and all remaining coding decisions see the same data, mode, options and cap. The second coding cannot beat the first when deterministic calls succeed. A cap refusal gives the same deterministic refusal. The candidate skips the second call only for that case of identical segmentation, preserves the order of the three modes and keeps the ordinary comparison. It never infers equality from a sample, compressed length or digest.

## Untimed findings

[Whole frames](evidence/traced.csv) and [individual nested calls](evidence/traced-nested.csv) cover 21 configurations at T1 and T2. Stock, traced baseline and candidate agreed in all 42 comparisons. The stock reader recovered all 38 successful results exactly. The other four agreed on the expected error, two for memory and two for output capacity. No archive bytes were gained or lost. Ten configurations per thread count avoided the second cut, two needed both, and nine never started a nested columnar call. Across the two thread settings the baseline attempted 144 nested calls and the candidate attempted 84. The 60 omitted calls comprise 52 identical successful frames and eight identical memory refusals. These counts include repeated settings of the same file.

| Input or setting | Baseline / retained calls per encode | Complete result |
|---|---:|---|
| Four Snappy Parquet row groups | 6 / 3 | Ordinary codec 7 won at 389 bytes, including descriptor input and exact destination capacity |
| Same file, 256 MiB | 6 / 3 | All nested modes refused after subtracting layout buffers. Ordinary 389-byte frame retained |
| Same file, 512 MiB | 6 / 3 | Only the level-9 nested mode refused. Ordinary 389-byte frame retained |
| Eight Arrow batches | 6 / 3 | Ordinary codec 24 won at 4,691 bytes |
| Single 65,536-byte column | 6 / 3 | The small header joined the column. Ordinary codec 12 won at 433 bytes |
| Two 65,535-byte columns | 6 / 3 | Codec 57 won at 66,315 bytes. Level 5 supplied the 66,263-byte inner frame |
| Two 65,536-byte columns | 6 / 6 | Codec 57 won at 66,129 bytes. Ultra supplied the 66,077-byte inner frame |
| Two 65,537-byte columns | 6 / 6 | Codec 57 won at 66,140 bytes. All three pairs still differed |

The 65,535 and 65,536 controls have **identical original file sizes**, 131,738 bytes after padding. At the boundary all three retained stream cuts beat their corresponding content cuts by 287, 59 and 968 bytes respectively. A shortcut keyed to total input size could lose the best cut. The files carry different data, so differences between their complete frame sizes are not gains attributable to the candidate.

The no-rebuild ultra and level-9 rebuild controls took no codec 57 trials. The columnar route also declined plain Parquet, the marked Arrow batch, damaged footer and magic, and 63/64-byte probes. The output one byte below 389 produced `KOLMO_ERR_DSTSIZE`. One byte below the 256 MiB ultra floor produced `KOLMO_ERR_MEMORY`.

[T4 and T10](evidence/workers.csv) repeated both sides of the 65,536-byte transition and the Snappy and plain Parquet controls. All eight complete frames and [36 nested observations](evidence/workers-nested.csv) matched the T1 rows, including the SHA-256 hashes, sizes and memory figures. Thread settings are requests. These small inputs may not activate every worker. Across all **50 optimized comparisons**, 46 exact recoveries and four expected errors agreed with stock, with 108 of 180 nested calls retained.

[ASan and UBSan](evidence/checked.csv) passed eight T1 controls including Snappy, small Arrow batches and the six route-refusal files. Both traced arms agreed with the optimized stock reader and the [12 nested observations](evidence/checked-nested.csv) matched the optimized run. The sanitizer subset excludes the large boundary files and capacity variants.

## Costs and open risks

The check parses stream lengths once more even when both cuts are necessary. It uses two arrays of four 64-bit offsets and four 32-bit kinds plus local state, without a new heap allocation. This is extra work on multi-segment files. No timing, peak-memory or representative prevalence measurement was made. A skipped allocation or codec call could have suffered a transient failure on the baseline and forced ordinary fallback. Observational equality here assumes successful deterministic coding or deterministic memory refusal. The existing forced-failure hook disables the shortcut. Allocation-fault behavior and large mixed KEEP streams need independent review. Recheck the prefix argument, segment coalescing and switch usage whenever the pinned parser changes. Keep the prototype isolated.

## Reproduction

Run untimed from the checkout root, outside controlled measurements, with the pinned main object available locally. Use an empty temporary directory. Build commands use a single job. Each C driver invocation requests Darwin background QoS on the Mac.

```sh
set -eu
p=research/native59/phase4g/specialists
g=research/native59/phase4cdef/guard.py
w=$(mktemp -d)
python3 -B "$g" sh "$p/build.sh" "$w"
python3 -B "$g" python3 -B "$p/verify.py" "$w" traced
python3 -B "$g" python3 -B "$p/verify.py" "$w" workers
python3 -B "$g" sh "$p/build.sh" "$w" sanitize
python3 -B "$g" python3 -B "$p/verify.py" "$w" checked
for suffix in .csv -nested.csv
do
    cmp "$w/workers$suffix" "$p/evidence/workers$suffix"
    cmp "$w/checked$suffix" "$p/evidence/checked$suffix"
    cmp "$w/traced$suffix" "$p/evidence/traced$suffix"
done
```

The archive supplies unchanged sources, Makefile and experimental.mk. [The driver](probe.c) links either the unmodified main library or the experimental translation unit with the main architecture archive. The observed build used Apple clang 21.0.0 on arm64 Darwin with Python 3.15.2, `-O2 -ffp-contract=off` for stock and the first verification build, and `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -ffp-contract=off` for the second verification build and its architecture C sources. The separate stock generator, reader and reference remain optimized. Existing compiler warnings in audio.c and graph.c remain. Generated tests reuse the project's own Snappy encoder, with its original attribution and dependencies intact.

[Generator](cases.py) constructs required INT32 Parquet with PLAIN V1 pages and Arrow file metadata with unsigned byte columns, arithmetic sequences and SHAKE-256 bytes. Compact Thrift and FlatBuffers fields are written locally. These are development controls for Kolmo's parser, without independent external-reader validation. The marked-compression and damaged inputs intentionally test refusal. No existing fixture or outside dataset is read.

[Verifier](verify.py) compares the entire output buffer up to its exact frame length or the exact error across stock, traced baseline and candidate. It also checks T1 against T2. The unmodified reader gets the same memory limit, exact output capacity, and a one-byte-short capacity test. Every positive declaration above one byte gets a further decode refusal test one byte below that declaration. Nested bytes are compared directly before hashing. The nested CSV records main's attempts with the subset retained by the screen. The mode numbers 5, 2 and 4 denote ultra, level 5 and level 9. Cut 0 is the stream cut, cut 1 is the ordinary cut. In the whole-frame CSV `dst=0` requests the stock bound and `fd=1` means file-descriptor input. Negative nested values are errors and have no frame hash.

# kolmo — a structure-aware compressor

kolmo reads the structure of its input — tables, logs, prose, scientific records and images, executables, archives — and
stores it in a form that entropy coders compress far better, then encodes independent, checksummed blocks on every core.
It has one scale of levels, from `-1` (fastest) to `-9` (max), with `-3` (light) the default, and the context-mixing
tier `-U` (ultra) outside the scale. At every level the goal is the same: **at the speed of the leading compressor of
that class, produce smaller files.**

## Results

Every coder is Kolmo's own: no zstd, Brotli, LZ4, liblzma or xxHash in the code, the build or the bindings (container
version 12). Kolmo does not read files written by its 1.x versions (`KOLMO_ERR_LEGACY`; see Status).

21 files held out from all tuning (364 MB: the Silesia corpus files mozilla, mr, nci, osdb, reymont, samba and sao, an
OWID CSV table, a server log, a 47 MB bf16 model-weights file, a FASTQ run, two raw CIF videos, four photos and four
audio clips). Apple M5, one thread (`-T 1`), best of 5 timed runs, every output decoded and compared byte for byte.
Ratio = total input / total output; speeds in MiB/s are total input over total time, compress / decompress. The nearest
rival is the one closest in compress speed.

| kolmo level | Ratio | MiB/s | Nearest rival | Ratio | MiB/s | kolmo size vs rival |
|---|---|---|---|---|---|---|
| `-1` fastest | 1.67 | 769 / 1971 | lz4 -1 | 1.50 | 956 / 1845 | **-9.8%** |
| `-2` | 2.34 | 420 / 774 | zstd -3 | 2.08 | 418 / 1013 | **-11.1%** |
| `-3` light (default) | 2.59 | 212 / 684 | zstd -6 | 2.15 | 153 / 1013 | **-17.0%** |
| `-4` | 2.71 | 47.8 / 696 | zstd -12 | 2.24 | 52.2 / 962 | **-17.3%** |
| `-5` balanced | 2.79 | 12.4 / 670 | bzip3 | 2.79 | 13.8 / 19.9 | +0.1% |
| `-6` | 2.85 | 6.6 / 687 | zstd -19 | 2.41 | 4.8 / 838 | **-15.4%** |
| `-7` compact | 2.87 | 5.0 / 685 | zstd -19 | 2.41 | 4.8 / 838 | **-16.2%** |
| `-8` | 3.15 | 14.8 / 34.4 | bzip3 | 2.79 | 13.8 / 19.9 | **-11.5%** |
| `-9` max | 3.22 | 8.0 / 40.7 | xz -9 | 2.77 | 3.7 / 84.8 | **-14.1%** |
| `-U` ultra | 3.39 | 1.4 / 1.4 | — | | | |

The rivals are their command-line tools (lz4, zstd, bzip3, xz) on the same machine and files. In short: at every level
but 5, kolmo is 9.8-17.3% smaller than the rival of its speed class, and compresses 0.8-2.2x as fast as that rival.
Level 5 matches bzip3's ratio and decompresses 34x faster. Levels 1-7 decompress at 670-1971 MiB/s; levels 8 and 9
use block sorting and decompress at 34-41 MiB/s (xz: 85). Blocks are independent, and since 0.0.2 the match finders
of levels 4-9 also use several threads inside a block, so both directions scale with cores: on 10 cores level 3
compresses at 433 MiB/s, level 7 at 13.0 and level 9 at 22.0 (xz -9 -T0: 3.7), with output identical at any thread
count. Figures for the 1.x line (measured with its library coders, on other data) are in
[`benchmark/BENCHMARKS.md`](benchmark/BENCHMARKS.md), marked as such. How we weigh a ratio gain against a speed loss is
in [`benchmark/TRADEOFFS.md`](benchmark/TRADEOFFS.md).

## How it works

| Data | Model |
|---|---|
| Tables (CSV/TSV) | Columns become typed streams. Numeric columns are exact decimals at a common scale, predicted per block by raw, delta, delta within an entity (e.g. country), **delta-of-delta** and **third-order** within an entity (for counters and steady trends), or a discovered **formula of other columns** (`y = k·a/b`, change and % change): 51 formulas on the OWID energy table. Quoted fields, short rows and odd values are lossless. |
| Logs | Lines are split into **templates and variables**; timestamps, IPs and IDs become integer columns ("skeleton" columns). |
| Fixed-width text | Lines that come in a few fixed lengths (chemistry and geometry files, fixed-width reports) are stored **column by column per line length**: a line scan and a transpose, several times cheaper than templates. Files that use it carry container version 8. |
| Prose and markup | Level 3: blocks of up to 6 MiB, each coded with KLZH2 over the whole block. Level 5: KLZH2 level 7 (block sorting of the plain text with `-DKOLMO_ECO_TEXT_BWT=1`). Level 7: frequent words become 2-byte codes from byte values the block never uses, then KLZH2 level 9 over blocks of up to 128 MiB. |
| Decimal doubles | Float64 arrays whose values were written in decimal (`.npy` tables, raw arrays, the columns inside pickle, `.npz` and `.mat` files) are stored as **integers over a power of ten per column**, with missing values as a tag and anything else kept verbatim. |
| Scientific binary | **Fixed records** (period found by self-similarity; fields of 1/2/4/8 bytes stored raw, as deltas, as dictionary tokens, or as multiples of a discovered quantum with exact bit corrections) and **16-bit images** (byte order, row stride and predictor found automatically). |
| Executables, archives | x86 call/jump transform; each tar member gets its own model. |
| Coders | All Kolmo's own (no zstd, Brotli, LZ4, liblzma or xxHash): KLZ (level 1), KLZH2 (levels 2-7), BWT (LZP + libsais-derived suffix sorting + QLFC, in C) and KLZMA (levels 8-9), khuf Huffman leaves, and an integer **context-mixing** coder (ultra: orders 1–7, words, columns, indirect contexts, bit histories, neural mixing, APMs), best per block. |
| Container | Independent blocks with an index, so any byte range decodes alone. a 64-bit checksum per block (`kolmo_khash64`, Kolmo's own) and CRC32C over the header and index: corrupt input is reported, never returned as data. Blocks compress and decompress in parallel, so throughput scales with cores. |

All prediction that must agree between encoder and decoder is integer or plain IEEE double without fused multiply-add
(`-ffp-contract=off`), so **Intel and Apple-silicon builds produce byte-identical files** and decode each other's output.

## Levels

One scale, each level smaller and slower than the one before (levels 8-9 decompress about 10x more slowly) (the full contract is `docs/LEVELS.md`):

| Level | Name | Letter | Long option | What it is for | 0.0.2 engine |
|---|---|---|---|---|---|
| `-1` | fastest | `-F` | `--fastest` | data that is read or sent right away | KLZ, minimal analysis |
| `-2` | | | | | fast KLZH2 parse, minimal analysis |
| `-3` | light | `-L` | `--light` | **the default**: everyday storage and transfer | KLZH2 3 with analysis |
| `-4` | | | | | KLZH2 5 with hc's planning |
| `-5` | balanced | `-B` | `--balanced` | lowest storage cost at moderate CPU | KLZH2 7 |
| `-6` | | | | | KLZH2 8 |
| `-7` | compact | `-C` | `--compact` | archives with fast reads | KLZH2 9 |
| `-8` | | | | | block sorting (BWT) for every block |
| `-9` | max | `-X` | `--max` | the smallest output that still decompresses at practical speed | BWT for text; KLZMA or BWT otherwise |
| `-U` | ultra | | `--ultra` | coldest archives: about as slow to decompress as to compress, ~1 GB+ of memory | context mixing |

`--level N` (1..9, or `ultra`) is the long form; when several level options are given, the last one wins. What a level
runs may improve between releases; its place on the scale does not change. The library's table
(`kolmo_params_for_level`) is shared by the command line and the Python and Rust bindings, so a level gives the same
bytes everywhere.

**Rebuilds: `e` after any level** (`-9e`, `-Ue`, `-1e` … ; also `-e` alone for the default level, `--rebuild`, xz's
`--extreme`, or `KOLMO_REBUILD=1` in the environment). Compressed data found inside the input (deflate, bzip2, LZW
and the like) may then be coded as its decoded content plus a recipe that rebuilds it byte for byte, where a rebuild
route takes it. A file without such data gives the plain level's bytes at the same speed. Otherwise the output is never
larger than the plain level, stays within the level's memory cap and `-M`, and does not depend on the thread count;
rebuilt parts may decode more slowly, and decoding them needs 0.0.3 or later. The routes land one by one
(`CHANGELOG.md`); until a route takes a file, `-Ne` writes exactly what `-N` writes. The routes: `-Ue` codes SQLite databases,
fonts, and Parquet (uncompressed or Snappy pages) and uncompressed Arrow IPC files column by column; `-8e`, `-9e`
and `-Ue` rebuild bzip2, LZW and PackBits streams; and `-Ue` codes PDFs: `kolmo -Ue file.pdf` codes the file's Flate,
LZW and (some) JPEG streams as their content. Measured on 13 PDFs it takes: 0.30 to 0.79 of `-U`'s size (0.685 in
total); encoding 2.4 to 4.0 times slower; decoding with one thread at 0.14 to 0.62 of `-U`'s speed on 12 of them
(29 s against 4 s at worst), less so with more threads; and with ten threads up to 3.8 times `-U`'s peak memory to
encode and 5.8 times to decode (about 1 GiB), which `-M` bounds. A PDF the route does not take costs nothing. As with
xz's `-e`, the switch
stays on when a later option changes the level. Library: `transforms |= KOLMO_T_REBUILD`; Python `rebuild=True`;
Rust `Level::MAX.rebuild()`. The rules are in `docs/ACCEPTANCE.md` (section 3c).
At levels 8 and 9, `e` also merges neighbouring tar members and content runs that share content into one block (-9e
against -9: mozilla -3.85%, samba -1.48%). Where it merges, encoding takes longer and peak memory can be about twice
plain -9's (mozilla, one thread: 583 against 285 MiB), within the level's cap and `-M`.

Ultra is left out of the speed benchmarks because it runs at well under 1 MB/s. `-U --codec-level 2` goes further for
ratio at the cost of decode speed: numeric graph leaves may also use context mixing when that is smaller (measured −11%
to −15% on integer series such as sensor and ECG samples, about −2% on a mixed numeric corpus), and those blocks then
decode at context-mixing speed. Plain `-U` is unchanged; any decoder reads both. At `-U`, a FASTQ file of up to 128 MiB
is also coded by stream family (names, bases, qualities, each with its own model; `src/experimental/KFAM.md`) and that
coding is kept when smaller: 25% smaller on three Illumina runs, and such files decode in seconds (7 to 25 MB/s)
instead of at context-mixing speed.

`--native-leaf` (level 3; C API: `transforms |= KOLMO_T_NATIVE_LEAF`) codes integer-series residuals with Kolmo's
native plane-context leaves when that is smaller: measured −11.3% on 180 MB of ECG and numeric columns from the
holdout sources (ECG −11.9%, power −9.8%), and such files decode about 1.5–2.6× slower than plain level 3 (2.3× on that
data, about 580 MB/s on Apple silicon).

Expert options adjust a level: `--block-size MiB`, `--analysis none|minimal|quick|full`, and `--codec-level N` (the
engine's own level for the chosen tier; with `-U`, 1 = context-mixing model 1 only, faster).

Ultra sizes its context-mixing tables to the block: about 16 times the block (a 10 MB file decodes in about 200 MiB;
`--x-tables=full` restores rc2's tables of up to 5.4 GiB, slightly smaller on text). On Linux the tables use transparent
huge pages.

### Memory

`-M SIZE` / `--memlimit SIZE` (or `KOLMO_MEMLIMIT`) sets one limit for compressing and decompressing: `512M`, `8G`,
`50%` of RAM, `auto` (the default: 50% of RAM, or of the container's limit) or `max`. Kolmo adapts how much runs at once
to the memory that is actually free (it waits instead of swapping, and speeds up again when memory frees), but **the
output never depends on it**: the same input and settings give the same bytes on every machine. Only an explicit size
changes the output, so that it decodes within that size: levels 8, 9 and ultra then use smaller blocks and ultra
smaller tables. Every file declares what it needs to decode; a decoder with less stops before allocating anything, with the
figure (`needs 4.7 GiB to decode (limit 2.0 GiB); run with --memlimit 5G or --memlimit max`). Floors: levels 1-4
64 MiB, 5-7 256 MiB, 8-9 1 GiB, ultra 256 MiB. Details: `docs/MEMORY-MODEL.md`.

### Columnar decode (tables)

A table block can be decoded straight to **typed columns** — numeric columns as 64-bit integers at a common scale
(plus a validity flag per cell), text columns as offset/length into the block's bytes — skipping CSV row reassembly
and decimal formatting (`tbl2_columns` / `exp/colbench.c`). An analytical reader (Arrow, DuckDB, pandas) that would
otherwise decompress to CSV and re-parse reaches typed values about **3× faster**, and the columnar path is 1.2–1.4×
faster than full row decode on its own. The default lossless round trip is unchanged.

### Dictionaries and trained profiles: removed

Dictionaries and trained profiles were built on the zstd and Brotli dictionaries of earlier versions. This build has
only Kolmo's own coders (container version 12), so they are not available: their command-line options were removed in
0.0.2 (each prints a one-line hint and exits with status 2), the Python and Rust dictionary calls were removed, and
the C calls report `KOLMO_ERR_UNSUPPORTED`.

### Targets (`--target`)

Instead of a level, say what matters; Kolmo picks the setting per 16 MiB chunk that is cheapest under it, from trial
compressions of the chunk and a table of calibrated speeds:

```bash
./build/kolmo --target 'decode>=1GB/s' in          # smallest output that decodes at 1 GB/s per core
./build/kolmo --target 'cost:cloud=12' in          # storage for a year + CPU, benchmark/TRADEOFFS.md model 3
./build/kolmo --target 'cost:link=100Mbit' in      # compress + transfer + decompress time
./build/kolmo --target 'cost:size/1e9*0.02 + enc*1e-5' -v in   # any formula of size, n, enc, dec
./build/kolmo calibrate                              # measure this machine (~/.config/kolmo/calibration)
```

The output is an ordinary frame. How close the choices come to the best fixed setting is measured in
`benchmark/rc3/features-a/RESULTS.md`.

### Streaming (large inputs)

For inputs too large to hold in memory, `--stream` (or `--stream=SEGMiB`) compresses a stream of
independent frames — each a normal container for one segment — so compress and decompress run in
**bounded memory** (one segment, not the whole file) and work on pipes. On a 47 MB input, one-shot
compression peaks at ~114 MB of RAM; streaming at 4 MiB segments peaks at ~32 MB, and decompression
at ~11 MB. `-d` detects a streamed file automatically. The library API is `kolmo_stream_compress` /
`kolmo_stream_decompress` (file descriptors in and out).

For archival jobs with less available memory, build the optional CLI with
`make build/kolmo-cm20` and run `./build/kolmo-cm20 -U -T 1 input -o output.kolmo`.
It uses smaller context-mixing tables when encoding. The standard decoder reads these
files. The encoder setting controls table size; total process memory also depends on
input, output buffers, other codecs and worker count.

### Decoder limits

C callers can use `kolmo_decompress_limited` with a `kolmo_decode_limits` structure to bound the
original size, raw block size and block count of a frame (each zero field disables that limit; exceeding one returns
`KOLMO_ERR_LIMIT`) and the memory (`max_memory`: 0 = auto, `KOLMO_MEM_MAX` = none; a frame that declares more returns
`KOLMO_ERR_MEMORY` before anything is allocated, `kolmo_decode_memory` gives its figure). `kolmo_check_frame` runs the
same checks before the caller allocates the output buffer. Calls without limits use auto.

## Install

| | Install | Package |
|---|---|---|
| CLI (macOS, Linux) | `brew install adnaneben/kolmo/kolmo` | [adnaneben/homebrew-kolmo](https://github.com/adnaneben/homebrew-kolmo) |
| Python 3.8+ | `pip install kolmoc` | [kolmoc on PyPI](https://pypi.org/project/kolmoc/) |
| Rust | `cargo add kolmo` | [kolmo on crates.io](https://crates.io/crates/kolmo) |

- **Homebrew** builds the `kolmo` command from source in a few seconds. It needs nothing else: Kolmo has
  no third-party codec library.
- **Python:** the package is published as `kolmoc` because `kolmo` was already taken on PyPI, but you still
  `import kolmo`. Prebuilt wheels cover Linux (x86-64, aarch64) and Apple silicon Macs
  (macOS 11 or later). Other platforms, Intel Macs included, build the sdist, which needs a C compiler and
  takes about a minute.
- **Rust:** the crate compiles the C core in `build.rs` and links it statically. It needs a C compiler at
  build time.
- **No codec libraries.** From 0.0.1 every coder is Kolmo's own (KLZ, KLZH2, KLZMA, khuf, BWT, context mixing,
  kimg and the audio, video and FASTQ coders). The packages need only a C compiler.

Usage for each binding is in [`bindings/python`](bindings/python/README.md) and
[`bindings/rust`](bindings/rust/README.md). To build the CLI and library from source, see below.

## Build and use

The examples below run the source build (`./build/kolmo`). After `brew install`, the same commands work
with plain `kolmo`.

```bash
make                                  # build/kolmo, build/kolmobench, build/kolmotest (Linux, macOS; gcc or clang)
make check                            # levels, command line, resource failures, concurrent callers, round trips
./build/kolmo in.csv                  # compress to in.csv.kolmo at level 3 (light); the input is kept
./build/kolmo -9 in.csv               # level 9 (max); -1 .. -9, -U ultra; -T threads, -M memlimit
./build/kolmo -9e in.tar              # level 9 plus rebuilds of compressed data inside the input (e on any level)
./build/kolmo -d in.csv.kolmo         # decompress to in.csv (streamed and concatenated input detected)
./build/kolmo -d in.csv.kolmo -o back.csv   # another output name; -c writes standard output
tar cf - dir | ./build/kolmo -5 > dir.tar.kolmo     # pipes: no FILE reads standard input, writes standard output
./build/kolmo --stream huge.csv       # bounded memory, any size (--stream=N for N-MiB segments)
./build/kolmo --range 1000000:4096 in.csv.kolmo     # 4 KiB at offset 1,000,000 without decoding the rest
./build/kolmo -t in.csv.kolmo         # test;  -l lists sizes, ratio, engine and checksum
./build/kolmo -V                      # version and container version
./build/kolmobench -o results.tsv file      # in-memory benchmark (compare rivals with their own CLIs)
```

Conventions follow gzip, xz and zstd: inputs are kept (`--rm` removes them after success), an existing output is not
overwritten without `-f`, outputs are written to a temporary file and published atomically with the input's
permissions and modification time, combined short options work (`-dc`, `-9T4`), and `--` ends the options. Exit status:
0 success, 1 error, 2 usage error; with several files, processing continues after an error. `kolmo -h` lists every
option. Subcommands (`calibrate`, `cat`, `grep`, `archive`, `extract`, `contents`, and `--index`) are recognised only
as the first argument; a file of that name is compressed with `kolmo -- NAME` or `kolmo ./NAME`.

### Upgrading from 0.0.1

0.0.2 replaced the modes with levels and removed the old options (each prints a one-line hint and exits with status 2):

| 0.0.1 | 0.0.2 |
|---|---|
| `kolmo -m speed in out` | `kolmo -1 in -o out` (`-F`) |
| `kolmo in out` (balanced, the default) | `kolmo in -o out` (level 3, `-L`, the default) |
| `-m eco` / `-m hc` / `-m ratio` | `-5` (`-B`) / `-7` (`-C`) / `-9` (`-X`) |
| `-x` | `-U` |
| `kolmo -d in out` | `kolmo -d in -o out` |
| `-s`, `-S N`, `-r OFF:LEN` | `--stream`, `--stream=N`, `--range OFF:LEN` |
| `-l N`, `-B MiB`, `-q` / `-Q` / `-n` | `--codec-level N`, `--block-size MiB`, `--analysis quick` / `minimal` / `none` |
| `kolmo a` / `x` / `l` | `kolmo archive` / `extract` / `contents` |

`-B`, `-l`, `-q` and `-t` now mean `--balanced`, `--list`, `--quiet` and `--test`. Files are unchanged: container
version 12, so 0.0.1 reads 0.0.2 output and 0.0.2 reads 0.0.1 output.

Needs only a C compiler. There is no third-party codec library and no `vendor/` directory: every coder is in
`src/algo` and `src/codecs`. The BWT coder is ported from libbsc and its suffix sorter is taken over from libsais;
both are Apache-2.0 and listed in `NOTICE`. The exact rebuilds of deflate, bzip2, Snappy and progressive JPEG streams
follow the code of the encoders they reproduce (zlib and puff, libbzip2, snappy, libjpeg); those parts keep their
permissive licences and are listed in `NOTICE` too.

On a Mac: `bash mac/setup.sh` once, then `bash mac/bench.sh` for the full benchmark and `bash mac/tune.sh` for an
overnight genetic search of the build-time settings (`tune/ga.py`).

## Use with tar

Kolmo works as tar's compression program and in pipes written for xz or gzip:

```bash
tar -I 'kolmo -6' -cf src.tar.kolmo src/             # GNU tar: create
tar -I kolmo -xf src.tar.kolmo                       # GNU tar: extract (tar adds -d)
tar --use-compress-program='kolmo -6' -cf src.tar.kolmo src/   # bsdtar (macOS): create
tar --use-compress-program='kolmo -d' -xf src.tar.kolmo        # bsdtar: extract (bsdtar adds nothing)
tar -cf - src/ | kolmo -6 | ssh host 'kolmo -dc | tar -xf -'   # pipes
```

Level 6 is the xz replacement. On Silesia (211,947,520 bytes as one tar), it is smaller than `xz -9` and decodes
8.6x faster:

| | Ratio | Compress | Decompress |
|---|---|---|---|
| `kolmo -6` | **4.367** | **8.8 MiB/s** | **1463 MiB/s** |
| `xz -9` | 4.346 | 5.1 MiB/s | 169 MiB/s |

Method: lzbench 2.4.1, one thread, Apple M5 (arm64), every round trip checked byte for byte; Kolmo through a plugin
whose output matches the CLI byte for byte. `tar -cf - silesia | kolmo -6` writes the same 48,535,166 bytes as
`kolmo -6 silesia.tar`. x86-64 runs are pending. On all cores, Kolmo's decoder scales further; xz's barely does.
On the same machine on 2026-11-23, `xz -9 -T1` (XZ Utils 5.8.4) wrote 48,755,768 bytes: Kolmo's file is 220,602 bytes
(0.45%) smaller.

The xz and gzip flags that scripts pass (`-c -d -k -f -t -q -v -T -M`, `-dc`, `-0`, `-9e` (level 9 plus rebuilds),
`--best`, `--fast`, `--stdout`, `--decompress`, `-dcf` pass-through, `-` for standard input) and the few that differ are in
[`docs/XZ-COMPAT.md`](docs/XZ-COMPAT.md). Two differences matter most: inputs are kept by default (`--rm` removes them,
as xz and gzip do), and the default level is 3, not 6. A pipe larger than 256 MiB is compressed in 256 MiB segments,
so `tar -I kolmo` of a large tree runs in bounded memory.

## Status

0.0.2, the second release of the renumbered line: the level model and the new command line (`docs/LEVELS.md`,
`CHANGELOG.md`), decoder hardening and threaded match finders. The frame format is unchanged from 0.0.1 (container
version 12). The 1.x line (1.0.0 and 1.0.1, now yanked) used library coders (zstd, Brotli, LZ4, liblzma); 0.0.x
uses only Kolmo's own and writes container version 12, specified in `FORMAT.md`. **Every later release reads what
0.0.1 and later write** (`COMPATIBILITY.md`, checked in CI against a frozen corpus of 368 frames). Output is
byte-identical across x86-64 and Apple silicon. The decoder is fuzzed (harnesses in `fuzz/`, run under ASan/UBSan in CI); corrupt input is reported, never
returned as data. `RELEASING.md` describes how to cut a release.

### Files written by Kolmo 1.x

0.0.x does not read them: it reports `KOLMO_ERR_LEGACY` ("written by an earlier Kolmo (1.x or a release candidate)
that used library codecs") rather than returning wrong data. To move such a file, decompress it with kolmoc 1.0.1,
which stays installable from PyPI by its exact version (pip warns that it is yanked; that is expected), then
compress it again. Keep `CZN_OLDTBL=1` on the decompress line: 1.0.x cannot otherwise read its own tables that hold a
field over 64 KiB (for example a log line that long), and the variable does not change the output for other files:

```bash
python3 -m venv kolmo1 && kolmo1/bin/pip install kolmoc==1.0.1
CZN_OLDTBL=1 kolmo1/bin/python -c 'import kolmo,sys; open(sys.argv[2],"wb").write(kolmo.decompress(open(sys.argv[1],"rb").read()))' old.kolmo plain
kolmo plain -o new.kolmo
```

Dictionaries, `kolmo train` and trained profiles are not available since 0.0.1: they relied on library coders.

## Layout

```
src/kolmo.h        the public API      src/kolmo.c   the library: includes the parts below (docs/LAYOUT.md)
src/api, core      entry points; container, blocks, thread pool, encoder, decoder, streams
src/plan           analysis and plan per block      src/transforms   table, log, lines, sci, word, graph, ...
src/codecs         one file per block codec (kolmo_codec table)    src/algo, arch   algorithms; CPU kernels by ISA
src/cli/cli.c      command line          bench/kolmobench.c   benchmark          tests/kolmotest.c   tests
tune/ga.py         genetic tuning        mac/              Mac scripts
bindings/python    PyPI package kolmoc   bindings/rust     crate kolmo        packaging/homebrew  brew formula
```

## Licence

Apache-2.0 (see LICENSE). Code ported or adapted from libbsc, libsais, zlib, bzip2, snappy and libjpeg keeps its
original copyright and licence (see NOTICE, which also carries those licences' texts).

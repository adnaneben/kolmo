# Block-sorting pipeline: behavioural baseline, performance reference and architecture map

Status: living document of the native algorithm independence programme (owner decision for 0.0.3: every production
implementation derived from libsais or libbsc is replaced by an independent one). It lands in sections; each section
says whether it is complete.

| Part | Content | Status |
|---|---|---|
| 1 | Interfaces, call graph, integration points, shared-file ownership | **this push** |
| 2 | Memory per block size, stage and worker count (declared and measured), scratch lifetimes, threading | pending |
| 3 | Test vectors, corpora, harnesses (round trip, determinism T1-T16, optional byte identity) | tooling in this PR; text pending |
| 4 | Per-stage CPU time, throughput, latency, peak memory at T1/T4/T10 (informal) | pending |
| 5 | Data statistics: LZP hit rates, runs, BWT output entropy, QLFC symbol statistics | pending |
| 6 | History, rejected experiments, known bottlenecks | pending |
| 7 | Theoretical ceilings per stage | pending |
| 8 | Retirement of codecs 5 and 18: rejection tests and fixtures | pending |
| 9 | Provenance and removal checklist | pending |
| 10 | Open questions | pending |

## How to read this document

**What it is.** A description of what today's implementation does, measured from the outside: its interfaces, the
mathematical conventions it computes, where the rest of Kolmo depends on it, what it costs in memory and time, and
what its data looks like. It is a baseline to compare against and a map of the integration points a replacement
must reconnect.

**What it is not.** Since the owner's scope change of 2026-12-13, backward compatibility with 0.0.1/0.0.2 and byte
identity with today's output are **not** required. A replacement may redesign the stream completely, with new models,
tables, constants and entropy coders (KRange, rANS, ...); libbsc's tables are an external comparison only. Codec 59
is provisionally reserved for the new block-sorting codec (one id for block and graph leaf, with a versioned internal
payload); codecs 5 and 18 retire after qualification with explicit, actionable errors (part 8). Nothing here
constrains the new format beyond part 8.

**Clean-room rule.** The document states contracts, conventions, parameters, measured behaviour and data; it contains
no code from the derived files and no description of their internal structure. The test vectors are black-box outputs
of the current implementation. FORMAT.md §22 and `tests/format_tables/qlfc.json` are the existing normative
description of the codec 18 stream; they are cited, not copied.

**Names.** KSA (suffix array), KBWT (forward and inverse transform), KLZP, KQLFC (or its successor model), KRC (or
another entropy coder) are the replacements. "Reference" means today's implementation.

---

## Part 1. Interfaces, call graph, integration points, ownership

### 1.1 The stages and their files today

| Stage | Today | Derived from | Entry points (public, `kolmo_*`) |
|---|---|---|---|
| Suffix sorting + forward BWT with sampled indexes | `src/algo/sais/sais.c` | libsais 2.12.1 | `kolmo_sais_bwt_aux` |
| Inverse BWT | `src/algo/sais/sais.c` | libsais 2.12.1 | `kolmo_sais_unbwt_aux`, `kolmo_sais_unbwt` |
| LZP | `src/algo/lzp.c` | libbsc 3.4.0 | `kolmo_lzp_compress`, `kolmo_lzp_decompress`, `kolmo_lzp_num_blocks` |
| QLFC (static and adaptive models) with coder-block framing | `src/algo/qlfc.c`, `qlfc_model.h`, `qlfc_tables.h` | libbsc 3.4.0 | `kolmo_qlfc_compress`, `kolmo_qlfc_compress_min`, `kolmo_qlfc_decompress`, `kolmo_qlfc_num_blocks` |
| Binary range coder | `src/algo/rangecoder.h` (header only, used by QLFC) | libbsc 3.4.0 | none (static inline) |
| Codec 18 stream glue and codec 5 block format, adler32 | `src/codecs/bwt_stream.c`, `bwt_stream.h` | libbsc 3.4.0 (block format, BWT wrapper) | `kolmo_bwt_compress`, `kolmo_bwt_decompress`, `kolmo_bsc_compress`, `kolmo_bsc_decompress`, `kolmo_bsc_block_info`, `kolmo_adler32` |
| Codec registry entries for 5 and 18 | `src/codecs/bwt.c` (included by `src/kolmo.c`) | libbsc (listed in NOTICE) | `codec_bwt5`, `codec_bwt` |
| GPU suffix sort (not built) | `src/arch/metal/cubwt_metal.c`, `sa.metal`, `sa_metal.m`, `src/core/hetero.c` | mirrors libcubwt's C API (provenance review, part 9) | `libcubwt_*` shims, `kolmo_metal_*` |

Kolmo-owned files the stages use: `src/algo/par.c`/`par.h` (fork-join helpers, crew and barrier), `src/algo/bytes.h`
(little-endian loads/stores, bit scans, the `KB_*` codes), `src/algo/bigmem.h` (large-array allocation).

### 1.2 Stage contracts

Return codes everywhere are the `KB_*` codes of `src/algo/bytes.h`: 0 OK, −1 bad parameter, −2 out of memory,
−3 not compressible, −4 not supported, −5 unexpected end of block, −6 data corrupt. Every entry point takes a
`threads` count (≤ 1: the caller's thread only); **no output byte depends on it** (part 2 states the threading
contract, part 3 the tests).

**Forward BWT with sampled indexes** (`kolmo_sais_bwt_aux(T, U, A, n, r, I, threads)`).
- In: `T[0..n)`, `n ≥ 0`; `r` a power of two ≥ 2; `A` caller scratch of `n` int32; `U` may equal `T` (in place).
- Out: `U[0..n)` the BWT without the end marker, `I[0..(n−1)/r]` (`(n−1)/r + 1` entries; 1 entry for `n ≤ 1`).
- Returns 0; −1 for a NULL pointer, `n < 0`, `r` < 2 or not a power of two; −2 when its own allocations fail.
- `n = 0`: `I[0] = 0`. `n = 1`: `U[0] = T[0]`, `I[0] = 1`.
- Internal allocations besides `A`: per-thread state and buckets (part 2 measures them).

**Conventions (the mathematical object it computes).** Append an end marker `$` smaller than every byte to `T` and
sort the `n + 1` suffixes of `T$` (equivalently: the suffixes of `T` with a proper prefix sorting before its
extensions, plus the empty suffix first). Row `j` (0..n) is the `j`-th smallest; row 0 is the empty suffix. The full
last column is `L[j] = T[p−1]` for the suffix starting at `p > 0`, and `$` for `p = 0`.
- `U` is `L` with the `$` removed (so `U[0] = T[n−1]`, the byte before the empty suffix).
- `I[0]`, the **primary index**, is the row of the suffix starting at 0 (the row whose `L` is `$`), in `1..n`.
- `I[t]` for `t ≥ 1` is the row of the suffix starting at `t·r`, in `1..n`.
- Codec 18 stores `I[1..k]` as written; codec 5 stores `I[t] − 1` (libbsc's convention).

This object is unique for given `T` and `r`, independent of the algorithm. `tests/independence/oracle.c` computes it
by prefix doubling from the definition; the vectors (part 3) were checked against the oracle at every size.

**Inverse BWT** (`kolmo_sais_unbwt_aux(U, T, A, n, r, I, threads)`; `kolmo_sais_unbwt(U, T, A, n, i, threads)` is the
same with `r = n` and `I = {i}`).
- In: `U[0..n)`, `r = n` or a power of two ≥ 2, `I[0..(n−1)/r]`, `A` caller scratch of `n + 1` int32; `T` may equal
  `U`.
- Returns 0; −1 for NULL, `n < 0`, a bad `r`, any `I[t]` outside `1..n` (for `n ≤ 1`: unless `I[0] = n`); −2 out of
  memory.
- Behaviour on a wrong but in-range index set: returns 0 with other bytes (no error). Decoders must not rely on it
  for integrity; the container checksum catches it (FORMAT §22.6 permits decoders that ignore the samples).
- Mathematics: LF mapping over `L` with the marker at row `I[0]`; the samples only let `k + 1` chains run in parallel.

**Suffix array.** No entry point today (the libsais subset has none: the suffix array is never materialised outside
the sorter). The conformance interface has an optional `sa` slot with the convention above (`n` entries, the empty
suffix excluded) for a KSA that does expose one; the vectors carry its hash.

**LZP** (`kolmo_lzp_compress(in, out, n, hash_bits, min_len, threads)`).
- In: `hash_bits` 10..28, `min_len` 16..255 (others: −1). Out capacity `n` (the result is always `< n`).
- Out: `nblocks u8`, then for `nblocks > 1` a table of `(raw size, coded size)` little-endian int32 pairs, then the
  blocks; a block whose coding does not shrink is stored (`coded = raw`). Returns the size, or −3 when the result
  would not be smaller than `n`, or −2.
- Block count from `n` alone (`kolmo_lzp_num_blocks`): 1 below 256 KiB, then 2, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96,
  128 blocks from `n ≥ b²·64 KiB` (2 blocks from 256 KiB, 8 from 4 MiB, 32 from 64 MiB, 48 from 144 MiB). Each block
  starts with an empty table: blocks are independent.
- Decoder (`kolmo_lzp_decompress(in, in_size, out, out_cap, hash_bits, min_len, threads)`): returns the decoded size
  or a negative code; every read and write is bounds-checked; accepts `min_len` from 4.
- The decoded semantics (hash of the last four bytes, the escape byte, length coding) are FORMAT §22.7.

**QLFC** (`kolmo_qlfc_compress_min(in, out, n, coder, min_block, threads)`; `kolmo_qlfc_compress` is `min_block = 0`).
- In: any bytes (in the pipeline: the BWT output); `coder` 1 static or 2 adaptive (others: −1); `min_block` 0 or a
  byte count. Out capacity `n + 64`.
- Out: `nblocks u8`, then for `nblocks > 1` a `(raw, coded)` int32 table, then the coder blocks; a block that does not
  shrink is stored. Returns the size, −3 (including `n < 1`, and in practice tiny inputs), or −2.
- Coder-block count: as LZP's from `n`, capped at `max(1, n / min_block)` when `min_block > 0`. Codec 18 passes
  `min_block` = 4 MiB, so its blocks are ≥ 4 MiB: 1 block below 8 MiB, 2 at 8-12 MiB, 32 at 128 MiB.
- Decoder (`kolmo_qlfc_decompress(in, in_size, out, out_cap, coder, threads)`): decoded size or a negative code.
- The decoded semantics (range decoder, counters, mixers, MTF header, rank/run coding, every table and constant) are
  FORMAT §22.2-22.5 and `tests/format_tables/qlfc.json`.

**Range coder** (header-only today). Binary arithmetic coder with 12-bit probabilities of a 0 bit, 32-bit range, 16-bit
little-endian output words, carry propagation with a cache word and pending 0xFFFF words, a 3-word decoder start and a
3- or 4-word encoder flush; the encoder refuses (−3) once its pending output reaches capacity − 16. The decoder
behaviour is FORMAT §22.2. The conformance interface exposes it as an `rc` slot (bits and probabilities in, bytes
out) so a new entropy coder can be benchmarked on its own.

**Codec 18 payload** (`kolmo_bwt_compress(in, out, cap, n, params, threads)`).
- In: `n ≥ 2`; `params` = LZP bits and minimum (LZP off when the minimum is 0), coder, aux-interval log2 (0: default
  rule), minimum QLFC block (0: default split), static fallback percentage. Codec 18 always passes the defaults
  `{17, 96, adaptive, 0, 4 MiB, 0}`.
- Out: the stream of FORMAT §22.1 (`flags | [lzp bits | lzp min] | primary index | rlog | k | k samples | QLFC`).
  Returns its size, or −3 when it would not fit `cap` (also when `cap < header + 64`), −1, −2.
- LZP is attempted only when `n ≥ lzp_min + 64` and kept only if it shrinks the input.
- Aux interval default: `P` = the largest power of two ≤ `⌊lz/8⌋` (1 if none), `rlog = max(1, log2 P)`, raised
  until `⌊(lz−1)/2^rlog⌋ ≤ 255`; so 7 to 15 samples on large blocks, `k = ⌊(lz−1)/2^rlog⌋`. Threads do not enter.
- Observed: inputs below roughly 100-150 bytes return −3 (the QLFC block cannot shrink them); the caller then
  chooses another codec or stores the block.
- Observed: with `static_pct > 0` (off in every build) the output can depend on `cap` (the encoder chooses between
  two complete streams and drops the one that does not fit).
- Decoder (`kolmo_bwt_decompress(in, in_size, out, n, threads)`): `n` comes from the container; returns 0 only when
  exactly `n` bytes were produced; every header refusal of FORMAT §22.1 returns −6.
- In-place work: when `cap ≥ n + 64 + 1029` the encoder works inside the caller's output buffer (fewer copies); the
  bytes do not depend on the path.

**Codec 5 block** (libbsc 3.4.0 block layout, `kolmo_bsc_compress` / `kolmo_bsc_decompress` / `kolmo_bsc_block_info`).
28-byte header (block size, data size, mode word, primary index, adler32 of data, of payload, of header), payload =
QLFC stream, sampled indexes (stored minus one), count byte; inputs ≤ 28 bytes and incompressible inputs stored (mode
0); aux interval `P` as above, samples written only for inputs ≥ 64 KiB. Codec 5 is read-only in production: its
encoder runs only in tests (`tests/test_bwt.c` pins it against libbsc 3.4.0's own output, `tests/test_bwt_golden.h`).
Inside a Kolmo frame the codec 5 payload is the low 32 bits of `kolmo_khash64(block, 0x62736331)` followed by the
block (FORMAT §2 seed table).

### 1.3 Codec registry glue (`src/codecs/bwt.c`)

| | Codec 18 (`C_BWT`) | Codec 5 (`C_BSC5`) |
|---|---|---|
| bound | `n + 64 + 1024` | `n + 28 + 64` |
| compress | refuses `n < 2` or `n > 0x7FFFFFF0`; defaults above; sets `codec_ctx.used_bwt`; 0 on any error | LZP 15/72, static QLFC; tests only |
| decompress | refuses `n < 2`; 0 or −1 | checks the 4-byte hash, header, sizes; 0 or −1 |
| threads | `codec_ctx.threads` | same |

`codec_ctx.threads` is the number of threads one block may use inside a codec. The encoder sets it to
`threads / min(blocks, 256)` (at least 1, `src/core/compress.c`), the decoder to `threads / blocks`
(`src/core/decode.c`). A single-block input at `-T10` therefore runs the BWT stages on 10 threads; 10 blocks at
`-T10` run 1 thread each. `used_bwt` is written by the codec and reset per block by `src/core/blocks.c`.

### 1.4 Call graph

```
CLI / API (src/api/api.c: level table; KOLMO_COST_SORT for codecs 5, 18, 24)
 └─ core/compress.c (blocks, threads per block) ─ core/blocks.c (per-block codec choice, trials, slices)
      ├─ codecs/codec.c codec_compress(C_BWT) ─ codecs/bwt.c bwt18_compress ─ kolmo_bwt_compress
      │        ├─ kolmo_lzp_compress        (LZP blocks on kolmo_par_for)
      │        ├─ kolmo_sais_bwt_aux        (crew + barriers inside one block, n ≥ 64 KiB)
      │        └─ kolmo_qlfc_compress_min   (coder blocks on kolmo_par_for)
      ├─ core/trials.c xtrial threads (ultra: codec 18 trials beside context mixing)
      ├─ transforms/graph.c leaves (codec_compress with the block's codec, kgc = C_BWT at max)
      ├─ transforms/table_cols.c segments (block codec)
      └─ plan/planner.c (max/ultra: codec 18 trial to accept a graph)
 decode: core/decode.c ─ codec_decompress(id) ─ bwt18_decompress / bwt_decompress (codec 5)
      ├─ kolmo_qlfc_decompress ─ kolmo_sais_unbwt_aux ─ kolmo_lzp_decompress
      ├─ transforms/graph.c leaves, table_cols.c segments, codecs/planes_leaf.c and zrun_leaf.c sub-leaves
      └─ codecs/video.c nested frame (codec 20), transforms/sqlite.c nested frame (codec 53)
```

### 1.5 Where codec 18 is written (routes and levels)

Default block size: 128 MiB at max and ultra, 32 MiB at level 8 (`KOLMO_MAX_FAST_BLOCK`), 16 MiB at eco/hc
(`src/core/blocks.c`). Codec 18 is written only by levels 8, 9 and ultra (10); eco would write it only with the
research switch `KOLMO_ECO_TEXT_BWT=1` (off, owner decision A6(a)).

| Level / mode | Route (all in `src/core/blocks.c` unless noted) |
|---|---|
| 8 (max, fast variant) | text, JSON token and log streams: codec 18; other blocks: a slice from the middle coded both ways decides codec 18 against KLZMA level 1 (codec 18 kept if ≥ 2% smaller); a whole block written with codec 18 replaces a transformed block |
| 9 (max) | text (Latin heuristic) and JSON token streams (transform flag 10, or log tokens): codec 18; binary blocks: KLZMA, then codec 18 tried and kept when ≥ `KOLMO_BWT_GAIN_PCT` (3%) smaller, skipped for x86/ARM64 code and typed table columns, and only when KLZMA reaches `KOLMO_BWT_REACH_PCT`; blocks over 8 MiB decided by a slice (`KOLMO_BWT_SKIP_LZMA_PCT` 98%); after a transform, the raw block coded with codec 18 replaces it when ≥ 3% smaller |
| 9, wide tables | column-split table blocks: their column leaves take codec 18 like text (`kgc`) |
| 9 and ultra, graph blocks | graph leaves are coded with the block's codec, so codec 18 leaves (e.g. `gray.pgm`) |
| 9 and ultra, planner | `src/plan/planner.c`: a graph is accepted only if it beats codec 18 on a trial run of the same rows |
| ultra (10) | context mixing; codec 18 (text) and KLZMA (binary) run as trials (`src/core/trials.c`, on their own threads when the block has threads to spare) and the smallest wins; the raw block under codec 18 is a further alternative after a transform |
| video (codec 20) | the nested frame is coded by the same block coder, so it may hold codec 18 blocks (`clip.y4m` L8/L9) |

Decode-side acceptance: codec 18 and codec 5 are valid as a **block**, as a **graph leaf** (any graph block), as a
**table segment** (column split), and as a **sub-leaf** of PLANES (21) and ZRUN (23) leaves
(`leaf_sub_codec_ok`); and anywhere a nested frame appears (video, SQLite). Each of these acceptance points is a
place where retirement must produce an explicit error (part 8).

### 1.6 Memory accounting and Metal dispatch (integration points; figures in part 2)

- `src/core/memneed.c`: encode estimate for codecs 5 and 18 `6n + 8 MiB` (governor only), decode figure
  `buffers + 5·(n + n/8 + slack) + 4 MiB` per block, which the encoder declares in the frame header and the decoder
  enforces. A new codec needs its own lines in both functions, and `kmem_enc_block` uses the codec 18 figure for max
  and ultra blocks (KLZMA and CM blocks reserve for a codec 18 trial).
- `src/core/blocks.c`: output slots are sized with `codec_bound(C_BWT, …)` for every block.
- `src/api/api.c`: codecs 5 and 18 are in the `KOLMO_COST_SORT` class of the decode-cost query.
- Metal: not built (`GPU=1` is refused by the Makefile since rc3). `cubwt_metal.c` mirrors libcubwt's C API so that
  libbsc's GPU hook would reach `sa_metal.m`; the hook went with libbsc, so the file is dead code. `sa.metal` and
  `sa_metal.m` implement prefix doubling (header: no libcubwt code used). `src/core/hetero.c` (scheduler) and the
  `KOLMO_GPU` paths in `compress.c` and `blocks.c` are compiled out. `tests/test_gpu_sa.c` still includes a libsais
  header from the removed vendor tree.

### 1.7 Contracts callers rely on

1. **Output independent of threads** (every stage, encoder and decoder): blocks are cut from sizes only; tests compare
   T1 with T4 (`tests/test_bwt.c`), the frozen corpus decodes at 1 and 4 threads (`test-v12-corpus`).
2. **Never write past `cap`**; return 0 (registry) or a negative code when the output does not fit. Callers pass
   their slot size, often far above the need, and also small caps for slices.
3. **Refuse, do not guess** on the decode side: exact length or failure. No decoder output is trusted without the
   container's block checksum (`kolmo_khash64` of the decoded bytes) except codec 5, which also carries
   adler32s.
4. **Small inputs fail cleanly** (−3 → 0) so the block coder falls back.
5. **Memory**: an encode estimate for the governor and a decode figure that is a true upper bound (the decoder refuses
   blocks whose declared figure is exceeded, and reserves it before decoding).
6. **No global state**: concurrent calls from several block workers (each with its own threads) are safe; the crew is
   created per call.

### 1.8 Shared-file ownership during the replacement

| File | Owner during the programme | What changes |
|---|---|---|
| `src/algo/sais/*`, `lzp.*`, `qlfc*`, `rangecoder.h`, `src/codecs/bwt_stream.*` | Codex (replace, then delete) | removed after qualification |
| `src/codecs/bwt.c` | Codex | codec 59 registry entry; 5 and 18 become explicit refusals |
| `src/codecs/codec.c`, `codec.h` | shared (coordinator merges) | new id 59; ids 5 and 18 kept out of reuse |
| `src/core/memneed.c`, `src/core/blocks.c`, `src/plan/planner.c`, `src/api/api.c` | shared | codec id swaps, new memory figures |
| `src/transforms/graph.c`, `table_cols.c`, `src/codecs/planes_leaf.c`, `zrun_leaf.c` | shared | leaf acceptance lists |
| `src/algo/par.*`, `bytes.h`, `bigmem.h` | Kolmo (unchanged; usable by replacements) | none required |
| `Makefile` (`BWTSRC`), `bindings/rust/build.rs`, `bindings/python/setup.py` | shared | source lists |
| `bindings/*/native/src` | generated by `sync-native.sh` | re-sync after every `src` change |
| `FORMAT.md` §8.1, §22; `SPEC.md`; `COMPATIBILITY.md` | coordinator | new section for codec 59, retirement notes |
| `tests/test_bwt.c`, `tests/bwt_reference.py`, `fuzz/fuzz_codecs.c`, `tests/test_decoder_hardening.c`, `tests/test_memlimit_roundtrip.c` | Codex with the coordinator | retargeted or turned into rejection tests (part 8) |
| `tests/independence/*`, `docs/independence/*` | this lane | the baseline and harness |

### 1.9 The conformance interface (`tests/independence/indep.h`)

One table of function pointers per implementation, one slot per stage, with exactly the contracts of 1.2:
`sa`, `bwt_aux`, `unbwt_aux`, `lzp_compress`/`lzp_decompress`, `qlfc_compress`/`qlfc_decompress`,
`rc_encode`/`rc_decode`, `c18_compress`/`c18_decompress`, `c5_compress`/`c5_decompress`. A NULL slot is skipped. A
redesigned codec plugs its own entry points into the `c18` (whole pipeline), `qlfc` (model) and `rc` (entropy coder)
slots; the `sa`, `bwt_aux` and `unbwt_aux` slots keep their mathematical definition. `impl_ref.c` is the reference
adapter, `impl_self.c` the default candidate (the reference itself), `impl_template.c` the starting point for a
replacement. `make check-independence INDEP_IMPL=… INDEP_SRC=…` runs it; part 3 documents the checks.

# Block-sorting pipeline: behavioural baseline, performance reference and architecture map

Status: living document of the native algorithm independence programme (owner decision for 0.0.3: every production
implementation derived from libsais or libbsc is replaced by an independent one). It lands in sections; each section
says whether it is complete.

| Part | Content | Status |
|---|---|---|
| 1 | Interfaces, call graph, integration points, shared-file ownership | complete |
| 2 | Memory per block size, stage and worker count (declared and measured), scratch lifetimes, threading | complete (informal measurements) |
| 3 | Test vectors, corpora, harnesses (round trip, determinism T1-T16, optional byte identity) | complete |
| 4 | Per-stage CPU time, throughput, latency, peak memory at T1/T4/T10 | cites the queued run `native-baseline-1`; placeholders until it lands |
| 5 | Data statistics: LZP hit rates, runs, BWT output entropy, QLFC symbol statistics | complete (informal) |
| 6 | History, rejected experiments, known bottlenecks | complete |
| 7 | Theoretical ceilings per stage | complete (informal; estimates labelled) |
| 8 | Retirement of codecs 5 and 18: rejection tests and fixtures | complete |
| 9 | Provenance and removal checklist | complete |
| 10 | Open questions | complete |

**Informal** means: one Apple M5 (4 performance + 6 efficiency cores, 24 GB), macOS, `make` defaults, one run, the
machine shared with other local work (load average 2.5 to 5 during the runs). Official timings come only from the
queued reference run (part 4).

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

**Additional consumer of suffix sorting in codec 58.** The BZip2 rebuild path in
`src/algo/kbz2.c` also requires the sorter. During encoding, `srb_forward` calls
`try_bz2`, then `kbz2_analyse` and `bz_encode_run`. During decoding, `srb_inverse`
calls `rebuild`, then `kbz2_encode` and `bz_encode_run`. Both reach
`bz_compress_block`, `bz_send_block`, `bz_sort` and `kolmo_sais_bwt_aux`.
Include the doubled block's rotation order and the original pointer for periodic
ties in replacement checks. Preserve exact BZip2 reconstruction in both bindings.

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

## Part 2. Memory and threading

### 2.1 Declared figures (what the planner and the frame header use)

| figure | where | formula | 1 MiB | 8 MiB | 32 MiB | 128 MiB |
|---|---|---|---:|---:|---:|---:|
| encode, codec 5/18 (governor only) | `kmem_enc_codec` | 6n + 8 MiB | 14 | 56 | 200 | 776 |
| decode, codec 5/18 (declared in the header, enforced) | `kmem_dec_codec` | buffers + 5·(n + n/8 + slack) + 4 MiB; shown without buffers and slack | 9.6 | 49 | 184 | 724 |
| caller buffers (both sides) | `kmem_buffers` | 2·raw + table slack + 1 MiB | – | – | – | – |

The decode figure is per block and multiplies with the number of blocks decoded at once (`-T`, bounded by `-M`).
Under `-M`, the encoder chooses block sizes so the declared decode figure fits; a block that does not fit falls back
to a smaller block or another codec, and the decoder refuses a frame whose declared figure exceeds its limit. The
same figures are charged for codec 5 although its working set is the same shape. A replacement must supply its own
lines in both functions; today's lines are the comparison.

### 2.2 Measured peak memory per stage (informal)

`build/indep-membench mem OP FILE SIZE THREADS`: one stage of the reference, in one process, on the first SIZE bytes
of a 129 MiB mix of Silesia mozilla, nci, dickens, mr and a 30 MB text (repeated to size). The figure is the growth of
the process's peak resident set during the call, above the caller's buffers (input, output slot, and the 4n
suffix/index array for `bwt`/`unbwt`, which the caller supplies in this interface). Decoder inputs are prepared in a
child process so the preparation's peak is not counted. MiB, and in brackets × n.

| stage | T | 1 MiB | 8 MiB | 32 MiB | 128 MiB |
|---|---:|---:|---:|---:|---:|
| LZP encode (17/96) | 1 | 1.5 (1.47) | 8.1 (1.01) | 30.6 (0.96) | 115.8 (0.90) |
| | 10 | 3.0 | 11.6 | 35.2 | 120.4 (0.94) |
| forward BWT (array supplied) | 1 | 0.2 | 0.2 | 0.2 | 0.2 |
| | 10 | 1.5 | 2.5 | 2.5 | 2.4 |
| QLFC encode (adaptive, 4 MiB coder blocks) | 1 | 3.4 | 11.8 (1.48) | 24.0 (0.75) | 58.3 (0.46) |
| | 10 | 3.4 | 17.3 (2.16) | 63.6 (1.99) | 119.3 (0.93) |
| **codec 18 encode** | 1 | 9.2 (9.2) | 48.4 (6.05) | 188.7 (5.90) | 704.0 (5.50) |
| | 10 | 10.8 | 51.9 (6.48) | 216.5 (6.76) | 750.6 (5.86) |
| inverse BWT (array supplied) | 1 | 0.7 | 0.7 | 1.3 | 1.4 |
| | 10 | 3.1 | 3.5 | 3.5 | 3.6 |
| LZP decode | 1 | 0.5 | 0.5 | 0.5 | 0.5 |
| | 10 | 1.1 | 4.2 | 4.7 | 4.7 |
| QLFC decode | 1 | 2.5 | 2.5 | 2.5 | 2.5 |
| | 10 | 2.5 | 5.0 | 19.7 (0.62) | 24.6 (0.19) |
| **codec 18 decode** | 1 | 6.8 (6.8) | 32.9 (4.12) | 123.7 (3.87) | 463.9 (3.62) |
| | 10 | 7.9 | 39.1 (4.89) | 144.8 (4.53) | 492.2 (3.85) |

Reading the table:

- **Encode** works in about 5.5–6n above the caller's input and output slot: the 4n suffix array plus about 0.9n in
  LZP and 0.5–0.9n in QLFC. The declared 6n + 8 MiB covers every case measured except 32 MiB at T10 (216.5 MiB
  measured against 200 MiB declared, 8% over, from QLFC's per-worker buffers); the encode figure only steers the
  governor, so this is a soft miss (open question Q6).
- **Decode** works in about 3.6–3.9n above the caller's output, i.e. the 4n index array, populated as the inverse
  runs. The declared figure (≈ 5.6n + 4 MiB plus buffers) is about 1.5n above the measurement.
- **Threads** add little: the forward and inverse transforms add 2–3 MiB at T10 (per-thread stacks and state); QLFC
  adds per-worker model and output buffers (about 2 MiB per worker plus per-coder-block outputs at encode; up to
  0.6n at decode on 32 MiB blocks). The whole codec at T10 is within 0.4n of T1.
- **Small blocks** pay fixed costs (LZP's 2^17-entry table, QLFC model state, coder block buffers): 6.8–9.2 MiB at
  1 MiB, which dominates the per-block figure for graph leaves and table segments.

### 2.3 Scratch lifetimes (observable from the interface and from `benchmark/w4/bwt/RESULTS.md`)

- Encoder: LZP writes its output into the caller's output slot after room for the header; the forward transform
  runs in place there, with the 4n suffix array as its only large scratch; QLFC then codes into the memory of the
  suffix array (which is dead after the transform), and the payload is moved to the front of the slot. With a small
  output capacity an older path with an extra copy runs (same bytes).
- Decoder: QLFC decodes straight into the output buffer, the inverse transform runs in place there with the 4n index
  array, and LZP decoding needs a second n-byte buffer only when LZP was used.
- Arrays of 4 MiB or more go through `src/algo/bigmem.h` (huge pages on Linux, plain allocation elsewhere).
- Every buffer is released before the codec returns; nothing persists across calls (no global caches).

### 2.4 Threading contracts

- `codec_ctx.threads` reaches the stages: on encode `threads / min(blocks, 256)` per block, on decode `threads /
  blocks`; the codec never creates more workers than it was given.
- Forward and inverse transform: a crew of workers only when threads > 1 and n ≥ 65,536; otherwise one thread.
  The result is the same at every thread count (part 3 checks T1–T16).
- LZP and QLFC: parallel over their independent blocks (the block tables of 1.2) through `kolmo_par_for`; the
  number of blocks depends only on n, never on the thread count, so the stream is thread-independent.
- Reentrancy: no global mutable state; concurrent calls on different buffers are safe (exercised by
  `build/kolmoparallel` in `make check`).

## Part 3. Test vectors, corpora and harnesses

### 3.1 Vectors (`tests/independence/vectors/v1.txt`)

Black-box outputs of the reference, frozen. 42 inputs from 0 bytes to 9 MiB, named by generator specs
(`<kind>:<n>[:<seed>]`, kinds `zero equal ramp random period skew runs alpha text binary lzp`, generated by
`inputs.c` with splitmix64, so the inputs are not stored): empty and one-byte inputs, all-equal, two-symbol, periods
around powers of two, sizes around every LZP and QLFC block-count threshold (64 KiB, 256 KiB, 1 MiB …), the LZP flag
byte everywhere, long runs, 256-symbol alphabets, synthetic text and binary. Per input: the suffix array hash, the BWT
(U hash and the primary/sampled indexes at codec 18's default interval), LZP outputs at four parameter pairs
(17/96, 15/72, 12/16, 20/255), QLFC static and adaptive, codec 18 at five parameter sets, codec 5, and nine range
coder cases (bit/probability sequences, including all-zero and extreme probabilities). Small outputs are stored in
hex. The generator (`make independence-vectors`, about 20 s) checks the reference against the oracle (`oracle.c`:
suffix array by prefix doubling, BWT and inverse from the definitions) and T1 against T4 before writing.

With byte identity no longer required, the vectors play two roles: the **mathematical** records (SA, BWT, sampled
indexes, inverse) must still match exactly, since they are definitions; the **stream** records (LZP, QLFC, codec 18,
codec 5, range coder) are the baseline's sizes and hashes for A/B comparison, and the retirement tests' inputs.

### 3.2 Corpora

- Synthetic: the vector specs above, plus any spec on the command line of `membench`/`stats` (`SIZE` cuts or repeats
  a file to any size, 1 KiB to 2 GiB).
- Real files (not committed): Silesia (dickens, mozilla, mr, nci, ooffice, osdb, reymont, samba, sao, webster,
  x-ray, xml), chr22.fa, loghub_all.log, owid-co2-data.csv and the other files of the owner's benchmark set
  (`~/Downloads/kolmo-bench/data` on the owner's Mac; the queued run in part 4 uses the same set).
- Frames: the 44 frame files containing codec 18 (part 8), decoded by `make check`'s v12 tests.

### 3.3 `make check-independence`

Runs `build/indep-conform` on the candidate (`INDEP_IMPL`, default the reference itself), an ASan build of the same
with fewer cases, and the Python cross-check. About two minutes on the M5. Checks, all required by default:

1. **Round trip** of every vector input through every stage pair and codec, at every parameter set.
2. **Determinism across threads**: the output at T1 equals the output at {4} (small inputs), at
   {2, 3, 4, 5, 8, 10, 16} (64 KiB–1.2 MiB) and at {4, 16} (larger); with `--quick`, T1 and T4.
3. **Mathematics**: SA, BWT, sampled indexes and inverse equal the vectors (and therefore the oracle).
4. **Capacity contract**: codec 18 with capacity one byte below its natural size either refuses or returns another
   stream that fits and decodes.
5. **Hostile input**: 12 streams × 40 mutations (bit flips, truncation, extension, byte runs) decoded by every
   decoder slot into canary-guarded buffers: a decoder may return any error, or any output, but must not write past
   its output or crash; BWT argument checks (indexes out of range, n = 0/1, interval not a power of two).
6. **Random differential**: 120 random inputs and parameter sets, candidate and reference, round trip each way.
7. **A/B report**: total sizes of the candidate against the reference per stage, and how many outputs are identical.
8. **Python cross-check**: the hex examples of the vectors and a dump of candidate frames are decoded by the
   independent `tests/bwt_reference.py`. For a redesigned format this step is replaced by the new codec's own
   reference decoder (`INDEP_PYCHECK=0` turns it off).

`--exact` (or `INDEP_EXACT=1`) adds byte identity of every stream, cross-decoding (candidate ↔ reference) and identical
refusals; it passes on main and is optional from now on. `INDEP_REF=0` builds without the reference (after the derived
files are deleted): then the A/B report and the reference cross-checks are skipped and the vectors are the only
baseline.

### 3.4 Other tools

`build/indep-membench` (memory per stage, part 2; per-stage MB/s, informal), `build/indep-stats` (part 5),
`tests/independence/scan_fixtures.py` (part 8). `fuzz/fuzz_codecs.c` remains the fuzz target for the codec entry
points (cases for codecs 5 and 18), and `tests/test_decoder_hardening.c` holds the crafted QLFC streams of earlier
security fixes; both are listed in part 8 for retargeting.

## Part 4. Performance reference (official run)

The official per-stage timings are the queued reference run **`native-baseline-1`** at `c89c88f2` (results in the
review directory `independence/baseline-c89c88f2/`, `rows.tsv` and `summarise.py`). This document does not repeat
those measurements; it cites them when they land.

| measure | stages | threads | block sizes | result |
|---|---|---|---|---|
| CPU time, wall time | SA; forward BWT; inverse BWT; LZP enc/dec; QLFC static and adaptive enc/dec (range coder included); whole codec 18 enc/dec | T1, T4, T10 | 1 KiB – 128 MiB | *placeholder: `native-baseline-1`* |
| throughput (MB/s of input), latency per block | same | same | same | *placeholder* |
| peak RSS | same | same | same | *placeholder* (part 2 has this document's informal per-stage figures) |
| sizes | LZP, QLFC, codec 18 | – | same | *placeholder* (part 5 has ratios on whole files) |

Until then, the only timings in this document are the informal stage shares of part 7.1, which exist to locate
the ceilings, not to serve as a reference.

## Part 5. Data statistics (informal)

`build/indep-stats FILE`: one block (the whole file), codec 18's default chain (LZP 17/96, BWT, QLFC with 4 MiB coder
blocks). Statistics below the stage outputs are computed by the tool from the definitions (LZP matches parsed from
the stream by FORMAT §22.7; runs, move-to-front ranks and entropies from the BWT output).

### 5.1 LZP

| file | MB | LZP output | matches | bytes covered | mean match | escapes |
|---|---:|---:|---:|---:|---:|---:|
| dickens | 10.2 | 99.37% | 50 | 0.64% | 1,297 | 0 |
| mozilla | 51.2 | 92.90% | 12,421 | 7.24% | 299 | 38,691 |
| nci | 33.6 | 87.22% | 12,735 | 12.88% | 339 | 0 |
| osdb | 10.1 | 100% (LZP not kept) | 0 | 0 | – | – |
| mr | 10.0 | 72.81% | 9,634 | 27.50% | 285 | 10,658 |
| ooffice | 6.2 | 97.28% | 566 | 2.79% | 303 | 2,892 |
| chr22.fa | 51.8 | 77.12% | 182 | 22.97% | 65,424 | 0 |
| loghub_all.log | 4.5 | 66.99% | 9,750 | 33.45% | 153 | 0 |
| owid-co2-data.csv | 14.4 | 93.25% | 8,614 | 6.87% | 115 | 0 |

With a minimum match of 96, LZP removes only long repeats (N runs in chr22, repeated log templates, duplicated
binary sections). On text it does almost nothing (dickens 0.6%). Its benefit is mostly speed and memory for the
suffix sort on repetitive data, not ratio (part 7.4).

### 5.2 BWT output

| file | H0 input (bits/B) | H0 of BWT output | runs | mean run | runs of length 1 | 2–3 | 4–7 | ≥ 8 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| dickens | 4.532 | 4.529 | 4.37 M | 2.32 | 72.5% | 18.1% | 5.5% | 3.9% |
| mozilla | 6.222 | 6.377 | 19.5 M | 2.44 | 81.2% | 12.5% | 3.7% | 2.6% |
| nci | 2.429 | 2.478 | 2.23 M | 13.10 | 67.5% | 20.0% | 6.7% | 5.8% |
| osdb | 6.594 | 6.594 | 3.22 M | 3.13 | 89.7% | 8.6% | 1.2% | 0.5% |
| mr | 3.684 | 4.705 | 3.45 M | 2.11 | 90.2% | 8.2% | 0.7% | 0.9% |
| ooffice | 6.640 | 6.644 | 3.22 M | 1.86 | 78.8% | 14.7% | 4.2% | 2.3% |
| chr22.fa | 3.161 | 3.084 | 23.8 M | 1.68 | 70.5% | 24.1% | 4.1% | 1.3% |
| loghub_all.log | 5.452 | 5.472 | 0.55 M | 5.46 | 72.7% | 17.4% | 4.6% | 5.3% |
| owid-co2-data.csv | 3.484 | 3.535 | 6.40 M | 2.09 | 82.9% | 12.9% | 2.5% | 1.7% |

(H0 of the BWT output is over the LZP output; it changes from the input's only through LZP.) Runs of length 1
dominate everywhere (68–90%): the model's work is mostly the next symbol, not run lengths.

### 5.3 Symbols the entropy stage sees

Decomposition used for the estimates: each run of the BWT output becomes (move-to-front rank of its symbol, length
class ⌊log2 len⌋, raw mantissa bits). "Order-0" codes ranks and classes with their own static histograms;
"one context" codes the rank given the previous rank (bucketed 0..7, ≥ 8) and the class given the rank bucket.

| file | rank 1 share | rank H0 (bits/run) | class H0 (bits/run) | mantissa (bits/run) | order-0 estimate (bits/B) | one-context estimate | QLFC static | QLFC adaptive |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| dickens | 34.1% | 3.264 | 1.254 | 0.431 | 2.124 | 2.050 | 1.780 | **1.770** |
| mozilla | 17.3% | 6.397 | 0.980 | 0.299 | 2.928 | 2.819 | 2.510 | **2.480** |
| nci | 34.5% | 3.110 | 1.468 | 0.571 | 0.343 | 0.329 | 0.289 | **0.286** |
| osdb | 12.3% | 6.315 | 0.574 | 0.138 | 2.247 | 2.130 | 1.784 | **1.750** |
| mr | 12.3% | 5.349 | 0.564 | 0.139 | 2.093 | 2.019 | 1.782 | **1.765** |
| ooffice | 17.6% | 5.967 | 1.029 | 0.313 | 3.824 | 3.740 | 3.348 | **3.317** |
| chr22.fa | 37.5% | 1.888 | 1.139 | 0.369 | 1.557 | 1.544 | 1.420 | **1.409** |
| loghub_all.log | 19.9% | 4.076 | 1.324 | 0.496 | 0.724 | 0.711 | 0.640 | **0.632** |
| owid-co2-data.csv | 18.8% | 3.368 | 0.876 | 0.249 | 2.001 | 1.970 | 1.747 | **1.726** |

Bits per input byte (before LZP). QLFC adaptive is 0.6–1.9% below QLFC static (dickens 0.6%, chr22 0.8%,
osdb 1.9%) and 8–17% below the simple estimates: its adaptive, rank-conditioned contexts are worth far more than one symbol of
context. The simple estimates are therefore not ceilings; part 7.3 discusses what is.

## Part 6. History, rejected experiments, known bottlenecks

| when, where | what | outcome |
|---|---|---|
| rc3 bwt lane, `benchmark/rc3/bwt/RESULTS.md` | libbsc's C++ replaced by a C port, byte-identical (2,826 comparisons, 648 synthetic edge cases); libsais taken over as owned code | kept; it is the code this programme replaces. Hardening found on the way: LZP decoder without output bound, QLFC decoder without bounds on decoded size, run lengths and exponent loops (fixed; crafted streams in `test_decoder_hardening.c`) |
| w4 bwt lane, `benchmark/w4/bwt/RESULTS.md` | huge pages for the 4n arrays (+33–40% inverse, +15% sort at T1); codec 18 working set 5n → 4n; unrolled LZP encoder (dickens 216 → 580–660 MB/s); planner's discarded word transform removed from `ratio` | kept |
| w4 bwt lane | interleaved (multi-stream) inverse as a format change; more sampled indexes; huge pages for QLFC scratch; compiler flags for the sort; asm/SIMD/prefetch kernels for the sort; 64-bit index paths | rejected (no gain, or not possible byte-identically) |
| w4 bwt lane, same-block stages vs libbsc | sort 0.94–1.18× bsc at T1, 1.70–1.86× at T4; inverse 1.35–1.88× bsc; QLFC encode 30 → 45 MB/s from T1 to T4 against bsc's 30 → 114 | QLFC encode scaling recorded as the main bottleneck for the entropy lane |
| rc3 wave 3 decmap, `benchmark/rc3w3/decmap/RESULTS.md` | stored decode maps; more inverse sample points (8 → 255): +2–13% on dickens, not monotonic, −11% to +1% on nci, +32 to +900 B per block | rejected. Profile: adaptive QLFC is **85%** of `ratio` text decode instructions; inverse 3.4–3.9%; LZP 2.3–3.4% |
| rc3 wave 2 regress §4, `benchmark/rc3w2/regress/RESULTS.md` | static QLFC where adaptive gains < 1% (`static_pct`): decode 1.35–1.9× faster where applied, gives back two thirds of the adaptive gain, +1–33% compress time | parameter kept, off by default (owner decision: adaptive stays) |
| rc3 gpu lane, `benchmark/rc3/gpu/RESULTS.md` | Metal suffix sort | 0.3–0.8× one performance core on text; beside ten CPU threads `ratio` 2–9% slower; not built by default |
| rc3 wave 2 gpu2, `benchmark/rc3w2/gpu2/RESULTS.md` | GPU suffix sort on 64–256 MB blocks | 1.2–4.6× slower than ten CPU threads; GPU stays research code |
| rc3 deps, `benchmark/rc3/deps/RESULTS.md` | `ratio` trials of LZMA2 that BWT then beats | ≈ 21% of compression time spent on discarded trials; "drop the LZMA2 trial when BWT clearly wins" handed to the bwt lane |
| rc3 gpu lane | `ratio`, `hc`, `-x` keep one core busy on files smaller than their block | threaded suffix sorting added since (crew, part 2.4) |

Known bottlenecks today: (1) QLFC, adaptive, is most of codec 18's decode time and half or more of its encode time
(part 7.1), and its encode scales poorly with threads on 4 MiB coder blocks; (2) the suffix sort is bound by random
4-byte accesses over 4n; (3) the inverse is bound by one dependent random access per output byte, mitigated by
following up to 16 chains per thread from the sampled indexes; (4) small blocks (graph leaves, table segments) pay
fixed setup costs of several MiB (part 2.2).

## Part 7. Theoretical ceilings per stage (informal; estimates labelled)

### 7.1 Where the time goes (share of the stage times, T1)

From `build/indep-membench speed` (informal; dickens at load ≈ 2.5, mozilla and nci 32 MiB slices at load ≈ 4.4):
each stage's time per input byte, as a share of the sum of the stages. QLFC includes its range coder; the split
between QLFC's model and its coder cannot be observed through the interface (estimate below).

| file | encode: LZP / sort / QLFC adaptive | decode: QLFC adaptive / inverse / LZP | whole codec, enc / dec MB/s |
|---|---|---|---|
| dickens (text) | 3% / 35% / 62% | 79% / 20% / 1% | 38.4 / 36.8 |
| mozilla (binary) | 3% / 31% / 66% | 90% / 8.5% / 1.2% | 31.4 / 28.0 |
| nci (highly redundant) | 11% / 68% / 21% | 61% / 33% / 6% | 79.6 / 173.8 |

With static QLFC the QLFC share drops (static encodes 1.7–1.8× and decodes 1.6× faster than adaptive on these
files). **Estimate:** the range coder alone is a small part of QLFC's time: QLFC codes far fewer binary decisions
than input bytes on redundant data (nci decodes at 248 MB/s through the same coder), so the cost is in the per-run
model work (context selection, probability updates for each binary decision of rank and length), not in the coder's
renormalisation. Decompression is dominated by the model on every file measured; the inverse transform becomes
significant only when QLFC has little to do (nci).

### 7.2 Memory traffic per stage (estimates, bytes moved per input byte)

No hardware counters were read (macOS without root); these are lower bounds from the data each stage must touch.

| stage | sequential traffic | random traffic | working set that must stay in cache |
|---|---|---|---|
| LZP encode/decode | read n, write ≤ n (≈ 2 B/B) | one 4-byte table probe per position into a 512 KiB table (17-bit hash) | the table (fits L2) |
| suffix sort | read n, write 4n suffix array, several passes over it (≥ 10 B/B estimated for induced sorting) | dominated by random 4-byte reads/writes over 4n (≈ 2–3 per suffix, estimate) | none: 4n ≫ cache; TLB pressure (huge pages helped, part 6) |
| BWT output | read 4n array + n text, write n (≈ 6 B/B) | one random read of the text per row | – |
| inverse | build 4n index array (count pass + scatter), write n | one dependent random 4-byte read per output byte | none; latency-bound (≈ 2.2–5.6 ns per byte measured, i.e. close to one DRAM latency, overlapped across chains) |
| QLFC encode/decode | read n, write the compressed size | none at the data level | model state ≈ 2.5 MB per worker (larger than L2, per `benchmark/w4/bwt/RESULTS.md`) |

### 7.3 Entropy coder output against estimated entropy of its input

Part 5.3 table: QLFC adaptive output is 83–91% of the order-0 estimate and 86–92% of the one-context estimate of
the run decomposition, in bits per input byte. The simple models are therefore **upper** references, not ceilings;
QLFC is already well below them. A true ceiling for this stage needs a stronger model of the same symbol stream
(e.g. mixing several contexts per binary decision, as the CM codecs do for bytes); the measured gap between static
and adaptive QLFC (0.6–1.9%) suggests the remaining headroom of better probability estimation is a few percent, not
tens of percent. Comparing with Kolmo's CM codec on the same files (`native-baseline-1` sizes, or the impact matrix)
gives the stronger, practical reference.

### 7.4 Ceilings and eliminable buffers

- **Suffix sort:** linear-time algorithms already; the ceiling is memory-bound. Gains come from fewer passes over 4n,
  smaller index types for small blocks, and threading; LZP's removal of long repeats also shortens the sort's worst
  cases (chr22: 23% of the input removed before sorting).
- **Inverse:** one random access per byte is inherent to LF-mapping; the ceiling is set by memory-level parallelism
  (number of independent chains followed at once, i.e. the number of sampled indexes stored and the thread count).
- **QLFC:** the dominant cost; candidates are a cheaper model per decision, fewer binary decisions per run, a
  multi-symbol coder (rANS over ranks), and more independent coder blocks for thread scaling (format-visible).
- **Buffers that could be eliminated (from part 2):** LZP encode's ≈ 0.9n internal buffer (LZP could stream into
  the output slot); QLFC encode's 0.5–0.9n of per-worker buffers; at decode, the 4n index array could be reduced to
  ≈ n + o(n) with a rank structure over the BWT (at a speed cost), or split per chain segment. The 4n suffix array
  at encode is required by the sort itself (an in-place 4n is already used); a 5-byte or block-wise sort would be a
  research item for blocks above 2 GiB only.

## Part 8. Retirement of codecs 5 and 18

### 8.1 What the new format must preserve

Owner decisions (2026-12-13): codec 59 is provisionally reserved for KBWT, one id for blocks and graph leaves, with a
versioned internal payload. KBWT first takes over every use of codec 18 listed in part 1.5, and is then evaluated at
every level, as a graph leaf, and for Ultra+. Codecs 5 and 18 retire after KBWT qualifies; the retirement applies to
ordinary user archives. Requirements that follow:

1. **Explicit, safe rejection.** A frame containing codec 5 or 18 anywhere (block, graph leaf, table segment,
   planes/zero-run sub-leaf, nested video or SQLite frame) is refused before any payload is interpreted, with an
   actionable error that names the codec and v0.0.2 as the last version able to read it (for example: "this archive
   uses codec 18 (block sorting, Kolmo ≤ 0.0.2); decode it with Kolmo 0.0.2 and recompress"). The library returns a
   dedicated status rather than a generic corruption error, so the CLI and bindings can print it.
2. **No reinterpreted ids.** Ids 5 and 18 are never reused; the registry keeps them as "retired" so that a decoder
   that predates their reuse can never misread a new frame, and the planner, graph acceptance (`leaf_sub_codec_ok`),
   memory figures and decode-cost classes reject them explicitly.
3. **The memory gate comes first.** A retired codec in a frame header must be refused before the declared memory
   figure is honoured, so an old frame cannot reserve memory it will never use.
4. **Fuzz coverage remains.** The fuzz targets keep feeding retired-codec frames to check the refusal path.

### 8.2 Fixtures and tests that become rejection tests

Frame files containing codec 18 (`tests/independence/scan_fixtures.py`: 46 of 485 `*.kolmo` frame files under `tests/`
and `fuzz/corpus/`; none contains codec 5, and every file parses fully):

| place | files | where codec 18 sits |
|---|---|---|
| `tests/v12/` (current pins) | `doc.json.max`, `log.log.max`, `reads.fastq.max`, `table.csv.max`, `text.txt.max` | block |
| | `pic.ppm.max` | graph leaf |
| `tests/v12/r0.0.2/` (0.0.2 release frames) | `bigprog-x86_64.L9`, `bundle.tar.L9`, `events.jsonl.L8/L9`, `genome.fa.L8/L9`, `gray12.pgm.L9`, `gray16.pgm.L8`, `minified.json.L8/L9`, `prog-arm64.L8`, `prog-x86_64.L8`, `reads.fastq.L8/L9`, `records.bin.L8`, `service.log.L8`, `stamps.i64.L8`, `table.csv.L8`, `text.txt.L8/L9`, `zeros.bin.L8/L9/LU` | block |
| | `gray.pgm.L8/L9/LU` | graph leaf |
| | `clip.y4m.L8/L9` | nested frame (video) |
| `fuzz/corpus/v12/` | `fastq.max`, `fastq.max1`, `image.max1`, `jsonl.max1`, `log.max1`, `table.max1`, `text.max`, `text.max1`, `zeros.max1` | block |
| | `video.max1` | nested frame (video) |
| `fuzz/corpus/srbframe/` | `t1.9e`, `t2.9e` | nested frame (codec 18 inside a codec 58 rebuild wrapper). Main reads both and installed 0.0.2 refuses both, so recovery plans must keep a pre-retirement reader for them. The `t1.Ue`/`t2.Ue` siblings nest codec 7 instead. |

Scope of that count: the default scan reads only `*.kolmo` files under `tests/` and `fuzz/corpus/`, the fixtures the
test suites and fuzz targets read. `scan_fixtures.py --all` reads every file in the repository that starts with frame
magic (CZN1 or CZNS), whatever its name. On this tree that is 1,907 files, of which 119 contain codec 18: the 46 above
and 73 archived fuzz seeds in `fuzz/campaign3/corpus/`, which CI does not read. 623 archived seeds do not parse
fully. The archived seeds need no rejection pin, but a retirement check of the fuzz campaigns should run `--all`. A
file whose graph or planes/zero-run sub-leaf does not parse counts as not fully parsed instead of being dropped;
under `tests/` that count must stay zero (`tests/independence/test_scan_fixtures.py`).

Each needs: the pin in `tests/v12/MANIFEST`/`frames.json` changed from "decodes to hash H" to "refused with the
retirement status", and a re-encoded counterpart (codec 59) added so the same inputs stay covered. `tests/make_v12_frames.py`
regenerates the new frames; `tests/check_v12_pinned.py` and `tests/check_v12_frames.py` need the new expectation
kind.

Cases with **no fixture today** (to be created with 0.0.2 before the retirement, so the refusal is tested in each
container): codec 18 as a table column segment (`table_cols`), as a planes or zero-run sub-leaf, inside a nested
SQLite frame (`tests/v12/codecs/sqlite` frames use other codecs), and any codec 5 frame (written by rc2-era
builds; 0.0.1 and later never write it).

Tests that use the codecs directly:

| test | today | after retirement |
|---|---|---|
| `tests/test_bwt.c` + `test_bwt_golden.h` (`make check-bwt`) | stage round trips, libbsc golden hashes | replaced by `make check-independence` on KBWT; golden hashes kept only as part of the frozen vectors |
| `tests/test_memlimit_roundtrip.c` | codecs `C_BWT`, `C_BSC5` in its codec list | codec 59 instead; 5/18 move to a refusal case |
| `fuzz/fuzz_codecs.c` | cases 0 and 10 (codec 18), default case (codec 5) | codec 59 cases; 5/18 cases assert refusal |
| `tests/test_decoder_hardening.c` | crafted QLFC streams (static and adaptive) | kept while QLFC exists; then refusal of the same bytes framed as codec 18 |
| `tests/bwt_reference.py`, `tests/coder_reference.py` | independent Python decoders of codec 18 | keep as the historical reference (they are Kolmo's own code), or move to the new codec's reference |
| `tests/vectors/review40/*` | review frames (no codec 18 found by the scan) | unchanged |
| `tests/legacy_frames.h` (format versions 1–5) | not parsed by the scanner | check whether the v4/v5 table frames contain codec 5 (open question Q7) |
| `tests/test_gpu_sa.c` | includes a header from the removed vendor tree; not built | delete with the Metal path, or rewrite against the KSA interface |

Source references to `C_BWT`/`C_BSC5` outside `src/codecs/bwt.c`: `src/codecs/codec.c`, `src/codecs/codec.h`,
`src/codecs/planes_leaf.c`, `src/core/blocks.c`, `src/core/memneed.c`, `src/plan/planner.c`,
`src/transforms/graph.c`, `src/api/api.c` (part 1.3–1.6 describe each use).

## Part 9. Provenance and removal checklist

Delete or rewrite, then verify with `grep -ril 'libsais\|libbsc\|bsc_\|Grebnov'` over the tree and over the built
sdist, wheel and crate:

- **Derived source files:** `src/algo/lzp.c`, `src/algo/qlfc.c`, `src/algo/qlfc_model.h`, `src/algo/qlfc_tables.h`,
  `src/algo/rangecoder.h`, `src/codecs/bwt.c`, `src/codecs/bwt_stream.c`, `src/algo/sais/` (with its `LICENSE`,
  `README.md`, `CHANGES`).
- **Additional caller:** replace the rotation helper in `src/algo/kbz2.c` and
  both mirrors. Review the provenance of the encoder choices and test exact stream
  reconstruction and peak memory before removing the sorter.
- **Provenance review (not known to be derived):** `src/arch/metal/cubwt_metal.c` (mirrors libcubwt's API; dead
  code, includes a header that no longer exists), `src/arch/metal/sa.metal`, `src/arch/metal/sa_metal.m`,
  `src/core/hetero.c`.
- **Comments naming the origin:** `src/algo/bytes.h`, `src/core/common.h`, `src/codecs/codec.h`.
- **Binding copies:** `bindings/python/native/src/…` and `bindings/rust/native/src/…` (regenerated by
  `sync-native.sh` from `src`; re-run after the deletions); source lists in `bindings/python/setup.py` and
  `bindings/rust/build.rs` (which also names the libsais licence file); `bindings/python/MANIFEST.in` grafts
  `native/src`, Cargo packages `native/` (check the packaged file lists).
- **Build:** `Makefile` (`BWTSRC`, the sais object, `check-bwt`).
- **Licence and documentation:** `NOTICE`; `README.md` (credits, dependency and licence sections); `SPEC.md`;
  `CHANGELOG.md` (history stays; add the replacement entry); `FORMAT.md` §8.1 (codec 5 row) and §22 (keep as the
  description of a retired format, marked as such); `docs/DEPENDENCIES.md`; `docs/LAYOUT.md`; `docs/paper/kolmo.tex`;
  `docs/launch/*`.
- **Packaging:** `packaging/debian/debian/copyright` (libsais/libbsc stanzas) and `ITP.txt`; Nix `package.nix`
  (licence list); AUR `PKGBUILD` (licence array and the installed sais licence file); conda-forge recipes for
  `kolmo` and `kolmoc` (licence lines).
- **Benchmarks:** `bench/lzbench` (README, upstream PR text, `kolmo.mk`, `install.py`) list the derived files.
- **Research and tests:** `tests/test_gpu_sa.c`; benchmark tools that build libbsc for comparison (`benchmark/w4/bwt`,
  `benchmark/rc3/bwt/equiv.sh`) stay as external-comparison tools, not linked into Kolmo.
- **Verification:** `make check`, `make check-independence INDEP_REF=0`, the bindings' sync check, and a search of
  the built artefacts for the names above.

## Part 10. Open questions

- **Q1. Sample mismatch.** Today an in-range but wrong sampled index yields silently wrong output (the frame hash
  catches it later). Should KBWT verify its samples (cheap: each chain must end where the next starts) and refuse?
- **Q2. Capacity-dependent output.** With `static_pct` on, codec 18's output depends on the output capacity
  (observed in the harness). KBWT should produce the same stream whatever the capacity, or refuse.
- **Q3. Tiny inputs.** Codec 18 refuses (−3) inputs too small to shrink; callers fall back. Keep this contract or let
  the new codec store such blocks itself?
- **Q4. Codec 5 encoder.** Nothing in 0.0.1+ writes codec 5; its encoder can go before KBWT lands, its decoder with
  the retirement.
- **Q5. Metal path.** `cubwt_metal.c`, `test_gpu_sa.c` and the `KOLMO_GPU` paths are dead; delete them, or rebuild
  the GPU sort against the KSA interface (part 6 found no gain on the M5).
- **Q6. Encode memory figure.** 6n + 8 MiB is 8% short at 32 MiB T10 (part 2.2). KBWT's figure should be derived
  from its own measurements including per-worker buffers.
- **Q7. Legacy frames.** Do the format v4/v5 frames in `tests/legacy_frames.h` use codec 5? If so, they join the
  rejection list.
- **Q8. Coder-block granularity.** QLFC's 4 MiB coder blocks limit thread scaling at encode; a new format can choose
  smaller or adaptive coder blocks at a measured ratio cost.
- **Q9. Missing fixtures.** Create 0.0.2 frames with codec 18 as a table segment, a planes/zero-run sub-leaf and
  inside a SQLite frame before the retirement (part 8.2).
- **Q10. Stronger entropy reference.** Part 7.3 needs a CM-class model of the QLFC symbol stream to bound the
  entropy stage's headroom; the impact-matrix CM sizes are the practical proxy.

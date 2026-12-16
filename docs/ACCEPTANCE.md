# Acceptance standard

Adopted by the owner on 26 November 2026. Every change to Kolmo is judged against it. That covers code, level tables,
routing, codecs, transforms and models, whoever writes them (Claude, Codex, people). `benchmark/effectmap/` puts it
into practice, and every PR reports its effect map and verdict in the PR template's **Effect map** section.

The aim is for Kolmo to beat the world leaders at every level, in every lane, on every type and size. Averages hide
where a change wins and where it loses. So a change is judged **per condition**, against an **exchange rate set per
tier**, and every pattern it shows becomes **routing**.

## 1. Measurement

### Rules

- **Paired on/off runs.** Build A (the base, usually `main` at the PR's merge base) and B (the change). Measure them on
  the same inputs, in the same session, interleaved: each round runs every arm once, and the arm order rotates from round
  to round.
- **A/A control.** Every timed run also runs A a second time, as its own arm (A2). The spread of A2 against A is the
  noise band. A speed effect counts only if it falls outside that band. Otherwise it is reported as "within noise" and
  scored as 1.00×.
- **At least 5 rounds** for timings. Report the median over rounds of the paired ratio B/A within each round.
- **Timing scripts** (adopted 2026-12-05). Every timing script:
  - waits while the 1-minute load is 8 or above, **before every cell**, not once per round;
  - records load1 and a UTC timestamp in every row;
  - runs at least 5 rounds, with an A/A control arm;
  - shuffles its cells with a fixed seed (recorded with the rows) and rotates the arm order every round;
  - times encode and decode separately (T4 decode included);
  - has provenance for every timed binary: a `SHA256SUMS` and a `.commit` file next to it, checked before the run.
- **Quiet machine.** Timed runs go through `timed.sh` (the machine-wide timing lock). On a busy machine, run only the
  sizes-only part (exact bytes, plus instructions retired, which do not depend on load). Queue the timed part in
  `QUIET_WINDOW_QUEUE.txt`.
- **One thread for every tool** in comparisons with other compressors (`-T1`, `zstd -T1`, `xz -T1`, ...). Kolmo is also
  measured at 4 and 10 threads, for its own behaviour.
- **Every output is decoded and compared** (SHA-256) with the input, by the decoder of the build that wrote it and, when
  the format is meant to be unchanged, by the stock decoder too.
- **Never average away a loss.** Report the worst cell and the worst file next to every total. A total that improves
  while one type gets worse is reported as both.

### Dimensions

| dimension | values |
|---|---|
| file type | the impact corpus kinds (text, code, JSON, XML/HTML, CSV, TSV, logs, numeric, weights, 8- and 16-bit images, audio, video, executables, containers, genomics, tar) plus any type the change targets |
| size class | **S0** < 4 KiB, **S1** 4 KiB-1 MiB, **S2** 1-64 MiB, **S3** > 64 MiB |
| level | 1-9 and ultra; at least every level the change can reach, **and the level below it**, to check level order |
| threads | 1, 4 and 10 (bytes must be identical across them; speed is measured at each) |
| phase | encode and decode separately: wall time, CPU time, instructions retired, peak RSS |
| CPU | Apple M5, x86-64 AMD and x86-64 Intel (the hosted x86 runs; at least one x86 before a default changes) |
| compressibility | already-compressed and random inputs next to the corpus (worst cases) |
| input path | file, pipe (stdin to stdout) and streaming API, when the change touches I/O or block planning |
| data split | **dev** (files earlier lanes tuned on) and **holdout** (files no lane tuned on, sealed). Rules are found on dev and checked on holdout |

The default corpus is the impact corpus (`benchmark/impact/mkcorpus.py`, `$V/impact/corpus`). It has dev and holdout
4 MiB slices (S2) and 16 KiB cuts (S1). The effect-map tool adds 1 and 3 KiB prefix cuts (S0) and any large files
passed with `--large` (S3: enwik8, silesia.tar, the Mozilla tar).

## 2. Stacking

A change is measured **alone** and **combined with every existing codec and transform**:

- the coders KLZ, KLZH2, KLZMA, BWT, CM and GR6+, forced through `kolmo-impact` (`KOLMO_IMPACT_CODEC`) on the plain
  block and on the level's transformed stream (`KOLMO_IMPACT_INPUT=stream`);
- the transforms, through the analysis settings (`KOLMO_IMPACT_TRANSFORMS`) and the transform ablation
  (`KOLMO_IMPACT_NOTF`);
- the type paths a level picks itself (kimg, Kaud audio, Kvid video, the table, log and record transforms). These are
  measured on the type cells where the level routes to them; the per-block log (`KOLMO_IMPACT_LOG`) shows which codec
  and transform each block used.

For each partner *s* and type, the stacking table gives the gain alone (B/A), the gain with *s* (B+s / A+s) and the
label:

- **amplifies**: the gain with *s* is at least 0.5 points larger than alone. The combination is **kept and routed** to
  that type, even if the change alone fails.
- **stacks**: about the same gain with and without *s*.
- **absorbed**: *s* already captures the gain (the gain with *s* is under half the gain alone). Do not route both.
- **conflicts**: the combination is larger than *s* alone.

## 3. Per-tier exchange rates

Notation, per condition cell (B against A):

- `bytes` = B bytes / A bytes, so 0.99 means 1% smaller;
- `enc`, `dec` = speed ratios A time / B time, so 0.90 means 10% slower and 1.00 means within noise;
- `comb` = (A encode + A decode) / (B encode + B decode), the combined speed;
- `lat` = 1 / `comb`, the combined latency;
- `rss` = B peak RSS / A peak RSS, the larger of the two phases.

**Gain threshold.** On top of its tier's rate, a change must gain at least **0.5%** (smaller, or faster beyond noise) on
at least one type.

| tier | levels | a cell passes when |
|---|---|---|
| **Fast** | 1-3 | `comb` ≥ 0.95 with `bytes` ≤ 1.00, **or** `bytes` ≤ 0.99 with `comb` ≥ 0.90 |
| **Middle** | 4-7 | `dec` ≥ 0.95, `enc` ≥ 0.80, and at least 1% smaller per 10% of encode time lost: `1 - bytes` ≥ (1/`enc` - 1) / 10 |
| **High** | 8-9 | Codex's gate: `bytes` ≤ 0.98, `enc` ≥ 0.67, `dec` ≥ 0.95, `rss` ≤ 1.10, `lat` ≤ 1.5. A gain under 2% (0.98 < `bytes` < 1) needs `enc` ≥ 0.90 |
| **Ultra** | `-U` | `bytes` ≤ 0.99, `enc` ≥ 0.5, `dec` ≥ 0.8, `rss` ≤ 1.10 (section 3a) |

Codex's weight-specific gate for 8-9 (`enc` ≥ 0.55, `dec` ≥ 0.97, `lat` ≤ 1.65, on model weights only) stays available
as a routed exception for the weights type.

**Cost with no gain.** A cell whose frames are byte-identical to A's but that is slower beyond noise in any phase
fails, at every tier (adopted 2026-12-05).

**Size losses.** A cell that is larger (`bytes` > 1) passes only if it stays within its tier's rate in the other
direction (for example, at the middle tier, up to 1% larger per 10% faster encode) and is under 0.5% larger. Such cells
are listed in the report. A bigger size-for-speed trade is not a pass: it goes to section 6.

### Always kept

- Correctness and safety fixes (data loss, crashes, decoder hardening, undefined behaviour), whatever they cost. Their
  cost is still measured, reported and then reduced in a follow-up.
- Byte-identical speedups: every frame unchanged, a speed gain beyond noise, and no phase slower.
- Free size gains: smaller on some type, larger on none, no phase slower beyond noise, RSS within 1.10×.
- Changes that remove a "never allowed" case below.

### Never allowed

- A level whose output is larger than the level below it on any file of the corpus (a level inversion), unless the
  file is listed in `benchmark/ledger/level_order_exceptions.txt` with a reason. A change may not add an inversion.
- Slower decode at levels 1-7 beyond the noise band.
- Peak RSS above 1.10× in either phase, at any level up to `-U`, except in ultra+ (section 3a). Memory is the peak
  physical footprint. **An increase of 4 MiB or less does not count** against the 1.10× rule (adopted 2026-12-05):
  that is the CLI's own baseline, and A against A2 moves by up to about 6 MB under memory pressure.
- Output bytes that depend on the thread count, or on a GPU. Frames at 1, 4 and 10 threads, with and without a GPU,
  must be identical.

## 3a. Ultra tiers (owner, 2026-12-05)

- **`-U` is bounded.** It is always smaller than `-9`, but never goes overboard. Against the `-U` it replaces:
  `bytes` ≤ 0.99, `enc` ≥ 0.5, `dec` ≥ 0.8, `rss` ≤ 1.10 (with the 4 MiB slack).
- **Ultra+ is unbounded.** It takes every ratio venue, has no memory limit, and uses several threads or a GPU wherever
  they add speed. It is judged on bytes, and placed on the perf graph against paq8px and cmix (section 6).
- In both, output bytes never depend on thread count or on a GPU.

## 3b. Format routes and new codecs (owner, 2026-12-05)

**Format routes at `-U`.** A format route (PDF, JPEG, fonts, and so on) may keep its output **without running the
stock coder** only when it clearly wins: route output ≤ `BAR` × a fast probe of the same input (R_LZH level 3 or
KLZH2 level 1). `BAR` must sit below the lowest stock/probe ratio measured for that type, with a margin. Otherwise the
block is coded exactly as main codes it. A make-check case with an input built to beat the route (smooth or
synthetic content that stock models well) must not come out larger than stock. Two things are **ultra+ only**:
running both the route and stock and keeping the smaller, and routing blocks that stock would store at once.

**New codecs and graph leaves.** A graph block (codec 12) reads its leaves' codec ids from the payload with no
allow-list. Any codec registered with a decompress function could therefore be called from a graph leaf in any mode,
outside the frame's declared memory bound and outside `deny_cm`. So:
- every new codec is registered with NULL coder pointers, as GR6+ is (`{ C_X, "name", NULL, NULL, NULL, NULL }`);
- it is decoded only from `decode.c`, directly;
- `make check` gets a case where a graph frame whose leaf names the codec fails cleanly;
- graph node ops keep decode memory inside the graph block's declared bound.

## 3c. The `e` (rebuild) tier (owner, 2026-12-10)

`e` after any level (`-9e`, `-Ue`; also `-e`, `--rebuild`, `KOLMO_REBUILD=1`) sets `KOLMO_T_REBUILD`. Routes that
rebuild compressed data found inside the input, and the other routes placed behind the switch, are judged against the
same level without `e`:

- **Off: byte-identical.** Without `e`, no route may change a frame.
- **On, a file without embedded compressed data: byte-identical to the plain level, at the same speed.** This is the
  no-slowdown check: the route's detection must cost nothing measurable there (section 1, *cost with no gain*).
- **On, otherwise:** never larger than the plain level; peak memory within the level's declared cap and within `-M`;
  decoding of the rebuilt parts may be slower; no output byte depends on the thread count (or on a GPU).
- **Ultra+ always includes `e`.**
- **Memory where a route applies (owner, 2026-12-10, on #117):** "within the level's cap and `-M`" is meant as
  `docs/MEMORY-MODEL.md` defines them: every block's encoder estimate fits the cap (the level's block size under `-M`,
  `kmem_block_for_cap`), and the frame's declared decode figure is at most `-M`, so a frame written under `-M X`
  decodes under `-M X`. It is not a ratio to the plain level: -9e's segment merge may use about twice plain -9's peak
  where it merges (mozilla, one thread: 583 against 285 MiB), which is what plain -9 uses for one block of that size.

**Exception: probe cost on genuine embedded streams (owner, 2026-12-13, PR #128).** Under the `e` switch only, an
input whose embedded bzip2, LZW or PackBits streams must be probed before the route can reject them may take that probe
time even when the route then declines and the output is the plain level's bytes. The measured case:
`corpus-holdout.members-bz2.tar` at -9e encodes at 0.65-0.66 of -9's speed with identical bytes (verdict s38). Each
of its eight image and audio members' first block is probed and rejected, and the file is declined because the streams
kept hold under an eighth of it. This is not a general waiver for performance regressions. Every other requirement is
unchanged: no measurable regression on ordinary inputs (no embedded compressed data) or in default modes (no `e`),
never larger, memory within the level's cap and `-M`, and determinism. Making the probe cheaper while keeping every
decision identical is a retained future task.

A route PR lists the inputs it may change in the `ROUTED` table of `tests/test_rebuild_switch.py`. Every other level
and input stays byte-identical there; the routed ones are checked for size, round trip and thread count. Memory and
speed go in the PR's effect map (section 5).

## 4. Patterns become routing

A change that wins somewhere is not averaged away; it is routed there.

1. **Find the pattern.** From the per-condition effect table, fit a small, interpretable model of where the change
   passes. The effect-map tool fits a depth-2 decision tree over cheap features (type, size class, level), read as a
   rule list.
2. **Check it on held-out data.** The rules are fitted on the dev split only and scored on the holdout split. A rule
   that does not hold on holdout is not a gate.
3. **Explain why it holds.** The PR says what in the data makes the change win there (for example: the 2-bit literal
   floor only binds on blocks over 256 KiB; m3 matches cost 16-bit images). A gate with no explanation is a hypothesis.
4. **Make it a gate on cheap features**: type (as the planner detects it), block or input size, level and transform
   flag. A gate must cost less than what it saves.
5. **Gates that change output bytes may never depend on thread count.** Thread count may only steer gates whose
   output is byte-identical (scheduling, buffer sizes, warm-up sharing).
6. **Record it and guard it.** Each gate goes in `docs/ROUTING-MAP.md` with its evidence. Its files go in the CI size
   ledger (`benchmark/ledger/sizes.tsv`), so a later change that breaks the gate shows up. The per-condition rows are
   kept for opt-in learning (`benchmark/effectmap` rows are plain JSONL for that purpose).

Dropped codecs and transforms are measured again under this standard before they are removed for good.

## 5. Report

Every PR that can change bytes, speed or memory includes, in its **Effect map** section:

- the command that produced the map and the two builds (commit and binary SHA-256);
- the effect table per condition with the A/A noise band, the worst cell and the worst file;
- the stacking table;
- the rules found on dev and their holdout score;
- the per-tier verdict, and for a trade, the decision in section 6;
- the suggested routing gate, and whether the PR implements it.

A correctness fix can mark the section "not applicable: no change to output or speed", if the determinism check and
the ledger show identical bytes, and the cost is within noise.

## 6. Ratio-vs-speed trades

A change that buys ratio with speed beyond its tier's rate, or speed with ratio, is neither simply accepted nor
simply rejected. It is decided as one of:

**A new mode.** Possible modes:

- **ultra+**: above `-U`, unbounded (section 3a). Ratio first: every ratio venue, no memory limit, several threads or
  a GPU wherever they add speed, and bytes independent of both.
- **cold-storage / archive**: slow compress and slow decompress for the highest ratio on data that is written once and
  read rarely (backups, logs at rest). Judged on bytes, with decode bounded only by a stated floor (MB/s) and memory
  by a stated cap.
- **video-archive**: very slow compress, but decode must reach at least the video's playback rate. Measure decode in
  **frames per second** and compare with the source's frame rate (from the y4m header or container): a cell passes
  only if decode fps ≥ source fps at one thread on the reference machine (M5) and on x86.

**A rebase of an existing level.** The level's place on the scale moves (for example, `-5` becomes faster and slightly
larger). This is done only when the new point is better placed against the world leaders, and when level order and the
rule "no slower decode at 1-7" still hold.

Either way, the trade is **placed on the perf-graph chart** (`benchmark/perfgraph`: ratio against combined speed, one
thread, every tool) next to the world leaders at that point: zstd, xz, brotli, bzip3, 7-Zip, zpaq, and paq8px/cmix for
ultra and above. The PR says which leader the new point beats, matches or trails, on which types. A trade that loses to an
existing leader point on every type is rejected.

## 7. Tooling

| tool | use |
|---|---|
| `benchmark/effectmap/` | this standard: effect table, stacking, rules, verdict, gate (see its README) |
| `benchmark/impact/` | forcing codecs and transforms on blocks (`kolmo-impact`), the corpus, the per-type matrix |
| `benchmark/perfgraph/` | ratio vs combined speed charts against the world leaders, A/A and bisect (PR #114) |
| `benchmark/ledger/` | CI size ledger and level-order exceptions |
| `benchmark/determinism/` | frame hashes, to show bytes unchanged |

## 8. 0.0.3 freeze gates and format freedom (owner, 2026-12-13)

Two owner decisions. Neither weakens any criterion in sections 1-7: they add gates and say where one older rule is
superseded (section 8c).

### 8a. Native algorithm independence (mandatory for 0.0.3)

Every libsais- and libbsc-derived production implementation is **independently replaced, qualified and removed before
the 0.0.3 release candidate is frozen**. The scope is the libsais- and libbsc-derived code `NOTICE` lists:
`src/algo/sais/`, `src/algo/lzp.c`, `src/algo/qlfc.c`, `qlfc_model.h`, `qlfc_tables.h`, `rangecoder.h`,
`src/codecs/bwt.c` and `bwt_stream.c`, and the copies of them under `bindings/python/native/src` and
`bindings/rust/native/src`.

- **Owner of the replacements: Codex.** KSA (suffix sorting), KBWT (including the CPU forward and inverse transforms),
  KLZP, KQLFC and new models, KRange. rANS and other coders are evaluated as candidates.
- **No silent deferral.** An item may be deferred past the freeze only with the owner's explicit approval, recorded on
  issue #57. A replacement that fails qualification is improved and tested again; it is not quietly reverted to the
  derived code.
- **Baselines stay until the replacement qualifies.** The existing implementations remain in the tree as benchmark
  baselines (section 1 paired runs, A = baseline) until their replacement passes section 8d. They are then removed.
- **Notices stay until removal is verified**: across the source, the bindings (`bindings/python/native/src`,
  `bindings/rust/native/src`) and the distribution artifacts (sdist, wheels, crate package, Homebrew source), with the
  provenance of every replacement reviewed. Only then are the third-party notices (`NOTICE`, `src/algo/sais/LICENSE`
  and its copies under `bindings/{python,rust}/native/src/algo/sais/LICENSE` and `bindings/{python,rust}/LICENSE-libsais`)
  changed. The package-contents check (sdist, wheel and crate file lists) must be added or updated in the
  notice-removal PR, and `tests/check_release_docs.py` kept passing.
- **One final integrated assessment**, on the exact SHA of the release candidate: performance (section 1 dimensions,
  every tier of section 3) and compatibility (section 8c), as one report (section 5).

### 8b. Performance-first format freedom

Backward compatibility with 0.0.1 and 0.0.2 is a low priority. A breaking format change is authorised where it
delivers a demonstrable benefit in performance, compression, memory, architecture or independence. Every breaking
change must **earn its place**: the PR shows the measured benefit (section 5) or the architectural improvement.

- **Codec 5 is retired** unless a production purpose is shown. **Codec 18 may be redesigned.**
- **Wherever bytes change, the format version or the codec id changes.** An existing id is never silently
  reinterpreted, and no archive is ambiguous: a decoder reads a frame by one id and one meaning. New ids are claimed
  in `FORMAT.md` and coordinated with the Ultra+ v13 research and the other pending format changes, so two lanes never
  take the same id.
- **Unsupported historical formats are rejected safely and explicitly** (a clear error, no crash, no partial output).
- **Legacy archives stay recoverable with the original tools.** Historical source, release binaries, fixtures
  (`tests/v12/`) and benchmarks are preserved (tags, release assets, the tree); nothing is deleted to make a break.

### 8c. Acceptance for new implementations, and what is superseded

Every new implementation (8a replacements, 8b format changes) must meet all of:

- **100% lossless reconstruction** of all new archives (section 1: every output decoded and compared).
- **Deterministic output** across thread counts and across supported architectures (Apple M5, x86-64 AMD and Intel).
- **No known undefined behaviour and no unresolved data race** (sanitizer and fuzzing runs on the changed code).
- **No unjustified performance or memory regression** (section 3 rates and the section 3 "never allowed" list).
- **Independent measurements** of ratio, encode, decode, latency and memory (section 1 dimensions), not one derived
  from another.
- **Full provenance and licensing verification** of the new code (author, origin, licence, and that no derived code
  remains).

The existing benchmark and regression standards (sections 1-7, the size ledger, `benchmark/determinism/`) all stay.
**Superseded only by an approved format change:** historical byte-identity, meaning the v12 pin rule
(`tests/check_v12_pinned.py`, `tests/v12/`, `COMPATIBILITY.md`) and "frames unchanged" checks. For such a change, the
PR names the owner approval, the new format version or codec ids, and regenerates the ledger and determinism
references in that PR. Without that approval, byte-identity applies as before.

### 8d. 0.0.3 release-candidate freeze gates

Both gates must hold before the 0.0.3 RC is frozen. Development and integration continue in parallel until the final
RC is prepared.

1. **Experiment conclusions.** Codex's per-item conclusions on the eight SQLite (codec 53) and GIF (codec 58)
   experiments of 2026-12-10 are recorded on issue #57.
2. **Independence programme.** Section 8a is complete and every replacement is qualified: sections 1-3 and 8c pass
   against the baseline, the baseline code and notices are removed and verified, and the integrated assessment is
   done on the RC SHA.

No tagging, no merge of the final RC, no registry publication (PyPI, crates.io, Homebrew) and no public announcement
(including the security advisory) without the owner's explicit approval.

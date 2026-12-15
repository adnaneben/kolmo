# Qualification decision · Phase 5 NO-GO

[Acceptance §§1–8](../../../docs/ACCEPTANCE.md) · [Earlier qualification matrix](../phase4cdef/qualification/README.md) · [Memory model](../../../docs/MEMORY-MODEL.md) · [Compatibility](../../../COMPATIBILITY.md) · [Release rules](../../../RELEASING.md)

**Gate 1 is satisfied for the recorded decisions.** The [eight SQLite and GIF conclusions](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689628453) remain exclusions. Retain the [evidence and timing qualifications](../phase4b/EXPERIMENTS.md). Reconfirm the record at freeze.

**Gate 2 is open.** Qualified independent replacements, physical performance and resources, complete removal including KBZ2 and mirrors, provenance, verified package contents and integrated assessment of the exact candidate are missing. Preserve the original readers and every licence and notice until the [removal conditions](PROVENANCE.md) are met. No format change, alternate meaning of an existing id, release, publication or freeze is authorized by this research.

## What is and is not established

| Dimension | Evidence | Still required |
|---|---|---|
| Size and restoration | [Fresh controls](RESULTS.md), complete frame lengths and SHA-256 where a complete frame exists. Separate PDX1 layouts, raw payloads, experimental envelopes and bare codec 18. | Fresh sealed evaluation, originals, stock reads wherever compatible, complete level-order and stacking tables including every loss. |
| Encode / decode | Source-level operations and exact output only for new work. [Prior §58](../phase4cdef/s58/README.md) and [§59](../phase4cdef/matched/README.md) are different controls. | Paired independent wall time and CPU per direction, instructions retired, energy if available, profiler attribution and fallback overhead. No speedup is inferred. |
| Memory | Requested bytes, bounded schedule and refusal tests. | Peak physical footprint per phase and end to end, verified stack, allocator slack, runtime workers, retained caches, clean and warm processes, pressure, concurrency and cancellation. |
| Latency and scaling | Equal hashes at selected requested thread counts, some deliberately serial. | Direct end-to-end latency, actual crew and throughput at T1/4/10, per-job and simultaneous work. Adding component medians does not measure end-to-end latency. |
| Architecture | [Historical cross-reads](../phase4cdef/architecture/README.md), [#155 run](https://github.com/adnaneben/kolmo/actions/runs/49365322397) and [#158 run](https://github.com/adnaneben/kolmo/actions/runs/49455269807). Prior Linux x86 exercised SSE2, AVX2 and AVX-512BW, ARM exercised NEON. | Current variants on physical Apple M5, independently identified AMD and Intel x86-64 plus ARM64. Require proof of executed dispatch, disabled-feature and scalar fallback, same outputs and reciprocal whole-frame reads. Translated execution, a compiler flag and a runner label are insufficient. |
| Reliability | Lane-specific sanitizer, capacity, fault and negative controls, with scope retained in each README. | Independent review, changed-code fuzz and sanitizer matrix, no unresolved data race or undefined behaviour, physical builds and full-path failure recovery. The #147 libsais suppression is not a race check of a replacement. |
| Deployment | [Recovery and distribution](distribution/README.md) covers two exposed nested fixtures and local previews. | Historical refusal/recovery plan, exact signed distributions, reader inventory, v12 pins, API and extraction coverage, native lineage and notices. |

### Admission remains experimental

[#150](https://github.com/adnaneben/kolmo/issues/150) covers the shipping codec and its successors. Codec 18 requests exceeded the default estimate by at least 1,731,668 B in the previous 16 MiB T10 witness. The optional static QLFC retry can change output with capacity and remains disabled. Do not lower decode declarations from an informal overestimate.

The table flag 4 maximum is raw + floor(raw/8) + 16,384. At 128 MiB raw, 151,011,328 B can reach a transform with a 134,217,728 B inner ceiling. The last universally safe raw length there is 119,290,084 B. Check actual transformed length before allocating and choose a deterministic fallback independent of workers. Keep the [earlier 1/2/4/10 arithmetic](../phase4cdef/resources/README.md) separate from [actual overlapping requests](memory/README.md). Neither includes all production loads. Charge staging, retained and nested buffers, cache growth, file indexes, stream windows, scheduling and every live helper before committing work. Require explicit cleanup, failure and same-cap retry including first-job refusal.

### Compatibility

The [trusted fixture walk](../phase4cdef/qualification/README.md) identified 46/485 containing 18 instead of the original 44. The two 58 → 18 files are the difference. The installed historical 0.0.2 CLI refused both with no stdout. Pinned main, earlier pipe checks and the present preview consumers restored matching references. Preserve a rebuild-capable historical reader with its digest, even if a future format retires 18. Verify actual archives for 5 and every wrapper, table segment, graph/plane subleaf, SQLite, font, PDF and columnar context. Require explicit safe refusal before partial output through CLI, file, pipe, buffer, query and bindings. Keep [#156](https://github.com/adnaneben/kolmo/pull/156) separate. It is an inventory aid.

### Qualification protocol for a future independent reviewer

1. Freeze the **test plan** externally before exposing any new data. Name immutable source, compiler, options, executable hashes, corpus digest and exclusions. Only Claude controls the holdout and Mac queue. No run is requested here. Never rerun or combine §58/59, 189f6373 or 26f05d49.
2. Use new implementations and independent, cleared inputs spanning S0–S3, all applicable levels plus the adjacent lower one, compressible, precompressed and random, caps, buffer/file/pipe and thread settings. Keep a separate ordinary route, stock opt-in control, two identical incumbent arms and each isolated candidate. For H retain real main, A/A and bare codec 18 with explicit declines. Keep both-encoder portfolios exclusively in size-only Ultra+ research.
3. Require at least five valid, seeded, rotated interleaved paired rounds per condition. Verify hashes and exact reconstruction each time. Record UTC, load and order per cell. Respect the official pre-cell load below 8 and quiet-machine procedure. Count noise inside A/A as neutral. Keep sub-ms, excluded and contaminated rows visible. Report medians of within-round ratios, worst file, worst cell and all losses.
4. Apply §§1–7 in full, including the 0.5% materiality threshold, no slower 1–7 decode, physical RSS rule of 1.10× with 4 MiB slack, deterministic architecture/device output and no new inversion. For rebuilds require unchanged off bytes, unchanged ordinary declines outside the narrow #128 exception, no larger frames and same-limit recovery. Test every stacking partner, classify conflicts and retain the held-out routing verdict. Do not promote a byte-identical slowdown.
5. Complete §8 on the proposed integrated SHA. Separate code readiness, measured performance, compatibility and release approval. Record any remaining block on [#57](https://github.com/adnaneben/kolmo/issues/57).

# Phase 4 design

## Why parallel entropy matters

On 128 MiB text in Claude's window 1 the sampled pipeline took 8.873 s at T1 and 6.548 s at T10, a 1.36× speedup. Reference times were 2.850 and 0.557 s, a 5.11× speedup. The prepared inverse improved from 4.153 to 1.328 s, 3.13×. It operated on a different prefiltered column, so subtracting these times would give a misleading entropy time. The single-threaded entropy stage was a target even after improving the inverse.

## Construction and traversal

- [Forward](sort/README.md) uses predecessor tags in rank words and reuses column space for packed turns. Stable induction and the implicit terminal convention are preserved. Reduced reset visits dropped by 83.92% in an instrumented synthetic count. The added clearing and branch costs require timing.
- [Inverse](inverse/README.md) forms a cyclic LF map with dense sequential stores. A worker follows up to eight independent ranks concurrently. Adjoining sampled endpoints and the terminal are checked. The two-symbol control gets its separate, larger scratch allocation in the stage driver only.
- [Hardware](hardware/README.md) fuses queue search and move-to-front updates using intrinsics. It has a scalar reference and a short-alphabet cutoff experiment. It is outside the integrated timed packages. The deployed machine path must be selected only after CPU-specific testing.

## Independent entropy batches

For a chunk size C, the encoder binds up to 16 disjoint work slots. Each slot contains the eight-byte-rounded model size and 2C+64 temporary bytes. A decode slot needs only the rounded model. The count is capped by the requested crew and by the integer quotient of available scratch and slot size. The output column and live filtered bytes are excluded from this calculation. With fewer than two slots the existing serial routine runs.

[parts.h](parts.h) partitions chunks in fixed order. Workers stride by the actual crew size, so a reduced crew still covers each slot once. A join precedes ordered concatenation and precedes any reuse by the inverse. On decode the caller validates bounded lengths before dispatch, assigning nonoverlapping output slices. A partial last group is permitted. Temporary encode capacity exhaustion retries the deterministic serial routine. Work is linear for fixed models and alphabet, with one barrier per batch. A small or imbalanced last batch may underutilise cores.

The striped recipe uses 1 MiB chunks, four bytes of length each, independently reset models and one sampled BWT. Samples and chunk boundaries are independent of thread count. The unsplit sampled and adaptive controls stay available.

## Candidate policies

1. Sparse long-copy anchors require strong evidence of long matches. [Model tests](model/README.md) also compare the static entropy control, KRange, single-state and four-way byte rANS, lag prediction and drift compensation. All payload costs count.
2. The original matcher control changes only matching, holding the new diffuse coder fixed. The guarded control tries the old static rANS and the new direct residual coder for already-diffuse inputs. It uses expired hash space to hold the alternate bytes and prefers static on ties. There is no second suffix sort for this comparison.
3. The optional two-attempt encoder first generates a complete guarded frame in temporary storage, then writes a sparse frame into the caller buffer. It keeps the strictly shorter full frame and uses the first on ties. The decoder sees one ordinary N4 frame. The implementation has no reference sizes, per-file table or corpus labels. Each trial has its own failure handling. A tight caller capacity can still fit the second candidate when the first is too large.

## Space and integrity

N4 retains the Phase 3 24-byte header layout and disjoint buffer contracts, with new magic N4, code 8 for the lagged entropy payload and CRC32C covering the first 20 header bytes, payload including samples, and reconstructed bytes in that order. This is a research envelope, independent of codec registration. The CRC detects accidental corruption after reconstruction. It does not authenticate a sender. Callers must bound lengths and reserve the correct arena independently. Failed output must be discarded.

Use the [Phase 3 live-buffer formulas](../phase3/DESIGN.md) for one-pass modes. At the cap the automatic encoder reserves 686 MiB. The ordinary decoder reserves 560 MiB plus 17 KiB when sampled. The compare encoder requires an additional n+24 bytes, hence 814 MiB plus 24 bytes at 128 MiB. With its input and worst-case caller frame, those live buffers total 1,070 MiB plus 48 bytes before worker stacks, allocator, crew and container overhead. These are reservations per concurrent block. The separate stage pair implementation has its own workspace query. No production planner limit has been certified.

## Replacement memory admission for #150

[The isolated planner](qualification/admission.h) computes separate encoder and decoder charges before allocation. It takes a resolved limit in bytes. A zero limit permits no allocation. For each direction let A be the queried arena and S the maximum simultaneous live blocks under the proposed schedule. Let X include the actual outer buffers, alignment overhead outside these slots, crew, stacks, allocator and any additional callbacks.

- A slot holds one raw buffer, a frame up to n+24 and the arena. Place the arena first. Its stride is round_up_8(A + 2n + 24). The live charge is X plus S times that stride. Check addition and multiplication before use.
- Reserve the maximum of the encode charge and the **rounded-up** decode charge when the two phases do not overlap. Use the pinned main memory header functions. Refuse overflow and saturating under-declaration. The decode reservation for a frame must use a fixed decoding schedule, independent of encoder thread count. Parallel decode beyond that reservation requires a separate admission check.
- At 32 MiB with ten simultaneous plain blocks and one decode slot, the encode charge before X is 2,469,396,720 B. One decoder needs 213,909,528 B before X, which rounds to 225,726,464 B. Ten live blocks and ten workers cooperating on one block are different schedules. For 128 MiB and one plain slot the decode charge is 855,638,040 B before X, rounded to 902,905,856 B. The large verification harness keeps one additional raw input as an oracle.
- [297 cases](evidence/admission.csv) use X=0 to isolate codec plus I/O charges. The test also verifies nonzero extras, exact limits, one-byte-short limits, invalid counts, overflow and saturation. Policy 0 is plain, 1 sampled and 2 two attempts. These are unallocated arithmetic cases. They do not measure ten concurrent blocks or charge unknown process overhead.

The replacement now has a testable bound for this automatic interface. The historical codec 18 warning still applies to interim builds. Do not apply these figures to it. Require a corrected and independently tested declaration for any interim production use that relies on a hard limit. The production wrapper, route fallbacks, complete overhead X and multi-block high-water checks remain open.

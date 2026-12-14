# Fused future-rank queue

This opt-in encoder experiment replaces the lookup and prefix move in Phase 3 `positions()` with one scan. It keeps the scalar model, transformation, arithmetic coder, decoder, 729,544-byte arena and on-disk format intact. No elapsed-time improvement has been established.

## Build and scope

Run `./check.sh` outside the exclusive timing queue. The script checks the Mac queue between jobs and returns 75 when it observes an active run. The optional `full` argument includes the longer upstream model suite. For a separate build from this directory, generate the translation unit in a fresh temporary location.

```sh
d=$(mktemp -d)
python3 materialize.py "$d/model.c"
cc -std=c11 -O3 -I. -I../../phase3/model -DP4_QUEUE_SIMD=1 \
   -DP4_QUEUE_MIN_LIVE=32 -c "$d/model.c" -o "$d/model.o"
```

Link this object **in place of** the Phase 3 model. [The adapter](materialize.py) checks the original SHA-256 and replaces exactly one known source fragment. It refuses an unexpected source or existing output file. The unchanged Phase 3 build is the control. In the generated variant `P4_QUEUE_SIMD=0` selects a fused portable loop and `P4_QUEUE_SIMD=1` selects intrinsics where available, otherwise the same portable loop. The cutoff defaults to zero. Only compile ISA-specific binaries for capable machines. This experiment has no runtime dispatch.

## Algorithm and bounds

The [Phase 3 queue invariant](../../phase3/model/README.md) ensures every live byte appears once. At a maximal run start, lookup returns its future rank, or zero if absent. The update inserts this symbol at the front, removing its previous instance if present.

At the start of a block the carry is either the new symbol or the original last byte of the preceding block. The original prefix has moved one place right with its last byte in the carry. Compare the block against the new symbol and form the shifted block with the carry at lane zero. A miss commits the entire block. A hit commits only the prefix through its first matching lane, leaving the remaining values unchanged. NEON, SSE2 and AVX2 use a blend and a full-width store. AVX-512BW instead masks the store. The scalar tail reads each remaining byte once. Its last carry is appended only on a miss, which requires fewer than 256 live symbols. A full queue always contains the target.

Every vector load and store is within the live prefix. No alignment or overread allowance is needed. Register state is constant-size, with O(live) worst-case work per run and no additional heap or workspace allocation. The decoder needs no new instructions.

## Operation evidence

[profile.c](profile.c) builds five generated 128 KiB BWT columns with frozen Phase 3 sorting. Each fits one rank group. [operations.tsv](operations.tsv) records exact counts from the run and rank sequence. For the original, sum the search prefix through the matching byte, the prefix read and written by the move, and one front write. For the candidate, count full blocks through the first match, scalar tail accesses and append writes. These are logical queue byte operations. Compiler fusion, libc vectorisation, CPU cache traffic, instructions and wall time can differ.

| Generated input | Run starts | Original reads + writes | 16-byte fused | 16-byte fused with live ≥ 32 |
|---|---:|---:|---:|---:|
| Uniform pseudorandom bytes | 130,563 | 50,248,325 | 35,530,948 | 35,530,898 |
| Pseudorandom alphabet of 28 | 126,341 | 5,545,440 | 4,768,030 | 3,781,178 |
| Pseudorandom alphabet of 4 | 98,723 | 789,441 | 592,108 | 592,108 |
| 256-byte ramp | 256 | 98,176 | 65,536 | 65,536 |
| Repeating records with digits | 10,210 | 185,818 | 308,106 | 130,678 |

The first experiment amplified record-case traffic by 65.8% because short moves wrote full vectors. A second variant uses scalar fusion below 32 live symbols. This removes that observed penalty on the same development inputs. A larger alphabet can still have short ranks. No dispatch policy was selected for production. The 32-byte columns in the TSV describe AVX2 block geometry, computed from ranks without executing AVX2.

## Validation and portability

[Recorded checks](checks.txt) used Apple Clang 21.0.0 on the local arm64 Mac. Each executed variant passed 65,792 direct queue comparisons (all 257 live sizes × 256 target bytes, shuffled prefixes, varied misalignment and exact allocation), 158 upstream model checks with fingerprint `3fe5aea4`, and 204 additional complete frames compared byte for byte to the original. Both model variants round-tripped all frames. The inputs span vector and group boundaries. No test failures were observed.

- Executed native NEON, NEON with the 32-symbol cutoff, fused portable C, ASan+UBSan NEON and SSE2 via Rosetta. Translation is diagnostic only.
- AVX2 and AVX-512BW compiled for x86-64 only. The script also runs those tests on Linux x86-64 where the matching feature is reported. Native AMD and Intel results are outstanding.
- Inspected compiler output with `-S -O3`. NEON uses EXT, CMEQ and UMINV. SSE2 uses PCMPEQB and PMOVMSKB. AVX2 uses VPERM2I128 and VPALIGNR to bridge 128-bit lanes. AVX-512BW uses VPALIGNR and a mask result from VPCMPEQB. Hand assembly would need measured evidence of a scheduling or register-allocation problem to justify a second implementation.
- Metal could process independent rank groups after boundary queues are available. Each group's run order is serial and the whole active alphabet fits 256 bytes. A GPU experiment must amortise dispatch, group preparation and rank transfer back to the CPU entropy model. No GPU implementation or performance claim is made.

The next paired Mac window should compare frozen libc, fused scalar, NEON and NEON with cutoff, on identical prepared columns and full frames. Retain low-rank distributions, A/A controls, RSS and CPU alongside elapsed time. Verify equal frames and restoration before interpreting timings.

## Provenance

The implementation derives from Kolmo's documented Phase 3 future-rank semantics at `aca0c1a3`. The fused queue, adapter, generated input analysis and tests were authored here, using compiler intrinsics and no external codec implementation. The pre-existing model's QLFC lineage and licensing review remain separate obligations.

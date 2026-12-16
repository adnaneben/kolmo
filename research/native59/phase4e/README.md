# Phase 4E · byte kernels

**Keep in research.** The original [P4B1](../phase4b/README.md) and two temporary
overlays emitted the same 1,027,183 bytes in all nine combinations of build and
requested thread count. Each restored all 37,814,275 input bytes. This is one
generated development input. No elapsed time, instruction retirement, RSS,
speedup, production gate or codec change is established.

[Design](DESIGN.md) · [Experiments](EXPERIMENTS.md) · [Performance](PERFORMANCE.md) · [Regressions](REGRESSIONS.md) · [Provenance](PROVENANCE.md) · [Handoff](HANDOFF.md)

[Candidate manifest](candidate-manifest.csv) · [Benchmark manifest](benchmark-manifest.csv)

## Evidence from 14 December 2026

Apple Clang 21.0.0 (clang-2100.4.1.1), Darwin arm64. The x86-64 execution here
uses Rosetta. Both the architecture and the flags matter when reproducing these
[checks](evidence/checks.csv).

| Path | Local result |
| --- | --- |
| Portable C, vectorisation disabled | Passed |
| Portable C at -O3 | Passed. Clang vectorised the forward difference loop. |
| Explicit AArch64 NEON and automatic selection | Passed natively, also under ASan + UBSan and separately TSan |
| x86-64 SSE2 | Passed under translation with the x86-64 baseline explicitly selected |
| x86-64 AVX2 and AVX-512BW | Compiled and inspected locally, where neither was available to the translated process. Later executed natively and passed on the hosted Linux x86-64 runner of [run 49365322397](https://github.com/adnaneben/kolmo/actions/runs/49365322397), with the same case counts (see the [architecture notes](../phase4cdef/architecture/README.md)). |
| Metal | Objective-C host compiled. [No device](evidence/metal.csv) was visible and no offline Metal compiler was installed. Shader compilation and execution are unverified. |

Each executed direct or dispatch path passed 16,460 difference and restoration
cases and 28,929 common-prefix checks. [The test](test.c) computes differences
backwards on a copy, compares decoded arbitrary bytes to an independent running
sum and uses known mismatch positions. It covers null zero-length calls, exact
allocation ends, start offsets 0–63, lengths 1–257, every ordered byte pair,
carry wrap, sizes around 4 KiB, 64 KiB and 1 MiB plus 4 MiB + 3, overlapping prefix
queries and mismatches in each bit position. An unavailable request must not
silently run a different backend.

The shard test runs six sizes at each of 1, 4 and 10 pthreads, including empty
shards. Encoders correct each first difference using the preceding byte of the
immutable input. Decoders scan locally, join, compute exclusive sums of shard
totals and add those offsets after the join. The scan has an extra pass over
the data and two worker launches. No claimed scaling factor follows from
matching results.

[Frame results](evidence/frames.csv) cover the unchanged 4B build, portable C
overlay and native dispatch overlay at 1, 4 and 10 requested threads.
[The adapter](overlay.py) refuses changed 4B sources and writes only to a fresh
temporary directory. The ten independent jobs alternate five difference
blocks and five copy blocks, with a short final block. The harness checks the
selected methods, the full frame against the original one-thread frame, a
direct input comparison and both raw and reconstructed SHA-256 digests. The
4B scheduler can reduce its crew on thread creation failure. The CSV records
requested teams. Sanitizers above cover the direct and shard tests, while the
frame tests ran optimised builds.

## Integration and bounds

Compile [kernels.c](kernels.c) as C11 for the **baseline ISA**. Use
`-march=x86-64` on x86-64. Global optional ISA flags can introduce unsupported
instructions into generic code before dispatch. No threads, heap allocation,
writable global state or extra libraries are added by the CPU kernels.

- `e4_delta(in, out, n)` requires disjoint byte ranges. It copies the first
  byte and subtracts the previous byte modulo 256 for the rest.
- `e4_restore(data, n)` computes an inclusive prefix sum modulo 256 in place.
  It inverts the difference by cancellation.
- `e4_prefix(a, b, n)` returns the first unequal index or n. Both ranges may
  overlap. This matches the forward copy search in [4B](../phase4b/copy.h).
- Each range must contain n bytes. No alignment or padding is required. All
  pointers may be null at n = 0.

Call `e4_select(E4_BEST)` once to reuse the immutable function table for many
short matches. `E4_PORTABLE` at compile time restricts selection to C. An
explicit unsupported request returns NULL. The AArch64 kernel requires a
NEON-enabled baseline. The x86-64 baseline includes SSE2. The compiler runtime
checks AVX2 and, for the widest target, AVX-512F and AVX-512BW before returning
those target-specific functions. The selection order is experimental. It
makes no assumption that wider vectors will improve elapsed time.

All vector loops test the remaining length before a full load or store.
Restoration adds shifts by 1, 2, 4 and 8 bytes inside each 16-byte lane. The
prefix span doubles at each step. With two lanes add the low total to the
high lane. With four totals A, B, C, D add the vectors of repeated bytes
[0, A, B, C] and [0, 0, A, A+B]. Add the previous vector's final value to all
bytes, then carry the new final value forward. A scalar tail continues from
the last restored byte. Prefix search checks complete vectors, then a scalar
tail. NEON checks the first vector with a nonzero XOR byte using a scalar loop. On x86 a nonzero
mismatch mask permits a defined count of trailing zeros. All three operations
use constant additional space and at most linear work.

### Assembly findings

[Selected compiler mnemonics](evidence/assembly.csv) are static output of
`-O3 -S`. A dash means no match in the script's list. The auto-vectorised
difference uses SUB.16B or PSUBB. The portable dependency chain remained
scalar. NEON uses EXT and ADD for the inclusive scan, EOR and UMAXV for the
match test. AVX2 uses VPSLLDQ, VPSHUFB and VPERMQ in the scan. AVX-512BW uses
VPCMPNEQB and KMOVQ for prefix mismatches.

The first Darwin x86-64 build emitted SSSE3 PSHUFB even for the SSE2 source.
Forcing the baseline removed it. [assembly.sh](assembly.sh) now rejects that
instruction and AVX instructions in the inspected x86 baseline functions.
These checks cover selected symbols and a specific compiler. There is no
evidence yet that maintaining a hand-written assembly implementation would
solve a measured bottleneck.

### Metal feasibility

[delta.metal](delta.metal) uses one thread per difference. Restoration scans
256 bytes per threadgroup. Out-of-range lanes contribute zero and still
participate in every barrier. After command completion the host scans
one total per tile, then a second GPU dispatch adds offsets. The shared
buffers require 2n + ceil(n / 256) bytes, excluding driver and pipeline costs.
Each scan group uses 256 bytes of threadgroup storage. The test covers
positive lengths up to 1 MiB + 3 if a device is available.

[The host](metal_test.m) checks every output against CPU arithmetic and the
original bytes. A missing device emits an explicit unavailable row, never
a CPU pass. Pipeline creation, command completion and data errors fail the
test. This design incurs command submission and CPU synchronisation, especially
on decode. A future comparison must include those costs and verify complete
frames with the GPU enabled and disabled. The CPU API has no GPU dependency.

## Reproduction

From this directory, outside exclusive timing windows, on the Mac toolchain
above. The scripts run serial foreground checks. Each guarded command checks
the last quiet-window log entry and requests `nice -n 19`. In this sandbox the
priority change was denied even though the commands ran. No timing was
collected or queued. A busy or ambiguous existing log stops the script with
exit 75. This is an idle check, without acquiring the exclusive timing lock.

```sh
set -eu
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for check in check frames assembly metal; do
    sh "$check.sh" > "$d/$check.csv"
    case "$check" in
        check) cmp "$d/check.csv" evidence/checks.csv ;;
        *) cmp "$d/$check.csv" "evidence/$check.csv" ;;
    esac
done
```

On physical x86-64, run `sh check.sh` with a recent GCC or Clang and the
listed sanitizer runtimes, then `sh frames.sh`. Expect the available backend
rows to differ. A genuine Metal device should also change the Metal CSV.
Collect separate native AMD and Intel results before proposing any default.
Use the [acceptance protocol](../../../docs/ACCEPTANCE.md) for future paired
measurements including A/A, encode and decode, instructions, memory, thread
counts, per-input losses and real end-to-end frame comparisons.

### Provenance

Based on Kolmo commit `78866c3dffe8de98220fe35a55bf26867d3a7978`. Codex wrote
these research kernels and checks from elementary byte differences, prefix
sums and equality tests under Apache-2.0. The adapter uses the documented
P4B1 semantics and the existing Kolmo build inputs. No external codec
implementation was imported. Independent review and release qualification
remain open. No production files, notices or format IDs change.

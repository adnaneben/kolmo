# Native CPU correctness on hosted runners

From the repository root, set `CC` to Clang or GCC. It defaults to `cc`.

```sh
CC=clang sh research/native59/phase4cdef/architecture/check.sh > "$RUNNER_TEMP/phase4e.csv"
```

Run on Linux x86-64, Linux AArch64, or macOS arm64 or x86-64. The script logs
the host architecture and compiler to stderr and writes CSV to stdout. Save
the CSV separately for each runner. It contains no measurements.

The [Phase 4E tests](../../phase4e/test.c) exercise portable C, all backends
returned by the runtime selector, automatic dispatch and 1, 4 and 10 pthreads.
The script requires SSE2 on x86-64 and NEON on arm64. The x86 build uses
`-march=x86-64` so optional instructions stay inside target functions. AVX2
and AVX-512BW run only when the selector reports CPU and OS support. Rows
marked `unavailable` are skips. There is no forced ISA, cross-compile or
translated fallback. A detected Rosetta session fails the native check.

A pass covers the features exposed by that runner. Physical AMD and Intel
qualification, GPU parity and speed remain separate. The script reuses the
[quiet-window guard](../../phase4e/guard.sh) and exits 75 for an existing
active or ambiguous log.

## Follow-up to the cancelled producer

In [run 49365322397](https://github.com/adnaneben/kolmo/actions/runs/49365322397), Linux x86-64 and Linux arm64 passed production of both formats. The first macOS job was cancelled and all consumers were skipped. Only the cancelled producer was requested again. The separate [P4B1 run](https://github.com/adnaneben/kolmo/actions/runs/49310237822) is green and applies to P4B1 alone.

The [qualification workflow](../../../../.github/workflows/phase4cdef.yml) now splits the producers. The standard macOS 15 arm64 job and the Linux pair can run independently. Each completed group immediately enables its readers. All three hosts read the Linux pair. Both Linux hosts read Apple output. Producer-side checks include native readback. Missing, duplicate or unexpected origins fail the relevant group. Require every job to succeed before treating the full hosted matrix as passed.

What changed in the tests (16 December)

- The workflow names each producer artefact `phase4-<matrix os>-<runner.arch>`. The runner, not the producer's scripts, supplies `runner.arch`. [produce.sh](produce.sh) also writes `job.txt` from the runner's own `RUNNER_OS`, `RUNNER_ARCH`, run ID and attempt. It then seals every file it wrote in `SHA256SUMS`.
- [receive.py](receive.py) refuses an artefact whose files differ from the seal. It also refuses one whose `job.txt`, `origin.txt` or `cpu.txt` (`uname -sm`) disagrees with the job named by the artefact. It prints the seal's SHA-256 with the run and attempt, so each reader's log records which producer bytes it read. This binds the artefact to the job (review finding C157-4). It is not an attestation: a producer that lies consistently in every record is caught only by the artefact name.
- The P4X1 envelope is now canonical, so readers compare against [peers-canonical.csv](../evidence/peers-canonical.csv). The Linux artefacts in the table below predate both changes. They no longer match and cannot be reread with the new reader. Only a new hosted run can produce matching artefacts, and none has run from this commit.
- In run 49382955227, attempts 1 and 2 of the macOS producer were cancelled after about 15 minutes without running a step. GitHub's annotation reads "The job was not acquired by Runner of type hosted even after multiple attempts", with a note on macOS arm64 capacity. Attempt 3 ran and passed.

What changed in the tests (14 December)

- [produce.sh](produce.sh) records platform, CPU model and compiler alongside actual executed kernel paths. A hosted model string does not establish physical host independence.
- [receive.py](receive.py) checks every P4X1 frame and input against the pinned manifest. Each consumer now decodes and deterministically re-encodes **every foreign frame at each of T1, T4 and T10**. The earlier check assigned one thread count per received frame. A separate reference decoder reads each frame at T1.
- [receive.sh](receive.sh) independently checks the archived N4 source revision. It verifies both streams against the frozen local Mac digest before separate native and scalar cross-reads. N4 here is 56906116, not guarded 9f2bca02. No fixture is substituted for an unavailable host.

The new T1/4/10 reader passed locally on Apple arm64 against the actual Linux artifacts below. Both N4 bundles were already independently cross-read on that Mac. No controlled timing was involved.

| Producer | Artifact ID | GitHub ZIP SHA-256 |
|---|---|---|
| [Linux x86-64](https://github.com/adnaneben/kolmo/actions/runs/49365322397/job/151923291463) | 16798316203 | 0d5da60868f213b0bb3ba502c4f9fe2f33dfad5e6f432c8e5c27010b1c35d8ec |
| [Linux arm64](https://github.com/adnaneben/kolmo/actions/runs/49365322397/job/151923292062) | 16796023945 | e47f1dbbea6f5de0b5024e95d3c139d6e051a68e766f6771831ee9aa0040a96a |

Both Linux producers and local Mac gave P4X1 frames.csv SHA-256 424fd4b91205ea7fae19d48bfc69b6267a66bc3a1c5dda31a740747a32f058e1. Native and scalar N4 each gave dd2d72432efb044e5109c7dee516db44dd703b7976c436fbcd24a4525dc8c821. The initial Linux jobs executed SSE2, AVX2 and AVX-512BW on x86 and NEON on arm64. Every supported path passed 16,460 delta/restore checks and 28,929 prefix checks.

To read previously unpacked Linux artifacts from the repository root on an idle test host, set N4 to a clean checkout of the pinned archive. Set X86 and ARM to the unpacked artifact directories. Each directory must keep its artifact name (for example `phase4-ubuntu-latest-X64`) and must contain n4/, x4/, cpu.txt, job.txt and SHA256SUMS. Keep the artifact ZIP digests with the test record.

```sh
p=research/native59/phase4cdef
python3 "$p/guard.py" nice -n 19 sh "$p/architecture/receive.sh" linux "$N4" "$X86" "$ARM"
```

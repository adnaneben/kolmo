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

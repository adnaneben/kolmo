# Phase 4E provenance

Codex authored the [research kernels](kernels.c), [Metal shader](delta.metal)
and checks under Apache-2.0 from elementary byte arithmetic, inclusive sums
and equality tests. The [candidate manifest](candidate-manifest.csv) identifies
the source and selection rule for each variant. The declarations shared by
CPU variants are in [kernels.h](kernels.h), SHA-256
`b37b7fd6510eb9373a5d7b68292e1e3afb2de466a9a8c8631cb34c1d1ab63c31`.

The experiment starts at Kolmo commit
`78866c3dffe8de98220fe35a55bf26867d3a7978`. The [overlay](overlay.py)
checks SHA-256 values of the original P4B1 frame and copy sources before
substitution. The temporary builds reuse the 4B sorter, inverse, KRANS,
parallel helpers and checksum code. Their [existing review obligations](../phase4b/PROVENANCE.md)
continue independently.

The [benchmark manifest](benchmark-manifest.csv) pins scripts and saved
evidence. Those hashes describe source and output files. Timed binaries
would require separate provenance. See the [scope statement](README.md#provenance)
before making any licensing or production claim.

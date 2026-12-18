# Review scope

[Design and lineage](DESIGN.md#implementation-lineage) describes the algorithms and references. The GitHub history preserves each Linux research tree and test failure. The prototype is isolated from production registration. Its standalone build links Kolmo helpers and the fixture generator. Panel comparisons and the conformance harness deliberately use existing implementations as oracles.

The production dependency list remains in [the baseline](../../../docs/independence/BASELINE.md), with [the codec 58 correction](https://github.com/adnaneben/kolmo/pull/152) under review. Audit both the block-transform and BZip2 consumers, source and generated Python/Rust copies, source distributions, wheels, crate and Homebrew inputs before changing notices. Independent provenance review is pending. The private N4 source, original route overlays and raw Mac timing rows are outside this tree.

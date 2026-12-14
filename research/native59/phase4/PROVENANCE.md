# Phase 4 provenance and retirement status

Native integration descends from Kolmo research at `aca0c1a33548afd400c9fee8594599a62220ad6f`. The frozen Phase 3 comparison is `3e56814c8681199d614523a870a0e0cb554021a9`. The release-side experiments and audit use main `8e2d15029a09eebb9060f473a774c944774304c8`. See the [source inventory](qualification/INVENTORY.md), [per-path records](qualification/source.tsv) and [archive records](qualification/artifacts.tsv).

## Origins and exposure

- The forward work on codex/p4-sort builds on Kolmo's prior induced sorter. The algorithmic precedent is Nong, Zhang and Chan, *Linear Suffix Array Construction by Almost Pure Induced-Sorting* (2009). The packed turn placement, predecessor tagging and cursor reuse are described in [sort](sort/README.md).
- The sampled inverse on codex/p4-inverse derives from the Burrows–Wheeler transform and the stable occurrence-rank LF permutation. See Burrows and Wheeler, *A Block-sorting Lossless Data Compression Algorithm* (1994), and the [inverse derivation](inverse/README.md).
- The model branch codex/p4-model uses Kolmo's existing KRange and entropy components. The rANS basis is Duda, *Asymmetric numeral systems* (arXiv 0902.0271). The four-state implementation, lagged predictor and sparse anchors are research experiments. The native build also compiles existing Kolmo KLZP, parallel crew, Phase 3 model, chain and filter code. See [build inputs](build.sh) and each frozen source manifest.
- Future rank, exponent/mantissa coding, tree contexts and per-symbol histories share concepts with QLFC and libbsc. Prior interface and integration exposure is recorded. This work did not import replacement dependency implementations, constants or tables. It does **not** establish clean-room authorship. Independent provenance and licence review remain necessary.
- The integrated CRC32C uses the Castagnoli polynomial. The independent reviewer on codex/p4-qual used Kolmo's production CRC as an oracle and the old sorter as a separate rotation reference. These checks do not establish authenticity or certify the shipping dependency graph.
- Input fixtures come from earlier research tables, repository objects and the local review corpus. [Replay](replay.py) identifies revisions and cuts. Only sizes, hashes, measurements and reproduction code belong in this record. Preserve existing source notices.

## What still ships on main

Each of the production, Python and Rust trees retains the 12 identified C or header paths. Both native mirrors agree with their sync rules. The post-#151 BZip2 rebuild helper still uses libsais. The isolated KSA alternative cuts its calculated visible buffer demand at 900,000 bytes from 18,000,008 to 11,025,000 bytes. That calculation covers only the helper. It has no production effect. The audit examined 17 local archive copies and found no exact 0.0.3 distribution to qualify.

At the final candidate, review the Metal and adapter history, compiler and linker inputs, built wheels, sdist and crate, then repeat mirror, licence and notice checks. Retain all existing attributions until that evidence is complete. Never reinterpret legacy 5/18 streams as N4. Require an explicit unsupported-format error with a recovery path through the compatible 0.0.2 reader before retirement. N4 is an experimental envelope. Codec 59 registration, dispatch, memory declarations and compatibility policy remain open.

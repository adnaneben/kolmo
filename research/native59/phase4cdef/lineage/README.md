# Dependency and provenance review · 14 December 2026

**Keep gate 2 open.** The experimental executables avoid the 12 historical source paths checked here. Main retains two separate routes to the old sorter. Replacing only the block and stream codecs leaves the rebuild route unresolved.

## What the Mac evidence identifies

[Read-only checks](trace.py) · [Machine-readable hashes and edges](observed.txt) · [Review path list](../qualification/audit.py) · [Previous distribution inventory](../qualification/archives.tsv)

| Build | Observation | Evidence boundary |
|---|---|---|
| P4X1 package 189f6373 | Its 172-file source inventory includes nine review files. The linker trace selects 11 common objects, a frame unit and a driver. Each arm's reconstructed dependency set has 29 project files, zero review paths. | All A/G/H binaries contain symbols for the mixer, selector, paired inverse and kernels. The reference frame in A still uses B4. A symbol in the binary alone cannot identify the route taken. |
| Guarded N4 9f2bca02 | Its source manifest has 37 distinct paths after normalization. The executable contains the Phase 3 model, KLZP and rANS symbols. | The closed package is a historical control. |
| [N4 peer archive 56906116](https://github.com/adnaneben/kolmo/tree/569061161275d4bf40fb8d5a78e2804c9eec4867/research/native59/phase4) | Native and scalar dependency sets each have 31 paths. Thirty overlap guarded N4. Of those, pipeline.c and parallel.h changed. The exercise driver is new to this set. | Compiler dependencies for the pinned exchange recipe only. The peer build uses the sparse default. A peer pass cannot qualify the guarded build. |
| Main 8e2d1502 | Seven selected translation units reach all 12 review paths. Static archive symbol references show both paths below. The CLI defines 21 historical symbol matches. | The inspected library archive and the archive hash recorded by the timing package differ. The CLI binaries are identical. This object graph corroborates the same-source build only. Preserve an exact link map and object archive next time. |
| Adapter 26f05d49 | The separate control package verifies 223 main and six adapter source entries. Its A/A2/H match 189f6373. C and M have byte-identical control copies. C exposes nine historical symbol matches and M exposes 21. | C uses codec 18 as a positive control. M links main's public API. The counts include the rebuild helper family. No timing or output quality claim follows. |
| Installed 0.0.2 | The [recovery reader](../qualification/recovery.tsv) defines 14 matches, including LZP, QLFC, BWT and the old sorter. | Its runtime library list shows only libSystem. Static incorporation makes dynamic-library inspection alone insufficient. This reader misses both nested codec 58 rebuilds. |

The old sorter edges come from undefined references and their definitions in separate archive members.

* `kolmo.o → bwt_stream.o → sais.o` uses forward and inverse sorts. The stream also references `lzp.o` and `qlfc.o`. The production amalgamation includes [bwt.c](../../../../src/kolmo.c) as source.
* `kolmo.o → srb.o → kbz2.o → sais.o` uses the auxiliary forward sort for BZip2 reconstruction. Validate replacement rotation ties, original indices and same-cap decoding before changing the build. [Python](../../../../bindings/python/setup.py) and [Rust](../../../../bindings/rust/build.rs) include both build paths.

## Review still required

The isolated M4C1 translation unit reaches only [model.c](../../phase4c/model/model.c) and its header within the project. Review the integer logistic estimates, generated tables, arithmetic coder and hash history against their stated sources. The N4 builds reuse Phase 3 future ranks, run reinsertion, exponent and mantissa contexts and integer prediction. Review conceptual QLFC lineage, earlier interface exposure and old implementation history separately. Absence of a detected dependency does not settle authorship, rights or licences.

At the exact proposed candidate, record source hashes, compiler-generated dependency files, static archive and link maps, runtime libraries, executed routes, both mirror trees and final distribution contents. Review inactive Metal shims and adapters too. The earlier inventory's six 0.0.x crates carry all twelve paths and the sorter licence. It found no file named NOTICE in those crates or five sampled wheels. Inspect alternate attribution locations and source origins before deciding adequacy. No exact 0.0.3 wheel set, sdist, crate or matching Homebrew source has passed this check. Preserve [NOTICE](../../../../NOTICE), licence files, historic readers and the [compatibility requirements](../qualification/README.md).

## What this evidence can and cannot show

This is a **one-off record**. [check.sh](check.sh) reads four sibling worktrees and build directories outside this repository: `../p4cf/build/p4x-review-189f6373/package`, `../native59-phase4-guarded`, `../p4cf-n4-review` and `../p4-control-review/build/controls/{package,main}`. It also reads the `kolmo` found on the local PATH. None of these inputs is committed or hashed here, so nobody without those directories can rerun it, and a clean clone cannot (review finding C157-3). [observed.txt](observed.txt) keeps the hashes the run printed. They identify what was read, but they do not let anyone fetch it.

[trace.py](trace.py) traces dependencies **by name**. It follows compiler dependency files and matches symbol prefixes (`kolmo_sais_`, `kolmo_lzp_`, `kolmo_qlfc_`, `kolmo_bwt_`, `kolmo_bsc_`, `kbz2_`). It shows that no known historical file or symbol is linked. It does not show where the remaining code came from: renamed or inlined derived code would pass. An independence claim would need the inputs committed or hashed as a package, plus a content comparison (token or shingle similarity) against the vendored `sais/`, `lzp.c`, `qlfc.c` and `bwt_stream.h`. Idea-level lineage of the research models is recorded with each model: [M4C1](../../phase4c/PROVENANCE.md) is PAQ/lpaq-family, the [4C forward sort](../../phase4c/transform/README.md) is Larsson–Sadakane, and the sealed Phase 4G–4I packages are covered in [the errata](../../ERRATA-20261216.md).

## Reproduce on the original Mac

From the integration checkout run `sh research/native59/phase4cdef/lineage/check.sh` with the Mac queue idle. The [wrapper](check.sh) names all external inputs relative to this checkout. The original Git repository must retain the local guarded revision and adapter pin. Use the exact referenced packages, the main inspection tree and the unmodified peer worktree. A clean public clone alone lacks these local inputs. The check uses background QoS, the shared guard, Apple Clang dependency generation, nm and otool. It never runs a codec or measures time. Flags correspond to the pinned Mac recipes. Other architectures, compiler definitions, generated code and link-time changes require their own audits. The initial worktree setup could not lower nice priority. The trace itself requires verified background QoS.

# Phase 4G distribution and recovery

**Keep the distribution gate open.** Pinned main `8e2d15029a09eebb9060f473a774c944774304c8` can produce a working local Rust package for both exposed rebuilds. It still carries the derived sources. The package name and version alone cannot identify a recovery reader. These checks concern local previews, with no publication, registry access, installation or release decision.

## From a Git export to a Rust application

[Toolchain and package](crate.txt) · [All member hashes](crate-members.tsv) · [Locked build dependencies](build-deps.lock) · [Downstream build](rust-build.txt)

Two independent directories produced the same **901,182-byte** `kolmo-0.0.2.crate` with SHA-256 `8c7fe3b1efd74f4391a58fedd948f337240ad86a3003a7ad8e566388868e2166`. Cargo 1.99.1 verified the first package. The second repeated packaging alone. Both used a private cache containing only the eight checksummed build dependency archives and their index entries. The package itself depends on `cc` with parallel support. The saved lock fixes the local resolution including target-specific dependencies. Builds used a single Cargo job.

The 200 regular files consist of the 192 native files, README, build script, library, CLI cross-test, sync script, original manifest, normalized manifest and generated lock. The validator compares the complete path set, rejects duplicates and other member types, compares each original file byte for byte and checks the normalized package and build dependency fields. The generated manifest has its own recorded digest. Cargo excludes `links-check.sh`. No objects, archives or dynamic libraries shipped. This was a clean source export without Git metadata, so no `.cargo_vcs_info.json` was generated. A package built from a Git checkout can differ.

Every native payload matches both the pinned Rust mirror and the filtered root core. The filter retains `frontier_*` files under `src/experimental/` and excludes other experimental files. Comparing to this phase's research tree instead would conflate revisions. The package preserves `native/src/algo/sais/LICENSE` (Apache-2.0 with LLVM exceptions), its changes and README. It has no project `LICENSE` or `NOTICE` file. The manifest identifies Apache-2.0. Source headers such as `algo/lzp.c` preserve libbsc attribution. The package README's broad ownership claim needs review against those headers and [the repository notice](../../../../NOTICE).

[The consumer](consumer.rs) is a separate Cargo project with an exact-version path dependency reconstructed from the checked archive members. Its target directory starts empty, its fallback source location is absent and its dependency resolution matches the locked graph. The link check finds the static Kolmo compressor, limited decoder and `kolmo_sais_bwt_aux` symbols in the executable. Only libSystem appears as a dynamic dependency. The native archive lists 23 object files including LZP, QLFC, SAIS, BWT stream and KBZ2. The presence of the sorter is positive evidence against native independence. This does not establish which kernels ran or certify authorship by scanning names.

## Exact recovery checks

[Fixture hashes](cases.tsv) · [Six downstream results](rust.tsv) · [Earlier reconstruction](../../phase4cdef/compatibility/README.md)

Both pinned `fuzz/corpus/srbframe/t{1,2}.9e.kolmo` fixtures contain v12 codec 58 at byte 44 and a v12 child beginning at 52 with codec 18 at 96. The references are the previously inferred seed-5 bzip2 reconstruction checked against prior output hashes. Independent original author files remain unavailable.

| Public Rust operation | Result on both fixtures at T1, T4 and T10 |
|---|---|
| Full decode | Exactly 3,852 B and 4,040 B at those output limits and the declared 39,903,200 B of decoder memory (header code 42) |
| Range | Offset 121, length 129 matched the corresponding original slice. This API has no memory-limit parameter. |
| Memory one byte short | 39,903,199 B returned −12 with exact output cap |
| Output one byte short | 3,851 B or 4,039 B returned −7 with exact memory cap |
| Level 9 rebuild | At 1,073,741,824 B the writer reproduced each archived frame byte for byte. The same cap recovered its original bytes. One byte below the writer floor returned −12. |

These are API admission and byte checks. Rust returns errors without a result vector. No physical-memory, concurrency, performance, actual worker-count, streaming, fuzz generality or other-target result follows. Preserve an identifiable reader supporting both the outer rebuild and inner codec. The [historical CLI comparison](../../phase4cdef/qualification/recovery.tsv) records status 1 and no stdout for the installed 0.0.2 on both files, despite the identical version label of this preview.

## Correcting the sdist claim

[Physical and logical comparisons](sdist.tsv) · [Environment and changed members](sdist-check.txt) · [Earlier Linux record](../../phase4cdef/compatibility/sdist.tsv)

The [earlier comparison](../../phase4cdef/compatibility/sdist_check.py) established matching normalized payloads and equal **reserialized** archives for that pair. Its description of the operation as changing only timestamps was too strong. It recreates tar records with Python's PAX writer and recompresses with `gzip.compress`. It also requires distinct gzip mtimes for the pair, which is not guaranteed.

Two fresh Apple builds of the pinned Python export used `SOURCE_DATE_EPOCH=1797214890` and `PYTHONHASHSEED=0`. Each sdist contained 221 logical members, including 204 files, the same 192 native files as the filtered core, the libsais licence, no top-level project licence or notice and no objects. All file bytes, member order and checked non-time logical fields matched between A and B. Those fields include mode, user and group names and IDs, type, size, link, device numbers and other parsed PAX keys. Six file and 17 directory mtimes differed. Here the two gzip header mtimes **matched** and the raw SHA-256s differed. The earlier Linux record shows different gzip mtimes.

| Layer | Mac raw A and B | Mac reserialization |
|---|---|---|
| Gzip flags and stored filename | 8, `kolmoc-0.0.2.tar` | 0, absent |
| Gzip OS byte | 255 | 19 |
| Uncompressed tar length | 4,096,000 B | 3,870,720 B |
| Physical tar headers, counting PAX records | 442, including 221 extended headers | 221, no extended headers |
| Logical members | 221 | 221 |

An independent 512-byte tar walk counted those physical records. A negative control changed only gzip byte 9 of A from 255 to 3. The control's raw digest changed and its entire uncompressed tar was identical. The earlier canonicalizer returned the same digest for A, B and the control. This proves that equality after rewriting can conceal differences unrelated to timestamps. The control is synthetic. No OS-byte difference was found **between** A and B.

The sorted file payload SHA-256 `55c9b01ee3ae49390d490efe8487bfdfdc1271fe19a39e3fc231e5d722dca95d` agrees with Linux. The Mac rewritten archive hashes to `50ff6deaca692d00eb53f071010eab9cfad9b9474d6e78b1d5e6931ddde9c771`, different from the prior `510fb164…`. Owner fields, compression implementation and toolchain are among the unisolated variables. The historical Linux raw pair was unavailable for byte-level comparison. No inference about all its transport fields or cross-platform byte reproducibility follows.

## Wheels and other channels

| Preview labelled 0.0.2 | Wheel length | Members | Object files | Uncompressed object bytes | LICENSE / NOTICE |
|---|---:|---:|---:|---:|---|
| [Earlier Linux x86-64](../../phase4cdef/compatibility/wheel.tsv) | 2,551,500 | 35 | 29 | 2,852,728 | Both absent |
| [New Apple arm64](wheel.tsv) | 2,106,113 | 29 | 23 | 2,108,688 | Both absent |

The Mac wheel came from sdist A with a local macOS 11.0 arm64 target. [All member hashes](wheel-members.tsv) show `_kolmo_build/o*.o` alongside the shared library. [The build recipe](../../../../bindings/python/setup.py) puts intermediates directly inside the Python build output. Before release, move them outside the packaged directory and check the entire wheel list. The [link record](wheel-link.txt) shows the install name and libSystem. The arm64 dylib exports the sorter. An isolated interpreter loaded the unpacked module and library from the wheel and passed all six full, range and short-limit checks. No package was installed. This does not test installation, deployment on macOS 11, the manual release pipeline or PyPI files.

The build emitted warnings about the licence table (setuptools' stated deadline of 18 February 2027), licence classifier, legacy wheel command import and direct setup invocation. The manifest found no matching excluded objects, byte compilation was disabled, and Clang warned about an ignored optimize attribute in `audio.c` and a constant logical operand in `graph.c`. The two local scripts leave the production packaging and notices intact.

| Channel | Evidence and unresolved release work |
|---|---|
| crates.io | This local source package and separate consumer used a pinned dependency cache. Inspect the actual VCS-bearing candidate, resolved graph, native link inputs and registry digest. The [earlier local archive inventory](../../phase4cdef/qualification/archives.tsv) already records multiple different 0.0.2 crate hashes. |
| PyPI | The [CI wheel workflow](../../../../.github/workflows/wheels.yml) and manual Apple build have different inputs. Check the exact sdist, all final wheels after repair, expected notices, dependency lists, clean installs, hashes and available attestations. |
| GitHub source and CLI | The [release workflow](../../../../.github/workflows/release.yml) uses a full Git export for source and lists the CLI, README, project licence and notice for the three CLI archives. The CLI list lacks a separate libsais licence. Audit the actual signed artifacts and linked code. No release archive was built or authenticated here. |
| Homebrew | The [formula](../../../../packaging/homebrew/kolmo.rb) pins GitHub's auto-generated tag archive and explicitly installs the built CLI. That archive is distinct from the workflow source tarball. No matching tarball or installed-file inventory was verified here. |

Retain all existing attribution pending review. Compare the actual candidate's full source, both mirrors, inactive Metal shims, compiled code and distributions before any notice change. The [release gates](../../../../RELEASING.md) require package-content checks in the notice-change PR and integrated qualification on the exact candidate. This review supplies no registry attestations, legal determination or 0.0.3 result.

## Offline replay

From the repository root on an idle Apple arm64 Mac, run sequentially under the queue guard. Use a fresh output directory. The recorded tool versions are in [crate.txt](crate.txt) and [sdist-check.txt](sdist-check.txt). The Python driver expects Python 3.11 with tar extraction filters, setuptools and wheel already available. Cargo needs the cached sparse crates.io index and eight archives listed in the lock. It will fail closed if an archive is absent or mismatched.

```sh
set -eu
p=research/native59/phase4g/distribution
g=research/native59/phase4cdef/guard.py
out=$(python3 -B "$g" mktemp -d)
python3 -B "$g" python3.11 -B "$p/audit.py" "$out"
python3 -B "$g" python3.11 -B "$p/python_audit.py" "$out"
for f in crate-members.tsv cases.tsv rust.tsv
do
    python3 -B "$g" cmp "$p/$f" "$out/$f"
done
```

Only trusted local exports and build outputs are in scope. A first driver invocation looked up `src` relative to the research subdirectory and failed before building. Running Git at the repository root fixed the path. The initial offline packaging probe skipped verification. The complete run verified the package and built the independent consumer. After changing the consumer to report the measured equality directly, a second full run reproduced the crate hash, member manifest and six result rows byte for byte. Binary hashes and object names in the build receipt identify one build. Do not require them or raw sdist hashes, mtimes and local wheel hashes to match across paths, toolchains or hosts.

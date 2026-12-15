# Nested codec 18 recovery through the codec 58 rebuild route

**Both 9e fixtures recovered byte for byte** on pinned main `8e2d15029a09eebb9060f473a774c944774304c8` at T1, T4 and T10. [All six rows and hashes](recovery.tsv). These are exposed test fixtures. No timing or independent corpus was involved.

## What the original bytes should be

The [earlier readback](../qualification/recovery.tsv) had output hashes but no historical plaintext in its manifest for these two files. The Ue siblings contain inner codec 7 in place of 18. Their decoded bzip2 members revealed the vocabulary, the compressed levels and the split. Matching the initial words against the deterministic Python generator gave seed 5 and the word ordering in [originals()](check.py). This is a reconstruction inferred from the siblings. No original author script was located.

The resulting 8,000 words occupy 45,582 bytes. Python bz2 regenerates t1 as one level-9 member (3,852 bytes) and t2 as a level-1 member for the first 20,000 bytes followed by a level-9 member for the remainder (4,040 bytes). Both match the earlier SHA-256s. The main CLI then **re-creates all four archived frames exactly** at T1, including both Ue controls. The last two columns in the TSV are those per-file T1 writer checks repeated alongside the decoder rows. These independent bzip2 calculations and exact archive comparisons increase confidence without establishing an independent author provenance chain.

The fixture directory has Git tree `b67bacbd9ea93fd6339fc93f76dcdcb0c2f8e044` from introduction `48ae28eb` through main, the integrated research base and [the scanner change at 890c3f3a](https://github.com/adnaneben/kolmo/pull/156). That change walks v12 children from the end of the four-byte plan prefix, checks whole-frame placement and extent, handles multiple font children and covers the prior 44 hits plus these two. It is a diagnostic inventory. It grants no decode support or migration waiver.

## Migration matrix

| Reader or operation | Result and decision |
|---|---|
| Installed 0.0.2 | The earlier CLI check returned 1 and wrote no stdout for either file. Do not recommend 0.0.2 for these rebuilds. |
| Current main C API | The [test](check.c) checks header size, nested frame size, exact-capacity buffer, regular-file and memory-to-fd outputs, bounded CZN1 stream reads, genuinely non-seekable pipe input and output, and a 129-byte range. Each matches its generated reference. Preserve an exact pre-retirement reader with both rebuild and codec 18. |
| Memory and output limits | Both frames declare 39,903,200 B. The declared amount passed. One byte below failed with KOLMO_ERR_MEMORY and no regular-file or pipe stream output. A pipe output limit one byte below likewise failed with KOLMO_ERR_LIMIT before committing output. Buffer destination and output limits one byte below returned KOLMO_ERR_DSTSIZE and KOLMO_ERR_LIMIT respectively. This tests admission, not process footprint or concurrent #150 compliance. |
| Query | The unindexed whole-line query returned 11 rows and appended a final LF to both inputs. Use the binary decode APIs for recovery. |
| Python and [Rust](binding.rs) | Each source binding recovered full and partial bytes and refused both short limits using the same pinned main C core. Distributed wheels and crates still need separate inspection and runtime verification. |
| Future retirement | Before removing either route, preserve a reproducible reader, identify the required version explicitly on unsupported input and check all APIs for consistent refusal without committed output. Test every nested context, graph and fallback path separately. Two successful cases cannot establish general compatibility. |

The non-seekable extension was run on Linux x86-64 against a fresh archive of pinned main. Both fixtures passed at T1, T4 and T10 in optimized and ASan/UBSan builds. LeakSanitizer could not start under ptrace and was disabled for the successful sanitizer replay. The new cases still require independent review and an Apple replay. They do not change the earlier source-binding or distributed-package limits.

## Local wheel boundary

[wheel.sh](wheel.sh) builds a wheel without network access from the Python binding in pinned main, installs it into an empty target and runs both nested rebuild fixtures at T1, T4 and T10. Full recovery and a 129-byte range match the reconstructed originals. One byte below the memory declaration and one byte below the output limit are refused through the installed module. [The recorded Linux wheel](wheel.tsv) is 2,551,500 B and has SHA-256 `edc71c7bb0394f5231d593ee79ee2287e96c9f0d4d0ae050c662d1d0d19127dd`.

This packaging preview also preserves two losses. The wheel calls itself 0.0.2, contains 29 object files with 2,852,728 uncompressed bytes and contains neither `LICENSE` nor `NOTICE`. Current setuptools also warns that the licence table and licence classifier are deprecated, with support for the table scheduled to end on 18 February 2027. It was built locally from the Git source, not downloaded from PyPI and not covered by a registry attestation. It therefore proves that the current wheel recipe carries a compatible core, but does not prove the contents or provenance of any published artifact and does not qualify the eventual 0.0.3 package. The crate and every other distribution channel remain open.

[sdist.sh](sdist.sh) builds the pinned source distribution twice from separate clean Git archives with the same `SOURCE_DATE_EPOCH`. The two gzip archives have different SHA-256 digests, while their 221 members and normalized file payload digest `55c9b01ee3ae49390d490efe8487bfdfdc1271fe19a39e3fc231e5d722dca95d` match. The gzip header timestamps differ. The only tar member metadata differences are the mtimes of six regular files and 17 directories; every mode, owner, group, type, link and non-mtime PAX field matches. Rewriting only those times to zero produces byte-identical canonical gzip archives with SHA-256 `510fb164aff230f88667161750618e08f9e72be97d20e2bf43896e494bb530e6`. The top level contains no project `LICENSE` and no `NOTICE`. Its one licence file belongs to the bundled libsais subset. No object file is present. This confirms a reproducibility and provenance gap in addition to the wheel losses. It does not inspect the published PyPI sdist.

## Repeat on Apple arm64

The replay used Apple Clang 21, Python 3.9.6, Rust 1.99.1, static library SHA-256 `bf2ca9739b9172ea5e9b1b956ad8bb603853283cb7b5c71c626e6ab2ecccda88` and CLI SHA-256 `8430bac19c436566a77be2e599f4350f42075dbcd74d1fcb0e98ba5b88699ec1`. The tool checks source blobs against the pinned Git tree and prints local binary hashes. Both bindings are built directly from Git sources against that library. The shared Python library is relinked from those same objects.

From the repository root with both commits available, use the fresh directory below or reuse the already built main tree from the control check. The Mac refused the nice adjustment on the original check. The C test and Python runner confirmed background thread QoS. No compiler priority or inherited worker priority is assumed.

```sh
set -eu
p=research/native59/phase4cdef
d=$(mktemp -d)
git archive 8e2d15029a09eebb9060f473a774c944774304c8 src Makefile experimental.mk | tar xf - -C "$d"
python3 "$p/guard.py" nice -n 19 make -C "$d" -j1 CC=cc build/kolmo
python3 "$p/guard.py" nice -n 19 python3 -B "$p/compatibility/check.py" "$d" > "$d/recovery.tsv"
cmp "$d/recovery.tsv" "$p/compatibility/recovery.tsv"
```

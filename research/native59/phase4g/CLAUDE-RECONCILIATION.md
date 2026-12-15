# What reached main

15 December 2026, Riyadh. [Ownership](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7710033994) · [overnight checkpoint](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7723658259) · [4G claim](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7725898401) · [source comparison](lineage.json)

Claude Code developed the specialist branches under the repository owner's Git identity. The pull requests identify the implementation lanes. Git authors, code contributors and independent reviewers are distinct. The landed history is authoritative for behaviour. A closed development PR alone says little about availability.

## From the original branches to 8e2d1502

Numbers in the last column count changed paths under src and tests on the original branch relative to its fork with the landing parent. A differing blob includes shared integration edits or even a comment change. See the two path lists per PR in the JSON. The hashes in the middle column are on [#151](https://github.com/adnaneben/kolmo/pull/151) before its rebase.

| Original PR and tip | #151 → main | Original touched paths differing at landing | Change from the original and test anchor |
|---|---|---:|---|
| [#138](https://github.com/adnaneben/kolmo/pull/138) rebuild-switch 0c7e0ffa | direct → 1efd7097 | 0/6 | Bit 512 and parsing only. The subsequent routes consume it. See test_rebuild_switch.py. |
| [#129](https://github.com/adnaneben/kolmo/pull/129) jpeg-recompress 87cc6c71 | direct → 798b6ade | 1/104 | Same kjpg.c. CLI integration differs. Codec 52 has its own gate and independent reference decoder. Test with test_kjpg.c and kjpg_reference.py. |
| [#134](https://github.com/adnaneben/kolmo/pull/134) font-transform 5422f956 | 3b59f105 → 204f6d2f | 10/15 | font.c differs only in the FORMAT section number. Shared exact nested end and whole-frame checks now also cover SQLite and video. test_font.c, verdict §39. |
| [#128](https://github.com/adnaneben/kolmo/pull/128) lzw-bzip2-rebuild 5aac2ab3 | a630646c → 48ae28eb | 8/20 | Same srb.c. Generic scanner goes last. At 8e/9e compare with #117's merged alternative. test_srb.py, test_srb_threads.c, test_rebuild_merge.c and §38's narrow probe exception. |
| [#131](https://github.com/adnaneben/kolmo/pull/131) columnar-unwrap 0cc09e9b | ad271289 → 5085a760 | 13/39 | Same kcol.c. Dispatch moved out of compress_core. Column splitting takes precedence, trailing nested data refused. test_kcol.py, kolmoresource.c, §37. |
| [#133](https://github.com/adnaneben/kolmo/pull/133) ml-weights-gaps f16c3e00 | b9087f53 → b934f6c1 | 6/10 | Net tensor change, not the branch merge history. Shared metadata includes SQLite, columnar and the GGUF/zip64 regression fixes found during integration. test_weights.c and retained fuzz regressions, §§43/45. |
| [#132](https://github.com/adnaneben/kolmo/pull/132) deflate-reconstruct 45466937 | via #125 → bc1c9290 | 2/3 | KReflate landed through PDF, with null/empty handling and the cost ceiling rechecked on the complete wrapped diff. test_kreflate.c and research/reflate. |
| [#125](https://github.com/adnaneben/kolmo/pull/125) pdf-deflate-rebuild 92c2f890 | d1b3b5fd → bc1c9290 | 14/26 | Same pdfflate.c. Uses #128 KLZW, #134 font transform, #129 KJPG and shared nesting. Cost includes JPEG when applicable. test_pdfflate.c, test_pdfroute.c and [§§35/46](../../../benchmark/pdf/RESULTS.md). |

The trial branch started at 1e779916. [#149](https://github.com/adnaneben/kolmo/pull/149) landed at ea9aeaf7 before the five commits. A first strict blob-delta check failed on the Makefile. Inspection showed that #149 added independent test targets. [trace.py](trace.py) compares both sides of every non-Makefile delta, then checks the added and deleted Makefile lines for each step. All five matched. The only final tree differences from d1b3b5fd to bc1c9290 are the 16 paths introduced or edited by #149. The independence docs and tests match #149. No equivalence of arbitrary original branches is inferred.

Other prerequisites include [#127](https://github.com/adnaneben/kolmo/pull/127) SQLite at 202434f4, [#139](https://github.com/adnaneben/kolmo/pull/139) stepped limits at d9d9ebc3, [#140](https://github.com/adnaneben/kolmo/pull/140) KLZMA mapping at c89c88f2 and [#117](https://github.com/adnaneben/kolmo/pull/117) segment merge at 1e779916. The old PDF content-model study 4ba1ba0e records measurements only. Its personal inputs were neither accessed nor reused. No additional JPEG or PDF image route follows from a branch name.

## Checks and control identity

At inspection the old #125, #132 and #133 tips showed CI failures. Their replacements passed #151's checks, including fuzz. #151 reports local per-commit make check, release docs, deterministic frames, size ledger and final sanitizers. Its cross-route comparisons and 730-entry comparison to the older binary are historical evidence. We independently compared the tracked ledgers. Of 670 old rows, 669 stayed identical and generated bf16 at level 2 changed. Sixty new PDF rows bring the ledger to 730. No row was removed.

[#155](https://github.com/adnaneben/kolmo/pull/155), [#157](https://github.com/adnaneben/kolmo/pull/157) and [#158](https://github.com/adnaneben/kolmo/pull/158) are stacked research drafts. [#156](https://github.com/adnaneben/kolmo/pull/156) is a separate fixture scanner. Their latest CI statuses were green with fuzz skipped. #150 remains an open issue. No review sign-off follows from an empty review list.

The checkout moved by fast-forward from ae165344 to d9377d62. Its origin is a local checkout. Live main is 8e2d1502. The stack runs through 78866c3d, f8e1b614 and 06e1cefe. The research base includes d89e0cc5 and 55a34fb5 affecting api.c, decode.c, stream.c and kolmo.h plus both mirrors. For this reason stock main here means a pinned main build, and an unchanged research reader is named separately. [Inventory](CODEC-INVENTORY.md) · [Qualifications](QUALIFICATION.md).

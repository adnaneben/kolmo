# Phase 5 decision · 14 December 2026, Riyadh

**No-go for selection or promotion.** The safe H router recovers G's offset-copy miss. Its serial model buys smaller research frames with unacceptable time and memory costs on the two cases where it wins. The original 189f6373 binaries are unchanged. [Claude's result](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7711897917) · [paired recomputation](../s58/README.md) · [production comparison request](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7712481482) · [acceptance rules](../../../../docs/ACCEPTANCE.md)

## Two different comparisons

[§58](../s58/paired.csv) measured H versus research A and its identical twin on Apple M5. All 960 cells restored across five rounds and T1/4/10. The estimates below are medians of within-round ratios. The combined latency is derived from the two measured intervals. It is not a direct end-to-end measurement. A is policy 4 built from the reference objects, while H uses the Phase 4E kernels and the paired inverse, so every H/A ratio also contains a build difference ([16 December correction](../s58/README.md)). The direction of the events and tar costs is robust and the no-go stands. Their exact magnitudes are not separated from that build term.

| T1 workload | Size saved vs A | H encode time / A | H decode time / A | Combined latency / A | Larger peak RSS ratio |
|---|---:|---:|---:|---:|---:|
| events.jsonl | 20.55% | 7.20× | 17.91× | 10.37× | 7.90× |
| src.tar | 9.01% | 6.84× | 13.10× | 9.02× | 1.73× |

Both exceed the 4 MiB RSS slack and the section 3 limit at every thread count. Neither can pass a bounded tier even if every incoming size win held on fresh data. No meaningful thread scaling was observed on the 27 groups with all four medians at least 1 ms. Retain the 21 timer-limited groups and outlier control pairs. Trailer decode H was about 2.7% slower than both A controls in all 15 pairs, and gray decode H was about 2.7× faster than A (H/A 0.372–0.377). A and H wrote identical frames on both inputs. Both are build observations, not effects of H's router, and neither changes this decision. G is rejected on trailer (+1,045,500 B). On random, H and G store equally sized raw frames, yet T1 H encoding took 110.730 ms against G's 0.149 ms. With G below 1 ms this is a warning about the work performed, not a scored speed ratio.

[The new controls](../controls/README.md) cover the exact eight exposed inputs with 96 successful untimed checks. M runs actual main 8e2d1502 level 9 as a one-shot buffer service, verified against CLI digests. C runs its default standalone codec 18. H is a complete P4X1 frame, M a complete production container and C a bare payload. No comparison here implies equal services.

| Input | H bytes | M bytes | C bytes | H minus M |
|---|---:|---:|---:|---:|
| runs | 1,653 | 2,488 | 2,436 | −835 |
| skew | 406,390 | 417,532 | 417,480 | −11,142 |
| random | 1,048,596 | 1,048,628 | decline −3 | −32 |
| code.x86 | 393,020 | 334,439 | 369,996 | +58,581 |
| events.jsonl | 14,684 | 13,448 | 17,442 | +1,236 |
| gray-big.pgm | 370,727 | 345,929 | 360,326 | +24,798 |
| src.tar | 701,828 | 722,882 | 722,830 | −21,054 |
| offset-copy trailer | 1,073,775 | 1,084,023 | 1,088,872 | −10,248 |
| **Total** | **4,010,673** | **3,969,369** | **7 eligible** | **+41,304** |

The 32-byte difference on random reflects framing. The largest loss is code.x86. The apparent JSONL win over A becomes a loss against M. No new timing versus M or C has been returned at this checkpoint. [The two-encoder portfolio](../portfolio/README.md) remains a separately priced size-only Ultra+ experiment, excluded from every new timed group and from this decision about bounded defaults.

## Reproduce the handoff

The [request](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7712481482) uses [cells.tsv](cells.tsv), seed 260519, five rotated interleaved rounds and independent M/M2 and C/C2 controls. Seven inputs take five arms. Random takes H/M/M2 only. Two directions and three thread counts give 1,140 cells maximum. Only Claude can run this through the existing locked controller. Do not pool §58 timings into this session.

The verifier reads the original inputs, checksums and Git blobs only. It does not run codec cells. At the project root of the qualification worktree, run

```sh
set -eu
d=build/paired-26f05d49
p=research/native59/phase4cdef/paired
python3 "$p/handoff.py" "$d" | cmp - "$p/cells.tsv"
cmp "$p/cells.tsv" "$d/cells.tsv"
shasum -a 256 "$d/cells.tsv" "$d/package/SHA256SUMS"
```

The [source adapter](https://github.com/adnaneben/kolmo/commit/26f05d49effd58661d66f21ab6c4b6599e680aeb) is pinned independently of later documentation. The raw inputs and binaries stay off GitHub. The 229 source entries, main CLI, H and both clone pairs verify. The original H package at 189f6373 and original #155 head f8e1b614 differ by eight documentation and manifest files only.

## Other mandatory gates

- [Memory](../resources/README.md) and [codec 18](../codec18-cap/README.md). The default codec undercounts at least 1,731,668 B of live requests for a 16 MiB T10 witness. Do not rely on that declaration for interim qualification. Keep the optional static retry disabled. Charge actual transformed size, staging, simultaneous jobs, runtime and rounded declarations before admission. Do not substitute the measured floor for a safe ceiling. The research checks establish deterministic short-cap behavior on their panel and all four concurrent overlaps. Production pressure and same-cap coverage remain open.
- [Compatibility](../compatibility/README.md). The two nested rebuilds recover using pinned main through C and source bindings. Preserve that reader. The installed 0.0.2 reader cannot recover these two files. [#156](https://github.com/adnaneben/kolmo/pull/156) corrects the diagnostic inventory, not decoder support.
- [Lineage](../lineage/README.md). Historical components remain reachable in main through both BWT and BZip2 rebuild. Absence from the research link set does not prove origin or justify licence removal. Preserve notices and all historical readers. Independent provenance, exact link inputs, bindings and final package inspections remain mandatory.
- [Architecture](../architecture/README.md). Keep N4 and P4X1 distinct. Require real M5, AMD and Intel receipts, deterministic output and full candidate-specific safety tests. No selection on runner labels.
- [Original matrix](../qualification/README.md). Keep all earlier adverse results and incomplete tests. Independent review and a newly sealed corpus remain with Claude. Require per-tier acceptance, all sizes and stacking partners, direct latency, instructions, concurrent physical memory and exact-RC integrated review. Gate 1 remains satisfied. Gate 2 remains open.

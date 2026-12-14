# Negative results retained

- **Original control.** Phase 3 lost on runs by 728 B and skew by 2,154 B. Both remain in the two-attempt result. Its eight historical repository losses remain recorded in [the previous table](../phase3/validation/cross.tsv).
- **Sparse N4.** Relative to codec 18 it lost on text:65535:5 (+91), text:262143:11 (+83), runs (+774), skew (+2,154), 4 MiB text (+6,214) and 8 MiB text (+14,370). Its repository total grew 22,533 B vs P3. One CSV switched from long matches to transposed lanes and grew 24,396 B to 37,421 B. The separate [M4 experiment](model/VALIDATION.md) used a different lane entropy path and grew 24,722 B on that file. Do not mix these two observations.
- **Original matcher with unconditional new diffuse coder.** Two LZP synthetic cases grew by 491 and 497 B vs P3. The direct entropy guard removed both losses without changing the reference.
- **Blind match retry.** [Seven extra scans](model/fallback/README.md) covered 62.1% of the open model panel and added 52,114 B. Reject that policy.
- **Two-attempt N4.** All losses to codec 18 in bytes are retained below. It costs an extra n+24 temporary bytes and potentially a second sort. The development-only lower bound on output size cannot justify default routing.
- **Hardware.** SIMD fused queue traffic increased on the records sample before the live-alphabet cutoff. Operation counts do not measure cycles or power.
- **Build and harness failures.** The first cross-build encountered an unused static checksum helper. It became inline. Adding coder 8 caused the original mode-coverage assertion to fail. The updated suite requires all previous modes and bit 8 (0x15f). The first archive replay used a subdirectory-relative path and stopped. A repository-root archive command allowed a full replay. A missing guard manifest initially stopped a run before measurement. No partial outputs enter these tables. An old launcher printed a stale N3 stage label and the first control invocation omitted the matcher flag. The two unsuffixed window/control folders are excluded from handoff.

| Panel | Positive differences against codec 18 for the two-attempt candidate |
|---|---|
| 30 synthetic | None |
| Nine larger | runs +728, skew +2,154 |
| 12 repository | FORMAT.md +364, cli.c +19, archivers.jsonl +1,784, cells.csv +407, sizes.tsv +40, decision.png +1,248 |
| Nine model | mixed.bin +884, code.x86 +2,371, bigprog-arm64 +1,570, source.tar +12,511, text1 +3,145, text8 +26,826, tar1 +865, tar8 +4,225 |

## Route integration

The SQLite affine trial regressed on five of 11 cases. The combined GIF overlay failed stock decode on 11 changed test frames including the synthetic control. On labels, observed peak encode RSS rose from 41.8 MB to 239.5 MB. The output formats and memory budgets require review. All eight experiments remain outside production. [Full individual decisions](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689628453).

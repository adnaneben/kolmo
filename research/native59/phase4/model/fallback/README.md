# M4 with a second long-copy pass

**Decision** Reject a blanket retry on size grounds. No result here measures throughput. The rule and nine-case cohort were committed in [PLAN.md](PLAN.md) at ecbd6972 before running the experiment. No transfer or sealed holdout inputs were used for this comparison.

When the sparse transform declines or yields more than floor(7n/8) bytes, the automatic encoder retries the original P3 matcher before record detection. The second matcher reuses both buffers, so the P3 arena budget still suffices. Both matchers are O(n) with fixed limits and the same wire grammar. No decoder or signalling change is needed. All nine frames round-tripped and decoded through the original M4 executable. The six inputs where the second matcher was skipped or failed admission retained identical M4 frame hashes.

| Nine-case comparator | Bytes with raw fallback | Retry minus comparator | Retry wins / losses / ties |
|---|---:|---:|---:|
| P3 adaptive | 4,994,265 | −655,650 | 3 / 0 / 6 |
| M4 sparse + lag rANS | 4,286,501 | +52,114 | 0 / 3 / 6 |
| Codec 18 | 4,273,136 | +65,479 | 1 / 8 / 0 |
| M4 retry | 4,338,615 | 0 | |

The new extra pass ran on 7/9 blocks totalling 17,297,440 of 27,872,862 raw bytes, or 62.1%. These are input bytes submitted to the additional matcher, not physical memory traffic. Only three retries passed the original admission threshold. All three made the final frame larger than M4. The shorter intermediate stream failed to predict final compression.

| Case | Retry transform bytes | M4 frame | Retry frame | Increase |
|---|---:|---:|---:|---:|
| bigprog-arm64 | 744,450 | 124,112 | 139,552 | 15,440 |
| source.tar | 2,493,691 | 631,501 | 645,809 | 14,308 |
| tar1 | 272,367 | 55,509 | 77,875 | 22,366 |

Reduced sort work on the three accepted retries could offset some scan cost, but would need independent queue measurements. Four rejected retries added a scan with no change in output. The underlying M4 substitutions already have separate transfer losses. This decision does not promote any variant.

## Reproduction

With REVIEW set as in the parent README and the Mac queue idle, invoke `./screen.py` to reproduce [fallback.tsv](fallback.tsv). It verifies every input hash and uses the stored per-case P3, M4 and codec 18 prices in iteration3.tsv. The M4 header is included in frame and priced separately against external raw fallback. The screen records sparse result bytes, retry flag, raw bytes submitted to retry, result bytes of the last copy attempt, and whether that final candidate met the 7/8 bound. A zero-length result means decline. The only model change is in [retry.c](retry.c). The screen build enables stderr instrumentation with P4_RETRY_SCREEN. Do not use that instrumentation in a timed build.

Run `./test.sh` for the separate synthetic correctness tests of the retry wrapper. Both optimised and ASan/UBSan runs completed 1,600 exact-arena trials, 1,194 copy streams produced and 406 matcher declines. These counts are before the automatic pipeline's 7/8 check. The synthetic trials are excluded from the size comparison.

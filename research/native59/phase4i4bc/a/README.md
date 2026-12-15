# A · Image residuals, decision E

**Reject both replacements.** Neither recovers the removed sorted image trial. The single selected win does not justify a new automatic gate or entry into transfer. This is a development screen on 1,412,796 raw bytes, twelve files from six related pairs, counted once at T1 per preset. All primary amounts below are complete archive bytes.

[Preregistration](PLAN.md) · [derivation, grammar, references and schema](DESIGN.md) · [generator](panel.py) · [all receipts](rows.jsonl) · [every automatic loss and inversion](effects.csv)

| Scope | M, R and R0 each | Z14 | A1 | A2 | A1 wins / ties / losses vs M | A2 wins / ties / losses vs M |
|---|---:|---:|---:|---:|---:|---:|
| Direct graph including nonpixels and fallback | — | 801,441 | 656,836 | 694,133 | — | — |
| Automatic -8 | 590,313 | 614,105 | 594,155 | 614,105 | 1 / 4 / 7 | 0 / 4 / 8 |
| Automatic -9 | 564,957 | 565,111 | 565,111 | 565,111 | 0 / 11 / 1 | 0 / 11 / 1 |
| Automatic U | 540,416 | 541,367 | 541,367 | 541,367 | 0 / 9 / 3 | 0 / 9 / 3 |

### What changed

1. Against a legal rANS14 residual with both alternatives paying for the same uncompressed PNM header, A1 won ten direct graphs and tied two STORE fallbacks. A2 won seven, tied two and lost three, worst +6,714 B. There is a narrow C signal for the conditional A1 body against that control. It cannot establish that an original image specialist or a complete product is better.
2. At each of -8, -9 and U the second image call occurred on nine of twelve files per overlay. Neither Z14 nor A2 supplied the selected trial bytes. A1 supplied three at -8 and none at the other levels. KIMG had six attempts per higher preset in each overlay, selecting three at -9 and one at U. The two noise controls and grayscale speckle bypassed the second slot. Raw candidate size alone cannot predict the automatic result.
3. On **RGB speckle**, A1 saved 909 B (68,843 → 67,934) at -8. KIMG won -9 at 59,917 B and CMI won U at 57,433 B. On **RGB bands**, the A1 residual beat the incumbent residual by 176 B (60,072 → 59,896), yet the graph grew 358 B (60,235 → 60,593). A stored 617 B header replaced 84 compressed bytes and a length varint grew one byte. Padding was deliberate for the 128 KiB boundary. It is not evidence of typical photographic metadata. Gray bands also grew 1,049 B despite an actual A1 selection.
4. The biggest A1 loss was **RGB ripple** at -8. Stock encoded to 7,581 B including a 7,464 B sorted residual. A1 forced 11,619 B. The first graph stayed at 9,647 B, 2,066 B worse than stock and larger than -7 at 7,843. RGB dither grew 571 B on 846 B, the largest relative loss. Each overlay added -8 inversions on RGB ripple and both contour probes and one U inversion on RGB contours. The existing reversals remain in the table. On A2 and Z14 the largest absolute growth at -8 was 9,703 B on RGB speckle.
5. Even allowing a free per-file choice among M and all three automatic overlays saves only 909 / 590,313 (0.154%) at -8 and zero at -9 and U. Dropping the speckle pair removes all possible gain from that menu. This is an optimistic diagnostic for six synthetic groups, never an admissible selector. There was no tuning or subsequent trial. A future test could separate the price of the nonpixel leaf from the conditional residual price in fresh RGB families, retaining an independent, bounded choice for both streams.

### Checks and limits

- [Run harness](run.py) retained 240 T1 automatic calls, 16 additional T4/T10 calls across two named -8 cases, and 60 direct frames including 24 scalar challenges. One outer block owner on every automatic overlay. All 316 restored exactly. All matched stock frames agree across pins. The private magic was rejected by each stock reader. All Z14 direct controls also passed the three stock readers after restoring standard magic and its header CRC. Every own decoder succeeded at its declared limit and refused one byte short. Four targeted corruptions per GA frame were rejected. The C decoder read both native and scalar outputs. The Python inverse reconstructed all 20 coded, non-duplicated direct GA planes and their original source headers.
- The [four ASan/UBSan body probes](safety.out) cover all shorter encoded lengths, extra input, bad width and length, invalid channels, out-of-limit size and final-word corruption. Their [driver](safety.c) tests the new body only. The graph adapter, complete stock translation unit and concurrency did not receive sanitizer qualification. Scalar builds disable vectorization for the changed translation unit and force the existing MED reference. Linked stock support objects remain native. No hardware performance, universal cap, concurrent-call, wider format or legacy-read verdict. Mutable diagnostic mode is set before a single serialized call. The host and input scope must stay restricted.
- The initial scratch export had a different static-library digest (f4657ac94baf95bd7314c0a28cfb09ac458956d537268b937b336c147d08436c). The identity check stopped before compilation or data. Used the matching development archive c05d9ee0… from #161's recorded build instead and checked all source objects. Both translation units emitted inherited audio attribute and graph constant-expression warnings. [Native](native.json) and [scalar](scalar.json) build receipts preserve them. No new wire IDs, third-party imports or public formats.

### Reproduction

From the repository root under the shared-host guard, run the following offline audit. It checks the complete cell set, prior binary identities, five deliberate ledger mutations, individual wins and failures, and byte totals. It does not invoke an encoder or regenerate an evaluation panel.

```sh
python3 -B research/native59/phase4cdef/guard.py /opt/homebrew/bin/python3 -B research/native59/phase4i4bc/a/verify.py
```

The original procedure used two guarded [overlay builds](overlay.py), one each for native and scalar. Arguments were the parent of the pinned M export, the #161 clean service directory, empty scratch root shared by the builds and build label. The procedure checked the M library and all three service hashes before compiling. The sanitizer command used Apple clang with `-std=c11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all` on safety.c. Run records were staged by passing run.py the service directory, scratch root and one key in panel.py order. The initial staging invocation of verify.py used `--collect` with the scratch root. Use the offline audit on this record. No older transfer, frozen package or sealed resource is part of this study.

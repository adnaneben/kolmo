# Level-8 STORE fallback — rejected after one locked evaluation

**The development result did not transfer.** Reject automatic adoption of the fixed overlay and keep Phase 4I.5 on hold. Both panels used the same overlay S and compared it separately with main M `8e2d1502` and the actual RC R `ab747ee3` (#47/#96). The [preregistration](PLAN.md) and [recipes](recipes.py) were committed at `3e9a99bd` and [posted to #57](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7740847911) before inputs. Development passed. The [fresh lock](LOCK.json) was committed at `011d6ff6` and [published with its digest](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7741056565) before the single fresh run.

| Level 8 T1, complete frames | Families | Each stock pin | S | Saved | Wins / ties / losses |
| --- | ---: | ---: | ---: | ---: | ---: |
| Development primary | 12 | 354,726 B | 338,722 B | 16,004 B (4.51%) | 2 / 10 / 0 |
| Locked fresh | 8 | 271,150 B | 271,150 B | 0 B | 0 / 8 / 0 |

On development the dictionary family saved 11,991 of 41,012 B and bursts saved 4,013 of 61,492 B against each stock pin. Both beat 2%. Eight level-8 T1 trials presented 339,999 total bytes to KLZMA after BWT reached STORE. Six trials declined within the fixed output allowance. The modeled codec-work ceiling reached 4,980,736 B. Removing dictionary reduced aggregate savings to 1.28%. The descriptive paired family-bootstrap interval ranged from an 11.89% gain to parity. These data describe the generated panel. [Development receipts](evidence/dev.jsonl) · [Family sensitivity, worst effects and prior inversions](evidence/dev-score.json)

Six fresh inputs produced coded stock level-8 outputs. Two produced STORE. The 65,536-byte boundary fixture fails the preregistered size restriction. The 37,376-byte couplets input showed a full-length BWT decline preceded by coding trials on a 37,368-byte intermediate. It failed the composite plain-route eligibility check. The trace records the prior attempts and that the fallback did not run. It does not expose the precise predicate that stopped this case. The overlay selected no fresh family and matched input-by-input stock archive sizes on both pins. There was no worsening of an existing inversion and no new inversion in either panel. The zero-win outcome fails both the aggregate and two-family gates. This evaluates the automatic service under its fixed policy. It leaves the body-level potential of a different policy unresolved. [Fresh receipts](evidence/fresh.jsonl) · [All fresh effects and gate results](evidence/fresh-score.json)

## Verification and custody

- There were 280 ordinary development cells and 160 ordinary fresh cells, including S trace parity. All emitted archives restored under M, R and S. The matching T1/4/10 archive hashes agree for level 8 in each arm. Eight additional below-floor encode calls returned `KOLMO_ERR_MEMORY` before the fallback. The changed frames also passed the recorded negative checks for truncated input, short output, altered checksum and one-byte-short declared decode memory.
- The isolated source overlay writes native codec 24 using the stock frame writer and normal stock readers. The original BWT invocation is visible in each admitted trace. S matches M byte for byte whenever it bypasses the fallback or the fallback declines. The former phase directories, production sources and CI workflows remain unchanged. Encode and decode throughput, physical footprint and latency remain unscored. Claude retains exclusive timing and independent holdout custody.
- The initial build stopped on an archive identity check before any codec or input ran. The audited path export held digest `f4657ac9…` and the older primitive study had used `c05d9ee0…`. The corrected build relinked stock M and S against the same verified `f4657ac9…` archive and relinked R against its matching, separately verified archive. Stock source blobs were checked against the pinned Git objects. Apple clang retained two diagnostics in the unchanged audio and graph source on each overlay build. The first offline audit matched the wrong negative error number for a below-floor limit. Both headers define `KOLMO_ERR_MEMORY` as −12. The corrected audit used the same receipts. No development or fresh cell was rerun. [Build identities](evidence/builds.json) · [Development attempts](evidence/dev-attempts.jsonl) · [Fresh attempts](evidence/fresh-attempts.jsonl)

Offline verification recomputes both decisions and checks locked hashes. It runs without invoking an encoder or generating fixtures. Use the project's quiet-window guard from the checkout root.

```sh
python3 -B research/native59/phase4cdef/guard.py python3 -B research/native59/phase4i8store/verify.py
```

The prior failed Ubuntu job was retried once after the exact feed returned HTTP 200. See the [retry status](https://github.com/adnaneben/kolmo/actions/runs/49563288947/attempts/2). The standard GitHub checks on the new research head are independent of the development receipt verdict. 4I.5 has zero authorized invocations or spend.

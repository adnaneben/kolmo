# C — Why a cheap repetition test can misroute small blocks

**Reject both routing changes (E).** In ten new exposed S1 diagnostics a single-pass -8 selector saved 6,671 B vs main. One stock decline accounted for 6,051 B. A strongly positive copy signal actually grew the typed table case. MIME improved by 21 B at -8 yet created a new -9 inversion. No selection based on this probe belongs in the locked product.

[Preregistered plan](PLAN.md) and [recipes](recipes.py) at 2a6c2b23 · [Raw observations](cases.jsonl) · [Complete comparisons](router.csv) · [Sensitivity](sensitivity.csv) · [Calls](work.csv) · [Failures and margins](forced.csv) · [Stacking](stack.csv)

## What changed

In [blocks.c](../../../../src/core/blocks.c) the level-8 path normally goes to block sorting below 64 KiB without the binary slice decision. At -9 the treatment depends on the actual plan, transform and text test. Running two whole encoders on small blocks had material prior costs in [the small-input study](../../../../benchmark/small/RESULTS.md). The [scratch overlay](overlay.py) changes only the branch choosing a body at sublevel 1. Ordinary planning precedes it. Graph selection, later specialist decisions and the stored escape remain in place. The rule sees the bytes the selected body would encode. It never looks at an alternative output size, filename or thread count.

The intuition comes from [Ziv and Lempel, 1977](https://cs.nyu.edu/~roweis/csc310-2006/extras/ziv_lempel_1977_universal_algorithm.pdf), where a repeat can be expressed by a pointer and length. [Burrows and Wheeler, 1994](https://www.cl.cam.ac.uk/teaching/2223/Bioinfo/papers/burrows_wheeler.pdf) suggest the competing explanation. Repeated contexts can also help a sorter. The probe and decision below are original project research. This internal team saw the incumbent planner, used project interfaces and linked the documented historical controls. No external implementation or table was imported. This does not demonstrate product independence.

For a candidate copy covering k bytes with literal prices pᵢ bits, the simplest local saving requires Σpᵢ > distance price + length price + parse overhead. That condition alone cannot decide whether it beats sorting, or even what prices the entropy model refits to. For either coder, with paid metadata m and payload z, the single-block cost in this experiment is 52 + min(n, m + z), with fallback to 52 + n on a decline. A private HB1 tag adds one byte to z. Thus KLZMA must actually shorten the incumbent's paid cost. A high overlap count supplies no lower bound on the difference. One run may account for almost every hit in a window.

[The probe](copy_probe.h) looks at both ends independently. It indexes a sliding eight-byte word by nine bits, confirms exact equality and overwrites the last position. Hash collisions can evict evidence and cannot create false matches. For an independent uniform 1024-byte window the probability of any equality among the 1017 positions is at most 1017×1016/(2×256⁸) by a union bound. Even for overlap distance d below eight, equality reduces 8+d free bytes to d, justifying 256⁻⁸. This is a bound under a toy null, not a likelihood of coding success. The fixed 255-hit threshold in **each** window is a falsifiable heuristic.

## What happened

Each total counts each generated family once at T1. Positive deltas are growth. Same 216,944 input bytes, one block per case, 1 GiB limit, 2n+4096 output allowance, CPU path. Every writer restored exact source bytes. R and R0 had the same -8 and -9 lengths as M on this panel. R0 differed on the postfix -7 input (3,314 B vs 3,551 B). No pin equivalence inferred.

| System at -8 | Total B | Comparator | Change B | Wins / ties / losses | Worst growth |
|---|---:|---|---:|---|---|
| M stock | 49,845 | — | — | — | — |
| P private HB1 fixed planner | 43,615 | M | −6,230 | 6 / 1 / 3 | ANSI +38 B |
| G new rule on M | 43,174 | M | −6,671 | 4 / 5 / 1 | Rook +106 B |
| Q new rule on P | 43,135 | P | −480 | 3 / 5 / 2 | Rook +152 B |
| Q versus gated stock | 43,135 | G | −39 | 1 / 6 / 3 | ANSI +38 B |

The difference in differences (Q−P)−(G−M) is **+6,191 B**. The policy and the private slot repair much the same loss. In drift, repeated text surrounds a high-entropy middle. The automatic 18 attempt declined, leaving 14,688 B stored. P paid 8,910 B and the two gated systems 8,637 B. With drift omitted, P gains only 452 B (1.29%) and G 620 B (1.76%) over M. With all ten, -9 M already pays just 40,906 B and P 40,814 B. Improvements at -8 say little about superiority at -9.

G/M is 0.866165 by ratio of sums, 0.923256 by mean of ratios. Its exploratory paired family 95% interval is 0.691519–1.000457. Q/P spans 0.954724–1.011593. These percentile intervals use order statistics 125 and 4875 of 5000 equally sampled panels of ten families with replacement and fixed Python seed 7736164000. All descendants stay with the family. This descriptive sensitivity analysis is post hoc. The engineered cases cannot support population claims.

- Rook had 977 and 738 hits. After table coding it grew from M 4,638 and P 4,592 to 4,744 B. Against -7 at 4,605 B that worsens M's 33 B inversion to 139 B and introduces one against P.
- MIME had 577 and 555 hits. G shortened the file from 826 to 805 B at -8, so unchanged M -9 is now 21 B larger. P already cost 685 B. Q grew that by 120 B. The sign of the decision changes with the body.
- Ungated P itself lost on hocket (+11), ANSI (+38) and postfix (+22). The new selector bypassed these cases. The existing postfix -8 inversion is 693 B on M, 715 B on P. Timer and drift retain 30 and 54 B reversals on both gated systems. DOT's reversal disappeared. The [per-case table](router.csv) includes all old and new sizes. G inherits M's -7 and -9, Q inherits P's, using the unchanged paths by construction.

## Transform interaction

For eight actual single-block M -8 selections of 18, all three decoders independently recovered the same intermediate. Five had a real transform (flags 1, 2 or 4). The other three contribute plain controls only. Drift and noise have no selected 18 body and no forced comparison. On the five paired cases HB1 versus 18 went from **+1,209 B raw to −371 B transformed**, with three amplified gains, one stack and one conflict. KLZMA-1 moved from −1,783 B raw to −409 B transformed. Hocket reversed from −25 B to +216 B. [All 30 paired effects](stack.csv) include losses. GR6+ cannot use an external transform here.

Across 104 forced cells, 94 were coded, one was stored (KLZ on plain timer) and nine were unavailable (five transformed GR6+ and four plain applicability failures). Each charged frame uses the original checksum, recomputed header CRC, 1 GiB memory field and complete plan, metadata and payload or escape. Private bodies use KI41 and an explicit tag, with private inverse checks and rejection by each stock reader. Forced combinations are diagnostics. The best tested size in [router.csv](router.csv) is the minimum among actual forced costs only. Its gap to automatic selection is a menu estimate, not permission to race those encoders in a bounded preset.

## Audit and limits

Each G/Q probe uses 2,034 hash lookups, at most as many eight-byte comparisons and a reusable 1,024-byte table. There are two table initializations. No gate metadata is needed since the selected coder is already in the index. [Trace counts](work.csv) include pre-existing nested attempts at instrumented sites, not every operation. Maximal declared read budgets are 5,931,644 B (M/G) and 9,975,800 B (P/Q), not resident peaks. No speed, CPU scalability, physical memory, route generality, rebuild or compatibility qualification. All measured -8 T1/4/10 frames agree within their implementation. Every traced call saw one block owner. The checks include 220 automatic cells, 100 clean/trace comparisons and 20 extra scalar translation-unit comparisons. The scalar translation unit still links stock native objects. Together with 95 actual forced encodes these are 435 encoder invocations within the 500 cap. Nine exclusions did no body encode.

The [build record](builds.json) identifies the fixed adapter binaries from [4I](../../phase4i/evidence/builds.json) and [CM bridge](../../phase4i/evidence/stack-bridge.json), linked M object hashes, source checks and two new overlays. Two 4H scratch exports had different static archive hashes. Only the exact prior M archive c05d9ee0… and object set were used, after verifying the Git source tree. Apple clang repeated existing warnings on the audio optimize attribute and logical constant in graph.c. No new warning was suppressed. Scratch occupied about 17 MiB after collection.

From the checkout root, the offline audit uses the guarded command below. No encoder runs. It recomputes inputs and tables, checks digests, readers, cap accounting, rule decisions and negative mutations. It cannot recover the transformed byte strings from their digests. The on-host cross-check used a separate Python implementation of the witness at collection.

```sh
python3 -B research/native59/phase4cdef/guard.py /opt/homebrew/bin/python3 -B research/native59/phase4i4bc/c/verify.py
```

[Collection source](run.py) records the original calculation. For traceability, the two original guarded overlay.py invocations used arguments STOCK OUT OM then STOCK OUT IM. STOCK was the matching source and object export above, OUT an empty scratch destination. The guarded run.py arguments were the existing 4I lab library directory, OUT, a separate data directory and one or two keys from recipes.py per batch. The results file concatenates those records in KEYS order. Exact library hashes are required. No synthesis of missing native outputs and no rerun of the historical experiments.

A more informative next test would predict the incumbent’s actual fallback risk from distributed samples over the body, explicitly including the middle and disallowing a new -9 inversion. Use a new preregistered panel. Do not tune the threshold to these ten observations.

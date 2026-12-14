# M4C1 · causal entropy experiment

**Retain the mixer for comparison in research.** It beat the default codec 18
price on 8 of 9 full repository files, the source archive, and all 15 short
prefixes. It lost on full code.x86 and five synthetic inputs. The simpler
backoff control lost on all nine full repository files. This is an exposed
development replay, with no sealed evaluation or production routing.

[Plan](PROTOCOL.md) · [wire and bounds](DESIGN.md) · [all cases](evidence/panel.csv)
· [per-panel results](evidence/summary.csv) · [test log](evidence/selftest.log)
· [compiler and hashes](evidence/provenance.log)

## Sizes

Each row compares a single fixed encoder to the default codec 18 or raw,
independently. Charges include the full M4C1 header and the codec 18 payload,
excluding Kolmo's outer wrapper in both cases. A separate external store
option caps each price at the raw input size. A codec 18 return of −3
declines compression. Prefixes overlap the full files. The panels are
reported separately.

| Panel | Codec 18 | Backoff | Mixer emitted | Mixer price | Mixer W/L/T | Worst mixer change |
|---|---:|---:|---:|---:|---:|---|
| Synthetic | 2,109,646 | 2,318,501 | 2,043,912 | 2,043,896 | 2/5/1 | skew +7,888 |
| Repository | 1,315,596 | 2,034,018 | 1,246,844 | 1,246,844 | 8/1/0 | code.x86 +5,816 |
| Source archive | 722,830 | 803,943 | 701,808 | 701,808 | 1/0/0 | src.tar −21,022 |
| Extra files | 73,734 | 79,860 | 67,148 | 67,132 | 4/0/1 | random.bin 0 |
| Prefixes | 37,326 | 37,272 | 34,204 | 34,204 | 15/0/0 | code.x86 16 KiB −62 |

The nine full repository cases save 68,752 B in aggregate, including
28,620 B from mixed.bin. That gain comes with a significant serial compute
risk. The model evaluates multiple contexts and updates two sets of weights
at every bit, even on random data that ultimately falls back to raw. It can
request over 42 MiB of explicit scratch for one block. No default change
follows. No paired timing, instructions, peak physical memory, thread
scaling, historical format admission, level ordering, partner stacks,
holdout, independent physical x86 or final qualification were assessed.

## Losses, alternative and follow-up

- The mixer loses to default codec 18 on synthetic text (+58 B), runs
  (+1,525 B), skew (+7,888 B), period (+450 B) and zero (+562 B).
  Generated binary (−57,668 B) and lzp (−18,565 B) account for the
  synthetic total. Phase 4B prediction still has a smaller synthetic
  total of 1,932,289 B. See the external comparator column in the
  [individual rows](evidence/panel.csv). Codec 18's historical best of
  five for runs was 1,762 B. This trial uses its default 2,436 B.
- The two random cases cost 16 B each if the frame must be emitted.
  Both arms then tie the external raw price. Backoff is smaller than the
  mixer on skew, period, zero and four of the five 1 KiB cuts. Its
  largest loss against the reference is mixed.bin (+506,822 B).
  The count chain has no predictor for long copies. The mixer can continue
  an earlier match without sending distances, but still codes every bit.
  Integer updates can vanish at high confidence. Direct runs, explicit
  copies or static frequencies remain useful separate alternatives.
- Full code.x86 costs 375,812 B versus 369,996 B despite a gain on all
  three of its prefixes. A short prefix test alone cannot validate
  whole-block selection. Test a size-limited hypothesis for text, source
  and small structured data on additional development cases before a
  separate holdout. Avoid selecting an arm from filename or comparator
  output. No policy has been qualified here.

## Checks and replay

Run in this directory outside the shared quiet window. The Mac guard
requires the local review log and requests nice level 19 for each build
and run. The sandbox denied setpriority and the taskpolicy fallback.
The test workers also set and confirm Darwin background QoS on their
single codec thread. The compiler's priority remained unconfirmed.
[Panel stderr](evidence/panel.log) and [test stderr](evidence/selftest.log)
retain the priority warnings. No timing command was run.

```sh
sh selftest.sh
sh panel.sh > tmp/replay.csv
cmp tmp/replay.csv evidence/panel.csv
sh idle.sh python3 report.py | cmp - evidence/summary.csv
```

The [initial checks](evidence/smoke.log) list input, bytes, backoff and mix.
The [additional checks](evidence/more.log) give input, bytes and mix.
Their sizes are reproduced by the full replay. The comparator and generated
inputs live in a separate test library. Every positive return in the panel
is restored by the corresponding reader and checked by byte equality and
SHA-256. All 18 prior inputs match the Phase 4B lengths and FNV identifiers.
Fresh codec 18 returns and prices also match those rows. The archive
is git archive of src at 8e2d15029a09eebb9060f473a774c944774304c8.
The other five files and 15 prefix cuts are also public development data.

The optimized and ASan/UBSan tests each ran 368 pairs, 172 raw, 98
backoff and 98 mixer. They check exact capacity, one byte short, canaries,
explicit scratch bounds, 544 allocation failure paths and 2,328 invalid
frames including 1,088 with recomputed frame checksums. Both complete
streams matched, with SHA-256 checks of restored bytes. Lengths through
65,537 are exercised in this test, with the panel adding larger cases.
The 128 MiB limit was tested arithmetically only. These are deterministic
mutation tests. Long fuzz campaigns and independent review remain open.

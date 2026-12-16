# B supplementary checks · reject unconditional pair search

On 12 generated diagnostics both pair variants **lost complete primitive
bytes** after paying raw size for refusal. Both improved two inputs, tied
two and lost eight. Concentrating the test on the pair-rich positive
control would have reversed the verdict. No claim about an automatic
route, M, R, latency, scaling, or an independent evaluation follows.

[Preregistered plan](PLAN.md) · [Oracle and literature](METHOD.md) ·
[All outcomes and single-event costs](rows.jsonl) · [Exact minima and all
copy subsets](ladder.jsonl) · [Build manifest](build.json)

| Synthetic diagnostic | E0 bytes | E1 − E0 | E2 − E0 | E2 pair saving after full refit¹ | Scalar depth E0 → E2 |
|---|---:|---:|---:|---:|---:|
| cut-65535 | 19,780 | +2 | +2 | +1 | 78 → 81 |
| cut-65536 | 19,780 | +1 | +1 | +2 | 78 → 81 |
| cut-65537 | 19,782 | +1 | +1 | +2 | 78 → 81 |
| edge | 19,805 | +2 | +2 | +3 | 78 → 81 |
| overlap | 3,803 | −5 | −6 | +26 | 4,805 → 4,809 |
| echo | 165,197 | +2,492 | +2,492 | −2,364 | 2 → 5 |
| translated | 55,396 | 0 | 0 | 0 | 59,040 → 59,040 |
| utf8 | 4,242 | +82 | +82 | −12 | 49 → 44 |
| sql | 9,498 | +43 | +43 | −10 | 55 → 61 |
| xml | 11,628 | +531 | +527 | −173 | 100 → 116 |
| noise (all declined) | 21,467 | 0 | 0 | — | — |
| fragile | 32,077 | −3,041 | −3,041 | +710 | 62 → 59 |
| **Total, 944,402 raw bytes** | **382,455** | **+108** | **+103** | **−1,815** | |

¹ Sum of repriced bytes after deleting the new class of pair events minus
the actual output. Positive means the new events saved bytes given that
path. The other two delta columns have the opposite interpretation. The
three cuts and edge share a generator. These are mechanical sums, without
population weights. No closer spacing of cuts counts as replication.

E1 cost 1,824 B extra on this same deletion test. E1/E2 selected
11,822/11,835 nonrecent two-byte copies lacking a matching third byte.
On echo, removing 9,564 of these changes 167,689 to 165,325 B, still
128 B above E0. On fragile, the 1,728 new events explain only 710 B of
the 3,041 B difference under this deletion. Refitting and search are
coupled. Do not sum individual event effects. Among the 42 sampled
deletions per arm, E1 had 18 paid, 18 neutral and 6 costly events.
E2 had 20, 16 and 6 respectively. The two arms need 393,216 and
524,288 extra bytes of scratch per simultaneous encoder call. The five
bytes gained by E2 over E1 on this panel do not justify paying for the
larger shortlist on all inputs.

E0/E1/E2 produced 68,582/82,364/82,377 copy events on the larger
diagnostics. Coverage by copies of at least eight bytes was
371,465/372,405/372,415 B. At least 128 bytes gave the same
48 events and 93,188 B per arm. SQL alone lost seven bytes of
coverage by copies ≥8 B, even as its count grew by two. The echo case
kept both long copies (61,206 B) but lost 2,492 B overall. All six
sampled echo deletions were neutral individually. By contrast, the XML
two-byte copy at position 76,383 saved 11 B and the one at 32,169
cost one byte in E2. This heterogeneity spans epochs of the same input. An overlap period fill reduces the
modeled 4,809-step depth on the E2 overlap witness to 496. It leaves the
59,040-step translated witness unchanged. These counts do not measure
the cost of codeword parsing or processor latency.

## Exact paid objective

On the twelve additional tiny ramps (411 B), each arm was charged
304 B versus an exact 298 B. At 32 B with one pair the new writers
go from refusal to 31 B. At 64 B with one pair they go from 36 to 37 B
against an exact 35 B. All emitted 21 B on each pair-free ramp of
length 22, 32 and 64. A valid 20 B alternative uses one-byte literal
runs as a singleton run alphabet and one repeated lag-one residual.
That saves one byte while multiplying run events. This is a theoretical
wire optimum under the stated grammar, without a new writer or a claim
of cheaper decoding. Equal regret at three search depths demonstrates
why the frozen-price result alone cannot establish paid improvement.

## Verification

Locked at 8e9a07a0 before generating inputs. The primary pair source came
from 91709cc6. No feature tuning, retries, timing or transfer. Of 72 cells,
50 emitted bodies and 22 declined. Every output matched between the
optimized writer and portable test build and decoded to the original
bytes with both C readers, the 4H Python reader and the separate 4I reader.
All refitted ledgers and exact bounds passed. E0, E1, E2 work allocations
excluding n-byte staging were 4,194,332 / 4,587,548 / 4,718,620 B.
The decoder still stages n. Caller, stack, allocator overhead, retained
or resident memory, process limits and parallel behavior need their own
evidence. This supplementary check does not repeat primary sanitizer runs.

From repository root for an offline audit, serialize via the project guard.

```sh
python3 -B research/native59/phase4cdef/guard.py python3 -B research/native59/phase4i/checks/b/verify.py
```

For an authorized fresh reproduction use an empty absolute scratch
directory as D. Run one command at a time via the same guard. The
reproduction checks C equivalence internally. Build paths and tools can
change binary digests. Compare both JSONL ledgers to the originals.

```sh
p=research/native59/phase4i/checks/b
g=research/native59/phase4cdef/guard.py
python3 -B "$g" python3 -B "$p/run.py" "$D"
python3 -B "$g" python3 -B "$p/verify.py" "$D"
python3 -B "$g" cmp "$D/rows.jsonl" "$p/rows.jsonl"
python3 -B "$g" cmp "$D/ladder.jsonl" "$p/ladder.jsonl"
```

A next bounded experiment could compare each proposed short copy with
the incremental price of continuing the open literal run **and** opening
a following literal run, retaining the exact two-register update. Use an
unseen split, compare after refit and measure actual extra probe work
before considering a product route. No such variant was tried here.

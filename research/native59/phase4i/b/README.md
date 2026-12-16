# B · Finding missing two-byte copies

**Development only.** On 2,722 fresh short words, the nearest-pair
index removes 2,156 of 2,158 bits of forced fixed-price regret. The
actual parser recovers 1,227 bits. It improves 500 words and worsens
394. Searching seven more positions changes no fixed-price paths and
costs three more bytes on the six larger examples combined. These
results support investigating the one-state parser before spending
more on pair discovery.

## Scope and origin

[PLAN.md](PLAN.md) and [cases.py](cases.py) were pinned before
evaluation (254fd006). [b.c](b.c) directly adapts the independent
[Phase 4H E prototype](../../phase4h/e/e.c) at
65e0ca3e4dc2e60940df617b201f1fa4629c13d2. The changes add an index,
a bounded offer and the corresponding workspace. E0 refers to that
unchanged prototype. E1 and E2 compile b.c with
`-DI4B_DEPTH=1` and `-DI4B_DEPTH=8` respectively. Both keep
`h4e_enc`, `h4e_dec`, the [E4h1 contract](../../phase4h/e/README.md)
and the complete original decoder. No product codec, router, external
implementation, training asset or legacy source participated. The
Phase 4H result and witness were known in advance. The test bridge uses
the same internal prices and model layout as E. The Python DAG solver,
pair index, tests and generators are original for this experiment.
The scalar wire reader and fault harness are the original E tests.

## Index and local dominance

Each exact two-byte key maps to its latest absolute start plus one.
At every start with a known successor, record the gap to the previous
occurrence if it is at most 65,535. Zero means no eligible predecessor.
At an epoch boundary, insert its preceding start before indexing the
new epoch. Both parses use the same links. A link always points strictly
back. Equal pairs establish a legal length-two copy, including distance
one under the decoder's forward overlap rule.

E1 stores just the links written in this epoch. At most 65,536 starts
are inserted, including the seam, so no required link is overwritten.
E2 also follows links in the prior epoch. For a current start i, the
oldest position read is at least i−65,535, while the latest inserted
start is at most i+65,534. This fits a ring of 131,072 entries. Both
arms limit cumulative distance as well as individual gaps. The work
per input byte added to the original bounded search is at most one
index insertion and, over two passes, two or sixteen link probes.
Original long jumps still skip interior queries.

E's repeats and retained triples already include their length-two
endpoints. They consume shortlist slots but are never relaxed again
by the new offer. All additional candidates end at the same position.
Their prefix price and length-two opcode are identical. Choose the
smallest distance symbol price plus its extra width, nearest first on
ties. This gives the identical survivor to relaxing every shortlisted
distance in order under E's strict improvement rule. It can discard a
better *future* register pair. At fixed prices the closest equal pair
already minimizes explicit distance cost. If supplied by a repeat or
triple, that prior offer costs no more. Therefore E1 and E2 have
identical first passes by induction, including ties. Differences in
real output can enter through the repriced second pass.

| Arm | Extra head bytes | Link bytes | sizeof(Work) |
|---|---:|---:|---:|
| E0 | 0 | 0 | 4,194,332 |
| E1 | 262,144 | 131,072 | 4,587,548 |
| E2 | 262,144 | 262,144 | 4,718,620 |

The encoder requests Work plus n staging bytes per simultaneous call.
Decode requests n staging bytes. Add caller input and output buffers,
stack, allocator overhead and any containing integrity layer. The
index persists across epochs only within a single call. These are
allocation requests. No resident-memory or throughput result follows.

## Exact forward graph

For a frozen objective, a vertex (i,a,b) records output position and
both recent distances. A literal arc chooses its entire positive run,
leaves the registers unchanged and pays its prefix and residuals.
A copy arc chooses every legal distance and length ≥2, pays the two
symbols with their extras and updates the registers. The original
prefix determines all predictions. Each legal stream splits into
these arcs, and every path decodes to the input. Increasing position
is a topological order, so keeping the minimum at each full vertex
gives the exact additive price. This includes all literal run partitions,
even adjacent runs. It excludes refit, framing and stream rounding.

Let Rk remove only length-two edges with **all** of these properties.

- The distance is outside both recent registers.
- No matching third byte exists within the current word.
- The source ranks after k in nearest-first order among equal pairs.

The words fit in the index radius. Every E0 copy outside the recent
registers comes from an offer matching at least a triple, even when
truncated to two. E1 and E2 add only ranks through 1 and 8. Therefore
exact ≤ R8 ≤ R1 ≤ R0, and the respective C costs bound R0, R1, R8
from above. Each difference Rk−exact is a lower bound forced by that
restriction. C−Rk includes all remaining pruning and interactions.
It can increase even as Rk falls.

[oracle.c](oracle.c) exports each actual path, model and predicted
cost. [check.py](check.py) enumerates legal substrings, verifies
membership and independently recomputes every path price. It relaxes
the four graphs together. See [all rows](oracle.csv). All arms share
fixed prices, then E0's fitted pilot for each word, then a separate
stress objective replacing only the fixed distance book with a complete
sparse code of lengths 3,4,5,5,1,2 for classes 0–5. E's provisional
price for missing sparse symbols is 15 bits. These are three independent
objectives, never a joint selection.

| Fresh objective | Arm | Exact bits | Rk−exact | C−Rk | C bits | Better / equal / worse vs E0 | Max regret |
|---|---|---:|---:|---:|---:|---:|---:|
| Fixed | E0 | 167,063 | 2,158 | 600 | 169,821 | 0 / 2,722 / 0 | 22 |
| Fixed | E1 | 167,063 | 2 | 1,529 | 168,594 | 500 / 1,828 / 394 | 10 |
| Fixed | E2 | 167,063 | 0 | 1,531 | 168,594 | 500 / 1,828 / 394 | 10 |
| Pilot | E0 | 159,804 | 1,877 | 560 | 162,241 | 0 / 2,722 / 0 | 19 |
| Pilot | E1 | 159,804 | 2 | 1,331 | 161,137 | 464 / 1,887 / 371 | 9 |
| Pilot | E2 | 159,804 | 0 | 1,333 | 161,137 | 464 / 1,887 / 371 | 9 |
| Sparse | E0 | 163,989 | 3,303 | 52 | 167,344 | 0 / 2,722 / 0 | 29 |
| Sparse | E1 | 163,989 | 89 | 890 | 164,968 | 530 / 1,818 / 374 | 6 |
| Sparse | E2 | 163,989 | 0 | 884 | 164,873 | 543 / 1,806 / 373 | 6 |

The sparse stress test gives E2 44 wins and no losses against E1,
saving 95 bits. All pilot rows agree between E1 and E2. The separately
labeled prior witness `000111111001101` costs 91, 76 and 76 fixed bits
against 75 exact. Its sparse costs are 80, 69 and 68 against 68 exact.

**Why a new edge hurts.** On `01012` (one byte per digit) E0's single
literal run costs 46 fixed bits. Copying two bytes at distance two
after two literals reaches position four for 34 bits against 38 for
four literals. That discards the open literal run. Opening a new
one for the final byte costs 14 bits and E1 and E2 finish at 48.
All four exact graphs still cost 46. No wider shortlist fixes this
particular state loss.

## Actual E4h1 bytes

Each arm uses its own normal first fit and reparse on these examples.
[Every row](payload.jsonl) includes hashes, exact bit components and
accepted copy counts. Charge n on a decline. No outer container or
checksum is priced.

| Input | Original | E0 | E1 | E2 |
|---|---:|---:|---:|---:|
| breaks | 18,432 | 13,201 | 12,891 | 12,891 |
| small | 32,768 | 12,595 | 12,647 | 12,647 |
| records | 35,200 | 11,657 | 11,538 | 11,541 |
| uniform, all declined | 65,538 | 65,538 | 65,538 | 65,538 |
| seam | 163,844 | 65,582 | 65,582 | 65,582 |
| tail | 65,538 | 36 | 35 | 35 |
| Charged total | 381,320 | 168,609 | 168,231 | 168,234 |

E1 gains 378 bytes net, including 310 on deliberately broken pairs.
Across all rows, E1 saves 17,201 literal bits, 1,040 table bits and
10 padding bits while spending 10,392 extra distance bits and 4,835
extra run bits. On the small-alphabet loss, explicit two-byte copies
rise from 2 to 69 (E2 uses 70). All accepted payloads round-trip
through the original C and scalar readers and their own C build.
These exposed generators were chosen to stress a mechanism. They do
not establish a general gain or a routing rule.

## Checks and replay

[Build hashes](build.json) identify sources and the optimized test
libraries. [E1](san1.json) and [E2](san8.json) ran ASan and UBSan.
Each depth exercised 35 original fault/boundary cases, 562 truncations
and 4,376 flips. Legal mutations still require outer integrity.
[index.c](index.c) compared 196,622 eligible starts per depth with
absolute predecessors, including distances 65,535 and 65,536, a
deferred seam and overlapping runs. No new decoder or product claim.

Use an existing empty absolute scratch directory D and the repository
root. Each command below is a separate serialized invocation through
the project guard, with shared-host admission respected. Stop at any
refusal or failure. First verify the recorded evidence. The remaining
commands reproduce the builds and compare the evidence. Compiler or
path differences may change binary hashes.

```sh
B=research/native59/phase4i/b
G=research/native59/phase4cdef/guard.py
python3 -B "$G" nice -n 10 python3 -B "$B/verify.py"
python3 -B "$G" nice -n 10 python3 -B "$B/check.py" "$D" build
python3 -B "$G" nice -n 10 python3 -B "$B/check.py" "$D" oracle
python3 -B "$G" nice -n 10 python3 -B "$B/check.py" "$D" payload
python3 -B "$G" nice -n 10 python3 -B "$B/check.py" "$D" san 1
python3 -B "$G" nice -n 10 python3 -B "$B/check.py" "$D" san 8
python3 -B "$G" nice -n 10 python3 -B "$B/verify.py" "$D"
```

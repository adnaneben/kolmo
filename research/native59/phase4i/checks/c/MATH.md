# Can an overlooked symbol improve IC?

[Preregistration](PLAN.md) · [fresh checks](cases.py) · [exact enumeration](oracle.py)
· [raw observations](rows.jsonl) · [build identity](build.json)
· [primary experiment](../../c/PLAN.md).

## A bound and a counterexample

Take a lane of length \(m\). Test two alphabets separately. Value coding
uses all \(t=m\) bytes. Step coding sends the first byte and uses
\(t=m-1\) consecutive differences modulo 256. Choosing symbol \(a\)
leaves \(k=t-f_a\) exceptions. Only observed symbols are legal because
the reader requires \(k<t\). The tag and seed cost two bytes, plus
one more for the step mode. The following **additional** costs are exact
bytes, where \(V(x)\) is the length of the canonical base-128 integer
for \(x\), including \(V(0)=1\).

\[
M(a)= k + \lceil t/8 \rceil,\quad
G(a)=2k+V(k)+\sum_{r\in R_a} [V(r)-1].
\]

Each exception costs one nonzero residual byte. A bitmap uses one bit
per symbol rounded up at the lane boundary. Each gap costs at least one
byte. The nonzero gaps are exactly the lengths of maximal runs of \(a\)
followed by another symbol. The trailing run is never transmitted.
These are \(R_a\), a multiset. This lets a run scan and histogram price
**all** legal symbols together. There is no range-coder approximation.

The most frequent symbol can lose **if gaps are mandatory**.
In `(A^128 B^126)^4 (ABB)^7`, frequencies are 519 for A and 518 for B.
Each of four 128-byte runs requires a two-byte gap, whereas every B
run fits in one. Gaps alone cost 1,042 bytes for A, 1,040 for B. But
bitmap costs are 648 and 649 respectively. This is a counterexample to
a shortcut about gap coding, with **no** missed saving in IC.

In fact, no alternative symbol can beat the IC minimum for either
alphabet. A modal symbol has minimum \(k\). For an alternative with
\(k'\ge k\), the bitmap cannot improve. For its gaps to beat even the
modal bitmap we would need
\(2k'+V(k') < k+\lceil t/8\rceil\), hence
\(k'<\lceil t/8\rceil\). That alternative would be the unique majority,
a contradiction. This also justifies skipping a gap scan whenever
\(k+V(k)\ge\lceil t/8\rceil\), including ties because the map comes
first. This is an opportunity to bound the search. No change was made
to the pinned encoder.

Each raw lane costs \(m+1\), and a verified constant costs two bytes.
The exact objective adds the minimum column costs and the ten-byte IC
header, then minimizes over strides 1 through min(32,n). Width, tag, seed
and step ties are resolved in ascending order. This separability uses the
lack of cross-column state and byte alignment. A wider stride, mixed
segments, variable alphabet code, changed predictor or new entropy stage
would require a new proof. At worst this oracle scans 32 full input
layouts and up to 528 columns, with 256 possible symbols per alphabet.
It never chooses a product route.

## Literature and independence

- [Kuschewski et al., BtrBlocks, SIGMOD 2023, pp. 3–4](https://www.cs.cit.tum.de/fileadmin/w00cfj/dis/papers/btrblocks.pdf)
  present dominant-value, exception and bitmap representation for skewed
  columns and sampling to select encodings. Their inputs are typed columns.
  IC must infer a byte stride and pay for position information.
- [Chambi et al., Roaring, §2](https://arxiv.org/pdf/1402.6407)
  compare array and bitmap containers within fixed-size chunks. A fixed
  density threshold does not price variable-length skips here.
- [Afroozeh and Boncz, FastLanes, VLDB 2025, Table 7 and discussion](https://ir.cwi.nl/pub/35881/35881.pdf)
  isolate contributions from exception handling, including a decompression
  cost. Their columnar ablation motivates comparing sizes and later decode
  work separately. No gain, speed or sample accuracy is imported here.

Internal review under Apache-2.0. Exposure includes 4H's J source, IC
source, IC scalar reader and modal oracle, and the cited design literature.
The all-base argument, run-price oracle and generated witnesses were
written for this check. No external code, corpus, model or table was
incorporated. F supplied a separate IC inverse from the wire description.
This is an internal review, with no clean-room claim.

# Can a legal pair actually pay?

This independent check by Codex uses the primary [E1/E2](../../b/b.c)
and the unchanged [E0](../../../phase4h/e/e.c), with the original E4h1
grammar. Only [development recipes](PLAN.md) are in scope. The three
depths are separate writers. Nothing here selects the smallest result.

## What is exact

The main [B oracle](../../b/PLAN.md) tests fixed prices. Freezing prices
removes the feedback of the parse into the codebooks. The supplemental
[oracle](exact.py) instead prices complete serialized bodies for a narrow
domain. Before optimizing, it enumerates all earlier two-byte occurrences,
verifies an absence of length-three matches and confirms at most two
disjoint possible copy destinations. For each subset it evolves both
recent distances from (1,4), including swaps, and calculates all four
legal literal residual streams using earlier input. Every remaining
position must be a literal.

For a fixed subset, splitting adjacent literals preserves residuals,
distance classes, and the order of all distance updates. Only the run
stream can change. Minimum run stream bytes follow by cases.

* With no copies, one-byte literal runs all use symbol zero. The singleton
  book requires one byte and no data bits. Every run representation needs
  at least one byte. A length-n run can be more expensive.
* With any copy, the stream includes at least two distinct run symbols
  because position zero cannot copy. There are ≤2 copies and ≤3 nonempty
  literal intervals before splitting. The fixed stream costs ≤5×6+3×5
  bits because n≤64 and each length-two copy needs zero extra bits.
  Hence at most six bytes. Each split adds six symbol bits while removing
  at most five extras. Any mixed Huffman book consumes at least five
  bytes of metadata plus at least one data byte. Singleton is impossible.
  Keeping the intervals whole therefore attains a minimum.

For the other streams, total weighted code length equals the sum of
merged weights when repeatedly merging the two smallest. At most 64
unit occurrences give maximum Huffman depth below 16. To see this, track
the subtree of a deepest leaf through successive merges. At each merge
after the first, the new sibling has weight at least the tracked
subtree's weight **before the preceding merge** by minimum selection.
The weights thus grow at least as fast as 1,2,3,5,... . Evaluate fixed,
singleton, sparse and dense representations with separate rounding.
Include 8 prefix bytes, one mode and nine descriptor bytes exactly once.
Minimum charged size is the smaller of n raw bytes and the best complete
payload. The stored epoch with a mode and E frame prefix always costs
more than n for a one-epoch input. This universe includes legal paths the
current encoder does not search. The bound says nothing about outer
framing or the bytes of an unrelated input.

## Repricing and dependence

[run.py](run.py) compiles clean optimized C and an unoptimized test build
in scratch. [cost.c](cost.c) includes the arm unchanged and exposes its
original fit routine to the test. [The analyzer](inspect_path.py) first
checks actual serialized lengths by refitting the path recovered from
the [4H scalar inverse](../../../phase4h/e/ref.py). It also checks the
separately authored [4I inverse](../f/independent.py) and both C readers.
The observable new-edge class is length two, explicit nonrecent distance,
and either no third byte in the epoch or a third-byte mismatch. A longer
offer truncated to two or a repeat register alone cannot explain those
events. This classification deliberately misses additional pair-index
choices from a matching triple overlooked by the original bounded finder.

Replace the indicated events with adjacent literals, retain all other
distances and lengths, then rebuild **all** subsequent distance classes,
literal predictions, tables, padding and epoch storage decisions. The
result is a valid competing path cost. It can include losses from changing
a later distance class. Other epochs need no adjustment as their registers
reset and the reconstructed prefix is unchanged. Charge n on whole-body
refusal. The counterfactual minus actual charge measures savings. Sampling
single events is a deterministic diagnostic, never additive. Removing all
such events can differ substantially from using E0 due to changed search.

Byte dependence depth starts at zero for raw and unpredicted literal
bytes. The scalar loop gives a copied or predicted byte at j depth one
plus the depth at j−d for its valid lag d. The second model replaces a
copy at i of lag d by reads at i−d+((j−i) mod d), obtained by repeatedly
substituting earlier copies of the same period. It leaves literal
prediction unchanged. The two counts exclude entropy parsing, synchronization
and cache behavior. A large depth decline cannot establish faster decoding.

## Evidence and provenance

* Ferragina, Nitto and Venturini [bit-optimal LZ, Theorem 1](https://arxiv.org/pdf/0802.0835)
  prove a maximal-edge reduction in their cost model. Repeat state and
  joint codebook refits here preclude importing that reduction. Farruggia
  et al. [bicriteria LZ](https://arxiv.org/pdf/1307.3872) formulate
  constrained parsing. We have no authorized decode cost measurements
  for weighting its analogue. Retain bytes and dependency counts separately.
* [RFC 2395 §§1.2–1.3](https://www.rfc-editor.org/rfc/rfc2395.html)
  describes short matches and historical licensing terms in the LZS
  context. It is prior art evidence only. No LZS grammar or source
  was used, and no legal clearance is inferred.
* Dinklage [SEA 2026](https://doi.org/10.4230/LIPIcs.SEA.2026.16),
  CC BY 4.0, studies long-range precompression on large repetitive data.
  We explicitly track lost long copies on smaller mixed inputs. No
  performance prediction or corpus reuse.
* [The Price of Random Access §III](https://borowiecki.dev/pdf/2609.16731),
  author-hosted preprint, derives period expansion and repeat-state
  composition. Its device measurements have not been replicated here.
  Direct arXiv retrieval of 2608.10188 and 2609.16731 was unavailable.
  The period formula above is checked against the actual scalar events.

Read the independent E implementation, primary pair implementation, earlier
experiment results and references. No legacy codec implementation used
as design input. The reader and C refit bridges share project ancestry.
The oracle is a separate Python implementation, and no external code,
tables, data, model weights or dependencies were imported. Original new
files use the repository Apache-2.0 licence. Independent provenance review
and physical qualification remain open.

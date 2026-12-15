# B · Prior work and limits of the comparison

These primary documents were reviewed after the development screen.
No external implementation source was consulted for this review.

- **Match length and indexing.** Friend and Simpson,
  [RFC 1974, §2.5.5, p. 11](https://www.rfc-editor.org/rfc/rfc1974.html#page-11),
  give a length-two code for Stac LZS. Deutsch,
  [RFC 1951, §4, p. 15](https://www.rfc-editor.org/rfc/rfc1951.html#page-15),
  describes a bounded, newest-first chain keyed by three-byte hashes.
  Thus short matches and bounded predecessor searches have long-standing
  precedents. B targets the specific mismatch between E4h1's legal
  length-two copies and its original triple search. It adds an exact
  pair key, compact distance links and repricing under E's frozen books.
- **Safe pruning depends on the model.** Farruggia, Ferragina, Frangioni
  and Venturini, [*Bicriteria Data Compression*, SIAM J. Comput. 48
  (2019), §3.1, pp. 1610–1612](https://pages.di.unipi.it/frangio/papers/BiCriteriaCompression.pdf#page=8),
  prove preservation of a shortest path by keeping maximal edges
  (Theorems 3.6–3.7). Their [§5.1, pp. 1627–1628](https://pages.di.unipi.it/frangio/papers/BiCriteriaCompression.pdf#page=25)
  treats whole literal runs as edges and compares starting positions
  within each length cost class. For E, changing a distance also changes
  repeat registers and potentially the literal predictor. A position
  alone cannot stand in for these states. The local price comparison
  in B only preserves E's particular single-survivor update.
- **Counterexamples.** Kosolobov, [*Relations Between Greedy and
  Bit-Optimal LZ77 Encodings*, STACS 2018, §2, p. 46:4 and §4,
  pp. 46:7–46:8](https://drops.dagstuhl.de/storage/00lipics/lipics-vol096-stacs2018/LIPIcs.STACS.2018.46/LIPIcs.STACS.2018.46.pdf#page=4),
  separates minimizing phrase count from minimizing bits and constructs
  binary examples under variable-length phrase costs. Those bounds
  concern greedy longest phrases. The [local 01012 example](README.md#exact-forward-graph)
  isolates a different failure in E's dynamic program. Discarding the
  open literal run at position four saves four bits immediately but
  costs six bits to reopen it. The example and its two-bit regret
  follow from the pinned E prices and the measured paths here.

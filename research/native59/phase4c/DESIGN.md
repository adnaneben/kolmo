# Which bytes each candidate changes

The transform and model are alternatives at different points in the pipeline.
For a P4B1 column, the inverse must recover the same raw block from the same
primary row. The forward experiment must reproduce every suffix, column byte
and requested sample. The model works directly on raw bytes and requires
its own reader.

| Path | Contract | Critical invariant |
|---|---|---|
| Single and pair inverse | One primary row through 4 MiB. Other supported shapes use B4. | A premature visit to the primary enters a failure state. The final rank must be the primary. |
| Forward refinement | Retain P4B1 order and sample convention. B4 handles blocks above 4 MiB. | Expand sorted representatives only after proving an exact period with at least two repetitions. |
| Backoff and mixer | Disjoint caller buffers, externally bounded length through 128 MiB, private 16-byte header. | Counts, match guesses and integer learning depend only on the restored prefix. The terminal interval and both checksums must agree. |

The pair inverse forms the second LF transition by counting ordered symbol
pairs in expired output space. A compact label suffices through 512 live
pairs. Above that, a rank directory recovers one symbol. The mixer addresses
a different dependency by combining the evidence of ten contexts and a
continuing byte match at each bit. It has no BWT links to accelerate.

The [transform derivation](transform/README.md) gives the stable counting
argument, scratch layout and fallback rules. The [model contract](model/DESIGN.md)
specifies arithmetic intervals, integer prediction, CRC coverage and capacity
handling. In the [integration protocol](../phase4cdef/PROTOCOL.md), a new
inverse can only affect a selected column path. A model-selected block
cannot establish that the inverse ran.

# Phase 4E design

The [CPU interface](kernels.h) keeps the block method and bytes independent of
the selected instruction set. [Integration and bounds](README.md#integration-and-bounds)
specifies the buffer contract and vector widths.

For bytes x with a virtual zero predecessor, define d[i] = x[i] − x[i−1]
modulo 256. Summing d through i cancels every term except x[i]. This gives
three invariants for reviewing a change.

- The first output byte in a new block starts from zero. An interior vector or
  shard must retain the actual predecessor.
- After processing any complete prefix, the carry equals its last decoded
  byte. A local scan therefore needs just one incoming offset per shard.
- A match beginning at an earlier position b and current position i may read
  up to n−i bytes from both. Since b < i, b+(n−i) < n. Read-only ranges may
  overlap, including repeated patterns with a match longer than i−b.

The [overlay](overlay.py) changes the difference, inverse and match-length
operations only. Dictionary updates, method selection and frame checksums
stay under the original P4B1 code.

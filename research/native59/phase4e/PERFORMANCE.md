# Phase 4E performance boundary

The worst and best frame deltas both equal zero bytes on the single generated
input. The [frame table](evidence/frames.csv) has no latency, CPU, retired
instruction or peak memory measurements. Every performance verdict remains
open under [acceptance](../../../docs/ACCEPTANCE.md).

The [static code inspection](README.md#assembly-findings) suggests three
comparisons for a future controlled window.

| Operation | Cost to isolate | Comparison |
| --- | --- | --- |
| Difference | Optimised C already emits vector subtraction | Compare scalar, auto-vectorised C and explicit intrinsics at matched alignment |
| Restore | Carries cross vector boundaries, and splitting adds a correction pass | Separate single-stream scan from independently decoded blocks at 1, 4 and 10 workers |
| Match length | An early mismatch can terminate scalar search before a complete vector load would pay off | Stratify first mismatch by distance, including immediately unequal inputs and long overlaps |

Retain the original P4B1 frame path as A and A2. Record separate encode and
decode figures for each overlay and each input. Require byte equality first.
Include CPU/GPU synchronisation and staging if the [Metal probe](README.md#metal-feasibility)
can execute. No timed run is scheduled here.

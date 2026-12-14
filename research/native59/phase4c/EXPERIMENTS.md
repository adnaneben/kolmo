# Tests and controls

The [benchmark manifest](benchmarks.csv) indexes existing evidence. Rows
in the exhaustive tests aggregate many inputs. Counts below are per build,
without multiplying by buffer arrangements, methods or sanitizer repeats.

1. **Inverse validity.** The independent forward oracle enumerated every
   binary input through length 12. Both trial walks restored the 8,191
   canonical tuples and rejected the remaining 81,924 column and primary
   combinations, with separate and aliased output. Fifteen generated
   fixtures add valid and deliberately premature primary paths. These
   cover the pair-counter space boundary, 511–513 live pairs and the
   4 MiB endpoint. The recorded dispatch arm is inferred from the input.
2. **Forward identity.** The 33,422 comparisons include 32,767 binary
   strings, 640 periodic and near-periodic cases and 15 generated inputs.
   Suffix order is checked against the independent oracle through 8,192
   bytes and against the B4 sorter above that. B4 reads all columns.
   The trial inverse also reads the single-sample cases.
3. **Model ablation.** Compare fixed backoff and mixer encoders with default
   codec 18 on 38 exposed inputs. Verify every emitted frame against its
   source by byte equality and SHA-256. Both encoders share the same
   arithmetic coder, so changing the predictor also changes the evidence
   fed to that coder. The mixer adds contexts, a match signal and learned
   weights together. No individual contribution is isolated here.
4. **Model API.** Each optimized and ASan/UBSan run covers 368 valid cases,
   2,328 rejected frames including 1,088 with recomputed outer checksums,
   and 544 allocation failures. Exact-capacity bytes agree with full-capacity
   bytes. A one-byte-short call fails. The two test streams match.

See [transform fixtures](transform/README.md), [model plan](model/PROTOCOL.md)
and [reproduction notes](model/README.md) for the generators and controls.

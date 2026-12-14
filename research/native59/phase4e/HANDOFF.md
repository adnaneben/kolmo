# Phase 4E handoff

1. Check the [candidate manifest](candidate-manifest.csv) and [benchmark
   manifest](benchmark-manifest.csv) against the source and recorded CSVs.
   Use the [reproduction instructions](README.md#reproduction) only outside
   exclusive timing windows.
2. Collect [native runner results](../phase4cdef/architecture/README.md)
   independently on AMD, Intel and AArch64. Preserve skipped features. For
   each exercised CPU, compare the P4B1 frame digest against the same fixture
   in [frames.csv](evidence/frames.csv). Break out the first mismatch by
   method and worker count before reviewing any performance result.
3. On a Metal-capable host, verify every listed length including the final
   partial tile. The probe tests the transform only. A separate overlay would
   still need to establish GPU-on and GPU-off frame identity.
4. Keep these experiments isolated pending independent corpus and provenance
   review. Coordinate any timing through the exclusive queue using the
   [proposed comparisons](PERFORMANCE.md). A pass here authorises no default
   change or release.

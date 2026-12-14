# Phase 4E regression register

**Corrected target baseline.** Initial compiler output used SSSE3 PSHUFB in
the intended SSE2 path. A CPU with SSE2 alone cannot execute that instruction.
The x86-64 checks now set `-march=x86-64`. [assembly.sh](assembly.sh) rejects
PSHUFB and AVX instructions in the inspected baseline functions. The
[recorded SSE2 restore row](evidence/assembly.csv) contains PADDB and PSLLDQ.
The check covers selected symbols and does not certify a differently built
binary.

**Cases to retain.** A full-width load must end within the buffer. A partial
tail must inherit the last decoded byte. [test.c](test.c) covers empty shards, partial
tails, exact allocation ends, every ordered byte pair and overlapping
matches. A change to a copy length can preserve successful reconstruction
while changing frame bytes. [frames.sh](frames.sh) rejects either discrepancy.

**Coverage gaps.** The [recorded results](README.md#evidence-from-14-december-2026)
contain no observed mismatches on executed paths. Translated SSE2, compile-only
wide vectors and the unavailable GPU leave native hardware review open. Loss
of required baseline coverage is an error in the [hosted check](../phase4cdef/architecture/check.sh).

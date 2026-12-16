# Counterexamples to preserve

**Inverse acceptance.** For the two-zero column, primary 1 is invalid
and primary 2 is canonical. The B4 component accepted the first tuple
and 27,787 other noncanonical binary tuples through length 12. Both 4C
walks reject these cases. Since 16 December the B4 inverse rejects them
too ([checks-20261216.csv](transform/checks-20261216.csv) supersedes the
enumeration below). Preserve this distinction when reading P4B1 data
written or checked before that change. A component-level success alone says nothing about whether an
entire malformed frame would pass the frame length and CRC checks.
[Full enumeration](transform/checks.csv)

**Forward cost.** No order mismatch was recorded. On nonperiodic input,
period discovery still scans the block before refining every suffix.
The additional rank array may exceed actual B4 allocations. Compare
periodic inputs with single-byte perturbations and random bytes before
adopting any periodic shortcut. [Forward record](transform/forward.csv)

**Size regressions.** The full code.x86 mixer frame costs 5,816 B more
than codec 18 despite winning on all three prefixes. The five synthetic
losses are text (+58 B), runs (+1,525 B), skew (+7,888 B), period
(+450 B) and zeros (+562 B). Synthetic binary and long copies account
for the overall panel gain. Both random inputs cost 16 B above raw if
the private frame is mandatory.

Backoff loses all nine full repository files. Its worst single loss is
506,822 B on mixed.bin. Its better result on four of five 1 KiB cuts
keeps it useful as a control. Selecting the smaller arm after encoding
would change the experiment. All individual sizes and declined reference
outputs remain in the [panel](model/evidence/panel.csv).

**Execution limits.** The host rejected the requested priority adjustment.
The model test workers separately confirmed background QoS. The transform
checks ran serially with an idle timing queue. No timing or priority
comparison is inferred. See the [recorded warnings](model/evidence/selftest.log).

# Supplemental fit check for the existing IC experiment

Only [the original IC design and ablation](../../c/PLAN.md) and unchanged
[4H J](../../../phase4h/j/j.c). No extra writer, routing or transfer. These
are 15 fresh exposed probes in [cases.py](cases.py), grouped as eight
diagnostic families, with deterministic SHAKE256 draws identified by
the domain in the source. This work and generated controls share the
repository licence. Synthetic derivatives count once within their group.
No member of the 4H or primary IC panel is needed.

Compare each arm once per input, T1, disjoint buffers, same n bytes of body
capacity. Record the true body length or explicit refusal. Compare paid
private primitives using the IC service, including its 10-byte header.
J takes one byte for stride inside the body and needs another 9 bytes
for two magic bytes, raw length and CRC32. On refusal pay 10 bytes plus
raw input in every arm. Do not discard near misses or override the
encoders' own output policies. The wrapper is a diagnostic accounting
device only. No comparison to a full Kolmo frame. Verify serialized and
restored hashes, exact byte equality, scalar inverse and full consumption.

First test the algebra for gap pricing on a nonmodal witness and all
binary strings of lengths 1 to 12. Check exact column minima over all
allowed raw, constant, bitmap and gap choices, **all** legal values and
modular steps, and all legal widths through 32. Count all mode bytes,
restart seeds, bitmap padding, count, skips and exceptions. A mismatch
between the oracle and C, a round-trip error or growth vs ablation
stops scoring. Preserve failures. No tuning or replacement probes.

Report total private bytes, unweighted mean of group ratios, all losses,
ties, declines, worst cell and conditional common accepts. Reject general
advancement here unless full IC beats both controls on total paid bytes
and no cell grows by 0.5% or more against either. This additional
engineering filter cannot authorize adoption, undo the primary results
or waive any project gate. A gain on a sparse subtype only supports
further investigation. No timing. Budget 45 arm/input rows, one
scratch build, under 64 MiB scratch, no corpora retained.

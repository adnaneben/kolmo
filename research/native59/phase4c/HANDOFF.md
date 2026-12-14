# Next independent review

Start with a combined checkout containing both `transform/` and `model/`.
Paths in the two manifests are relative to this directory. Check the
source and evidence digests before rebuilding. The leaf directories
contain the [transform replay](transform/README.md) and [model replay](model/README.md).
Keep recorded outputs intact and compare regenerated rows in scratch.

1. Compare B4, single-step and pair inverses on identical prepared columns.
   Retain the early-primary counterexample, aliased output and both sides
   of the 512-pair boundary. Apply any function substitution only to the
   frame translation unit so B4 fallback remains callable.
2. Test the forward candidate separately with every other stage fixed.
   Preserve exact and broken periods. Record actual allocator peaks as
   well as the existing worst-case scratch reservation.
3. Keep forced M4C1 and routed M4C1 results distinct. Verify the selected
   arm, full exchange bytes, every restore and heap queries at the actual
   output capacity. Mark which blocks actually exercise the inverse.
   Use the [combined protocol](../phase4cdef/PROTOCOL.md) for cross-reads.
4. Leave independent inputs and exclusive timing to the coordinated
   programme. Before qualification, repeat on physical architectures
   and compare per-condition encode, decode, latency and peak RSS with
   an A/A control. Preserve every decline and every regression.

No production change, format allocation, notice removal or release is
proposed. The [acceptance rules](../../../docs/ACCEPTANCE.md) still apply.

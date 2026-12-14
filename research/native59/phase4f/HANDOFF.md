# Review handoff

[Phase 4F overview](README.md) · [Source pins](manifests/candidates.tsv) · [Evidence pins](manifests/benchmarks.tsv)

Keep the deterministic v1 baseline at `fa9aa23c` and the independent v2 wrapper at `b325260c`. For v1 link only route.c. For v2 link route.c and safe.c and call the wrapper once. A caller enabling arm 6 must supply the corresponding codec and admission checks. Classify raw storage separately from invalid input and encode failure.

1. Review the [failure ledger](REGRESSIONS.md) first. Check that paired standalone and integrated rows agree on input identity and record the same selector parameters. Reconcile raw signalling and model availability before comparing prices.
2. Keep the long-copy trailer as a known regression test. For an independent assessment, freeze new source families before evaluation. Include copied noise across variable offsets, numerical records, mixed segments, already-compressed streams and short inputs. Retain all declines and check exact restores.
3. Evaluate the size gains, additional work on diffuse data, memory admission and thread-independent output together under [the acceptance standard](../../../docs/ACCEPTANCE.md). Any timing needs the designated exclusive queue and approved manifests. Neither selector is approved for a production default.

The transfer split and diagnostic cases are exposed development inputs. No changes to release gates, production routing, format assignments or third-party notices follow from this work.

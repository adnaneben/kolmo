# Private image alternatives

[Preregistered scope](PLAN.md) · [source](residual.h) · [shape and integration](img.h) · [independent scalar reader](inverse.py)

## Hypotheses and representation

Order-zero entropy can leave predictable variation between clumps of rough pixels and quiet areas. Even a strong model of the residual histogram may leave same-pixel component dependence. A1 seeks those gains using conditional contexts after a lossless channel transform. A2 instead assumes that the next residual after a known spatial neighborhood often repeats. A flat field is an adverse case for both because the original graph can exploit extremely long repeated strings. Random fields cannot generally pay for structure. Neither hypothesis presupposes that a cheaper leaf will survive the automatic planner.

Let c be 1 or 3 and W the row length in bytes. Keep the existing op-6 IMG8 predictor, the median of left, up and left + up − upper left with the established row and first-pixel exceptions. Let r be its zigzagged modular byte residual, l, u and a the same component left, up and upper left residuals, and b the previous component at this pixel. Absent values are zero. Let Q distinguish 0, 1–4, 5–15 and 16–255. The two mechanisms share an arithmetic coder.

* A1. Map r to signed byte differences via inverse zigzag. Subtract the signed b, wrap modulo 256 and re-zigzag. For gray or first component b is zero. For zero-based channel j, choose context 4Q(l)+Q(u)+16(j+I[j=2 and b>4]). The decoder knows b and adds its signed value before wrapping back to r.
* A2. Hash (l,u,a,b,j) in unsigned 32-bit arithmetic to one of 32,768 slots. Store the last r and its streak s saturated at three. A new value resets s to one. Empty slots start at (0,0). Predict the stored r and XOR it with the actual r. Context is 16s+4Q(l OR u)+Q(prediction). Decoder XOR is self-inverse. Update only after decoding. Collisions can increase the length but never make the dictionary unavailable to the decoder. This is a vector of component predictions evaluated in raster order.

For one byte, visit binary prefix nodes 1 through 255, most significant bit first. Let (G0,G1) and (L0,L1) be global and context counts at that node, initially zero. The zero probability is

    (L0 + 16 × (G0+1)/(G0+G1+2)) / (L0+L1+16).

Increment the observed count in both tables. At a sum of 4,096, halve each count rounding upward. The prior allows an unseen local context to inherit the current global estimate. The implementation computes the split directly with 64-bit intermediates. The interval span is at most 2^32, the numerator before multiplication is below 2^25. Round the split down then clamp to keep both branches nonempty. Emit common leading bytes of the two inclusive 32-bit endpoints, then finish with the lower endpoint in big-endian order. The scalar reader uses a half-open interval and an offset reduced after every upper-half decision. It checks exact final state and consumption before reconstructing MED in Python. The outer frame authenticates no data cryptographically. Its checksums provide corruption detection.

## Paid comparison

The private KA41 outer magic replaces CZN1 in temporary M exports only. A dedicated GA parser accepts exactly one op 6, one input, two outputs, a residual stream tagged 1 or 2 in this private grammar and a stored source header. No public ID, registry callback or arbitrary graph leaf was added. Z14 uses G version 1, codec 14 and the same stored header. Its direct trials reconstitute a standard frame by restoring CZN1 and recomputing the header CRC, then check every stock reader. A private GA leaf can never be selected by those readers.

For a one-block graph let m=n−h and z be the coded body. Its exact charge is 52 + directory + z + h. The 52 covers the one-block frame, index, checksums and plan. The directory includes the graph program, parameters, both stream descriptors and all varints. Compared with any complete archive of length B, the graph must satisfy z < B−52−h−directory(z). Against an alternate graph with the same parameters, compare z plus its length varint. Declining a graph has no zero-byte price. The forced diagnostic pays the full STORE frame if the graph does not shrink the raw payload.

The automatic overlays displace only the second sorted image trial in M's block planner. They retain the original image detection, first graph, plain comparison, CMI, KIMG and fallback. Thus the stock system can still select 18 outside the substituted slot. These builds cannot qualify for complete historical independence. They issue one new second-slot trial in place of an incumbent trial, never a free third oracle. A direct graph forced through the diagnostic wrapper uses separate nominal plan metadata and is never credited as an automatic result.

## Bounds and evidence limits

The study admits at most 1 MiB source, W at most 8,192, channels 1 or 3, full rows only, at least four rows, and h at most 8,192. Pixel tails or arbitrary files are outside scope. Each custom body has exactly eight binary decisions per byte before a possible early refusal, with at most four byte shifts per decision. Storage is m residual bytes plus 132,096 B of new model state (both designs reserve the table), O(1) locals and caller buffers including a destination large enough for framing. The graph code reserves 64 B in addition to h while assembling the payload, caps body storage at m and rejects an unprofitable graph. The new leaf is sequential. New payload workspace fits within the existing graph allowance for these probes. Full-process peaks, contention, inter-host equality and speed are unmeasured.

In [receipts](rows.jsonl), an empty offer list on an overlay means the substituted call did not run. The numeric strings 811/812/824 identify trace events for A1/A2/Z14, never wire IDs. The event's level field carries W, size carries the entire candidate graph excluding the 52 B envelope, and zero denotes decline. For M/R/R0 the list is empty because only untouched clean controls were run. Check codec, ops, leaves and graph hash for the actual selected route. A GA selection requires the exact graph digest of its forced counterpart. Z14 can also tie the first graph identically. Workers count observed outer claimants in overlays, not utilization. Level 0 is a diagnostic key, 10 is U. S1/S2 are scalar A1/A2 in these rows only, unrelated to file-size labels.

## Original work and references

* [Weinberger, Seroussi and Sapiro, 2000](https://doi.org/10.1109/83.855427) discuss context conditioning for lossless image compression. This study retains Kolmo's existing MED transform and operates downstream on its residuals.
* [Witten, Neal and Cleary, 1987](https://doi.org/10.1145/214762.214771) separate entropy modelling from arithmetic encoding. The finite-count grouping and endpoint protocol here are specified above.
* [Burtscher and Ratanaworabhan, 2009](https://userweb.cs.txstate.edu/~burtscher/papers/dcc09.pdf) describe hashed successor prediction and XOR for doubles. A2 instead predicts one residual byte from its spatial and component neighborhood and entropy-codes the innovation.

Codex lane A wrote original C and Python for this study under project licensing. It inspected earlier method descriptions and the existing model, graph, planner, serializer, resource and private adapter interfaces. This is an internal experiment with no independent clean-room attestation. No external code, tables or trained weights were imported. Previous 4I transfer bytes and derivative inputs are excluded.

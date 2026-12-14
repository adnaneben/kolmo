# Design and invariants

[Phase 4F overview](README.md) · [Exact rule order and thresholds](README.md#interface-and-bounded-work)

The encoder has one decision point. The caller validates its input and available codecs, takes a plan, admits the chosen coder's complete memory requirement and emits a self-describing representation. A final raw size comparison can reuse the original bytes. No decoder must reproduce any prediction. The table of six P4B1 prices belongs solely to the evaluator.

Three distinct signals explain the branches. An abrupt change in the coarse byte histogram can make a shorter block useful despite lost history. Small modular residuals suggest that a predictive policy may avoid spending bits on absolute byte values. Repeated four-byte words or an exact lag match indicate possible copy opportunities even where individual bytes look uniform. Each signal is incomplete. A distribution shift may fall inside a block, low squared error need not mean low coding cost, and unobserved repetitions can dominate size.

The fixed 256 strata preserve a constant number of local contexts regardless of input length. Their coverage falls with length. V2 delegates every uncertain diffuse case to policy 4. It preserves v1's reason and work counters so an evaluator can identify exactly which proposals changed. Both selectors are stateless and use integer features. See [future learning boundaries](LEARNING.md) and [observed failures](REGRESSIONS.md).

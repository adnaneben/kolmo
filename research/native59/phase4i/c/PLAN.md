# Phase 4I C · sparse column experiment

[The generator](cases.py) fixes 13 byte strings by SHAKE256 domain and
length. These are fresh development probes. No 4H data, file labels,
extension tests, clock, shared dictionary or learned state enter the encoder.
The four patch rates are in units of 1/256 per position. Wide periodic data,
drifting periods and noise deliberately test likely misses.

**Question.** Does explicitly transmitting exceptions from a modal byte
save complete body bytes over predicting a modular step with exceptions?
The contrast is paired. Both arms search widths 1 through min(32,n) on the
whole input. Both allow literal columns, proven constants and previous byte
plus the most frequent modular change. Both can store predictor exceptions
by bitmap or gaps. The full arm additionally allows exceptions to a modal
byte by the same two schemes. The control uses `-DI4C_NO_MODAL`. Both charge
the same format, including the raw length, stride, integrity field, tags,
seeds, maps or counts and gaps, residuals and rounding. Ties use the lowest
symbol, first mode in wire order and smallest stride. No sampling, fitted
constants, fallback coder or change of level.

**Stopping rule.** Run both arms on all 13 cases once as a size panel.
Keep all rows. Record a decline separately and use n as a raw-size
comparison only. This convention excludes outer framing in both arms.
Count wins, ties and losses. Since one menu contains the other, a loss is
an implementation error. No minimum win count, post-hoc retuning, or
replacement cases. An exactness or accounting error stops scoring until
corrected and disclosed. Repeat encodes, malformed-body and boundary tests,
and sanitizer replay are correctness checks only. This panel cannot
establish a win over a deployed codec or justify a routing policy.

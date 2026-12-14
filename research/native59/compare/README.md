# Untimed codec 18 comparison

Run `./check.sh > extended.tsv` from this directory. The optional argument is the path of the repository containing PR #149, relative to the native59 clone root or absolute. The script extracts only the input generator, interface and frozen vectors from `a17e897820d26f779a4a292ae178a443b9196d21`. The 33 input specifications up to 262,144 bytes pass the frozen FNV check. The zero-length input and two single bytes have no codec 18 entries and are excluded from size comparisons.

For each remaining input, `ref` takes the minimum of the raw size and all positive sizes from five frozen codec 18 parameter sets. A return of -3 indicates a declined trial. Each candidate tests up to four preprocessing combinations with KRange (mask 15), rANS (240), or both (255). Mask zero explicitly stores the input. The extended screen adds fused ranks/runs (768) and all ten combinations (1023). All six encoded streams are decoded and compared byte-for-byte on each input. Each combined trial must match the best admitted single-coder size. Modes 10 and 11 select fused coding without and with KLZP respectively. The original eight-route screen is preserved in sizes.tsv from 026a89fb.

The `*_trial` columns include the 24-byte research header. The mode is the trial's internal pipeline number (8 for stored, bits 0/1/2 for KLZP, rank transform and rANS otherwise). The plain coder columns include the additional option to store raw bytes directly outside the trial. Negative differences favour the candidate. Neither side includes common outer container costs. These are per-input minima on synthetic conformance vectors, not production routing or sealed holdout results.

| Option | Bytes | Wins / losses / ties against reference | Largest extra bytes |
|---|---:|---:|---:|
| Raw | 1,450,060 | | |
| Codec 18 reference | 517,254 | | |
| KRange | 576,633 | 8 / 7 / 15 | 16,908 |
| rANS | 585,714 | 5 / 10 / 15 | 19,949 |
| First eight | 576,615 | 8 / 7 / 15 | 16,908 |
| Fused | 561,404 | 7 / 8 / 15 | 11,764 |
| All ten | 557,664 | 8 / 7 / 15 | 11,764 |

The first eight combined result is 59,361 bytes larger than the reference (+11.48%). The largest loss is `text:262143:11` at 42,778 versus 25,870 bytes. The five text samples of 65,535 bytes and above all lost. Adding rANS to KRange saved 18 bytes across three one-symbol or periodic inputs. This candidate needs further modelling work before qualification.

The added model uses separate contexts for positive move-to-front ranks and run lengths. It saves 18,951 bytes when included among the choices, leaving 40,410 bytes (+7.81%) over codec 18. The largest loss remains the same input at 37,634 versus 25,870 bytes. Five larger texts, one binary and one LZP input lose. Per-input rows in extended.tsv are the evidence. Further trials on these inputs are development comparisons only.
